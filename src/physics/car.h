// The structures the handling model works on (docs/physics-model.md says how each field was told). Offsets are bytes.
#pragma once

#include "physics/mathf.h"

namespace physics
{
// What the ground is made of, 152 bytes each
struct Surface : Object
{
    FIELD(float, grip, 0x0);
    FIELD(float, heating, 0x4);       // how much of the sliding heats and wears the tyre
    FIELD(float, looseness, 0x8);     // 0: slip peaks where the tyre's does; 1: at loosePeak
    FIELD(float, loosePeak, 0x10);    // degrees
};
struct SurfaceTable : Object
{
    FIELD(uint32_t, first, 0x10);
    Surface operator[](uint32_t kind) const { return Surface{ { base, first + kind * 152 } }; }
};

// What a wheel touches (wheel+0x120), zero when it touches nothing
struct Contact : Object
{
    FIELD(uint8_t, surface, 0x1);
};

// A tyre's data, from the game's database: one a compound and size
struct TyreData : Object
{
    FIELD(float, sideGrip, 0xC);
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

    FIELD(float, inertia, 0xB64);
    FIELD(float, treadCooling, 0xB78);         // 1/s towards 70 F
    FIELD(float, treadHotCooling, 0xB7C);      // 1/s more above treadHot
    FIELD(float, treadHot, 0xB80);
    FIELD(float, treadCoolingPerSpeed, 0xB84);
    FIELD(float, rollingHeat, 0xB88);
    FIELD(float, slidingHeat, 0xB8C);
    FIELD(float, wearRate, 0xB90);
    FIELD(float, heatPerSlide, 0xB94);
    FIELD(float, heatPerLoad, 0xB98);
    // heat into the tread against slip: three points
    FIELD(float, treadSlip0, 0xB9C);
    FIELD(float, treadHeat0, 0xBA0);
    FIELD(float, treadSlip1, 0xBA4);
    FIELD(float, treadHeat1, 0xBA8);
    FIELD(float, treadSlip2, 0xBAC);
    FIELD(float, treadHeat2, 0xBB0);
    FIELD(float, pressureRate, 0xBB4);
    FIELD(float, coreHeat, 0xBB8);
    FIELD(float, coreCooling, 0xBBC);
    FIELD(float, coreHot, 0xBC0);
    FIELD(float, coreHotCooling, 0xBC4);
    // heat into the core against slip: two points
    FIELD(float, coreSlip0, 0xBC8);
    FIELD(float, coreHeat0, 0xBCC);
    FIELD(float, coreSlip1, 0xBD0);
    FIELD(float, coreHeat1, 0xBD4);
    FIELD(float, coreToTread, 0xBD8);
    FIELD(float, coreToTreadMost, 0xBDC);
    // how far camber moves the heat to one edge
    FIELD(float, camberFull, 0xBE0);
    FIELD(float, camberShift, 0xBE4);
};

// One wheel, 0x3C0 bytes, four from car+0x11D0
struct Wheel : Object
{
    FIELD(float, spin, 0x8);          // rad/s
    FIELD(float, sinceRelease, 0x14); // s since the ABS last let go
    FIELD(float, brake, 0x18);        // 0-1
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
    FIELD(float, braking, 0x58);       // g, this step
    FIELD(float, loadScale, 0x60);
    // of the car's weight / 4, for telemetry
    FIELD(float, sideForceShare, 0x6C);
    FIELD(float, forwardForceShare, 0x70);
    FIELD(float, sideFriction, 0x74);
    FIELD(float, forwardFriction, 0x78);
    FIELD(float, loadShare, 0x80);
    VECTOR(groundNormal, 0x90);
    VECTOR(contactPoint, 0xA0);
    VECTOR(axle, 0xC0);
    VECTOR(down, 0xD0);                // from the hub to the contact
    FIELD(float, brakeHealth, 0x1A4);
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
    FIELD(float, springRate, 0x30C);
    FIELD(float, bumpDamping, 0x310);
    FIELD(float, bumpForceMost, 0x314);
    FIELD(float, reboundDamping, 0x318);
    FIELD(float, reboundForceMost, 0x31C);
    FIELD(float, bumpDampingLeaned, 0x320); // the bump damping of a car on its side
    FIELD(float, bumpStopRate, 0x324);
    FIELD(float, bumpStopDamping, 0x328);
    FIELD(float, springRest, 0x32C);
    PART(Contact, contactData, 0x120);
    FIELD(float, slipRatio, 0x1F0);
    FIELD(float, slipAngle, 0x208);
    FIELD(float, slip, 0x220); // combined
    FIELD(float, suspensionLoad, 0x264); // 100 N
    FIELD(float, aeroLoad, 0x284);
    FIELD(float, slideSide, 0x288); // the contact patch's sliding velocity, m/s
    FIELD(float, groundSpeed, 0x28C);
    FIELD(float, slideForward, 0x290);
    FIELD(uint8_t, touching, 0x2EC);
    FIELD(float, travelTop, 0x330);   // the travel's ends
    FIELD(float, travelBottom, 0x334);
    FIELD(int32_t, index, 0x2F0); // 0-1 front, 2-3 rear
    FIELD(float, radius, 0x300);
    FIELD(float, perRadius, 0x304);
    FIELD(float, inertia, 0x33C);           // the rim's and brake's; the tyre has its own
    FIELD(float, brakeStrength, 0x340);     // the most it can brake its share of the car, in g
    FIELD(float, handbrakeStrength, 0x344);
    FIELD(float, coldTemperature, 0x348);
    FIELD(float, coldPressure, 0x34C);
    FIELD(float, baseGrip, 0x370);
    FIELD(float, side, 0x3A0); // its place across the car: the sign tells the side
    POINTER(TyreData, tyre, 0x3B0);

