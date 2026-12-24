#include "update.h"

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/sha256.h>
#include <mbedtls/ssl.h>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __SWITCH__
#include <switch.h>
#endif

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <strings.h>

extern "C" const unsigned char tls_roots[], tls_roots_end[];

// For trying it on a PC against a server of one's own (host/update_test.sh).
#ifndef UPDATE_API
#define UPDATE_API "https://api.github.com"
#endif
#ifndef UPDATE_ALSO
#define UPDATE_ALSO ""
#endif

namespace
{
    using Clock = std::chrono::steady_clock;
    constexpr auto kPatience = std::chrono::seconds(20);        // with nothing arriving
    constexpr uint64_t kLargest = 64ull << 20;                  // no launcher is larger
    constexpr const char* kStopped = "stopped";
    constexpr const char* kNoAnswer = "GitHub could not be reached. Check that the console is connected to the internet.";

    struct Network
    {
#ifdef __SWITCH__
        bool open = R_SUCCEEDED(socketInitializeDefault());
        ~Network() { if (open) socketExit(); }
#else
        bool open = true;
#endif
    };

    struct Address
    {
        std::string host, port = "443", path = "/";
    };

    bool Ends(const std::string& text, const std::string& with)
    {
        return text.size() >= with.size() && text.compare(text.size() - with.size(), with.size(), with) == 0;
    }

    // GitHub's own hosts over https, and no other, wherever an answer sends us.
    bool Read(const std::string& url, Address& out)
    {
        constexpr const char* kStart = "https://";
        if (url.compare(0, 8, kStart) != 0) return false;
        const size_t slash = url.find('/', 8);
        std::string host = url.substr(8, slash == std::string::npos ? slash : slash - 8);
        out.path = slash == std::string::npos ? "/" : url.substr(slash);
        out.port = "443";
        if (const size_t colon = host.find(':'); colon != std::string::npos) { out.port = host.substr(colon + 1); host.resize(colon); }
        for (const char c : url) if (c <= ' ' || c == 0x7F) return false;
        out.host = host;
        return host == "github.com" || Ends(host, ".github.com") || Ends(host, ".githubusercontent.com") || (*UPDATE_ALSO && host == UPDATE_ALSO);
    }

    class Connection
    {
    public:
        Connection()
        {
            mbedtls_ssl_init(&ssl);
            mbedtls_ssl_config_init(&config);
            mbedtls_x509_crt_init(&roots);
            mbedtls_ctr_drbg_init(&random);
            mbedtls_entropy_init(&entropy);
        }
        ~Connection()
        {
            if (socket >= 0) close(socket);
            mbedtls_ssl_free(&ssl);
            mbedtls_ssl_config_free(&config);
            mbedtls_x509_crt_free(&roots);
            mbedtls_ctr_drbg_free(&random);
            mbedtls_entropy_free(&entropy);
        }
        Connection(const Connection&) = delete;
        Connection& operator=(const Connection&) = delete;

