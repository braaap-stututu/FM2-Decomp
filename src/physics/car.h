// The structures the handling model works on (docs/physics-model.md says how each field was told). Offsets are bytes.
// [Name]: the game's own name, from the columns its loaders read out of the car database (tools/decomp/dbnames.py).
#pragma once

#include "physics/mathf.h"
#include "physics/settings.h"

namespace physics
{
// What the ground is made of, 152 bytes each
// What the car's modes and bits mean
struct ClutchMode
{
    enum : int32_t
    {
        Idling,        // standing, clutch down
        Launching,     // the pedal coming up at the launch speed
        Driving,       // closed
        Opening,       // a gear change: the pedal going down,
        BetweenGears,  // neither gear in,
        MatchingSpeed, // the engine brought to the new gear's speed,
        Closing,       // the pedal coming up
        HandBrake,     // held down while the hand brake is on
        OnGrid,        // waiting for the start
        Held,          // held down
    };
};
struct Drive
{
    enum : uint32_t { FrontWheels, RearWheels, AllWheels };
};
struct Realism // the options for damage, and for tyre wear and fuel
{
    enum : uint32_t { Off, Limited, Full };
};
struct SteeredBy // two of the buttons' bits
{
    enum : uint32_t { Pad, RacingWheel, Position };
};
struct Buttons
{
    enum : uint32_t { HandBrake = 0x80, GearUp = 0x20, GearDown = 0x10, Gears = GearUp | GearDown, Reverse = 8, SteeredBy = 6 };
};

struct Surface : Object
{
    FIELD(float, grip, 0x0);
    FIELD(float, heating, 0x4);       // how much of the sliding heats and wears the tyre
    FIELD(float, looseness, 0x8);     // 0: slip peaks where the tyre's does; 1: at loosePeak
    FIELD(float, loosePeak, 0x10);    // degrees
    // the drag of rolling over it, in shares of the load: from *Slow at one speed (m/s) to *Fast at the other
    FIELD(float, dragSpeedSlow, 0x1C);
    FIELD(float, dragSideSlow, 0x20);
    FIELD(float, dragForwardSlow, 0x24);
    FIELD(float, dragSpeedFast, 0x28);
    FIELD(float, dragSideFast, 0x2C);
    FIELD(float, dragForwardFast, 0x30);
    // for a racing wheel's force feedback (force_feedback.cpp)
    FIELD(float, feel, 0x50);        // how much of the tyres' own twist comes through [FrictionTorqueScale]
    FIELD(float, kick, 0x54);        // how hard the ground kicks, and how fast that comes and goes [SurfaceNoiseTorqueScale]
    FIELD(float, kickSpeed, 0x58);   // [SurfaceNoiseTorqueVel]
    FIELD(float, kickLoad0, 0x5C);   // a factor on it by the wheel's load, in quarters of the car's weight, [SurfaceNoiseNormLoadScale0]
    FIELD(float, kickLoad1, 0x60);
    FIELD(float, kickOfLoad0, 0x64); // [SurfaceNoiseNormLoadScaleTorque0]
    FIELD(float, kickOfLoad1, 0x68);
    FIELD(float, kickSpeed0, 0x6C);  // and by speed, m/s [SurfaceNoiseSpeedScale0]
    FIELD(float, kickSpeed1, 0x70);
    FIELD(float, kickOfSpeed0, 0x74); // [SurfaceNoiseSpeedScaleTorque0]
    FIELD(float, kickOfSpeed1, 0x78);
    FIELD(float, kickOftenSpeed0, 0x7C); // s from one to the next, at random between two times, by speed [SurfaceNoiseRandFreqSpeedScale0]
    FIELD(float, kickOftenSpeed1, 0x80);
    FIELD(float, kickTimeLeast0, 0x84); // [SurfaceNoiseRandFreqMin0]
    FIELD(float, kickTimeMost0, 0x88);
    FIELD(float, kickTimeLeast1, 0x8C);
    FIELD(float, kickTimeMost1, 0x90);
    FIELD(float, dragTurns, 0x34); // how much of the drag also turns the car
    FIELD(float, bumpHeight, 0x38); // m
    FIELD(float, bumpsPerMetre, 0x3C); // of the 64 heights across the pattern
    // hit by a body (walls.cpp)
    FIELD(float, scrape, 0x18);          // its friction, a factor on the body's [BodyCollFriction]
    FIELD(uint8_t, springy, 0x40);       // it gives, like a tyre wall [IsSpringy]
    FIELD(float, springRate, 0x44);      // [SpringK]
    FIELD(float, springClosing, 0x48);   // its damping, pushed in and coming back [SpringCompD, SpringRebK]
    FIELD(float, springOpening, 0x4C);
    FIELD(float, bounce, 0x94);
};
struct SurfaceTable : Object
{
    FIELD(uint32_t, first, 0x10);
    ARRAY(float, bumps, 0x3C); // 64 by 64 heights, 0-1 (?)
    Surface operator[](uint32_t kind) const { return Surface{ { base, first + kind * 152 } }; }
};

// One of a triangle's
struct Corner : Object
{
    VECTOR(position, 0x0);
    FIELD(float, x, 0x0);
    FIELD(float, z, 0x8);
    FIELD(uint32_t, normalBits, 0x10); // the ground's there, not the triangle's
};

// The triangle a wheel touches (wheel+0x120), zero when it touches nothing
struct Contact : Object
{
    FIELD(uint8_t, kind, 0x0);
    FIELD(uint8_t, surface, 0x1);
    Corner corner(uint32_t i) const { return Corner{ { base, lift::Load<uint32_t>(base, at + 4 + i * 4) } }; }
    VECTOR(normal, 0x10);
};

// A tyre's data, from the game's database: one a compound and size
struct TyreData : Object
{
    FIELD(float, sideGrip, 0xC); // [TorqueFreeLatFrictionScale]
    FIELD(float, brakeGrip, 0x10); // [TorqueFreeLongFrictionScaleBrake]
    FIELD(float, driveGripSlow, 0x14); // at two speeds (m/s) [TorqueFreeLongFrictionScaleAccel0]
    FIELD(float, driveGripFast, 0x18); // [TorqueFreeLongFrictionScaleAccel1]
    FIELD(float, driveSpeedSlow, 0x1C); // [TorqueFreeLongFrictionScaleAccelSpeed0]
    FIELD(float, driveSpeedFast, 0x20); // [TorqueFreeLongFrictionScaleAccelSpeed1]
    static constexpr uint32_t kSideTable = 0x24, kForwardTable = 0x384; // TyreTable
    // grip against load (100 N): the load axis' ends, then the values there
    FIELD(float, loadLow, 0x24);
    FIELD(float, loadHigh, 0x28);
    FIELD(float, slipScaleLow, 0x54);
    FIELD(float, slipScaleHigh, 0x1EC);

