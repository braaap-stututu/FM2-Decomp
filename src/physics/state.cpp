// What moves, and how a substep moves it: the state is copied out of the car (8265D198), stepped by its rates
// (82662E48) and put back (8266A090, up to the call that derives the rest).
#include "physics/state.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_82573400); // turns a 3x3 by a rotation vector
PPC_FUNC(sub_82668230); // the world inertia and what else follows from the state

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
    CallGame(sub_82668230, car.base, car.at);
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
    lift::VSet(t_context->v1.u8, (to.angularVelocity * dt).v);
    t_context->r4.u64 = from.at + State::kOrientation;
    CallGame(sub_82573400, car.base, to.at + State::kOrientation);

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
