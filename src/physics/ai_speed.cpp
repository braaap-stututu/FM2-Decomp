// How fast an AI means to go: a speed for each point of its line ahead, 2 m apart (the game's 8249EC20 -> 824872C8,
// 82486A88 -> 82485690, 824855A0, 82486920, 82481400).
//
// First the speed each bend can be taken at, by its curvature, its bank, whether it is over a crest, and what the car can
// corner at at that speed, times the driver's share. Then, from 210 points ahead back to here, how fast it can be at each
// point and still brake in time: the brakes get what cornering leaves of the grip.
#include <cmath>
#include <cstdlib>

#include "physics/ai.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_82486998); // begins a plan
PPC_FUNC(sub_8248FE58); // whether it drives a line recorded for a place, such as the start or the pits
PPC_FUNC(sub_824900B0); // that line's own speed, %
PPC_FUNC(sub_824902B8); // a point of a line
PPC_FUNC(sub_824801F8);
PPC_FUNC(sub_8248C268);
PPC_FUNC(sub_8247FED8);

namespace physics::ai
{
constexpr float kFastest = 1000.0f;
// One of a circle of nodes
static int32_t Around(int32_t node, int32_t nodes)
{
    const int32_t left = node % nodes;
    return left < 0 ? left + nodes : left;
}

// The track's points, 2 m apart: the racing line, and the way across it
struct TrackLine : Object
{
    FIELD(int32_t, nodes, 0xC);
    float number(uint32_t list, int32_t node) const { return lift::Load<float>(base, Word(base, at + list) + uint32_t(node) * 4); }
    Vector vector(uint32_t x, uint32_t y, uint32_t z, int32_t node) const { return Point(number(x, node), number(y, node), number(z, node)); }
    static TrackLine Of(uint8_t* base) { return TrackLine{ { base, Word(base, Word(base, kTrackInfo) + 4) } }; }
};

namespace way_along
{
PHYSICS_BRANCHES
// Half from the point before to the one after
static Vector At(uint8_t* base, int32_t node)
{
    const TrackLine line = TrackLine::Of(base);
    const int32_t nodes = line.nodes, before = node == 0 ? nodes - 1 : node - 1;
    return (line.vector(0x34, 0x5C, 0x48, (node + 1) % nodes) - line.vector(0x34, 0x5C, 0x48, before)) * 0.5f;
}
} // namespace way_along
static Vector Across(uint8_t* base, int32_t node) { return TrackLine::Of(base).vector(0x70, 0x98, 0x84, node); }

namespace grade
{
PHYSICS_BRANCHES
// How much the track climbs: the sine of it
static float At(uint8_t* base, int32_t node)
{
    const Vector way = way_along::At(base, node);
    return way[1] / Length(way);
}
PHYSICS_MODEL(82486920, Float, 0x0) { ctx.f1.f64 = At(base, ctx.r4.s32); }
} // namespace grade

// x and z of a vector, made a unit vector
static Vector Flat(Vector v)
{
    using namespace lift::vmx;
    const Vector flat = Point(v[0], v[2], 0.0f), low = Point(0.0f, 0.0f, v[0], v[2]);
    return OnVectorUnit([&](PPCContext& c)
    {
        const lift::V128 half = CvtS(c, Spltisw(1), 1);
        const lift::V128 sq = Dot4(c, low.v, low.v);
        const lift::V128 est = RSqrtE(c, sq);
        const lift::V128 step = NMSub(c, Mul(c, sq, half), Mul(c, est, est), half);
        return Sel(Mul(c, flat.v, MAdd(c, est, step, est)), sq, CmpEq(c, sq, Spltisw(0)));
    });
}
static float FlatDot(Vector a, Vector b)
{
    const Vector x = Point(0.0f, 0.0f, a[0], a[1]), y = Point(0.0f, 0.0f, b[0], b[1]);
    return OnVectorUnit([&](PPCContext& c) { return lift::vmx::Dot4(c, x.v, y.v); })[0];
}

namespace curvature
{
PHYSICS_BRANCHES
// Of a line through three points: how sharply it turns (1/m; the sign tells the side), and how it goes over a crest (below 0) or
// through a dip
static float Of(Vector a, Vector b, Vector c, float& upward)
{
    const Vector to = b - a, on = c - b;
    const float first = Sqrt(MulAdd(to[2], to[2], to[0] * to[0])), second = Sqrt(MulAdd(on[2], on[2], on[0] * on[0]));
    IF (!(second * first > 0.0f))
    {
        upward = 0.0f;
        return 0.0f;
    }
    const float perFirst = 1.0f / first, perSecond = 1.0f / second, perBoth = 1.0f / (second + first);
    const float onX = perSecond * on[0], onZ = perSecond * on[2], ratio = perFirst * second;
    const float climbs = MulSub(perSecond, on[1], perFirst * to[1]) * perBoth;
    const float bendX = SubMul(onX, perFirst, to[0]) * perBoth, bendZ = SubMul(onZ, perFirst, to[2]) * perBoth;
    const float wayZ = MulAdd(onZ, first, ratio * to[2]) * perBoth, wayX = MulAdd(ratio, to[0], onX * first) * perBoth;
    upward = climbs * 2.0f;
    return MulSub(wayX, bendZ * 2.0f, wayZ * (bendX * 2.0f));
}
PHYSICS_MODEL(824855A0, Float, 0x0)
{
    float upward;
    ctx.f1.f64 = Of({ lift::LoadV(base, ctx.r3.u32 & ~0xFu) }, { lift::LoadV(base, ctx.r4.u32 & ~0xFu) }, { lift::LoadV(base, ctx.r5.u32 & ~0xFu) }, upward);
    lift::Store<float>(base, ctx.r6.u32, upward);
}
} // namespace curvature

namespace bend_speed
{
PHYSICS_BRANCHES
// The speed (m/s) at which a car that can corner at `grip` (m/s^2 on the flat) just holds the line. way: along it, flat
static float At(uint8_t* base, Vector way, int32_t node, float climbs, float bend, float upward, float grip, float& lean)
{
    IF (bend == 0.0f && upward == 0.0f)
        return kFastest;
    const Vector along = Flat(way_along::At(base, node)), acrossRaw = Across(base, node), across = Flat(acrossRaw);
    const float bank = -(acrossRaw[1] / Length(acrossRaw));
    // how much the ground tilts across the way it goes, towards the bend's inside
    const float tilt = MulAdd(FlatDot(way, across), climbs, FlatDot(way, along) * bank);
    const float level = Sqrt(SubMul(1.0f, tilt, tilt));
    lean = (bend < 0.0f ? -1.0f : 1.0f) * tilt;
    constexpr float kPerG = 0.101936795f;
    const float holds = MulAdd(level * grip, kPerG, lean);
    const float needs = MulSub(std::fabs(bend), SubMul(level, lean * grip, kPerG), holds * upward);
    const float square = holds * 9.81f / needs;
    return square < 0.0f ? kFastest : Sqrt(square);
}
PHYSICS_MODEL(82485690, Float, 0x0)
{
    float lean = 0.0f;
    const float bend = float(ctx.f2.f64), upward = float(ctx.f3.f64);
    const uint32_t to = ctx.r10.u32;
    ctx.f1.f64 = At(base, { lift::LoadV(base, ctx.r4.u32 & ~0xFu) }, ctx.r5.s32, float(ctx.f1.f64), bend, upward, float(ctx.f4.f64), lean);
    if (bend != 0.0f || upward != 0.0f)
        lift::Store<float>(base, to, lean);
}
} // namespace bend_speed

// What it has worked out, kept for the points ahead
struct SpeedPlan : Object
{
    FIELD(uint32_t, track, 0x0);
    FIELD(uint32_t, line, 0x4); // its own line; 0: the track's
    FIELD(int32_t, nodes, 0x10);
    FIELD(int32_t, lineTurn, 0x18); // which version of its line it is for
    FIELD(int32_t, room, 0x1C);
    struct Node : Object
    {
        FIELD(float, bend, 0x0);    // m/s: the speed for the bend here, topSpeed at most
        FIELD(float, square, 0x4);  // (without that)
        FIELD(float, climb, 0x8);   // m/s^2 the slope takes off its speed
        FIELD(int32_t, forBend, 0xC);
        FIELD(float, left, 0x10);   // the share of the grip left for the brakes
        FIELD(float, speed, 0x14);  // m/s: the plan
        FIELD(int32_t, forSpeed, 0x18);
    };
    Node node(int32_t i) const { return Node{ { base, at + 0x20 + uint32_t(i % room) * 28 } }; }
};
static int32_t Faster(GripTable table, float speed) // the entry for a speed
{
    return std::min(int32_t(speed * 0.4f), table.count - 1);
}

namespace bend_speeds
{
PHYSICS_BRANCHES
static Vector LinePoint(SpeedPlan plan, int32_t node, uint32_t room)
{
    IF (plan.line != 0)
    {
        t_context->r4.s64 = node, t_context->r5.u64 = room;
        CallGame(sub_824902B8, plan.base, plan.line);
        return { lift::LoadV(plan.base, room) };
    }
    const TrackLine track{ { plan.base, plan.track } };
    const float aside = track.number(0xF8, node);
    const Vector middle = track.vector(0x30, 0x58, 0x44, node), across = track.vector(0x6C, 0x94, 0x80, node);
    return Point(MulAdd(across[0], aside, middle[0]), MulAdd(across[1], aside, middle[1]), MulAdd(across[2], aside, middle[2]));
}
// For the points from one up to another
static void Find(SpeedPlan plan, int32_t from, int32_t to, float topSpeed, float share, GripTable cornering)
{
    uint8_t* const base = plan.base;
    const StackFrame frame(base, 560);
    const uint32_t room = frame.at + 144;
    float speed = topSpeed;
    for (int32_t node = from; node != to; node = Around(node + 1, plan.nodes))
    {
        // the track's own notes: a factor on the speed here, and below 0 where the line turns too fast to look far
        const uint32_t info = Word(base, kTrackInfo);
        t_context->r4.s64 = node;
        const uint32_t segment = CallFor(sub_824801F8, base, info);
        float noted = 1.0f;
        IF (Word(base, kTrackNotes) != 0)
        {
            t_context->r4.u64 = segment, t_context->r5.s64 = node, t_context->r6.u64 = 2;
            noted = CallGame(sub_8248C268, base, Word(base, kTrackNotes));
        }
        const int32_t reach = noted < 0.0f ? 2 : 7;
        noted = std::fabs(noted);
        const auto point = [&](int32_t by) { return LinePoint(plan, Around(node + by, plan.nodes), room); };
        const Vector before = point(-reach), here = point(0), after = point(reach);
        float upward;
        const float bend = curvature::Of(before, here, after, upward), climbs = grade::At(base, node);
        const Vector way = Flat(after - before);
        const SpeedPlan::Node plans = plan.node(node);
        plans.climb = climbs * -9.81f;
        // the grip goes by the speed, and the speed by the grip: from the last point's speed until it stays the same
        int32_t entry = Faster(cornering, speed), last;
        do
        {
            last = entry;
            float lean;
            speed = bend_speed::At(base, way, node, climbs, bend, upward, cornering(entry) * share, lean) * noted;
            plans.square = speed * speed;
            IF (speed > topSpeed)
                speed = topSpeed;
            entry = Faster(cornering, speed);
        } while (last != entry);
        plans.bend = speed;
        plans.forBend = node;
    }
}
PHYSICS_MODEL(82486A88, None, 0x0)
{
    Find(Arg<SpeedPlan>(base, ctx.r3), ctx.r4.s32, ctx.r5.s32, float(ctx.f1.f64), float(ctx.f2.f64), Arg<GripTable>(base, ctx.r8));
}
} // namespace bend_speeds

namespace planned_speed
{
PHYSICS_BRANCHES
// FM2_TUNE_PACE="<front weight> <x>": drivers of cars with that share of the weight in front reckon on x times the grip in corners.
// (Their sums know nothing of springs, bars and toe, so they can't tell when tuning gives more: proving.cpp's FM2_TUNE)
static float Pace(SpeedPlan plan)
{
    static const char* const wanted = std::getenv("FM2_TUNE_PACE");
    if (!wanted)
        return 1.0f;
    const Controller hands{ { plan.base, plan.at - Controller::kPlan } };
    char* rest = nullptr;
    const float share = std::strtof(wanted, &rest), pace = std::strtof(rest, nullptr);
    return std::fabs(Car{ { hands.base, hands.dynamics - 0x4E0 } }.frontWeight - share) < 1e-4f ? pace : 1.0f;
}
// The speed for a point: from the plan, or a new plan for `ahead` points from there. left: what cornering leaves of the grip there
static float At(SpeedPlan plan, int32_t node, int32_t ahead, float topSpeed, float brakingShare, float corneringShare, GripTable cornering, GripTable braking, float& left)
{
    uint8_t* const base = plan.base;
    const StackFrame frame(base, 256);
    bool same = true;
    IF (plan.line != 0 && Word(base, plan.line + 8) != 0)
    {
        const int32_t turn = lift::Load<int32_t>(base, Word(base, plan.line + 8) + 56);
        IF (turn != plan.lineTurn)
            same = false, plan.lineTurn = turn;
    }
    const SpeedPlan::Node wanted = plan.node(node);
    IF (!same || wanted.forSpeed != node)
    {
        const int32_t nodes = plan.nodes, extra = 85, points = ahead + extra; // the furthest 85 only so that the plan is sure of itself
        bend_speeds::Find(plan, Around(node - 1, nodes), Around(points + node + 2, nodes), topSpeed, corneringShare * Pace(plan), cornering);
        float speed = kFastest;
        for (int32_t i = 0; i <= points; i++)
        {
            const int32_t here = Around(points + node - i, nodes);
            const SpeedPlan::Node at = plan.node(here);
            const float after = plan.node(Around(here + 1, nodes)).bend, before = plan.node(Around(here - 1, nodes)).bend;
            const float bend = ((after + before) + at.bend) * 0.33333334f; // (smoothed)
            speed = Pick(bend - speed, speed, bend);
            speed = Pick(0.001f - speed, 0.001f, speed);
            const float perStep = 2.0f / speed; // s from one point to the next
            const float used = speed * speed / at.square, leaves = Sqrt(1.0f - Pick(used - 1.0f, 1.0f, used));
            const float brakes = braking(std::max(std::min(int32_t(speed * 0.4f), braking.count - 1), 0));
            IF (i >= extra)
            {
                at.speed = speed;
                at.left = leaves;
                at.forSpeed = here;
            }
            speed = SubMul(speed, MulAdd(leaves, brakes * brakingShare, at.climb), perStep); // (the brakes' numbers are below 0)
        }
    }
    left = wanted.left;
    return wanted.speed;
}
PHYSICS_MODEL(824872C8, Float, 0x0)
{
    const uint32_t cornering = Word(base, ctx.r1.u32 + 84), out = Word(base, ctx.r1.u32 + 92);
    float left;
    const float speed = At(Arg<SpeedPlan>(base, ctx.r3), ctx.r5.s32, ctx.r6.s32, float(ctx.f2.f64), float(ctx.f3.f64), float(ctx.f4.f64), GripTable{ { base, cornering } },
        Arg<GripTable>(base, ctx.r10), left);
    if (out != 0)
        lift::Store<float>(base, out, left);
    ctx.f1.f64 = speed;
}
} // namespace planned_speed

namespace target_speed
{
PHYSICS_BRANCHES
static float At(Controller hands, int32_t node, float& left)
{
    uint8_t* const base = hands.base;
    const StackFrame frame(base, 160);
    const SpeedPlan plan{ { base, hands.at + Controller::kPlan } };
    IF (plan.track == 0)
    {
        const bool recorded = uint8_t(CallFor(sub_8248FE58, base, hands.line)) != 0;
        const uint32_t info = Word(base, kTrackInfo), held = lift::Load<uint8_t>(base, info + 8) != 0 ? Word(base, info + 4) : 0;
        t_context->r4.u64 = held != 0 ? held + 4 : 0;
        t_context->r5.u64 = recorded ? 0 : hands.line;
        CallFor(sub_82486998, base, plan.at);
    }
    const float cornering = hands.corneringOwn * hands.corneringShare, braking = hands.brakingOwn * hands.brakingShare;
    const bool recorded = uint8_t(CallFor(sub_8248FE58, base, hands.line)) != 0;
    float own = 100.0f;
    IF (recorded)
    {
        t_context->r4.s64 = node;
        own = std::fabs(CallGame(sub_824900B0, base, hands.line));
    }
    const float speed = planned_speed::At(plan, node, 125, hands.topSpeed, braking, cornering, GripTable{ { base, hands.at + Controller::kCornering } },
        GripTable{ { base, hands.at + Controller::kBraking } }, left);
    IF (recorded && own != 100.0f)
        return speed * own * 0.01f;
    return speed;
}
PHYSICS_MODEL(8249EC20, Float, 0x0)
{
    const uint32_t out = ctx.r5.u32;
    float left;
    ctx.f1.f64 = At(Arg<Controller>(base, ctx.r3), ctx.r4.s32, left);
    if (out != 0)
        lift::Store<float>(base, out, left);
}
} // namespace target_speed
} // namespace physics::ai

PHYSICS_REPLACE(82486920, physics::ai::grade)
PHYSICS_REPLACE(824855A0, physics::ai::curvature)
PHYSICS_REPLACE(82485690, physics::ai::bend_speed)
PHYSICS_REPLACE(82486A88, physics::ai::bend_speeds)
PHYSICS_REPLACE(824872C8, physics::ai::planned_speed)
PHYSICS_REPLACE(8249EC20, physics::ai::target_speed)