    PART(Curve, gripOfTemperature, 0x6EC);
    PART(Curve, wearOfTemperature, 0x754);
    PART(Curve, gripOfPressure, 0x7BC);
    PART(Curve, wearOfPressure, 0x824);
    PART(Curve, gripOfCamberSide, 0x88C);
    PART(Curve, gripOfCamberForward, 0x8F4);
    PART(Curve, gripOfWear, 0x95C);
    PART(Curve, gripOfSpeed, 0x9C4);
    // how a racing wheel feels the tyre turn itself straight (0-1) [AffectCurveNormSlipAngleAffectAlignTorque and the like]
    PART(Curve, alignOfSideSlip, 0xA2C); // slips in shares of the peak's
    PART(Curve, alignOfForwardSlip, 0xA94);
    PART(Curve, alignOfLoad, 0xAFC);     // 100 N

    FIELD(float, inertia, 0xB64); // [MomentInertia]
    FIELD(float, treadCooling, 0xB78);         // 1/s towards 70 F [AirTempDiffHeatTransfer]
    FIELD(float, treadHotCooling, 0xB7C);      // 1/s more above treadHot [AirTempDiffHeatTransferOverheated]
    FIELD(float, treadHot, 0xB80); // [OverheatedTemp]
    FIELD(float, treadCoolingPerSpeed, 0xB84); // [AirSpeedToDoubleHeatTransfer]
    FIELD(float, rollingHeat, 0xB88); // [RollResistanceHeatTransfer]
    FIELD(float, slidingHeat, 0xB8C); // [FrictionHeatTransfer]
    FIELD(float, wearRate, 0xB90); // [FrictionWear]
    FIELD(float, heatPerSlide, 0xB94); // [RelTireSpeedToDoubleHeatTransfer]
    FIELD(float, heatPerLoad, 0xB98); // [LoadToDoubleHeatTransfer]
    // heat into the tread against slip: three points
    FIELD(float, treadSlip0, 0xB9C); // [HeatSlipMagToSlipPercentIn0]
    FIELD(float, treadHeat0, 0xBA0); // [HeatSlipMagToSlipPercentOut0]
    FIELD(float, treadSlip1, 0xBA4); // [HeatSlipMagToSlipPercentIn1]
    FIELD(float, treadHeat1, 0xBA8); // [HeatSlipMagToSlipPercentOut1]
    FIELD(float, treadSlip2, 0xBAC); // [HeatSlipMagToSlipPercentIn2]
    FIELD(float, treadHeat2, 0xBB0); // [HeatSlipMagToSlipPercentOut2]
    FIELD(float, pressureRate, 0xBB4); // [PressureChangeSpeed]
    FIELD(float, coreHeat, 0xBB8); // [SlidingFrictionHeatTransfer]
    FIELD(float, coreCooling, 0xBBC); // [SlidingOffsetCooling]
    FIELD(float, coreHot, 0xBC0); // [SlidingOffsetOverheatedTemp]
    FIELD(float, coreHotCooling, 0xBC4); // [SlidingOffsetCoolingOverheated]
    // heat into the core against slip: two points
    FIELD(float, coreSlip0, 0xBC8); // [SlidingSlipIn0]
    FIELD(float, coreHeat0, 0xBCC); // [SlidingSlipOut0]
    FIELD(float, coreSlip1, 0xBD0); // [SlidingSlipIn1]
    FIELD(float, coreHeat1, 0xBD4); // [SlidingSlipOut1]
    FIELD(float, coreToTread, 0xBD8); // [SlidingOffsetAddToTemp]
    FIELD(float, coreToTreadMost, 0xBDC); // [SlidingOffsetAddToTempClamp]
    // how far camber moves the heat to one edge
    FIELD(float, camberFull, 0xBE0); // [CamberAffectOutsideHeatIn]
    FIELD(float, camberShift, 0xBE4); // [CamberAffectOutsideHeatOut]
};

// A value and its mean over the last four substeps
struct History : Object
{
    FIELD(float, now, 0x0);
    FIELD(float, mean, 0x4);
    ARRAY(float, last, 0x8);
};

// One wheel, 0x3C0 bytes, four from car+0x11D0
struct Wheel : Object
{
    FIELD(float, spin, 0x8);          // rad/s
    FIELD(float, sinceRelease, 0x14); // s since the ABS last let go
    FIELD(float, brake, 0x18);        // 0-1
    FIELD(float, slipLately, 0x1C);   // 0-1, follows a tenth of slipMean (for effects?)
    FIELD(float, brakeHeat, 0x20);    // 0-1
    FIELD(float, bump, 0x24);         // m, the surface's own unevenness under the wheel, and how it changed
    FIELD(float, bumpChange, 0x28);
    FIELD(float, treadLeft, 0x2C); // one edge, the middle, the other edge (F)
    FIELD(float, treadMiddle, 0x30);
    FIELD(float, treadRight, 0x34);
    FIELD(float, core, 0x38); // over the tread's
    FIELD(float, pressure, 0x3C); // psi
    FIELD(float, wear, 0x40);     // 0-1
    FIELD(float, gripAll, 0x44);       // grip factors: both ways, sideways and forward
    FIELD(float, gripSide, 0x48);      // (from heat, wear, pressure, camber and speed)
    FIELD(float, gripForward, 0x4C);
    FIELD(float, gripForwardScale, 0x50);
    FIELD(float, gripAllScale, 0x54);
    FIELD(float, spring, 0x0);         // m, how far the wheel is up its travel
    FIELD(float, angle, 0x4);          // rad, how far it has turned, -pi to pi
    FIELD(float, steer, 0xC);          // rad: its own part of the steering angle, and what is shown
    FIELD(float, steerShown, 0x10);
    FIELD(float, braking, 0x58);       // g, this step
    // tyres juddering: which way now, the load's factor by it, s in this half and s of a whole one
    FIELD(float, judderWay, 0x5C);
    FIELD(float, loadScale, 0x60);
    FIELD(float, judderTime, 0x64);
    FIELD(float, judderPeriod, 0x68);
    // of the car's weight / 4, for telemetry
    FIELD(float, sideForceShare, 0x6C);
    FIELD(float, forwardForceShare, 0x70);
    FIELD(float, sideFriction, 0x74);
    FIELD(float, forwardFriction, 0x78);
    FIELD(float, yawTorque, 0x7C); // 100 Nm
    FIELD(float, loadShare, 0x80);
    static constexpr uint32_t kGroundNormal = 0x90;
    VECTOR(groundNormal, 0x90);
    VECTOR(hub, 0xA0);                 // its centre in the world, then its axes, by geometry.cpp
    static constexpr uint32_t kAxes = 0xC0; // Matrix
    VECTOR(axle, 0xC0);
    VECTOR(up, 0xD0);
    VECTOR(forward, 0xE0);
    // the same for show: as the steering wheel stands rather than the steering
    VECTOR(hubShown, 0xB0);
    static constexpr uint32_t kAxesShown = 0xF0;
    FIELD(float, brakeBroken, 0x1A0);  // 0-1, by hits
    FIELD(float, brakeHealth, 0x1A4);
    FIELD(float, damperBroken, 0x1A8);
    FIELD(float, damperHealth, 0x1AC); // scales the damping
    FIELD(uint8_t, forceValid, 0x1B0);
    FIELD(float, peakForward, 0x1B4);  // 100 N, the most the tyre could give at this load
    FIELD(float, peakSide, 0x1B8);
    FIELD(float, forceForward, 0x1BC); // 100 N, what it gives
    FIELD(float, forceSide, 0x1D4);
    // slips as a share of where the tyre peaks (1 = at the peak), then as they are
    FIELD(float, slipForwardShare, 0x1EC);
    FIELD(float, slipSideShare, 0x204);
    FIELD(float, slipShare, 0x21C);
    FIELD(float, slipAngleNow, 0x234); // rad
    FIELD(float, slipRatioNow, 0x24C);
    FIELD(float, antiRollForce, 0x294);
    FIELD(float, antiRollDamping, 0x298);
    FIELD(float, bumpStopDepth, 0x29C); // m past the end of the travel
    FIELD(float, springForce, 0x2A0);
    FIELD(float, springRate, 0x30C); // [SpringRate]
    FIELD(float, bumpDamping, 0x310); // [DampenBumpRate]
    FIELD(float, bumpForceMost, 0x314); // [DampenBumpClamp]
    FIELD(float, reboundDamping, 0x318); // [DampenReboundRate]
    FIELD(float, reboundForceMost, 0x31C); // [DampenReboundClamp]
    FIELD(float, bumpDampingLeaned, 0x320); // the bump damping of a car on its side
    FIELD(float, bumpStopRate, 0x324); // [BumpstopStiffness]
    FIELD(float, bumpStopDamping, 0x328); // [BumpstopDamping]
    FIELD(float, springRest, 0x32C);
    PART(Contact, contactData, 0x120);
    // their means over the last four substeps, which the assists and the tyre's heat go by
    FIELD(float, slipForwardMean, 0x1F0);
    FIELD(float, slipSideMean, 0x208);
    FIELD(float, slipMean, 0x220); // combined
    // what has such a mean, from forceForward (0x1BC) to suspensionLoad (0x264)
    static constexpr uint32_t kHistories = 8;
    History history(uint32_t i) const { return History{ { base, at + 0x1BC + i * 0x18 } }; }
    FIELD(float, slipForwardMeanLast, 0x27C); // the substep before's, and how fast it changes (1/s)
    FIELD(float, slipForwardMeanRate, 0x280);
    FIELD(float, suspensionLoad, 0x264); // 100 N
    FIELD(float, suspensionLoadMean, 0x268);
    FIELD(float, forceForwardMean, 0x1C0);
    // for a racing wheel's force feedback: the ground's kick (s until the next, where it is, where it goes and how fast)
    FIELD(int32_t, kickSurface, 0x2D0);
    FIELD(float, kickLeft, 0x2D4);
    FIELD(float, kickNow, 0x2D8);
    FIELD(float, kickSpeed, 0x2DC);
    FIELD(float, kickTarget, 0x2E0);
    FIELD(float, torqueSteer, 0x2E4);       // the drive force it feels, in quarters of the car's weight
    FIELD(float, slipSideFrameLast, 0x2E8); // slipSideMean a frame ago
    FIELD(float, aeroLoad, 0x284);
    FIELD(float, slideSide, 0x288); // the contact patch's sliding velocity, m/s
    FIELD(float, groundSpeed, 0x28C);
    FIELD(float, slideForward, 0x290);
    VECTOR(sideways, 0x2B0); // along the ground: the way the wheel's axle points, and the way it rolls
    VECTOR(ahead, 0x2C0);
    FIELD(uint8_t, touching, 0x2EC);
    FIELD(float, travelTop, 0x330);   // the travel's ends
    FIELD(float, travelBottom, 0x334);
    FIELD(int32_t, index, 0x2F0); // 0-1 front, 2-3 rear
    FIELD(float, radius, 0x300);
    FIELD(float, perRadius, 0x304);
    FIELD(float, castRadius, 0x308);        // what stands for the radius in the search for the ground
    FIELD(float, placeForward, 0x3A8);      // its place along the car
    FIELD(float, inertia, 0x33C);           // the rim's and brake's; the tyre has its own
    FIELD(float, brakeStrength, 0x340);     // the most it can brake its share of the car, in g
    FIELD(float, handbrakeStrength, 0x344);
    FIELD(float, coldTemperature, 0x348);
    FIELD(float, coldPressure, 0x34C);
    FIELD(float, baseGrip, 0x370);
    FIELD(float, rideHeight, 0x374);        // m, as tuned
    FIELD(float, hubHeight, 0x3A4);         // its centre above the car's centre of mass, at that ride height
    FIELD(int32_t, steers, 0x2F4);
    FIELD(int32_t, rear, 0x2F8);
    FIELD(int32_t, armed, 0x2FC);           // 1: on an arm of its own; else its axle's two wheels share a solid axle
    // the arm: where it turns, how long it is and how far the hub is from its end (m); camber by its slope, up and down
    FIELD(float, armSide, 0x350);
    FIELD(float, armHeight, 0x354);
    FIELD(float, armOffset, 0x358);
    FIELD(float, armLength, 0x35C);
    FIELD(float, camberUp, 0x360); // [CamberChangeRatioCompression]
    FIELD(float, camberDown, 0x364); // [CamberChangeRatioExpansion]
    FIELD(float, toe, 0x368);               // rad [StaticToe]
    FIELD(float, camber, 0x36C); // [StaticCamber]
    VECTOR(pinAxis, 0x380);                 // the line a steered wheel turns about, in its own axes
    VECTOR(pinPoint, 0x390);
    FIELD(float, springSpeed, 0x338);       // m/s, by the ground contact; opening
    FIELD(float, side, 0x3A0); // its place across the car: the sign tells the side
    POINTER(TyreData, tyre, 0x3B0);

