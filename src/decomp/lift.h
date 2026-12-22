// Lifted functions: game functions turned into C++ by tools/decomp/lift.py from Ghidra's decompiled C, into
// out/lift (never committed: it's the game's code). This is what that code builds against: guest memory loads and
// stores (big-endian, 32-bit addresses), and LiftRun, which runs a lifted function or, with FM2_DECOMP_CHECK=1 in
// an FM2_STORE_LOG build, checks it against the recompiled original.
//
// The check runs the lifted version first against an overlay: its stores, and those of the recompiled code it
// calls, go to a private copy, and its loads read that copy first, so guest memory isn't touched. Then the original
// runs for real, its stores logged, and what each left (outside the dead stack around r1) and the return register
// are compared. The game always gets the original's results, so a check run plays like the original. Results go
// to out/lift_check.tsv, which lift.py reads to keep only exact functions. Our own C++ hooks and imports bypass the
// overlay: a run that reaches one is abandoned (lift.cpp), and lift.py doesn't lift functions that call hooks.
#pragma once

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

#include "kernel/imports.h"

extern thread_local bool g_fm2StoreLog, g_fm2Shadow;
void Fm2LogStore(uint8_t* base, uint32_t addr, uint32_t size);
uint64_t Fm2ShadowLoad(const uint8_t* base, uint32_t addr, uint32_t size);
void Fm2ShadowStore(uint32_t addr, uint32_t size, uint64_t value);

