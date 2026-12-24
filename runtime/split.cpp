// One console of a split screen (split.h). In every copy.
#include <ppc_recomp_shared.h>
#include "split.h"
#include "split_shared.h"
#include "title.h"
#include "diagnostics.h"
#include "env.h"
#include "guest.h"
#include "guest_memory.h"
#include "log.h"
#include "run.h"
#include "online/transport.h"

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

bool split::Joined() { return !g_index || State(1) != 0; }

void split::Frame(PPCContext& ctx, uint8_t* base)
{
    if (!On()) return;
    using namespace std::chrono_literals;
    const auto now = std::chrono::steady_clock::now();
    static uint32_t party = ~0u, lobby = ~0u;
    static auto next = now + 3s;
    if (party != State(0) || lobby != State(1))
    {
        party = State(0);
        lobby = State(1);
        LOGI("split: console %d: party %u, lobby %u", g_index + 1, party, lobby);
        next = now + 2s;
    }
    if (!g_index) return;                       // the first console is played by hand
    if (g_pressing && now - g_pressFrom > 200ms && g_polls >= 4) g_pressing = false;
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
bool split::Joined() { return true; }
#endif