    Contact ground() const { return touching ? contactData : Contact{ { base, 0 } }; }
};

struct AntiRollBar : Object
{
    POINTER(Wheel, left, 0x0);
    POINTER(Wheel, right, 0x4);
    FIELD(float, rate, 0x8); // [SwaybarStiffness]
    FIELD(float, damping, 0xC); // [SwaybarDamping]
};

// The engine, inside the car at +0x624
struct Engine : Object
{
    FIELD(float, speed, 0x0); // rad/s
    FIELD(float, acceleration, 0x4);
    FIELD(float, health, 0xC);
    FIELD(int32_t, nitrous, 0x10);   // asked for, on, s used in all and s on now
    FIELD(int32_t, nitrousOn, 0x14);
    FIELD(float, nitrousUsed, 0x18);
    FIELD(float, nitrousTime, 0x1C);
    FIELD(float, wear, 0x8);         // 0-1, by revving far past the limit; health comes from it
    FIELD(float, turboSpin, 0x20);   // what the turbo has stored: follows the engine's power
    FIELD(float, turboSpinRate, 0x24);
    FIELD(int32_t, turboShut, 0x2C); // the throttle let go
    FIELD(float, cutTime, 0x58);     // s of the limiter's cut, and of a misfire
    FIELD(float, missTime, 0x5C);
    FIELD(int32_t, limiting, 0x64);
    FIELD(int32_t, missing, 0x68);
    FIELD(float, turboBoost, 0x28);
    FIELD(float, chargerBoost, 0x30);
    FIELD(float, fuel, 0x34);        // what is left of it: like Car::tank
    FIELD(float, emptyTime, 0x38);   // s without fuel, and when it next starts or stops
    FIELD(float, emptyNext, 0x3C);
    FIELD(int32_t, sputtering, 0x40); // out of fuel: hardly any torque while it lasts
    FIELD(float, torque, 0x44);    // 100 Nm, what it gives now, and its share of the most (for the gauges)
    FIELD(float, torqueShare, 0x48);
    FIELD(float, power, 0x4C);
    FIELD(float, powerShare, 0x50);
    FIELD(float, torqueLeft, 0x54); // after turning itself
    FIELD(float, torqueScale, 0x60);
    FIELD(float, inertia, 0x6C);
    FIELD(float, redline, 0x70);
    // the torque map: against speed, closed and open throttle
    FIELD(float, mapLast, 0x74);
    FIELD(float, mapPerStep, 0x78);
    FIELD(float, mapStep, 0x7C);
    FIELD(uint32_t, mapCount, 0x80);
    ARRAY(float, mapClosed, 0x84);
    ARRAY(float, mapOpen, 0x2E0);
};

// A limited-slip differential
struct Differential : Object
{
    FIELD(float, ratio, 0x0);
    FIELD(float, lockLoaded, 0x4); // 100 Nm, the most it holds back: at full load, and with none [LimitedSlipTorqueAccel]
    FIELD(float, lockIdle, 0x8); // [LimitedSlipTorqueDecel]
    FIELD(float, fullLockSpeed, 0xC); // rad/s between the wheels [LimitedSlipRelVelClamp]
    FIELD(float, fullLoad, 0x10);     // 100 Nm [LimitedSlipAccelDefInputTorque]
};

// What a step changes: the rates the integrator takes
struct WheelRates : Object
{
    ARRAY(float, record, 0x34); // copies of the wheel's forces, slips and load (step.cpp)
    FIELD(float, spring, 0x2C); // m/s
    FIELD(float, spin, 0x30);   // rad/s^2
};
struct Rates : Object
{
    VECTOR(force, 0x0);   // 100 N
    VECTOR(torque, 0x10); // 100 Nm
    FIELD(float, steer, 0x24); // rad/s
    WheelRates wheel(uint32_t i) const { return WheelRates{ { base, at + i * 0x34 } }; }
    FIELD(float, engine, 0x20); // rad/s^2
    FIELD(float, clutch, 0x28);
    void setWheelSpin(uint32_t wheel, float v) const { lift::Store<float>(base, at + wheel * 0x34 + 0x30, v); }
};

// A wing: the front bumper's or the rear one. Coefficients are 100 N per (m/s)^2
struct AeroPart : Object
{
    VECTOR(arm, 0x0); // where its axle is from the centre of mass, in the car's axes
    FIELD(float, drag, 0x10); // [Drag]
    FIELD(float, dragSide, 0x14); // [LateralDrag]
    FIELD(float, downforce, 0x18); // [Downforce]
    FIELD(float, zeroDownforce, 0x1C); // the cosine to the way the car moves at which none is left [AngleZeroDownforce]
    FIELD(float, lever, 0x20);         // how far past the axle it acts, in shares of the arm
};

// How a part breaks [List_DamageModDef]
struct Fragility : Object
{
    FIELD(float, worksNew, 0x0);    // [ModZeroDamage]
    FIELD(float, worksBroken, 0x4); // [ModFullDamage]
    FIELD(float, hitFrom, 0x8);     // m/s (mph in the database): a softer hit does nothing [DamageMinImpact]
    FIELD(float, hitTo, 0xC);       // [DamageMaxImpact]
    FIELD(float, breaksFrom, 0x10); // how much it breaks at those two [DamageMin]
    FIELD(float, breaksTo, 0x14);
    FIELD(float, uneven, 0x18);     // the hit counts for this share more or less, at random [RandomImpact]
    FIELD(float, chanceHit0, 0x1C); // the chance that it breaks at all, by the hit [ProbabilityMinImpact]
    FIELD(float, chanceHit1, 0x20);
    FIELD(float, chance0, 0x24);    // [ProbabilityMin]
    FIELD(float, chance1, 0x28);
};

struct Car : Object
{
    // ---- Where it is and how it moves (world axes) -----------------------------------------------------------------------
    VECTOR(position, 0x10);
    VECTOR(right, 0x20); // the orientation's rows
    VECTOR(up, 0x30);
    VECTOR(forward, 0x40);
    VECTOR(velocity, 0x50);
    VECTOR(angularVelocity, 0x60);
    VECTOR(angularMomentum, 0x70);
    static constexpr uint32_t kOrientation = 0x20; // Matrix
    Matrix orientation() const { return Matrix{ { base, at + kOrientation } }; }
    Vector toWorld(Vector point) const { return Transform(point, orientation()) + position; } // of a point in its own axes
    FIELD(float, sinceSquared, 0xF14); // s since the orientation was last made orthogonal again

