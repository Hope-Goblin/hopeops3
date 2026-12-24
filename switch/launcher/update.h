#pragma once
// A newer launcher from the project's releases on GitHub, when the player asks
// for one (Help and tools > Check for updates). Only the launcher: the game's
// programs hold the game's code, are never published, and come from the
// player's own build. The connection is mbed TLS over the console's sockets,
// checked against Mozilla's list of authorities (roots.S).
#include <cstdint>
#include <functional>
#include <string>

namespace update
{
    struct Release
    {
        std::string version;    // "0.5.1"
        std::string address;    // the launcher in it
        std::string sha256;     // as GitHub worked it out; never empty in a Release that Latest gave
        uint64_t size = 0;
    };

    // Called while waiting and while reading; false stops.
    using Going = std::function<bool(uint64_t at, uint64_t total)>;

    // Is a, "1.2.3", a later version than b?
    bool Newer(const std::string& a, const std::string& b);

    // The newest published release. Returns what went wrong, "stopped", or "".
    std::string Latest(const std::string& project, const std::string& file, Release& release, const Going& going);

    // Puts it in place of `program`, once it is here whole and is what GitHub says it is.
    // Until then the old one stays. Returns as Latest does.
    std::string Install(const Release& release, const std::string& program, const Going& going);
}
