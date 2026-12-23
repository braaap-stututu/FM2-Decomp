// The AI drivers' own structures, as far as ai_skill.cpp and ai_speed.cpp use them (the game's namespace RacingAI).
// [Name]: the column of the game's database it comes from.
#pragma once

#include "physics/car.h"
#include "physics/rotation.h"

namespace physics::ai
{
inline uint32_t Word(uint8_t* base, uint32_t at) { return lift::Load<uint32_t>(base, at); }
// The game's own managers, by where it keeps the pointers to them
constexpr uint32_t kTrackInfo = 0x82A01ED4, kTrackNotes = 0x82A02EA8, kRace = 0x82A02F18, kRacers = 0x82A02EE8, kPlain = 0x82A02F23;

// A call of the game's own function or an object's, with the arguments set in t_context before: r3 back
uint32_t CallFor(PPCFunc* f, uint8_t* base, uint32_t r3);

// Someone in the race, a person or an AI [RacingAI::CAICar]
struct Racer : Object
{
    FIELD(int32_t, role, 0x14);
    bool person() const { const int32_t r = role; return r == 0 || r == 2; }
    FIELD(uint32_t, dynamics, 0x818); // its car: a Car, from +0x4E0
    FIELD(int32_t, node, 0x86C);      // where on the track: points 2 m apart along the racing line
    FIELD(int32_t, segment, 0x874);
    FIELD(float, laps, 0x888);        // driven, with the part of this one
    FIELD(int32_t, place, 0x904);     // in the race, from the front
};

// What a driver is like: a skill [AISkills], a temperament [AITemperaments], what holds it back [AIRubberbands] and what the
// track changes of that [TrackSpecificAI]
struct Character : Object
{
    FIELD(int32_t, id, 0x0); // -1: none
    // racing lines to choose from: how many, then each its number and the chance of it or one before it [AILineChoices]
    FIELD(int32_t, lines, 0x110);
    int32_t line(int32_t i) const { return lift::Load<int32_t>(base, at + 0x114 + uint32_t(i) * 8); }
    float lineChance(int32_t i) const { return lift::Load<float>(base, at + 0x118 + uint32_t(i) * 8); }
    // the shares it uses of what it thinks its car can do: anew at each segment, at random between these
    FIELD(float, brakingLeast, 0x134);   // [SoloLapping_BrakingMinimum]
    FIELD(float, brakingMost, 0x138);    // [SoloLapping_BrakingMaximum]
    FIELD(float, corneringLeast, 0x13C); // [SoloLapping_CorneringMinimum]
    FIELD(float, corneringMost, 0x140);  // [SoloLapping_CorneringMaximum]
    FIELD(float, behindForMost, 0x144);  // m behind the last person: from there it always uses the most [SoloLapping_DistBehindForMaxPerformance]
    FIELD(float, offLineGrip, 0x148);    // more grip away from its line: 0 for all [SoloLapping_OfflineTractionAssistFactor]
    FIELD(float, behindForBoost, 0x14C); // m behind the last person: from there the engine gives farBehindTorque [SoloLapping_DistBehindForTorqueBoost]
    FIELD(float, farBehindTorque, 0x150); // [SoloLapping_FarBehindTorqueBoost]
    FIELD(float, torque, 0x154);         // of what the engine gives [SoloLapping_NominalTorqueScale]
    FIELD(int32_t, cheat, 0x158);        // 0 for all but one that isn't used [SoloLapping_NominalCheatLevel]
    FIELD(int32_t, cheatBehind, 0x15C);  // 0 for all [SoloLapping_TorqueBoostCheatLevel]
    FIELD(uint8_t, keepsLine, 0x160);
    FIELD(uint8_t, filledIn, 0x161);
    // What it can be given when it is far ahead, by the track's region [AIRubberbandModeChoices]
    int32_t handicaps(int32_t region) const { return lift::Load<int32_t>(base, at + 0x168 + uint32_t(region) * 4); }
    struct Handicap : Object
    {
        FIELD(int32_t, kind, 0x0);  // a Hindrance
        FIELD(float, chance, 0x4);  // [RelativeFrequency], with all before it
        FIELD(float, amount, 0x8);
    };
    Handicap handicap(int32_t region, int32_t i) const { return Handicap{ { base, at + 0x190 + uint32_t(region * 10 + i) * 12 } }; }
    FIELD(float, aheadFrom, 0x640);      // m ahead of the first person: from here it is held back, [StartRubberbandingDistance]
    FIELD(float, aheadFull, 0x644);      // and here wholly [MaxRubberbandingEffectDistance]
    FIELD(float, farAheadFrom, 0x648);   // from here its engine gives less [StartTorqueCutDistance]
    FIELD(float, farAheadFull, 0x64C);   // [MaxTorqueCutDistance]
    FIELD(float, farAheadCut, 0x650);    // [TorqueCutFactor]
};
struct Hindrance
{
    enum : int32_t
    {
        None,
        BrakesEarly,   // it uses this much less of its brakes than its least,
        CornersSlow,   // or of its grip in corners
        BrakesLate,    // it thinks it can brake this much harder than it can,
        CornersFast,   // or corner
        LateThrottle,  // its foot is this many seconds late: on the throttle,
        LateBrake,     // the brake,
        LateFeet,      // both
        LessEngine,    // the engine gives this much less, and it drives at its least
    };
};

// What works the pedals and the wheel for it
struct Controller : Object
{
    FIELD(float, skidding, 0x70);
    FIELD(float, corneringShare, 0x80); // Driver::cornering, or more with a cheat level
    FIELD(float, corneringOwn, 0x84);   // of the grip it works out: 0.94, with four-wheel drive 0.97 (and 0.96 for the brakes)
    FIELD(float, brakingShare, 0x88);
    FIELD(float, brakingOwn, 0x8C);
    FIELD(float, topSpeed, 0x94);       // m/s
    FIELD(float, sliding, 0xA0);        // how much its tyres slip, as shares of their best, the mean of four and smoothed
    FIELD(float, slidingFront, 0xA4);   // the front pair's most
    FIELD(float, slidFrom, 0x140);      // between these slides offLine comes in
    FIELD(float, slidFull, 0x144);
    FIELD(float, offLineFront, 0x148);
    FIELD(float, offLineRear, 0x14C);
    static constexpr uint32_t kPlan = 0x1B8;            // SpeedPlan
    static constexpr uint32_t kCornering = 0x2710, kBraking = 0x2724; // GripTable
    // more grip than the tyres have, each a part added to 1
    FIELD(float, gripOffTrack, 0x2754);
    FIELD(uint8_t, gripsBraking, 0x2758);
    FIELD(float, gripBraking, 0x275C);
    FIELD(uint8_t, gripsTurning, 0x2760);
    FIELD(float, gripTurning, 0x2764);
    FIELD(float, gripAvoiding, 0x2770); // braking hard behind another car: 0.3
    FIELD(float, engineLess, 0x2774);
    FIELD(int32_t, cheat, 0x277C);
    FIELD(float, cheatGrip, 0x2780);
    FIELD(uint32_t, dynamics, 0x27B4);
    FIELD(uint32_t, line, 0x27E8);
};
// What a car can do against speed, 0 to 97.5 m/s in steps of 2.5
struct GripTable : Object
{
    ARRAY(uint32_t, words, 0x0);
    FIELD(int32_t, count, 0xC);
    float operator()(int32_t i) const { return lift::Load<float>(base, words[2] + uint32_t(i) * 4); }
};

// [RacingAI::CMetaAIDriver]: decides what the ones that drive do
struct Driver : Object
{
    POINTER(Racer, racer, 0x1C);
    FIELD(uint32_t, lineDriver, 0x3C);
    FIELD(uint32_t, drivatar, 0x40);
    Controller hands() const { return Controller{ { base, Word(base, drivatar + 0x44) } }; }
    POINTER(Character, character, 0x4C);
    POINTER(Controller, controller, 0x50);
    FIELD(int32_t, kind, 0x68);
    FIELD(uint32_t, random, 0x7C); // points to its own random numbers' state
    FIELD(uint8_t, held, 0x98);    // it has a Hindrance now
    FIELD(int32_t, hindrance, 0x9C);
    FIELD(uint8_t, lateBrake, 0xA0);
    FIELD(uint8_t, lateThrottle, 0xA1);
    FIELD(float, late, 0xA4);      // s
    struct Pedals : Object // what its feet did lately
    {
        FIELD(uint8_t, throttle, 0x0);
        FIELD(uint8_t, brake, 0x1);
        FIELD(uint8_t, other, 0x2);
        FIELD(uint32_t, steer, 0x4);
        FIELD(float, when, 0x8);
    };
    Pedals past(uint32_t i) const { return Pedals{ { base, Word(base, at + 0xA8) + i * 12 } }; }
    FIELD(int32_t, pasts, 0xAC);
    FIELD(int32_t, pastNext, 0xB0);
    FIELD(int32_t, region, 0xB4);
    FIELD(int32_t, segmentLast, 0xB8);
    FIELD(int32_t, personSegmentLast, 0xBC);
    FIELD(float, aheadLast, 0xC0);
    FIELD(uint8_t, repeats, 0xC4); // keeps to the hindrance it had
    FIELD(uint8_t, repeatsNow, 0xC5);
    FIELD(int32_t, hindranceLast, 0xC8);
    FIELD(float, amountLast, 0xCC);
    FIELD(float, engine, 0xD0);    // the factor on its engine's torque
    FIELD(int32_t, line, 0xD8);
    FIELD(float, braking, 0xDC);   // the shares now
    FIELD(float, cornering, 0xE0);
};
} // namespace physics::ai