    Contact ground() const { return touching ? contactData : Contact{ { base, 0 } }; }
};

// The engine, inside the car at +0x624
struct Engine : Object
{
    FIELD(float, speed, 0x0); // rad/s
    FIELD(float, acceleration, 0x4);
    FIELD(float, health, 0xC);
    FIELD(int32_t, extraOn, 0x14); // (a third boost, by a charge that runs down: nitrous?)
    FIELD(float, extraLeft, 0x1C);
    FIELD(float, turboBoost, 0x28);
    FIELD(float, chargerBoost, 0x30);
    FIELD(int32_t, cut, 0x40);     // at the limiter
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
    FIELD(float, lockLoaded, 0x4); // 100 Nm, the most it holds back: at full load, and with none
    FIELD(float, lockIdle, 0x8);
    FIELD(float, fullLockSpeed, 0xC); // rad/s between the wheels
    FIELD(float, fullLoad, 0x10);     // 100 Nm
};

// What a step changes: the rates the integrator takes
struct WheelRates : Object
{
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

struct Car : Object
{
    VECTOR(position, 0x10);
    VECTOR(right, 0x20); // the orientation's rows
    VECTOR(up, 0x30);
    VECTOR(forward, 0x40);
    VECTOR(velocity, 0x50);
    VECTOR(angularVelocity, 0x60);
    VECTOR(angularMomentum, 0x70);
    static constexpr uint32_t kWorldInertia = 0x80, kWorldInverseInertia = 0xB0; // Matrix
    FIELD(float, mass, 0xE0);
    FIELD(float, perMass, 0xE4);
    POINTER(SurfaceTable, surfaces, 0x160);

