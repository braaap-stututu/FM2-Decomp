// Runs and checks the lifted functions (lift.h).
#include "decomp/lift.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <memory>
#include <cstdio>
#include <cstring>
#include <exception>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "decomp/decomp.h"

thread_local bool g_fm2StoreLog = false;
thread_local bool g_fm2Shadow = false;
thread_local uint64_t* t_liftBranches = nullptr;
thread_local bool t_liftBail = false;
namespace lift
{
thread_local std::vector<LiftUndoEntry> t_liftUndo;
thread_local uint32_t t_liftTop = 0;
void LiftLoggedAbort()
{
    throw LiftAbort{};
}
}
#ifndef FM2_STORE_LOG
bool g_liftDirect = !getenv("FM2_DECOMP_CHECK") && !getenv("FM2_DECOMP_OFF") && !getenv("FM2_LIFT_ENABLE"); // (lift.h)
#endif

namespace
{
struct Logged
{
    uint32_t addr;
    uint32_t size;
    uint8_t old[16]; // up to a vector
};
thread_local std::vector<Logged>* t_log = nullptr;
// A check's private copy of the memory its runs write, 4 KB pages of data with a bit per byte saying it was written
// (4 Dec: the std::unordered_map of single bytes this replaces was a third of a check run's time in the game's code)
class ShadowOverlay
{
    struct Page
    {
        uint8_t data[4096];
        uint64_t set[64];
    };
    std::unordered_map<uint32_t, std::unique_ptr<Page>> pages_;
    uint32_t lastKey_ = ~0u;
    Page* last_ = nullptr;
    size_t n_ = 0;
    Page* Find(uint32_t a) const
    {
        const uint32_t k = a >> 12;
        if (k == lastKey_)
            return last_;
        auto it = pages_.find(k);
        if (it == pages_.end())
            return nullptr;
        auto* self = const_cast<ShadowOverlay*>(this);
        self->lastKey_ = k, self->last_ = it->second.get();
        return last_;
    }

public:
    const uint8_t* get(uint32_t a) const
    {
        const Page* p = Find(a);
        const uint32_t o = a & 4095;
        return p && (p->set[o >> 6] >> (o & 63) & 1) ? &p->data[o] : nullptr;
    }
    uint8_t& operator[](uint32_t a)
    {
        Page* p = Find(a);
        if (!p)
        {
            auto np = std::make_unique<Page>();
            memset(np->set, 0, sizeof(np->set));
            p = np.get();
            pages_.emplace(a >> 12, std::move(np));
            lastKey_ = a >> 12, last_ = p;
        }
        const uint32_t o = a & 4095;
        if (!(p->set[o >> 6] >> (o & 63) & 1))
        {
            p->set[o >> 6] |= 1ull << (o & 63);
            n_++;
        }
        return p->data[o];
    }
    size_t size() const { return n_; }
    size_t count(uint32_t a) const { return get(a) != nullptr; }
    std::vector<std::pair<uint32_t, uint8_t>> items() const
    {
        std::vector<std::pair<uint32_t, uint8_t>> out;
        out.reserve(n_);
        for (const auto& [k, p] : pages_)
            for (uint32_t w = 0; w < 64; w++)
                for (uint64_t m = p->set[w]; m; m &= m - 1)
                {
                    const uint32_t o = w * 64 + uint32_t(__builtin_ctzll(m));
                    out.emplace_back(k << 12 | o, p->data[o]);
                }
        return out;
    }
};
thread_local ShadowOverlay* t_overlay = nullptr;
// real memory a lifted run read, each byte as it was read (repeats and all: a map of first reads made checks too
// slow to boot)
struct ReadByte
{
    uint32_t addr;
    uint8_t value;
};
thread_local std::vector<ReadByte>* t_reads = nullptr;
thread_local std::vector<uint32_t>* t_jmpbufs = nullptr; // setjmp buffers the current lifted run set
thread_local int t_depth = 0; // inside a check: everything below runs as the original
thread_local uint64_t t_shadowLoads = 0;
// Below the checked function's stack pointer at entry: loads there that miss the overlay read a pattern, not the
// live stack. Else a slot the original writes and the lifted one doesn't (a stack argument Ghidra's C drops,
// 82774DA0) still holds what the last real call left there, usually the same value, and the check can't see it.
// Both runs (lifted and twin) see the same pattern. FM2_LIFT_POISON=0 turns it off, =<bytes> sets the depth
// (default and =1: 0x8000). The pattern cycles through 0xA7, its complement and zero from one call to the next, so
// every bit of a dropped value is tried both ways and a flag tested against zero both ways (82774DA0's dropped
// flag is 0 or 0x100, and its callee only tests it against zero: any nonzero pattern alone matches a set flag).
constexpr uint8_t kPoisons[3] = { 0xA7, 0x58, 0x00 };
thread_local uint32_t t_poisonLo = 0, t_poisonHi = 0;
thread_local uint8_t t_poison = 0xA7;
thread_local std::vector<uint32_t>* t_poisonReads = nullptr; // the poisoned bytes the current shadow run read
// The caller's save slots for r3-r10 (sp+0x10..0x4F), which only the called function writes (a varargs spill, a
// register kept in memory): poisoned too, else the lifted run reads what an earlier real call left there (824481B0,
// 5 Dec: it stored 4 of 8 bytes, read 8, and every check passed on the earlier call's word; the kept build crashed)
thread_local uint32_t t_saveLo = 0, t_saveHi = 0;
static inline bool Poisoned(uint32_t a)
{
    return a - t_poisonLo < t_poisonHi - t_poisonLo || a - t_saveLo < t_saveHi - t_saveLo;
}

// A check's lifted run reaching an import, a hook, or memory it can't see: it's abandoned (thrown out of)
// before anything outside the overlay happens.
struct ShadowEscape
{
};

std::atomic<LiftStats*> g_all{ nullptr };

std::string Hex(uint32_t v, int digits)
{
    char b[16];
    snprintf(b, sizeof(b), "%0*X", digits, v);
    return b;
}

void Writer()
{
    for (;;)
    {
        std::this_thread::sleep_for(std::chrono::seconds(5));
        if (FILE* f = fopen("out/lift_check.tsv.tmp", "w"))
        {
            fprintf(f, "address\tcalls\twrong\tvoid_r3\twhat\tbranches\tcovered\tescaped_by\traced\tunchecked\n");
            for (LiftStats* s = g_all.load(); s; s = s->next)
                if (s->calls)
                {
                    char cov[80];  // the covered mask in hex, as wide as its highest nonzero word
                    int top = LiftStats::kCoverWords - 1;
                    while (top > 0 && !s->covered[top].load())
                        top--;
                    int len = snprintf(cov, sizeof(cov), "%llX", (unsigned long long)s->covered[top].load());
                    for (int w = top - 1; w >= 0; w--)
                        len += snprintf(cov + len, sizeof(cov) - len, "%016llX", (unsigned long long)s->covered[w].load());
                    fprintf(f, "%08X\t%u\t%u\t%u\t%s\t%u\t%s\t%s\t%u\t%u\n", s->address, s->calls.load(), s->wrong.load() + (s->big || s->escaped ? 1 : 0),
                            s->voidR3.load(), s->big ? "big" : s->escaped ? "escaped" : s->what == 1 ? "memory" : s->what == 2 ? "return" : s->what == 3 ? "register" : s->what == 4 ? "stack" : "",
                            s->branches, cov, s->escapedBy ? s->escapedBy : "", s->raced.load(), s->unchecked.load());
                }
            fclose(f);
            MoveFileExA("out/lift_check.tsv.tmp", "out/lift_check.tsv", MOVEFILE_REPLACE_EXISTING);
        }
        static const bool fuzz = getenv("FM2_LIFT_FUZZ") != nullptr;
        if (FILE* f = fuzz ? fopen("out/lift_fuzz.tsv", "w") : nullptr)
        {
            fprintf(f, "address\taltered\twrong\tunjudged\n");
            for (LiftStats* s = g_all.load(); s; s = s->next)
                if (s->fuzzed)
                    fprintf(f, "%08X\t%u\t%u\t%u\n", s->address, s->fuzzed.load(), s->fuzzWrong.load(), s->fuzzUnjudged.load());
            fclose(f);
        }
    }
}
} // namespace

