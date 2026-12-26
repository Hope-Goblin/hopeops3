// Kino der Toten beside The Giant.
//
// The map in <game>/mods/maps (zm_factory.ff and zm_factory_patch.ff) is Black
// Ops' theatre made over in The Giant's zone: to the title, to its scripts and
// its interface it is zm_factory, by a hundred names. So it keeps that name
// everywhere but in the menus, and what a player chooses is which of the two
// sets of files the name stands for:
//
//   - the menus' table of The Giant's pack (the maptable asset
//     maptable_zm_dlc0) is given a second entry, zm_kino, with a name, a
//     description and a picture of its own; the lobby lists it, keeps it and
//     shows it as it does any other;
//   - where a match is started by that name -- the lobby's start of one, and
//     the `map` command it ends in -- the title is handed zm_factory instead,
//     and the package's files give way to those of mods/maps
//     (kernel::LooseMaps) until The Giant is started by its own;
//   - while it is on, The Giant's entry carries the theatre's name and
//     picture, for the loading screen and what else asks by the map's name.
//     Its film is The Giant's story, and is left out.
//
// The two pictures are in mods/maps/zm_kino.pictures: for each, its name, its
// size in texels, its bytes, then DXT1 blocks as the console's tiled textures
// lie. Without the file The Giant's stand. The theatre's textures at the size
// Black Ops has them, too many for the console's memory, are in
// zm_kino.textures (gpu/texture_replace.h, OpenPack).
#include <ppc_recomp_shared.h>
#include "title.h"

