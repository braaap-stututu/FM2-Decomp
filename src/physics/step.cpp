// A frame of one car (the game's 8266B7C0): some substeps, each the forces on the car as it stands, a step by them, and
// the new contact with the ground.
#include "physics/forces.h"
#include "physics/state.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_82669FB0); // before the substeps: the controls, damage, tyre heat
PPC_FUNC(sub_8266B770); // before each: gears, boosts, assists
PPC_FUNC(sub_82669840); // how the steering turns
PPC_FUNC(sub_82665208); // a wheel's contact with the ground
PPC_FUNC(sub_8265DC68); // where its hub and axle are
PPC_FUNC(sub_82663170);
PPC_FUNC(sub_8265D270);
PPC_FUNC(sub_8265D340);
PPC_FUNC(sub_826633D0);
PPC_FUNC(sub_825741C0); // makes a 3x3 orthogonal
PPC_FUNC(sub_82663DF0); // TireAeroHack
PPC_FUNC(sub_8265D7B8); // the acceleration cameras and gauges show

namespace physics
{
// ---- the rates of change of the state ---------------------------------------------------------------------------
namespace rates
{
PHYSICS_BRANCHES
static void Find(Car car, Rates rates, float dt)
{
    const StackFrame frame(car.base, 112);
    forces::Sum(car, Out{ { car.base, rates.at } }, Out{ { car.base, rates.at + 0x10 } }, dt);
    t_context->r4.u64 = rates.at;
    CallGame(sub_82669840, car.base, car.at, dt);
    IF (car.driven == 2)
        drivetrain_4wd::Accelerate(car, rates);
    else
        drivetrain::Accelerate(car, rates);
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        const WheelRates to = rates.wheel(i);
        to.spring = -wheel.springSpeed;
        // (Record puts these back)
        to.record[0] = wheel.peakForward;
        to.record[1] = wheel.peakSide;
        for (uint32_t h = 0; h < 5; h++) // the forces and slips
            to.record[2 + h] = wheel.history(h).now;
        to.record[7] = wheel.suspensionLoad;
        to.record[8] = wheel.slideSide;
        to.record[9] = wheel.groundSpeed;
        to.record[10] = wheel.slideForward;
    }
}
PHYSICS_MODEL(8266B560, None, 0x0)
{
    Find(Car{ { base, ctx.r3.u32 } }, Rates{ { base, ctx.r4.u32 } }, float(ctx.f1.f64));
}
} // namespace rates

// ---- the record of the last four substeps -----------------------------------------------------------------------
namespace record
{
PHYSICS_BRANCHES
static void Add(Car car, History history, bool swapped = false)
{
    const uint32_t place = car.substep;
    const float now = history.now;
    // (the compiler adds the first history up in another order)
    const float left = now - history.last[place];
    const float sum = swapped ? (((left + history.last[0]) + history.last[1]) + history.last[3]) + history.last[2]
                              : (((left + history.last[3]) + history.last[2]) + history.last[1]) + history.last[0];
    history.mean = sum * 0.25f;
    history.last[place] = now;
}

static void Record(Car car, Rates rates)
{
    car.acceleration = rates.force * car.perMass;
    for (uint32_t i = 0; i < 3; i++)
    {
        // (the same, with the values kept apart from their means)
        const float now = lift::Load<float>(car.base, car.at + 0xE80 + i * 4);
        const uint32_t mean = car.at + Car::kAccelerationMeans + i * 0x14, place = mean + 4 + car.substep * 4u;
        const auto last = [&](uint32_t n) { return lift::Load<float>(car.base, mean + 4 + n * 4); };
        const float sum = (((now - lift::Load<float>(car.base, place) + last(3)) + last(2)) + last(1)) + last(0);
        lift::Store<float>(car.base, mean, sum * 0.25f);
        lift::Store<float>(car.base, place, now);
    }
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        const WheelRates from = rates.wheel(i);
        wheel.peakForward = from.record[0];
        wheel.peakSide = from.record[1];
        for (uint32_t h = 0; h < 5; h++)
            wheel.history(h).now = from.record[2 + h];
        wheel.suspensionLoad = from.record[7];
        wheel.slideSide = from.record[8];
        wheel.groundSpeed = from.record[9];
        wheel.slideForward = from.record[10];
        for (uint32_t h = 0; h < Wheel::kHistories; h++)
            Add(car, wheel.history(h), h == 0);
    }
    car.substep = (car.substep + 1) & 3;
    car.engine.acceleration = rates.engine;
}
PHYSICS_MODEL(82662A60, None, 0x0)
{
    Record(Car{ { base, ctx.r3.u32 } }, Rates{ { base, ctx.r4.u32 } });
}
} // namespace record

