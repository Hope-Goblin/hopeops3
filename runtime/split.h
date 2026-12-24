#pragma once
// Split screen in a title whose console build has none: several consoles in one
// program. The runtime and the recompiled title are linked once for each player
// (tools/split_copies.py renames every symbol of the second copy and on), and each
// copy is a whole console with memory, threads and a renderer of its own. They play
// together over the title's own System Link, which here goes through a queue in
// memory. What a program has one of -- the graphics device, the window, the sound,
// the environment -- the first copy has, and the others borrow it here.
//
//   split.h, split.cpp        in every copy: which one it is, and what it does
//                             otherwise than a console alone
//   split_shared.h, .cpp      once in the program: what the copies meet in
//
// MW2_SPLIT=<2-4>: the players; unset or 1, nothing here does anything.
#include <cstdint>
#include <filesystem>
#include <memory>

struct PPCContext;

namespace online { class Transport; }

namespace split
{
    int Index();                         // 0 the first player's console, 1 the second's...
    void Settle();                       // the settings are read
    int Players();                       // 1 without split screen
    inline bool On() { return Players() > 1; }
    // The controller a console's first user holds; -1 for the users it has not got.
    int Controller(uint32_t user);
    // Under the saves folder, where this console keeps its own.
    std::filesystem::path Saves(const std::filesystem::path& root);
    std::unique_ptr<online::Transport> MakeTransport();
    // Once a frame on the title's main thread: a console after the first presses its
    // way to the menu and joins the first one's lobby, and again whenever it is out of it.
    void Frame(PPCContext& ctx, uint8_t* base);
    bool InMatch();                      // the map loaded is one to play on, not the menus'
    bool Joined();                       // in the first one's lobby or its match: the pad is the player's
    uint16_t Buttons();                  // what Frame is pressing now
    // The first console's start is through: the others start beside it.
    void StartOthers(int argc, char** argv);
}
