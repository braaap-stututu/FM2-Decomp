// Two bodies hitting each other, and what that does to them (the game's 826724A0 -> 82671C48, 82671420, 82670300). Where
// they touch is found by the game's own 826705E8.
#include "physics/impact.h"
#include "physics/events.h"
#include "physics/settings.h"

#include "ppc_recomp_shared.h"

PPC_FUNC(sub_825750A0); // whether two boxes overlap
PPC_FUNC(sub_826705E8); // where two bodies' shapes touch

namespace physics
{
static Vector operator-(Vector v) { return { v.v ^ lift::vmx::FromW(0x80000000, 0x80000000, 0x80000000, 0x80000000) }; }

// Calls one of a body's own functions (a virtual): cars, walls and cones each react in their own way
struct Virtual
{
    enum : uint32_t { IsScenery = 0x0, Touched = 0x4, TellsWorld = 0x8, Move = 0x14, ScaleTorque = 0x18, Hit = 0x2C };
};
static uint32_t Call(Body body, uint32_t which)
{
    PPCContext& ctx = *t_context;
    uint8_t* const base = body.base;
    ctx.r3.u64 = body.at;
    PPC_CALL_INDIRECT_FUNC(lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, body.at) + which));
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u32;
}
static Vector VelocityAt(Body body, Vector arm) { return Cross(body.angularVelocity, arm) + body.velocity; }

// ---- how hard they push each other --------------------------------------------------------------------------------
namespace impulse
{
PHYSICS_BRANCHES
struct Result : Object
{
    VECTOR(impulse, 0x0); // on a; on b the opposite
    VECTOR(torqueA, 0x10);
    VECTOR(torqueB, 0x20);
};
constexpr float kFriction = 0.5f; // of the push, against the sliding

static bool Find(Body a, Body b, Touch touch, Result out)
{
    const StackFrame frame(a.base, 432);
    const Vector normal = touch.normal, armA = touch.armA, armB = touch.armB;
    const Vector apart = VelocityAt(a, armA) - VelocityAt(b, armB);
    const float closing = Dot(apart, normal); // below 0: they come together
    IF (closing > 0.0f)
    {
        for (uint32_t row = 0; row < 48; row += 16)
            for (int i = 2; i >= 0; i--)
                lift::Store<float>(out.base, out.at + row + i * 4, 0.0f);
        return false;
    }

    // the push along the normal that sends them apart at `bounce` of that speed: the lighter and the easier to turn, the
    // less it takes. A fixed body counts as endlessly heavy
    float perMassA = 0.0f, perMassB = 0.0f;
    Axes turnA = {}, turnB = {};
    IF (a.fixed == 0)
    {
        perMassA = a.perMass;
        turnA = Axes::At(a.base, a.at + Body::kWorldInverseInertia);
    }
    IF (b.fixed == 0)
    {
        perMassB = b.perMass;
        turnB = Axes::At(b.base, b.at + Body::kWorldInverseInertia);
    }
    // (what the game leaves on the stack here ends up in an unused lane of the bodies' rotation: take_push's Transform)
    lift::Store<float>(b.base, frame.at + 224 + 44, turnB.row[2][3]);
    const Vector spinA = Cross(Turn(Cross(armA, normal), turnA), armA), spinB = Cross(Turn(Cross(armB, normal), turnB), armB);
    const float eases = ((Dot(normal, spinB) + Dot(normal, spinA)) + perMassB) + perMassA;
    const float push = -((touch.bounce + 1.0f) * closing) / eases, along = Pick(-push, 0.0f, push);
    out.impulse = normal * along;

    // friction, against the way they slide over each other: by the push, held to the heavier body times 3.13 m/s once it is
    // over the lighter one's
    const float heavier = Pick(a.mass - b.mass, a.mass, b.mass), lighter = Pick(a.mass - b.mass, b.mass, a.mass);
    const double most = lift::Load<float>(a.base, 0x829B6914);
    const float rubbing = -(double(lighter) * most - double(along)) >= 0.0 ? float(double(heavier) * most) : along;
    const Vector sliding = apart - normal * closing;
    Vector drag;
    IF (Dot(sliding, sliding) > 25.0f) // m/s, squared
        drag = -(Normalize(sliding) * (rubbing * kFriction));
    else
        drag = -(sliding * 0.2f * (rubbing * kFriction)); // easing in up to 5 m/s
    out.impulse = out.impulse + drag;
    out.torqueA = Cross(armA, out.impulse);
    out.torqueB = Cross(out.impulse, armB);
    return true;
}
PHYSICS_MODEL(82671420, Int, 0x0)
{
    ctx.r3.u64 = Find(Arg<Body>(base, ctx.r3), Arg<Body>(base, ctx.r4), Arg<Touch>(base, ctx.r5), Arg<Result>(base, ctx.r6));
}
} // namespace impulse

