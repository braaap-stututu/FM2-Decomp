// A body against the track itself: walls, barriers and the ground (the game's 8266F718 -> 82671F08, 82671860, 82671180,
// 8266F8F8). The body is a set of spheres; each is tried against the triangles near it. Hard ones throw it back at once,
// springy ones (tyre walls) push it out over a few frames.
#include "physics/events.h"
#include "physics/forces.h"
#include "physics/ground.h"
#include "physics/impact.h"
#include "physics/world.h"

#include "ppc_recomp_shared.h"

PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection);
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);

namespace physics
{
// Where a sphere is in a triangle
struct WallTouch : Object
{
    static constexpr uint32_t kSize = 0x30, kMost = 100;
    VECTOR(normal, 0x0); // of the triangle
    VECTOR(arm, 0x10);   // the place, from the body's position
    FIELD(float, bounce, 0x20);
    FIELD(float, depth, 0x24); // m
    FIELD(uint32_t, surfaceAt, 0x28);
    Surface surface() const { return Surface{ { base, surfaceAt } }; }
};
struct WallTouches // a list of them in the game's memory
{
    uint8_t* base;
    uint32_t at, count;
    WallTouch operator[](uint32_t i) const { return WallTouch{ { base, at + i * WallTouch::kSize } }; }
};
static Vector VelocityAt(Body body, Vector arm) { return Cross(body.angularVelocity, arm) + body.velocity; }
static Vector ToWorld(Body body, Vector point) { return Transform(point, Matrix{ { body.base, body.at + Body::kOrientation } }) + body.position; }
static float FrictionOf(Body body)
{
    Call(body, Virtual::Friction);
    return float(t_context->f1.f64);
}
// Against the way it slides, easing in up to 5 m/s
static Vector Scrape(Vector sliding, float force)
{
    return Dot(sliding, sliding) > 25.0f ? -(Normalize(sliding) * force) : -(sliding * 0.2f * force);
}
static void TellWallHit(Body body, uint32_t event, uint32_t surface, Vector way, Vector arm, Vector place, Vector impulse, Vector move)
{
    const Vector none{};
    const uint32_t own = SurfaceTable{ { body.base, body.world } }[body.surface].at;
    for (const auto& [at, word] : { std::pair{ 0x8, body.at }, { 0xC, 0u }, { 0x10, own }, { 0x14, surface }, { 0x18, 0u } })
        lift::Store<uint32_t>(body.base, event + at, word);
    const Vector vectors[] = { way, body.position + arm, place, none, impulse, move, none };
    for (uint32_t i = 0; i < 7; i++)
        lift::StoreV(body.base, event + 0x20 + i * 16, vectors[i].v);
    TellCollision(body.base, body.world, event);
}

// ---- hard walls ---------------------------------------------------------------------------------------------------
namespace wall_impulse
{
PHYSICS_BRANCHES
struct Result : Object
{
    VECTOR(impulse, 0x0);
    VECTOR(torque, 0x10);
};
// As between two bodies (impact.cpp), but the wall doesn't give
static bool Find(Body body, WallTouch touch, Result out)
{
    const StackFrame frame(body.base, 224);
    const Vector normal = touch.normal, arm = touch.arm, velocity = VelocityAt(body, arm);
    const float closing = Dot(velocity, normal);
    IF (closing > 0.0f)
    {
        for (uint32_t row = 0; row < 32; row += 16)
            for (int i = 2; i >= 0; i--)
                lift::Store<float>(out.base, out.at + row + i * 4, 0.0f);
        return false;
    }
    const Matrix inverse{ { body.base, body.at + Body::kWorldInverseInertia } };
    const float eases = body.perMass + Dot(normal, Cross(Transform(Cross(arm, normal), inverse), arm));
    const float push = -((touch.bounce + 1.0f) * closing) / eases, along = Pick(-push, 0.0f, push);
    out.impulse = normal * along;
    const Vector sliding = velocity - normal * closing;
    const float most = body.mass * lift::Load<float>(body.base, 0x829B6914), counts = Pick(along - most, most, along);
    out.impulse = out.impulse + Scrape(sliding, FrictionOf(body) * touch.surface().scrape * counts);
    out.torque = Cross(arm, out.impulse);
    return true;
}
PHYSICS_MODEL(82671180, Int, 0x0)
{
    ctx.r3.u64 = Find(Arg<Body>(base, ctx.r3), Arg<WallTouch>(base, ctx.r4), Arg<Result>(base, ctx.r5));
}
} // namespace wall_impulse

namespace hard_walls
{
PHYSICS_BRANCHES
struct Frame : StackFrame
{
    explicit Frame(uint8_t* base) : StackFrame(base, 480) {}
    PART(Push, push, 160);
    static constexpr uint32_t kEvent = 224;
};
// All touches at once: the mean of what each would do
static void Resolve(Body body, WallTouches touches, Vector move)
{
    const Frame frame(body.base);
    Vector impulse = {}, torque = {}, arm = {};
    uint32_t hits = 0, surface = 0;
    float hardest = 0.0f;
    for (uint32_t i = 0; i < touches.count; i++)
    {
        IF (!wall_impulse::Find(body, touches[i], wall_impulse::Result{ { body.base, frame.push.at } }))
            continue;
        const Vector one = frame.push.impulse;
        const float squared = Dot(one, one);
        hits++;
        impulse = impulse + one;
        torque = torque + frame.push.torque;
        arm = arm + touches[i].arm;
        IF (surface == 0 || squared > hardest)
        {
            surface = touches[i].surfaceAt;
            hardest = squared;
        }
    }
    IF (hits == 0) // it is leaving already: only out of the wall
    {
        lift::VSet(t_context->v1.u8, move.v);
        Call(body, Virtual::Move);
        return;
    }
    const float share = 1.0f / float(hits);
    impulse = impulse * share;
    arm = arm * share;
    frame.push.impulse = impulse;
    frame.push.torque = torque * share;
    t_context->r4.u64 = frame.push.at + 0x10;
    Call(body, Virtual::ScaleWallTorque);
    frame.push.move = move;
    const Vector place = Own(body, arm);
    frame.push.place = place;
    TakePush(body, frame.push, false, 1.0f);
    IF (body.world == 0 || uint8_t(Call(body, Virtual::TellsWorld)) == 0)
        return;
    TellWallHit(body, frame.at + Frame::kEvent, surface, Normalize(impulse), arm, place, impulse, move);
}
PHYSICS_MODEL(82671860, None, 0x0)
{
    Resolve(Arg<Body>(base, ctx.r3), WallTouches{ base, ctx.r4.u32, ctx.r5.u32 }, { lift::LoadV(base, ctx.r6.u32) });
}
} // namespace hard_walls

// ---- springy walls ------------------------------------------------------------------------------------------------
namespace springy_walls
{
PHYSICS_BRANCHES
struct Frame : StackFrame
{
    explicit Frame(uint8_t* base) : StackFrame(base, 704) {}
    PART(Push, push, 240);
    static constexpr uint32_t kEvent = 304;
};
struct Pushes // the force of all touches, and its torque
{
    Vector force = {}, torque = {};
    void add(Vector f, Vector arm) { force = force + f, torque = torque + Cross(arm, f); }
    void scale(float by) { force = force * by, torque = torque * by; }
};
static void Resolve(Body body, WallTouches touches, float dt)
{
    const Frame frame(body.base);
    bool corner = false; // walls of different directions
    for (uint32_t i = 1; i < touches.count && !corner; i++)
        IF (Dot(touches[0].normal, touches[i].normal) < 0.5f)
            corner = true;

    Pushes springs, dampers, friction;
    Vector arms = {};
    uint32_t counted = 0;
    for (uint32_t i = 0; i < touches.count; i++)
    {
        const WallTouch touch = touches[i];
        const Surface surface = touch.surface();
        const Vector arm = touch.arm, normal = touch.normal, velocity = VelocityAt(body, arm);
        const float closing = Dot(velocity, normal);
        const Vector sliding = Across(velocity, normal);
        IF (corner && Dot(arm, normal) > 0.0f)
            continue; // (the wrong side of it)
        const float spring = surface.springRate * touch.depth;
        float rate = surface.springClosing;
        IF (closing > 0.0f)
            rate = surface.springOpening;
        const float damper = -(closing * rate), force = damper + spring;
        springs.add(normal * spring, arm);
        dampers.add(normal * damper, arm);
        IF (force > 0.0f)
            friction.add(Scrape(sliding, FrictionOf(body) * surface.scrape * force), arm);
        counted++;
        arms = arms + arm;
    }

    // (the surfaces have it for a body of 100 kg and 20 spheres)
    const float share = 20.0f / float(body.spheres) * body.mass;
    springs.scale(share), dampers.scale(share), friction.scale(share);

    // a damper and friction stop it within the step at most; they never turn it round
    const Vector velocity = body.velocity;
    {
        const Vector way = Normalize(dampers.force);
        const float slowed = body.perMass * Dot(dampers.force, way) * dt, speed = std::fabs(Dot(velocity, way));
        IF (slowed > speed)
            dampers.scale(speed / slowed);
    }
    {
        const Vector way = Normalize(friction.force);
        const float slowed = Dot(friction.force * body.perMass * dt, way), speed = std::fabs(Dot(velocity, way));
        IF (slowed > speed)
            friction.scale(speed / slowed);
    }

    const Vector force = (springs.force + dampers.force) + friction.force;
    const Vector impulse = force * dt, torque = ((springs.torque + dampers.torque) + friction.torque) * dt;
    body.velocity = MulAdd(impulse, body.perMass, velocity);
    body.angularMomentum = body.angularMomentum + torque;
    body.angularVelocity = Transform(body.angularMomentum, Matrix{ { body.base, body.at + Body::kWorldInverseInertia } });

    IF (counted == 0 || !(dt > 0.001f))
        return;
    const Vector arm = arms * (1.0f / float(counted));
    frame.push.impulse = impulse;
    frame.push.torque = torque;
    const Vector place = Own(body, arm);
    frame.push.place = place;
    for (uint32_t i = 0; i < 3; i++)
        lift::Store<float>(body.base, frame.push.at + 0x30 + i * 4, 0.0f);
    t_context->r4.u64 = frame.push.at;
    t_context->f1.f64 = 1.0;
    Call(body, Virtual::Hit);
    IF (body.world == 0 || uint8_t(Call(body, Virtual::TellsWorld)) == 0)
        return;
    TellWallHit(body, frame.at + Frame::kEvent, touches[0].surfaceAt, Normalize(force), arm, place, impulse, Vector{});
}
PHYSICS_MODEL(8266F8F8, None, 0x0)
{
    Resolve(Arg<Body>(base, ctx.r3), WallTouches{ base, ctx.r4.u32, ctx.r5.u32 }, float(ctx.f1.f64));
}
} // namespace springy_walls

// ---- a body against triangles -------------------------------------------------------------------------------------
namespace meet_triangles
{
PHYSICS_BRANCHES
constexpr uint8_t kRumbleStrip = 6; // (its place in surfaceTypes.xml)

static bool Meet(Body body, uint32_t triangles, uint32_t count, float dt)
{
    const StackFrame frame(body.base, 10896);
    IF (Call(body, Virtual::Asleep) != 0)
        return false;
    uint8_t* const base = body.base;
    const Vector middle = ToWorld(body, body.spheresCentre), half = body.spheresHalf;
    const uint32_t spheres = body.spheres;
    Vector centres[24], velocities[24]; // (the game has room for as many)
    for (uint32_t i = 0; i < spheres; i++)
    {
        centres[i] = ToWorld(body, body.sphereCentre(i));
        velocities[i] = VelocityAt(body, Transform(body.sphereCentre(i), Matrix{ { base, body.at + Body::kOrientation } }));
    }
    const bool brief = dt <= 0.04f;
    WallTouches hard{ base, frame.at + 1056, 0 }, springy{ base, frame.at + 5856, 0 };
    const SurfaceTable surfaces{ { base, body.world } };

    for (uint32_t t = 0; t < count; t++)
    {
        const Contact triangle{ { base, lift::Load<uint32_t>(base, triangles + t * 4) } };
        const Vector normal = triangle.normal, corner = triangle.corner(0).position;
        // the box round the spheres first, as far behind the triangle as it can have got this frame
        const float reach = (std::fabs(Dot(body.up, normal) * half[1]) + std::fabs(Dot(body.right, normal) * half[0])) + std::fabs(Dot(body.forward, normal) * half[2]);
        const float gap = Dot(middle - corner, normal), moved = Dot(body.velocity * dt + body.movedOut, normal);
        const float furthest = Pick(moved - -1.5f, -1.5f, moved);
        IF (gap - reach > 0.0f || gap + reach < furthest)
            continue;
        for (uint32_t i = 0; i < spheres; i++)
        {
            Vector centre = centres[i];
            float radius = body.sphereRadius(i), depth = Dot(centre - corner, normal) - radius;
            IF (!(depth < 0.0f) || depth <= furthest || !triangle::Within(triangle, centre, radius))
                continue;
            const float least = lift::Load<float>(base, 0x829B6918); // 0.08 m
            IF (triangle.surface == kRumbleStrip && body.isCar == 1 && radius > least)
            {
                // so that a car can pass over it: only the bottom of the sphere
                centre = centre - body.up * (radius - least);
                radius = least;
                depth = Dot(centre - corner, normal) - radius;
                IF (!(depth < 0.0f) || depth <= furthest || !triangle::Within(triangle, centre, radius))
                    continue;
            }
            const Surface surface = surfaces[triangle.surface];
            const float came = MulAdd(Dot(velocities[i], normal), dt, Dot(body.movedOut, normal));
            const auto cameFromFront = [&] { return !(came - 0.1f >= depth); }; // it was in front of it a frame ago
            WallTouches* to = &hard;
            IF (surface.springy != 0 && brief)
            {
                IF (!(depth > -0.55f) && !cameFromFront())
                    continue;
                to = &springy;
            }
            else IF (!cameFromFront())
                continue;
            IF (to->count >= WallTouch::kMost)
                continue;
            const WallTouch touch = (*to)[to->count++];
            touch.normal = normal;
            touch.arm = (centre - normal * radius) - body.position;
            touch.bounce = surface.bounce;
            touch.depth = -depth;
            touch.surfaceAt = surface.at;
        }
    }

    bool hit = false;
    IF (hard.count != 0)
    {
        // the least move that brings every sphere out
        Vector move = {};
        for (uint32_t i = 0; i < hard.count; i++)
        {
            const float left = hard[i].depth - Dot(move, hard[i].normal);
            IF (left > 0.0f)
                move = move + hard[i].normal * left;
        }
        hard_walls::Resolve(body, hard, move);
        hit = true;
    }
    IF (springy.count != 0)
        springy_walls::Resolve(body, springy, dt);
    for (int i = 2; i >= 0; i--)
        lift::Store<float>(base, body.at + 0x4C0 + i * 4, 0.0f);
    return hit;
}
PHYSICS_MODEL(82671F08, Int, 0x0)
{
    ctx.r3.u64 = Meet(Arg<Body>(base, ctx.r3), ctx.r4.u32, ctx.r5.u32, float(ctx.f1.f64));
}
} // namespace meet_triangles

namespace car_meets_triangles
{
PHYSICS_BRANCHES
// A car then looks for the ground under its wheels, which come down out of their arches no faster than their springs let them
static bool Meet(Car car, uint32_t triangles, uint32_t count, float dt)
{
    const StackFrame frame(car.base, 128);
    const bool hit = meet_triangles::Meet(Body{ { car.base, car.at } }, triangles, count, dt);
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        IF (wheel.touching)
            wheel.spring = AtLeast(SubMul(wheel.spring, wheel.springSpeed, dt), wheel.travelTop);
    }
    for (uint32_t i = 0; i < 4; i++)
        FindGround(car, triangles, count, i, false);
    for (uint32_t i = 0; i < 4; i++)
        geometry::Place(car, i);
    return hit;
}
PHYSICS_MODEL(826687D0, Int, 0x0)
{
    ctx.r3.u64 = Meet(Arg<Car>(base, ctx.r3), ctx.r4.u32, ctx.r5.u32, float(ctx.f1.f64));
}
} // namespace car_meets_triangles

