#pragma once
// The pictures of a Bink movie, whole.
//
// Black Ops III decodes a movie by turns into two sets of planes (one of
// brightness and two of colour each) and has the graphics chip move the one
// just decoded to where its textures are. That move is made here when the
// command stream reaches it (image_move.cpp), which is later than the
// console's chip got to it, by up to the three frames the renderer keeps ahead
// of the graphics chip: by then the title may be decoding over the same set
// again. The set was then moved half made, its colour cleared and not yet
// written, and green squares came and went over the zombies menu (seen on a
// Switch 2, and on a computer in a frame of some hundreds).
//
// So the planes are copied as each decode starts, which is when every set
// holds a whole picture, and a move made while the decode runs is made out of
// the copy.
#include <cstdint>

namespace movies
{
    // Held while `bytes` at this address of the bank are read: no decode starts
    // over them meanwhile. At() is where to read them: a movie's planes under
    // decode in the copy, and anything else where it is.
    class Reading
    {
    public:
        Reading(uint32_t physicalAddress, uint32_t bytes);
        ~Reading();
        Reading(const Reading&) = delete;
        Reading& operator=(const Reading&) = delete;
        const uint8_t* At(const uint8_t* there) const { return copy ? copy : there; }
    private:
        const uint8_t* copy = nullptr;
        bool held = false;
    };
}
