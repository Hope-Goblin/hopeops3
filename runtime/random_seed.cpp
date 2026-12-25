#include "random_seed.h"
#include "env.h"
#include "split.h"

#include <atomic>
#include <chrono>
#include <random>

uint32_t RandomSeed()
{
    static std::atomic<uint64_t> asked{ 0 };
    uint64_t seed = 0;
#ifndef __SWITCH__
    // MW2_SAME_RANDOM: as if the system had no random numbers, to test what is left.
    if (!env::Text("MW2_SAME_RANDOM")) seed = (uint64_t(std::random_device{}()) << 32) | std::random_device{}();
#endif
    // The Switch has only these (libnx's randomGet asks the kernel, which is not worth the risk
    // under kaiHEN). The clocks, which of the consoles in the program this is, and how often it asked: enough
    // to tell any two apart should the system's numbers repeat.
    seed ^= uint64_t(std::chrono::steady_clock::now().time_since_epoch().count()) * 0x9E3779B97F4A7C15ull;
    seed ^= uint64_t(std::chrono::system_clock::now().time_since_epoch().count()) * 0xC2B2AE3D27D4EB4Full;
    seed += (uint64_t(split::Index()) << 56) + ++asked;
    seed = (seed ^ (seed >> 30)) * 0xBF58476D1CE4E5B9ull;   // splitmix64
    seed = (seed ^ (seed >> 27)) * 0x94D049BB133111EBull;
    return uint32_t((seed ^ (seed >> 31)) >> 16);
}