        std::string Open(const Address& to, const std::function<bool()>& going)
        {
            this->going = going;
            addrinfo wanted{}, *found = nullptr;
            wanted.ai_family = AF_INET;
            wanted.ai_socktype = SOCK_STREAM;
            if (getaddrinfo(to.host.c_str(), to.port.c_str(), &wanted, &found) != 0 || !found) return kNoAnswer;
            std::string error = kNoAnswer;
            for (const addrinfo* a = found; a && !error.empty() && error != kStopped; a = a->ai_next)
            {
                if (socket >= 0) close(socket);
                socket = ::socket(a->ai_family, a->ai_socktype, a->ai_protocol);
                if (socket < 0) continue;
                fcntl(socket, F_SETFL, fcntl(socket, F_GETFL, 0) | O_NONBLOCK);
                if (connect(socket, a->ai_addr, a->ai_addrlen) == 0) { error.clear(); break; }
                if (errno != EINPROGRESS && errno != EWOULDBLOCK && errno != EAGAIN) continue;
                error = Wait(POLLOUT);
                int refused = 0;
                socklen_t size = sizeof refused;
                if (error.empty() && (getsockopt(socket, SOL_SOCKET, SO_ERROR, &refused, &size) != 0 || refused)) error = kNoAnswer;
            }
            freeaddrinfo(found);
            if (!error.empty()) return error;

            constexpr const char* kSetUp = "A secure connection could not be prepared.";
            if (mbedtls_ctr_drbg_seed(&random, mbedtls_entropy_func, &entropy, nullptr, 0) != 0 ||
                mbedtls_x509_crt_parse(&roots, tls_roots, size_t(tls_roots_end - tls_roots)) < 0 ||
                mbedtls_ssl_config_defaults(&config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT) != 0)
                return kSetUp;
            mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_REQUIRED);
            mbedtls_ssl_conf_min_version(&config, MBEDTLS_SSL_MAJOR_VERSION_3, MBEDTLS_SSL_MINOR_VERSION_3);    // TLS 1.2
            mbedtls_ssl_conf_ca_chain(&config, &roots, nullptr);
            mbedtls_ssl_conf_rng(&config, mbedtls_ctr_drbg_random, &random);
            if (mbedtls_ssl_setup(&ssl, &config) != 0 || mbedtls_ssl_set_hostname(&ssl, to.host.c_str()) != 0) return kSetUp;
            mbedtls_ssl_set_bio(&ssl, this, Send, Receive, nullptr);
            for (;;)
            {
                const int rc = mbedtls_ssl_handshake(&ssl);
                if (rc == 0) return "";
                if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE)
                {
                    const uint32_t wrong = mbedtls_ssl_get_verify_result(&ssl);
                    if (wrong != uint32_t(-1) && (wrong & (MBEDTLS_X509_BADCERT_EXPIRED | MBEDTLS_X509_BADCERT_FUTURE)))
                        return "The connection could not be trusted: check the console's date and time.";
                    char text[96];
                    std::snprintf(text, sizeof text, "The connection to GitHub could not be secured (-0x%04X).", unsigned(-rc));
                    return text;
                }
                if (const std::string error = Wait(rc == MBEDTLS_ERR_SSL_WANT_READ ? POLLIN : POLLOUT); !error.empty()) return error;
            }
        }

        std::string Write(const std::string& text)
        {
            for (size_t at = 0; at < text.size();)
            {
                const int rc = mbedtls_ssl_write(&ssl, reinterpret_cast<const unsigned char*>(text.data()) + at, text.size() - at);
                if (rc > 0) { at += size_t(rc); continue; }
                if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) return kNoAnswer;
                if (const std::string error = Wait(rc == MBEDTLS_ERR_SSL_WANT_READ ? POLLIN : POLLOUT); !error.empty()) return error;
            }
            return "";
        }

        // What has arrived: 0 bytes at its end.
        std::string Read(unsigned char* to, size_t room, size_t& count)
        {
            for (;;)
            {
                const int rc = mbedtls_ssl_read(&ssl, to, room);
                if (rc > 0) { count = size_t(rc); return ""; }
                if (rc == 0 || rc == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || rc == MBEDTLS_ERR_SSL_CONN_EOF) { count = 0; return ""; }
                if (rc != MBEDTLS_ERR_SSL_WANT_READ && rc != MBEDTLS_ERR_SSL_WANT_WRITE) return "The connection was lost.";
                if (const std::string error = Wait(rc == MBEDTLS_ERR_SSL_WANT_READ ? POLLIN : POLLOUT); !error.empty()) return error;
            }
        }

    private:
        // A tenth of a second at a time, so that the screen lives and B stops it.
        std::string Wait(short what)
        {
            const auto until = Clock::now() + kPatience;
            while (Clock::now() < until)
            {
                if (!going()) return kStopped;
                pollfd one{ socket, what, 0 };
                const int rc = poll(&one, 1, 100);
                if (rc > 0) return "";
                if (rc < 0 && errno != EINTR) return kNoAnswer;
            }
            return "GitHub took too long to answer. Try again later.";
        }

        static bool Later() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }
        static int Send(void* self, const unsigned char* data, size_t size)
        {
            const ssize_t rc = send(static_cast<Connection*>(self)->socket, data, size, 0);
            return rc >= 0 ? int(rc) : Later() ? MBEDTLS_ERR_SSL_WANT_WRITE : -1;
        }
        static int Receive(void* self, unsigned char* data, size_t size)
        {
            const ssize_t rc = recv(static_cast<Connection*>(self)->socket, data, size, 0);
            return rc >= 0 ? int(rc) : Later() ? MBEDTLS_ERR_SSL_WANT_READ : -1;
        }

        int socket = -1;
        std::function<bool()> going;
        mbedtls_ssl_context ssl;
        mbedtls_ssl_config config;
        mbedtls_x509_crt roots;
        mbedtls_ctr_drbg_context random;
        mbedtls_entropy_context entropy;
    };

    // A header's value, "" without it. `head` starts at the status line.
    std::string Header(const std::string& head, const char* name)
    {
        const size_t length = std::strlen(name);
        for (size_t at = head.find("\r\n"); at != std::string::npos; at = head.find("\r\n", at + 2))
        {
            const char* const line = head.c_str() + at + 2;
            if (strncasecmp(line, name, length) != 0 || line[length] != ':') continue;
            const size_t from = head.find_first_not_of(' ', at + 2 + length + 1), to = head.find("\r\n", at + 2);
            return from == std::string::npos || from >= to ? "" : head.substr(from, to - from);
        }
        return "";
    }

    // One page or file, wherever it is moved to. Asked for in HTTP/1.0, which is never sent in chunks.
    std::string Get(std::string url, const char* accept, int& status, uint64_t most, const update::Going& going,
                    const std::function<bool(const unsigned char*, size_t)>& take)
    {
        for (int moved = 0; moved < 6; moved++)
        {
            Address to;
            if (!Read(url, to)) return "GitHub sent an address this launcher does not follow.";
            uint64_t at = 0, total = 0;
            auto connection = std::make_unique<Connection>();
            if (const std::string error = connection->Open(to, [&] { return going(at, total); }); !error.empty()) return error;
            if (const std::string error = connection->Write("GET " + to.path + " HTTP/1.0\r\nHost: " + to.host + "\r\nUser-Agent: hopeops3-launcher\r\nAccept: " +
                                                            accept + "\r\nConnection: close\r\n\r\n"); !error.empty()) return error;
            std::string head;
            static unsigned char piece[16384];
            size_t count = 0, end = std::string::npos;
            while (end == std::string::npos)
            {
                if (const std::string error = connection->Read(piece, sizeof piece, count); !error.empty()) return error;
                if (!count || head.size() > 65536) return "GitHub's answer could not be read.";
                head.append(reinterpret_cast<const char*>(piece), count);
                end = head.find("\r\n\r\n");
            }
            const std::string rest = head.substr(end + 4);
            head.resize(end + 2);
            if (head.compare(0, 7, "HTTP/1.") != 0 || head.size() < 12) return "GitHub's answer could not be read.";
            status = std::atoi(head.c_str() + 9);
            if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308) { url = Header(head, "Location"); continue; }
            if (status != 200) return "";
            if (!Header(head, "Transfer-Encoding").empty()) return "GitHub's answer could not be read.";
            const std::string length = Header(head, "Content-Length");
            total = std::strtoull(length.c_str(), nullptr, 10);
            if (total > most) return "GitHub's answer is too large.";
            at = rest.size();
            if (!rest.empty() && !take(reinterpret_cast<const unsigned char*>(rest.data()), rest.size())) return "The SD card is full or cannot be written.";
            while (length.empty() || at < total)
            {
                if (const std::string error = connection->Read(piece, sizeof piece, count); !error.empty()) return error;
                if (!count) break;
                at += count;
                if (at > most) return "GitHub's answer is too large.";
                if (!take(piece, count)) return "The SD card is full or cannot be written.";
                if (!going(at, total)) return kStopped;
            }
            return length.empty() || at == total ? "" : "The connection was lost.";
        }
        return "GitHub's answer could not be read.";
    }

    // Just enough JSON: walks a value, and gives each text, number and end of an object with its path ("assets[].name").
    class Json
    {
    public:
        using Seen = std::function<void(const std::string& path, const std::string& value)>;
        static bool Walk(const std::string& text, const Seen& seen)
        {
            Json j{ text, seen };
            return j.Value("", 0);
        }

    private:
        Json(const std::string& text, const Seen& seen) : text(text), seen(seen) {}
        void Skip() { while (at < text.size() && std::strchr(" \t\r\n", text[at])) at++; }
        bool Is(char c) { Skip(); if (at >= text.size() || text[at] != c) return false; at++; return true; }

        bool Text(std::string& out)
        {
            if (!Is('"')) return false;
            while (at < text.size() && text[at] != '"')
            {
                char c = text[at++];
                if (c == '\\')
                {
                    if (at >= text.size()) return false;
                    c = text[at++];
                    if (c == 'u') { if (at + 4 > text.size()) return false; at += 4; c = '?'; }
                    else if (c == 'n') c = '\n';
                }
                out += c;
            }
            return at < text.size() && text[at++] == '"';
        }

        bool Value(const std::string& path, int depth)
        {
            Skip();
            if (at >= text.size() || depth > 32) return false;
            if (text[at] == '"') { std::string s; if (!Text(s)) return false; seen(path, s); return true; }
            if (Is('{'))
            {
                if (!Is('}'))
                    do
                    {
                        std::string name;
                        if (!Text(name) || !Is(':') || !Value(path.empty() ? name : path + "." + name, depth + 1)) return false;
                    } while (Is(','));
                else { seen(path + "}", ""); return true; }
                if (!Is('}')) return false;
                seen(path + "}", "");
                return true;
            }
            if (Is('['))
            {
                if (Is(']')) return true;
                do if (!Value(path + "[]", depth + 1)) return false;
                while (Is(','));
                return Is(']');
            }
            const size_t from = at;
            while (at < text.size() && (std::isalnum(static_cast<unsigned char>(text[at])) || std::strchr("+-.", text[at]))) at++;
            if (at == from) return false;
            seen(path, text.substr(from, at - from));
            return true;
        }

        const std::string& text;
        const Seen& seen;
        size_t at = 0;
    };
}

