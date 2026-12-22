// The game's structures as C++ objects over guest memory: FIELD(float, spin, 0x8) reads and writes like a member.
#pragma once

#include <source_location>

#include "decomp/lift.h"

namespace physics
{
struct Object
{
    uint8_t* base; // guest memory
    uint32_t at;   // the object's guest address
    explicit operator bool() const { return at != 0; }
};

// (clang-cl's __declspec(property): `w.spin += x` becomes put_spin(get_spin() + x))
#define FIELD(type, name, offset)                                                               \
    type get_##name() const { return lift::Load<type>(base, at + (offset)); }                    \
    type put_##name(type v) const { return lift::Store<type>(base, at + (offset), v), v; }        \
    __declspec(property(get = get_##name, put = put_##name)) type name

#define ARRAY(type, name, offset)                                                               \
    type get_##name(uint32_t i) const { return lift::Load<type>(base, at + (offset) + i * uint32_t(sizeof(type))); } \
    type put_##name(uint32_t i, type v) const { return lift::Store<type>(base, at + (offset) + i * uint32_t(sizeof(type)), v), v; } \
    __declspec(property(get = get_##name, put = put_##name)) type name[]

// an argument of the game's that points to a structure
template <typename T> inline T Arg(uint8_t* base, const PPCRegister& r) { return T{ { base, r.u32 } }; }

// a structure inside this one, and one it points to
#define PART(Type, name, offset)                              \
    Type get_##name() const { return Type{ { base, at + (offset) } }; } \
    __declspec(property(get = get_##name)) Type name
#define POINTER(Type, name, offset)                           \
    Type get_##name() const { return Type{ { base, lift::Load<uint32_t>(base, at + (offset)) } }; } \
    __declspec(property(get = get_##name)) Type name

// ---- the check ------------------------------------------------------------------------------------------------
// Notes the first time each side of a condition or a select is taken, by its place in the source: a check says nothing
// about a side no checked call took (tools/decomp/ranges.py lists those). part: which of the selects at that place
using Place = std::source_location;
#ifdef FM2_STORE_LOG
void NoteSide(const Place& at, int part, bool first); // guest.cpp
#else
inline void NoteSide(const Place&, int, bool) {}
#endif

// (the count of a model function that another one calls isn't the caller's: only the one being checked counts)
inline thread_local const char* t_owner = nullptr;
inline bool Took(const char* owner, uint32_t n, bool c, const Place& at)
{
    if (owner == t_owner)
        LIFT_BLOCK(n * 2 + (c ? 0 : 1));
    NoteSide(at, 0, c);
    return c;
}
#define IF(...) if (::physics::Took(&kOwner, __COUNTER__ - kFirstBranch, (__VA_ARGS__), ::physics::Place::current()))

// A model function in place of the game's at `address`:
//   PHYSICS_MODEL(826635B8, None, 0x0) { ... the arguments from ctx, the call ... } PHYSICS_MODEL_END(826635B8)
// `ret` is what it returns (LiftReturn), `outs` the other registers its callers read (lift.py's LiftStats line).
// PHYSICS_BRANCHES before the function's own code starts its count of IFs.
#define PHYSICS_BRANCHES static const char kOwner = 0; static constexpr uint32_t kFirstBranch = __COUNTER__ + 1;
#define PHYSICS_MODEL(address, ret, outs)                                     \
    static constexpr uint32_t kBranches = (__COUNTER__ - kFirstBranch) * 2;   \
    static void Model(PPCContext& __restrict ctx, uint8_t* base);             \
    static LiftStats& Stats()                                                 \
    {                                                                         \
        static LiftStats s(0x##address, LiftReturn::ret, kBranches, outs);    \
        return s;                                                             \
    }                                                                         \
    static void ModelEntry(PPCContext& __restrict ctx, uint8_t* base)         \
    {                                                                         \
        t_context = &ctx, t_owner = &kOwner;                                  \
        ctx.fpscr.disableFlushMode();                                         \
        Model(ctx, base);                                                     \
    }                                                                         \
    static void Model(PPCContext& __restrict ctx, uint8_t* base)
#define PHYSICS_REPLACE(address, space)                                       \
    PPC_FUNC_IMPL(__imp__sub_##address);                                      \
    PPC_FUNC(sub_##address) { LiftRun(space::Stats(), ctx, base, __imp__sub_##address, space::ModelEntry); }
} // namespace physics
