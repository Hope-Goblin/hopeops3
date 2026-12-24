#pragma once
// This port asks for no money. Where others put "consider donating", the
// launcher has something better to do with a good mood: one of these each
// time it opens, every one of them before any comes round again.
#include <cstddef>

namespace kindness
{
    inline constexpr const char* kLead = "If you like this port, consider";

    inline constexpr const char* kDeeds[] = {
        "calling your grandma. She would love to hear from you.",
        "donating to your local food bank.",
        "adopting from a shelter. Somebody there is waiting for you.",
        "helping a stray: have a vet look for a chip first, then find it a home, maybe yours.",
        "smiling at a stranger today.",
        "cooking for people who have no home, or giving an hour to a soup kitchen.",
        "giving blood, if you can. It takes less time than a boss round.",
        "planting a tree, or something green on your balcony.",
        "picking up some litter on your next walk.",
        "writing to a friend you have lost touch with.",
        "thanking a teacher who made a difference to you.",
        "knocking on the door of a neighbor who lives alone.",
        "giving away the clothes you no longer wear.",
        "leaving out fresh water for the birds on a hot day.",
        "taking a first aid course. You may save someone you love.",
        "reading a story to a child.",
        "teaching someone a thing you are good at.",
        "letting somebody go ahead of you in the line.",
        "leaving a kind review for a small shop you like.",
        "thanking the people who clean the places you use.",
        "visiting someone in a care home. Bring a deck of cards.",
        "walking the dogs at an animal shelter for an hour.",
        "being the first to say sorry.",
        "telling someone what you admire about them.",
        "helping somebody carry their groceries.",
        "giving books you have finished to a library or a school.",
        "mending something instead of throwing it away.",
        "inviting someone who would otherwise eat alone.",
        "handing the controller to someone who has never played.",
        "hugging someone you love, and meaning it.",
    };
    inline constexpr size_t kCount = sizeof kDeeds / sizeof *kDeeds;
    static_assert(kCount == 30);

    // The one for the n-th opening. Seven and thirty share no factor, so
    // thirty openings in a row show thirty different ones.
    inline constexpr const char* Deed(size_t opening) { return kDeeds[opening % kCount * 7 % kCount]; }
}