    // ---- Its mass --------------------------------------------------------------------------------------------------------
    FIELD(float, mass, 0xE0);
    FIELD(float, perMass, 0xE4);
    static constexpr uint32_t kInertia = 0xF0, kInverseInertia = 0x120; // Matrix: in its own axes, which don't change
    static constexpr uint32_t kWorldInertia = 0x80, kWorldInverseInertia = 0xB0; // Matrix
    FIELD(float, frontWeight, 0xFA8); // the front wheels' share of it
    FIELD(float, width, 0x4A0); // m
    ARRAY(float, middle, 0x490); // the middle of its body, from its centre of mass, and half its width, height and length
    ARRAY(float, half, 0x4A0);
    FIELD(float, reach, 0x168);  // m: nothing of it is further from its position
    // the spheres it collides with
    FIELD(uint32_t, spheres, 0x16C);
    float sphereRadius(uint32_t i) const { return lift::Load<float>(base, at + 0x170 + i * 32); }
    float sphereHeight(uint32_t i) const { return lift::Load<float>(base, at + 0x184 + i * 32); }
    void setSphereHeight(uint32_t i, float y) const { lift::Store<float>(base, at + 0x184 + i * 32, y); }
    Vector sphereCentre(uint32_t i) const { return { lift::LoadV(base, (at + 0x180 + i * 32) & ~0xFu) }; }
    void setSphere(uint32_t i, float radius, Vector centre) const
    {
        lift::StoreV(base, (at + 0x180 + i * 32) & ~0xFu, centre.v);
        lift::Store<float>(base, at + 0x170 + i * 32, radius);
    }
    VECTOR(spheresMiddle, 0x470); // the box around those, as the body's below
    VECTOR(spheresHalf, 0x480);
    VECTOR(middlePoint, 0x490);   // (the same as `middle` and `half`)
    VECTOR(halfSize, 0x4A0);
    VECTOR(modelOffset, 0x150);   // where the drawn car's origin is from the centre of mass
    FIELD(int32_t, isCar, 0x164);
    FIELD(uint32_t, material, 0x4B0); // the surface it is, for what hits it
    ARRAY(float, pushed, 0x4C0);      // as in impact.h's Body from here
    FIELD(int32_t, simulated, 0x4D0);
    FIELD(int32_t, elsewhere, 0x4D4); // not stepped here (another console has it)
    FIELD(uint8_t, fixed, 0x4D8);
    FIELD(float, frontTrack, 0xF9C); // m, between the middles of its tyres
    FIELD(float, rearTrack, 0xFA0);
    FIELD(float, wheelbase, 0xFA4);
    ARRAY(float, outline, 0xFE8);  // four, m: its outline from above, a box with its corners cut (shapes.cpp)
    FIELD(int32_t, frontArmed, 0xDCC); // as Wheel::armed
    FIELD(int32_t, rearArmed, 0xDD0);

