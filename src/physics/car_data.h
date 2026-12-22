// A car as the game's database describes it with its upgrades fitted (825B5558 fills it from gamedb.slt), and its tuning.
// setup.cpp, setup_engine.cpp and setup_wheels.cpp turn it into the numbers the physics runs on (car.h).
// [Name]: the database's column; [Table: Name] where the table helps. Its units: kg, m, mm for tyre widths, inches for
// rims, degrees, mph, rpm, psi, hp; springs, dampers and bars are per 100 kg of car.
#pragma once

#include "physics/car.h"

namespace physics
{
// A front or rear wing [List_AeroPhysics]. Drag and downforce are kg at 150 mph, at either end of the slider
struct AeroSource : Object
{
    // How much further out the wing's force acts than its axle, against its slider: three points
    struct Lever : Object
    {
        ARRAY(float, slider, 0x0);
        ARRAY(float, lever, 0xC);
    };
    FIELD(int32_t, fitted, 0x0);
    FIELD(float, standard, 0x4);     // where the slider stands untuned [DefaultTuneSlider]
    FIELD(float, dragLeast, 0x8);    // [Drag0]
    FIELD(float, downforceLeast, 0xC);
    FIELD(float, dragMost, 0x10);    // [Drag1]
    FIELD(float, downforceMost, 0x14);
    FIELD(float, zeroDownforce, 0x18); // degrees [AngleZeroDownforce]
    FIELD(float, dragSide, 0x1C);    // [LateralDrag]
    PART(Lever, leverAlone, 0x20);   // when there is no wing at the other end [DFTorqueScaleOne...]
    PART(Lever, leverBoth, 0x38);    // when there is one [DFTorqueScaleTwo...]
};

// An axle's springs, dampers and arms [List_SpringDamperPhysics], and its anti-roll bar [List_AntiSwayPhysics]
struct SpringSource : Object
{
    FIELD(int32_t, armed, 0x0);
    FIELD(float, heightStandard, 0x4); // m [DefRideHeight]
    FIELD(float, heightLeast, 0x8);
    FIELD(float, heightMost, 0xC);
    FIELD(float, heightSquashed, 0x10); // where the bump stop is [MaxCompressHeight]
    FIELD(float, rateStandard, 0x14);  // [DefSpringRate]
    FIELD(float, rateLeast, 0x18);
    FIELD(float, rateMost, 0x1C);
    FIELD(float, bumpStandard, 0x20);  // [DefDampenBumpRate]
    FIELD(float, bumpLeast, 0x24);
    FIELD(float, bumpMost, 0x28);
    FIELD(float, bumpForceMost, 0x2C); // [DampenBumpClamp]
    FIELD(float, reboundStandard, 0x30); // [DefDampenReboundRate]
    FIELD(float, reboundLeast, 0x34);
    FIELD(float, reboundMost, 0x38);
    FIELD(float, reboundForceMost, 0x3C); // [DampenReboundClamp]
    FIELD(float, bumpStopRate, 0x40);  // [BumpstopStiffness]
    FIELD(float, bumpStopDamping, 0x44);
    FIELD(float, barStandard, 0x48);   // [DefSwaybarStiffness]
    FIELD(float, barLeast, 0x4C);
    FIELD(float, barMost, 0x50);
    FIELD(float, barDamping, 0x54);
    FIELD(float, pivotSide, 0x58);     // m, where the arm turns [ChassisPivotX]
    FIELD(float, pivotHeight, 0x5C);   // [ChassisPivotY]
    FIELD(float, pivotInTyre, 0x60);   // and its other end, from the tyre's outside [TirePivotX]
    FIELD(float, camberUp, 0x64);      // [CamberChangeRatioCompression]
    FIELD(float, camberDown, 0x68);    // [CamberChangeRatioExpansion]
    FIELD(float, toe, 0x6C);           // degrees [StaticToe]
    FIELD(float, camber, 0x70);        // [StaticCamber]
    FIELD(float, caster, 0x74);        // [Caster]
    FIELD(float, pinOffset, 0x78);     // [SteerRotAxisTireOffsetX]
    FIELD(float, springSpeedMost, 0x7C); // m/s [YMaxSpringVel]
    FIELD(float, axleInertia, 0x80);
};

// A table of numbers against a slip, a temperature and the like [List_TireAffectCurve]
struct CurveSource : Object
{
    FIELD(uint32_t, count, 0x0);
    FIELD(float, first, 0x4);
    FIELD(float, last, 0x8);
    FIELD(float, scale, 0xC);
    ARRAY(float, value, 0x10);
};

// A tyre [List_TireCompound], at the width and on the rim the car has
struct TyreSource : Object
{
    FIELD(float, width, 0x0);  // mm
    FIELD(float, aspect, 0x4); // %
    FIELD(float, rim, 0x8);    // inches
    FIELD(float, grip, 0xC);   // a factor on both force tables [Combo_TireBrandCompound: FrictionScale]
    FIELD(float, wear, 0x10);  // [WearScale]
    FIELD(float, slipScale, 0x14); // on the slip at which it peaks [PeakSASRScale]
    ARRAY(float, plainGrip, 0x18); // six, as they are (TyreData::sideGrip on)
    static constexpr uint32_t kSideTable = 0x30, kForwardTable = 0x374; // TyreCurveSource
    FIELD(float, sideTableSlip, 0x34); // degrees: the side table's last slip
    ARRAY(float, wet, 0x6B8);      // [WetFrictionModFrictionScale, WetFrictionModSlipScale]
    static constexpr uint32_t kCurves = 0x6C0, kCurveSize = 100; // CurveSource, twelve
    static constexpr uint32_t kSlipOfPressure = 8; // the one that scales slipScale; the other eleven are the car's
    CurveSource curve(uint32_t i) const { return CurveSource{ { base, at + kCurves + i * kCurveSize } }; }
    FIELD(float, inertia, 0xB70);
    ARRAY(float, widths, 0xB74);     // wider tyres grip more: two widths (mm) and their factors [TireFricWidth0]
    ARRAY(float, gripOfWidth, 0xB7C); // [TireFricScale0]
    FIELD(float, treadCooling, 0xB84); // as in TyreData from here on, but for the units
    FIELD(float, treadHotCooling, 0xB88);
    FIELD(float, treadHot, 0xB8C);
    FIELD(float, speedDoubling, 0xB90); // mph at which the air cools it twice as well [AirSpeedToDoubleHeatTransfer]
    FIELD(float, rollingHeat, 0xB94);
    FIELD(float, slidingHeat, 0xB98);
    FIELD(float, wearRate, 0xB9C);
    FIELD(float, slideDoubling, 0xBA0); // mph [RelTireSpeedToDoubleHeatTransfer]
    FIELD(float, loadDoubling, 0xBA4);  // kg [LoadToDoubleHeatTransfer]
    ARRAY(float, heats, 0xBA8);         // seventeen, as they are (TyreData::treadSlip0 on)
    FIELD(float, camberFull, 0xBEC);    // degrees
    ARRAY(float, shown, 0xBF0);         // five, as they are (TyreData::camberShift, then the gauge's four temperatures)