// ---- a substep --------------------------------------------------------------------------------------------------
namespace substep
{
PHYSICS_BRANCHES
// Each wheel's contact with the ground, then where that puts the wheels (82668870)
static void Contacts(Car car)
{
    const StackFrame frame(car.base, 112);
    for (uint32_t i = 0; i < 4; i++)
    {
        t_context->r4.u64 = i;
        CallGame(sub_82665208, car.base, car.at);
    }
    const StackFrame inner(car.base, 112); // (a virtual: 82664C60)
    for (uint32_t i = 0; i < 4; i++)
    {
        t_context->r4.u64 = i;
        CallGame(sub_8265DC68, car.base, car.at);
    }
}
static void Step(Car car, float dt)
{
    const StackFrame frame(car.base, 544);
    const State state{ { car.base, frame.at + 80 } };
    const Rates found{ { car.base, frame.at + 256 } };
    car.stepping = state.at;
    save_state::Save(car, state);
    rates::Find(car, found, dt);
    integrate::Step(car, state, state, found, dt);
    load_state::Load(car, state);
    Contacts(car);
    record::Record(car, found);
    car.stepping = 0;
}
PHYSICS_MODEL(8266B6D8, None, 0x0)
{
    Step(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace substep

// ---- the clutch taking hold and slipping ------------------------------------------------------------------------
namespace clutch_state
{
PHYSICS_BRANCHES
static void Update(Car car)
{
    const Engine engine = car.engine;
    const float gears = car.gearboxOut * car.currentRatio(); // the speed the wheels would turn the engine at
    const float slip = engine.speed - gears;
    const float torque = std::fabs(engine.torque);
    const float holds = AtLeast(torque + 4.0f, car.clutchLeast) * (1.0f - car.clutchPedal);
    IF (car.declutched == 0)
    {
        IF (torque > holds * 1.01999998f) // more than it can hold
            car.declutched = 1;
    }
    else IF (!(torque > holds))
    {
        // it takes hold where the two speeds meet (or pass each other)
        const bool met = (car.clutchSlip > 0.0f) != (slip > 0.0f);
        bool takes;
        IF (car.clutchMode == 2)
            takes = std::fabs(slip) < lift::Load<float>(car.base, 0x829B6704) || met; // 31.4 rad/s, 300 rpm
        else
            takes = !(car.clutchPedal >= 0.99000001f) && met;
        IF (takes)
        {
            engine.speed = gears;
            const float fastest = engine.mapLast;
            IF (gears > fastest)
            {
                // the engine can't turn that fast: it slows the driven wheels down instead
                const float slower = fastest / gears;
                engine.speed = fastest;
                car.gearboxOut = car.gearboxOut * slower;
                const uint32_t wheels = car.driven == 2 ? 4 : 2;
                for (uint32_t i = 0; i < wheels; i++)
                    car.driveWheel(i).spin = car.driveWheel(i).spin * slower;
            }
            car.declutched = 0;
        }
    }
    car.clutchSlip = slip;
}
PHYSICS_MODEL(82662870, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } });
}
} // namespace clutch_state

