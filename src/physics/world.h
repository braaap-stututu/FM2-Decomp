// Everything that moves, a frame of it.
#pragma once

#include "physics/impact.h"

namespace physics
{
// A thing by the road that can be knocked over: a Body with this behind it
struct Loose : Object
{
    Body body() const { return Body{ { base, at } }; }
    FIELD(int32_t, asleep, 0x4E4);
    FIELD(float, still, 0x4E8);                    // s it has been slow and stood the same
    static constexpr uint32_t kStillAs = 0x4F0;    // Matrix: how it stood when that began
    static constexpr uint32_t kInertia = 0x80;     // Matrix, in the world; its inverse is Body's
};
struct World : Object
{
    // lists of pointers: from the first to past the last
    struct List
    {
        uint8_t* base;
        uint32_t first, count;
        uint32_t operator[](uint32_t i) const { return lift::Load<uint32_t>(base, first + i * 4); }
    };
    List list(uint32_t offset) const
    {
        const uint32_t first = lift::Load<uint32_t>(base, at + offset), end = lift::Load<uint32_t>(base, at + offset + 4);
        return { base, first, first != 0 ? (end - first) / 4 : 0 };
    }
    List cars() const { return list(0x20); }
    List things() const { return list(0x30); }
    FIELD(uint8_t, awakeOnly, 0x40B0); // only what is awake is tried against the track at the end; and
                                        // searches of the track then take turns
};
} // namespace physics
