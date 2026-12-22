// Axes and rotations: 3x3 matrices, a row for each axis, that vectors multiply from the left.
#pragma once

#include "physics/mathf.h"

namespace physics
{
inline Vector Point(float x, float y, float z, float w = 0.0f)
{
    const auto bits = [](float f) { return std::bit_cast<uint32_t>(f); };
    return { lift::vmx::FromW(bits(w), bits(z), bits(y), bits(x)) };
}

struct Axes
{
    Vector row[3];

    static Axes At(uint8_t* base, uint32_t at)
    {
        return { { { lift::LoadV(base, at) }, { lift::LoadV(base, at + 16) }, { lift::LoadV(base, at + 32) } } };
    }
    static Axes At(Matrix m) { return At(m.base, m.at); }
    // x, y and z of each row: what the fourth lanes held stays
    void store(uint8_t* base, uint32_t at) const
    {
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++)
                lift::Store<float>(base, at + r * 16 + c * 4, row[r][c]);
    }
};

// The vector in the world that has these parts along the axes (its fourth lane stays)
inline Vector Turn(Vector v, const Axes& m)
{
    const auto lane = [&](int c) { return MulAdd(m.row[0][c], v[0], MulAdd(m.row[2][c], v[2], m.row[1][c] * v[1])); };
    return Point(lane(0), lane(1), lane(2), v[3]);
}
// Each axis turned
inline Axes operator*(const Axes& a, const Axes& by) { return { { Turn(a.row[0], by), Turn(a.row[1], by), Turn(a.row[2], by) } }; }

void SinCos(float x, float& sin, float& cos);
Axes About(Vector axis, float angle);   // the rotation by an angle about a unit vector
Axes About(Vector turn);                // the same as one vector: about it, by its length
Axes Orthogonal(const Axes& a);         // made orthogonal and of length 1 again: the first row keeps its way
Vector LimitLength(Vector v, float most);
Axes InWorld(const Axes& tensor, const Axes& axes); // a symmetric tensor (an inertia) given in a body's own axes
} // namespace physics