bool update::Newer(const std::string& a, const std::string& b)
{
    const char *x = a.c_str(), *y = b.c_str();
    for (int part = 0; part < 4; part++)
    {
        char *xe, *ye;
        const long p = std::strtol(x, &xe, 10), q = std::strtol(y, &ye, 10);
        if (p != q) return p > q;
        x = *xe == '.' ? xe + 1 : xe;
        y = *ye == '.' ? ye + 1 : ye;
    }
    return false;
}

std::string update::Latest(const std::string& project, const std::string& file, Release& release, const Going& going)
{
    constexpr const char* kSite = "https://github.com/";
    if (project.compare(0, std::strlen(kSite), kSite) != 0) return "This build does not say where its updates are.";
    const Network network;
    if (!network.open) return kNoAnswer;
    std::string body;
    int status = 0;
    if (const std::string error = Get(UPDATE_API "/repos/" + project.substr(std::strlen(kSite)) + "/releases/latest", "application/vnd.github+json", status, 4 << 20, going,
                                      [&](const unsigned char* data, size_t size) { body.append(reinterpret_cast<const char*>(data), size); return true; });
        !error.empty()) return error;
    if (status == 404) return "No version has been published yet.";
    if (status == 403 || status == 429) return "GitHub answers no more questions for now. Try again in an hour.";
    if (status != 200) return "GitHub answered with error " + std::to_string(status) + ". Try again later.";
    release = {};
    Release one;
    std::string name;
    const bool read = Json::Walk(body, [&](const std::string& path, const std::string& value) {
        if (path == "tag_name") release.version = value.substr(value.compare(0, 1, "v") == 0);
        else if (path == "assets[].name") name = value;
        else if (path == "assets[].browser_download_url") one.address = value;
        else if (path == "assets[].digest" && value.compare(0, 7, "sha256:") == 0) one.sha256 = value.substr(7);
        else if (path == "assets[].size") one.size = std::strtoull(value.c_str(), nullptr, 10);
        else if (path == "assets[]}")
        {
            if (name == file) { release.address = one.address; release.sha256 = one.sha256; release.size = one.size; }
            one = {};
            name.clear();
        }
    });
    if (!read || release.version.empty()) return "GitHub's answer could not be read.";
    for (const char c : release.version) if (!std::isdigit(static_cast<unsigned char>(c)) && c != '.') return "GitHub's answer could not be read.";
    return "";
}

