// What the physics tells the rest of the game (the game's 82674DE0 and what makes the events).
#include "physics/events.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_8237C478); // the game's memory allocator
PPC_EXTERN_FUNC(__imp__RtlEnterCriticalSection); // one thread at a time from here
PPC_EXTERN_FUNC(__imp__RtlLeaveCriticalSection);
PPC_FUNC(sub_82489D50); // adds a pointer to a list

namespace physics
{
// An event in the game's memory: its class, its kind, then what it tells
struct EventData : Object
{
    FIELD(uint32_t, type, 0x0); // the class's functions
    FIELD(uint32_t, kind, 0x4);
    ARRAY(uint32_t, value, 0x8);
    ARRAY(float, number, 0x8);

    // CCollisionEvent, CGearShiftEvent, COpenBlowOffValveEvent, CObjectWakeUpEvent, CObjectGoToSleepEvent: 8 bytes each
    void begin(uint32_t of) const { kind = of, type = 0x821231E0 + of * 8; }
};
static bool Tells(Car car) // whether this car's events matter to anyone: a virtual of its own
{
    if (t_testing)
        return false;
    PPCContext& ctx = *t_context;
    uint8_t* const base = car.base;
    ctx.r3.u64 = car.at;
    PPC_CALL_INDIRECT_FUNC(lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, car.at) + 8));
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u8 != 0;
}

namespace world_events
{
PHYSICS_BRANCHES
// Puts a copy of the event at the end of the world's list
static void Add(uint8_t* base, uint32_t world, EventData event)
{
    static constexpr uint32_t kSizes[] = { 0x90, 0x18, 0x10, 0xC, 0xC };
    const uint32_t kind = event.kind, list = world + 0x403C, lock = world + 0x404C;
    IF (kind > Event::GoToSleep)
        return;
    const StackFrame frame(base, 112);
    CallGame(sub_8237C478, base, kSizes[kind]);
    const EventData copy{ { base, t_context->r3.u32 } };
    IF (bool(copy))
    {
        copy.begin(kind);
        const uint32_t words = kind == Event::Collision ? 5 : (kSizes[kind] - 8) / 4;
        for (uint32_t i = 0; i < words; i++)
            copy.value[i] = event.value[i];
        if (kind == Event::Collision) // seven vectors
            for (uint32_t at = 0x20; at < 0x90; at += 16)
                lift::StoreV(base, copy.at + at, lift::LoadV(base, event.at + at));
    }
    lift::Store<uint32_t>(base, frame.at + 80, copy.at);
    CallGame(__imp__RtlEnterCriticalSection, base, lock);
    t_context->r4.u64 = frame.at + 80;
    CallGame(sub_82489D50, base, list);
    CallGame(__imp__RtlLeaveCriticalSection, base, lock);
}
PHYSICS_MODEL(82674DE0, None, 0x0)
{
    Add(base, ctx.r3.u32, Arg<EventData>(base, ctx.r4));
}
} // namespace world_events

namespace gear_shift
{
PHYSICS_BRANCHES
static void Tell(Car car, uint32_t wanted, uint32_t gear, uint32_t mode)
{
    const StackFrame frame(car.base, 144);
    IF (car.surfaces.at == 0 || !Tells(car)) // (the world)
        return;
    const EventData event{ { car.base, frame.at + 80 } };
    event.begin(Event::GearShift);
    event.value[0] = car.at;
    event.value[1] = wanted;
    event.value[2] = gear;
    event.value[3] = mode;
    world_events::Add(car.base, car.surfaces.at, event);
}
PHYSICS_MODEL(82666FE0, None, 0x0)
{
    Tell(Arg<Car>(base, ctx.r3), ctx.r4.u32, ctx.r5.u32, ctx.r6.u32);
}
} // namespace gear_shift
void TellGearShift(Car car, uint32_t wanted, uint32_t gear, uint32_t mode) { gear_shift::Tell(car, wanted, gear, mode); }

void TellCollision(uint8_t* base, uint32_t world, uint32_t event)
{
    const EventData data{ { base, event } };
    data.begin(Event::Collision);
    world_events::Add(base, world, data);
}

void TellBlowOff(Car car, uint32_t frame, float loud)
{
    const EventData event{ { car.base, frame } };
    if (!Tells(car))
        return;
    event.begin(Event::OpenBlowOffValve);
    event.value[0] = car.at;
    event.number[1] = loud;
    world_events::Add(car.base, car.surfaces.at, event);
}
} // namespace physics

PHYSICS_REPLACE(82674DE0, physics::world_events)
PHYSICS_REPLACE(82666FE0, physics::gear_shift)
