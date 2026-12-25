// What the consoles of a split screen meet in (split_shared.h).
#include "split_shared.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <iterator>
#include <map>
#include <string>
#include <thread>
#include <vector>
#include <pthread.h>

namespace
{
    constexpr int kMost = 4;
    struct Packet { int from; std::vector<uint8_t> bytes; };
    struct Console
    {
        std::mutex lock;
        std::condition_variable wake;
        AwSplitPicture newest{}, shown{}, before{};
        uint64_t free = 0;              // the last picture the window is through with
        std::deque<Packet> packets;
        std::vector<float> sound;       // a ring of what the first console has not mixed yet
        size_t soundAt = 0, soundHeld = 0;
        bool soundOn = false;
        std::map<std::string, std::string> environment;
        bool environmentMade = false;
    } g_console[kMost];

    using Clock = std::chrono::steady_clock;
    std::mutex g_earsLock;
    struct Ears { uint32_t client; float at[3]; Clock::time_point heard; } g_ears[kMost]{};
    struct Said { uint32_t sound; int index; Clock::time_point when; } g_said[32]{};
    unsigned g_saidAt = 0;

    std::mutex g_deviceLock, g_queue;
    AwSplitDevice g_device{};
    uint32_t g_windowWidth = 0, g_windowHeight = 0;
    void* g_cache = nullptr;
    uint8_t* g_memory = nullptr;
    std::atomic<int> g_players{ 0 };
    int g_argc = 0;
    char** g_argv = nullptr;
}

