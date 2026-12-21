// A tyre's force table: friction against slip, a curve per load. Built by tyre_tables.cpp, read by tyre_force.cpp.
#pragma once

#include "physics/car.h"

namespace physics
{
struct TyreTable : Object
{
    FIELD(float, loadFirst, 0x0); // 100 N
    FIELD(float, loadLast, 0x4);
    FIELD(float, loadOfMostForce, 0x8);
    FIELD(float, loadLimit, 0xC);
    FIELD(float, loadStep, 0x10);
    FIELD(float, perLoadStep, 0x14);
    FIELD(uint32_t, loads, 0x18);
    FIELD(float, slipFirst, 0x1C); // 0
    FIELD(float, slipLast, 0x20);
    FIELD(float, slipStep, 0x24);
    FIELD(float, perSlipStep, 0x28);
    FIELD(uint32_t, slips, 0x2C);
    float slipAtPeak(uint32_t load) const { return lift::Load<float>(base, at + 0x30 + load * 0x198); }
    float peak(uint32_t load) const { return lift::Load<float>(base, at + 0x34 + load * 0x198); }
    float force(uint32_t load, uint32_t slip) const { return lift::Load<float>(base, at + 0x38 + load * 0x198 + slip * 4); }
    void setPeak(uint32_t load, float slip, float force) const
    {
        lift::Store<float>(base, at + 0x30 + load * 0x198, slip);
        lift::Store<float>(base, at + 0x34 + load * 0x198, force);
    }
    void setForce(uint32_t load, uint32_t slip, float v) const { lift::Store<float>(base, at + 0x38 + load * 0x198 + slip * 4, v); }
};

// A place on a table's load axis: between which two curves, and how far along
struct LoadSpot
{
    float load; // held to the axis
    uint32_t row;
    float part;

    LoadSpot(const TyreTable& t, float wanted)
    {
        const float first = t.loadFirst, limit = t.loadLimit;
        load = Clamp(wanted, Select(first - limit, limit, first), Select(first - limit, first, limit));
        const float along = load - first;
        row = std::min(uint32_t(int64_t(t.perLoadStep * along)), t.loads - 2);
        part = SubMul(along, t.loadStep, float(row)) * t.perLoadStep;
    }
    float between(float a, float b) const { return MulAdd(b - a, part, a); }
    float slipAtPeak(const TyreTable& t) const { return between(t.slipAtPeak(row), t.slipAtPeak(row + 1)); }
    float peak(const TyreTable& t) const { return between(t.peak(row), t.peak(row + 1)); }
    float friction(const TyreTable& t, float slip) const
    {
        const float first = t.slipFirst, last = t.slipLast;
        const float along = Clamp(slip, Select(first - last, last, first), Select(first - last, first, last)) - first;
        const uint32_t cell = std::min(uint32_t(int64_t(t.perSlipStep * along)), t.slips - 2);
        const float q = SubMul(along, t.slipStep, float(cell)) * t.perSlipStep;
        const auto curve = [&](uint32_t r) { return MulAdd(t.force(r, cell + 1) - t.force(r, cell), q, t.force(r, cell)); };
        return between(curve(row), curve(row + 1));
    }
};
} // namespace physics