namespace lift
{
template <typename T> inline T Load(const uint8_t* base, uint32_t a)
{
    T v;
#ifdef FM2_STORE_LOG // (checks need a store-log build; without one a load is just the load)
    if (g_fm2Shadow)
    {
        const uint64_t raw = Fm2ShadowLoad(base, a, sizeof(T));
        if constexpr (sizeof(T) == 8)
            memcpy(&v, &raw, 8);
        else
        {
            const auto small = static_cast<std::conditional_t<sizeof(T) == 4, uint32_t, std::conditional_t<sizeof(T) == 2, uint16_t, uint8_t>>>(raw);
            memcpy(&v, &small, sizeof(T));
        }
        return v;
    }
#endif
    // volatile, as the recompiled code's are: guest memory is shared with other threads and the GPU, and a loop
    // waiting on a flag must read it each time
    using U = std::conditional_t<sizeof(T) == 8, uint64_t, std::conditional_t<sizeof(T) == 4, uint32_t, std::conditional_t<sizeof(T) == 2, uint16_t, uint8_t>>>;
    U u = *(const volatile U*)(base + a);
    if constexpr (sizeof(T) == 2)
        u = __builtin_bswap16(u);
    else if constexpr (sizeof(T) == 4)
        u = __builtin_bswap32(u);
    else if constexpr (sizeof(T) == 8)
        u = __builtin_bswap64(u);
    memcpy(&v, &u, sizeof(T));
    return v;
}

template <typename T> inline void Store(uint8_t* base, uint32_t a, T v)
{
#ifdef FM2_STORE_LOG
    if (g_fm2Shadow)
    {
        uint64_t raw = 0;
        memcpy(&raw, &v, sizeof(T));
        Fm2ShadowStore(a, sizeof(T), raw);
        return;
    }
    if (g_fm2StoreLog)
        Fm2LogStore(base, a, sizeof(T));
#endif
    using U = std::conditional_t<sizeof(T) == 8, uint64_t, std::conditional_t<sizeof(T) == 4, uint32_t, std::conditional_t<sizeof(T) == 2, uint16_t, uint8_t>>>;
    U u;
    memcpy(&u, &v, sizeof(T));
    if constexpr (sizeof(T) == 2)
        u = __builtin_bswap16(u);
    else if constexpr (sizeof(T) == 4)
        u = __builtin_bswap32(u);
    else if constexpr (sizeof(T) == 8)
        u = __builtin_bswap64(u);
    *(volatile U*)(base + a) = u;
}

// A store a kept function may have to take back (lift.py bail_unchecked's undo, LIFT_DIRECT bails == 3): what was
// there goes into t_liftUndo first, and a LIFT_BAIL puts it back before the original runs.
struct LiftUndoEntry
{
    uint32_t a, n;
    uint8_t old[8];
};
extern thread_local std::vector<LiftUndoEntry> t_liftUndo;
inline void LiftUndoTo(uint8_t* base, size_t mark)
{
    while (t_liftUndo.size() > mark)
    {
        const LiftUndoEntry& e = t_liftUndo.back();
        memcpy(base + e.a, e.old, e.n);
        t_liftUndo.pop_back();
    }
}
template <typename T> inline void UStore(uint8_t* base, uint32_t a, T v)
{
#ifdef FM2_STORE_LOG
    if (!g_fm2Shadow)
#endif
    {
        LiftUndoEntry e{ a, uint32_t(sizeof(T)), {} };
        memcpy(e.old, base + a, sizeof(T));
        t_liftUndo.push_back(e);
    }
    Store<T>(base, a, v);
}

// The logged copies of recompiled functions a kept function calls before a bail (lift.py write_logged, out/lift/
// logged_*.cpp): each store records what it overwrites, as UStore does, so the bail puts back the callees' stores too.
// Not stores into the stack below the lifted function's entry (t_liftTop; from the store's own frame, r1 - 1024, up):
// the original's run from the start makes its own frames again.
extern thread_local uint32_t t_liftTop;
inline void LogOld(uint8_t* base, uint32_t a, uint32_t n, uint32_t r1)
{
#ifdef FM2_STORE_LOG
    if (g_fm2Shadow)
        return;
#endif
    if (a - (r1 - 1024) < t_liftTop - (r1 - 1024))
        return;
    for (uint32_t o = 0; o < n; o += 8)
    {
        LiftUndoEntry e{ a + o, n - o < 8 ? n - o : 8, {} };
        memcpy(e.old, base + a + o, e.n);
        t_liftUndo.push_back(e);
    }
}
struct LiftAbort
{
};
[[noreturn]] void LiftLoggedAbort();
PPCFunc* LiftLoggedLookup(uint32_t target); // a logged copy's address, or null (logged_table.cpp)
#define LIFT_LOGGED_INDIRECT(x)                                    \
    do                                                             \
    {                                                              \
        PPCFunc* const lf_ = lift::LiftLoggedLookup(x);            \
        if (!lf_)                                                  \
            lift::LiftLoggedAbort();                               \
        lf_(ctx, base);                                            \
    } while (0)
#define LIFT_LOGGED_STORE(n, x, y)                       \
    do                                                   \
    {                                                    \
        const uint32_t la_ = (x);                        \
        lift::LogOld(base, la_, n / 8, ctx.r1.u32);      \
        PPC_STORE_U##n(la_, y);                          \
    } while (0)
#define LIFT_LOGGED_STORE_U8(x, y) LIFT_LOGGED_STORE(8, x, y)
#define LIFT_LOGGED_STORE_U16(x, y) LIFT_LOGGED_STORE(16, x, y)
#define LIFT_LOGGED_STORE_U32(x, y) LIFT_LOGGED_STORE(32, x, y)
#define LIFT_LOGGED_STORE_U64(x, y) LIFT_LOGGED_STORE(64, x, y)
#define LIFT_LOGGED_VSTORE(p, v)                                                        \
    do                                                                                  \
    {                                                                                   \
        auto const lp_ = (p);                                                           \
        lift::LogOld(base, uint32_t((const uint8_t*)lp_ - base), 16, ctx.r1.u32);      \
        PPC_GUEST_VSTORE(lp_, v);                                                       \
    } while (0)
#define LIFT_LOGGED_MEMSET(p, c, n)                                                     \
    do                                                                                  \
    {                                                                                   \
        auto const lp_ = (p);                                                           \
        lift::LogOld(base, uint32_t((const uint8_t*)lp_ - base), uint32_t(n), ctx.r1.u32); \
        FM2_MEMSET(lp_, c, n);                                                          \
    } while (0)

// Ghidra's p-code helpers as they appear in its C
inline uint32_t Lzcount32(uint32_t v) { return v ? __builtin_clz(v) : 32; }
inline uint32_t Lzcount64(uint64_t v) { return v ? __builtin_clzll(v) : 64; }
template <typename T> inline uint32_t Popcount(T v) { return __builtin_popcountll(uint64_t(v)); }
} // namespace lift

// A lifted function's branches, as a check sees them run: a function is kept only once every one has run in a
// check that passed (lift.py --keep), so a path no check took never runs lifted.
extern thread_local uint64_t* t_liftBranches;
#ifdef FM2_STORE_LOG
#define LIFT_BLOCK(n)                       \
    do                                      \
    {                                       \
        if (t_liftBranches)                 \
            t_liftBranches[(n) >> 6] |= 1ull << ((n) & 63); \
    } while (0)
#else
#define LIFT_BLOCK(n) ((void)0)
#endif

// A branch no check ran, in a kept function, reached before anything the caller could see (lift.py bail_unchecked):
// the lifted function returns at once, and LiftRun runs the original for the call instead.
extern thread_local bool t_liftBail;
#define LIFT_BAIL(n)           do                         {                              t_liftBail = true;         return;                } while (0)

enum class LiftReturn : uint8_t
{
    None,
    Int,
    Float,
    Vec, // a 128-bit vector in v1 (20 Dec: ApplyVecRetFm2 gives Ghidra the vector results)
};