extern "C"
{
    __attribute__((weak)) int p2_aw_split_run(int, char**);
    __attribute__((weak)) int p3_aw_split_run(int, char**);
    __attribute__((weak)) int p4_aw_split_run(int, char**);

    int aw_split_players()
    {
        if (const int kept = g_players.load(std::memory_order_relaxed)) return kept;
        const char* value = std::getenv("MW2_SPLIT");
        const int asked = value ? std::atoi(value) : 1;
        const int copies = !p2_aw_split_run ? 1 : !p3_aw_split_run ? 2 : !p4_aw_split_run ? 3 : 4;
        return asked < 1 ? 1 : asked > copies ? copies : asked;
    }
    void aw_split_settle() { g_players.store(aw_split_players()); }

    void aw_split_give_instance(void* instance) { std::lock_guard g(g_deviceLock); g_device.instance = instance; }
    void aw_split_give_device(void* physical, void* device, uint32_t family)
    {
        std::lock_guard g(g_deviceLock);
        g_device.physical = physical;
        g_device.device = device;
        g_device.family = family;
    }
    void aw_split_give_cache(void* cache) { std::lock_guard g(g_deviceLock); g_cache = cache; }
    void* aw_split_cache() { std::lock_guard g(g_deviceLock); return g_cache; }
    void aw_split_give_memory(uint8_t* base) { std::lock_guard g(g_deviceLock); g_memory = base; }

    // Where one block holds every console's address space (the Switch 2). Of its 4 GB a console
    // uses 82000000 to C0000000, and three places more: the graphics and sound chips' registers
    // (7FC80000 to 80000000, written every frame), and the first pages, which the title reads
    // through null pointers. The next console begins a gigabyte and 8 MB up: its registers come
    // after the last one's memory, and its first pages where the title has nothing (the third's
    // and the fourth's in the 32 MB below another's image). A gigabyte alone, once, put the
    // second's registers into the first's physical memory.
    constexpr size_t kSplitStep = (size_t(1) << 30) + (size_t(8) << 20);
    constexpr size_t kSplitEnd = 0xC0000000u;
    size_t aw_split_memory_size()
    {
        const size_t all = kSplitEnd + size_t(aw_split_players() - 1) * kSplitStep;
        return all < (size_t(1) << 32) ? size_t(1) << 32 : all;
    }
    uint8_t* aw_split_memory(int index)
    {
        std::lock_guard g(g_deviceLock);
        return g_memory ? g_memory + size_t(index) * kSplitStep : nullptr;
    }

    // Four consoles took 6 GB of the 8.5 there are, and the program ended while the others compiled their
    // shaders. Of that, 2 GB lie below the first console's image, where only the first pages of it and of the
    // second are read, and each console has 416 MB for the title's heap: a match of zombies touches 14.
    constexpr uint32_t kSplitHeapEnd = 0x8C000000u;
    uint32_t aw_split_heap_end() { return aw_split_players() > 2 ? kSplitHeapEnd : 0xA0000000u; }
    bool aw_split_unused(int which, size_t* from, size_t* to)
    {
        const int players = aw_split_players();
        constexpr size_t kFirstPages = size_t(2) << 20;
        if (players < 3 || which < 0 || which >= players + 2) return false;
        *from = which == 0 ? kFirstPages : which == 1 ? kSplitStep + kFirstPages : size_t(which - 2) * kSplitStep + kSplitHeapEnd;
        *to = which == 0 ? kSplitStep : which == 1 ? 0x7FC00000u : size_t(which - 2) * kSplitStep + 0xA0000000u;
        return true;
    }

    static std::atomic<bool> g_ending{ false }, g_ended{ false };
    static thread_local bool t_ending = false;
    bool aw_split_ending()
    {
        if (!g_ending.exchange(true)) return t_ending = true;
        // The thread that is writing, met again on its way out: nothing to wait for.
        for (int i = 0; !t_ending && !g_ended.load() && i < 80; i++) std::this_thread::sleep_for(std::chrono::milliseconds(50));
        return false;
    }
    void aw_split_ended() { g_ended.store(true); }

    static std::atomic<int> g_threadCount{ 0 };
    static std::atomic<unsigned> g_threadRefused{ 0 };
    int aw_split_threads(int more, unsigned refused)
    {
        if (refused) g_threadRefused.store(refused);
        return g_threadCount.fetch_add(more) + more;
    }
    unsigned aw_split_threads_refused() { return g_threadRefused.load(); }

    void* aw_split_instance() { std::lock_guard g(g_deviceLock); return g_device.instance; }
    void* aw_split_device() { std::lock_guard g(g_deviceLock); return g_device.device; }
    std::mutex* aw_split_queue_mutex() { return &g_queue; }

    void aw_split_show(int index, AwSplitPicture picture)
    {
        Console& c = g_console[index];
        std::lock_guard g(c.lock);
        c.newest = picture;
    }

    bool aw_split_take(int index, AwSplitPicture* picture)
    {
        Console& c = g_console[index];
        std::lock_guard g(c.lock);
        if (c.newest.serial > c.shown.serial) c.shown = c.newest;
        *picture = c.shown;
        return c.shown.image != nullptr;
    }

    void aw_split_taken(int index)
    {
        Console& c = g_console[index];
        std::lock_guard g(c.lock);
        // The one shown may be copied again for the next blank; all before it are free.
        if (c.shown.serial && c.shown.serial - 1 > c.free) { c.free = c.shown.serial - 1; c.wake.notify_all(); }
    }

    void aw_split_window(uint32_t width, uint32_t height)
    {
        std::lock_guard g(g_deviceLock);
        g_windowWidth = width;
        g_windowHeight = height;
    }

    // Two players: one above the other. Three and four: a quarter each, by rows.
    bool aw_split_tile(int index, int32_t* x, int32_t* y, uint32_t* width, uint32_t* height)
    {
        std::lock_guard g(g_deviceLock);
        if (!g_windowWidth || !g_windowHeight) return false;
        if (!x) return true;
        const int columns = aw_split_players() > 2 ? 2 : 1;
        constexpr uint32_t kGap = 4;            // between two pictures
        *width = columns == 2 ? (g_windowWidth - kGap) / 2 : g_windowWidth;
        *height = (g_windowHeight - kGap) / 2;
        *x = int32_t((index % columns) * (*width + kGap));
        *y = int32_t((index / columns) * (*height + kGap));
        return true;
    }

    bool aw_split_wait(int index, uint64_t serial, unsigned milliseconds)
    {
        Console& c = g_console[index];
        std::unique_lock g(c.lock);
        return c.wake.wait_for(g, std::chrono::milliseconds(milliseconds), [&] { return c.free >= serial; });
    }

    void aw_split_send(int from, int to, const void* bytes, size_t size)
    {
        for (int i = 0; i < aw_split_players(); i++)
        {
            if (i == from || (to >= 0 && i != to)) continue;
            Console& c = g_console[i];
            std::lock_guard g(c.lock);
            if (c.packets.size() >= 4096) c.packets.pop_front();   // nobody reads: as a network loses them
            const auto* b = static_cast<const uint8_t*>(bytes);
            c.packets.push_back({ from, { b, b + size } });
        }
    }

    long aw_split_receive(int index, void* bytes, size_t size, int* from)
    {
        Console& c = g_console[index];
        std::lock_guard g(c.lock);
        if (c.packets.empty()) return -1;
        const Packet packet = std::move(c.packets.front());
        c.packets.pop_front();
        const size_t n = packet.bytes.size() < size ? packet.bytes.size() : size;
        std::memcpy(bytes, packet.bytes.data(), n);
        *from = packet.from;
        return long(n);
    }

    void aw_split_listener(int index, uint32_t client, const float* at)
    {
        std::lock_guard g(g_earsLock);
        g_ears[index] = {};
        if (at) g_ears[index] = { client, { at[0], at[1], at[2] }, Clock::now() };
    }

    bool aw_split_plays(int index, uint32_t entity, const float* at, uint32_t sound)
    {
        const auto now = Clock::now();
        std::lock_guard g(g_earsLock);
        const auto hears = [&](int i) { return g_ears[i].heard != Clock::time_point{} && now - g_ears[i].heard < std::chrono::seconds(10); };
        if (!hears(index)) return index == 0;                       // the menus: the first console's
        for (int i = 0; i < aw_split_players(); i++)
            if (hears(i) && g_ears[i].client == entity) return i == index;
        if (at[0] != 0 || at[1] != 0 || at[2] != 0)
        {
            int nearest = index;
            float least = 0;
            bool first = true;
            for (int i = 0; i < aw_split_players(); i++)
            {
                if (!hears(i)) continue;
                const float x = at[0] - g_ears[i].at[0], y = at[1] - g_ears[i].at[1], z = at[2] - g_ears[i].at[2];
                const float far = x * x + y * y + z * z;
                if (first || far < least) { least = far; nearest = i; first = false; }
            }
            return nearest == index;
        }
        if (entity == 0x3FE) return index == 0;                     // the world's, everywhere: music
        // At no place: the announcer, a jingle, a mark on the interface. Every console is told
        // of the ones for all, within a frame or two of each other.
        for (Said& said : g_said)
            if (said.sound == sound && now - said.when < std::chrono::milliseconds(400)) return said.index == index;
        g_said[g_saidAt++ % std::size(g_said)] = { sound, index, now };
        return true;
    }

    // Two frames are gathered before a console is heard, and again when it has fallen behind;
    // one that runs ahead has its oldest let go.
    void aw_split_sound(int index, const float* samples, size_t count)
    {
        Console& c = g_console[index];
        std::lock_guard g(c.lock);
        constexpr size_t kRoom = 6 * 256 * 8;
        if (c.sound.empty()) c.sound.resize(kRoom);
        if (count > kRoom) return;
        if (c.soundHeld + count > kRoom)
        {
            const size_t over = c.soundHeld + count - kRoom;
            c.soundAt = (c.soundAt + over) % kRoom;
            c.soundHeld -= over;
        }
        for (size_t i = 0; i < count; i++) c.sound[(c.soundAt + c.soundHeld + i) % kRoom] = samples[i];
        c.soundHeld += count;
        if (c.soundHeld >= 2 * count) c.soundOn = true;
    }

    void aw_split_mix(float* samples, size_t count)
    {
        for (int i = 1; i < aw_split_players(); i++)
        {
            Console& c = g_console[i];
            std::lock_guard g(c.lock);
            if (c.soundHeld < count) c.soundOn = false;
            if (!c.soundOn) continue;
            for (size_t k = 0; k < count; k++) samples[k] += c.sound[(c.soundAt + k) % c.sound.size()];
            c.soundAt = (c.soundAt + count) % c.sound.size();
            c.soundHeld -= count;
        }
        for (size_t k = 0; k < count; k++) samples[k] = samples[k] > 1 ? 1 : samples[k] < -1 ? -1 : samples[k];
    }

    // A console after the first has the program's environment but for what it is
    // given for itself: P2_MW2_NAME for the second's MW2_NAME and so on, what it sets
    // itself, and these.
    const char* aw_split_getenv(int index, const char* name)
    {
        Console& c = g_console[index];
        {
            std::lock_guard g(c.lock);
            if (!c.environmentMade)
            {
                c.environmentMade = true;
                auto& e = c.environment;
                e["MW2_SPLIT_INDEX"] = std::to_string(index);
                e["MW2_NO_AUDIO"] = "1";
                e["MW2_WINDOW"] = "0";              // the window is the first console's
                e["MW2_LOG_FILE"] = "";             // and so is the log, which is stderr by now
                e["MW2_CONSOLE"] = "";
                e["MW2_INPUT_SCRIPT"] = "";
                e["MW2_INPUT_LIVE"] = "";
                e["MW2_DUMP_FRAMES"] = "";
                e["MW2_RUN_SECONDS"] = "";
                e["MW2_SHOW_FPS"] = "";
                e["MW2_FINE_TEXTURES"] = "0";       // a part of the window does not show them
                // The first console's list of shaders is read and not written.
                if (const char* shaders = std::getenv("MW2_SHADER_CACHE"))
                {
                    e["MW2_SHADER_MORE"] = shaders;
                    e["MW2_SHADER_CACHE"] = std::string(shaders) + ".player" + std::to_string(index + 1);
                }
                e["MW2_NAME"] = "Player " + std::to_string(index + 1);
            }
            char own[96];
            std::snprintf(own, sizeof own, "P%d_%s", index + 1, name);
            if (const char* value = std::getenv(own)) return value;
            if (const auto at = c.environment.find(name); at != c.environment.end())
                return at->second.empty() ? nullptr : at->second.c_str();
        }
        return std::getenv(name);
    }

    int aw_split_setenv(int index, const char* name, const char* value, int overwrite)
    {
        if (!overwrite && aw_split_getenv(index, name)) return 0;
        std::lock_guard g(g_console[index].lock);
        g_console[index].environment.insert_or_assign(name, value);
        return 0;
    }

    void aw_split_start(int argc, char** argv)
    {
        g_argc = argc;
        g_argv = argv;
        static const AwSplitRun runs[] = { p2_aw_split_run, p3_aw_split_run, p4_aw_split_run };
        for (int i = 1; i < aw_split_players(); i++)
        {
            pthread_attr_t attributes;
            pthread_attr_init(&attributes);
            pthread_attr_setstacksize(&attributes, 32u << 20);   // as the first console's
            pthread_t thread;
            if (pthread_create(&thread, &attributes, [](void* run) -> void* {
                    reinterpret_cast<AwSplitRun>(run)(g_argc, g_argv);
                    return nullptr;
                }, reinterpret_cast<void*>(runs[i - 1])) == 0)
                pthread_detach(thread);
        }
    }

    // The names the second copy and on have for getenv and setenv.
    char* p2_getenv(const char* name) { return const_cast<char*>(aw_split_getenv(1, name)); }
    char* p3_getenv(const char* name) { return const_cast<char*>(aw_split_getenv(2, name)); }
    char* p4_getenv(const char* name) { return const_cast<char*>(aw_split_getenv(3, name)); }
    int p2_setenv(const char* n, const char* v, int o) { return aw_split_setenv(1, n, v, o); }
    int p3_setenv(const char* n, const char* v, int o) { return aw_split_setenv(2, n, v, o); }
    int p4_setenv(const char* n, const char* v, int o) { return aw_split_setenv(3, n, v, o); }
}
