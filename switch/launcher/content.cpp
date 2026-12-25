#include "content.h"

#include <dirent.h>
#include <sys/stat.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <strings.h>

namespace
{
    constexpr uint32_t kTitleId = 0x4156091D;
    constexpr uint32_t kMarketplaceContent = 0x00000002;
    constexpr uint32_t kTitleUpdate = 0x000B0000;

    // A read-only package's layout, as launcher/package.cpp has it: data
    // blocks of 4 KB after a 0xC000-byte header, with a hash table before
    // every 0xAA of them and a second-level one before every 0x70E4.
    constexpr uint32_t kBlock = 0x1000;
    constexpr uint32_t kPerTable = 0xAA;
    constexpr uint32_t kPerLevel1 = 0x70E4;

    uint32_t Be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
    uint32_t Be24(const uint8_t* p) { return uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2]; }
    uint32_t Le24(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16; }

    long Offset(uint32_t block)
    {
        uint32_t tables = 0;
        if (block >= kPerTable) tables += block / kPerTable + 1;
        if (block >= kPerLevel1) tables += block / kPerLevel1 + 1;
        return 0xC000 + long(block + tables) * kBlock;
    }

    struct Entry
    {
        std::string name;
        bool folder = false;
        uint32_t start = 0, blocks = 0, size = 0;
        uint16_t parent = 0xFFFF;
    };

    struct Package
    {
        uint32_t type = 0;
        std::string name;
        std::vector<Entry> entries;
    };

    bool ReadAt(FILE* file, long at, void* into, size_t size)
    {
        return std::fseek(file, at, SEEK_SET) == 0 && std::fread(into, 1, size, file) == size;
    }

    // The block after this one in its file: its entry in the hash table, which
    // is the block before its group's first.
    bool Next(FILE* file, uint32_t& block)
    {
        uint8_t entry[0x18];
        const long at = Offset(block - block % kPerTable) - kBlock + long(block % kPerTable) * 0x18;
        if (!ReadAt(file, at, entry, sizeof entry)) return false;
        block = Be24(entry + 0x15);
        return true;
    }

    // The header and the file table of one of Black Ops III's packages;
    // false for any other file.
    bool Read(const std::string& path, Package& out)
    {
        FILE* file = std::fopen(path.c_str(), "rb");
        if (!file) return false;
        static uint8_t header[kBlock];
        bool ok = ReadAt(file, 0, header, sizeof header) &&
                  (std::memcmp(header, "LIVE", 4) == 0 || std::memcmp(header, "PIRS", 4) == 0) &&
                  Be32(header + 0x360) == kTitleId &&
                  ((Be32(header + 0x340) + 0xFFF) & 0xF000) >> 12 == 0xB;
        if (ok)
        {
            out.type = Be32(header + 0x344);
            // The display names, UTF-16BE, 0x80 bytes a language; English first.
            for (int i = 0; i < 0x40; i++)
            {
                const uint16_t c = uint16_t(header[0x411 + 2 * i] << 8 | header[0x412 + 2 * i]);
                if (!c) break;
                out.name += c >= 0x20 && c < 0x7F ? char(c) : '?';
            }
            const uint32_t blocks = uint32_t(header[0x37C]) | uint32_t(header[0x37D]) << 8;
            uint32_t block = Le24(header + 0x37E);
            static uint8_t table[kBlock];
            for (uint32_t i = 0; ok && i < blocks; i++)
            {
                ok = ReadAt(file, Offset(block), table, sizeof table);
                for (size_t at = 0; ok && at + 0x40 <= sizeof table && table[at]; at += 0x40)
                {
                    const uint8_t* e = &table[at];
                    Entry entry;
                    entry.name.assign(reinterpret_cast<const char*>(e), e[0x28] & 0x3F);
                    entry.folder = e[0x28] & 0x80;
                    entry.blocks = Le24(e + 0x29);
                    entry.start = Le24(e + 0x2F);
                    entry.parent = uint16_t(e[0x32] << 8 | e[0x33]);
                    entry.size = Be32(e + 0x34);
                    out.entries.push_back(entry);
                }
                if (ok && i + 1 < blocks) ok = Next(file, block);
            }
        }
        std::fclose(file);
        return ok;
    }

    // dlc<n>.id or dlccompat<n>.id: n, else 0.
    // The Giant's own, dlc0zm.id, is told apart by its caller.
    int Marker(const std::string& name, const char* prefix)
    {
        const size_t length = std::strlen(prefix);
        if (name.size() != length + 4 || name.compare(0, length, prefix) != 0 ||
            name.compare(length + 1, 3, ".id") != 0)
            return 0;
        const char digit = name[length];
        return digit >= '1' && digit <= '9' ? digit - '0' : 0;
    }

    void Walk(const std::string& folder, content::Found& found, int depth)
    {
        if (depth > 6) return;
        DIR* dir = opendir(folder.c_str());
        if (!dir) return;
        while (dirent* entry = readdir(dir))
        {
            if (entry->d_name[0] == '.') continue;
            const std::string path = folder + "/" + entry->d_name;
            struct stat st{};
            if (stat(path.c_str(), &st) != 0) continue;
            if (S_ISDIR(st.st_mode)) { Walk(path, found, depth + 1); continue; }
            if (!S_ISREG(st.st_mode) || st.st_size < 0xD000) continue;
            Package package;
            if (!Read(path, package)) continue;
            found.packages++;
            if (package.type == kTitleUpdate)
            {
                found.titleUpdate = entry->d_name;
                found.titleUpdatePath = path;
                continue;
            }
            if (package.type != kMarketplaceContent) continue;
            for (const Entry& file : package.entries)
            {
                if (file.folder || file.parent != 0xFFFF) continue;
                const std::string& name = file.name;
                if (const int n = Marker(name, "dlccompat"); n >= 1 && n <= 6) found.compatibility[n] = true;
                else if (const int pack = Marker(name, "dlc"); pack || name == "dlc0zm.id")
                {
                    const bool known = std::any_of(found.mapPacks.begin(), found.mapPacks.end(),
                                                   [&](const content::MapPack& p) { return p.number == pack; });
                    if (!known) found.mapPacks.push_back({ pack, package.name });
                }
            }
        }
        closedir(dir);
    }

    bool IsFile(const std::string& path)
    {
        struct stat st{};
        return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
    }
}

