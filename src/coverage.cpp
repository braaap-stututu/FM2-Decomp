// FM2_COVERAGE builds (cmake -DFM2_COVERAGE=ON): every recompiled function records the first time it runs (see
// src/ppc_hooks.h), and the list is written to out/coverage.tsv every 2 s: address, milliseconds since start,
// host thread. tools/decomp/coverage.py sizes and sorts it. Functions our hooks replace without calling the
// original never show up; they're ours already.
#ifdef FM2_COVERAGE
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

#include "log.h"

namespace
{
struct Hit
{
    uint32_t address, ms, thread;
};

std::mutex g_lock;
std::vector<Hit> g_hits;
const auto g_start = std::chrono::steady_clock::now();

void Writer()
{
    const char* path = getenv("FM2_COVERAGE_FILE");
    if (!path)
        path = "out/coverage.tsv";
    size_t written = 0;
    for (;;)
    {
        std::this_thread::sleep_for(std::chrono::seconds(2));
        std::vector<Hit> copy;
        {
            std::lock_guard<std::mutex> hold(g_lock);
            if (g_hits.size() == written)
                continue;
            copy = g_hits;
        }
        const std::string tmp = std::string(path) + ".tmp";
        if (FILE* f = fopen(tmp.c_str(), "w"))
        {
            for (const Hit& h : copy)
                fprintf(f, "%08X\t%u\t%u\n", h.address, h.ms, h.thread);
            fclose(f);
            MoveFileExA(tmp.c_str(), path, MOVEFILE_REPLACE_EXISTING);
            written = copy.size();
        }
    }
}
} // namespace

volatile int g_fm2TraceOn = 0;

namespace
{
struct TraceHit
{
    const char* func;
    uint32_t thread;
};
constexpr size_t kTraceMax = 8u << 20;
TraceHit* g_trace;
std::atomic<size_t> g_traceN{0};

void TraceWindow()
{
    const char* at = getenv("FM2_CALLTRACE_AT");
    const uint32_t ms = getenv("FM2_CALLTRACE_MS") ? uint32_t(atoi(getenv("FM2_CALLTRACE_MS"))) : 30;
    const char* path = getenv("FM2_CALLTRACE_FILE") ? getenv("FM2_CALLTRACE_FILE") : "out/calltrace.tsv";
    g_trace = new TraceHit[kTraceMax];
    std::this_thread::sleep_until(g_start + std::chrono::milliseconds(atoi(at)));
    g_fm2TraceOn = 1;
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    g_fm2TraceOn = 0;
    std::this_thread::sleep_for(std::chrono::milliseconds(200));  // (calls already past the flag)
    const size_t n = std::min(g_traceN.load(), kTraceMax);
    if (FILE* f = fopen(path, "w"))
    {
        for (size_t i = 0; i < n; ++i)
            if (const char* p = g_trace[i].func ? strstr(g_trace[i].func, "sub_") : nullptr)
                fprintf(f, "%s\t%u\n", p + 4, g_trace[i].thread);
        fclose(f);
    }
    Log("coverage: call trace, %zu calls in %u ms -> %s", n, ms, path);
}

const bool g_traceStarted = [] {
    if (getenv("FM2_CALLTRACE_AT"))
        std::thread(TraceWindow).detach();
    return true;
}();
} // namespace

void Fm2Trace(const char* func)
{
    const size_t i = g_traceN.fetch_add(1, std::memory_order_relaxed);
    if (i < kTraceMax && g_trace)
        g_trace[i] = {func, uint32_t(GetCurrentThreadId())};
}

void Fm2Cover(const char* func)
{
    const char* p = strstr(func, "sub_");
    if (!p)
        return;
    const uint32_t address = uint32_t(strtoul(p + 4, nullptr, 16));
    const uint32_t ms = uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - g_start).count());
    static std::once_flag once;
    std::call_once(once, [] {
        Log("coverage: recording the recompiled functions that run");
        std::thread(Writer).detach();
    });
    std::lock_guard<std::mutex> hold(g_lock);
    g_hits.push_back({address, ms, GetCurrentThreadId()});
}
#endif