// ---- what it does to one of them ----------------------------------------------------------------------------------
namespace take_push
{
PHYSICS_BRANCHES
// asIs: leave alone what isn't simulated here (in an online race, other players' cars)
static void Take(Body body, Push push, bool asIs, float damageScale)
{
    const StackFrame frame(body.base, 160);
    IF (asIs && body.simulated == 2)
        return;
    lift::VSet(t_context->v1.u8, push.move.v);
    Call(body, Virtual::Move);
    IF (asIs && body.simulated != 0)
        return;
    body.velocity = MulAdd(push.impulse, body.perMass, body.velocity);
    body.angularMomentum = body.angularMomentum + push.torque;
    body.angularVelocity = Transform(body.angularMomentum, Matrix{ { body.base, body.at + Body::kWorldInverseInertia } });
    t_context->r4.u64 = push.at;
    t_context->f1.f64 = damageScale;
    Call(body, Virtual::Hit); // (its damage)
}
PHYSICS_MODEL(82670300, None, 0x0)
{
    Take(Arg<Body>(base, ctx.r3), Arg<Push>(base, ctx.r4), ctx.r6.u8 != 0, float(ctx.f1.f64));
}
} // namespace take_push

namespace torque_scale
{
PHYSICS_BRANCHES
// The settings let a hit turn a car less than it should, each way
static void Scale(Body car, Out torque)
{
    const uint32_t settings = Settings(car.base).at;
    static constexpr uint32_t kPitchYawRoll[3] = { 0xA8, 0xA4, 0xAC }; // CarObjObjCollTorqueScale*, about right, up, forward
    for (uint32_t i = 0; i < 3; i++)
    {
        const Vector axis{ lift::LoadV(car.base, car.at + Body::kOrientation + i * 16) };
        const float scale = lift::Load<float>(car.base, settings + kPitchYawRoll[i]);
        torque.all = torque.all + axis * ((scale - 1.0f) * Dot(torque.all, axis));
    }
}
PHYSICS_MODEL(8265FF68, None, 0x0)
{
    Scale(Arg<Body>(base, ctx.r3), Arg<Out>(base, ctx.r4));
}
} // namespace torque_scale

