// The slipstream (the game's 82673680, once a frame before the cars are stepped): what each car's place behind or ahead of
// the others leaves of its drag and downforce.
#include "physics/forces.h"

#include "ppc_recomp_shared.h"

namespace physics
{
struct Draft
{
    Car car;
    Vector way; // the unit vector it moves along
    float speed;
    float following = 0.0f; // in another car's wake, 0-1: the most of all cars ahead
    float strength = 0.0f;  // of that wake: the downforce and drag of the car that makes it, weighted
    float leading = 0.0f;   // with another car in its own wake
};

namespace draft_apply
{
PHYSICS_BRANCHES
// strong: 0-1, between the settings' two sets of factors for a car behind
static void Set(Car car, float leading, float following, float strong)
{
    const Settings settings(car.base);
    car.draftLeading = leading;
    car.draftFollowing = following;
    const auto left = [&](float weak, float full, float ahead)
    {
        const float behind = MulAdd(full - weak, strong, weak);
        return MulAdd(ahead - 1.0f, leading, 1.0f) * MulAdd(behind - 1.0f, following, 1.0f);
    };
    car.draftFrontDrag = left(settings.DraftFollowingFrontDragScale0, settings.DraftFollowingFrontDragScale1, settings.DraftLeadingFrontDragScale);
    car.draftBodyDrag = left(settings.DraftFollowingBodyDragScale0, settings.DraftFollowingBodyDragScale1, settings.DraftLeadingBodyDragScale);
    car.draftRearDrag = left(settings.DraftFollowingRearDragScale0, settings.DraftFollowingRearDragScale1, settings.DraftLeadingRearDragScale);
    car.draftFrontDownforce = left(settings.DraftFollowingFrontDownforceScale0, settings.DraftFollowingFrontDownforceScale1, settings.DraftLeadingFrontDownforceScale);
    car.draftRearDownforce = left(settings.DraftFollowingRearDownforceScale0, settings.DraftFollowingRearDownforceScale1, settings.DraftLeadingRearDownforceScale);
}
PHYSICS_MODEL(826616E8, None, 0x0)
{
    Set(Arg<Car>(base, ctx.r3), float(ctx.f1.f64), float(ctx.f2.f64), float(ctx.f3.f64));
}
} // namespace draft_apply

namespace drafting
{
PHYSICS_BRANCHES
// (a virtual of ICarDynamics; 2: the car isn't simulated here, it seems)
static bool Away(Car car)
{
    PPCContext& ctx = *t_context;
    uint8_t* const base = car.base;
    ctx.r3.u64 = car.at + 0x4E0;
    PPC_CALL_INDIRECT_FUNC(lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, car.at + 0x4E0) + 28));
    ctx.fpscr.disableFlushMode();
    return ctx.r3.u32 == 2;
}

// The wake is a box behind the car, longer the faster it goes, that fades out to its end and its sides
static void Pair(Draft& ahead, Draft& behind)
{
    const Settings settings(ahead.car.base);
    IF (!(ahead.speed > settings.DraftSpeed0))
        return;
    IF (Away(ahead.car) || Away(behind.car))
        return;
    const float fast = Ramp(ahead.speed, settings.DraftSpeed0, 0.0f, settings.DraftSpeed1, 1.0f);
    const auto at = [&](float slow, float quick) { return MulAdd(quick - slow, fast, slow); };
    const float width = ahead.car.width;
    const float length = at(settings.DraftEndZFadeBox0, settings.DraftEndZFadeBox1), narrow = at(settings.DraftStartZBox0, settings.DraftStartZBox1);
    float side = at(settings.DraftEndXFadeCarWidthScale0, settings.DraftEndXFadeCarWidthScale1) * width;
    float full = at(settings.DraftStartXFadeCarWidthScale0, settings.DraftStartXFadeCarWidthScale1) * width;

    const Vector apart = ahead.car.position - behind.car.position;
    const float along = Dot(apart, ahead.way), squared = Dot(apart, apart);
    const float off = SubMul(squared, along, along), aside = Pick(-off, 0.0f, off); // from the line it drives, squared
    IF (squared > (side + length) * (side + length))
        return;
    IF (along <= 0.0f || along >= length || aside >= side * side)
        return;
    const float fadeFrom = at(settings.DraftStartZFade0, settings.DraftStartZFade1);
    const float byDistance = Ramp(along, fadeFrom, 1.0f, length, 0.0f);
    IF (along < narrow)
    {
        const float share = along / narrow;
        full = share * full;
        side = share * side;
    }
    const float draft = Ramp(Sqrt(aside), full, 1.0f, side, 0.0f) * byDistance;
    IF (draft > ahead.leading)
        ahead.leading = draft;
    IF (draft > behind.following)
    {
        behind.following = draft;
        behind.strength = std::fabs(ahead.car.downforceNow * settings.DraftFollowingFormulaDownforceWeight)
                        + std::fabs(ahead.car.dragNow * settings.DraftFollowingFormulaDragWeight);
    }
}

// The world's cars: an array of pointers from +0x20 to +0x24
static void Update(uint8_t* base, uint32_t world)
{
    const StackFrame frame(base, 12464);
    const uint32_t first = lift::Load<uint32_t>(base, world + 0x20), end = lift::Load<uint32_t>(base, world + 0x24);
    const uint32_t count = first != 0 ? (end - first) / 4 : 0;
    IF (count == 0)
        return;
    std::vector<Draft> drafts;
    for (uint32_t i = 0; i < count; i++)
    {
        const Car car{ { base, lift::Load<uint32_t>(base, first + i * 4) } };
        const Vector way = Normalize(car.velocity);
        drafts.push_back({ car, way, Dot(way, car.velocity) });
    }
    for (uint32_t i = 0; i + 1 < count; i++)
        for (uint32_t j = i + 1; j < count; j++)
        {
            Pair(drafts[i], drafts[j]);
            Pair(drafts[j], drafts[i]);
        }
    const Settings settings(base);
    constexpr float kKgf = 10.197163f;
    for (const Draft& d : drafts)
        draft_apply::Set(d.car, d.leading, d.following,
                         Ramp(d.strength * kKgf, settings.DraftFollowingFormulaResult0, 0.0f, settings.DraftFollowingFormulaResult1, 1.0f));
}
PHYSICS_MODEL(82673680, None, 0x0)
{
    Update(base, ctx.r3.u32);
}
} // namespace drafting
void Slipstream(uint8_t* base, uint32_t world) { drafting::Update(base, world); }
} // namespace physics

PHYSICS_REPLACE(826616E8, physics::draft_apply)
PHYSICS_REPLACE(82673680, physics::drafting)
