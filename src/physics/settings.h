// The physics settings the game loads (its PhysicsSettings, a block at 82A1C8E8), under the names the game's own files give
// them: the loader (825B79A8) asks for each by name. In each section, 0 and 1 are the two ends of a line.
#pragma once

#include "physics/guest.h"

namespace physics
{
struct Settings : Object
{
    explicit Settings(uint8_t* b) : Object{ b, 0x82A1C8E8 } {}

    // PhysicsSettings: cars, tyres, brakes, assists, steering
    FIELD(float, TimeScale, 0x0);
    FIELD(float, SlowMotionTimeScale, 0x4);
    FIELD(float, TempAffectFrictionScale, 0x8);
    FIELD(float, PressureAffectFrictionScale, 0xC);
    FIELD(float, WearAffectFrictionScale, 0x10);
    FIELD(float, CamberAffectFrictionScale, 0x14);
    FIELD(float, SkidGraphicsFricCircleMin, 0x18);
    FIELD(float, SkidGraphicsFricCircleMax, 0x1C);
    FIELD(float, SkidAudioFricCircleMin, 0x20);
    FIELD(float, SkidAudioFricCircleMax, 0x24);
    FIELD(float, StabilityManageSpeed, 0x28);
    FIELD(float, TractionControlSpeed, 0x2C);
    FIELD(float, TCSFullEffectFricDiff, 0x30);
    FIELD(float, EngineRPMInfluenceAudioTurbine, 0x34);
    FIELD(float, ShiftReversePause, 0x38);
    FIELD(float, RacingLineFricDist0, 0x3C);
    FIELD(float, RacingLineFricDist1, 0x40);
    FIELD(float, RacingLineFricScale0, 0x44);
    FIELD(float, RacingLineFricScale1, 0x48);
    FIELD(float, CarGravityScale, 0x4C);
    FIELD(float, AirbornGravityScale, 0x50);
    FIELD(float, PerTireOffGroundGravityScale, 0x54);
    FIELD(float, StartingClutchOutRPMFrac0, 0x58);
    FIELD(float, StartingClutchOutRPMFrac1, 0x5C);
    FIELD(float, ACSGlobalClutchInTime, 0x60);
    FIELD(float, ACSGlobalClutchOutTime, 0x64);
    FIELD(float, ACSGlobalShiftTime, 0x68);
    FIELD(float, TCSFullSteerSlipScaleRWD, 0x6C);
    FIELD(float, TCSFullSteerSlipScaleFWD, 0x70);
    FIELD(float, TCSFullSteerSlipScaleAWD, 0x74);
    FIELD(float, TCSFullSteerSlipScaleRWDAI, 0x78);
    FIELD(float, TCSFullSteerSlipScaleFWDAI, 0x7C);
    FIELD(float, TCSFullSteerSlipScaleAWDAI, 0x80);
    FIELD(float, ABSDurationAI, 0x84);
    FIELD(float, NoABSBrakeTravel, 0x88);
    FIELD(float, NoABSDisableTime, 0x8C);
    FIELD(float, NoABSSlipDefFrontNoSteer, 0x90);
    FIELD(float, NoABSSlipDefFrontFullSteer, 0x94);
    FIELD(float, NoABSSlipDefRearNoSteer, 0x98);
    FIELD(float, NoABSSlipDefRearFullSteer, 0x9C);
    FIELD(float, FullThrottleShiftDownSafetyScale, 0xA0);
    FIELD(float, CarObjObjCollTorqueScaleYaw, 0xA4);
    FIELD(float, CarObjObjCollTorqueScalePitch, 0xA8);
    FIELD(float, CarObjObjCollTorqueScaleRoll, 0xAC);
    FIELD(float, CarObjWorldCollTorqueScaleYaw, 0xB0);
    FIELD(float, CarObjWorldCollTorqueScalePitch, 0xB4);
    FIELD(float, CarObjWorldCollTorqueScaleRoll, 0xB8);
    FIELD(float, NormRearSlipAngleToCountersteer, 0xBC);
    FIELD(float, SteerDefCountersteerRate, 0xC0);
    FIELD(float, SteerDefDynSteerFindPeakRate, 0xC4);
    FIELD(float, SteerFrictionClamp, 0xC8);
    FIELD(float, CockpitCamZOffset, 0xCC);
    FIELD(float, RevLimitEngineDamageAmount, 0xD0);
    FIELD(float, EngineDamageLevelStartSputter, 0xD4);
    FIELD(float, EngineDamageMaxSputtersPerSec, 0xD8);
    FIELD(float, FuelConsumptionScale, 0xDC);
    FIELD(float, CarCollSphereMinDistAboveGround, 0xE0);
    FIELD(float, CarObjDamageScale, 0xE4);
    FIELD(float, FricCamberOffsetFric0, 0xE8);
    FIELD(float, FricCamberOffsetFric1, 0xEC);
    FIELD(float, FricCamberOffsetCamber1, 0xF0);
    FIELD(float, CamberOffsetHackForTempCalcs, 0xF4);
    FIELD(float, ABSOffBrakingFrictionScale, 0xF8);
    FIELD(float, ClutchWearSpeed, 0xFC);
    FIELD(float, RotorTempHeat, 0x100);
    FIELD(float, RotorTempCoolAlways, 0x104);
    FIELD(float, RotorTempCoolWithVel, 0x108);
    FIELD(float, HighSpeedDragSpeed0MetersSec, 0x10C);
    FIELD(float, HighSpeedDragSpeed1MetersSec, 0x110);
    FIELD(float, HighSpeedDragScale0, 0x114);
    FIELD(float, HighSpeedDragScale1, 0x118);
    FIELD(uint32_t, CarPhysicsUpdateHz, 0x11C);
    FIELD(uint8_t, UseVertexNormals, 0x120);

