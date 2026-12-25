#pragma once
// What the consoles of a split screen meet in (split.h). One object of the program:
// no copy's, and so C names that no copy renames.
#include <cstddef>
#include <cstdint>
#include <mutex>

extern "C"
{
    int aw_split_players();
    void aw_split_settle();      // the settings are read: the number stays

    // The graphics device the first console made.
    struct AwSplitDevice { void *instance, *physical, *device, *queue; uint32_t family; };
    void aw_split_give_instance(void* instance);
    void aw_split_give_device(void* physical, void* device, uint32_t family);
    void aw_split_give_cache(void* cache);         // its pipeline cache: what one console compiled the others have
    void* aw_split_cache();
    void aw_split_give_memory(uint8_t* base);      // the first console's 4 GB of address space
    uint8_t* aw_split_memory(int index);
    // The threads the whole program has, `more` of them new, and what the system last said on refusing one.
    int aw_split_threads(int more, unsigned refused);
    unsigned aw_split_threads_refused();
    // The parts of the block no console uses, from 0 up; false past the last. None with two players.
    bool aw_split_unused(int which, size_t* from, size_t* to);
    // Where the title's own heap ends in a console: lower with more than two players.
    uint32_t aw_split_heap_end();
    // The program is ending: true for the first thread to say so, whichever console's. The others wait until it
    // has written why (aw_split_ended), a few seconds at most.
    bool aw_split_ending();
    void aw_split_ended();
    size_t aw_split_memory_size();   // the whole block's           // console `index`'s, in the parts of it the first one leaves empty
    void* aw_split_instance();
    void* aw_split_device();
    std::mutex* aw_split_queue_mutex();

    // A finished picture of console `index`, for the first one's window.
    struct AwSplitPicture { void* image; uint32_t width, height; uint64_t serial; };
    void aw_split_show(int index, AwSplitPicture picture);
    // The newest one, kept from being drawn into until a newer one is taken.
    bool aw_split_take(int index, AwSplitPicture* picture);
    // The window has handed the copy of what it took last to the chip.
    void aw_split_taken(int index);
    // The part of the window each console's picture has; no size where there is no window.
    void aw_split_window(uint32_t width, uint32_t height);
    bool aw_split_tile(int index, int32_t* x, int32_t* y, uint32_t* width, uint32_t* height);
    // Until the window is through with picture `serial`, `milliseconds` at most.
    bool aw_split_wait(int index, uint64_t serial, unsigned milliseconds);

    // The network: `to` a console, or -1 for all but the sender.
    void aw_split_send(int from, int to, const void* bytes, size_t size);
    long aw_split_receive(int index, void* bytes, size_t size, int* from);

    // Sound: each heard once, out of one console. Where console `index`'s player hears from
    // (`client` is his number in the match), and whether a sound is that console's to play: a
    // player's own from his console, one at a place from the nearest player's, any other from
    // the first that has it. No place to hear from: he is in the menus.
    void aw_split_listener(int index, uint32_t client, const float* at);
    bool aw_split_plays(int index, uint32_t entity, const float* at, uint32_t sound);
    // And the others' frames, summed into the first one's.
    void aw_split_sound(int index, const float* samples, size_t count);
    void aw_split_mix(float* samples, size_t count);

    // The environment as console `index` sees it.
    const char* aw_split_getenv(int index, const char* name);
    int aw_split_setenv(int index, const char* name, const char* value, int overwrite);

    void aw_split_start(int argc, char** argv);

    // Each copy's own (split.cpp), by the name its copy has.
    typedef int (*AwSplitRun)(int argc, char** argv);
}