int content::Found::MissingCompatibilityPacks() const
{
    int missing = 0;
    for (int n = 1; n <= kPacksNeeded; n++) missing += compatibility[n] ? 0 : 1;
    return missing;
}

content::Found content::Scan(const char* gameFolder, const char* dlcFolder)
{
    Found found;
    found.multiplayer = IsFile(std::string(gameFolder) + "/default.xex");
    found.zombies = IsFile(std::string(gameFolder) + "/default_zm.xex");
    Walk(dlcFolder, found, 0);
    found.kino = IsFile(std::string(gameFolder) + "/mods/maps/zm_factory.ff");
    std::sort(found.mapPacks.begin(), found.mapPacks.end(),
              [](const MapPack& a, const MapPack& b) { return a.number < b.number; });
    return found;
}

std::string content::ExtractFile(const std::string& packagePath, const char* name, const std::string& outPath)
{
    Package package;
    if (!Read(packagePath, package)) return packagePath + " could not be read";
    const Entry* wanted = nullptr;
    for (const Entry& e : package.entries)
        if (!e.folder && e.parent == 0xFFFF && strcasecmp(e.name.c_str(), name) == 0) wanted = &e;
    if (!wanted) return packagePath + " has no " + name;
    FILE* in = std::fopen(packagePath.c_str(), "rb");
    if (!in) return packagePath + " could not be read";
    FILE* out = std::fopen(outPath.c_str(), "wb");
    if (!out)
    {
        std::fclose(in);
        return outPath + " could not be written";
    }
    static uint8_t data[kBlock];
    uint32_t block = wanted->start, left = wanted->size;
    bool ok = true;
    for (uint32_t i = 0; ok && i < wanted->blocks && left; i++)
    {
        const size_t take = std::min<uint32_t>(left, kBlock);
        ok = ReadAt(in, Offset(block), data, take) && std::fwrite(data, 1, take, out) == take;
        left -= uint32_t(take);
        if (ok && left) ok = Next(in, block);
    }
    std::fclose(in);
    ok = std::fclose(out) == 0 && ok && left == 0;
    if (!ok)
    {
        std::remove(outPath.c_str());
        return std::string(name) + " could not be copied out of " + packagePath;
    }
    return "";
}