    // m, unloaded: the sidewall's height is a share of the width (the game's 8266EA70)
    float radius() const { return MulAdd(width * 0.001f * aspect, 0.01f, rim * 0.0127f); }
    float widthMetres() const { return width * 0.001f; } // (8266E300)
};

// The tuning sliders, each from 0 to 1 between the least and the most it can be (tuning.cpp). As the player left it, a
// slider can also be below 0: untuned
struct AxleTuning : Object
{
    enum : uint32_t { Pressure, Camber, Toe, Caster, SpringRate, AntiRoll, RideHeight, Bump, Rebound, LockLoaded, LockIdle, Count };
    ARRAY(float, slider, 0x0);
};
struct Tuning : Object
{
    static constexpr uint32_t kCount = 43;
    ARRAY(float, all, 0x0);
    FIELD(float, frontDownforce, 0x0);
    FIELD(float, rearDownforce, 0x4);
    FIELD(float, finalDrive, 0x8);
    ARRAY(float, gear, 0xC); // eight, 0 = reverse
    FIELD(float, brakePressure, 0x2C);
    FIELD(float, brakeBias, 0x30);
    FIELD(float, handbrake, 0x34); // (no slider in the game's menus from here on, but for torqueSplit and the fuel)
    FIELD(float, torqueSplit, 0x38);
    FIELD(float, stability, 0x3C);
    FIELD(float, tractionTakeoff, 0x40);
    FIELD(float, tractionMoving, 0x44);
    FIELD(float, steerSpeed, 0x48);
    FIELD(float, steerAmount, 0x4C);
    PART(AxleTuning, front, 0x50);
    PART(AxleTuning, rear, 0x7C);
    FIELD(float, fuel, 0xA8);
};

struct CarData : Object
{
    FIELD(uint32_t, driven, 0x0); // a Drive [DriveType]