// The readable model's record of the sides its conditions, clamps and ramps took in a run (src/physics/guest.cpp): kept
// here while the run is judged, handed over only if it agreed
struct LiftSide
{
    uint32_t slot, line, column;
    const char* file;
    int part;
    bool first;
};
extern thread_local std::vector<LiftSide>* t_liftSides;
extern bool (*g_liftSideAgreed)(const LiftSide&); // whether it was new

struct LiftStats
{
    std::atomic<uint32_t> fuzzed{ 0 }, fuzzWrong{ 0 }, fuzzUnjudged{ 0 }; // FM2_LIFT_FUZZ
    uint32_t address;
    LiftReturn ret;
    std::atomic<uint32_t> calls{ 0 }, wrong{ 0 }, voidR3{ 0 };
    // checks that couldn't judge a call: it differed, but another thread changed memory it read meanwhile (raced),
    // or the lifted run reached an import or a hook (unchecked; the call's branches don't count as covered)
    std::atomic<uint32_t> raced{ 0 }, unchecked{ 0 };
    std::atomic<uint8_t> what{ 0 }; // first difference: 1 memory, 2 return register, 3 a register callers read, 4 a dropped stack store
    std::atomic<bool> big{ false }; // too much written to check
    std::atomic<bool> escaped{ false }; // faulted or spun in a check: not kept
    const char* escapedBy = nullptr;     // the import (or "a hook", "a fault", "spinning")
    uint32_t branches;                   // lift.py marks each one with LIFT_BLOCK
    uint32_t outs;                       // other registers callers read after it returns (livein.py's liveout.json):
                                         // r3-r10 as bits 0-7, f1-f13 as 8-20; r3 and f1 are the return's
    // the branches checks have seen run, and pass: 64 a word, up to 256 (8 Dec: the car step 82673CB0 has more than
    // 64; 20 Dec: TireAeroHack 82663DF0 more than 128)
    static constexpr int kCoverWords = 4;
    std::atomic<uint64_t> covered[kCoverWords] = {};
    std::atomic<uint32_t> windowEnds{ 0 }, windowCalls{ 0 }; // FM2_LIFT_RATE
    LiftStats* next = nullptr;
    LiftStats(uint32_t a, LiftReturn r, uint32_t branches, uint32_t outs = 0);
};

// the functions a check's lifted run can't follow a call through a pointer into (lift.py lists them): the port's
// own C++ hooks, vector and block stores (they bypass the overlay), and their callers
void LiftRegisterHooked(const uint32_t* addresses, size_t n);

void LiftRun(LiftStats& s, PPCContext& ctx, uint8_t* base, PPCFunc* original, PPCFunc* lifted);

// The ordinary case in a build without the store log (no checks possible), with none of FM2_DECOMP_CHECK,
// FM2_DECOMP_OFF or FM2_LIFT_ENABLE set: the lifted function is called straight from its wrapper (lift.py writes this
// first in each), without LiftRun's switches and statistics. Going through LiftRun on every call cost the kept
// build 3% of its frame rate on the Deck (103.9 against 107.2 fps, four interleaved AI races each, 2026-11-29).
// bails: the function has a LIFT_BAIL, so the original may have to make the call.
// The registers a lifted function and the calls it makes before a LIFT_BAIL can change (r0, r3-r12, f0-f13; r1 is
// put back after each call), saved for bails == 2: the function bails after calls into functions that store
// nothing outside their own frame (lift.py storeless), and the original's run from the start needs its inputs back.
// the vector registers a bail puts back (LIFT_DIRECT bails + 8): the volatile ones and the three the compiler
// passes values in most (v125-v127)
struct LiftVArgs
{
    PPCVRegister v[17];
    explicit LiftVArgs(const PPCContext& c)
    {
        for (int i = 0; i < 14; i++)
            v[i] = (&c.v0)[i];
        v[14] = c.v125, v[15] = c.v126, v[16] = c.v127;
    }
    void Restore(PPCContext& c) const
    {
        for (int i = 0; i < 14; i++)
            (&c.v0)[i] = v[i];
        c.v125 = v[14], c.v126 = v[15], c.v127 = v[16];
    }
};
struct LiftNoVArgs
{
    explicit LiftNoVArgs(const PPCContext&) {}
    void Restore(PPCContext&) const {}
};