// FM2_LIFT_ENABLE=<file of hex addresses>: only those lifted functions run lifted (for bisecting a bad one)
static bool LiftEnabled(uint32_t address)
{
    static const std::unordered_map<uint32_t, bool>* const only = []() -> const std::unordered_map<uint32_t, bool>* {
        const char* path = getenv("FM2_LIFT_ENABLE");
        if (!path)
            return nullptr;
        auto* m = new std::unordered_map<uint32_t, bool>;
        if (FILE* f = fopen(path, "r"))
        {
            unsigned a;
            while (fscanf(f, "%x", &a) == 1)
                (*m)[a] = true;
            fclose(f);
        }
        Log("lift: %zu functions enabled from %s", m->size(), path);
        return m;
    }();
    return !only || only->count(address);
}

static std::unordered_map<uint32_t, bool>& Hooked()
{
    static std::unordered_map<uint32_t, bool> h;
    return h;
}

void LiftRegisterHooked(const uint32_t* addresses, size_t n)
{
    for (size_t i = 0; i < n; i++)
        Hooked()[addresses[i]] = true;
}

thread_local const char* t_escapedBy = nullptr; // why the current lifted run was abandoned

void LiftShadowGuard(const char* what)
{
    t_escapedBy = what;
    throw ShadowEscape{};
}

void Fm2ShadowIndirect(uint32_t target)
{
    if (Hooked().count(target))
    {
        t_escapedBy = "a hook";
        throw ShadowEscape{};
    }
}

// The lifted run of a check, as structured exception handling sees it: an escape (thrown above) or a fault (a wrong
// lifted function can hand recompiled code a bad pointer) ends it, false. Its own function: __try can't share one
// with C++ objects. (A filter that logged the fault took the check run down with it: keep it this simple.)
// the last fault in a lifted run, for the log: only copied in the filter (logging there crashed check runs)
thread_local uint32_t t_faultCode = 0;
thread_local uint64_t t_faultRip = 0, t_faultAddress = 0;

static int NoteFault(EXCEPTION_POINTERS* e)
{
    t_faultCode = e->ExceptionRecord->ExceptionCode;
    t_faultRip = uint64_t(e->ExceptionRecord->ExceptionAddress);
    t_faultAddress = e->ExceptionRecord->NumberParameters >= 2 ? e->ExceptionRecord->ExceptionInformation[1] : 0;
    return EXCEPTION_EXECUTE_HANDLER;
}

// C++ exceptions other than the escapes, by what they say (std::exception) or "unknown"
thread_local const char* t_cppException = nullptr;
thread_local std::string t_cppWhat;

static bool RunShadowCpp(PPCFunc* lifted, PPCContext& c, uint8_t* base)
{
    try
    {
        lifted(c, base);
        return true;
    }
    catch (const ShadowEscape&)
    {
        return false;
    }
    catch (const std::exception& e)
    {
        t_cppWhat = e.what();
        t_cppException = t_cppWhat.c_str();
        return false;
    }
    catch (...)
    {
        t_cppException = "unknown";
        return false;
    }
}

static bool RunShadow(PPCFunc* lifted, PPCContext& c, uint8_t* base)
{
    t_cppException = nullptr;
    t_faultCode = 0, t_faultRip = 0, t_faultAddress = 0;
    __try
    {
        return RunShadowCpp(lifted, c, base);
    }
    __except (NoteFault(GetExceptionInformation()))
    {
        return false;
    }
}

thread_local std::vector<LiftSide>* t_liftSides = nullptr;
bool (*g_liftSideAgreed)(const LiftSide&) = nullptr;
static bool SidesAgreed(const std::vector<LiftSide>& sides)
{
    bool fresh = false;
    if (g_liftSideAgreed)
        for (const LiftSide& side : sides)
            fresh |= g_liftSideAgreed(side);
    return fresh;
}

#ifdef FM2_STORE_LOG
// FM2_LIFT_UNUSED=<hex offset>[,<hex offset>...]: words that aren't compared, as offsets from the function's r3. For the
// readable model: the fourth lanes of the car's vectors. The game's code stores whole vectors whose fourth lane is
// whatever its stack held (825759E0's normals, Transform, force.w), which the model's functions leave otherwise. The other
// three are compared, so a lane that mattered would show in them.
static bool UnusedWord(uint32_t offset)
{
    static const std::unordered_set<uint32_t> unused = [] {
        std::unordered_set<uint32_t> u;
        for (const char* p = getenv("FM2_LIFT_UNUSED"); p && *p;)
        {
            char* end;
            u.insert(uint32_t(strtoul(p, &end, 16)));
            p = *end == ',' ? end + 1 : nullptr;
        }
        return u;
    }();
    return !unused.empty() && unused.count(offset & ~3u);
}

// Ends a run on an altered state that doesn't end by itself (a wheel's angle of 1e30 or infinity never comes back between
// -pi and pi, in the game's code or anyone's): after 2 s its thread is stopped and sent into a function that raises an
// exception, which RunShadow catches like a fault. One run at a time is watched, in whichever thread it is
static std::atomic<uint32_t> g_watched{ 0 }; // the run's number, 0: none
static std::atomic<HANDLE> g_watchedThread{ nullptr };
static void EndRun()
{
    RaiseException(0xE0000F12, EXCEPTION_NONCONTINUABLE, 0, nullptr);
}
static void Watch()
{
    const uint64_t image = uint64_t(GetModuleHandleA(nullptr));
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(image + reinterpret_cast<const IMAGE_DOS_HEADER*>(image)->e_lfanew);
    uint32_t run = 0, seen = 0;
    for (;;)
    {
        Sleep(100);
        const uint32_t now = g_watched;
        if (!now || now != run)
        {
            run = now, seen = 0;
            continue;
        }
        if (++seen < 20)
            continue;
        const HANDLE thread = g_watchedThread;
        if (SuspendThread(thread) == DWORD(-1))
            continue;
        CONTEXT c = {};
        c.ContextFlags = CONTEXT_FULL;
        // only in the program's own code (not in the heap's, holding its lock) and where a call could be
        if (g_watched == run && GetThreadContext(thread, &c) && c.Rip - image < nt->OptionalHeader.SizeOfImage && c.Rsp % 16 == 0)
        {
            c.Rsp -= 8;
            *reinterpret_cast<uint64_t*>(c.Rsp) = c.Rip;
            c.Rip = uint64_t(&EndRun);
            SetThreadContext(thread, &c);
            static uint32_t ended = 0;
            if (++ended <= 20)
                Log("lift: ended a run on an altered state after 2 s");
        }
        ResumeThread(thread);
    }
}

// FM2_LIFT_FUZZ=<n>: after a check that agreed, n more on altered states: a few of the values the function read are
// changed (scaled, negated, zeroed, set to another it read; bytes and small integers to other small ones), both
// versions run on that against overlays of their own, and the two are compared. The game sees none of it. A state the
// game would never be in is as good as any for telling whether two pieces of code are the same, and it gets to branches
// no route does (22 Dec: the readable model's rollover help, limiter and nitrous "agreed" on three routes without once
// having had anything to do). Runs that fault, spin or reach an import aren't judged.
// FM2_LIFT_FUZZ_FROM=<function>:<at>=<mask>=<value>[/<at>=<mask>=<value>...][,...] (hex; at: an address, or +offset from
// r3): states to start from as well, each for its share of the runs. What the function reads there, and so what can be
// changed, is another set of values: steering with a racing wheel is 82669840:+11C0=6=2, and no route has one.
struct FuzzFrom
{
    struct Word
    {
        uint32_t at, mask, value;
        bool fromR3;
    };
    std::vector<Word> words;
};
static const std::vector<FuzzFrom>& FuzzStarts(uint32_t address)
{
    static const std::unordered_map<uint32_t, std::vector<FuzzFrom>> starts = [] {
        std::unordered_map<uint32_t, std::vector<FuzzFrom>> all;
        const char* p = getenv("FM2_LIFT_FUZZ_FROM");
        auto hex = [&] { char* end; const uint32_t v = uint32_t(strtoul(p, &end, 16)); p = end; return v; };
        while (p && *p)
        {
            const uint32_t function = hex();
            FuzzFrom from;
            while (*p == ':' || *p == '/')
            {
                FuzzFrom::Word w{};
                p++;
                w.fromR3 = *p == '+';
                p += w.fromR3;
                w.at = hex() & ~3u;
                if (*p == '=')
                    p++, w.mask = hex();
                if (*p == '=')
                    p++, w.value = hex();
                from.words.push_back(w);
            }
            if (from.words.empty() || *p && *p != ',')
            {
                Log("lift: FM2_LIFT_FUZZ_FROM isn't understood from '%s'", p);
                break;
            }
            all[function].push_back(from);
            p += *p == ',';
        }
        return all;
    }();
    static const std::vector<FuzzFrom> none;
    auto it = starts.find(address);
    return it == starts.end() ? none : it->second;
}