    // ---- What the driver holds ----
    PART(Fragility, gearboxDamage, 0x4); // [GearBoxDamageModDefID]
    PART(Fragility, shaftDamage, 0x30);  // [DrivelineDamageModDefID]
    FIELD(float, steerMost, 0x5C);     // degrees [SteerMaxAngle]
    FIELD(float, steerWheelMost, 0x60);
    ARRAY(float, steerSpeeds, 0x64);   // four, degrees/s (Car::steerSpeedMost on)
    FIELD(float, steerSpeedTime, 0x74);
    FIELD(float, steerGees, 0x78);     // the steering at speed stops where the car corners at this much more than it can [SteerSpeedSensitiveMaxGees]
    FIELD(float, steerAngleLeast, 0x7C); // degrees
    FIELD(float, steerSlowSpeed, 0x80); // mph
    FIELD(float, steerFastSpeed, 0x84);
    FIELD(float, steerFastShare, 0x88);
    FIELD(float, torqueSteerRight, 0x8C);
    FIELD(float, torqueSteerLeft, 0x90);
    PART(Fragility, steeringDamage, 0x94); // degrees it is then askew
    FIELD(float, tractionTakeoff, 0xC0);   // [AssistsTCSSlipDefTakeoff]
    FIELD(float, tractionMoving, 0xC4);
    FIELD(float, stabilityAngle, 0xC8);    // [AssistsSTMSlipDefMin]
    FIELD(float, stabilityAngleFull, 0xCC);
    FIELD(float, yawFactor, 0xD0);         // [FrictionTorqueModTurnScale]
    FIELD(float, yawFactorAgainst, 0xD4);
    FIELD(float, yawMost, 0xD8);           // degrees/s^2 [FrictionTorqueModTurnClamp]
    FIELD(float, yawMostAgainst, 0xDC);
    FIELD(float, rearHold, 0xE0);          // [FixListingRearFricScale]
    FIELD(float, rearHoldSlip, 0xE4);
    FIELD(float, rearHoldSlipNone, 0xE8);
    FIELD(float, rearHoldSteer, 0xEC);     // degrees
    FIELD(float, rearHoldSteerNone, 0xF0);

    // ---- The body ----
    FIELD(float, wheelbase, 0x100);   // [ModelWheelbase]
    FIELD(float, frontTrack, 0x104);  // over the outsides of the tyres [ModelFrontTrackOuter]
    FIELD(float, rearTrack, 0x108);
    VECTOR(modelCentre, 0x120);       // the ground between the wheels, in the drawn car's axes [BottomCenterWheelbasePosx]
    VECTOR(boundsLeast, 0x130);       // the body's box, from there
    VECTOR(boundsMost, 0x140);
    ARRAY(float, outline, 0x150);     // four: Car::outline
    struct Sphere : Object // what it collides with, from the model's Physics_MAXData.xml
    {
        FIELD(float, radius, 0x0);
        VECTOR(centre, 0x10);
    };
    FIELD(uint32_t, spheres, 0x160);
    Sphere sphere(uint32_t i) const { return Sphere{ { base, at + 0x170 + i * 32 } }; }
    VECTOR(spheresOffset, 0x470);
    FIELD(float, spheresScale, 0x480); // on where they are and on how big they are
    FIELD(float, spheresGrow, 0x484);
    FIELD(float, dragScale, 0x490);   // [GameDragScale]
    FIELD(float, torqueScale, 0x494); // [GameTorqueScale]
    FIELD(float, massStock, 0x4A0);   // kg [List_UpgradeWeight: Mass]
    FIELD(float, centreHeight, 0x4A4); // m [CMHeight]
    FIELD(float, frontWeight, 0x4A8); // the front's share of the weight [CMBackFront]
    FIELD(float, leftWeight, 0x4AC);  // [CMLeftRight]
    VECTOR(boxSize, 0x4B0);           // m, what stands for the car's weight [BlockDimX]
    ARRAY(float, bodyDrag, 0x4C0);    // four, kg at 150 mph (Car::bodyDrag on) [BodyAeroLongitudinalDrag]
    FIELD(float, bodyDownforceFront, 0x4D0); // [BodyAeroForwardDownforceFront]
    FIELD(float, bodyDownforceRear, 0x4D4);
    FIELD(float, bodyZeroDownforce, 0x4D8);  // degrees
    FIELD(float, gustScale, 0x4DC);   // [BodyAeroWIForceScale]
    PART(Fragility, bodyDamage, 0x4E0); // [BodyDragDamageModDefID]
    PART(Fragility, frontWingDamage, 0x50C);
    PART(Fragility, rearWingDamage, 0x538);
    FIELD(uint8_t, limitsSpringLoad, 0x564);
    FIELD(float, springLoadFrom, 0x568);
    FIELD(float, springLoadTo, 0x56C);
    PART(AeroSource, frontAero, 0x570);
    PART(AeroSource, rearAero, 0x5C0);