    // Drafting: the slipstream behind and in front of another car
    FIELD(float, DraftSpeed0, 0x124);
    FIELD(float, DraftStartZFade0, 0x128);
    FIELD(float, DraftStartZBox0, 0x12C);
    FIELD(float, DraftEndZFadeBox0, 0x130);
    FIELD(float, DraftStartXFadeCarWidthScale0, 0x134);
    FIELD(float, DraftEndXFadeCarWidthScale0, 0x138);
    FIELD(float, DraftSpeed1, 0x13C);
    FIELD(float, DraftStartZFade1, 0x140);
    FIELD(float, DraftStartZBox1, 0x144);
    FIELD(float, DraftEndZFadeBox1, 0x148);
    FIELD(float, DraftStartXFadeCarWidthScale1, 0x14C);
    FIELD(float, DraftEndXFadeCarWidthScale1, 0x150);
    FIELD(float, DraftFollowingFormulaDownforceWeight, 0x154);
    FIELD(float, DraftFollowingFormulaDragWeight, 0x158);
    FIELD(float, DraftFollowingFormulaResult0, 0x15C);
    FIELD(float, DraftFollowingFrontDragScale0, 0x160);
    FIELD(float, DraftFollowingBodyDragScale0, 0x164);
    FIELD(float, DraftFollowingRearDragScale0, 0x168);
    FIELD(float, DraftFollowingFrontDownforceScale0, 0x16C);
    FIELD(float, DraftFollowingRearDownforceScale0, 0x170);
    FIELD(float, DraftFollowingFormulaResult1, 0x174);
    FIELD(float, DraftFollowingFrontDragScale1, 0x178);
    FIELD(float, DraftFollowingBodyDragScale1, 0x17C);
    FIELD(float, DraftFollowingRearDragScale1, 0x180);
    FIELD(float, DraftFollowingFrontDownforceScale1, 0x184);
    FIELD(float, DraftFollowingRearDownforceScale1, 0x188);
    FIELD(float, DraftLeadingFrontDragScale, 0x18C);
    FIELD(float, DraftLeadingBodyDragScale, 0x190);
    FIELD(float, DraftLeadingRearDragScale, 0x194);
    FIELD(float, DraftLeadingFrontDownforceScale, 0x198);
    FIELD(float, DraftLeadingRearDownforceScale, 0x19C);

    // CarTuning: the range of each tuning slider
    FIELD(float, TuneFinalDriveRatioMin, 0x1A0);
    FIELD(float, TuneFinalDriveRatioMax, 0x1A4);
    FIELD(float, TuneGearRatioMin, 0x1A8);
    FIELD(float, TuneGearRatioMax, 0x1AC);
    FIELD(float, TuneHandbrakePressureMin, 0x1B0);
    FIELD(float, TuneHandbrakePressureMax, 0x1B4);
    FIELD(float, TuneABSReleasePointMin, 0x1B8);
    FIELD(float, TuneABSReleasePointMax, 0x1BC);
    FIELD(float, TuneABSDurationMin, 0x1C0);
    FIELD(float, TuneABSDurationMax, 0x1C4);
    FIELD(float, TuneDiffTorqueSplitMin, 0x1C8);
    FIELD(float, TuneDiffTorqueSplitMax, 0x1CC);
    FIELD(float, TuneSTMScaleMin, 0x1D0);
    FIELD(float, TuneSTMScaleMax, 0x1D4);
    FIELD(float, TuneTCSSlipDefMin, 0x1D8);
    FIELD(float, TuneTCSSlipDefMax, 0x1DC);
    FIELD(float, TuneTirePressureMin, 0x1E0);
    FIELD(float, TuneTirePressureMax, 0x1E4);
    FIELD(float, TuneCamberMin, 0x1E8);
    FIELD(float, TuneCamberMax, 0x1EC);
    FIELD(float, TuneToeMin, 0x1F0);
    FIELD(float, TuneToeMax, 0x1F4);
    FIELD(float, TuneCasterMin, 0x1F8);
    FIELD(float, TuneCasterMax, 0x1FC);
    FIELD(float, TuneBrakePressureMin, 0x200);
    FIELD(float, TuneBrakePressureMax, 0x204);
    FIELD(float, TuneLSDTorqueMin, 0x208);
    FIELD(float, TuneLSDTorqueMax, 0x20C);
    FIELD(float, TuneLSDTorqueMaxDecel, 0x210);
    FIELD(float, TuneGasTankFillMin, 0x214);
    FIELD(float, TuneGasTankFillMax, 0x218);