static void FuzzRun(LiftStats& s, const PPCContext& entry, uint8_t* base, PPCFunc* original, PPCFunc* lifted, uint32_t sp,
                    const std::vector<ReadByte>& reads, uint32_t count)
{
    thread_local uint32_t random = 88172645u;
    auto next = [&] { random ^= random << 13, random ^= random >> 17, random ^= random << 5; return random; };
    const uint32_t r3 = entry.r3.u32;
    auto dead = [sp, r3](uint32_t a) { return (a < sp + 0x60 && a >= sp - 0x10000) || UnusedWord(a - r3); };
    // the words it read, but for constants (the model has those as numbers) and its own dead stack
    struct Values
    {
        std::vector<uint32_t> words;
        std::unordered_set<uint32_t> bytes;
        const FuzzFrom* from = nullptr;
    };
    auto word = [&](uint32_t a) { return uint32_t(base[a]) << 24 | uint32_t(base[a + 1]) << 16 | uint32_t(base[a + 2]) << 8 | base[a + 3]; };
    auto gather = [&](const std::vector<ReadByte>& reads, const FuzzFrom* from) {
        Values found;
        found.from = from;
        auto& words = found.words;
        auto& bytes = found.bytes;
        for (const ReadByte& r : reads)
            if (!dead(r.addr) && !(r.addr >= 0x82000000 && r.addr < 0x82900000) && bytes.insert(r.addr).second
                && (words.empty() || words.back() != (r.addr & ~3u)))
                words.push_back(r.addr & ~3u);
        std::sort(words.begin(), words.end());
        words.erase(std::unique(words.begin(), words.end()), words.end());
        // not pointers (a value with something read close after it), nor NaNs (the unused lanes of positions)
        const std::vector<uint32_t> all = words;
        std::erase_if(words, [&](uint32_t a) {
            const uint32_t v = word(a);
            if (v < 0x10000)
                return false;
            auto it = std::lower_bound(all.begin(), all.end(), v & ~3u);
            return (v & 0x7FFFFFFFu) > 0x7F800000u && (v & 0xFFFFF) == 0 || v >= 0x82000000 && v < 0x83000000 || it != all.end() && *it - v < 0x4000;
        });
        return found;
    };
    std::vector<Values> starts;
    starts.push_back(gather(reads, nullptr));
    // FM2_LIFT_FUZZ_THREE=<hex offset>: the word there from r3 only ever becomes 0, 1 or 2 (car+0xFD8, the simulation of
    // tyres and fuel: from 3 up the game's code reads a variable it never set)
    static const uint32_t threeAt = getenv("FM2_LIFT_FUZZ_THREE") ? uint32_t(strtoul(getenv("FM2_LIFT_FUZZ_THREE"), nullptr, 16)) : ~0u;
    const uint32_t threeWord = threeAt == ~0u ? ~0u : entry.r3.u32 + threeAt;
    if (starts[0].words.empty())
        return;
    if (reads.size() > 20000)
        count = std::min(count, 2u); // (a whole frame of a car)
    const uint8_t poison = 0xA7;
    const uint32_t oldLo = t_poisonLo, oldHi = t_poisonHi, oldSaveLo = t_saveLo, oldSaveHi = t_saveHi;
    const uint8_t oldPoison = t_poison;
    const bool logging = g_fm2StoreLog;
    ShadowOverlay* const outerOverlay = t_overlay;
    std::vector<ReadByte>* const outerReads = t_reads;
    std::vector<uint32_t>* const outerJmpbufs = t_jmpbufs;
    std::vector<uint32_t>* const outerPoisonReads = t_poisonReads;
    std::vector<LiftSide>* const outerSides = t_liftSides;
    auto* const outerBranches = t_liftBranches;
    auto run = [&](PPCFunc* f, PPCContext& c, ShadowOverlay& overlay, std::vector<LiftSide>* sides, uint64_t* branches,
                   std::vector<uint32_t>& poisonReads, std::vector<ReadByte>* keepReads = nullptr) {
        std::vector<ReadByte> read;
        std::vector<uint32_t> jmpbufs;
        t_overlay = &overlay, t_reads = &read, t_jmpbufs = &jmpbufs, t_poisonReads = &poisonReads;
        t_liftSides = sides, t_liftBranches = branches;
        t_poison = poison, t_poisonLo = sp - 0x8000, t_poisonHi = sp, t_saveLo = sp + 0x10, t_saveHi = sp + 0x50;
        g_fm2StoreLog = false, g_fm2Shadow = true, t_shadowLoads = 0, t_escapedBy = "a fault", t_liftBail = false;
        static std::atomic<uint32_t> number{ 0 };
        uint32_t mine = 0;
        do
            mine = ++number;
        while (!mine);
        thread_local const HANDLE self = [] {
            HANDLE h = nullptr;
            DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &h, 0, FALSE, DUPLICATE_SAME_ACCESS);
            return h;
        }();
        static std::once_flag watching;
        std::call_once(watching, [] { std::thread(Watch).detach(); });
        static std::mutex oneAtATime;
        std::lock_guard lock(oneAtATime);
        g_watchedThread = self;
        g_watched = mine;
        const bool ok = RunShadow(f, c, base) && !t_liftBail;
        g_watched = 0;
        t_liftBail = false, g_fm2Shadow = false, g_fm2StoreLog = logging;
        t_overlay = outerOverlay, t_reads = outerReads, t_jmpbufs = outerJmpbufs, t_poisonReads = outerPoisonReads;
        t_liftSides = outerSides, t_liftBranches = outerBranches;
        t_poison = oldPoison, t_poisonLo = oldLo, t_poisonHi = oldHi, t_saveLo = oldSaveLo, t_saveHi = oldSaveHi;
        if (keepReads)
            keepReads->swap(read);
        return ok;
    };
    // the given start's words, with v in the rest of them
    auto held = [&](const FuzzFrom* from, uint32_t at, uint32_t v) {
        if (from)
            for (const auto& w : from->words)
                if (at == (w.fromR3 ? (r3 + w.at) & ~3u : w.at))
                    v = v & ~w.mask | w.value & w.mask;
        return v;
    };
    auto store = [](ShadowOverlay& m, uint32_t at, uint32_t v) {
        for (uint32_t i = 0; i < 4; i++)
            m[at + i] = uint8_t(v >> (24 - i * 8));
    };
    auto begin = [&](const FuzzFrom* from, ShadowOverlay& m) {
        if (from)
            for (const auto& w : from->words)
            {
                const uint32_t at = w.fromR3 ? (r3 + w.at) & ~3u : w.at;
                store(m, at, held(from, at, word(at)));
            }
    };
    for (const FuzzFrom& from : FuzzStarts(s.address))
    {
        ShadowOverlay m;
        begin(&from, m);
        PPCContext c = entry;
        std::vector<uint32_t> poisonReads;
        std::vector<ReadByte> read;
        if (!run(original, c, m, nullptr, nullptr, poisonReads, &read))
            continue;
        read.insert(read.end(), reads.begin(), reads.end()); // (the start's own words are in neither: they are written)
        starts.push_back(gather(read, &from));
    }
    // Changes that took a run somewhere new, and agreed, are kept (from r3, or as they are outside its structure) and
    // tried again under further changes: the way to a branch behind several conditions
    struct Change
    {
        uint32_t at, value;
        bool fromR3;
    };
    static std::mutex seedsLock;
    static std::unordered_map<uint64_t, std::vector<std::vector<Change>>> seeds;
    for (uint32_t n = 0; n < count; n++)
    {
        ShadowOverlay a, b;
        PPCContext ca = entry, cb = entry;
        std::string changes;
        std::vector<Change> made;
        const size_t startAt = next() % starts.size();
        const std::vector<uint32_t>& words = starts[startAt].words;
        const std::unordered_set<uint32_t>& bytes = starts[startAt].bytes;
        const FuzzFrom* const from = starts[startAt].from;
        const uint64_t seedsOf = uint64_t(startAt) << 32 | s.address;
        begin(from, a), begin(from, b);
        if (from)
            changes += " from start " + std::to_string(startAt);
        auto put = [&](uint32_t at, uint32_t v) {
            v = held(from, at, v);
            const bool inside = at - entry.r3.u32 < 0x4000;
            made.push_back({ inside ? at - entry.r3.u32 : at, v, inside });
            store(a, at, v), store(b, at, v);
            changes += " " + Hex(at, 8) + ":" + Hex(word(at), 8) + ">" + Hex(v, 8);
        };
        if (next() % 4)
        {
            std::lock_guard lock(seedsLock);
            if (auto it = seeds.find(seedsOf); it != seeds.end())
                for (const Change& change : std::vector<Change>(it->second[next() % it->second.size()]))
                    if (const uint32_t at = change.fromR3 ? entry.r3.u32 + change.at : change.at; std::binary_search(words.begin(), words.end(), at))
                        put(at, change.value);
        }
        if (next() % 16 == 0 && std::isnormal(entry.f1.f64)) // the first float it is given: a time step, a load
        {
            // (never 0: a rate over a time step of 0 makes the wheels' angle infinite, and the game's loop that brings it
            // back between -pi and pi never ends, nor does anything here end it)
            static constexpr double kBy[] = { 0.1, 0.5, 3.0, 10.0 };
            ca.f1.f64 = cb.f1.f64 = float(entry.f1.f64 * kBy[next() % 4]);
            changes += " f1";
        }
        for (uint32_t k = 1 + next() % 4; k; k--)
        {
            const uint32_t at = words[next() % words.size()], was = word(at);
            const uint32_t exponent = was >> 23 & 0xFF;
            if (at == threeWord)
                put(at, next() % 3);
            else if (exponent > 127 - 40 && exponent < 127 + 40 || was == 0 && next() % 2) // a float
            {
                static constexpr float kBy[] = { 0.0f, -1.0f, 0.5f, 2.0f, 0.1f, 10.0f, 0.9f, 1.1f, -0.3f, 100.0f, 0.01f, 1.01f };
                float v = std::bit_cast<float>(was);
                const uint32_t how = next() % 16;
                if (how < 12)
                    v = (v == 0.0f ? 1.0f : v) * kBy[how];
                else if (how < 14) // another value it read
                {
                    const uint32_t other = word(words[next() % words.size()]);
                    if ((other >> 23 & 0xFF) > 127 - 40 && (other >> 23 & 0xFF) < 127 + 40)
                        v = std::bit_cast<float>(other);
                }
                else
                    v = float(int32_t(next() % 2001) - 1000) * 0.002f;
                put(at, std::bit_cast<uint32_t>(v));
            }
            else if (was < 64) // a small integer or a flag
                put(at, next() % 10);
            else // bytes
            {
                static constexpr uint8_t kBytes[] = { 0, 1, 2, 4, 8, 0x10, 0x20, 0x40, 0x7F, 0x80, 0xC0, 0xFF };
                std::vector<uint32_t> of;
                for (uint32_t i = 0; i < 4; i++)
                    if (bytes.count(at + i))
                        of.push_back(i);
                const uint32_t shift = 24 - 8 * of[next() % of.size()];
                put(at, was & ~(0xFFu << shift) | uint32_t(kBytes[next() % 12]) << shift);
            }
        }
        std::vector<LiftSide> sides;
        uint64_t branches[LiftStats::kCoverWords] = {};
        s.fuzzed++;
        std::vector<uint32_t> poisonA, poisonB;
        if (!run(lifted, ca, a, &sides, branches, poisonA) || !run(original, cb, b, nullptr, nullptr, poisonB))
        {
            s.fuzzUnjudged++;
            continue;
        }
        auto value = [&](const ShadowOverlay& m, uint32_t at) { const uint8_t* p = m.get(at); return p ? *p : base[at]; };
        auto nanWord = [&](uint32_t at) {
            uint32_t x = 0, y = 0;
            for (uint32_t i = 0; i < 4; i++)
                x = x << 8 | value(a, (at & ~3u) + i), y = y << 8 | value(b, (at & ~3u) + i);
            auto isNan = [](uint32_t w) { return (w & 0x7FFFFFFFu) > 0x7F800000u; };
            return isNan(x) && isNan(y);
        };
        std::map<uint32_t, std::pair<uint32_t, uint32_t>> differ;
        for (const auto* m : { &a, &b })
            for (const auto& [at, v] : m->items())
                if (!dead(at) && value(a, at) != value(b, at) && !nanWord(at))
                {
                    uint32_t x = 0, y = 0;
                    for (uint32_t i = 0; i < 4; i++)
                        x = x << 8 | value(a, (at & ~3u) + i), y = y << 8 | value(b, (at & ~3u) + i);
                    differ[at & ~3u] = { y, x };
                }
        const bool ret = s.ret == LiftReturn::Int ? ca.r3.u32 == cb.r3.u32
                       : s.ret == LiftReturn::Float ? ca.f1.u64 == cb.f1.u64 || ca.f1.f64 != ca.f1.f64 && cb.f1.f64 != cb.f1.f64
                       : s.ret == LiftReturn::Vec ? !memcmp(ca.v1.u8, cb.v1.u8, 16) : true;
        // a stack slot read unwritten that the original writes (see dropsStackStore)
        static const bool stackNote = getenv("FM2_LIFT_STACK_NOTE") && atoi(getenv("FM2_LIFT_STACK_NOTE"));
        if (!stackNote && !poisonA.empty())
        {
            const std::unordered_set<uint32_t> also(poisonB.begin(), poisonB.end());
            for (uint32_t at : poisonA)
                if (!also.count(at) && b.count(at))
                {
                    differ[at & ~3u] = { 0, 0 };
                    break;
                }
        }
        if (differ.empty() && ret)
        {
            bool fresh = SidesAgreed(sides);
            for (int w = 0; w < LiftStats::kCoverWords; w++)
                fresh |= (branches[w] & ~s.covered[w].fetch_or(branches[w])) != 0;
            if (fresh && !made.empty())
            {
                std::lock_guard lock(seedsLock);
                auto& kept = seeds[seedsOf];
                if (kept.size() < 64)
                    kept.push_back(made);
                else
                    kept[next() % 64] = made;
            }
            continue;
        }
        if (++s.fuzzWrong <= 12)
        {
            std::string line;
            int k = 0;
            for (const auto& [at, v] : differ)
                if (++k <= 8)
                    line += " " + Hex(at, 8) + ":" + Hex(v.first, 8) + "/" + Hex(v.second, 8);
            Log("lift: %08X altered state differs: r3 %08X r4 %08X; changed%s; %zu words original/lifted%s%s", s.address, entry.r3.u32,
                entry.r4.u32, changes.c_str(), differ.size(), line.c_str(), ret ? "" : " and what it returns");
        }
    }
}
#endif