    // ---- Brakes [List_UpgradeBrakes] ----
    FIELD(float, brakeGripScale, 0x610); // [GameFrictionScaleBraking]
    FIELD(float, brakePressure, 0x614);  // [BrakeTorqueSlider]
    FIELD(float, brakeBias, 0x618);
    FIELD(float, handbrake, 0x61C);      // [BiasHandbrake]
    FIELD(float, absSlipAI, 0x620);
    FIELD(float, absReapply, 0x624);
    ARRAY(float, absSlips, 0x628);       // four (Car::absSlipFront on)
    PART(Fragility, brakeDamage, 0x638);

    // ---- Suspension ----
    PART(SpringSource, frontSprings, 0x664);
    PART(SpringSource, rearSprings, 0x6E8);
    PART(Fragility, suspensionDamage, 0x76C);
    PART(Fragility, tyreDamage, 0x798);

    // ---- From the engine to the wheels ----
    FIELD(float, clutchTorque, 0x7C4);   // Nm [ClutchMaxTorque]
    FIELD(float, clutchOpenTime, 0x7C8); // s [ClutchInTime]
    FIELD(float, clutchCloseTime, 0x7CC);
    FIELD(float, gearInertia, 0x7D0);    // [List_UpgradeTransmission: MomentInertia]
    FIELD(float, flywheelInertia, 0x7D4); // [List_UpgradeFlywheel]
    FIELD(float, shiftTime, 0x7D8);      // s
    FIELD(float, finalDrive, 0x7DC);
    FIELD(uint32_t, gears, 0x7E0);       // reverse among them
    ARRAY(float, gear, 0x7E4);
    FIELD(float, shaftInertia, 0x804);   // [List_UpgradeDriveline]
    // three differentials: the most torque each holds back with the engine pulling and not (Nm), the speed between its
    // sides (rpm) at which it does, and the torque that counts as pulling [List_UpgradeDifferential]
    struct Lock : Object
    {
        FIELD(float, loaded, 0x0);
        FIELD(float, idle, 0x4);
        FIELD(float, fullSpeed, 0x8);
        FIELD(float, fullLoad, 0xC);
    };
    PART(Lock, frontLock, 0x808);
    PART(Lock, rearLock, 0x818);
    PART(Lock, centreLock, 0x828);
    FIELD(float, torqueSplit, 0x838);    // four-wheel drive: the front's share, though its column is [RearToqueSplit]
    FIELD(float, frontSpacers, 0x83C);   // m further out for its wheels: always 0, nothing fills them in
    FIELD(float, rearSpacers, 0x840);
    FIELD(float, frontGrip, 0x844);      // [FrontFrictionScale]
    FIELD(float, rearGrip, 0x848);