    // ---- Its wheels: 0 and 1 in front, 2 and 3 behind --------------------------------------------------------------------
    Wheel wheel(uint32_t i) const { return Wheel{ { base, at + 0x11D0 + i * 0x3C0 } }; }
    uint32_t wheelIndex(Wheel w) const { return (w.at - at - 0x11D0) / 0x3C0; }
    PART(AntiRollBar, frontBar, 0xDD4);
    PART(AntiRollBar, rearBar, 0xDE4);
    PART(Fragility, tyreDamage, 0xDF4);
    PART(Fragility, brakeDamage, 0xE20);
    PART(Fragility, suspensionDamage, 0xE4C);

    // ---- What the driver asks, as it came in, and as it is taken over at the start of a frame ----------------------------
    FIELD(uint32_t, askedPedals, 0xF30);
    FIELD(uint32_t, askedSteer, 0xF34);
    FIELD(uint8_t, askedThrottle, 0xF30);
    FIELD(uint8_t, askedButtons, 0xF33);
    FIELD(uint32_t, pedals, 0x11C0);
    FIELD(uint32_t, steerWord, 0x11C4);
    FIELD(uint8_t, throttle, 0x11C0);
    FIELD(uint8_t, brakePedal, 0x11C1);
    FIELD(int8_t, steering, 0x11C2);
    FIELD(uint8_t, buttons, 0x11C3); // a set of Buttons
    FIELD(float, steerDirect, 0x11C4); // -1 to 1, when the wheels follow the control at once

    // ---- The player's pedals follow the pad's no faster than a set speed (0-255; the hand brake 0-1) ---------------------
    FIELD(float, throttleSmooth, 0xF40); // 0-255, the player's pedals follow the pad's no faster than a set speed
    FIELD(float, brakeSmooth, 0xF44);
    FIELD(float, handbrakeScale, 0xF48); // 0-1, the hand brake's
    FIELD(float, throttlePedal, 0xF04); // 0-1
    FIELD(float, stillTime, 0xF3C); // s stopped with no pedal pressed

    // ---- Who drives, and the options -------------------------------------------------------------------------------------
    FIELD(int32_t, isAI, 0xF10); // driven by the game: the settings' limits instead of the car's
    FIELD(int32_t, damageKind, 0xFD4); // a Realism. Full: revving too far wears the engine; else it only misfires, half as often
    FIELD(uint32_t, tyreSimulation, 0xFD8); // a Realism. Off: heat, pressure and wear have no effect
    FIELD(uint8_t, light, 0x3A1C); // a simpler step: no heat in the brakes and more left out
    FIELD(int32_t, plainGrip, 0xF98); // the wheels' base grip and nothing else
    FIELD(int32_t, noWheelspin, 0xFDC); // the driven wheels never spin past the tyre's peak (no traction control then)

