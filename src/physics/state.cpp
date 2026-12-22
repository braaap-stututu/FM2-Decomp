// What moves, and how a substep moves it: the state is copied out of the car (8265D198), stepped by its rates
// (82662E48) and put back (8266A090, up to the call that derives the rest).
#include "physics/state.h"
#include "physics/forces.h"
#include "physics/rotation.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_8242DD68); // tan
PPC_FUNC(sub_8242D7A0); // atan

namespace physics
{
// between -most and most
static float Within(float x, float most)
{
    return Clamp(x, Lower(-most, most), Higher(-most, most));
}
static void CopyRows(uint8_t* base, uint32_t to, uint32_t from)
{
    for (uint32_t i = 0; i < 48; i += 8)
        lift::Store<uint64_t>(base, to + i, lift::Load<uint64_t>(base, from + i));
}

namespace save_state
{
PHYSICS_BRANCHES
void Save(Car car, State state)
{
    state.position = car.position;
    CopyRows(car.base, state.at + State::kOrientation, car.at + 0x20);
    state.velocity = car.velocity;
    state.angularMomentum = car.angularMomentum;
    state.angularVelocity = car.angularVelocity;
    state.steer = car.steer;
    state.steerWheel = car.steerWheel;
    state.engineSpeed = car.engine.speed;
    state.clutchPedal = car.clutchPedal;
    for (uint32_t i = 0; i < 4; i++)
    {
        state.wheel(i).spring = car.wheel(i).spring;
        state.wheel(i).spin = car.wheel(i).spin;
        state.wheel(i).angle = car.wheel(i).angle;
    }
}
PHYSICS_MODEL(8265D198, None, 0x0)
{
    Save(Car{ { base, ctx.r3.u32 } }, State{ { base, ctx.r4.u32 } });
}
} // namespace save_state

// ---- what follows from the state --------------------------------------------------------------------------------
namespace inertia
{
PHYSICS_BRANCHES
// The body's inertia and its inverse, turned with the car
static void Turn(Car car)
{
    const Axes axes = Axes::At(car.base, car.at + Car::kOrientation);
    InWorld(Axes::At(car.base, car.at + Car::kInertia), axes).store(car.base, car.at + Car::kWorldInertia);
    InWorld(Axes::At(car.base, car.at + Car::kInverseInertia), axes).store(car.base, car.at + Car::kWorldInverseInertia);
}
PHYSICS_MODEL(826752B8, None, 0x0)
{
    Turn(Car{ { base, ctx.r3.u32 - 0x10 } });
}
} // namespace inertia

namespace ackermann
{
PHYSICS_BRANCHES
// Each steered wheel's own angle, so that all wheels go round one point: on the rear axle's line, wheelbase / tan(steer)
// to the side of the car. The inner wheel turns further
static void Turn(Car car)
{
    const StackFrame frame(car.base, 160);
    const float wheelbase = car.wheel(1).placeForward - car.wheel(2).placeForward;
    const auto straight = [](float steer) { return std::fabs(steer) <= 9.99999975e-05f; };
    const auto centre = [&](float steer) { return wheelbase / CallGame(sub_8242DD68, car.base, car.at, steer); };
    const auto own = [&](float centre, Wheel wheel) { return CallGame(sub_8242D7A0, car.base, car.at, wheelbase / (centre - wheel.side)); };
    float to = 0.0f, toShown = 0.0f;
    const bool turns = !straight(car.steer), turnsShown = !straight(car.steerWheel);
    IF (turns)
        to = centre(car.steer);
    IF (turnsShown)
        toShown = centre(car.steerWheel);
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        IF (wheel.steers == 0)
            continue;
        wheel.steer = turns ? own(to, wheel) : float(car.steer);
        wheel.steerShown = turnsShown ? own(toShown, wheel) : float(car.steerWheel);
    }
}
PHYSICS_MODEL(8265F6E8, None, 0x0)
{
    Turn(Car{ { base, ctx.r3.u32 - 0x4E0 } });
}
} // namespace ackermann

namespace derived
{
PHYSICS_BRANCHES
void Update(Car car)
{
    const StackFrame frame(car.base, 96);
    inertia::Turn(car);
    ackermann::Turn(car);
    engine_from_wheels::Update(car);
}
PHYSICS_MODEL(82668230, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } });
}
} // namespace derived

