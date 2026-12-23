// A frame of the whole world (the game's 82673CB0), and what a thing by the road does once it is hit (82676140).
#include "physics/proving.h"
#include "physics/world.h"
#include "physics/forces.h"

#include "ppc_recomp_shared.h"

namespace physics
{
// ---- things that were knocked over --------------------------------------------------------------------------------
namespace coming_to_rest
{
PHYSICS_BRANCHES
// Whether it can go back to sleep: it has been slow for 2 s and stands as it did, or it fell out of the world
static bool Ready(Loose thing, float dt)
{
    const Body body = thing.body();
    const Vector velocity = body.velocity;
    const auto place = [&](uint32_t at) { return Axes::At(body.base, body.at + at); };
    IF (!(Dot(velocity, velocity) < 4.0f)) // 2 m/s
    {
        IF (velocity[1] < -80.0f)
            return true;
        thing.still = 0.0f;
        return false;
    }
    const Axes now = place(Body::kOrientation), then = place(Loose::kStillAs);
    for (int i = 0; i < 3; i++)
        IF (Dot(now.row[i], then.row[i]) < 0.85f) // it has turned by 32 degrees since
        {
            thing.still = 0.0f;
            for (uint32_t k = 0; k < 48; k += 8)
                lift::Store<uint64_t>(body.base, body.at + Loose::kStillAs + k, lift::Load<uint64_t>(body.base, body.at + Body::kOrientation + k));
            return false;
        }
    thing.still = dt + thing.still;
    return thing.still > 2.0f;
}
PHYSICS_MODEL(82676018, Int, 0x0)
{
    ctx.r3.u64 = Ready(Arg<Loose>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace coming_to_rest

namespace loose_step
{
PHYSICS_BRANCHES
constexpr float kFastestTurn = 30.0f; // rad/s

// It flies and tumbles freely: only the track and what it hits stop it
static void Step(Loose thing, float dt)
{
    const StackFrame frame(thing.base, 176);
    const Body body = thing.body();
    IF (thing.asleep != 0)
        return;
    IF (coming_to_rest::Ready(thing, dt))
    {
        PPCContext& ctx = *t_context; // (a virtual: to sleep)
        uint8_t* const base = body.base;
        ctx.r3.u64 = body.at + 0x4E0;
        PPC_CALL_INDIRECT_FUNC(lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, body.at + 0x4E0) + 0x68));
        ctx.fpscr.disableFlushMode();
        return;
    }
    const Matrix inertia{ { body.base, body.at + Loose::kInertia } }, inverse{ { body.base, body.at + Body::kWorldInverseInertia } };
    body.velocity = MulAdd(Point(0.0f, body.mass * -kGravity, 0.0f) * body.perMass, dt, body.velocity);

    // a body turning about no axis of its own wobbles (Euler's equations)
    const Vector turning = body.angularVelocity;
    const Vector change = Transform(Cross(Transform(turning, inertia), turning) + Vector{}, inverse);
    body.angularVelocity = MulAdd(change, dt, turning);
    body.angularMomentum = Transform(body.angularVelocity, inertia);
    const float squared = Dot(body.angularVelocity, body.angularVelocity);
    IF (squared > kFastestTurn * kFastestTurn)
    {
        body.angularVelocity = body.angularVelocity * (kFastestTurn / Sqrt(squared));
        body.angularMomentum = Transform(body.angularVelocity, inertia);
    }
    body.position = MulAdd(body.velocity, dt, body.position);
    (Axes::At(body.base, body.at + Body::kOrientation) * About(body.angularVelocity * dt)).store(body.base, body.at + Body::kOrientation);
    TurnInertia(Car{ { body.base, body.at } });
}
PHYSICS_MODEL(82676140, None, 0x0)
{
    Step(Arg<Loose>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace loose_step

// ---- a frame of everything ----------------------------------------------------------------------------------------
namespace world_step
{
PHYSICS_BRANCHES
static uint32_t Call(uint8_t* base, uint32_t body, uint32_t which, float dt)
{
    PPCContext& ctx = *t_context;
    ctx.r3.u64 = body;
    ctx.f1.f64 = dt;
    PPC_CALL_INDIRECT_FUNC(lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, body) + which));
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u32;
}
constexpr uint32_t kAsleep = 0x0, kMeetTrack = 0x20, kMost = 500;
static bool Elsewhere(uint8_t* base, uint32_t body) { return lift::Load<uint32_t>(base, body + 0x4D4) != 0; } // not stepped here

static void Step(World world, float dt)
{
    const StackFrame frame(world.base, 2192);
    uint8_t* const base = world.base;
    const World::List cars = world.cars(), things = world.things();
    const auto awake = [&]
    {
        std::vector<uint32_t> found;
        for (uint32_t i = 0; i < things.count && found.size() < kMost; i++)
            if (Call(base, things[i], kAsleep, dt) == 0)
                found.push_back(things[i]);
        return found;
    };
    const std::vector<uint32_t> moving = awake();

    Slipstream(base, world.at);
    for (uint32_t i = 0; i < cars.count; i++)
    {
        const Car car{ { base, cars[i] } };
        if (!Elsewhere(base, car.at))
            StepCar(car, dt);
        else if (car.light != 0)
            StepElsewhere(car, dt);
    }
    for (const uint32_t thing : moving)
        if (!Elsewhere(base, thing))
            loose_step::Step(Loose{ { base, thing } }, dt);

    // every pair that can meet
    const auto meet = [&](uint32_t a, uint32_t b) { Collide(Body{ { base, a } }, Body{ { base, b } }, dt); };
    for (uint32_t i = 0; i < cars.count; i++)
    {
        for (uint32_t j = i + 1; j < cars.count; j++)
            meet(cars[i], cars[j]);
        for (uint32_t j = 0; j < things.count; j++)
            meet(cars[i], things[j]);
    }
    for (const uint32_t thing : moving)
        for (uint32_t j = 0; j < things.count; j++)
            meet(thing, things[j]);

    // then the track itself: walls and ground
    for (uint32_t i = 0; i < cars.count; i++)
        Call(base, cars[i], kMeetTrack, dt);
    IF (world.awakeOnly == 0)
        for (uint32_t i = 0; i < things.count; i++)
            Call(base, things[i], kMeetTrack, dt);
    else
        for (const uint32_t thing : awake()) // (some woke up just now)
            Call(base, thing, kMeetTrack, dt);
}
PHYSICS_MODEL(82673CB0, None, 0x0)
{
    Step(Arg<World>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace world_step

namespace world_frame
{
PHYSICS_BRANCHES
// A frame of the game: in one go down to 50 frames a second, else in as many equal parts as it takes to be that fine. (A car
// divides each into substeps of 1/239 s again)
static void Step(World world, float dt)
{
    const StackFrame frame(world.base, 128);
    const float scaled = Settings(world.base).TimeScale * dt;
    IF (scaled < 1e-5f)
        return;
    const float time = Clamp(scaled, 1e-5f, 0.2f);
    const World::List cars = world.cars();
    proving::Run(world);
    for (uint32_t i = 0; i < cars.count; i++)
    {
        const Car car{ { world.base, cars[i] } };
        car.askedPedals = car.pedals;
        car.askedSteer = car.steerWord;
    }
    const uint32_t parts = uint32_t(int32_t(int64_t(std::ceil(double(time * 50.0f)))));
    const float part = time / float(parts);
    for (uint32_t i = 0; i < parts; i++)
        world_step::Step(world, part);
    CallGame(sub_82674760, world.base, world.at); // tells the rest of the game what happened
}
PHYSICS_MODEL(82674A78, None, 0x0)
{
    Step(Arg<World>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace world_frame
} // namespace physics

PHYSICS_REPLACE(82676018, physics::coming_to_rest)
PHYSICS_REPLACE(82676140, physics::loose_step)
PHYSICS_REPLACE(82673CB0, physics::world_step)
PHYSICS_REPLACE(82674A78, physics::world_frame)
