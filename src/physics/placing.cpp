// A car put somewhere: made as new (the game's 82666E30), stood on the track (82669BD0), and saved and brought back whole
// (8265B730, 8265B840), as for a replay.
#include "physics/forces.h"
#include "physics/ground.h"
#include "physics/impact.h"
#include "physics/rotation.h"

#include "ppc_recomp_shared.h"

namespace physics
{
// ---- all that changes in a car while it drives --------------------------------------------------------------------
// (what doesn't is its set-up)
struct Snapshot : Object
{
    static constexpr uint32_t kSize = 0xF30, kWheel = 0x360, kWheelSize = 0x2F0;
    struct Part
    {
        uint32_t here, car, size;
    };
    static constexpr Part kParts[] = {
        { 0x000, 0x10, 0xD0 },    // where it is and how it moves
        { 0x0D0, 0x4C0, 0x18 },   // pushed, simulated, elsewhere
        { 0x0F0, 0xE80, 0xE0 },   // what cameras and gauges show, the assists, the clock
        { 0x1D0, 0x4E4, 0x50 },   // the steering
        { 0x220, 0x624, 0x6C },   // the engine
        { 0x28C, 0xC50, 0x10 },   // the clutch
        { 0x29C, 0xC64, 0x18 },   // the gearbox
        { 0x2B4, 0xD34, 0x18 },   // a gear change, and what is broken of the gearbox and shaft
        { 0x2D0, 0x1030, 0x80 },  // the air: slipstream, broken wings, gusts
        { 0x350, 0x11C0, 0xC },   // the driver's controls
        { 0xF20, 0x3A10, 4 },     // its random numbers
    };
};
static void CopyWords(uint8_t* base, uint32_t to, uint32_t from, uint32_t size)
{
    for (uint32_t i = 0; i < size; i += 4)
        lift::Store<uint32_t>(base, to + i, lift::Load<uint32_t>(base, from + i));
}
static void Clear(uint8_t* base, uint32_t at, uint32_t size)
{
    for (uint32_t i = 0; i < size; i += 4)
        lift::Store<uint32_t>(base, at + i, 0);
}
// A wheel (or a copy of one) keeps its own copy of the triangle it stands on, and points to the corners in that
static void PointToOwnCorners(uint8_t* base, uint32_t wheel)
{
    const uint32_t contact = wheel + 0x120;
    for (uint32_t i = 0; i < 3; i++)
        lift::Store<uint32_t>(base, contact + 4 + i * 4, contact + 0x20 + i * 0x20);
}

namespace save_snapshot
{
PHYSICS_BRANCHES
static uint32_t Save(Car car, Snapshot to)
{
    for (const auto& part : Snapshot::kParts)
        CopyWords(car.base, to.at + part.here, car.at + part.car, part.size);
    for (uint32_t i = 0; i < 4; i++)
    {
        const uint32_t wheel = to.at + Snapshot::kWheel + i * Snapshot::kWheelSize;
        CopyWords(car.base, wheel, car.wheel(i).at, Snapshot::kWheelSize);
        PointToOwnCorners(car.base, wheel);
    }
    return Snapshot::kSize;
}
PHYSICS_MODEL(8265B730, Int, 0x0)
{
    ctx.r3.u64 = Save(Car{ { base, ctx.r3.u32 - 0x4E0 } }, Arg<Snapshot>(base, ctx.r4));
}
} // namespace save_snapshot

namespace load_snapshot
{
PHYSICS_BRANCHES
static void Load(Car car, Snapshot from, bool keepsWho)
{
    const int32_t simulated = car.simulated, elsewhere = car.elsewhere;
    for (const auto& part : Snapshot::kParts)
        CopyWords(car.base, car.at + part.car, from.at + part.here, part.size);
    for (uint32_t i = 0; i < 4; i++)
    {
        CopyWords(car.base, car.wheel(i).at, from.at + Snapshot::kWheel + i * Snapshot::kWheelSize, Snapshot::kWheelSize);
        PointToOwnCorners(car.base, car.wheel(i).at);
    }
    IF (keepsWho) // (who steps it: this console or another)
    {
        car.simulated = simulated;
        car.elsewhere = elsewhere;
    }
}
PHYSICS_MODEL(8265B840, None, 0x0)
{
    Load(Car{ { base, ctx.r3.u32 - 0x4E0 } }, Arg<Snapshot>(base, ctx.r4), ctx.r5.u8 != 0);
}
} // namespace load_snapshot

// ---- as new ---------------------------------------------------------------------------------------------------------
namespace body_as_new
{
PHYSICS_BRANCHES
// At the world's origin, still and level
static void Set(Car car)
{
    Clear(car.base, car.at + 0x4C0, 0x18);
    Clear(car.base, car.at + 0x10, 0xD0);
    const Axes level{ { Point(1.0f, 0.0f, 0.0f), Point(0.0f, 1.0f, 0.0f), Point(0.0f, 0.0f, 1.0f) } };
    level.store(car.base, car.at + Car::kOrientation);
    InWorld(Axes::At(car.base, car.at + Car::kInertia), level).store(car.base, car.at + Car::kWorldInertia);
    InWorld(Axes::At(car.base, car.at + Car::kInverseInertia), level).store(car.base, car.at + Car::kWorldInverseInertia);
}
PHYSICS_MODEL(82671BD0, None, 0x0) { Set(Arg<Car>(base, ctx.r3)); }
} // namespace body_as_new

static void PlaceWheels(Car car)
{
    const StackFrame frame(car.base, 112); // (a virtual: 82664C60)
    for (uint32_t i = 0; i < 4; i++)
        geometry::Place(car, i);
}

namespace as_new
{
PHYSICS_BRANCHES
constexpr uint32_t kFirstRandom = 12345678; // (so every race's chances go the same way, given the same driving)
static void Set(Car car)
{
    const StackFrame frame(car.base, 4032);
    const Snapshot nothing{ { car.base, frame.at + 80 } };
    Clear(car.base, nothing.at, Snapshot::kSize);
    load_snapshot::Load(car, nothing, true);
    lift::Store<uint32_t>(car.base, car.at + Car::kRandom, kFirstRandom);
    body_as_new::Set(car);

    car.steeringBroken = 0.0f, car.steerOffset = car.steeringDamage.worksNew;
    const Engine engine = car.engine;
    engine.speed = car.idleSpeed + 0.1f;
    engine.wear = 0.0f, engine.health = car.engineDamage.worksNew;
    engine.fuel = car.fuelStart;
    engine.torqueScale = 1.0f;
    car.gear = 1, car.gearWanted = 1;
    car.shiftRatio = car.gearRatio(1);
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        wheel.spring = wheel.travelTop; // (hanging)
        wheel.pressure = wheel.coldPressure;
        wheel.treadLeft = wheel.treadMiddle = wheel.treadRight = wheel.coldTemperature;
        wheel.gripAll = wheel.gripSide = wheel.gripForward = 1.0f;
        wheel.judderWay = 1.0f, wheel.loadScale = 1.0f;
    }
    PlaceWheels(car);

