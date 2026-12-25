// One console of a split screen (split.h). In every copy.
#include <ppc_recomp_shared.h>
#include "split.h"
#include "split_shared.h"
#include "title.h"
#include "diagnostics.h"
#include "env.h"
#include "guest.h"
#include "guest_memory.h"
#include "crash.h"
#include "log.h"
#include "run.h"
#include "online/transport.h"
#if defined(MW2_SWITCH2)
extern "C" {
#include <switch2/memory/heap.h>
}
#endif

#include <chrono>
#include <cstring>


namespace
{
    int g_index = 0;
}

// What the program starts a copy after the first by: the name tells it which it is.
extern "C" int aw_split_run(int argc, char** argv)
{
    // The copy's own number: asked through the environment, which is its own.
    g_index = int(env::Number("MW2_SPLIT_INDEX"));
    LOGI("split: console %d of %d starts", g_index + 1, split::Players());
    return mw2::Run(argc, argv);
}

int split::Index() { return g_index; }
void split::Settle() { if (!g_index) aw_split_settle(); }
int split::Players() { return aw_split_players(); }

int split::Controller(uint32_t user)
{
    if (!On()) return int(user);
    return user == 0 ? g_index : -1;
}

std::filesystem::path split::Saves(const std::filesystem::path& root)
{
    return g_index ? root / ("player" + std::to_string(g_index + 1)) : root;
}

void split::StartOthers(int argc, char** argv)
{
    if (On() && !g_index) aw_split_start(argc, argv);
}

namespace
{
    // The players' addresses are made up: 127.0.0.1 and a port for each.
    constexpr uint64_t kFirst = (uint64_t(0x7F000001) << 16) | 4001;

    class Memory final : public online::Transport
    {
    public:
        bool Open() override { return true; }
        const char* Name() const override { return "split"; }
        uint64_t LocalId() const override { return kFirst + uint64_t(split::Index()); }
        bool SendTo(uint64_t peer, const void* bytes, size_t size) override
        {
            if (peer < kFirst || peer >= kFirst + uint64_t(split::Players())) return false;
            aw_split_send(split::Index(), int(peer - kFirst), bytes, size);
            return true;
        }
        bool SendAll(const void* bytes, size_t size) override
        {
            aw_split_send(split::Index(), -1, bytes, size);
            return true;
        }
        long Next(void* bytes, size_t size, uint64_t& from) override
        {
            int sender = 0;
            const long got = aw_split_receive(split::Index(), bytes, size, &sender);
            from = kFirst + uint64_t(sender);
            return got;
        }
    };
}

std::unique_ptr<online::Transport> split::MakeTransport() { return std::make_unique<Memory>(); }

#if defined(BO3_TITLE) && defined(BO3_TITLE_ZM)
namespace
{
    // The title's list of the games it hears on the network (Find LAN Game): a count,
    // then entries of 560 bytes; and what its menus fill it and join one with.
    constexpr uint32_t kGames = 0x847FD780, kGameEntries = kGames + 8;
    constexpr uint32_t kSessions = 0x847F0C70, kSessionBytes = 2696;   // the lobbies it is in: the party, then the game's

    uint32_t Word(uint32_t address)
    {
        uint32_t v;
        std::memcpy(&v, guest::Base() + address, 4);
        return __builtin_bswap32(v);
    }

    std::chrono::steady_clock::time_point g_pressFrom{};
    bool g_pressing = false;
    bool g_byHand = false;              // the first console has been to its lobby
    bool g_menu = false;                // and is on its way there from the menu: the pad waits
    int g_polls = 0;                    // times the title has read it: it may run slowly

    void Call(PPCFunc* function, PPCContext& ctx, uint8_t* base, uint32_t a, uint32_t b)
    {
        const PPCContext saved = ctx;
        ctx.r1.u64 = (saved.r1.u32 - 0x400) & ~0xFu;
        ctx.r3.u64 = a;
        ctx.r4.u64 = b;
        function(ctx, base);
        ctx = saved;
    }
}

namespace
{
    // 0 for none, as the interface's IsLobbyActive has it.
    uint32_t State(int session) { return Word(kSessions + uint32_t(session) * kSessionBytes + 56); }
}

// What an error of the interface's scripts says: the title shows a number made of it.
GUEST_HOOK(T_Lua_Failed)
{
    const uint32_t state = ctx.r4.u32, top = state ? Word(state + 36) - 8 : 0;
    if (state && top >= Word(state + 40))
    {
        const PPCContext saved = ctx;
        ctx.r1.u64 = (saved.r1.u32 - 0x400) & ~0xFu;
        ctx.r3.u64 = state;
        ctx.r4.u64 = top;
        ctx.r5.u64 = 0;
        GUEST_FUNC(T_Lua_ToString)(ctx, base);
        const uint32_t text = ctx.r3.u32;
        ctx = saved;
        if (text) LOGW("lua: %.900s", reinterpret_cast<const char*>(base + text));
    }
    GUEST_ORIG(T_Lua_Failed)(ctx, base);
}

// What the title's thread tells the sound's (SND_COMMAND_*). With several consoles in one
// room each sound is one console's to play (split_shared.h); the music, the ambience and what
// loops at a place stay the first one's.
namespace
{
    constexpr uint32_t kPlay = 2, kListener = 8, kFreePlayback = 56;
    constexpr uint32_t kFirstOnly[] = { 23, 25, 41, 44, 45, 46, 49, 57 };   // loops and lines at a place, music, rooms
    constexpr uint32_t kBack = 0x82CBA638;                              // the queue the sound's thread answers in