    // WindInstability: gusts
    FIELD(uint8_t, WindIsOn, 0x21C);
    FIELD(float, WindSpeed0, 0x220);
    FIELD(float, WindSpeed1, 0x224);
    FIELD(float, WindFreq0, 0x228);
    FIELD(float, WindFreq1, 0x22C);
    FIELD(float, WindDuration0, 0x230);
    FIELD(float, WindDuration1, 0x234);
    FIELD(float, WindForceXMin1, 0x238);
    FIELD(float, WindForceXMax1, 0x23C);
    FIELD(float, WindForceYMin1, 0x240);
    FIELD(float, WindForceYMax1, 0x244);
    FIELD(float, WindForceZMin1, 0x248);
    FIELD(float, WindForceZMax1, 0x24C);
    FIELD(float, WindForceAppliedNormXMin, 0x250);
    FIELD(float, WindForceAppliedNormXMax, 0x254);
    FIELD(float, WindForceAppliedNormZMin, 0x258);
    FIELD(float, WindForceAppliedNormZMax, 0x25C);

    // SlidingInstability: tyres juddering as they slide
    FIELD(uint8_t, SlidingIsOn, 0x260);
    FIELD(float, SlidingFriction0, 0x264);
    FIELD(float, SlidingFriction1, 0x268);
    FIELD(float, SlidingDuration0, 0x26C);
    FIELD(float, SlidingDuration1, 0x270);
    FIELD(float, SlidingDurationRandScale, 0x274);
    FIELD(float, SlidingScale1, 0x278);

    // SteeringWheelFilter: steering with a racing wheel, the older way (off)
    FIELD(float, WheelFilterSpeed0, 0x27C);
    FIELD(float, WheelFilterSpeed1, 0x280);
    FIELD(float, WheelFilterControlScale0, 0x284);
    FIELD(float, WheelFilterControlScale1, 0x288);
    FIELD(float, WheelFilterCorrectSpeed0, 0x28C);
    FIELD(float, WheelFilterCorrectSpeed1, 0x290);
    FIELD(float, WheelFilterCorrectControlScale0, 0x294);
    FIELD(float, WheelFilterCorrectControlScale1, 0x298);

    // GimbalLock: help against rolling over
    FIELD(uint8_t, GimbalLockOn, 0x29C);
    FIELD(float, GimbalCosAngle0, 0x2A0);
    FIELD(float, GimbalCosAngle1, 0x2A4);
    FIELD(float, GimbalSpringK, 0x2A8);
    FIELD(float, GimbalSpringDCompress, 0x2AC);
    FIELD(float, GimbalSpringDRebound, 0x2B0);
    FIELD(float, GimbalAngImpulseElasticity, 0x2B4);

    // BrakeInputScale: the brake pedal's response: four points
    FIELD(float, BrakeInputScaleInput0, 0x2B8);
    FIELD(float, BrakeInputScaleInput1, 0x2BC);
    FIELD(float, BrakeInputScaleInput2, 0x2C0);
    FIELD(float, BrakeInputScaleInput3, 0x2C4);
    FIELD(float, BrakeInputScaleOutput0, 0x2C8);
    FIELD(float, BrakeInputScaleOutput1, 0x2CC);
    FIELD(float, BrakeInputScaleOutput2, 0x2D0);
    FIELD(float, BrakeInputScaleOutput3, 0x2D4);

    // ControllerDelays: how fast pedals may follow the pad, 0-255 a second
    FIELD(float, AccelDelaySpeed, 0x2D8);
    FIELD(float, BrakeDelaySpeed, 0x2DC);
    FIELD(float, HandBrakeDelaySpeed, 0x2E0);

    // Networking
    FIELD(float, PushBackModifier, 0x2E4);
    FIELD(float, ImpulseModifier, 0x2E8);
    FIELD(float, AngularModifier, 0x2EC);
    FIELD(float, RemotePushbackFrameScale, 0x2F0);
    FIELD(float, RemotePushbackLengthClamp, 0x2F4);