    // the drivetrain
    PART(Engine, engine, 0x624);
    // for the gauges: 1 / the engine's most torque and power, driving and braking
    FIELD(float, perMostTorque, 0xB7C);
    FIELD(float, perMostDrag, 0xB84);
    FIELD(float, perMostPower, 0xB8C);
    FIELD(float, perMostDragPower, 0xB94);
    // the boosts (Engine's *Boost), each a torque factor that depends on the boost and on the engine's speed
    FIELD(float, extraFactor, 0xBD8);
    FIELD(float, extraFull, 0xBDC);
    FIELD(int32_t, turbo, 0xBE4);
    FIELD(float, turboFactorLow, 0xBEC);
    FIELD(float, turboFactorHigh, 0xBF0);
    FIELD(float, turboLow, 0xBFC);
    FIELD(float, turboHigh, 0xC00);
    FIELD(float, turboSpeedLow, 0xC04);
    FIELD(float, turboSpeedHigh, 0xC08);
    FIELD(float, turboShareLow, 0xC0C);
    FIELD(float, turboShareHigh, 0xC10);
    FIELD(int32_t, charger, 0xC14);
    FIELD(float, chargerFactorLow, 0xC1C);
    FIELD(float, chargerFactorHigh, 0xC20);
    FIELD(float, chargerLow, 0xC24);
    FIELD(float, chargerHigh, 0xC2C);
    FIELD(float, chargerSpeedLow, 0xC30);
    FIELD(float, chargerSpeedHigh, 0xC34);
    FIELD(float, chargerShareLow, 0xC38);
    FIELD(float, chargerShareHigh, 0xC3C);
    FIELD(float, clutchPedal, 0xC50);     // 1: pressed
    FIELD(int32_t, declutched, 0xC54);    // the clutch slips: engine and wheels turn on their own
    FIELD(float, clutchLeast, 0xC60);     // 100 Nm it always holds
    FIELD(int32_t, gear, 0xC64);          // 0 = reverse
    FIELD(float, gearboxOut, 0xC6C);      // rad/s after the gears
    FIELD(float, shiftRatio, 0xC74);      // the ratio while shifting
    FIELD(uint8_t, shifting, 0xC80);
    float gearRatio(int32_t g) const { return lift::Load<float>(base, at + 0xC64 + (g + 3) * 12); }
    FIELD(float, frontRatio, 0xCF0);      // four-wheel drive: front and rear axle ratios
    FIELD(float, rearRatio, 0xD04);
    FIELD(float, gearInertia, 0xCE8);
    FIELD(float, shaftInertia, 0xCEC);
    FIELD(float, inertiaScale, 0xD48);
    POINTER(Differential, differential, 0xD60);
    FIELD(float, gearEfficiency, 0xDC8);
    FIELD(float, handbrakeScale, 0xF48);
    FIELD(uint8_t, buttons, 0x11C3);
    float currentRatio() const { return shifting == 0 ? gearRatio(gear) : shiftRatio; }
    FIELD(float, axleRatio, 0xD2C);       // two-wheel drive
    FIELD(uint32_t, driven, 0xD4C);       // 0, 1: an axle; 2: both
    Wheel driveWheel(uint32_t i) const { return Wheel{ { base, lift::Load<uint32_t>(base, at + 0xD50 + i * 4) } }; }

