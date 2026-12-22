// The air's force and torque (the game's 8265EDB8): the body and two wings (the front bumper, the rear wing), each with
// drag against its speed squared and downforce that depends on the way the car points into its own wind.
#include "physics/forces.h"

namespace physics
{
namespace aero
{
PHYSICS_BRANCHES
static float Sign(float v) { return v <= 0.0f ? -1.0f : 1.0f; }

void Force(Car car, Out forceOut, Out torqueOut)
{
    const StackFrame frame(car.base, 368);
    const Settings settings(car.base);
    const Vector right = car.right, up = car.up, forward = car.forward, velocity = car.velocity;
    const float straight = Dot(Normalize(velocity), forward); // the cosine to the way it moves

    // As the springs come to carry a set share of the car's weight, less of the downforce goes through the body; the
    // rest goes onto the tyres directly, below
    float throughBody = 1.0f;
    IF (car.limitsSpringLoad != 0)
    {
        float springs = 0.0f;
        for (uint32_t i = 0; i < 4; i++)
            springs = car.wheel(i).springForce + springs;
        throughBody = Ramp(springs, car.springLoadFrom * car.mass * kGravity, 1.0f, car.springLoadTo * car.mass * kGravity, 0.0f);
    }
    const Matrix axes{ { car.base, car.at + Car::kOrientation } };
    const Vector frontArm = Transform(car.frontAero.arm, axes), rearArm = Transform(car.rearAero.arm, axes);

    // the body's drag, each way on its own; the sideways part acts at both axles
    const float bodyScale = car.bodyAeroHealth * car.bodyAeroScale;
    const float frontScale = car.frontDownforceHealth * car.frontDownforceScale;
    const float rearScale = car.rearDownforceHealth * car.rearDownforceScale;
    const float ahead = Dot(velocity, forward), side = Dot(velocity, right), rise = Dot(velocity, up);
    const float aheadSign = Sign(ahead), sideSign = Sign(side), riseSign = Sign(rise);
    const float speedFactor = Ramp(std::fabs(ahead), settings.HighSpeedDragSpeed0MetersSec, settings.HighSpeedDragScale0, settings.HighSpeedDragSpeed1MetersSec, settings.HighSpeedDragScale1);
    const Vector dragAhead = forward * (-(speedFactor * car.bodyDrag) * ahead * ahead * aheadSign * bodyScale);
    const float sideways = side * side * sideSign * bodyScale;
    const Vector dragFront = right * (-car.bodyDragSideFront * sideways), dragRear = right * (-car.bodyDragSideRear * sideways);
    const Vector dragRise = up * (-car.bodyDragVertical * rise * rise * riseSign * bodyScale);
    Vector drag = (dragAhead + (dragFront + dragRear)) + dragRise;

    // downforce: from none with the car this far askew to all of it straight ahead
    const auto pointing = [&](float zeroAt) { return Ramp(straight, zeroAt, 0.0f, 1.0f, 1.0f); };
    const float body = ahead * ahead * pointing(car.bodyZeroDownforce);
    const float bodyFront = -car.bodyDownforceFront * body * frontScale, bodyRear = -car.bodyDownforceRear * body * rearScale;

    // the wings
    float wingFront = 0.0f, wingRear = 0.0f;
    Vector atFront = dragFront, atRear = dragRear;
    const auto wing = [&](AeroPart part, float health, float scale, Vector& at)
    {
        const Vector along = forward * (-part.drag * health * ahead * ahead * aheadSign);
        const Vector across = right * (-part.dragSide * health * side * side * sideSign);
        at = (at + along) + across;
        drag = drag + (along + across);
        return -part.downforce * ahead * ahead * pointing(part.zeroDownforce) * scale;
    };
    IF (car.frontWingGone == 0)
        wingFront = wing(car.frontAero, car.frontWingHealth, frontScale, atFront);
    IF (car.rearWingGone == 0)
        wingRear = wing(car.rearAero, car.rearWingHealth, rearScale, atRear);

    // a wing's downforce acts further out than its axle, by its own lever
    atFront = MulAdd(up, bodyFront * throughBody, atFront);
    atRear = MulAdd(up, bodyRear * throughBody, atRear);
    const Vector upFront = up * (wingFront * throughBody), upRear = up * (wingRear * throughBody);

    // the downforce the body didn't take, onto the tyres; a wing's is shared out by its lever. The game counts the rear
    // wing's here where the body's rear downforce belongs
    const float frontWeight = car.frontWeight, rearWeight = 1.0f - frontWeight;
    const float frontLever = car.frontAero.lever, rearLever = car.rearAero.lever;
    const float frontOfFront = MulAdd(1.0f - frontWeight, frontLever, frontWeight);
    const float rearOfRear = MulAdd(1.0f - rearWeight, rearLever, rearWeight);
    const float past = 1.0f - throughBody;
    const float front = SubMul(SubMul(-bodyFront, wingFront, frontOfFront), 1.0f - rearOfRear, wingRear);
    const float rear = SubMul(SubMul(-wingRear, 1.0f - frontOfFront, wingFront), wingRear, rearOfRear);
    for (uint32_t i = 0; i < 4; i++)
        car.wheel(i).aeroLoad = (i < 2 ? front : rear) * past * 0.5f;

    forceOut.all = ((((dragAhead + dragRise) + atFront) + atRear) + upFront) + upRear;
    torqueOut.all = MulAdd(Cross(frontArm, upFront), frontLever, Cross(frontArm, atFront))
                  + MulAdd(Cross(rearArm, upRear), rearLever, Cross(rearArm, atRear));

    // gusts
    const Vector wind = Transform(car.windForce, axes), windArm = Transform(car.windArm, axes);
    forceOut.add(wind);
    torqueOut.add(Cross(windArm, wind));

    car.downforceNow = -(((wingRear + wingFront) + bodyRear) + bodyFront);
    car.dragNow = Length(drag);
}
PHYSICS_MODEL(8265EDB8, None, 0x0)
{
    Force(Car{ { base, ctx.r3.u32 } }, Out{ { base, ctx.r4.u32 } }, Out{ { base, ctx.r5.u32 } });
}
} // namespace aero
} // namespace physics

PHYSICS_REPLACE(8265EDB8, physics::aero)
