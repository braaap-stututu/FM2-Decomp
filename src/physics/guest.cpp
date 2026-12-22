// The check build's record of which sides of the model's selects checked calls have taken (mathf.h).
#include "physics/mathf.h"

#ifdef FM2_STORE_LOG
#include <atomic>
#include <cstring>

#include "log.h"

namespace physics
{
// open addressing by place; an entry is its key and two bits, one a side
static std::atomic<uint64_t> g_seen[4096];

static bool Agreed(const LiftSide& side)
{
    const uint64_t bit = side.first ? 1 : 2;
    const bool fresh = !(g_seen[side.slot].fetch_or(bit) & bit);
    if (fresh)
        Log("model side: %s:%u:%u part %d %s", side.file, side.line, side.column, side.part, side.first ? "first" : "second");
    return fresh;
}

void NoteSide(const Place& at, int part, bool first)
{
    if (!t_liftSides)
        return;
    const char* const slash = std::strrchr(at.file_name(), '/');
    const char* const back = std::strrchr(at.file_name(), '\\');
    const char* const file = std::max({ at.file_name(), slash ? slash + 1 : nullptr, back ? back + 1 : nullptr });
    uint64_t name = 5381;
    for (const char* c = file; *c; c++)
        name = name * 33 + uint8_t(*c);
    const uint64_t key = ((name & 0xFFFFFF) << 32 | uint64_t(at.line() & 0xFFFF) << 16 | (at.column() & 0xFFF) << 4 | uint32_t(part)) << 2;
    for (uint32_t i = uint32_t((key * 0x9E3779B97F4A7C15ull) >> 52), n = 0; n < 4096; i = (i + 1) & 4095, n++)
    {
        uint64_t was = g_seen[i].load(std::memory_order_relaxed);
        if (!was && g_seen[i].compare_exchange_strong(was, key))
            was = key;
        if ((was & ~3ull) != key)
            continue;
        if (!(was & (first ? 1 : 2)))
        {
            g_liftSideAgreed = Agreed;
            t_liftSides->push_back({ i, uint32_t(at.line()), uint32_t(at.column()), file, part, first });
        }
        return;
    }
}
} // namespace physics
#endif