namespace load_state
{
PHYSICS_BRANCHES
void Load(Car car, State state)
{
    const StackFrame frame(car.base, 112);
    car.position = state.position;
    CopyRows(car.base, car.at + 0x20, state.at + State::kOrientation);
    car.velocity = state.velocity;
    car.angularMomentum = state.angularMomentum;
    car.angularVelocity = state.angularVelocity;
    car.steer = state.steer;
    car.steerWheel = Within(state.steerWheel, car.steerWheelMost);
    car.engine.speed = state.engineSpeed;
    car.clutchPedal = state.clutchPedal;
    for (uint32_t i = 0; i < 4; i++)
    {
        car.wheel(i).spring = state.wheel(i).spring;
        car.wheel(i).spin = state.wheel(i).spin;
        car.wheel(i).angle = state.wheel(i).angle;
    }
    derived::Update(car);
}
PHYSICS_MODEL(8266A090, None, 0x0)
{
    Load(Car{ { base, ctx.r3.u32 } }, State{ { base, ctx.r4.u32 } });
}
} // namespace load_state

namespace integrate
{
constexpr float kPi = 3.14159274f, kTurn = 6.28318548f;
constexpr float kFastestTurn = 6.0f; // rad/s: the car never rotates faster

PHYSICS_BRANCHES
// Semi-implicit Euler: the velocities first, then the positions by the new velocities. `to` is mostly `from` itself
void Step(Car car, State to, State from, Rates rates, float dt)
{
    const StackFrame frame(car.base, 240);
    to.velocity = MulAdd(rates.force * car.perMass, dt, from.velocity);
    // rotation is kept as angular momentum
    to.angularMomentum = MulAdd(rates.torque, dt, from.angularMomentum);
    to.angularVelocity = Transform(to.angularMomentum, Matrix{ { car.base, car.at + Car::kWorldInverseInertia } });
    const float turning = Dot(to.angularVelocity, to.angularVelocity);
    IF (turning > kFastestTurn * kFastestTurn)
    {
        to.angularVelocity = to.angularVelocity * (kFastestTurn / Sqrt(turning));
        to.angularMomentum = Transform(to.angularVelocity, Matrix{ { car.base, car.at + Car::kWorldInertia } });
    }
    to.position = MulAdd(to.velocity, dt, from.position);
    (Axes::At(car.base, from.at + State::kOrientation) * About(to.angularVelocity * dt)).store(car.base, to.at + State::kOrientation);

    to.steer = Within(MulAdd(rates.steer, dt, from.steer), car.steerMost);
    float following = (to.steer - from.steerWheel) / dt;
    IF (following < -car.steerSpeedMost)
        following = -car.steerSpeedMost;
    IF (following > car.steerSpeedMost)
        following = car.steerSpeedMost;
    to.steerWheel = Within(MulAdd(following, dt, from.steerWheel), car.steerMost);
    to.engineSpeed = MulAdd(rates.engine, dt, from.engineSpeed);
    to.clutchPedal = Clamp(MulAdd(rates.clutch, dt, from.clutchPedal), 0.0f, 1.0f);

    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        const WheelState was = from.wheel(i), now = to.wheel(i);
        const WheelRates rate = rates.wheel(i);
        // a braked wheel that has almost stopped stops (as one whose spin isn't a number does)
        IF (!(std::fabs(was.spin) > kPi) && !(wheel.braking < 0.800000012f))
        {
            was.spin = 0.0f;
            rate.spin = 0.0f;
        }
        const float a = wheel.travelTop, b = wheel.travelBottom;
        now.spring = Clamp(MulAdd(rate.spring, dt, was.spring), Lower(a, b), Higher(a, b));
        const float spin = MulAdd(rate.spin, dt, was.spin);
        now.spin = spin;
        float angle = MulAdd(spin, dt, was.angle);
        while (angle > kPi)
            angle = angle - kTurn;
        while (angle < -kPi)
            angle = angle + kTurn;
        now.angle = angle;
    }
}
PHYSICS_MODEL(82662E48, None, 0x0)
{
    Step(Car{ { base, ctx.r3.u32 } }, State{ { base, ctx.r4.u32 } }, State{ { base, ctx.r5.u32 } }, Rates{ { base, ctx.r6.u32 } }, float(ctx.f1.f64));
}
} // namespace integrate
} // namespace physics

PHYSICS_REPLACE(8265D198, physics::save_state)
PHYSICS_REPLACE(8266A090, physics::load_state)
PHYSICS_REPLACE(82662E48, physics::integrate)
PHYSICS_REPLACE(826752B8, physics::inertia)
PHYSICS_REPLACE(8265F6E8, physics::ackermann)
PHYSICS_REPLACE(82668230, physics::derived)