    // SteerTorque: a racing wheel's force feedback
    FIELD(uint8_t, SteerTorqueShouldSmooth, 0x2F8);
    FIELD(float, SteerTorqueSmoothSpringK, 0x2FC);
    FIELD(float, SteerTorqueClamp, 0x300);
    FIELD(float, TorqueSteerAccelGees0, 0x304);
    FIELD(float, TorqueSteerAccelGees1, 0x308);
    FIELD(float, TorqueSteerAccelGeesTorque0, 0x30C);
    FIELD(float, TorqueSteerAccelGeesTorque1, 0x310);
    FIELD(float, TorqueSteerTorqueClamp, 0x314);
    FIELD(float, TorqueSteerLagSpeedAccel, 0x318);
    FIELD(float, TorqueSteerLagSpeedDecel, 0x31C);
    FIELD(float, SteerTorquePeakNoiseNormSA0, 0x320);
    FIELD(float, SteerTorquePeakNoiseNormSA1, 0x324);
    FIELD(float, SteerTorquePeakNoiseNormSA2, 0x328);
    FIELD(float, SteerTorquePeakNoiseDuration0, 0x32C);
    FIELD(float, SteerTorquePeakNoiseDuration1, 0x330);
    FIELD(float, SteerTorquePeakNoiseDuration2, 0x334);
    FIELD(float, SteerTorquePeakNoiseSize0, 0x338);
    FIELD(float, SteerTorquePeakNoiseSize1, 0x33C);
    FIELD(float, SteerTorquePeakNoiseSize2, 0x340);
    FIELD(float, SteerTorquePeakNoiseMaxVel, 0x344);
    FIELD(float, SteerTorqueWheelPos0, 0x348);
    FIELD(float, SteerTorqueWheelPos1, 0x34C);
    FIELD(float, SteerTorqueWheelPosScale0, 0x350);
    FIELD(float, SteerTorqueWheelPosScale1, 0x354);
    FIELD(float, SteerTorqueWheelPosScaleRearSlip0, 0x358);
    FIELD(float, SteerTorqueWheelPosScaleRearSlip1, 0x35C);
    FIELD(float, SteerTorqueNormSlipVelClamp, 0x360);
    FIELD(float, SteerTorqueNormSlipAnglePredictTime, 0x364);
    FIELD(float, SteerTorqueSameDirDamping0, 0x368);
    FIELD(float, SteerTorqueSameDirDamping1, 0x36C);
    FIELD(float, SteerTorqueSameDirDampingSteerVel0, 0x370);
    FIELD(float, SteerTorqueSameDirDampingSteerVel1, 0x374);

    // WheelMapping: steering with a racing wheel
    FIELD(float, WheelMapSteerSpeed0, 0x378);
    FIELD(float, WheelMapSteerSpeed1, 0x37C);
    FIELD(float, WheelMapSteerScale0, 0x380);
    FIELD(float, WheelMapSteerScale1, 0x384);
    FIELD(float, WheelMapNormSteerInput1, 0x388);
    FIELD(float, WheelMapNormSteerOutput1, 0x38C);

    float brakeInput(int i) const { return lift::Load<float>(base, at + 0x2B8 + i * 4); } // BrakeInputScaleInput0-3
    float brakeOutput(int i) const { return lift::Load<float>(base, at + 0x2C8 + i * 4); }
    // how far traction control's limit comes down as the driven wheels slide sideways, a drivetrain
    float tractionSideways(uint32_t driven, bool ai) const
    {
        static constexpr uint32_t kAt[3] = { 0x70, 0x6C, 0x74 }; // TCSFullSteerSlipScaleFWD, RWD, AWD; the AI's 0xC on
        return driven < 3 ? lift::Load<float>(base, at + kAt[driven] + (ai ? 0xC : 0)) : 1.0f;
    }
};

// Numbers the game keeps as variables of its own, with no name in its files
struct Variables : Object
{
    explicit Variables(uint8_t* b) : Object{ b, 0x829B6700 } {}
    FIELD(float, clutchFullSlip, 0x0);   // 31.4 rad/s (300 rpm): a clutch slipping this fast passes all it can hold
    FIELD(float, clutchTakesHold, 0x4);  // 31.4 rad/s: slipping less than this, it stops slipping
    FIELD(float, slipLatelyUp, 0x28);    // 3 1/s: how fast Wheel::slipLately follows
    FIELD(float, slipLatelyDown, 0x2C);  // 4 1/s
    FIELD(uint8_t, wheelMapping, 0x30);  // 1: a racing wheel steers by WheelMapping, 0: by SteeringWheelFilter
};
} // namespace physics