// ---- after each substep: what changes slowly --------------------------------------------------------------------
namespace slow
{
PHYSICS_BRANCHES
static void Update(Car car, float dt)
{
    const StackFrame frame(car.base, 128);
    IF (car.light == 0)
    {
        CallGame(sub_82663170, car.base, car.at, dt);
        CallGame(sub_8265D270, car.base, car.at, dt);
    }
    CallGame(sub_8265D340, car.base, car.at, dt);
    CallGame(sub_826633D0, car.base, car.at, dt);

    const Settings settings(car.base);
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        IF (car.light == 0)
        {
            const float heat = wheel.brakeHeat;
            const float cooling = MulAdd(settings.brakeCoolingPerSpeed, Length(car.velocity), settings.brakeCooling) * heat;
            const float heating = std::fabs(wheel.spin) * wheel.brake * settings.brakeHeating;
            wheel.brakeHeat = Clamp(MulAdd(MulSub(heating, wheel.brakeStrength, cooling), dt, heat), 0.0f, 1.0f);
        }
        const float slip = wheel.slipMean * 0.100000001f, lately = wheel.slipLately;
        float rate = lift::Load<float>(car.base, 0x829B672C); // 4 down, 3 up
        IF (slip > lately)
            rate = lift::Load<float>(car.base, 0x829B6728);
        wheel.slipLately = Clamp(MulAdd((slip - lately) * rate, dt, lately), 0.0f, 1.0f);
    }

    car.sinceSquared = dt + car.sinceSquared;
    IF (car.sinceSquared > 60.0f)
    {
        CallGame(sub_825741C0, car.base, car.at + Car::kOrientation);
        car.sinceSquared = 0.0f;
    }
    const float perStep = 1.0f / dt;
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        const float now = wheel.slipForwardMean, last = wheel.slipForwardMeanLast;
        wheel.slipForwardMeanLast = now;
        wheel.slipForwardMeanRate = (now - last) * perStep;
    }
    car.clutchTime = car.clutchTime + dt;
}
PHYSICS_MODEL(82668280, None, 0x0)
{
    Update(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64));
}
} // namespace slow

// ---- a frame ----------------------------------------------------------------------------------------------------
namespace frame
{
PHYSICS_BRANCHES
// time: the frame's length; nominal: 1/60 s
static void Step(Car car, float time, double nominal)
{
    const StackFrame stack(car.base, 144);
    time = Select(time - 0.100000001f, 0.100000001f, time); // a long frame slows the game down
    CallGame(sub_82669FB0, car.base, car.at, time);
    // six substeps in 1/60 s, more in a longer frame
    const double wanted = std::ceil(double(uint32_t(Settings(car.base).substeps)) * double(time) / nominal);
    const uint32_t substeps = std::max(uint32_t(int64_t(wanted)), 1u);
    const float dt = time / float(substeps);
    for (uint32_t i = 0; i < substeps; i++)
    {
        CallGame(sub_8266B770, car.base, car.at, dt);
        substep::Step(car, dt);
        slow::Update(car, dt);
        clutch_state::Update(car);
    }
    CallGame(sub_82663DF0, car.base, car.at, time);
    CallGame(sub_8265D7B8, car.base, car.at, time);
}
PHYSICS_MODEL(8266B7C0, None, 0x0)
{
    Step(Car{ { base, ctx.r3.u32 } }, float(ctx.f1.f64), ctx.f2.f64);
}
} // namespace frame
} // namespace physics

PHYSICS_REPLACE(8266B560, physics::rates)
PHYSICS_REPLACE(82662A60, physics::record)
PHYSICS_REPLACE(8266B6D8, physics::substep)
PHYSICS_REPLACE(82662870, physics::clutch_state)
PHYSICS_REPLACE(82668280, physics::slow)
PHYSICS_REPLACE(8266B7C0, physics::frame)