    // nothing is broken
    car.gearboxBroken = 0.0f, car.shiftScale = car.gearboxDamage.worksNew;
    car.shaftBroken = 0.0f, car.inertiaScale = car.shaftDamage.worksNew;
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        wheel.brakeBroken = 0.0f, wheel.brakeHealth = car.brakeDamage.worksNew;
        wheel.damperBroken = 0.0f, wheel.damperHealth = car.suspensionDamage.worksNew;
    }
    car.bodyBroken = 0.0f, car.bodyAeroScale = car.bodyDamage.worksNew;
    car.frontWingBroken = 0.0f, car.frontDownforceScale = car.frontWingDamage.worksNew;
    car.rearWingBroken = 0.0f, car.rearDownforceScale = car.rearWingDamage.worksNew;
    // nor in a slipstream
    car.draftFrontDrag = car.draftBodyDrag = car.draftRearDrag = car.draftFrontDownforce = car.draftRearDownforce = 1.0f;
    car.driveGrip = car.wheel(0).tyre.driveGripFast;
}
PHYSICS_MODEL(82666E30, None, 0x0) { Set(Car{ { base, ctx.r3.u32 - 0x4E0 } }); }
} // namespace as_new
void MakeAsNew(Car car) { as_new::Set(car); }

// ---- on the track ---------------------------------------------------------------------------------------------------
namespace put_down
{
PHYSICS_BRANCHES
constexpr float kAnyHeight = 100000.0f; // m
constexpr float kLeastUp = 0.01f, kLevelEnough = 0.94f; // of the ground's normal: a wall is no ground, and past 20 degrees it stands level
static Vector ToWorld(Car car, Vector point)
{
    const StackFrame frame(car.base, 112);
    return car.toWorld(point);
}
// On the ground under or over where it is now, facing the way it does
static void Put(Car car)
{
    const StackFrame frame(car.base, 40320);
    uint8_t* base = car.base;
    for (const uint32_t axis : { 0x20, 0x30, 0x40 }) // (a car never turned yet)
    {
        const Vector row{ lift::LoadV(base, car.at + axis) };
        IF (Dot(row, row) == 0.0f)
        {
            lift::Store<float>(base, car.at + axis, 1.0f);
            lift::Store<float>(base, car.at + axis + 4, 0.0f);
            lift::Store<float>(base, car.at + axis + 8, 0.0f);
        }
    }
    const uint32_t world = car.surfaces.at;
    IF (world == 0 || CallVirtual(base, world, 100) == 0)
        return; // (no track: it writes that to its log)

    // the ground under the middle of each axle, and as high above it as the car stands
    const Wheel front = car.wheel(0), rear = car.wheel(3);
    const Vector frontAxle = ToWorld(car, Point(0.0f, 0.0f, front.placeForward));
    const Vector rearAxle = ToWorld(car, Point(0.0f, 0.0f, rear.placeForward));
    Vector underFront, underRear;
    track::Ground(base, world, frontAxle, kAnyHeight, kLeastUp, underFront);
    const Contact ground = track::Ground(base, world, rearAxle, kAnyHeight, kLeastUp, underRear);
    const auto raised = [](Vector v, float by) { return Point(v[0], by + v[1], v[2], v[3]); };
    const Vector atFront = raised(underFront, front.radius - front.hubHeight), atRear = raised(underRear, rear.radius - rear.hubHeight);

    const Vector along = atFront - atRear;
    car.position = MulAdd(along, car.frontWeight, atRear);
    Vector up = Point(0.0f, 1.0f, 0.0f);
    IF (ground.at != 0 && ground.normal[1] > kLevelEnough)
        up = ground.normal;
    const Vector forward = Normalize(along), right = Cross(up, forward);
    car.forward = forward;
    car.right = right;
    car.up = Cross(forward, right);
    const Axes straight = Orthogonal(Axes::At(car.orientation()));
    car.right = straight.row[0], car.up = straight.row[1], car.forward = straight.row[2];

    // and its wheels on the triangles there
    for (uint32_t i = 0; i < 4; i++)
        car.wheel(i).spring = car.wheel(i).travelTop;
    constexpr uint32_t kMost = 10000;
    const uint32_t box = frame.at + 208, found = frame.at + 240;
    const Vector size = Point(car.reach, car.reach, car.reach);
    lift::StoreV(base, box, (car.position - size).v);
    lift::StoreV(base, box + 16, (car.position + size).v);
    const uint32_t count = track::Near(base, world, box, kMost, found);
    const StackFrame inner(base, 112); // (82668770)
    for (uint32_t i = 0; i < 4; i++)
        FindGround(car, found, count, i, false);
    PlaceWheels(car);
}
PHYSICS_MODEL(82669BD0, None, 0x0) { Put(Car{ { base, ctx.r3.u32 - 0x4E0 } }); }
} // namespace put_down
} // namespace physics

PHYSICS_REPLACE(8265B730, physics::save_snapshot)
PHYSICS_REPLACE(8265B840, physics::load_snapshot)
PHYSICS_REPLACE(82671BD0, physics::body_as_new)
PHYSICS_REPLACE(82666E30, physics::as_new)
PHYSICS_REPLACE(82669BD0, physics::put_down)
