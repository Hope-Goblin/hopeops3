#pragma once
// Where the game's files are on the SD card, for the launcher and the game
// alike (both include this, and both decide the same way).
//
// The Switch's is sdmc:/bo3-nx; the Switch 2's is sdmc:/bo3-nx2, so the two
// builds never share settings, caches or programs. Either may also be kept in
// the launcher's own folder under sdmc:/switch (sdmc:/switch/bo3-nx2 beside
// bo3-nx2.nro): that one is used when the game's files are there and not in
// the folder at the root. For a card with neither, the Switch 2's launcher
// makes the one under sdmc:/switch, and installs into it what the player
// pasted into sdmc:/bo3-game; the first Switch's keeps the root's.
#include <map>
#include <mutex>
#include <string>
#include <sys/stat.h>

namespace home
{
#if defined(__SWITCH2__)
    inline constexpr const char* kRoot = "sdmc:/bo3-nx2";
    inline constexpr const char* kInSwitch = "sdmc:/switch/bo3-nx2";
    // Where the player pastes a disc image, the title update and the packs.
    inline constexpr const char* kPaste = "sdmc:/bo3-game";
#else
    inline constexpr const char* kRoot = "sdmc:/bo3-nx";
    inline constexpr const char* kInSwitch = "sdmc:/switch/bo3-nx";
#endif
    // How texts name the folder; Text() puts the one in use in its place.
    inline constexpr const char* kWritten = "sdmc:/bo3-nx";

    inline bool Exists(const std::string& path)
    {
        struct stat st;
        return stat(path.c_str(), &st) == 0;
    }

    inline bool HasGame(const std::string& folder)
    {
        return Exists(folder + "/game/default.xex") || Exists(folder + "/game/default_zm.xex");
    }

    // Decided once, at the first call (after the SD card is mounted).
    inline const std::string& Folder()
    {
#if defined(__SWITCH2__)
        // Programs put at the root by an older version, before the game was: still that folder.
        static const std::string folder = HasGame(kRoot) || (!HasGame(kInSwitch) && Exists(std::string(kRoot) + "/bin")) ? kRoot : kInSwitch;
#else
        static const std::string folder = !HasGame(kRoot) && HasGame(kInSwitch) ? kInSwitch : kRoot;
#endif
        return folder;
    }

    // A path kept for the life of the program, as a C string.
    inline const char* Kept(const std::string& path)
    {
        static std::mutex lock;
        static std::map<std::string, std::string> paths;
        std::lock_guard<std::mutex> hold(lock);
        return paths.try_emplace(path, path).first->second.c_str();
    }

    // A path in the folder ("" for the folder itself).
    inline const char* At(const char* relative)
    {
        return Kept(*relative ? Folder() + "/" + relative : Folder());
    }

    // A text that names sdmc:/bo3-nx, with the folder in use in its place.
    inline std::string Text(std::string text)
    {
        const std::string& folder = Folder();
        const size_t length = std::char_traits<char>::length(kWritten);
        for (size_t at = text.find(kWritten); at != std::string::npos; at = text.find(kWritten, at))
        {
            const char next = at + length < text.size() ? text[at + length] : '\0';
            const bool whole = !(next == '-' || next == '_' || (next >= '0' && next <= '9') ||
                                 (next >= 'a' && next <= 'z') || (next >= 'A' && next <= 'Z'));
            if (whole)
            {
                text.replace(at, length, folder);
                at += folder.size();
            }
            else
                at += length;
        }
        return text;
    }
}
