// The pictures of a Bink movie, whole: movie_planes.h has why.
#include "movie_planes.h"
#include <ppc_recomp_shared.h>
#include "env.h"
#include "guest.h"
#include "guest_memory.h"
#include "log.h"
#include "title.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <mutex>
#include <shared_mutex>
#include <vector>

#ifdef T_Bink_StartFrame
namespace
{
    // One movie at a time, as the title plays them; two sets of three planes.
    struct Plane { uint32_t address = 0, bytes = 0; size_t at = 0; };
    constexpr uint32_t kSets = 2;
    Plane g_planes[kSets * 3];
    std::atomic<bool> g_any{ false };       // a movie has planes: what other reads ask
    std::vector<uint8_t> g_copy;
    bool g_decoding = false;                // the copy stands for the planes
    uint32_t g_buffers = 0;                 // the BINKFRAMEBUFFERS the title registered
    std::shared_mutex g_lock;               // over all of it

    uint32_t Word(uint32_t at)
    {
        uint32_t word;
        std::memcpy(&word, guest::Base() + guest::Fold(at), sizeof word);
        return __builtin_bswap32(word);
    }

    bool On()
    {
        static const bool on = !env::Text("MW2_MOVIE_COPY") || env::Flag("MW2_MOVIE_COPY");
        return on;
    }

    // BINKFRAMEBUFFERS: how many sets, the planes' width and height (that of
    // brightness, then that of colour), which set is next, then for each set
    // its planes, each {allocate, address, bytes a row}: brightness, two of
    // colour, alpha. Anything that does not read so is left alone.
    void TakePlanes()
    {
        if (!g_buffers) return;
        const uint32_t sets = Word(g_buffers);
        const uint32_t rows[2] = { Word(g_buffers + 8), Word(g_buffers + 16) };
        if (!sets || sets > kSets) return;
        Plane planes[kSets * 3];
        size_t total = 0;
        for (uint32_t i = 0; i < sets * 3; i++)
        {
            const uint32_t plane = g_buffers + 24 + (i / 3) * 48 + (i % 3) * 12;
            const uint32_t va = Word(plane + 4), pitch = Word(plane + 8), height = rows[i % 3 ? 1 : 0];
            const uint32_t folded = uint32_t(guest::Fold(va));
            if (!va || pitch < 16 || pitch > 4096 || !height || height > 2304 ||
                folded < guest::kPhysicalBase || folded >= guest::kPhysicalEnd)
                return;
            planes[i].address = folded - guest::kPhysicalBase;
            // To the end of its last page, which is what the title moves.
            planes[i].bytes = std::min((pitch * height + 4095) & ~4095u, guest::kPhysicalEnd - folded);
            planes[i].at = total;
            total += planes[i].bytes;
        }
        if (g_copy.size() < total) g_copy.resize(total);
        for (uint32_t i = 0; i < sets * 3; i++)
        {
            if (g_planes[i].address != planes[i].address || g_planes[i].bytes != planes[i].bytes)
                LOGI("movies: set %u plane %u at %08X, %u bytes: moved whole out of a copy while a picture is decoded",
                     i / 3, i % 3, planes[i].address, planes[i].bytes);
            std::memcpy(g_copy.data() + planes[i].at, guest::Base() + guest::kPhysicalBase + planes[i].address,
                        planes[i].bytes);
        }
        std::copy(std::begin(planes), std::end(planes), std::begin(g_planes));
        g_any.store(true, std::memory_order_release);
        g_decoding = true;
    }
}

movies::Reading::Reading(uint32_t physicalAddress, uint32_t bytes)
{
    if (!g_any.load(std::memory_order_acquire)) return;
    g_lock.lock_shared();
    for (const Plane& plane : g_planes)
        if (plane.bytes && physicalAddress >= plane.address && physicalAddress < plane.address + plane.bytes &&
            uint64_t(physicalAddress) + bytes <= uint64_t(plane.address) + plane.bytes)
        {
            held = true;
            if (!g_decoding) return;
            copy = g_copy.data() + plane.at + (physicalAddress - plane.address);
            // How often the title was already over the set: what would have
            // been moved half made.
            if (std::memcmp(copy, guest::Base() + guest::kPhysicalBase + physicalAddress, bytes) == 0) return;
            static std::atomic<uint32_t> late{ 0 };
            const uint32_t so = late.fetch_add(1, std::memory_order_relaxed) + 1;
            if (so == 1 || so % 256 == 0)
                LOGI("movies: %u move(s) of a plane came while it was decoded over, and were made out of the copy", so);
            return;
        }
    g_lock.unlock_shared();
}

movies::Reading::~Reading()
{
    if (held) g_lock.unlock_shared();
}

// (movie, the title's frame buffers)
GUEST_HOOK(T_Bink_RegisterBuffers)
{
    const uint32_t buffers = ctx.r4.u32;
    GUEST_ORIG(T_Bink_RegisterBuffers)(ctx, base);
    std::unique_lock lock(g_lock);
    g_decoding = false;
    g_any.store(false, std::memory_order_relaxed);
    std::fill(std::begin(g_planes), std::end(g_planes), Plane{});
    g_buffers = buffers;
}

// Starts a picture's decode on Bink's two threads and returns.
GUEST_HOOK(T_Bink_StartFrame)
{
    if (On())
    {
        std::unique_lock lock(g_lock);
        if (!g_decoding) TakePlanes();
    }
    GUEST_ORIG(T_Bink_StartFrame)(ctx, base);
}

// (movie, microseconds): nonzero once the picture is decoded.
GUEST_HOOK(T_Bink_WaitFrame)
{
    GUEST_ORIG(T_Bink_WaitFrame)(ctx, base);
    if (!ctx.r3.u32) return;
    std::unique_lock lock(g_lock);
    g_decoding = false;
}
#else
movies::Reading::Reading(uint32_t, uint32_t) {}
movies::Reading::~Reading() {}
#endif