    void Floats(uint32_t address, float (&out)[3])
    {
        for (int i = 0; i < 3; i++) { const uint32_t v = Word(address + 4 * uint32_t(i)); std::memcpy(&out[i], &v, 4); }
    }
}
GUEST_HOOK(T_Snd_Queue)
{
    const uint32_t command = ctx.r4.u32, data = ctx.r6.u32;
    static const bool every = diag::Flag("MW2_SPLIT_SOUND_ALL");   // each console plays all it has
    if (split::On() && data && !every)
    {
        float at[3];
        static const bool traceAll = diag::Flag("MW2_SPLIT_SOUND_TRACE");
        if (traceAll && command != kPlay && command != kListener && command != 21 && command != 22 && command != 32 && command != 52 && command != 59)
        {
            char line[300]; int n = 0;
            for (uint32_t i = 0; i < ctx.r5.u32 && i < 80; i += 4) n += std::snprintf(line + n, sizeof line - size_t(n), " %08X", Word(data + i));
            LOGI("sndc %d: cmd %u size %u:%s", g_index + 1, command, ctx.r5.u32, n ? line : "");
        }
        if (command == kListener)
        {
            Floats(data + 40, at);
            aw_split_listener(g_index, Word(data) >> 20, split::InMatch() ? at : nullptr);
        }
        else if (command == kPlay)
        {
            Floats(data + 16, at);
            static const bool trace = diag::Flag("MW2_SPLIT_SOUND_TRACE");
            const bool plays = aw_split_plays(g_index, Word(data + 8) >> 20, at, Word(data + 40));
            if (trace) LOGI("snd %d: %s %03X id %X %08X at %.0f %.0f %.0f", g_index + 1, plays ? "plays" : "leaves", Word(data + 8) >> 20, Word(data),
                            Word(data + 40), at[0], at[1], at[2]);
            if (!plays)
            {
                // What waits for it to end is told that it has.
                if (const uint32_t playback = Word(data))
                {
                    const PPCContext saved = ctx;
                    const uint32_t cell = (saved.r1.u32 - 0x100) & ~0xFu, v = __builtin_bswap32(playback);
                    std::memcpy(base + cell, &v, 4);
                    ctx.r1.u64 = (saved.r1.u32 - 0x400) & ~0xFu;
                    ctx.r3.u64 = kBack;
                    ctx.r4.u64 = kFreePlayback;
                    ctx.r5.u64 = 4;
                    ctx.r6.u64 = cell;
                    ctx.r7.u64 = 1;
                    GUEST_ORIG(T_Snd_Queue)(ctx, base);
                    ctx = saved;
                }
                ctx.r3.u64 = 1;
                return;
            }
        }
        else if (g_index)
            for (const uint32_t first : kFirstOnly)
                if (command == first) { ctx.r3.u64 = 1; return; }
    }
    GUEST_ORIG(T_Snd_Queue)(ctx, base);
}

bool split::InMatch()
{
    const uint32_t name = Word(0x84122690);   // the map being played: zm_factory, mp_sector, core_frontend
    return (name >> 8) == 0x7A6D5F || (name >> 8) == 0x6D705F;
}
bool split::Joined() { return g_index ? State(1) != 0 : !g_menu; }

void split::Frame(PPCContext& ctx, uint8_t* base)
{
    if (!On()) return;
    using namespace std::chrono_literals;
    const auto now = std::chrono::steady_clock::now();
    static uint32_t party = ~0u, lobby = ~0u;
#if defined(MW2_SWITCH2)
    // What several consoles run out of first.
    static auto counted = now - 10s;
    if (!g_index && now - counted >= 10s)
    {
        counted = now;
        LOGI("split: %llu MB of the heap free, %d threads, last refused %x", (unsigned long long)(heapGetFreeSize() >> 20),
             aw_split_threads(0, 0), aw_split_threads_refused());
    }
#endif
    static auto next = now + 3s, arrived = now;
    if (party != State(0) || lobby != State(1))
    {
        party = State(0);
        lobby = State(1);
        LOGI("split: console %d: party %u, lobby %u", g_index + 1, party, lobby);
        if (lobby == 2) crash::StartRecorder();
        next = now + 2s;
    }
    if (g_pressing && now - g_pressFrom > 200ms && g_polls >= 4) g_pressing = false;
    // The first console too goes to its lobby by itself, once: under the menu's Play is
    // Multiplayer, the disc's other program, which has no split screen, and choosing it ends
    // every console here. From the lobby on it is played by hand.
    if (!g_index)
    {
        if (lobby || (party && now - arrived > 15s)) g_byHand = true;
        if (!party) arrived = now;
        g_menu = party && !g_byHand;
        if (g_byHand || now < next) return;
        g_pressing = true;                      // "Press A to start", then Play
        g_polls = 0;
        g_pressFrom = now;
        next = now + (party ? 4s : 2s);
        return;
    }
    if (lobby || now < next) return;
    if (!party)
    {
        // "Press A to start", and on a first start the brightness and the safe area.
        g_pressing = true;
        g_polls = 0;
        g_pressFrom = now;
        next = now + 2s;
        return;
    }
    if (const uint32_t games = Word(kGames); games && games < 64)
    {
        LOGI("split: console %d joins the first one's lobby", g_index + 1);
        Call(GUEST_FUNC(T_Lobby_JoinListed), ctx, base, 0, kGameEntries);
        next = now + 45s;                       // asking again while it is on its way undoes it
        return;
    }
    Call(GUEST_FUNC(T_Lobby_FindLocal), ctx, base, 0, 1);
    next = now + 2s;
}

uint16_t split::Buttons() 
{
    if (!g_pressing) return 0;
    g_polls++;
    return 0x1000;   // A
}
#else
void split::Frame(PPCContext&, uint8_t*) {}
uint16_t split::Buttons() { return 0; }
bool split::InMatch() { return true; }
bool split::Joined() { return true; }
#endif
