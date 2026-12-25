#pragma once
// What the player has put in sdmc:/bo3-nx: the disc's executables, the map
// packs, the Compatibility Packs and the title update, as the Android app's
// start screen and Add DLC tell them (Dlc.kt).
#include <string>
#include <vector>

namespace content
{
    // The Compatibility Packs the updated game cannot play without.
    inline constexpr int kPacksNeeded = 2;

    struct MapPack
    {
        int number = 0;         // dlc<n>.id at the package's root; 0: The Giant
        std::string name;       // the package's English display name
    };

    struct Found
    {
        bool multiplayer = false;       // game/default.xex
        bool zombies = false;           // game/default_zm.xex
        size_t packages = 0;            // Black Ops III's, anywhere under dlc/
        std::vector<MapPack> mapPacks;  // by number
        bool compatibility[7] = {};     // [n]: Compatibility Pack n (1 to 6)
        std::string titleUpdate;        // the update's file name; empty without one
        std::string titleUpdatePath;    // and where it is
        bool kino = false;              // game/mods/maps holds a converted Kino der Toten

        int MissingCompatibilityPacks() const;
        // The game plays: title update 8 and Compatibility Packs 1 and 2
        // (docs/BO3-BRINGUP.md). With one missing it stops at its menu.
        bool UpdateReady() const { return !titleUpdate.empty() && MissingCompatibilityPacks() == 0; }
    };

    // What waits in a folder the player pastes into, to be installed.
    struct Pasted
    {
        std::vector<std::string> images;    // .iso files
        std::vector<std::string> packages;  // Black Ops III's, whatever their names
        std::string unpacked;               // a folder with the disc's own files
        bool update = false;                // among the packages: the title update
        size_t Packs() const { return packages.size() - (update ? 1 : 0); }
        bool Any() const { return !images.empty() || !packages.empty() || !unpacked.empty(); }
        std::string Words() const;          // "a disc image, the title update and 2 packs"
    };
    Pasted Look(const std::string& folder);

    // The packages into `dlcFolder` and the unpacked disc's files into
    // `gameFolder`. They are moved, not copied: no time and no space. "" once
    // all are there, else what went wrong.
    std::string Move(const Pasted& pasted, const std::string& gameFolder, const std::string& dlcFolder);

    // Reads the game folder and every package under the dlc folder: their
    // headers and file tables, a few kilobytes each.
    Found Scan(const char* gameFolder, const char* dlcFolder);
    // A file at the root of a package (the title update's default.xexp)
    // written to `outPath`: "" once it is there, else what went wrong.
    std::string ExtractFile(const std::string& packagePath, const char* name, const std::string& outPath);
}
