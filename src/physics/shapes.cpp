// The shapes bodies collide with, as faces and points in the world (a virtual, called by touch.cpp): a box for most things
// (the game's 826700B0) and, for a car, a box with its four upright edges cut off (8265E130), so that it can slide off a
// corner.
#include "physics/car.h"
#include "physics/impact.h"

namespace physics
{
namespace box_shape
{
PHYSICS_BRANCHES
void Fill(Car body, Shape shape)
{
    shape.points = 8;
    shape.faces = 6;
    const Vector right = body.right * body.half[0], up = body.up * body.half[1], forward = body.forward * body.half[2];
    const Vector top = body.toWorld(body.middlePoint) + up, down = up * 2.0f;
    const Vector leftSide = top - right, rightSide = top + right;
    const Vector around[4] = { leftSide + forward, rightSide + forward, rightSide - forward, leftSide - forward };
    for (uint32_t i = 0; i < 4; i++)
    {
        shape.setPoint(i, around[i]);
        shape.setPoint(4 + i, around[i] - down);
    }
    static constexpr uint8_t kCorners[6][4] = { { 3, 2, 6, 7 }, { 2, 1, 5, 6 }, { 1, 0, 4, 5 }, { 0, 3, 7, 4 }, { 0, 1, 2, 3 }, { 7, 6, 5, 4 } };
    const Vector normals[6] = { -body.forward, body.right, body.forward, -body.right, body.up, -body.up };
    for (uint32_t i = 0; i < 6; i++)
    {
        const Face face = shape.face(i);
        face.corners = 4;
        for (uint32_t k = 0; k < 4; k++)
            face.setCorner(k, shape.pointAt(kCorners[i][k]));
        face.normal = normals[i];
    }
}
PHYSICS_MODEL(826700B0, None, 0x0)
{
    Fill(Arg<Car>(base, ctx.r3), Arg<Shape>(base, ctx.r4));
}
} // namespace box_shape

namespace car_shape
{
PHYSICS_BRANCHES
static void Fill(Car car, Shape shape)
{
    // The outline from above. What is left of each side between the cuts, m: the front's and the rear's width, and how far
    // apart the cuts end forward (front) and backward (rear), as if the sides had those lengths
    const float front = car.outline[0], sideFront = car.outline[1], rear = car.outline[2], sideRear = car.outline[3];
    const float width = car.half[0] * 2.0f, length = car.half[2] * 2.0f;
    IF (!(front < width && sideFront < length && rear < width && sideRear < length))
    {
        box_shape::Fill(car, shape); // nothing to cut
        return;
    }
    const float x = car.half[0], y = car.half[1], z = car.half[2];
    const float frontX = front * 0.5f, frontZ = sideFront * 0.5f, rearX = rear * 0.5f, rearZ = -(sideRear * 0.5f);
    const Vector top = car.middlePoint + Point(0.0f, y, 0.0f), down = Point(0.0f, y * 2.0f, 0.0f);
    // from the rear, round the right side
    const Vector outline[8] = {
        Point(rearX, 0.0f, -z), Point(x, 0.0f, rearZ), Point(x, 0.0f, frontZ), Point(frontX, 0.0f, z),
        Point(-frontX, 0.0f, z), Point(-x, 0.0f, frontZ), Point(-x, 0.0f, rearZ), Point(-rearX, 0.0f, -z),
    };
    Vector upper[8], lower[8];
    for (uint32_t i = 0; i < 8; i++)
        upper[i] = top + outline[i], lower[i] = upper[i] - down;
    // the cut on the right between two points; the left one is its mirror image
    const auto cut = [&](uint32_t from, uint32_t to) { return Normalize(Cross(upper[to] - upper[from], lower[to] - upper[to])); };
    const Vector rearCut = cut(0, 1), frontCut = cut(2, 3);
    const auto mirrored = [](Vector v) { return Point(-v[0], v[1], v[2]); };
    const Vector normals[10] = {
        rearCut, Point(1.0f, 0.0f, 0.0f), frontCut, Point(0.0f, 0.0f, 1.0f),
        mirrored(frontCut), Point(-1.0f, 0.0f, 0.0f), mirrored(rearCut), Point(0.0f, 0.0f, -1.0f),
        Point(0.0f, 1.0f, 0.0f), Point(0.0f, -1.0f, 0.0f),
    };
    shape.faces = 10;
    shape.points = 16;
    for (uint32_t i = 0; i < 8; i++)
    {
        shape.setPoint(i, car.toWorld(upper[i]));
        shape.setPoint(8 + i, car.toWorld(lower[i]));
        const Face side = shape.face(i);
        side.corners = 4;
        const uint32_t next = (i + 1) & 7, corners[4] = { i, next, 8 + next, 8 + i };
        for (uint32_t k = 0; k < 4; k++)
            side.setCorner(k, shape.pointAt(corners[k]));
        shape.face(8).setCorner(i, shape.pointAt(7 - i));
        shape.face(9).setCorner(i, shape.pointAt(8 + i));
    }
    shape.face(8).corners = 8;
    shape.face(9).corners = 8;
    for (uint32_t i = 0; i < 10; i++)
        shape.face(i).normal = Transform(normals[i], car.orientation());
}
PHYSICS_MODEL(8265E130, None, 0x0)
{
    Fill(Arg<Car>(base, ctx.r3), Arg<Shape>(base, ctx.r4));
}
} // namespace car_shape
} // namespace physics

PHYSICS_REPLACE(826700B0, physics::box_shape)
PHYSICS_REPLACE(8265E130, physics::car_shape)
