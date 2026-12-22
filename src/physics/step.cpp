// A frame of one car (the game's 8266B7C0): some substeps, each the forces on the car as it stands, a step by them, and
// the new contact with the ground.
#include "physics/forces.h"
#include "physics/rotation.h"
#include "physics/state.h"

#include "ppc_recomp_shared.h"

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
    steering::Turn(car, rates, dt);
    IF (car.driven == Drive::AllWheels)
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
    Find(Arg<Car>(base, ctx.r3), Arg<Rates>(base, ctx.r4), float(ctx.f1.f64));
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
    Record(Arg<Car>(base, ctx.r3), Arg<Rates>(base, ctx.r4));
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
        contact::Follow(car, i);
    const StackFrame inner(car.base, 112); // (a virtual: 82664C60)
    for (uint32_t i = 0; i < 4; i++)
        geometry::Place(car, i);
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
    Step(Arg<Car>(base, ctx.r3), float(ctx.f1.f64));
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
        IF (torque > holds * 1.02f) // more than it can hold
            car.declutched = 1;
    }
    else IF (!(torque > holds))
    {
        // it takes hold where the two speeds meet (or pass each other)
        const bool met = (car.clutchSlip > 0.0f) != (slip > 0.0f);
        bool takes;
        IF (car.clutchMode == ClutchMode::Driving)
            takes = std::fabs(slip) < Variables(car.base).clutchTakesHold || met;
        else
            takes = !(car.clutchPedal >= 0.99f) && met;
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
                const uint32_t wheels = car.drivenWheels();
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
    Update(Arg<Car>(base, ctx.r3));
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
        turbo::Update(car, dt);
        supercharger::Update(car, dt);
    }
    gusts::Update(car, dt);
    judder::Update(car, dt);

    const Settings settings(car.base);
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        IF (car.light == 0)
        {
            const float heat = wheel.brakeHeat;
            const float cooling = MulAdd(settings.RotorTempCoolWithVel, Length(car.velocity), settings.RotorTempCoolAlways) * heat;
            const float heating = std::fabs(wheel.spin) * wheel.brake * settings.RotorTempHeat;
            wheel.brakeHeat = Clamp(MulAdd(MulSub(heating, wheel.brakeStrength, cooling), dt, heat), 0.0f, 1.0f);
        }
        const float slip = wheel.slipMean * 0.1f, lately = wheel.slipLately;
        float rate = Variables(car.base).slipLatelyDown;
        IF (slip > lately)
            rate = Variables(car.base).slipLatelyUp;
        wheel.slipLately = Clamp(MulAdd((slip - lately) * rate, dt, lately), 0.0f, 1.0f);
    }

    car.sinceSquared = dt + car.sinceSquared;
    IF (car.sinceSquared > 6e1f)
    {
        const Axes axes = Orthogonal(Axes::At(car.base, car.at + Car::kOrientation));
        for (uint32_t i = 0; i < 3; i++)
            lift::StoreV(car.base, car.at + Car::kOrientation + i * 16, axes.row[i].v);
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
    Update(Arg<Car>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace slow

// ---- a frame ----------------------------------------------------------------------------------------------------
namespace frame
{
PHYSICS_BRANCHES
// time: the frame's length; scale: 1 (of time?)
static void Step(Car car, float time, double scale)
{
    const StackFrame stack(car.base, 144);
    time = Select(time - 0.1f, 0.1f, time); // a long frame slows the game down
    before_frame::Update(car, time);
    // 239 a second, rounded up: four in 1/60 s
    const double wanted = std::ceil(double(uint32_t(Settings(car.base).CarPhysicsUpdateHz)) * double(time) / scale);
    const uint32_t substeps = std::max(uint32_t(int64_t(wanted)), 1u);
    const float dt = time / float(substeps);
    for (uint32_t i = 0; i < substeps; i++)
    {
        before_substep::Update(car, dt);
        substep::Step(car, dt);
        slow::Update(car, dt);
        clutch_state::Update(car);
    }
    ForceFeedback(car, time);
    shown::Update(car, time);
}
PHYSICS_MODEL(8266B7C0, None, 0x0)
{
    Step(Arg<Car>(base, ctx.r3), float(ctx.f1.f64), ctx.f2.f64);
}
} // namespace frame
namespace elsewhere
{
PHYSICS_BRANCHES
// A car that another console moves (in an online race): only what changes slowly
static void Step(Car car, float time)
{
    const StackFrame stack(car.base, 128);
    time = Select(time - 0.1f, 0.1f, time);
    const double wanted = std::ceil(double(uint32_t(Settings(car.base).CarPhysicsUpdateHz)) * double(time));
    const uint32_t substeps = std::max(uint32_t(int64_t(wanted)), 1u);
    for (uint32_t i = 0; i < substeps; i++)
        slow::Update(car, time / float(substeps));
}
PHYSICS_MODEL(82669B08, None, 0x0)
{
    Step(Arg<Car>(base, ctx.r3), float(ctx.f1.f64));
}
} // namespace elsewhere
void StepElsewhere(Car car, float dt) { elsewhere::Step(car, dt); }
void StepCar(Car car, float dt) { frame::Step(car, dt, 1.0); }
} // namespace physics

PHYSICS_REPLACE(8266B560, physics::rates)
PHYSICS_REPLACE(82662A60, physics::record)
PHYSICS_REPLACE(8266B6D8, physics::substep)
PHYSICS_REPLACE(82662870, physics::clutch_state)
PHYSICS_REPLACE(82668280, physics::slow)
PHYSICS_REPLACE(8266B7C0, physics::frame)
PHYSICS_REPLACE(82669B08, physics::elsewhere)
