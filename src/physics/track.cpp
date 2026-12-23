// The track's triangles near a box: what the wheels stand on and what bodies hit are picked from these.
//
// The track comes in pieces, squares seen from above, loaded as the player gets near. Each piece is cut into cells the same
// way, and each cell lists the triangles that reach into it. A search takes the cells under the box, collects their
// triangles, each once, and keeps those whose own box touches it.
// (the game's 826597A0, 82659210, 82659008, 82659178, 82658B18; the ground at a point: 82658848, 82574FD8, 82574F58)
#include "physics/ground.h"
#include "physics/rotation.h"

#include "ppc_recomp_shared.h"

namespace physics
{
// A field of cells: across is x, along is z
struct Cells : Object
{
    FIELD(int32_t, across, 0x0);
    FIELD(int32_t, along, 0x4);
    FIELD(float, x, 0x8); // where it begins, m
    FIELD(float, z, 0xC);
    FIELD(float, perX, 0x20); // 1 / a cell's size
    FIELD(float, perZ, 0x24);

    // (like the console's own conversion: past what fits, and for what is no number, the end)
    static int32_t Whole(float v)
    {
        return !(v > -2147483648.0f) ? INT32_MIN : v >= 2147483648.0f ? INT32_MAX : int32_t(v);
    }
    static int32_t Within(int32_t v, int32_t count)
    {
        v = v < 0 ? 0 : v;
        return v > count - 1 ? count - 1 : v;
    }
    int32_t column(float atX) const { return Within(Whole((atX - x) * perX), across); }
    int32_t row(float atZ) const { return Within(Whole((atZ - z) * perZ), along); }
};
// A box in the world
struct Box : Object
{
    ARRAY(float, least, 0x0);
    ARRAY(float, most, 0x10);
    VECTOR(low, 0x0);
    VECTOR(high, 0x10);
};
// A piece of the track in memory
struct TrackPiece : Object
{
    FIELD(uint32_t, triangles, 0xC); // 32 bytes each, a Contact
    PART(Cells, cells, 0x10);
    // A cell's triangles: how many, then their numbers, 16 bits each; none has no list
    uint32_t list(uint32_t cell) const { return lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, at + 0x38) + cell * 4); }
    uint32_t triangle(uint32_t number) const { return triangles + number * 32; }
};
// Where a piece belongs, and whether it is there
struct TrackSlot : Object
{
    static constexpr uint32_t kSize = 24;
    FIELD(uint32_t, piece, 0x0);
    FIELD(uint32_t, cell, 0x8);
    uint32_t loaded() const
    {
        constexpr uint32_t kLoaded = 3;
        return lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, at + 0x14) + 8) == kLoaded ? piece : 0;
    }
};
struct Track : Object
{
    PART(Cells, pieces, 0x4);
    FIELD(int32_t, slots, 0x50); // sorted by cell
    FIELD(uint32_t, firstSlot, 0x54);
    POINTER(TrackSlot, whole, 0x60); // a track of one piece
};

namespace cells_under
{
PHYSICS_BRANCHES
static uint32_t List(Cells cells, Box box, uint32_t found)
{
    const int32_t rowFrom = cells.row(box.least[2]), columnTo = cells.column(box.most[0]);
    const int32_t rowTo = cells.row(box.most[2]), columnFrom = cells.column(box.least[0]);
    uint32_t count = 0;
    for (int32_t row = rowFrom; row <= rowTo; row++)
        for (int32_t column = columnFrom; column <= columnTo; column++)
            lift::Store<uint32_t>(cells.base, found + count++ * 4, uint32_t(cells.across * row + column));
    return count;
}
PHYSICS_MODEL(82659008, Int, 0x0)
{
    ctx.r3.u64 = List(Arg<Cells>(base, ctx.r3), Arg<Box>(base, ctx.r4), ctx.r6.u32);
}
} // namespace cells_under