bool LiftInCheck()
{
    return t_depth > 0;
}

void Fm2LogStore(uint8_t* base, uint32_t addr, uint32_t size)
{
    if (!t_log)
        return;
    Logged e{ addr, size, {} };
    for (uint32_t i = 0; i < size; i++)
        e.old[i] = base[uint32_t(addr + i)];
    t_log->push_back(e);
}

uint64_t Fm2ShadowLoad(const uint8_t* base, uint32_t addr, uint32_t size)
{
    // a lifted run that waits on memory it wrote itself (into the overlay, where no other thread can change it)
    // would never finish: give up on it
    if (++t_shadowLoads > 2000000)
    {
        t_escapedBy = "spinning";
        throw ShadowEscape{};
    }
    uint64_t v = 0;
    for (uint32_t i = 0; i < size; i++)
    {
        const uint32_t a = addr + i;
        uint8_t b;
        if (const uint8_t* ov = t_overlay->get(a))
            b = *ov;
        else if (Poisoned(a))
        {
            b = t_poison;
            if (t_poisonReads)
                t_poisonReads->push_back(a);
        }
        else
            t_reads->push_back({ a, b = base[a] });
        v = v << 8 | b;
    }
    return v;
}

void Fm2ShadowRead(const uint8_t* base, uint32_t addr, void* out, uint32_t size)
{
    if (++t_shadowLoads > 2000000)
    {
        t_escapedBy = "spinning";
        throw ShadowEscape{};
    }
    uint8_t* o = static_cast<uint8_t*>(out);
    for (uint32_t i = 0; i < size; i++)
    {
        const uint32_t a = addr + i;
        if (const uint8_t* ov = t_overlay->get(a))
            o[i] = *ov;
        else if (Poisoned(a))
        {
            o[i] = t_poison;
            if (t_poisonReads)
                t_poisonReads->push_back(a);
        }
        else
            t_reads->push_back({ a, o[i] = base[a] });
    }
}