namespace
{
    void LookIn(const std::string& folder, content::Pasted& out, int depth)
    {
        if (depth > 6) return;
        if (out.unpacked.empty() && IsFile(folder + "/default.xex") && IsFile(folder + "/default_zm.xex"))
        {
            out.unpacked = folder;
            return;
        }
        std::vector<std::string> folders;
        DIR* dir = opendir(folder.c_str());
        if (!dir) return;
        while (dirent* entry = readdir(dir))
        {
            if (entry->d_name[0] == '.') continue;
            const std::string path = folder + "/" + entry->d_name;
            struct stat st{};
            if (stat(path.c_str(), &st) != 0) continue;
            if (S_ISDIR(st.st_mode)) { folders.push_back(path); continue; }
            const size_t length = path.size();
            if (length > 4 && strcasecmp(path.c_str() + length - 4, ".iso") == 0) { out.images.push_back(path); continue; }
            Package package;
            if (!S_ISREG(st.st_mode) || st.st_size < 0xD000 || !Read(path, package)) continue;
            if (package.type != kTitleUpdate && package.type != kMarketplaceContent) continue;
            out.update |= package.type == kTitleUpdate;
            out.packages.push_back(path);
        }
        closedir(dir);
        for (const std::string& below : folders) LookIn(below, out, depth + 1);
    }

    std::string Name(const std::string& path) { return path.substr(path.rfind('/') + 1); }

    // A file or folder to its place; one there already with the same size is
    // the same one, and stays.
    bool MoveOne(const std::string& from, const std::string& to)
    {
        struct stat a{}, b{};
        if (stat(from.c_str(), &a) != 0) return false;
        if (stat(to.c_str(), &b) == 0)
        {
            if (S_ISDIR(a.st_mode) != S_ISDIR(b.st_mode)) return false;
            if (S_ISDIR(a.st_mode))
            {
                std::vector<std::string> names;
                DIR* dir = opendir(from.c_str());
                if (!dir) return false;
                while (dirent* entry = readdir(dir))
                    if (std::strcmp(entry->d_name, ".") && std::strcmp(entry->d_name, "..")) names.push_back(entry->d_name);
                closedir(dir);
                bool ok = true;
                for (const std::string& name : names) ok = MoveOne(from + "/" + name, to + "/" + name) && ok;
                return ok;
            }
            if (a.st_size == b.st_size) return true;
            if (std::remove(to.c_str()) != 0) return false;
        }
        return std::rename(from.c_str(), to.c_str()) == 0;
    }
}

std::string content::Pasted::Words() const
{
    std::vector<std::string> parts;
    if (!images.empty()) parts.push_back(images.size() == 1 ? "a disc image" : std::to_string(images.size()) + " disc images");
    if (!unpacked.empty()) parts.push_back("the disc's files");
    if (update) parts.push_back("a title update");
    if (Packs()) parts.push_back(Packs() == 1 ? "1 pack" : std::to_string(Packs()) + " packs");
    std::string words;
    for (size_t i = 0; i < parts.size(); i++) words += (i == 0 ? "" : i + 1 == parts.size() ? " and " : ", ") + parts[i];
    return words;
}

content::Pasted content::Look(const std::string& folder)
{
    Pasted out;
    LookIn(folder, out, 0);
    std::sort(out.images.begin(), out.images.end());
    return out;
}

std::string content::Move(const Pasted& pasted, const std::string& gameFolder, const std::string& dlcFolder)
{
    std::string failed;
    if (!pasted.packages.empty()) mkdir(dlcFolder.c_str(), 0777);
    for (const std::string& path : pasted.packages)
        if (!MoveOne(path, dlcFolder + "/" + Name(path)) && failed.empty()) failed = Name(path);
    if (!pasted.unpacked.empty())
    {
        mkdir(gameFolder.c_str(), 0777);
        std::vector<std::string> names;
        if (DIR* dir = opendir(pasted.unpacked.c_str()))
        {
            while (dirent* entry = readdir(dir))
                if (entry->d_name[0] != '.' && strcasecmp(entry->d_name, "$SystemUpdate") != 0) names.push_back(entry->d_name);
            closedir(dir);
        }
        // The programs last: with them in place, the game counts as installed.
        std::stable_partition(names.begin(), names.end(), [](const std::string& name) {
            return name.size() < 4 || strcasecmp(name.c_str() + name.size() - 4, ".xex") != 0; });
        for (const std::string& name : names)
            if (!MoveOne(pasted.unpacked + "/" + name, gameFolder + "/" + name) && failed.empty()) failed = name;
    }
    return failed.empty() ? "" : failed + " could not be moved to its place";
}