namespace piece_search
{
PHYSICS_BRANCHES
// Whether a triangle's own box touches this one
static bool Touches(Contact triangle, Box box)
{
    const Corner a = triangle.corner(0), b = triangle.corner(1), c = triangle.corner(2);
    const auto along = [&](uint32_t axis)
    {
        const auto place = [&](Corner corner) { return lift::Load<float>(corner.base, corner.at + axis * 4); };
        const float most = box.most[axis], least = box.least[axis];
        IF (place(a) > most && place(b) > most && place(c) > most)
            return false;
        IF (place(a) < least && place(b) < least && place(c) < least)
            return false;
        return true;
    };
    return along(0) && along(1) && along(2);
}
static uint32_t Find(TrackPiece piece, Box box, uint32_t found)
{
    uint8_t* base = piece.base;
    const StackFrame frame(base, 4128);
    const uint32_t under = frame.at + 80; // (up to about 1,000 cells)
    const uint32_t cells = cells_under::List(piece.cells, box, under);
    IF (cells == 0)
        return 0;
    const auto pointer = [&](uint32_t i) { return lift::Load<uint32_t>(base, found + i * 4); };
    // A triangle in several of the cells is taken once: its lowest bit marks it meanwhile
    const bool marks = cells > 1;
    uint32_t count = 0;
    for (uint32_t i = 0; i < cells; i++)
    {
        const uint32_t list = piece.list(lift::Load<uint32_t>(base, under + i * 4));
        IF (list == 0)
            continue;
        const uint32_t inCell = lift::Load<uint16_t>(base, list);
        for (uint32_t k = 0; k < inCell; k++)
        {
            const uint32_t triangle = piece.triangle(lift::Load<uint16_t>(base, list + 2 + k * 2));
            IF (marks)
            {
                const uint8_t kind = lift::Load<uint8_t>(base, triangle);
                IF (i != 0 && (kind & 1) != 0)
                    continue;
                lift::Store<uint8_t>(base, triangle, kind | 1);
            }
            lift::Store<uint32_t>(base, found + count++ * 4, triangle);
        }
    }
    uint32_t kept = 0;
    for (uint32_t i = 0; i < count; i++)
    {
        const Contact triangle{ { base, pointer(i) } };
        IF (marks)
            triangle.kind = triangle.kind & 0xFE;
        IF (Touches(triangle, box))
            lift::Store<uint32_t>(base, found + kept++ * 4, triangle.at);
    }
    return kept;
}
PHYSICS_MODEL(82659210, Int, 0x0)
{
    ctx.r3.u64 = Find(Arg<TrackPiece>(base, ctx.r3), Arg<Box>(base, ctx.r4), ctx.r6.u32);
}
} // namespace piece_search

namespace track_search
{
PHYSICS_BRANCHES
// The piece at a point, if it is loaded
static uint32_t PieceAt(Track track, Vector point)
{
    const Cells pieces = track.pieces;
    const uint32_t cell = uint32_t(pieces.across * pieces.row(point[2]) + pieces.column(point[0]));
    int32_t from = 0, to = track.slots - 1;
    while (from <= to)
    {
        const int32_t middle = (from + to) >> 1;
        const TrackSlot slot{ { track.base, track.firstSlot + uint32_t(middle) * TrackSlot::kSize } };
        const uint32_t its = slot.cell;
        IF (its < cell)
            from = middle + 1;
        else IF (its > cell)
            to = middle - 1;
        else
            return slot.loaded();
    }
    return 0;
}
static uint32_t Find(Track track, Box box, uint32_t found)
{
    const StackFrame frame(track.base, 192);
    const TrackSlot whole = track.whole;
    uint32_t piece;
    IF (whole.at != 0)
        piece = whole.loaded(); // (the game writes a warning to its log if the box isn't all inside it)
    else
        piece = PieceAt(track, (box.low + box.high) * 0.5f);
    IF (piece == 0)
        return 0;
    return piece_search::Find(TrackPiece{ { track.base, piece } }, box, found);
}
PHYSICS_MODEL(826597A0, Int, 0x0)
{
    ctx.r3.u64 = Find(Arg<Track>(base, ctx.r3), Arg<Box>(base, ctx.r4), ctx.r6.u32);
}
} // namespace track_search