static void ShadowSizeGuard();

void Fm2NoteSetjmp(uint32_t buffer)
{
    if (g_fm2Shadow && t_jmpbufs)
        t_jmpbufs->push_back(buffer);
}

void Fm2CheckLongjmp(uint32_t buffer)
{
    if (g_fm2Shadow && (!t_jmpbufs || std::find(t_jmpbufs->begin(), t_jmpbufs->end(), buffer) == t_jmpbufs->end()))
    {
        t_escapedBy = "longjmp";
        throw ShadowEscape{};
    }
}

// FM2_LIFT_TRACE's store sequences (21 Dec): every store of the traced function's lifted run and of its twin, in
// order, so the trace shows where the two first part (a final overlay can't: 82665208's contact point lane)
struct SeqStore
{
    uint32_t addr, size;
    uint8_t bytes[16];
};
thread_local std::vector<SeqStore>* t_storeSeq = nullptr;
thread_local uint32_t t_seqSp = 0; // the traced call's sp: its dead stack (as the check's dead()) isn't recorded
static void SeqRecord(uint32_t addr, uint32_t size, const uint8_t* b)
{
    if (addr < t_seqSp + 0x60 && addr >= t_seqSp - 0x10000)
        return;
    if (t_storeSeq && t_storeSeq->size() < 4096)
    {
        SeqStore e{ addr, size, {} };
        memcpy(e.bytes, b, size < 16 ? size : 16);
        t_storeSeq->push_back(e);
    }
}

void Fm2ShadowWrite(uint32_t addr, const void* in, uint32_t size)
{
    ShadowSizeGuard();
    const uint8_t* b = static_cast<const uint8_t*>(in);
    SeqRecord(addr, size, b);
    for (uint32_t i = 0; i < size; i++)
        (*t_overlay)[addr + i] = b[i];
}

// a lifted run that writes this much (an overlay entry a byte) takes too long to check: given up, not kept
static void ShadowSizeGuard()
{
    if (t_overlay->size() > (1u << 20))
    {
        t_escapedBy = "big";
        throw ShadowEscape{};
    }
}

void Fm2ShadowStore(uint32_t addr, uint32_t size, uint64_t value)
{
    ShadowSizeGuard();
    if (t_storeSeq)
    {
        uint8_t b[8];
        for (uint32_t i = 0; i < size && i < 8; i++)
            b[i] = uint8_t(value >> (8 * (size - 1 - i)));
        SeqRecord(addr, size, b);
    }
    for (uint32_t i = 0; i < size; i++)
        (*t_overlay)[addr + i] = uint8_t(value >> (8 * (size - 1 - i)));
}

LiftStats::LiftStats(uint32_t a, LiftReturn r, uint32_t n, uint32_t o) : address(a), ret(r), branches(n), outs(o)
{
    next = g_all.load();
    while (!g_all.compare_exchange_weak(next, this))
        ;
}