    // ---- The engine (setup_engine.cpp) ----
    FIELD(float, engineInertia, 0x84C);  // [Data_Engine]
    FIELD(float, tank, 0x850);
    FIELD(float, fuelIdle, 0x854);       // [GasBurnRateZeroThrottle]
    FIELD(float, fuelFull, 0x858);
    PART(Fragility, engineDamage, 0x864);
    FIELD(float, breathing, 0x890);      // torque factors: the intake's and the exhaust's together,
    FIELD(float, camshaft, 0x894);       // (always 1: a camshaft brings torque curves of its own)
    FIELD(float, redline, 0x898);        // rpm; these come with the camshaft [List_UpgradeEngineCamValves]
    FIELD(float, stallSpeed, 0x89C);     // [StallRPM]
    FIELD(float, launchSpeed, 0x8A0);    // [StartRPM]
    FIELD(float, wearSpeed, 0x8A4);      // [RedlineWearSpeed]
    FIELD(float, mapLast, 0x8A8);        // [TorqueCurveMaxRPM]
    FIELD(uint32_t, mapCount, 0x8AC);
    struct TorqueCurve : Object // Nm [List_TorqueCurve]
    {
        FIELD(float, scale, 0x0);
        ARRAY(float, value, 0x8);
    };
    TorqueCurve torque(uint32_t throttle) const { return TorqueCurve{ { base, at + 0x8B0 + throttle * 0x264 } }; } // closed, open
    FIELD(float, inertiaScale, 0xD78);   // the block's
    FIELD(float, block, 0xD7C);          // torque factors: pistons and displacement,
    FIELD(float, ignition, 0xD80);       // fuel and ignition together
    FIELD(int32_t, nitrous, 0xD84);
    FIELD(float, nitrousFactor, 0xD88);
    FIELD(float, nitrousFrom, 0xD8C);    // rpm
    FIELD(float, nitrousTo, 0xD90);
    FIELD(float, nitrousRamp, 0xD94);    // s
    FIELD(float, nitrousSupply, 0xD98);
    struct Turbo : Object // [List_UpgradeEngineTurbo]
    {
        FIELD(int32_t, fitted, 0x0);
        FIELD(float, inertia, 0x4);
        FIELD(float, most, 0x8);       // the torque factor at full boost, and the power (hp) that spins it that fast [MaxScale, PowerMaxScale]
        FIELD(float, mostPower, 0xC);
        FIELD(float, least, 0x10);     // [MinScale, PowerMinScale]
        FIELD(float, leastPower, 0x14);
        FIELD(float, robs, 0x18);      // the torque factor of having it at all, without boost [RobScale]
        ARRAY(float, dropSpeed, 0x1C); // two speeds (rpm) and the shares of the boost there [TorqueDropOffRPM0]
        ARRAY(float, dropShare, 0x24);
    };
    PART(Turbo, turbo, 0xD9C);
    struct Charger : Object // a supercharger [List_UpgradeEngineCSC, List_UpgradeEngineDSC]
    {
        FIELD(int32_t, fitted, 0x0);
        FIELD(uint32_t, kind, 0x4);
        FIELD(float, slow, 0x8);       // the torque factors at a standstill and at the redline [ZeroRPMScale, RedlineRPMScale]
        FIELD(float, fast, 0xC);
        FIELD(float, robs, 0x10);
        ARRAY(float, dropSpeed, 0x14);
        ARRAY(float, dropShare, 0x1C);
    };
    PART(Charger, charger, 0xDC8);
    FIELD(int32_t, intercooler, 0xDEC);
    FIELD(float, intercoolerFactor, 0xDF0); // [MaxScaleScale]

    PART(TyreSource, frontTyre, 0xDF4);
    PART(TyreSource, rearTyre, 0x19F8);

    // ---- The tuning, the options, and what all parts add up to ----
    PART(Tuning, tuning, 0x25FC);
    FIELD(uint32_t, automatic, 0x26A8);
    FIELD(uint8_t, shifting, 0x26AC);
    FIELD(uint8_t, engineInFront, 0x26AD); // [List_EnginePlacement]
    FIELD(uint32_t, abs, 0x26B0);
    FIELD(uint32_t, traction, 0x26B4);
    FIELD(uint32_t, stability, 0x26B8);
    FIELD(uint32_t, damage, 0x26BC);       // a Realism
    FIELD(uint32_t, tyreWear, 0x26C0);
    FIELD(float, partsDrag, 0x26C4);       // every part's DragScale, multiplied
    FIELD(float, partsGusts, 0x26C8);      // every part's WindInstabilityScale, multiplied
    FIELD(float, partsMass, 0x26CC);       // every part's MassDiff, added: kg
    FIELD(uint32_t, material, 0x26D0);
};

constexpr float kMph = 0.44704f;     // m/s
constexpr float kRpm = 0.1047197f;   // rad/s, as the game has it
constexpr float kKgf = 0.0980665f;   // 100 N

// Between two limits by a slider's share
inline float Between(float least, float most, float share) { return MulAdd(most - least, share, least); }

// The car's own copy: with limited damage a part loses half as much as with full damage
void FitFragility(Fragility to, Fragility from, uint32_t damage); // setup.cpp
void FitTyre(TyreData tyre, TyreSource source, float pressure);  // tyre_tables.cpp
void FitEngine(Car car, CarData data);                           // setup_engine.cpp
void FitBody(Car car, CarData data);                             // setup_body.cpp
void FitNewBody(Car car, CarData data);
void FitSpheresBox(Car car);
void FitWheels(Car car, CarData data);                           // setup_wheels.cpp
void FillTuning(CarData data, Tuning wanted);                    // tuning.cpp
} // namespace physics
