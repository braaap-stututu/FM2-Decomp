// Where each wheel is and which way it stands, from how far it is up its travel and the steering (the game's 8265DC68).
#include "physics/forces.h"
#include "physics/rotation.h"

namespace physics::geometry
{
PHYSICS_BRANCHES
void Place(Car car, uint32_t index)
{
    const StackFrame frame(car.base, 416);
    const Wheel wheel = car.wheel(index);
    const auto at = [](Wheel w) { return Point(w.side, w.spring, w.placeForward); };
    const float outward = wheel.side < 0.0f ? -1.0f : 1.0f;
    Axes axes; // the axle, up, forward
    Vector hub;

    IF (wheel.armed == 1)
    {
        // the hub swings about the arm's inner end, and leans by the arm's slope
        const float rise = wheel.spring - wheel.armHeight;
        const float squared = MulSub(wheel.armLength, wheel.armLength, rise * rise);
        const float reach = Sqrt(Select(squared - 9.99999975e-05f, squared, 9.99999975e-05f)) * outward;
        hub = car.toWorld(Point((wheel.armSide + reach) - wheel.armOffset, wheel.spring, wheel.placeForward));
        const float slope = Clamp(rise / reach, -1.53938043f, 1.53938043f);
        float gain = wheel.camberDown;
        IF (rise > 0.0f)
            gain = wheel.camberUp;
        axes = Axes::At(car.orientation()) * About(car.forward, MulAdd(gain, slope, wheel.camber));
    }
    else
    {
        // a solid axle: it lies through both wheels
        static constexpr uint32_t kOther[4] = { 1, 0, 3, 2 };
        const Wheel other = car.wheel(kOther[wheel.index]);
        const Vector here = at(wheel), there = at(other);
        const Vector axle = Transform(Normalize(here - there) * outward, car.orientation()), forward = car.forward;
        axes = Axes{ { axle, Cross(forward, axle), forward } } * About(forward, float(wheel.camber));
        const Vector middle = car.toWorld((here + there) * 0.5f);
        const float width = std::fabs(wheel.side - other.side);
        hub = MulAdd(axle, width * outward * 0.5f, middle);
    }

    IF (wheel.steers == 0)
    {
        wheel.hub = hub;
        wheel.hubShown = hub;
        (axes * About(axes.row[1], float(wheel.toe))).store(car.base, wheel.at + Wheel::kAxes);
        for (uint32_t i = 0; i < 48; i += 8)
            lift::Store<uint64_t>(car.base, wheel.at + Wheel::kAxesShown + i, lift::Load<uint64_t>(car.base, wheel.at + Wheel::kAxes + i));
        return;
    }

    // a steered wheel turns about its pin, which leans and needn't go through the hub
    const float both = car.steerOffset + wheel.toe, most = car.steerWheelMost;
    const float angle = wheel.steer + both, shown = Clamp(wheel.steerShown + both, Lower(-most, most), Higher(-most, most));
    const Vector pin = Turn(wheel.pinAxis, axes), fromPin = hub - (Turn(wheel.pinPoint, axes) + hub);
    const auto turn = [&](float by, uint32_t axesTo)
    {
        const Axes turned = About(pin, by);
        (axes * turned).store(car.base, axesTo);
        return hub + (Turn(fromPin, turned) - fromPin);
    };
    wheel.hub = turn(angle, wheel.at + Wheel::kAxes);
    wheel.hubShown = turn(shown, wheel.at + Wheel::kAxesShown);
}
PHYSICS_MODEL(8265DC68, None, 0x0)
{
    Place(Car{ { base, ctx.r3.u32 } }, ctx.r4.u32);
}
} // namespace physics::geometry

PHYSICS_REPLACE(8265DC68, physics::geometry)
