// How hard an AI drives: its skill, what it gets when a person is far ahead of it and what holds it back when it is far
// ahead of one (the game's 82494940 -> 824920D0, 82491CE8; 82490A48, 82490698, 8249E180, 8249EAA0).
#include <atomic>
#include <cstdlib>

#include "physics/ai.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_82497EA0); // takes a racing line
PPC_FUNC(sub_82498698); // which line it was told to take, or -1
PPC_FUNC(sub_82490930); // back to normal
PPC_FUNC(sub_82481288);
PPC_FUNC(sub_82488420); // the race's clock
void Log(const char* format, ...);

namespace physics::ai
{
uint32_t CallFor(PPCFunc* f, uint8_t* base, uint32_t r3)
{
    PPCContext& ctx = *t_context;
    ctx.r3.u64 = r3;
    f(ctx, base);
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u32;
}
static float Random01(Driver driver) // (random.h's, with a state of its own)
{
    const uint32_t at = driver.random, next = Word(driver.base, at) * 0x41C64E6D + 12345;
    lift::Store<uint32_t>(driver.base, at, next);
    return float(next >> 16 & 0x7FFF) * 0.00003051851f;
}
static float RandomBetween(Driver driver, float low, float high) { return MulAdd(Random01(driver), high - low, low); }

// FM2_AI_LOG=1: writes down what each driver decides
static bool Logs()
{
    static const bool on = std::getenv("FM2_AI_LOG") != nullptr;
    return on;
}

// The person in the race who is last, or first
namespace last_person
{
PHYSICS_BRANCHES
static Racer Find(uint8_t* base)
{
    Racer found{ { base, 0 } };
    int32_t place = -1;
    for (uint32_t i = 0; i < 12; i++)
        if (const Racer racer{ { base, Word(base, kRacers + i * 4) } }; racer.at != 0 && racer.person() && racer.place > place)
            found = racer, place = racer.place;
    return found;
}
PHYSICS_MODEL(82487A48, Int, 0x0) { ctx.r3.u64 = Find(base).at; }
} // namespace last_person
namespace first_person
{
PHYSICS_BRANCHES
static Racer Find(uint8_t* base)
{
    Racer found{ { base, 0 } };
    int32_t place = INT32_MAX;
    for (uint32_t i = 0; i < 12; i++)
        if (const Racer racer{ { base, Word(base, kRacers + i * 4) } }; racer.at != 0 && racer.person() && racer.place < place)
            found = racer, place = racer.place;
    return found;
}
PHYSICS_MODEL(824879D8, Int, 0x0) { ctx.r3.u64 = Find(base).at; }
} // namespace first_person

namespace ahead
{
PHYSICS_BRANCHES
// m that one is ahead of another along the track
static float Of(Racer a, Racer b)
{
    const int32_t nodes = lift::Load<int32_t>(a.base, Word(a.base, Word(a.base, kTrackInfo) + 4) + 12);
    return (a.laps - b.laps) * (float(nodes) * 2.0f);
}
PHYSICS_MODEL(82488658, Float, 0x0) { ctx.f1.f64 = Of(Arg<Racer>(base, ctx.r3), Arg<Racer>(base, ctx.r4)); }
} // namespace ahead

namespace engine_scale
{
PHYSICS_BRANCHES
static void Set(Driver driver, float factor)
{
    const StackFrame frame(driver.base, 112);
    const Character who = driver.character;
    float torque = 1.0f;
    IF (who.filledIn != 0)
        torque = who.torque;
    const float scale = torque * factor;
    IF (scale == driver.engine)
        return;
    driver.engine = scale;
    t_context->f1.f64 = scale;
    CallVirtual(driver.base, driver.racer.dynamics, 0x3B8); // the car's Engine::torqueScale
    const Controller hands = driver.controller;
    IF (hands.at == 0)
        return;
    IF (scale > 1.0f) // (no driver in the database gets here: torque times farBehindTorque is at most 1)
    {
        hands.engineLess = scale;
        lift::Store<uint8_t>(driver.base, hands.at + 0x2778, 1);
        hands.gripsBraking = 1;
    }
    else
    {
        lift::Store<uint8_t>(driver.base, hands.at + 0x2778, 0);
        hands.gripsBraking = 0;
        hands.engineLess = scale;
    }
}
PHYSICS_MODEL(82490A48, None, 0x0) { Set(Arg<Driver>(base, ctx.r3), float(ctx.f1.f64)); }
} // namespace engine_scale
static void Engine(Driver driver, float factor) { engine_scale::Set(driver, factor); }

namespace cheat_level
{
PHYSICS_BRANCHES
// More grip than the tyres have, 0.1 a level, and it reckons with a part of it
static void Set(Controller hands, int32_t level)
{
    const float grip = float(level) * 0.1f;
    hands.cheat = level;
    hands.cheatGrip = grip;
    hands.corneringShare = MulAdd(grip, 0.25f, 1.0f);
    hands.brakingShare = MulAdd(grip, 0.5f, 1.0f);
    const uint8_t any = level > 0;
    hands.gripsTurning = any, hands.gripsBraking = any;
}
PHYSICS_MODEL(8249E180, None, 0x0) { Set(Arg<Controller>(base, ctx.r3), ctx.r4.s32); }
} // namespace cheat_level
static void Cheat(Driver driver, int32_t level) { cheat_level::Set(driver.controller, level); }

static void SetBraking(Driver driver, float share) { driver.hands().brakingShare = share; }
static void SetCornering(Driver driver, float share) { driver.hands().corneringShare = share; }
static void SetOffLine(Driver driver, float grip) { driver.hands().offLineFront = grip, driver.hands().offLineRear = grip * 1.1f; }

namespace skill
{
PHYSICS_BRANCHES
static void TakeLine(Driver driver, int32_t line)
{
    t_context->r4.s64 = line;
    CallFor(sub_82497EA0, driver.base, driver.drivatar);
}
static bool Free(Driver driver) { return int32_t(CallFor(sub_82498698, driver.base, driver.lineDriver)) == -1; }
// For the segment it comes into. whoever: only its own skill, without a look at the others
static void Choose(Driver driver, bool whoever)
{
    const StackFrame frame(driver.base, 128);
    uint8_t* const base = driver.base;
    const Character who = driver.character;
    IF (who.id == -1 || who.filledIn == 0 || driver.drivatar == 0)
        return;
    const bool keepsLine = who.keepsLine != 0;
    SetOffLine(driver, who.offLineGrip);
    IF (lift::Load<uint8_t>(base, kPlain) == 0 && !whoever)
    {
        const Racer own = driver.racer;
        IF (who.behindForBoost > 0.0f)
        {
            const Racer person = last_person::Find(base);
            IF (person.at != 0 && person.at != own.at)
            {
                const float behind = ahead::Of(person, own), far = who.behindForBoost;
                IF (behind > far)
                {
                    Engine(driver, who.farBehindTorque);
                    Cheat(driver, who.cheatBehind);
                }
                else IF (behind > 0.0f)
                    Engine(driver, MulAdd((1.0f - who.farBehindTorque) / far, far - behind, who.farBehindTorque));
                else
                {
                    Engine(driver, 1.0f);
                    Cheat(driver, who.cheat);
                }
            }
            else IF (!(driver.held != 0 && driver.hindrance == Hindrance::LessEngine))
            {
                Engine(driver, 1.0f);
                Cheat(driver, who.cheat);
            }
        }
        IF (who.behindForMost > 0.0f)
        {
            const Racer person = last_person::Find(base);
            IF (person.at != 0 && person.at != own.at && ahead::Of(person, own) > who.behindForMost)
            {
                IF (!keepsLine && Free(driver))
                {
                    int32_t best = who.line(0); // the line with the lowest number: the fastest
                    for (int32_t i = 1; i < who.lines; i++)
                        best = std::min(best, who.line(i));
                    driver.line = best;
                    TakeLine(driver, best);
                }
                SetBraking(driver, who.brakingMost);
                SetCornering(driver, who.corneringMost);
                driver.braking = who.brakingMost;
                driver.cornering = who.corneringMost;
                return;
            }
        }
    }
    IF (Free(driver) && who.lines != -1 && !keepsLine)
    {
        const float drawn = Random01(driver);
        int32_t i = 0;
        while (drawn > who.lineChance(i))
            i++;
        const int32_t line = who.line(i);
        IF (driver.kind != 2 && driver.kind != 3 && driver.line != line)
        {
            TakeLine(driver, line);
            driver.line = line;
        }
    }
    const float braking = RandomBetween(driver, who.brakingLeast, who.brakingMost);
    SetBraking(driver, braking);
    driver.braking = braking;
    const float cornering = RandomBetween(driver, who.corneringLeast, who.corneringMost);
    SetCornering(driver, cornering);
    driver.cornering = cornering;
    if (Logs())
        Log("ai: %08X place %d segment %d: brakes %.3f, corners %.3f, engine %.3f, line %d%s", driver.at, driver.racer.place, driver.racer.segment, braking, cornering,
            driver.engine, driver.line, whoever ? " (at the start)" : "");
}
PHYSICS_MODEL(824920D0, None, 0x0) { Choose(Arg<Driver>(base, ctx.r3), ctx.r4.u8 != 0); }
} // namespace skill

// What the track's notes say of a segment, a number: here the region its handicaps go by
static int32_t RegionOf(uint8_t* base, int32_t segment)
{
    const uint32_t notes = Word(base, kTrackNotes);
    if (lift::Load<uint8_t>(base, notes) == 0)
        return int32_t(lift::Load<float>(base, 0x829AADC4));
    return int32_t(lift::Load<float>(base, Word(base, notes + 12) + uint32_t(segment) * 4));
}

namespace hold_back
{
PHYSICS_BRANCHES
constexpr float kLeastShare = 0.25f;
// Far ahead of the first person: draws a hindrance, the stronger the further ahead it is
static void Draw(Driver driver)
{
    const StackFrame frame(driver.base, 144);
    uint8_t* const base = driver.base;
    IF (driver.drivatar == 0)
        return;
    const float by = ahead::Of(driver.racer, first_person::Find(base));
    const int32_t region = RegionOf(base, driver.racer.segment);
    driver.region = region;
    float amount;
    IF (driver.repeats != 0)
        driver.hindrance = driver.hindranceLast, amount = driver.amountLast;
    else
    {
        const Character who = driver.character;
        IF (by > who.farAheadFrom)
        {
            driver.hindrance = Hindrance::LessEngine;
            amount = Ramp(by, who.farAheadFrom, 0.0f, who.farAheadFull, who.farAheadCut);
        }
        else
        {
            const float drawn = Random01(driver);
            int32_t i = 0;
            while (i < who.handicaps(region) - 1 && !(drawn > who.handicap(region, i).chance))
                i++;
            const Character::Handicap handicap = who.handicap(region, i);
            driver.hindrance = driver.hindranceLast = handicap.kind;
            driver.repeatsNow = 1;
            amount = Ramp(by, who.aheadFrom, 0.0f, who.aheadFull, handicap.amount);
            driver.amountLast = amount;
        }
    }
    SetOffLine(driver, 0.0f);
    Engine(driver, 1.0f);
    if (Logs())
        Log("ai: %08X place %d segment %d: %.0f m ahead, hindrance %d of %d, by %.3f (first chance %.4f, last %.4f)", driver.at, driver.racer.place, driver.racer.segment, by, driver.hindrance,
            driver.character.handicaps(region), amount, driver.character.handicap(region, 0).chance, driver.character.handicap(region, driver.character.handicaps(region) - 1).chance);

    const Character who = driver.character;
    const auto normal = [&] { SetBraking(driver, driver.braking), SetCornering(driver, driver.cornering); };
    const auto less = [&](float share) { return share < kLeastShare ? kLeastShare : share; };
    switch (driver.hindrance)
    {
    case Hindrance::None:
        Cheat(driver, who.cheat);
        normal();
        break;
    case Hindrance::BrakesEarly:
        Cheat(driver, 0);
        SetBraking(driver, less(who.brakingLeast - amount));
        SetCornering(driver, driver.cornering);
        break;
    case Hindrance::CornersSlow:
        Cheat(driver, 0);
        SetBraking(driver, driver.braking);
        SetCornering(driver, less(who.corneringLeast - amount));
        break;
    case Hindrance::BrakesLate:
        Cheat(driver, 0);
        SetBraking(driver, amount + 1.0f);
        SetCornering(driver, driver.cornering);
        break;
    case Hindrance::CornersFast:
        Cheat(driver, 0);
        SetBraking(driver, driver.braking);
        SetCornering(driver, amount + 1.0f);
        break;
    case Hindrance::LateThrottle:
    case Hindrance::LateBrake:
    case Hindrance::LateFeet:
        normal();
        Cheat(driver, who.cheat);
        driver.late = amount;
        driver.lateBrake = driver.hindrance != Hindrance::LateThrottle;
        driver.lateThrottle = driver.hindrance != Hindrance::LateBrake;
        return;
    case Hindrance::LessEngine:
        Cheat(driver, 0);
        Engine(driver, 1.0f - amount);
        driver.braking = who.brakingLeast;
        driver.cornering = who.corneringLeast;
        normal();
        break;
    default:
        return;
    }
    driver.lateBrake = 0, driver.lateThrottle = 0;
}
PHYSICS_MODEL(82491CE8, None, 0x0) { Draw(Arg<Driver>(base, ctx.r3)); }
} // namespace hold_back

namespace each_frame
{
PHYSICS_BRANCHES
static void Normal(Driver driver)
{
    t_context->r4.u64 = 0;
    CallFor(sub_82490930, driver.base, driver.at);
}
// Whether to be held back: ahead of the first person in the race, and by enough
static bool TooFarAhead(Driver driver, Racer person)
{
    const Character who = driver.character;
    IF (person.at == 0 || driver.repeats != 0 || who.handicaps(0) < 1 || uint32_t(driver.racer.place) > uint32_t(person.place))
        return false;
    return !(ahead::Of(driver.racer, person) < who.aheadFrom);
}
static void Update(Driver driver)
{
    const StackFrame frame(driver.base, 160);
    uint8_t* const base = driver.base;
    IF (lift::Load<uint8_t>(base, kPlain) != 0)
        return;
    const Racer own = driver.racer;
    const int32_t segment = own.segment;
    t_context->r4.s64 = segment;
    CallFor(sub_82481288, base, Word(base, kTrackInfo));
    bool again = driver.segmentLast != segment; // it decides anew at each segment, and where the distance passes one that matters
    const Racer person = first_person::Find(base);
    float by = 0.0f;
    IF (person.at != 0)
    {
        IF (person.at == own.at)
            return;
        by = ahead::Of(own, person);
        const Character who = driver.character;
        const float last = driver.aheadLast;
        const auto passes = [&](float mark) { return (by < mark && mark < last) || (last < mark && mark < by); };
        IF (passes(who.aheadFrom) || passes(who.farAheadFrom) || passes(-who.behindForBoost) || passes(0.0f))
            again = true;
        const int32_t its = person.segment;
        IF (its != driver.personSegmentLast && by < -who.behindForBoost && driver.engine == who.torque)
            again = true;
        driver.personSegmentLast = its;
    }
    const int32_t region = RegionOf(base, segment);
    IF (driver.held == 0 && again && driver.repeats == 0)
    {
        skill::Choose(driver, false);
        driver.aheadLast = by;
        driver.segmentLast = segment;
    }
    // the engine follows the distance all the time
    const Character who = driver.character;
    IF (who.behindForBoost > 0.0f && driver.engine > who.torque && by > -who.behindForBoost)
    {
        float factor = 1.0f;
        IF (by < 0.0f)
            factor = MulAdd((1.0f - who.farBehindTorque) / who.behindForBoost, who.behindForBoost + by, who.farBehindTorque);
        Engine(driver, factor);
    }
    const bool none = who.handicaps(region) < 1;
    IF (driver.repeats != 0)
    {
        IF (driver.repeatsNow != 0 && !none)
        {
            hold_back::Draw(driver);
            driver.segmentLast = segment;
            driver.held = 1;
            driver.repeatsNow = 0;
        }
    }
    else
    {
        IF (TooFarAhead(driver, person))
        {
            const bool was = driver.held != 0;
            IF (!was && !none)
                driver.held = 1;
            IF (!was ? !none : again)
                hold_back::Draw(driver);
            driver.segmentLast = segment;
        }
        else IF (driver.held != 0)
        {
            driver.hindrance = Hindrance::None;
            driver.lateThrottle = 0, driver.lateBrake = 0;
            Normal(driver);
            driver.held = 0;
            driver.segmentLast = -1;
        }
        driver.aheadLast = by;
    }
    IF (driver.held != 0 && none)
    {
        driver.held = 0;
        Normal(driver);
    }
}
PHYSICS_MODEL(82494940, None, 0x0)
{
    const Driver driver = Arg<Driver>(base, ctx.r3);
    if (Logs()) // where it drives: at each point of the track once
    {
        static std::atomic<int32_t> last[64] = {};
        const Racer own = driver.racer;
        auto& was = last[own.at / 16 % 64];
        if (const int32_t node = own.node; was.exchange(node) != node && node % 4 == 0)
            Log("ai: at %08X node %d chi %.4f line %d speed %.1f lap %.2f", own.at, node, lift::Load<float>(base, own.at + 0x864), driver.line, Length(Car{ { base, own.dynamics - 0x4E0 } }.velocity), own.laps);
    }
    Update(driver);
}
} // namespace each_frame

namespace late_feet
{
PHYSICS_BRANCHES
// Remembers what its feet do, and with a Hindrance that makes them late, gives the car what they did a while ago
static void Update(Driver driver)
{
    const StackFrame frame(driver.base, 160);
    uint8_t* const base = driver.base;
    const uint32_t dynamics = driver.racer.dynamics;
    const uint32_t now = CallVirtual(base, dynamics, 0x10C); // its Car::pedals and steerWord
    const uint32_t copy = frame.at + 80;
    const uint64_t controls = lift::Load<uint64_t>(base, now);
    lift::Store<uint64_t>(base, copy, controls);
    const int32_t at = driver.pastNext;
    const Driver::Pedals latest = driver.past(uint32_t(at));
    latest.throttle = uint8_t(controls >> 56);
    latest.other = uint8_t(controls >> 40);
    latest.brake = uint8_t(controls >> 48);
    latest.steer = uint32_t(controls);
    CallFor(sub_82488420, base, driver.racer.at);
    latest.when = float(t_context->f1.f64);
    const int32_t pasts = driver.pasts;
    driver.pastNext = (at + 1) % pasts;
    IF (driver.lateBrake == 0 && driver.lateThrottle == 0)
        return;
    const float then = latest.when - driver.late;
    IF (then < 0.0f)
        return;
    int32_t i = at;
    while (!(driver.past(uint32_t(i)).when < then))
        i = (i - 1 + pasts) % pasts;
    const Driver::Pedals before = driver.past(uint32_t(i)), after = driver.past(uint32_t((i + 1) % pasts));
    const auto give = [&](uint32_t which, uint8_t a, uint8_t b)
    {
        const float pedal = Ramp(then, before.when, float(a), after.when, float(b));
        lift::Store<uint8_t>(base, copy + which, uint8_t(int64_t(pedal)));
        t_context->r4.u64 = copy;
        CallVirtual(base, driver.racer.dynamics, 0x114);
    };
    IF (driver.lateBrake != 0)
        give(1, before.brake, after.brake);
    IF (driver.lateThrottle != 0)
        give(0, before.throttle, after.throttle);
}
PHYSICS_MODEL(82490698, None, 0x0) { Update(Arg<Driver>(base, ctx.r3)); }
} // namespace late_feet

namespace grip_help
{
PHYSICS_BRANCHES
// The grip its car gets, front and rear, as a factor on all its tyres give: 1, and more when it needs help (up to 2)
static void Give(Controller hands)
{
    const float slip = hands.sliding, slides = slip < 0.0f ? 0.0f : slip > 1.0f ? 1.0f : slip;
    const float slid = Ramp(std::fabs(hands.skidding), hands.slidFrom, 0.0f, hands.slidFull, 1.0f);
    float front = 1.0f, rear = 1.0f;
    IF (hands.cheat == 0)
    {
        front = MulAdd(hands.offLineFront * slides, slid, 1.0f);
        rear = MulAdd(hands.offLineRear * slides, slid, 1.0f);
    }
    const float offTrack = hands.gripOffTrack * slides, avoiding = hands.gripAvoiding;
    front = (((offTrack + front) + hands.gripBraking) + hands.gripTurning) + avoiding;
    rear = MulAdd(avoiding, 1.1f, ((offTrack + rear) + hands.gripBraking) + hands.gripTurning);
    const auto within = [](float grip) { grip = grip < 0.0f ? 0.0f : grip; return grip > 2.0f ? 2.0f : grip; };
    if (Logs())
    {
        static std::atomic<uint32_t> times = 0, more = 0, avoids = 0, brakes = 0, turns = 0, off = 0;
        more += front > 1.0f || rear > 1.0f, avoids += avoiding > 0.0f, brakes += hands.gripBraking > 0.0f, turns += hands.gripTurning > 0.0f, off += offTrack > 0.0f;
        const Car car{ { hands.base, hands.dynamics - 0x4E0 } };
        static std::atomic<float> mostEngine = 0.0f, leastEngine = 9.0f;
        const float engine = car.engine.torqueScale;
        if (engine > mostEngine || engine < leastEngine)
        {
            mostEngine = std::max(float(mostEngine), engine), leastEngine = std::min(float(leastEngine), engine);
            Log("ai: the engines have given %.4f to %.4f of their torque so far (car %08X, %.0f m/s)", float(leastEngine), float(mostEngine), car.at, Length(car.velocity));
        }
        {
            // what its pedals do, and whether the car's own aids step in (at the end of each frame)
            static std::atomic<uint32_t> brakesAll = 0, absOn = 0, pastPeak = 0, throttleAll = 0, full = 0, cut = 0, cutMuch = 0, frames = 0, straight = 0, absStraight = 0, spins = 0;
            static std::atomic<double> pedal = 0.0, slipSum = 0.0;
            const float brake = Share(car.brakePedal), throttle = Share(car.throttle);
            float most = 0.0f, drives = 0.0f;
            bool letGo = false;
            for (uint32_t i = 0; i < 4; i++)
                most = std::max(most, std::fabs(car.wheel(i).slipForwardMean)), letGo |= car.wheel(i).sinceRelease < 0.016f;
            for (uint32_t i = 0; i < car.drivenWheels(); i++)
                drives = std::max(drives, std::fabs(car.driveWheel(i).slipForwardMean));
            const bool rolls = Length(car.velocity) > 10.0f, ahead = std::fabs(StickShare(car.steering)) < 0.15f;
            if (rolls && brake > 0.05f)
                brakesAll++, absOn += letGo, pastPeak += most > 1.0f, pedal = pedal + brake, slipSum = slipSum + most, straight += ahead, absStraight += ahead && letGo;
            if (rolls && throttle > 0.05f)
                throttleAll++, full += throttle > 0.98f, cut += car.throttleCut > 0.01f, cutMuch += car.throttleCut > 0.3f, spins += drives > 1.0f;
            static std::atomic<double> metres = 0.0;
            metres = metres + Length(car.velocity);
            if (frames % 5000 == 4999)
                Log("ai: field: mean speed %.3f m/s over %u frames", metres / (frames + 1), frames.load() + 1);
            if (++frames % 40000 == 0)
                Log("ai: aids fitted: ABS %d, traction %d, stability %d; braking in %u frames: pedal %.3f, slip %.2f of the best, past the best %.1f%%, ABS lets go %.1f%% (straight on %.1f%%); "
                    "throttle in %u: full %.1f%%, traction control cuts %.1f%% (by a third or more %.1f%%), driven wheels past their best %.1f%%; ABS from %.2f for %.3f s",
                    car.absFitted, car.tractionFitted, car.stabilityFitted, brakesAll.load(), pedal / brakesAll, slipSum / brakesAll, 100.0 * pastPeak / brakesAll, 100.0 * absOn / brakesAll,
                    100.0 * absStraight / std::max<uint32_t>(straight, 1), throttleAll.load(), 100.0 * full / throttleAll, 100.0 * cut / throttleAll, 100.0 * cutMuch / throttleAll,
                    100.0 * spins / throttleAll, car.absSlipAI, float(Settings(car.base).ABSDurationAI));
        }
        if (++times % 20000 == 0)
            Log("ai: more grip than the tyres have in %.2f%% of all frames: behind a car %.2f%%, braking %.2f%%, turning %.2f%%, off the track %.2f%%", 100.0 * more / times,
                100.0 * avoids / times, 100.0 * brakes / times, 100.0 * turns / times, 100.0 * off / times);
    }
    t_context->f1.f64 = within(front), t_context->f2.f64 = within(rear);
    CallVirtual(hands.base, hands.dynamics, 0x3B4);
}
PHYSICS_MODEL(8249EAA0, None, 0x0) { Give(Arg<Controller>(base, ctx.r3)); }
} // namespace grip_help
} // namespace physics::ai

PHYSICS_REPLACE(82487A48, physics::ai::last_person)
PHYSICS_REPLACE(824879D8, physics::ai::first_person)
PHYSICS_REPLACE(82488658, physics::ai::ahead)
PHYSICS_REPLACE(82490A48, physics::ai::engine_scale)
PHYSICS_REPLACE(8249E180, physics::ai::cheat_level)
PHYSICS_REPLACE(824920D0, physics::ai::skill)
PHYSICS_REPLACE(82491CE8, physics::ai::hold_back)
PHYSICS_REPLACE(82494940, physics::ai::each_frame)
PHYSICS_REPLACE(82490698, physics::ai::late_feet)
PHYSICS_REPLACE(8249EAA0, physics::ai::grip_help)