void LiftRun(LiftStats& s, PPCContext& ctx, uint8_t* base, PPCFunc* original, PPCFunc* lifted)
{
    // inside a check: in its lifted run everything below runs as the original (against the overlay); in its
    // original run a lifted function is checked too, its stores going into the outer check's log as well (else
    // functions only ever called inside other checks, which can last a whole route, were never checked: 2,192)
    static const bool nested = !getenv("FM2_LIFT_NESTED") || atoi(getenv("FM2_LIFT_NESTED"));
    if (t_depth > 0 && (g_fm2Shadow || !g_fm2StoreLog || !nested))
    {
        original(ctx, base);
        return;
    }
    if (!LiftEnabled(s.address)) // bisecting: in a check run too, only the enabled ones are checked
    {
        original(ctx, base);
        return;
    }
    // FM2_LIFT_CHECK_DELAY=<seconds>: a check run runs everything as the original until then (2 Dec: race-now check runs
    // stalled on the loading screen more often the more functions were checked during the load; their point is the
    // race, and the load's functions are checked by the menu routes)
    if (LiftChecking())
    {
        static const double delay = getenv("FM2_LIFT_CHECK_DELAY") ? atof(getenv("FM2_LIFT_CHECK_DELAY")) : 0;
        static const auto t0 = std::chrono::steady_clock::now();
        if (delay > 0 && std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() < delay)
        {
            original(ctx, base);
            return;
        }
    }
    if (!LiftChecking())
    {
        if (DecompOff())
            original(ctx, base);
        else
        {
            const LiftArgs args(ctx); // (a bail after calls that store only in their own frame, or after UStores: lift.h)
            const size_t mark = lift::t_liftUndo.size();
            const uint32_t top = lift::t_liftTop;
            lift::t_liftTop = ctx.r1.u32;
            LiftRunLogged(ctx, base, lifted); // (a logged copy's abort is a bail here too: FM2_LIFT_ENABLE runs, bisect.py)
            lift::t_liftTop = top;
            if (!t_liftBail)
                lift::t_liftUndo.resize(mark);
            else // a branch no check ran: the original makes the call (nothing the caller sees was changed)
            {
                t_liftBail = false;
                lift::LiftUndoTo(base, mark);
                args.Restore(ctx);
                original(ctx, base);
            }
        }
        return;
    }
    // enough to judge a function; after that it runs as the original, so a check run keeps a playable speed
    // checked enough: 64 calls once every branch has been seen, else up to 1,024 waiting for the rest
    auto allCovered = [&s] {
        for (int w = 0; w < LiftStats::kCoverWords; w++)
        {
            const uint32_t lo = 64u * w;
            const uint64_t all = s.branches >= lo + 64 ? ~0ull : s.branches > lo ? (1ull << (s.branches - lo)) - 1 : 0;
            if ((s.covered[w] & all) != all)
                return false;
        }
        return true;
    };
    // (and a function whose lifted runs keep reaching imports isn't run lifted again: each costs a whole shadow run)
    static const uint32_t maxUnchecked = getenv("FM2_LIFT_UNCHECKED") ? uint32_t(atoi(getenv("FM2_LIFT_UNCHECKED"))) : 16;
    // FM2_LIFT_MAX_CALLS (default 1,024): the race routes raise it, since a function run every frame reaches 1,024
    // calls seconds into a race and a branch that first runs later (a spin, a wall) was never checked (2 Dec: 95 of 213
    // physics functions with an unchecked branch had hit the cap)
    static const uint32_t maxCalls = getenv("FM2_LIFT_MAX_CALLS") ? uint32_t(atoi(getenv("FM2_LIFT_MAX_CALLS"))) : 1024;
    // FM2_LIFT_RATE=<n>: about n checks a second of each function for the whole run, up to the cap, whatever branches have
    // run (22 Dec: a wheel function reaches 16,384 calls 2 s into a race, and one without branches stopped at 64, so
    // the readable model's clamps and ramps were only ever checked at the speeds of the start)
    static const uint32_t rate = getenv("FM2_LIFT_RATE") ? uint32_t(atoi(getenv("FM2_LIFT_RATE"))) : 0;
    if (rate && s.calls >= 64)
    {
        static const auto t0 = std::chrono::steady_clock::now();
        thread_local uint32_t random = 2463534242u;
        random ^= random << 13, random ^= random >> 17, random ^= random << 5;
        const uint32_t ms = uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
        if (ms >= s.windowEnds)
            s.windowEnds = ms + 150 + random % 100, s.windowCalls = 0; // (uneven, so it doesn't lock onto one car or wheel)
        if (s.windowCalls >= (rate + 4) / 5 || (random >> 16) % 8)
        {
            original(ctx, base);
            return;
        }
        s.windowCalls++;
    }
    if ((!rate && s.calls >= 64 && allCovered()) || s.calls >= maxCalls || s.big || s.escaped || s.unchecked >= maxUnchecked)
    {
        original(ctx, base);
        return;
    }
#ifndef FM2_STORE_LOG
    static bool said = (Log("lift: FM2_DECOMP_CHECK needs an FM2_STORE_LOG build; running the originals"), true);
    (void)said;
    original(ctx, base);
#else
    static std::once_flag once;
    std::call_once(once, [] { std::thread(Writer).detach(); });
    // A check that takes longer than FM2_LIFT_SLOW_MS (default 1000) is the last one for that function (what was
    // judged still counts): on 30 Nov a boot stalled ~50 s in checks, and the routes' tours ran out of time.
    struct SlowGuard
    {
        LiftStats& s;
        std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        ~SlowGuard()
        {
            static const double limit = getenv("FM2_LIFT_SLOW_MS") ? atof(getenv("FM2_LIFT_SLOW_MS")) : 1000.0;
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (limit > 0 && ms > limit)
            {
                Log("lift: %08X check took %.0f ms (call %u): no more checks of it", s.address, ms, uint32_t(s.calls));
                static const uint32_t cap = getenv("FM2_LIFT_MAX_CALLS") ? uint32_t(atoi(getenv("FM2_LIFT_MAX_CALLS"))) : 1024;
                if (s.calls < cap)
                    s.calls = cap;
            }
        }
    } slowGuard{ s };
    const uint32_t sp = ctx.r1.u32;
    const PPCContext entry = ctx; // for the original's own run against an overlay (the twin)
    std::vector<Logged>* const outerLog = t_log; // the check this one is inside, if any
    const bool outerLogging = g_fm2StoreLog;
    static const uint32_t poisonDepth =
        getenv("FM2_LIFT_POISON") ? uint32_t(strtoul(getenv("FM2_LIFT_POISON"), nullptr, 0)) : 0x8000;
    const uint32_t outerPoisonLo = t_poisonLo, outerPoisonHi = t_poisonHi;
    const uint32_t outerSaveLo = t_saveLo, outerSaveHi = t_saveHi;
    const uint8_t outerPoison = t_poison;
    // chosen once for both runs: s.calls is shared, and another thread's check of the same function can move it on
    // between the lifted run and the twin (20 Dec: 8265DC68's lane 3, a straight copy of an unwritten stack slot,
    // "differed" as one call's pattern against the next's, A7/00 and 58/A7)
    const uint8_t poison = kPoisons[s.calls % 3];
    t_poison = poison;
    static const bool poisonSave = !getenv("FM2_LIFT_POISON_SAVE") || atoi(getenv("FM2_LIFT_POISON_SAVE"));
    if (poisonDepth)
        t_poisonLo = sp - (poisonDepth == 1 ? 0x8000 : poisonDepth), t_poisonHi = sp;
    if (poisonDepth && poisonSave)
        t_saveLo = sp + 0x10, t_saveHi = sp + 0x50;

    // the lifted version, against the overlay
    t_depth++;
    g_fm2StoreLog = false;
    ShadowOverlay overlay;
    std::vector<ReadByte> reads;
    std::vector<uint32_t> jmpbufs;
    t_overlay = &overlay;
    t_reads = &reads;
    t_jmpbufs = &jmpbufs;
    g_fm2Shadow = true;
    PPCContext c = ctx;
    t_shadowLoads = 0;
    t_escapedBy = "a fault"; // unless an escape says otherwise
    uint64_t branches[LiftStats::kCoverWords] = {};
    t_liftBranches = branches;
    std::vector<LiftSide> sides, *const outerSides = t_liftSides;
    t_liftSides = &sides;
    t_liftBail = false;
    std::vector<uint32_t> liftPoisonReads;
    t_poisonReads = &liftPoisonReads;
    static const uint32_t traceSeq = getenv("FM2_LIFT_TRACE") ? uint32_t(strtoul(getenv("FM2_LIFT_TRACE"), nullptr, 16)) : 0;
    std::vector<SeqStore> liftSeq, twinSeq;
    const bool seq = traceSeq == s.address && s.wrong < 2;
    if (seq)
        t_storeSeq = &liftSeq, t_seqSp = sp;
    bool escaped = !RunShadow(lifted, c, base);
    t_storeSeq = nullptr;
    t_poisonReads = nullptr;
    if (!escaped && t_liftBail) // (a kept build's LIFT_BAIL in a check run: that call isn't judged)
    {
        t_liftBail = false;
        escaped = true;
        t_escapedBy = "a branch no check ran";
    }
    t_liftBranches = nullptr;
    t_liftSides = outerSides;
    g_fm2Shadow = false;
    g_fm2StoreLog = outerLogging;
    t_overlay = nullptr;
    t_reads = nullptr;
    t_jmpbufs = nullptr;
    const uint32_t poisonLo = t_poisonLo, poisonHi = t_poisonHi;
    const uint32_t saveLo = t_saveLo, saveHi = t_saveHi;
    t_poisonLo = outerPoisonLo, t_poisonHi = outerPoisonHi;
    t_saveLo = outerSaveLo, t_saveHi = outerSaveHi;
    t_poison = outerPoison;
    // The twin: the original against an overlay of its own, straight after. Both runs read nearly the same memory,
    // so another thread's writes (audio, streaming) no longer read as the lifted function's doing, and what each read
    // says whether the two saw the same inputs. If the original's run can't be followed (an import, a hook) the check
    // falls back to comparing with the original's real run below. FM2_LIFT_TWIN=0: always that.
    static const bool useTwin = !getenv("FM2_LIFT_TWIN") || atoi(getenv("FM2_LIFT_TWIN"));
    ShadowOverlay twinOverlay;
    std::unordered_map<uint32_t, uint8_t> twinBefore;
    std::vector<ReadByte> twinReads;
    std::vector<uint32_t> twinPoisonReads;
    PPCContext o = entry;
    bool twin = false;
    bool twinRan = false;
    auto runTwin = [&] {
        twinRan = true;
        std::vector<uint32_t> twinJmpbufs;
        const bool logging = g_fm2StoreLog;
        g_fm2StoreLog = false;
        t_overlay = &twinOverlay;
        t_reads = &twinReads;
        t_jmpbufs = &twinJmpbufs;
        t_poisonLo = poisonLo, t_poisonHi = poisonHi;
        t_saveLo = saveLo, t_saveHi = saveHi;
        t_poison = poison;
        t_poisonReads = &twinPoisonReads;
        g_fm2Shadow = true;
        t_shadowLoads = 0;
        t_escapedBy = "a fault";
        if (seq)
            t_storeSeq = &twinSeq;
        twin = RunShadow(original, o, base);
        t_storeSeq = nullptr;
        g_fm2Shadow = false;
        t_poisonReads = nullptr;
        t_poisonLo = outerPoisonLo, t_poisonHi = outerPoisonHi;
        t_saveLo = outerSaveLo, t_saveHi = outerSaveHi;
        t_poison = outerPoison;
        g_fm2StoreLog = logging;
        t_overlay = nullptr;
        t_reads = nullptr;
        t_jmpbufs = nullptr;
        // what was there before, where only one of the two wrote (the real original is about to change it)
        if (twin)
        {
            for (const auto& [a, v] : overlay.items())
                if (!twinOverlay.count(a))
                    twinBefore.emplace(a, base[a]);
            for (const auto& [a, v] : twinOverlay.items())
                if (!overlay.count(a))
                    twinBefore.emplace(a, base[a]);
        }
    };

    // A stack slot below the frame that the lifted run read without having written it (so it read the pattern),
    // where the original's run wrote it first: a store the lifted code drops, such as a stack argument Ghidra's C
    // leaves out (82774DA0). Wrong whatever the run did with it: with a pattern a flag can still look right, or send
    // the run down a path into an import that can't be followed
    auto dropsStackStore = [&]() -> uint32_t {
        if (liftPoisonReads.empty() || !twinRan)
            return 0;
        std::unordered_set<uint32_t> twinRead(twinPoisonReads.begin(), twinPoisonReads.end());
        for (uint32_t a : liftPoisonReads)
            if (!twinRead.count(a) && twinOverlay.count(a))
                return a;
        return 0;
    };
    auto stackWrong = [&](uint32_t a) {
        uint8_t none = 0;
        s.what.compare_exchange_strong(none, 4);
        if (++s.wrong <= 3)
            Log("lift: %08X differs (stack): reads %08X (sp-0x%X) unwritten, which the original writes (%02X)", s.address,
                a, sp - a, twinOverlay[a]);
    };
    if (!escaped && useTwin)
        runTwin();

    if (escaped)
    {
        // why, and where it faulted, before the original runs: lifted functions it calls start checks of their own,
        // which reset these (escapes at imports were taken for faults, and their functions left out)
        const char* const why = t_escapedBy;
        const uint32_t faultCode = t_faultCode;
        const uint64_t faultRip = t_faultRip, faultAddress = t_faultAddress;
        const std::string threw = t_cppException ? t_cppException : "";
        if (!liftPoisonReads.empty() && useTwin)
            runTwin();
        t_depth--;
        const uint32_t dropped = dropsStackStore();
        original(ctx, base);
        s.escapedBy = why;
        s.calls++;
        if (dropped)
        {
            stackWrong(dropped);
            return;
        }
        // a fault or a run that spun: wrong, or not checkable, so not kept. An import or a hook only means this
        // call couldn't be followed: live, the lifted code calls it for real, and the paths that lead there have
        // to pass in calls that don't reach it (the branches this one ran don't count)
        if (!strcmp(why, "big"))
            s.big = true;
        else if (!strcmp(why, "a fault") || !strcmp(why, "spinning"))
        {
            if (!s.escaped && !strcmp(why, "a fault"))
            {
                // where: the host address as an offset in the exe (llvm-symbolizer), the guest address it touched
                const uint64_t image = uint64_t(GetModuleHandleA(nullptr));
                if (!threw.empty())
                    Log("lift: %08X threw: %s", s.address, threw.c_str());
                else
                    Log("lift: %08X faulted: code %08X at exe+%llX, address %llX (guest %08llX)", s.address, faultCode,
                        (unsigned long long)(faultRip - image), (unsigned long long)faultAddress,
                        (unsigned long long)(faultAddress - uint64_t(base)));
            }
            s.escaped = true;
        }
        else
            s.unchecked++;
        return;
    }

    // the original, for real
    std::vector<Logged> log;
    t_log = &log;
    g_fm2StoreLog = true;
    original(ctx, base);
    g_fm2StoreLog = outerLogging;
    t_log = outerLog;
    if (outerLog)
        outerLog->insert(outerLog->end(), log.begin(), log.end());
    t_depth--;

    // FM2_LIFT_STACK_NOTE=1 (the readable model, 22 Dec): only a note in the log, and the results are compared all the
    // same. The model's functions leave other things on the stack than the game's, and game functions they call load
    // whole vectors with a lane nobody set; the poison there differs from the original's leftovers, so a value that
    // matters shows in the results
    static const bool stackNote = getenv("FM2_LIFT_STACK_NOTE") && atoi(getenv("FM2_LIFT_STACK_NOTE"));
    if (const uint32_t dropped = dropsStackStore())
    {
        if (!stackNote)
        {
            stackWrong(dropped);
            s.calls++;
            return;
        }
        static std::atomic<uint32_t> notes{ 0 };
        if (notes++ < 40)
            Log("lift: %08X note: reads %08X (sp-0x%X) unwritten, which the original writes", s.address, dropped, sp - dropped);
    }
    // dead on return: the stack below r1, and the parameter save area above it, which is the callee's to use
    // nor the words FM2_LIFT_UNUSED lists, from the function's r3 (UnusedWord)
    const uint32_t r3 = entry.r3.u32;
    auto dead = [sp, r3](uint32_t a) { return (a < sp + 0x60 && a >= sp - 0x10000) || UnusedWord(a - r3); };
    bool memSame = true;
    uint32_t at = 0, was = 0, now = 0; // the first difference, for the log
    if (twin)
    {
        // the two runs read different values somewhere (another thread wrote in between, or during one run):
        // their inputs differed, so the call isn't judged
        std::unordered_map<uint32_t, uint8_t> seen;
        for (const std::vector<ReadByte>* rs : { &reads, &twinReads })
            for (const ReadByte& r : *rs)
                if (auto [it, fresh] = seen.emplace(r.addr, r.value); !fresh && it->second != r.value)
                {
                    s.raced++;
                    s.calls++;
                    return;
                }
        auto value = [&](const ShadowOverlay& m, uint32_t a) {
            if (const uint8_t* ov = m.get(a))
                return *ov;
            auto r = seen.find(a);
            return r != seen.end() ? r->second : twinBefore[a];
        };
        // a NaN in both runs' aligned word isn't a difference here either (see nanWord below; 20 Dec: 8266A7D0's lane 3,
        // x86's default NaN 0xFFC00000 in the original's twin against 0x7FC00000, on 10,223 of 16,384 calls)
        static const bool twinNanEqual = !getenv("FM2_LIFT_NAN_STRICT");
        auto twinNanWord = [&](uint32_t a) {
            const uint32_t w = a & ~3u;
            uint32_t lw = 0, rw = 0;
            for (uint32_t i = 0; i < 4; i++)
                lw = lw << 8 | value(overlay, w + i), rw = rw << 8 | value(twinOverlay, w + i);
            auto isNan = [](uint32_t x) { return (x & 0x7F800000u) == 0x7F800000u && (x & 0x007FFFFFu) != 0; };
            return isNan(lw) && isNan(rw);
        };
        for (const auto* m : { &overlay, &twinOverlay })
        {
            for (const auto& [a, v] : m->items())
                if (!dead(a) && value(overlay, a) != value(twinOverlay, a) && !(twinNanEqual && twinNanWord(a)))
                {
                    memSame = false, at = a, was = value(twinOverlay, a), now = value(overlay, a);
                    break;
                }
            if (!memSame)
                break;
        }
        if (!memSame && s.wrong < 3) // every word that differs, not only the first
        {
            std::map<uint32_t, int> words;
            for (const auto* m : { &overlay, &twinOverlay })
                for (const auto& [a, v] : m->items())
                    if (!dead(a) && value(overlay, a) != value(twinOverlay, a) && !(twinNanEqual && twinNanWord(a)))
                        words[a & ~3u] = 1;
            std::string line;
            int n = 0;
            for (const auto& [w, one] : words)
                if (++n <= 240)
                    line += " " + Hex(w, 8);
            const auto other = std::count_if(words.begin(), words.end(), [](const auto& w) { return (w.first & 15) != 12; }); // (12: a vector's unused lane)
            Log("lift: %08X words that differ (%zu, %d not a fourth lane):%s", s.address, words.size(), int(other), line.c_str());
        }
    }
    else
    {
        // a byte of an aligned word that is a NaN in both runs isn't a difference: only the NaN's sign or payload
        // differs (826688D0's lane 3, 0xFFC00000 / 0x7FC00000: x86's default NaN in the recompiled code against a
        // NaN the lifted code carried from another input, 10 Dec); a NaN against a number still differs
        auto nanWord = [&](uint32_t a) {
            const uint32_t w = a & ~3u;
            uint32_t lw = 0, rw = 0;
            for (uint32_t i = 0; i < 4; i++)
            {
                const uint8_t* ov = overlay.get(w + i);
                lw = lw << 8 | (ov ? *ov : base[w + i]);
                rw = rw << 8 | base[w + i];
            }
            auto isNan = [](uint32_t x) { return (x & 0x7F800000u) == 0x7F800000u && (x & 0x007FFFFFu) != 0; };
            return isNan(lw) && isNan(rw);
        };
        static const bool nanEqual = !getenv("FM2_LIFT_NAN_STRICT");
        for (const auto& [a, v] : overlay.items())
            if (!dead(a) && base[a] != v && !(nanEqual && nanWord(a)))
            {
                memSame = false, at = a, was = base[a], now = v;
                break;
            }
    }
    if (memSame && !twin)
    {
        // stored by the original only: it must have left the value from before its first store there
        std::unordered_map<uint32_t, uint8_t> before;
        for (const Logged& e : log)
            for (uint32_t i = 0; i < e.size; i++)
                before.emplace(e.addr + i, e.old[i]);
        for (const auto& [a, old] : before)
            if (!dead(a) && !overlay.count(a) && base[a] != old)
            {
                memSame = false, at = a, was = base[a], now = old;
                break;
            }
    }
    bool retSame = true;
    const PPCContext& ref = twin ? o : ctx; // the original's registers: its twin run's, else its real run's
    if (s.ret == LiftReturn::Int)
        retSame = ref.r3.u32 == c.r3.u32;
    else if (s.ret == LiftReturn::Float)
        retSame = ref.f1.u64 == c.f1.u64;
    else if (s.ret == LiftReturn::Vec)
        retSame = !memcmp(ref.v1.u8, c.v1.u8, 16);
    else if (ref.r3.u32 != c.r3.u32)
        s.voidR3++;
    // registers a caller reads after the call, which the lifted code has to leave as the original does (with
    // link-time code generation a caller can know a callee leaves r4 or f2 set; the menus froze on one)
    int outDiff = -1;
    uint64_t outWas = 0, outNow = 0;
    for (int i = 0; i < 21 && outDiff < 0; i++)
        if (s.outs >> i & 1)
        {
            static PPCRegister PPCContext::* const regs[21] = { &PPCContext::r3, &PPCContext::r4, &PPCContext::r5,
                &PPCContext::r6, &PPCContext::r7, &PPCContext::r8, &PPCContext::r9, &PPCContext::r10, &PPCContext::f1,
                &PPCContext::f2, &PPCContext::f3, &PPCContext::f4, &PPCContext::f5, &PPCContext::f6, &PPCContext::f7,
                &PPCContext::f8, &PPCContext::f9, &PPCContext::f10, &PPCContext::f11, &PPCContext::f12, &PPCContext::f13 };
            const bool same = (ref.*regs[i]).u64 == (c.*regs[i]).u64;
            if (!same)
                outDiff = i, outWas = (ref.*regs[i]).u64, outNow = (c.*regs[i]).u64;
        }
    if (outDiff >= 0)
        retSame = false;
    // FM2_LIFT_TRACE=<hex address>: everything a check of that function compared, the first few times it differs
    static const uint32_t trace = getenv("FM2_LIFT_TRACE") ? uint32_t(strtoul(getenv("FM2_LIFT_TRACE"), nullptr, 16)) : 0;
    if (trace == s.address && !memSame && s.wrong < 2)
    {
        const auto items = overlay.items();
        std::map<uint32_t, uint8_t> sorted(items.begin(), items.end());
        std::string line;
        // (lifted/twin/real: the twin's value is what the check compared against, 21 Dec; "--" where it didn't store)
        for (const auto& [a, v] : sorted)
            if (!dead(a))
            {
                const uint8_t* tw = twin ? twinOverlay.get(a) : nullptr;
                line += Hex(a, 8) + "=" + Hex(v, 2) + "/" + (tw ? Hex(*tw, 2) : std::string("--")) + "/" + Hex(base[a], 2) + " ";
            }
        Log("lift trace %08X: overlay (lifted/twin/real) %s", s.address, line.c_str());
        line.clear();
        for (const Logged& e : log)
            if (!dead(e.addr))
                line += Hex(e.addr, 8) + ":" + std::to_string(e.size) + " ";
        Log("lift trace %08X: original stored %s", s.address, line.c_str());
        // the two store sequences from where they first part (address, size or bytes), 12 of each
        size_t k = 0;
        auto same = [](const SeqStore& x, const SeqStore& y) {
            return x.addr == y.addr && x.size == y.size && !memcmp(x.bytes, y.bytes, x.size < 16 ? x.size : 16);
        };
        while (k < liftSeq.size() && k < twinSeq.size() && same(liftSeq[k], twinSeq[k]))
            k++;
        auto dump = [](const std::vector<SeqStore>& v, size_t from) {
            std::string out;
            for (size_t i = from; i < v.size() && i < from + 12; i++)
            {
                out += Hex(v[i].addr, 8) + ":";
                for (uint32_t j = 0; j < v[i].size && j < 16; j++)
                    out += Hex(v[i].bytes[j], 2);
                out += " ";
            }
            return out;
        };
        Log("lift trace %08X: stores part at #%zu of %zu/%zu; lifted %s", s.address, k, liftSeq.size(), twinSeq.size(), dump(liftSeq, k).c_str());
        Log("lift trace %08X: twin from #%zu: %s", s.address, k, dump(twinSeq, k).c_str());
        // and what each run stored around its writes to the byte that differs, which tells the function that wrote it
        for (const auto* v : { &liftSeq, &twinSeq })
            for (size_t i = 0, n = 0; i < v->size() && n < 4; i++)
                if (at - (*v)[i].addr < (*v)[i].size)
                    n++, Log("lift trace %08X: %s wrote it at #%zu: %s", s.address, v == &liftSeq ? "lifted" : "twin", i,
                             dump(*v, i < 6 ? 0 : i - 6).c_str());
        // the bytes outside the dead stack that only one run read, or read as another value (the two read in
        // different orders, so as sets), as runs of addresses
        auto setOf = [&](const std::vector<ReadByte>& rs) {
            std::map<uint32_t, uint8_t> m;
            for (const ReadByte& r : rs)
                if (!dead(r.addr))
                    m.emplace(r.addr, r.value);
            return m;
        };
        const auto lm = setOf(reads), tm = setOf(twinReads);
        auto only = [](const std::map<uint32_t, uint8_t>& a, const std::map<uint32_t, uint8_t>& b) {
            std::string out;
            uint32_t prev = 0;
            int n = 0;
            for (const auto& [ad, v] : a)
            {
                auto it = b.find(ad);
                if (it != b.end() && it->second == v)
                    continue;
                if (ad != prev + 1)
                {
                    if (++n > 24)
                        break;
                    out += " " + Hex(ad, 8) + ":";
                }
                out += Hex(v, 2);
                prev = ad;
            }
            return out;
        };
        Log("lift trace %08X: read by the lifted run only (or other values):%s", s.address, only(lm, tm).c_str());
        Log("lift trace %08X: read by the twin only (or other values):%s", s.address, only(tm, lm).c_str());
    }
    if (!(memSame && retSame) && !twin)
    {
        // another thread changed memory the lifted run read, between its read and the end of the original (both
        // ran on what they found): the inputs differed, so the results can too. The value the original found
        // where it stored is the one from before its first store
        std::unordered_map<uint32_t, uint8_t> first;
        for (const Logged& e : log)
            for (uint32_t i = 0; i < e.size; i++)
                first.emplace(e.addr + i, e.old[i]);
        for (const ReadByte& r : reads)
        {
            auto it = first.find(r.addr);
            if ((it != first.end() ? it->second : base[r.addr]) != r.value)
            {
                s.raced++;
                s.calls++;
                return;
            }
        }
    }
    if (!(memSame && retSame))
    {
        uint8_t none = 0;
        s.what.compare_exchange_strong(none, !memSame ? 1 : outDiff >= 0 ? 3 : 2);
        if (++s.wrong <= 3 && memSame && outDiff >= 0)
            Log("lift: %08X differs (%s%d, which a caller reads): original %016llX lifted %016llX", s.address, outDiff < 8 ? "r" : "f",
                outDiff < 8 ? outDiff + 3 : outDiff - 7, (unsigned long long)outWas, (unsigned long long)outNow);
        else if (s.wrong <= 3 && memSame && s.ret == LiftReturn::Vec)
        {
            uint32_t ow[4], lw[4]; // (lanes as the u32 view stores them: lane 0 last)
            memcpy(ow, ref.v1.u8, 16), memcpy(lw, c.v1.u8, 16);
            Log("lift: %08X differs (return register v1): original %08X %08X %08X %08X lifted %08X %08X %08X %08X", s.address,
                ow[3], ow[2], ow[1], ow[0], lw[3], lw[2], lw[1], lw[0]);
        }
        else if (s.wrong <= 3)
            Log("lift: %08X differs (%s): at %08X original %02X lifted %02X; r3 %08X / %08X, f1 %g / %g; sp %08X",
                s.address, memSame ? "return register" : "memory", at, was, now, ref.r3.u32, c.r3.u32, ref.f1.f64, c.f1.f64, sp);
    }
    if (memSame && retSame)
    {
        for (int w = 0; w < LiftStats::kCoverWords; w++)
            s.covered[w] |= branches[w];
        SidesAgreed(sides);
        static const uint32_t fuzz = getenv("FM2_LIFT_FUZZ") ? uint32_t(atoi(getenv("FM2_LIFT_FUZZ"))) : 0;
        if (fuzz && twin && overlay.size() < 65536)
        {
            t_depth++;
            FuzzRun(s, entry, base, original, lifted, sp, reads, fuzz);
            t_depth--;
        }
    }
    s.calls++;
    // a function that writes this much is slow to check (an overlay entry a byte): it isn't checked again, and
    // lift.py doesn't keep it
    if (overlay.size() > 65536 || log.size() > 16384)
        s.big = true;
#endif
}