struct LiftArgs
{
    uint64_t r[12], f[14];
    explicit LiftArgs(const PPCContext& c)
        : r{ c.r0.u64, c.r1.u64, c.r3.u64, c.r4.u64, c.r5.u64, c.r6.u64, c.r7.u64, c.r8.u64, c.r9.u64, c.r10.u64, c.r11.u64, c.r12.u64 },
          f{ c.f0.u64, c.f1.u64, c.f2.u64, c.f3.u64, c.f4.u64, c.f5.u64, c.f6.u64, c.f7.u64, c.f8.u64, c.f9.u64, c.f10.u64, c.f11.u64, c.f12.u64, c.f13.u64 }
    {
    }
    void Restore(PPCContext& c) const
    {
        c.r0.u64 = r[0], c.r1.u64 = r[1], c.r3.u64 = r[2], c.r4.u64 = r[3], c.r5.u64 = r[4], c.r6.u64 = r[5];
        c.r7.u64 = r[6], c.r8.u64 = r[7], c.r9.u64 = r[8], c.r10.u64 = r[9], c.r11.u64 = r[10], c.r12.u64 = r[11];
        c.f0.u64 = f[0], c.f1.u64 = f[1], c.f2.u64 = f[2], c.f3.u64 = f[3], c.f4.u64 = f[4], c.f5.u64 = f[5], c.f6.u64 = f[6];
        c.f7.u64 = f[7], c.f8.u64 = f[8], c.f9.u64 = f[9], c.f10.u64 = f[10], c.f11.u64 = f[11], c.f12.u64 = f[12], c.f13.u64 = f[13];
    }
};

// bails == 4: as 3, and it calls logged copies (lift.py write_logged), which throw LiftAbort at what they can't undo
// (an import, a hook, an atomic, a call through a pointer to a function without a logged copy) before doing it: the
// lifted run then counts as a bail, with the callee-saved registers the callees had changed put back too.
struct LiftNonVol
{
    uint64_t r[18], f[18];
    PPCFPSCRRegister fpscr;
    uint32_t msr; // (a logged copy writes it just before the PPC_MSR_CHANGED it aborts at)
    explicit LiftNonVol(const PPCContext& c)
    {
        for (int i = 0; i < 18; i++)
            r[i] = (&c.r14)[i].u64, f[i] = (&c.f14)[i].u64;
        fpscr = c.fpscr;
        msr = c.msr;
    }
    void Restore(PPCContext& c) const
    {
        for (int i = 0; i < 18; i++)
            (&c.r14)[i].u64 = r[i], (&c.f14)[i].u64 = f[i];
        c.fpscr = fpscr;
        c.msr = msr;
    }
};
template <typename F> inline void LiftRunLogged(PPCContext& __restrict ctx, uint8_t* base, F lifted)
{
    const LiftNonVol nv_(ctx);
    try
    {
        lifted(ctx, base);
    }
    catch (const lift::LiftAbort&)
    {
        nv_.Restore(ctx);
        t_liftBail = true;
    }
}
#ifdef FM2_STORE_LOG
#define LIFT_DIRECT(original, lifted, bails) ((void)0)
#else
extern bool g_liftDirect;
// A function that keeps bailing (a branch the checks never saw that the game takes often: 824E8E08 walks a list
// past where the checks stopped, round 67, 6 Dec, 5% of the frame rate) runs as the original from its 64th bail on.
// bails + 8: the bail also puts back the vector registers LiftVArgs saves (a function with vector inputs that sets
// vector registers or calls before a bail: lift.py vec_save_ok, 10 Dec)
#define LIFT_DIRECT(original, lifted, bails_)       \
    do                                              \
    {                                               \
        constexpr int bails = (bails_) & 7;         \
        constexpr bool vsave_ = ((bails_) & 8) != 0; \
        if (__builtin_expect(g_liftDirect, 1))      \
        {                                           \
            if constexpr (bails >= 1)               \
            {                                       \
                static uint32_t bailed_ = 0;        \
                if (bailed_ >= 64)                  \
                {                                   \
                    original(ctx, base);            \
                    return;                         \
                }                                   \
                const LiftArgs args_(ctx);          \
                std::conditional_t<vsave_, LiftVArgs, LiftNoVArgs> vargs_(ctx); \
                const size_t mark_ = (bails) >= 3 ? lift::t_liftUndo.size() : 0; \
                const uint32_t top_ = lift::t_liftTop; \
                if constexpr ((bails) >= 3)         \
                    lift::t_liftTop = ctx.r1.u32;   \
                if constexpr ((bails) == 4)         \
                    LiftRunLogged(ctx, base, lifted); \
                else                                \
                    lifted(ctx, base);              \
                if constexpr ((bails) >= 3)         \
                    lift::t_liftTop = top_;         \
                if (t_liftBail)                     \
                {                                   \
                    t_liftBail = false;             \
                    bailed_++;                      \
                    if constexpr ((bails) >= 3)     \
                        lift::LiftUndoTo(base, mark_); \
                    if constexpr ((bails) >= 2)     \
                        args_.Restore(ctx);         \
                    vargs_.Restore(ctx);            \
                    original(ctx, base);            \
                }                                   \
                else if constexpr ((bails) >= 3)    \
                    lift::t_liftUndo.resize(mark_); \
                return;                             \
            }                                       \
            lifted(ctx, base);                      \
            return;                                 \
        }                                           \
    } while (0)
#endif