std::string update::Install(const Release& release, const std::string& program, const Going& going)
{
    if (release.address.empty() || release.sha256.size() != 64 || !release.size || release.size > kLargest)
        return "Version " + release.version + " has no launcher to download. Get it from the project's page.";
    const Network network;
    if (!network.open) return kNoAnswer;
    const std::string fresh = program + ".new", before = program + ".old";
    FILE* const file = std::fopen(fresh.c_str(), "wb");
    if (!file) return "The SD card cannot be written.";
    mbedtls_sha256_context hash;
    mbedtls_sha256_init(&hash);
    mbedtls_sha256_starts_ret(&hash, 0);
    uint64_t size = 0;
    std::string start;
    int status = 0;
    std::string error = Get(release.address, "application/octet-stream", status, release.size, going, [&](const unsigned char* data, size_t count) {
        if (start.size() < 20) start.append(reinterpret_cast<const char*>(data), std::min<size_t>(count, 20 - start.size()));
        size += count;
        mbedtls_sha256_update_ret(&hash, data, count);
        return std::fwrite(data, 1, count, file) == count;
    });
    unsigned char sum[32];
    mbedtls_sha256_finish_ret(&hash, sum);
    mbedtls_sha256_free(&hash);
    if (std::fclose(file) != 0 && error.empty()) error = "The SD card is full or cannot be written.";
    if (error.empty() && status != 200) error = "GitHub answered with error " + std::to_string(status) + ". Try again later.";
    char text[65];
    for (int i = 0; i < 32; i++) std::snprintf(text + i * 2, 3, "%02x", sum[i]);
    // A homebrew program says NRO0 at byte 16.
    if (error.empty() && (size != release.size || strcasecmp(text, release.sha256.c_str()) != 0 || start.size() < 20 || start.compare(16, 4, "NRO0") != 0))
        error = "The download is not what GitHub says it should be. Nothing was changed.";
    if (!error.empty()) { std::remove(fresh.c_str()); return error; }
    std::remove(before.c_str());
    if (std::rename(program.c_str(), before.c_str()) != 0)
    {
        std::remove(fresh.c_str());
        return "The launcher on the SD card could not be replaced. Nothing was changed.";
    }
    if (std::rename(fresh.c_str(), program.c_str()) != 0)
    {
        std::rename(before.c_str(), program.c_str());
        return "The launcher on the SD card could not be replaced. Nothing was changed.";
    }
    std::remove(before.c_str());
    return "";
}
