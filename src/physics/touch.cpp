// Where two bodies touch, and which way out is (the game's 826705E8, 825755C8, 82574EC0; 825750A0 for their boxes).
//
// Each body is a few flat faces. Every face of one is tried against every face of the other: two that cut each other
// give a place (the middle of the cut) and two ways out, along either normal. The best is the one that was reached last: the
// body can only have been inside for as long as it takes to get that deep at the speed they meet.
#include "physics/impact.h"

namespace physics
{
// ---- two boxes ----------------------------------------------------------------------------------------------------
namespace boxes
{
PHYSICS_BRANCHES
// If two boxes don't overlap, they are apart as seen along an axis of one of them or square to one of each: 15 ways to look
static bool Overlap(uint8_t* base, uint32_t a, uint32_t b)
{
    const auto vector = [&](uint32_t at) { return Vector{ lift::LoadV(base, at) }; };
    const Axes of = Axes::At(base, a + 0x10), to = Axes::At(base, b + 0x10);
    const Vector halfA = vector(a + 0x40), halfB = vector(b + 0x40), between = vector(b) - vector(a);
    float turned[3][3], size[3][3], t[3]; // each axis of a along each of b, and the way from a to b along a's
    for (int i = 0; i < 3; i++)
    {
        for (int j = 0; j < 3; j++)
            turned[i][j] = Dot(of.row[i], to.row[j]), size[i][j] = std::fabs(turned[i][j]);
        t[i] = MulAdd(of.row[i][0], between[0], MulAdd(of.row[i][2], between[2], of.row[i][1] * between[1]));
    }
    for (int i = 0; i < 3; i++) // a's own axes
        IF (std::fabs(t[i]) > MulAdd(halfB[2], size[i][2], MulAdd(halfB[0], size[i][0], halfB[1] * size[i][1])) + halfA[i])
            return false;
    for (int j = 0; j < 3; j++) // b's
    {
        const float along = MulAdd(turned[0][j], t[0], MulAdd(turned[2][j], t[2], turned[1][j] * t[1]));
        IF (std::fabs(along) > MulAdd(halfA[2], size[2][j], MulAdd(halfA[1], size[1][j], halfA[0] * size[0][j])) + halfB[j])
            return false;
    }
    for (int i = 0; i < 3; i++) // square to both
        for (int j = 0; j < 3; j++)
        {
            static constexpr int kOthers[3][2] = { { 1, 2 }, { 0, 2 }, { 0, 1 } };
            const int next = (i + 1) % 3, after = (i + 2) % 3, u = kOthers[i][0], v = kOthers[i][1], p = kOthers[j][0], q = kOthers[j][1];
            const float along = MulSub(turned[next][j], t[after], turned[after][j] * t[next]);
            const float reachA = MulAdd(halfA[v], size[u][j], halfA[u] * size[v][j]), reachB = MulAdd(halfB[p], size[i][q], halfB[q] * size[i][p]);
            IF (std::fabs(along) > reachB + reachA)
                return false;
        }
    return true;
}
PHYSICS_MODEL(825750A0, Int, 0x0)
{
    ctx.r3.u64 = Overlap(base, ctx.r3.u32, ctx.r4.u32);
}
} // namespace boxes
bool BoxesOverlap(uint8_t* base, uint32_t a, uint32_t b) { return boxes::Overlap(base, a, b); }

// ---- two faces ----------------------------------------------------------------------------------------------------
struct Face : Object
{
    FIELD(uint8_t, corners, 0x0);
    Vector corner(uint32_t i) const { return { lift::LoadV(base, lift::Load<uint32_t>(base, at + 4 + i * 4)) }; }
    VECTOR(normal, 0x30);
};
// A body's faces and points in the world
struct Shape : Object
{
    static constexpr uint32_t kSize = 0xC10;
    FIELD(uint32_t, faces, 0x0);
    FIELD(uint32_t, points, 0x4);
    Face face(uint32_t i) const { return Face{ { base, at + 0x10 + i * 0x40 } }; }
    Vector point(uint32_t i) const { return { lift::LoadV(base, at + 0x810 + i * 0x20) }; }
};
struct Cut : Object
{
    FIELD(float, depthA, 0x0); // m, how far a's face goes behind b's, and b's behind a's
    FIELD(float, depthB, 0x4);
    VECTOR(from, 0x10); // the ends of the line they share
    VECTOR(to, 0x20);
};
namespace in_face
{
PHYSICS_BRANCHES
static bool Has(Face face, Vector point) // a point in its plane
{
    const uint32_t corners = face.corners;
    if (corners == 0)
        return true;
    const Vector normal = face.normal;
    Vector last = face.corner(corners - 1);
    for (uint32_t i = 0; i < corners; i++)
    {
        const Vector corner = face.corner(i);
        IF (Dot(Cross(corner - last, point - corner), normal) < 0.0f)
            return false;
        last = corner;
    }
    return true;
}
PHYSICS_MODEL(82574EC0, Int, 0x0)
{
    ctx.r3.u64 = Has(Arg<Face>(base, ctx.r3), { lift::VGet(ctx.v1) });
}
} // namespace in_face

namespace cut_faces
{
PHYSICS_BRANCHES
// How far each corner of a face is in front of another face's plane
struct Sides
{
    float ahead[256];
    bool behind[256];
    uint32_t count;
    Sides(Face face, Face plane) : count(face.corners)
    {
        const Vector normal = plane.normal;
        const float level = Dot(normal, plane.corner(0));
        for (uint32_t i = 0; i < count; i++)
            ahead[i] = Dot(face.corner(i), normal) - level, behind[i] = !(ahead[i] > 0.0f);
    }
    bool split() const // on both sides of it
    {
        return std::count(behind, behind + count, true) != 0 && std::count(behind, behind + count, false) != 0;
    }
    float deepest() const
    {
        float least = 0.0f;
        for (uint32_t i = 0; i < count; i++)
            least = Pick(least - ahead[i], ahead[i], least);
        return -least;
    }
};
static bool Find(Face a, Face b, Cut cut)
{
    const Sides ofA(a, b);
    IF (!ofA.split())
        return false;
    const Sides ofB(b, a);
    IF (!ofB.split())
        return false;
    // where an edge of one goes through the other
    Vector ends[2] = {};
    uint32_t found = 0;
    const auto edges = [&](Face face, const Sides& sides, Face through)
    {
        for (uint32_t i = 0, last = sides.count - 1; i < sides.count && found < 2; last = i++)
        {
            const float across = sides.ahead[last] - sides.ahead[i];
            IF (sides.behind[last] == sides.behind[i] || std::fabs(across) < 0.0000001f)
                continue;
            const Vector from = face.corner(last);
            ends[found] = MulAdd(face.corner(i) - from, sides.ahead[last] / across, from);
            IF (in_face::Has(through, ends[found]))
                found++;
        }
    };
    edges(a, ofA, b);
    edges(b, ofB, a);
    IF (found == 0)
        return false;
    cut.depthA = ofA.deepest();
    cut.depthB = ofB.deepest();
    cut.from = ends[0];
    cut.to = ends[found == 2 ? 1 : 0];
    return true;
}
PHYSICS_MODEL(825755C8, Int, 0x0)
{
    ctx.r3.u64 = Find(Arg<Face>(base, ctx.r3), Arg<Face>(base, ctx.r4), Arg<Cut>(base, ctx.r5));
}
} // namespace cut_faces

// ---- two bodies ---------------------------------------------------------------------------------------------------
static Vector VelocityAt(Body body, Vector arm) { return Cross(body.angularVelocity, arm) + body.velocity; }
static Vector BoxCentre(Body body)
{
    return Transform(body.boxCentre, Matrix{ { body.base, body.at + Body::kOrientation } }) + body.position;
}
// Half of what a body's box measures along a direction
static float Reach(Body body, Vector way)
{
    const Vector half = body.boxHalf;
    return (std::fabs(half[1] * Dot(body.up, way)) + std::fabs(half[0] * Dot(body.right, way))) + std::fabs(half[2] * Dot(body.forward, way));
}
namespace box_overlap
{
PHYSICS_BRANCHES
// How far two boxes overlap along a direction (m)
static float Along(Body a, Body b, Vector way) { return (Reach(b, way) + Reach(a, way)) - Dot(BoxCentre(a) - BoxCentre(b), way); }
PHYSICS_MODEL(82670468, Float, 0x0)
{
    const StackFrame frame(base, 240);
    ctx.f1.f64 = Along(Arg<Body>(base, ctx.r3), Arg<Body>(base, ctx.r4), { lift::VGet(ctx.v1) });
}
} // namespace box_overlap

namespace find_touch
{
PHYSICS_BRANCHES
struct Frame : StackFrame
{
    explicit Frame(uint8_t* base) : StackFrame(base, 6736) {}
    PART(Cut, cut, 256);
    PART(Shape, b, 304);
    PART(Shape, a, 3392);
};
constexpr float kLeast = 0.001f; // m
constexpr float kPart = 1.001f;  // moved apart a little further than they overlap

static void LoadShape(Body body, Shape to) // (a virtual: a car's is its box with the corners cut off)
{
    PPCContext& ctx = *t_context;
    uint8_t* const base = body.base;
    ctx.r3.u64 = body.at;
    ctx.r4.u64 = to.at;
    PPC_CALL_INDIRECT_FUNC(lift::Load<uint32_t>(base, lift::Load<uint32_t>(base, body.at) + 0x28));
    ctx.fpscr.disableFlushMode();
}
static bool AllInside(Shape points, Shape faces)
{
    for (uint32_t i = 0; i < points.points; i++)
        for (uint32_t j = 0; j < faces.faces; j++)
            IF (!(Dot(points.point(i) - faces.face(j).corner(0), faces.face(j).normal) < 0.0f))
                return false;
    return true;
}

static bool Find(Body a, Body b, Touch touch, float dt)
{
    const Frame frame(a.base);
    dt = Pick(0.00001f - dt, 0.00001f, dt);
    touch.depth = 99999997952.0f;
    LoadShape(a, frame.a);
    LoadShape(b, frame.b);

    // no deeper than they can have got in a step or so at that speed (m/s), and the bounce every hit has
    const auto finish = [&](float depth, float most)
    {
        touch.bounce = 0.1f;
        const float lo = Pick(kLeast - most, most, kLeast), hi = Pick(kLeast - most, kLeast, most);
        touch.depth = AtLeast(AtMost(depth * kPart, hi), lo);
    };
    const auto atLeast = [](float speed, float least) { return Pick(least - speed, least, speed); };

    bool cut = false, bestFacing = false;
    float count = 0.0f, bestTime = -10000000.0f, bestSpeed = -10000000.0f;
    Vector sumA = {}, sumB = {};
    const uint32_t facesA = frame.a.faces, facesB = frame.b.faces;
    for (uint32_t i = 0; i < facesA; i++)
        for (uint32_t j = 0; j < facesB; j++)
        {
            const Face faceA = frame.a.face(i), faceB = frame.b.face(j);
            const float turned = Dot(faceA.normal, faceB.normal);
            IF (turned > 0.707f) // they look the same way
                continue;
            IF (!cut_faces::Find(faceA, faceB, frame.cut))
                continue;
            cut = true;
            const bool facing = turned < 0.001f;
            const Vector middle = (frame.cut.from + frame.cut.to) * 0.5f, armA = middle - a.position, armB = middle - b.position;
            const Vector meeting = VelocityAt(a, armA) - VelocityAt(b, armB);
            const auto tryWay = [&](float speed, float depth, Vector out)
            {
                IF (!(speed > 0.0001f))
                    return;
                float time = -(depth / (speed * dt)); // when it was reached, in steps
                IF (!facing)
                    time = time * 1.5f;
                IF (time < -2.0f)
                    return;
                IF (!(bestFacing == facing && time > bestTime) && (bestFacing || !facing))
                    return;
                touch.depth = depth;
                touch.armA = armA;
                touch.armB = armB;
                touch.normal = out;
                bestSpeed = speed;
                bestTime = time;
                bestFacing = bestFacing || turned < 0.05f;
            };
            const float towardsB = Dot(meeting, faceA.normal), towardsA = -Dot(meeting, faceB.normal);
            tryWay(towardsB, frame.cut.depthB, -faceA.normal);
            tryWay(towardsA, frame.cut.depthA, faceB.normal);
            count = count + 1.0f;
            sumA = sumA + armA;
            sumB = sumB + armB;
        }

    IF (cut)
    {
        // the place is the middle of all cuts
        touch.armA = sumA * (1.0f / count);
        touch.armB = sumB * (1.0f / count);
        IF (!(bestTime >= -2.0f))
        {
            // none of the ways out fits their speed: from one's middle to the other's
            const Vector way = Normalize(BoxCentre(a) - BoxCentre(b));
            touch.normal = way;
            const float overlap = box_overlap::Along(a, b, way);
            const float speed = -Dot(VelocityAt(a, touch.armA) - VelocityAt(b, touch.armB), way);
            finish(Pick(-overlap, 0.0f, overlap), atLeast(speed, 2.0f) * dt * 1.5f);
        }
        else IF (bestFacing)
            finish(touch.depth, atLeast(bestSpeed, 1.0f) * dt * kPart);
        else
            finish(box_overlap::Along(a, b, touch.normal), atLeast(bestSpeed, 2.0f) * dt * 1.5f);
        return true;
    }

    // no face cuts another: one body may be wholly inside the other. It goes back the way it came
    IF (!AllInside(frame.a, frame.b) && !AllInside(frame.b, frame.a))
        return false;
    const Vector meeting = a.velocity - b.velocity, way = -Normalize(meeting);
    const float reachA = Reach(a, way), reachB = Reach(b, way), speed = -Dot(meeting, way);
    const float overlap = (reachB + reachA) - Dot(BoxCentre(a) - BoxCentre(b), way);
    touch.normal = way;
    touch.armA = MulAdd(way, -reachA, Point(0.0f, -0.1f, 0.03f, 0.05f)); // (a little off, so that it turns them)
    touch.armB = way * reachB + Point(0.05f, -0.1f, 0.03f, 0.0f);
    finish(Pick(-overlap, 0.0f, overlap), atLeast(speed, 2.0f) * dt * 1.5f);
    return true;
}
PHYSICS_MODEL(826705E8, Int, 0x0)
{
    ctx.r3.u64 = Find(Arg<Body>(base, ctx.r3), Arg<Body>(base, ctx.r4), Arg<Touch>(base, ctx.r6), float(ctx.f1.f64));
}
} // namespace find_touch
bool FindTouch(Body a, Body b, Touch touch, float dt) { return find_touch::Find(a, b, touch, dt); }
} // namespace physics

PHYSICS_REPLACE(825750A0, physics::boxes)
PHYSICS_REPLACE(82574EC0, physics::in_face)
PHYSICS_REPLACE(825755C8, physics::cut_faces)
PHYSICS_REPLACE(82670468, physics::box_overlap)
PHYSICS_REPLACE(826705E8, physics::find_touch)
