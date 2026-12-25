#pragma once
// A number to start a generator from, another every time it is asked for.
// std::random_device is not that on the Switch: newlib's gives the same numbers
// in every run, so that every console, and every player's in split screen, had
// the same identity and took the others' messages for its own.
#include <cstdint>
uint32_t RandomSeed();