    // ---- Steering --------------------------------------------------------------------------------------------------------
    FIELD(float, steer, 0x4E4); // rad
    FIELD(float, steerWheel, 0x4E8); // the same, held to steerSpeedMost: what the driver sees
    FIELD(float, steerRate, 0x4EC); // rad/s
    FIELD(float, steerTarget, 0x504);
    FIELD(float, steerOffset, 0x4FC); // rad, added to both front wheels
    FIELD(float, steeringBroken, 0x4F8); // 0-1, by hits: what makes steerOffset
    PART(Fragility, steeringDamage, 0x56C);
    FIELD(float, steerHeld, 0x4F0); // s the stick has been held over with the wheels at their limit
    FIELD(float, steerExtra, 0x4F4); // rad past the limit it has added since
    PART(SmoothCurve, steerBest, 0x598); // rad, by m/s: the angle the front tyres grip best at
    FIELD(float, steerMost, 0x534); // [SteerMaxAngle]
    FIELD(float, steerWheelMost, 0x538); // [SteerMaxAngleFiltered]
    FIELD(float, steerSpeedMost, 0x53C); // rad/s, turning in [SteerMaxAngVelTurning]
    FIELD(float, steerSpeedBack, 0x540); // straightening [SteerMaxAngVelStraighten]
    FIELD(float, steerSpeedSliding, 0x544); // with the rear sliding [SteerAngVelCountersteer]
    FIELD(float, steerSpeedExtra, 0x548); // past the angle the front tyres grip best at [SteerAngVelDynFindPeak]
    FIELD(float, steerSpeedTime, 0x54C); // s to reach a speed [SteerAccelTimeToMaxRate]
    FIELD(float, steerGees, 0x550); // steerBest is the angle that asks for this many times what the car can corner at [SteerSpeedSensitiveMaxGees]
    FIELD(float, steerAngleLeast, 0x554); // the limits below never go under this [SteerSpeedSensitiveMinMaxAngle]
    FIELD(float, steerSlowSpeed, 0x558); // m/s: between the two, steering slows down to steerFastShare [SteerSpeedSensitiveSlowSpeed]
    FIELD(float, steerFastSpeed, 0x55C); // [SteerSpeedSensitiveFastSpeed]
    FIELD(float, steerFastShare, 0x560); // [SteerSpeedSensitiveFastRateScale]
    static constexpr uint32_t kSteering = 0x4E4; // (the steering's own structure, for the game's functions)

    // ---- The engine ------------------------------------------------------------------------------------------------------
    PART(Engine, engine, 0x624);
    FIELD(float, idleSpeed, 0xB60);
    FIELD(float, limiterSpeed, 0xB6C);
    FIELD(uint8_t, engineInFront, 0xBC8);
    FIELD(float, healthNew, 0xB9C); // the engine's health when new and when worn out
    FIELD(float, healthWorn, 0xBA0);
    FIELD(float, fuelIdle, 0xC44); // how fast fuel goes, off the throttle and on it
    FIELD(float, fuelFull, 0xC48);
    FIELD(float, perMostTorque, 0xB7C); // for the gauges: 1 / the most torque and power, driving and braking
    FIELD(float, perMostDrag, 0xB84);
    FIELD(float, perMostPower, 0xB8C);
    FIELD(float, perMostDragPower, 0xB94);
    FIELD(float, mostTorque, 0xB78); // 100 Nm, and the engine speed where it is
    FIELD(float, mostTorqueSpeed, 0xB70);
    FIELD(float, mostDrag, 0xB80);
    FIELD(float, mostPower, 0xB88);  // 100 Nm times rad/s: 100 W
    FIELD(float, mostDragPower, 0xB90);
    FIELD(float, engineWearSpeed, 0xB98); // [RedlineWearSpeed]
    PART(Fragility, engineDamage, 0xB9C);
    FIELD(float, fuelStart, 0xC40);  // what was in the tank, and what fits in it [GasTankSize]
    FIELD(float, tank, 0xC4C);

    // ---- Its boosts: each a factor on the torque, by the boost and by the engine speed -----------------------------------
    FIELD(int32_t, nitrousFitted, 0xBCC);
    FIELD(float, nitrousFrom, 0xBD0); // the engine speeds it works between
    FIELD(float, nitrousTo, 0xBD4);
    FIELD(float, nitrousFactor, 0xBD8);
    FIELD(float, nitrousRamp, 0xBDC); // s to reach all of it
    FIELD(float, nitrousSupply, 0xBE0); // s
    FIELD(int32_t, turbo, 0xBE4);
    FIELD(float, turboInertia, 0xBE8);
    FIELD(float, turboFactorLow, 0xBEC);
    FIELD(float, turboFactorHigh, 0xBF0);
    FIELD(float, turboSpinLow, 0xBF4);
    FIELD(float, turboSpinHigh, 0xBF8);
    FIELD(float, turboLow, 0xBFC);
    FIELD(float, turboHigh, 0xC00);
    FIELD(float, turboSpeedLow, 0xC04);
    FIELD(float, turboSpeedHigh, 0xC08);
    FIELD(float, turboShareLow, 0xC0C);
    FIELD(float, turboShareHigh, 0xC10);
    FIELD(int32_t, charger, 0xC14);
    FIELD(uint32_t, chargerKind, 0xC18);
    FIELD(float, chargerFactorLow, 0xC1C);
    FIELD(float, chargerFactorHigh, 0xC20);
    FIELD(float, chargerLow, 0xC24);
    FIELD(float, chargerSlow, 0xC28); // the most boost at a standstill (chargerHigh: at the redline)
    FIELD(float, chargerHigh, 0xC2C);
    FIELD(float, chargerSpeedLow, 0xC30);
    FIELD(float, chargerSpeedHigh, 0xC34);
    FIELD(float, chargerShareLow, 0xC38);
    FIELD(float, chargerShareHigh, 0xC3C);

    // ---- The clutch ------------------------------------------------------------------------------------------------------
    FIELD(int32_t, clutchMode, 0x11C8); // a ClutchMode (gearbox.cpp)
    FIELD(float, clutchTime, 0xF38); // s in this clutchMode
    FIELD(float, clutchPedal, 0xC50); // 1: pressed
    FIELD(int32_t, declutched, 0xC54); // the clutch slips: engine and wheels turn on their own
    FIELD(float, clutchSlip, 0xD38); // rad/s, the last substep's
    FIELD(float, clutchLeast, 0xC60); // 100 Nm it always holds [ClutchMaxTorque]
    FIELD(float, clutchOpening, 0xD64); // 1/s, how fast the pedal goes down and up
    FIELD(float, clutchClosing, 0xD68);
    FIELD(float, launchSpeedLow, 0xB64); // the engine speeds a launch aims between (of the most torque and power, it seems)
    FIELD(float, launchSpeedHigh, 0xB68);
    FIELD(float, launchSpeedHeld, 0xB74); // the launch's own if noWheelspin