    // the driver's controls and assists
    FIELD(float, throttleCut, 0xEFC);     // 0-1, by traction control
    FIELD(int32_t, stabilityActing, 0xF08);
    FIELD(int32_t, absActing, 0xF0C);
    FIELD(int32_t, assistPreset, 0xF10);  // fixed limits instead of the car's
    FIELD(int32_t, absFitted, 0xF60);
    FIELD(float, absSlipPreset, 0xF64);
    FIELD(float, absSlipFront, 0xF68);    // slip ratio limits: straight ahead, and at full steering
    FIELD(float, absSlipFrontTurned, 0xF6C);
    FIELD(float, absSlipRear, 0xF70);
    FIELD(float, absSlipRearTurned, 0xF74);
    FIELD(float, absReapply, 0xF78);      // s
    FIELD(int32_t, tractionFitted, 0xF7C);
    FIELD(float, tractionSlip, 0xF80);
    FIELD(float, tractionSlipFast, 0xF84);
    FIELD(int32_t, stabilityFitted, 0xF88);
    FIELD(float, stabilityAngle, 0xF8C);  // rear slip angle it starts at, and is full at
    FIELD(float, stabilityAngleFull, 0xF90);
    // the rear tyres' side force is scaled by rearHold while they slip little and the steering is near straight
    FIELD(float, rearHold, 0xFC0);
    FIELD(float, rearHoldSlip, 0xFC4);     // shares of the peak slip: all of it up to here, none from there
    FIELD(float, rearHoldSlipNone, 0xFC8);
    FIELD(float, rearHoldSteer, 0xFCC);
    FIELD(float, rearHoldSteerNone, 0xFD0);
    FIELD(float, steer, 0x4E4);            // rad
    FIELD(float, steerWheel, 0x4E8);       // the same, held to steerSpeedMost: what the driver sees
    FIELD(float, steerMost, 0x534);
    FIELD(float, steerWheelMost, 0x538);
    FIELD(float, steerSpeedMost, 0x53C);   // rad/s
    FIELD(int32_t, noWheelspin, 0xFDC);    // the driven wheels never spin past the tyre's peak (no traction control then)
    FIELD(uint32_t, spinTaken, 0xFE0);     // (a record that also counts the spin noWheelspin takes off)
    FIELD(uint8_t, brakePedal, 0x11C1);
    FIELD(int8_t, steering, 0x11C2);
    FIELD(int32_t, tractionHoldsWheels, 0x11C8); // 1: also takes spin off the wheels
    FIELD(int32_t, plainGrip, 0xF98); // the wheels' base grip and nothing else
    FIELD(uint32_t, tyreSimulation, 0xFD8); // 0: heat, pressure and wear have no effect
    uint32_t wheelIndex(Wheel w) const { return (w.at - at - 0x11D0) / 0x3C0; }
    Wheel wheel(uint32_t i) const { return Wheel{ { base, at + 0x11D0 + i * 0x3C0 } }; }
};

// The velocity of a point of the car, `arm` from its centre of mass (the game's 82675398)
inline Vector PointVelocity(Car car, Vector arm) { return Cross(car.angularVelocity, arm) + car.velocity; }

// The physics settings the game loads (a block at 82A1C8E8)
struct Settings : Object
{
    explicit Settings(uint8_t* b) : Object{ b, 0x82A1C8E8 } {}
    FIELD(float, temperatureEffect, 0x8);
    FIELD(float, pressureEffect, 0xC);
    FIELD(float, wearEffect, 0x10);
    FIELD(float, camberEffect, 0x14);
    FIELD(float, stabilitySpeed, 0x28);        // mph
    FIELD(float, tractionFastSpeed, 0x2C);     // mph
    FIELD(float, tractionWidth, 0x30);         // slip over which the throttle goes from none cut to all
    // how far traction control's limit comes down as the driven wheels slide sideways, a drivetrain
    float tractionSideways(uint32_t driven, bool preset) const
    {
        static constexpr uint32_t kAt[3] = { 0x70, 0x6C, 0x74 };
        return driven < 3 ? lift::Load<float>(base, at + kAt[driven] + (preset ? 0xC : 0)) : 1.0f;
    }
    float brakePedal(int i) const { return lift::Load<float>(base, at + 0x2B8 + i * 4); } // the pedal's response: x and y of four points
    float brakeResponse(int i) const { return lift::Load<float>(base, at + 0x2C8 + i * 4); }
    FIELD(float, absReapplyPreset, 0x84);
    FIELD(float, absAlwaysUnderPedal, 0x88);
    FIELD(float, absReapply, 0x8C);
    FIELD(float, absSlipFront, 0x90);
    FIELD(float, absSlipFrontTurned, 0x94);
    FIELD(float, absSlipRear, 0x98);
    FIELD(float, absSlipRearTurned, 0x9C);
    // camber the slip angle adds as the tyre leans: from none at the first angle to camberGainMost at the second
    FIELD(float, camberGainTo, 0xE8);
    FIELD(float, camberGainFrom, 0xEC);
    FIELD(float, camberGainMost, 0xF0); // degrees
    FIELD(float, camberBias, 0xF4);     // degrees
};

constexpr float kDegrees = 0.0174532924f;
constexpr float kGravity = 9.80665016f;
constexpr float kMphSquared = 0.199844748f; // (m/s)^2 in an mph^2
} // namespace physics