// ---- both, and the news of it -------------------------------------------------------------------------------------
namespace resolve
{
PHYSICS_BRANCHES
struct Frame : StackFrame
{
    explicit Frame(uint8_t* base) : StackFrame(base, 496) {}
    PART(impulse::Result, result, 96);
    PART(Push, a, 144);
    PART(Push, b, 208);
    static constexpr uint32_t kEvent = 272;
};
// A vector of the world along a body's own axes (its fourth lane: what the stack held)
static Vector Own(Body body, Vector v)
{
    const Axes axes = Axes::At(body.base, body.at + Body::kOrientation);
    const auto along = [&](int r) { return MulAdd(axes.row[r][0], v[0], MulAdd(axes.row[r][2], v[2], axes.row[r][1] * v[1])); };
    return Point(along(0), along(1), along(2), lift::Load<float>(body.base, t_context->r1.u32 - 4));
}

static void Both(Body a, Body b, Touch touch)
{
    const Frame frame(a.base);
    const Settings settings(a.base);
    impulse::Find(a, b, touch, frame.result);
    const auto take = [&](Body body, Push push, Vector impulse, Vector torque, Vector arm, float move)
    {
        push.impulse = impulse;
        push.torque = torque;
        push.move = touch.normal * move;
        t_context->r4.u64 = push.at + 0x10;
        Call(body, Virtual::ScaleTorque);
        push.place = Own(body, arm);
        if (body.fixed == 0)
            take_push::Take(body, push, true, settings.CarObjDamageScale);
    };
    // each moves out of the other, the lighter one further
    const float shareA = b.fixed != 0 ? 1.0f : b.mass / (a.mass + b.mass), shareB = a.fixed != 0 ? 1.0f : a.mass / (b.mass + a.mass);
    take(a, frame.a, frame.result.impulse, frame.result.torqueA, touch.armA, touch.depth * shareA);
    take(b, frame.b, -frame.result.impulse, frame.result.torqueB, touch.armB, -(touch.depth * shareB));

    const uint32_t world = a.world != 0 ? a.world : b.world;
    IF (world == 0 || uint8_t(Call(a, Virtual::TellsWorld)) == 0 || uint8_t(Call(b, Virtual::TellsWorld)) == 0)
        return;
    const uint32_t event = frame.at + Frame::kEvent;
    const auto surface = [](Body body) { return SurfaceTable{ { body.base, body.world } }[body.surface].at; };
    const auto vector = [&](uint32_t at, Vector v) { lift::StoreV(a.base, event + at, v.v); };
    for (const auto& [at, word] : { std::pair{ 0x8, a.at }, { 0xC, b.at }, { 0x10, surface(a) }, { 0x14, surface(b) }, { 0x18, 0u } })
        lift::Store<uint32_t>(a.base, event + at, word);
    vector(0x20, touch.normal);
    vector(0x30, a.position + touch.armA);
    vector(0x40, frame.a.place);
    vector(0x50, frame.b.place);
    vector(0x60, frame.result.impulse);
    vector(0x70, frame.a.move);
    vector(0x80, frame.b.move);
    TellCollision(a.base, world, event);
}
PHYSICS_MODEL(82671C48, None, 0x0)
{
    Both(Arg<Body>(base, ctx.r3), Arg<Body>(base, ctx.r4), Arg<Touch>(base, ctx.r5));
}
} // namespace resolve

// ---- whether they touch at all ------------------------------------------------------------------------------------
namespace collide
{
PHYSICS_BRANCHES
// A body's box in the world, as 825750A0 wants it: its centre, its axes, half its size
static void Box(Body body, uint32_t to)
{
    const auto put = [&](uint32_t at, Vector v) { lift::StoreV(body.base, to + at, v.v); };
    put(0x0, Transform(body.boxCentre, Matrix{ { body.base, body.at + Body::kOrientation } }) + body.position);
    put(0x10, body.right);
    put(0x20, body.up);
    put(0x30, body.forward);
    put(0x40, body.boxHalf);
}
static bool Pair(Body a, Body b, float dt)
{
    const StackFrame frame(a.base, 176);
    IF (Call(a, Virtual::IsScenery) != 0 && Call(b, Virtual::IsScenery) != 0)
        return false;
    IF (a.at == b.at || a.simulated == 2 || b.simulated == 2)
        return false;
    const Vector between = b.position - a.position;
    const float reach = a.radius + b.radius;
    IF (!(Dot(between, between) <= reach * reach))
        return false;
    {
        const StackFrame boxes(a.base, 256);
        Box(a, boxes.at + 160);
        Box(b, boxes.at + 80);
        t_context->r4.u64 = boxes.at + 80;
        CallGame(sub_825750A0, a.base, boxes.at + 160);
        IF (t_context->r3.u32 == 0)
            return false;
    }
    const Touch touch{ { a.base, frame.at + 80 } };
    t_context->r4.u64 = b.at;
    t_context->r6.u64 = touch.at;
    CallGame(sub_826705E8, a.base, a.at, dt);
    IF (t_context->r3.u32 == 0)
        return false;
    Call(a, Virtual::Touched);
    Call(b, Virtual::Touched);
    resolve::Both(a, b, touch);
    return true;
}
PHYSICS_MODEL(826724A0, Int, 0x0)
{
    ctx.r3.u64 = Pair(Arg<Body>(base, ctx.r3), Arg<Body>(base, ctx.r4), float(ctx.f1.f64));
}
} // namespace collide
} // namespace physics

PHYSICS_REPLACE(82671420, physics::impulse)
PHYSICS_REPLACE(82670300, physics::take_push)
PHYSICS_REPLACE(8265FF68, physics::torque_scale)
PHYSICS_REPLACE(82671C48, physics::resolve)
PHYSICS_REPLACE(826724A0, physics::collide)