    // ---- The gearbox -----------------------------------------------------------------------------------------------------
    FIELD(int32_t, automatic, 0xC7C); // 1: the game changes gear
    FIELD(int32_t, gear, 0xC64); // 0 = reverse
    FIELD(int32_t, gearWanted, 0xC68);
    FIELD(uint32_t, gears, 0xC84); // how many, reverse among them
    float gearRatio(int32_t g) const { return lift::Load<float>(base, at + 0xC64 + (g + 3) * 12); }
    float gearSpeedDown(uint32_t g) const { return lift::Load<float>(base, at + 0xC8C + g * 12); } // engine rad/s to change at
    float gearSpeedUp(uint32_t g) const { return lift::Load<float>(base, at + 0xC90 + g * 12); }
    void setGearRatio(uint32_t g, float v) const { lift::Store<float>(base, at + 0xC64 + (g + 3) * 12, v); }
    void setGearSpeedDown(uint32_t g, float v) const { lift::Store<float>(base, at + 0xC8C + g * 12, v); }
    void setGearSpeedUp(uint32_t g, float v) const { lift::Store<float>(base, at + 0xC90 + g * 12, v); }
    FIELD(float, gearboxOut, 0xC6C); // rad/s after the gears
    float currentRatio() const { return shifting == 0 ? gearRatio(gear) : shiftRatio; }
    FIELD(uint8_t, shifting, 0xC80);
    FIELD(float, shiftRatio, 0xC74); // the ratio while shifting
    FIELD(float, shiftTime, 0xD34); // s in this part of a gear change
    FIELD(float, shiftScale, 0xD40);
    FIELD(float, gearboxBroken, 0xD3C); // 0-1, by hits
    PART(Fragility, gearboxDamage, 0xD70);
    FIELD(float, shiftLength, 0xD6C); // s
    FIELD(uint8_t, revving, 0xF1E); // a gear change waits for the engine to reach the new gear's speed
    FIELD(float, blip, 0xF00); // 0-1, the throttle a gear change uses
    FIELD(float, reverseTime, 0xC70); // s the brake has been held to change direction
    FIELD(uint8_t, reversing, 0xC78); // moving backwards already: the brake pedal brakes again
    FIELD(float, gearInertia, 0xCE8);
    FIELD(float, gearEfficiency, 0xDC8);

    // ---- From the gearbox to the wheels ----------------------------------------------------------------------------------
    FIELD(uint32_t, driven, 0xD4C); // a Drive
    uint32_t drivenWheels() const { return driven == Drive::AllWheels ? 4 : 2; }
    Wheel driveWheel(uint32_t i) const { return Wheel{ { base, lift::Load<uint32_t>(base, at + 0xD50 + i * 4) } }; }
    FIELD(float, axleRatio, 0xD2C); // two-wheel drive
    FIELD(float, rearSplit, 0xD30); // four-wheel drive: the rear's share of the torque
    POINTER(Differential, differential, 0xD60);
    PART(Differential, frontDifferential, 0xCF0); // four-wheel drive
    PART(Differential, rearDifferential, 0xD04);
    PART(Differential, centreDifferential, 0xD18); // (its ratio isn't used)
    FIELD(float, shaftInertia, 0xCEC);
    FIELD(float, inertiaScale, 0xD48);
    FIELD(float, shaftBroken, 0xD44); // 0-1, by hits
    PART(Fragility, shaftDamage, 0xD9C);

    // ---- Brakes, ABS, traction and stability control ---------------------------------------------------------------------
    PART(SmoothCurve, brakeBySpeed, 0xFF8); // the share of the brakes' strength, by m/s
    FIELD(float, brakeGripScale, 0xFAC); // [GameFrictionScaleBraking]
    FIELD(int32_t, absFitted, 0xF60);
    FIELD(int32_t, absActing, 0xF0C);
    FIELD(float, absSlipAI, 0xF64); // [ReleasePointABS]
    FIELD(float, absSlipFront, 0xF68); // slip ratio limits: straight ahead, and at full steering [ReleasePointABSFrontNoSteer]
    FIELD(float, absSlipFrontTurned, 0xF6C); // [ReleasePointABSFrontFullSteer]
    FIELD(float, absSlipRear, 0xF70); // [ReleasePointABSRearNoSteer]
    FIELD(float, absSlipRearTurned, 0xF74); // [ReleasePointABSRearFullSteer]
    FIELD(float, absReapply, 0xF78); // s [DurationABS]
    FIELD(int32_t, tractionFitted, 0xF7C);
    FIELD(float, throttleCut, 0xEFC); // 0-1, by traction control
    FIELD(float, tractionSlip, 0xF80); // [AssistsTCSSlipDefTakeoff]
    FIELD(float, tractionSlipFast, 0xF84); // [AssistsTCSSlipDefMoving]
    FIELD(int32_t, stabilityFitted, 0xF88);
    FIELD(int32_t, stabilityActing, 0xF08);
    FIELD(float, stabilityAngle, 0xF8C); // rear slip angle it starts at, and is full at [AssistsSTMSlipDefMin]
    FIELD(float, stabilityAngleFull, 0xF90); // [AssistsSTMSlipDefMax]
    FIELD(float, stabilityScale, 0xF94);

    // ---- Grip, and the hidden help ---------------------------------------------------------------------------------------
    POINTER(SurfaceTable, surfaces, 0x160);
    FIELD(float, driveGrip, 0xF50);
    FIELD(float, yawTorque, 0xF18); // 100 Nm, the tyres', before the limit
    FIELD(float, yawFactor, 0xFB0); // on the tyres' yaw torque at speed: a factor and a limit, when it adds to the rotation and when it goes against it [FrictionTorqueModTurnScale]
    FIELD(float, yawFactorAgainst, 0xFB4); // [FrictionTorqueModStraightenScale]
    FIELD(float, yawMost, 0xFB8); // [FrictionTorqueModTurnClamp]
    FIELD(float, yawMostAgainst, 0xFBC); // [FrictionTorqueModStraightenClamp]
    FIELD(float, rearHold, 0xFC0); // on the rear tyres' side force, while they slip little and the steering is near straight [FixListingRearFricScale]
    FIELD(float, rearHoldSlip, 0xFC4); // shares of the peak slip: all of it up to here, none from there [FixListingNormSlip0]
    FIELD(float, rearHoldSlipNone, 0xFC8); // [FixListingNormSlip1]
    FIELD(float, rearHoldSteer, 0xFCC); // [FixListingSteerAngle0]
    FIELD(float, rearHoldSteerNone, 0xFD0); // [FixListingSteerAngle1]