#if defined(BO3_TITLE) && defined(BO3_TITLE_ZM)
#include "guest.h"
#include "guest_memory.h"
#include "env.h"
#include "log.h"
#include "kernel/kernel.h"
#include "kernel/volume.h"
#include "gpu/memory_watch.h"
#include "gpu/texture_replace.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace
{
    constexpr uint32_t kImageType = 9, kMapTableType = 91;
    constexpr uint32_t kEntryBytes = 0x84, kImageBytes = 0x58;
    // A map's entry: its name, then the interface's strings and pictures.
    constexpr uint32_t kName = 0x00, kIndex = 0x04, kTitle = 0x08, kTitleCaps = 0x0C, kDescription = 0x14,
                       kPlace = 0x20, kPreview = 0x2C, kLoading = 0x30, kFilm = 0x44;
    constexpr uint32_t kCurrent = 0x84122690;   // the map being played, by name (Engine.GetCurrentMap)
    constexpr char kTheirs[] = "zm_factory", kOurs[] = "zm_kino";
    constexpr char kPreviewName[] = "img_mapvote_zm_kino", kLoadingName[] = "img_loadscreen_zm_kino";

    uint8_t* At(uint32_t address) { return guest::Base() + guest::Fold(address); }
    const char* Text(uint32_t address) { return address ? reinterpret_cast<const char*>(At(address)) : ""; }
    uint32_t Load(uint32_t address) { uint32_t v; std::memcpy(&v, At(address), 4); return __builtin_bswap32(v); }
    void Store(uint32_t address, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(At(address), &v, 4); }
    bool Is(uint32_t address, const char* text) { return address && !std::strcmp(Text(address), text); }

    uint32_t String(const char* text)
    {
        const uint32_t size = uint32_t(std::strlen(text)) + 1, at = kernel::AllocateGuest(size, 16);
        if (at) std::memcpy(At(at), text, size);
        return at;
    }

    struct Picture { uint32_t name = 0, width = 0, height = 0, bytes = 0, pixels = 0, header = 0; };
    Picture g_pictures[2];          // the menus', the loading screen's
    uint32_t g_entries = 0;         // the two entries: The Giant's, ours
    uint8_t g_giant[kEntryBytes];   // The Giant's as the title has it
    bool g_on = false;

    // The files are there, and the player has not put the feature off.
    bool Present()
    {
        static const bool present = (!env::Text("MW2_KINO") || env::Flag("MW2_KINO")) && kernel::HaveLooseMap("zm_factory.ff");
        return present;
    }

    void ReadPictures()
    {
        static bool done = false;
        if (done) return;
        done = true;
        const std::filesystem::path path = kernel::LooseMapFolder() / "zm_kino.pictures";
        std::FILE* const file = std::fopen(path.string().c_str(), "rb");
        if (!file) { LOGI("kino: no %s: The Giant's pictures stand for it", path.string().c_str()); return; }
        for (Picture& picture : g_pictures)
        {
            char name[64]{};
            uint32_t sizes[3]{};
            if (std::fread(name, sizeof name, 1, file) != 1 || std::fread(sizes, sizeof sizes, 1, file) != 1 ||
                name[63] || !sizes[0] || sizes[0] > 2048 || !sizes[1] || sizes[1] > 2048 || sizes[2] > (4u << 20))
                break;
            const uint32_t pixels = kernel::AllocatePhysical((sizes[2] + 0xFFF) & ~0xFFFu, 4096);
            if (!pixels) break;
            gpu::watch::WillWrite(pixels, sizes[2]);
            const bool whole = std::fread(At(pixels), sizes[2], 1, file) == 1;
            gpu::watch::Wrote(pixels, sizes[2]);
            if (!whole) break;
            picture = { String(name), sizes[0], sizes[1], sizes[2], pixels, 0 };
        }
        std::fclose(file);
    }

    // An image asset of ours out of one of the title's, which is what the
    // loader has made of it: the texture's header with our size, format and
    // memory, all of it there and no mip levels.
    uint32_t ImageLike(uint32_t theirs, Picture& picture)
    {
        if (!picture.pixels) return 0;
        if (!picture.header) picture.header = kernel::AllocateGuest(kImageBytes, 16);
        const uint32_t at = picture.header;
        if (!at) return 0;
        std::memcpy(At(at), At(theirs), kImageBytes);
        const uint32_t pitch = (picture.width + 127) & ~127u;
        Store(at, picture.name);
        Store(at + 0x20, 0x80000002u | (pitch / 32) << 22);
        Store(at + 0x24, (picture.pixels & ~0xFFFu) | 0x52);           // DXT1, halves exchanged
        Store(at + 0x28, (picture.width - 1) | (picture.height - 1) << 13);
        Store(at + 0x2C, 0x00000D10);
        Store(at + 0x30, 0);
        Store(at + 0x34, 0x200);
        const uint64_t sizes = 0x0080400000002B01ull | uint64_t(picture.bytes) << 22;
        Store(at + 0x38, uint32_t(sizes >> 32));
        Store(at + 0x3C, uint32_t(sizes));
        Store(at + 0x40, (picture.bytes / 512) << 16 | 0x40);
        Store(at + 0x44, picture.height << 13 | picture.width);
        Store(at + 0x48, picture.pixels);
        Store(at + 0x4C, 0x1A200152);
        Store(at + 0x50, 0);
        Store(at + 0x54, 0);
        return at;
    }

    // The Giant's own entry as the map being played asks for it.
    void Dress()
    {
        if (!g_entries) return;
        std::memcpy(At(g_entries), g_giant, kEntryBytes);
        if (!g_on) return;
        for (const uint32_t field : { kTitle, kTitleCaps, kDescription, kPlace, kPreview, kLoading, kFilm })
            Store(g_entries + field, Load(g_entries + kEntryBytes + field));
    }

    void Extend(uint32_t table)
    {
        if (Load(table + 4) < 1 || !Is(Load(Load(table + 8) + kName), kTheirs)) return;
        const uint32_t theirs = Load(table + 8);
        if (theirs != g_entries)
        {
            std::memcpy(g_giant, At(theirs), kEntryBytes);
            if (!g_entries) g_entries = kernel::AllocateGuest(2 * kEntryBytes, 16);
            if (!g_entries) return;
            const uint32_t ours = g_entries + kEntryBytes;
            std::memcpy(At(ours), g_giant, kEntryBytes);
            Store(ours + kName, String(kOurs));
            Store(ours + kIndex, 1);
            Store(ours + kTitle, String("Kino der Toten"));
            Store(ours + kTitleCaps, String("KINO DER TOTEN"));
            Store(ours + kDescription, String("An abandoned theater in Berlin, and the dead of Group 935 waiting"
                                              " behind the curtain. Find the power and the stage."));
            Store(ours + kPlace, String("Berlin, Germany"));
            if (g_pictures[0].pixels) Store(ours + kPreview, g_pictures[0].name);
            if (g_pictures[1].pixels) Store(ours + kLoading, g_pictures[1].name);
            Store(ours + kFilm, 0);
        }
        Dress();
        Store(table + 8, g_entries);
        Store(table + 4, 2);
        LOGI("kino: Kino der Toten is in the map list beside The Giant");
    }

    void Choose(PPCContext& ctx, uint8_t* base, bool kino)
    {
        if (g_on != kino)
        {
            LOGI("kino: changing to %s", kino ? "Kino der Toten" : "The Giant");
            mw2log::Now();
            // Without this a match of one player shows its film for the whole
            // of the loading, and with none a black screen; with it, the picture.
            // Run here and not queued: the loading screen is made before the
            // queue is next emptied.
            const char* const line = kino ? "set ui_skiploadingmovie 1" : "set ui_skiploadingmovie 0";
            const uint32_t sp = ctx.r1.u32, text = (sp - 0x100) & ~0xFu;
            const PPCContext saved = ctx;
            std::memcpy(At(text), line, std::strlen(line) + 1);
            ctx.r1.u64 = (sp - 0x200) & ~0xFull;
            ctx.r3.u64 = 0;
            ctx.r4.u64 = 0;
            ctx.r5.u64 = text;
            ctx.r6.u64 = 0;
            GUEST_FUNC(T_Cmd_RunLine)(ctx, base);
            ctx = saved;
        }
        if (g_on != kino) LOGI("kino: zm_factory is %s from here on", kino ? "Kino der Toten (mods/maps)" : "The Giant");
        g_on = kino;
        kernel::LooseMaps(kino);
        if (kino) gpu::replace::OpenPack(kernel::LooseMapFolder() / "zm_kino.textures");
        Dress();
        mw2log::Now();
    }
}

