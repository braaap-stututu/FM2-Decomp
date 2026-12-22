// What a hit breaks (the game's 82667CB0, 82667C20, 82661588). The car has seven zones: the gearbox in its middle, the
// front, the rear and the four wheels. The nearer a hit is to one, and the harder, the more likely its parts are to take
// damage and the more of it.
#include "physics/forces.h"
#include "physics/impact.h"
#include "physics/random.h"

#include "ppc_recomp_shared.h"

namespace physics
{
// A part: 0 (new) to 1 (broken), and what is left of it for that (a factor on what it does, or an angle)
struct Part : Object
{
    FIELD(float, broken, 0x0);
    FIELD(float, works, 0x4);
};
// How a part breaks, from the database [List_DamageModDef]
struct Fragility : Object
{
    FIELD(float, worksNew, 0x0);
    FIELD(float, worksBroken, 0x4);
    FIELD(float, hitFrom, 0x8); // m/s: a softer hit does nothing
    FIELD(float, hitTo, 0xC);
    FIELD(float, breaksFrom, 0x10); // how much it breaks at those two
    FIELD(float, breaksTo, 0x14);
    FIELD(float, uneven, 0x18); // the hit counts for this share more or less, at random
    FIELD(float, chanceHit0, 0x1C); // the chance that it breaks at all, by the hit
    FIELD(float, chanceHit1, 0x20);
    FIELD(float, chance0, 0x24);
    FIELD(float, chance1, 0x28);
};
struct Zone : Object
{
    VECTOR(centre, 0x0);
    ARRAY(float, inner, 0x10); // half its size, each way: all of a hit counts in here,
    ARRAY(float, outer, 0x20); // and none from here
};

namespace break_part
{
PHYSICS_BRANCHES
static float MostDamage(Car car) // by the damage option: 0, there is none (a virtual)
{
    PPCContext& ctx = *t_context;
    uint8_t* const base = car.base;
    ctx.r3.u64 = car.at + 0x4E0;
    PPC_CALL_INDIRECT_FUNC(lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, car.at + 0x4E0) + 0x2C4));
    ctx.fpscr.disableFlushMode();
    return float(ctx.f1.f64);
}
// share: how much of the hit reaches it (0-1). Whether it did anything
static bool Break(Car car, Part part, Fragility how, float share, float hit, float most)
{
    const StackFrame frame(car.base, 176);
    IF (hit < how.hitFrom)
        return false;
    const float luck = Random01(car);
    IF (!(luck < Ramp(hit, how.chanceHit0, how.chance0, how.chanceHit1, how.chance1)))
        return false;
    const float option = MostDamage(car);
    const float counts = RandomBetween(car, 1.0f - how.uneven, how.uneven + 1.0f) * hit;
    const float more = Ramp(counts, how.hitFrom, how.breaksFrom, how.hitTo, how.breaksTo) * share * option;
    part.broken = AtMost(part.broken + more, most);
    return more > 0.0f;
}
PHYSICS_MODEL(82661588, Int, 0x0)
{
    const float share = lift::Load<float>(base, ctx.r6.u32 + 0x10);
    ctx.r3.u64 = Break(Arg<Car>(base, ctx.r9), Arg<Part>(base, ctx.r3), Arg<Fragility>(base, ctx.r4), share, float(ctx.f1.f64), float(ctx.f2.f64));
}
} // namespace break_part

namespace damage
{
PHYSICS_BRANCHES
static void Hurt(Car car, Part part, Fragility how, float share, float hit, float most)
{
    IF (break_part::Break(car, part, how, share, hit, most))
        part.works = MulAdd(Clamp(part.broken, 0.0f, 1.0f), how.worksBroken - how.worksNew, how.worksNew);
}

static void Hit(Car car, Push push, float scale)
{
    const StackFrame frame(car.base, 464);
    IF (car.light != 0)
        return;
    const float most = break_part::MostDamage(car);
    IF (most == 0.0f)
        return;
    const float hit = Length(push.impulse * car.perMass) * scale; // m/s: how much it changed the car's speed, doubled
    const Vector place = push.place;
    float near[7];
    for (uint32_t i = 0; i < 7; i++)
    {
        const Zone zone{ { car.base, car.at + 0x38C0 + i * 0x30 } };
        const Vector away = place - zone.centre;
        const auto along = [&](int k) { return Ramp(std::fabs(away[k]), zone.inner[k], 1.0f, zone.outer[k], 0.0f); };
        const float x = along(0), y = along(1), z = along(2);
        const float yz = Pick(y - z, z, y);
        near[i] = Pick(x - yz, yz, x);
    }
    const auto hurt = [&](uint32_t part, uint32_t how, float share)
    { Hurt(car, Part{ { car.base, part } }, Fragility{ { car.base, car.at + how } }, share, hit, most); };
    const auto engine = [&](float share)
    {
        hurt(car.at + 0x62C, 0xB9C, share); // Engine::wear, and its health
        hurt(car.at + 0xC58, 0xB9C, share); // the clutch
    };
    const bool ai = car.isAI != 0; // (an AI's car steers straight and keeps its air and brakes)

    IF (near[0] != 0.0f)
    {
        hurt(car.at + 0xD3C, 0xD70, near[0]); // shiftScale: slower gear changes
        hurt(car.at + 0xD44, 0xD9C, near[0]); // inertiaScale: a heavier drivetrain
        IF (!ai)
            hurt(car.at + 0x104C, 0x1130, near[0]); // bodyAeroScale: more drag
    }
    IF (near[1] != 0.0f) // the front
    {
        IF (!ai)
        {
            // the steering bends, away from the side it was hit on first
            const float was = car.steerOffset;
            hurt(car.at + 0x4F8, 0x56C, near[1]);
            const float now = car.steerOffset;
            IF (was == 0.0f)
            {
                IF (now != 0.0f)
                    car.steerOffset = now * (place[0] > 0.0f ? 1.0f : -1.0f);
            }
            else IF ((was > 0.0f) != (now > 0.0f))
                car.steerOffset = -now;
        }
        IF (car.engineInFront != 0)
            engine(near[1]);
        IF (!ai)
            hurt(car.at + 0x1054, 0x115C, near[1]); // frontDownforceScale
    }
    IF (near[2] != 0.0f) // the rear
    {
        IF (!ai)
            hurt(car.at + 0x105C, 0x1188, near[2]); // rearDownforceScale
        IF (car.engineInFront == 0)
            engine(near[2]);
    }
    for (uint32_t i = 0; i < 4; i++)
    {
        const Wheel wheel = car.wheel(i);
        const float share = near[3 + i];
        IF (share == 0.0f)
            continue;
        IF (!ai)
            hurt(wheel.at + 0x1A0, 0xE20, share); // brakeHealth
        hurt(wheel.at + 0x1A8, 0xE4C, share);     // damperHealth
        const float worn = wheel.wear;
        break_part::Break(car, Part{ { car.base, wheel.at + 0x40 } }, Fragility{ { car.base, car.at + 0xDF4 } }, share, hit, most);
        const float now = wheel.wear;
        wheel.wear = Pick(worn - now, worn, now); // (a hit never mends a tyre)
    }
}
PHYSICS_MODEL(82667CB0, None, 0x0)
{
    Hit(Arg<Car>(base, ctx.r3), Arg<Push>(base, ctx.r4), float(ctx.f1.f64));
}
} // namespace damage
} // namespace physics

PHYSICS_REPLACE(82661588, physics::break_part)
PHYSICS_REPLACE(82667CB0, physics::damage)