    // ---- The air ---------------------------------------------------------------------------------------------------------
    FIELD(float, downforceNow, 0x106C); // 100 N, for telemetry and the car behind
    FIELD(float, dragNow, 0x1070);
    FIELD(float, bodyDrag, 0x10B0); // [BodyAeroLongitudinalDrag]
    FIELD(float, bodyDragVertical, 0x10B4); // [BodyAeroVerticalDrag]
    FIELD(float, bodyDragSideFront, 0x10B8); // [BodyAeroLateralDragFront]
    FIELD(float, bodyDragSideRear, 0x10BC); // [BodyAeroLateralDragRear]
    FIELD(float, bodyDownforceFront, 0x10C0); // [BodyAeroForwardDownforceFront]
    FIELD(float, bodyDownforceRear, 0x10C4); // [BodyAeroForwardDownforceRear]
    FIELD(float, bodyZeroDownforce, 0x10C8); // [BodyAeroAngleZeroDownforce]
    FIELD(float, bodyAeroScale, 0x1050);
    FIELD(float, frontDownforceScale, 0x1058);
    FIELD(float, rearDownforceScale, 0x1060);
    FIELD(float, bodyBroken, 0x104C); // 0-1, by hits: what makes these three
    FIELD(float, frontWingBroken, 0x1054);
    FIELD(float, rearWingBroken, 0x105C);
    PART(Fragility, bodyDamage, 0x1130);
    PART(Fragility, frontWingDamage, 0x115C);
    PART(Fragility, rearWingDamage, 0x1188);
    PART(AeroPart, frontAero, 0x10D0);
    PART(AeroPart, rearAero, 0x1100);
    FIELD(int32_t, frontWingGone, 0x1068);
    FIELD(int32_t, rearWingGone, 0x1064);
    FIELD(uint8_t, limitsSpringLoad, 0x11B4); // with the springs carrying this much of the weight, downforce starts to pass them by, and wholly does [TireAeroHackShouldApply]
    FIELD(float, springLoadFrom, 0x11B8); // [TireAeroHackMinSpringLoad]
    FIELD(float, springLoadTo, 0x11BC); // [TireAeroHackMaxSpringLoad]

    // ---- The slipstream (drafting.cpp): how much it is in a wake and makes one for another (0-1), and what that leaves of each ---
    FIELD(float, draftFollowing, 0x1044);
    FIELD(float, draftLeading, 0x1048);
    FIELD(float, draftFrontDrag, 0x1030);
    FIELD(float, draftBodyDrag, 0x1034);
    FIELD(float, draftRearDrag, 0x1038);
    FIELD(float, draftFrontDownforce, 0x103C);
    FIELD(float, draftRearDownforce, 0x1040);

    // ---- Gusts: s left of one, and its force and arm in the car's axes ---------------------------------------------------
    FIELD(float, gustLeft, 0x1074);
    FIELD(float, gustLength, 0x1078);
    PART(Out, gust, 0x1080);
    FIELD(float, gustScale, 0x10CC); // [BodyAeroWIForceScale]
    VECTOR(windForce, 0x1090); // in the car's axes
    PART(Out, windForceOut, 0x1090);
    VECTOR(windArm, 0x10A0);
    PART(Out, windArmOut, 0x10A0);
    static constexpr uint32_t kRandom = 0x3A10; // the state of the car's own random numbers

    // ---- A racing wheel's force feedback (force_feedback.cpp) ------------------------------------------------------------
    FIELD(int32_t, feelsWheel, 0xFE4); // the player's car
    FIELD(int8_t, askedSteering, 0xF32);
    FIELD(float, feedback, 0x510); // -1 to 1
    ARRAY(float, feedbackParts, 0x514); // three, always 0
    FIELD(float, feedbackSmooth, 0x508); // the smoothed push, and how fast it changes
    FIELD(float, feedbackSpeed, 0x50C);
    FIELD(float, wheelPlace, 0x520); // where the player holds the wheel, -1 to 1, and how fast it turned the last three frames
    ARRAY(float, wheelSpeeds, 0x524);
    FIELD(int32_t, wheelSpeedNext, 0x530);
    FIELD(float, torqueSteerRight, 0x564); // [TorqueSteerRightSpeedScale]
    FIELD(float, torqueSteerLeft, 0x568); // [TorqueSteerLeftSpeedScale]

    // ---- Bookkeeping -----------------------------------------------------------------------------------------------------
    FIELD(uint8_t, substep, 0xF1C); // 0-3, the place in the histories
    FIELD(uint32_t, stepping, 0xFE0); // the State a substep works on, while it does
    FIELD(uint8_t, measuring, 0xF1D); // keeps the two below (double): m a rear wheel has rolled, and s

    // ---- For cameras and gauges ------------------------------------------------------------------------------------------
    VECTOR(acceleration, 0xE80); // m/s^2, and the means over four substeps of its three parts
    static constexpr uint32_t kAccelerationMeans = 0xEC0;
    VECTOR(accelerationShown, 0xE90); // smoothed, for cameras and gauges
    VECTOR(positionLast, 0xEA0); // the frame before's
    VECTOR(velocityShown, 0xEB0);

    uint32_t wheelsTouching() const // (the game's 82662230)
    {
        uint32_t n = 0;
        for (uint32_t i = 0; i < 4; i++)
            n += wheel(i).touching != 0;
        return n;
    }
};

// The velocity of a point of the car, `arm` from its centre of mass (the game's 82675398)
inline Vector PointVelocity(Car car, Vector arm) { return Cross(car.angularVelocity, arm) + car.velocity; }

constexpr float kDegrees = 0.017453292f;
constexpr float kGravity = 9.80665f;
constexpr float kMphSquared = 0.19984475f; // (m/s)^2 in an mph^2
} // namespace physics