// (type, header): an asset a zone brings, registered; the header it is kept as.
GUEST_HOOK(T_DB_AddXAsset)
{
    const uint32_t type = ctx.r3.u32;
    GUEST_ORIG(T_DB_AddXAsset)(ctx, base);
    if ((type != kImageType && type != kMapTableType) || !ctx.r3.u32 || !Present()) return;
    const uint32_t kept = ctx.r3.u32;
    if (type == kMapTableType)
    {
        if (!Is(Load(kept), "maptable_zm_dlc0")) return;
        ReadPictures();
        Extend(kept);
        return;
    }
    const char* const name = Text(Load(kept));
    const int which = !std::strcmp(name, "img_mapvote_zm_factory") ? 0
                    : !std::strcmp(name, "img_loadscreen_zm_factory") ? 1 : -1;
    if (which < 0) return;
    ReadPictures();
    if (const uint32_t ours = ImageLike(kept, g_pictures[which]))
    {
        // In the same zone, and let go with it.
        ctx.r3.u64 = kImageType;
        ctx.r4.u64 = ours;
        GUEST_ORIG(T_DB_AddXAsset)(ctx, base);
        ctx.r3.u64 = kept;
    }
}

// (map, mode): the lobby starts a match.
GUEST_HOOK(T_Lobby_StartMap)
{
    static uint32_t theirs = 0;
    if (Present())
    {
        if (Is(ctx.r3.u32, kOurs))
        {
            if (!theirs) theirs = String(kTheirs);
            Choose(ctx, base, true);
            ctx.r3.u64 = theirs;
        }
        else Choose(ctx, base, false);
    }
    GUEST_ORIG(T_Lobby_StartMap)(ctx, base);
}

// (the `map` command's word): the name in it, in a buffer of the title's.
GUEST_HOOK(T_Map_NameOf)
{
    GUEST_ORIG(T_Map_NameOf)(ctx, base);
    if (!Present() || !Is(ctx.r3.u32, kOurs)) return;
    Choose(ctx, base, true);
    std::memcpy(At(ctx.r3.u32), kTheirs, sizeof kTheirs);
}

// (map): its files are asked for. The host has been through T_Lobby_StartMap by
// now; a player who joined his lobby has only the lobby's name for the map.
GUEST_HOOK(T_Map_LoadFiles)
{
    static uint32_t theirs = 0;
    if (Present() && Is(ctx.r3.u32, kOurs))
    {
        if (!theirs) theirs = String(kTheirs);
        Choose(ctx, base, true);
        ctx.r3.u64 = theirs;
        // The interface makes its HUD by the map's name, and knows no zm_kino's.
        if (Is(kCurrent, kOurs)) std::memcpy(At(kCurrent), kTheirs, sizeof kTheirs);
    }
    GUEST_ORIG(T_Map_LoadFiles)(ctx, base);
}

// (name): whether there is such a map.
GUEST_HOOK(T_Map_Exists)
{
    static uint32_t theirs = 0;
    if (Present() && Is(ctx.r3.u32, kOurs))
    {
        if (!theirs) theirs = String(kTheirs);
        ctx.r3.u64 = theirs;
    }
    // Back in the menus: The Giant's entry is its own again.
    else if (Present() && g_on && Is(ctx.r3.u32, "zm_frontend")) Choose(ctx, base, false);
    GUEST_ORIG(T_Map_Exists)(ctx, base);
}
#endif