namespace meet_track
{
PHYSICS_BRANCHES
static uint32_t CallVirtual(uint8_t* base, uint32_t object, uint32_t which)
{
    PPCContext& ctx = *t_context;
    ctx.r3.u64 = object;
    PPC_CALL_INDIRECT_FUNC(lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, object) + which));
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u32;
}
static float Least(float a, float b) { return b < a ? b : a; }
static float Most(float a, float b) { return b > a ? b : a; }
// The triangles near a body, and the body against them: near is a box around it, stretched to where it was a step ago
static uint32_t Meet(Body body, float dt)
{
    constexpr uint32_t kMost = 10000, kLockAt = 0x4068;
    const StackFrame frame(body.base, 40176);
    IF (CallVirtual(body.base, body.at, Virtual::Asleep) != 0)
        return 0;
    const Vector place = body.position, size = Point(body.radius, body.radius, body.radius);
    const Vector from = place - size, to = place + size;
    const Vector was = place - LimitLength(body.velocity * dt, 10.0f);
    const uint32_t box = frame.at + 112, found = frame.at + 144;
    lift::StoreV(body.base, box, Point(Least(from[0], was[0]), Least(from[1], was[1]), Least(from[2], was[2]), from[3]).v);
    lift::StoreV(body.base, box + 16, Point(Most(to[0], was[0]), Most(to[1], was[1]), Most(to[2], was[2]), to[3]).v);
    // the track's own search, one at a time where the world says so
    const World world{ { body.base, body.world } };
    IF (world.awakeOnly != 0)
        CallGame(__imp__RtlEnterCriticalSection, body.base, world.at + kLockAt);
    const uint32_t track = CallVirtual(body.base, world.at, 100);
    t_context->r4.u64 = box, t_context->r5.u64 = kMost, t_context->r6.u64 = found;
    const uint32_t count = CallVirtual(body.base, track, 4);
    IF (world.awakeOnly != 0)
        CallGame(__imp__RtlLeaveCriticalSection, body.base, world.at + kLockAt);
    t_context->r4.u64 = found, t_context->r5.u64 = count;
    t_context->f1.f64 = dt;
    return CallVirtual(body.base, body.at, Virtual::MeetTriangles);
}
PHYSICS_MODEL(8266F718, Int, 0x0)
{
    ctx.r3.u64 = Meet(Arg<Body>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace meet_track
} // namespace physics

PHYSICS_REPLACE(82671180, physics::wall_impulse)
PHYSICS_REPLACE(82671860, physics::hard_walls)
PHYSICS_REPLACE(8266F8F8, physics::springy_walls)
PHYSICS_REPLACE(82671F08, physics::meet_triangles)
PHYSICS_REPLACE(826687D0, physics::car_meets_triangles)
PHYSICS_REPLACE(8266F718, physics::meet_track)