// ---- the ground at a point ----------------------------------------------------------------------------------------
namespace over_triangle
{
PHYSICS_BRANCHES
// Whether a point is inside a triangle, seen from above
static bool Is(Contact triangle, Vector point)
{
    Vector from = triangle.corner(2).position;
    for (uint32_t i = 0; i < 3; i++)
    {
        const Vector to = triangle.corner(i).position, away = point - to, edge = to - from;
        IF (MulSub(away[0], edge[2], away[2] * edge[0]) < 0.0f)
            return false;
        from = to;
    }
    return true;
}
PHYSICS_MODEL(82574F58, Int, 0x0)
{
    ctx.r3.u64 = Is(Arg<Contact>(base, ctx.r3), { lift::VGet(ctx.v1) });
}
} // namespace over_triangle

namespace nearest_ground
{
PHYSICS_BRANCHES
static Contact Find(uint8_t* base, uint32_t list, uint32_t count, Vector point, float within, float leastUp, float& height)
{
    Contact best{ { base, 0 } };
    for (uint32_t i = 0; i < count; i++)
    {
        const Contact triangle{ { base, lift::Load<uint32_t>(base, list + i * 4) } };
        const Vector normal = triangle.normal;
        IF (normal[1] < leastUp || !over_triangle::Is(triangle, point))
            continue;
        const float there = SubMul(SubMul(Dot(normal, triangle.corner(0).position), point[0], normal[0]), normal[2], point[2]) / normal[1];
        const float away = std::fabs(there - point[1]);
        IF (away < within)
            within = away, height = there, best = triangle;
    }
    return best;
}
PHYSICS_MODEL(82574FD8, Int, 0x0)
{
    const Vector point{ lift::VGet(ctx.v1) };
    const uint32_t on = ctx.r3.u32;
    float height = point[1];
    const Contact best = Find(base, ctx.r4.u32, ctx.r5.u32, point, float(ctx.f1.f64), float(ctx.f2.f64), height);
    lift::StoreV(base, on & ~0xFu, point.v);
    IF (best.at != 0)
        lift::Store<float>(base, on + 4, height);
    ctx.r3.u64 = best.at;
}
} // namespace nearest_ground

namespace ground_at
{
PHYSICS_BRANCHES
static Contact Find(uint8_t* base, uint32_t track, Vector point, float within, float leastUp, Vector& on)
{
    constexpr uint32_t kMost = 1000;
    const StackFrame frame(base, 4176);
    const Box box{ { base, frame.at + 96 } };
    const uint32_t found = frame.at + 128;
    box.low = point - Point(0.0f, within, 0.0f);
    box.high = point + Point(0.0f, within, 0.0f);
    t_context->r4.u64 = box.at, t_context->r5.u64 = kMost, t_context->r6.u64 = found;
    const uint32_t count = CallVirtual(base, track, 4);
    float height = point[1];
    const Contact best = nearest_ground::Find(base, found, count, point, within, leastUp, height);
    on = point;
    IF (best.at != 0)
        on = Point(point[0], height, point[2], point[3]);
    return best;
}
PHYSICS_MODEL(82658848, Int, 0x0)
{
    const uint32_t out = ctx.r4.u32;
    Vector on;
    const Contact best = Find(base, ctx.r3.u32, { lift::LoadV(base, ctx.r5.u32 & ~0xFu) }, float(ctx.f1.f64), float(ctx.f2.f64), on);
    lift::StoreV(base, out & ~0xFu, on.v);
    ctx.r3.u64 = best.at;
}
} // namespace ground_at

namespace track
{
constexpr uint32_t kTrackOf = 100; // (a virtual of the world's)
uint32_t Near(uint8_t* base, uint32_t world, uint32_t box, uint32_t most, uint32_t found)
{
    const uint32_t track = CallVirtual(base, world, kTrackOf);
    t_context->r4.u64 = box, t_context->r5.u64 = most, t_context->r6.u64 = found;
    return CallVirtual(base, track, 4);
}
Contact Ground(uint8_t* base, uint32_t world, Vector point, float within, float leastUp, Vector& on)
{
    return ground_at::Find(base, CallVirtual(base, world, kTrackOf), point, within, leastUp, on);
}
} // namespace track
} // namespace physics

PHYSICS_REPLACE(82659008, physics::cells_under)
PHYSICS_REPLACE(82659210, physics::piece_search)
PHYSICS_REPLACE(826597A0, physics::track_search)
PHYSICS_REPLACE(82574F58, physics::over_triangle)
PHYSICS_REPLACE(82574FD8, physics::nearest_ground)
PHYSICS_REPLACE(82658848, physics::ground_at)
