#pragma once
// The tick profiler: the game-thread tick's time and memory reads by stage, logged once a minute as one TICK line.
//
// A stage is a block of the tick (Clock::enter with the block's name: "provider", "map", "help") or one feature's call
// inside a block (Runtime::runFeature; the tick's table in mod_runtime_tick.cpp names both): the call is a stage of its
// own, named by its text up to "(" ("tickSpawners"), and the block's stage goes on after it. A block's own stage keeps only the time
// between its features. Every value is per tick: the segments of a stage within one tick (a block resumed after each
// of its features, "start" entered three times) add up to one sample, so "avg" is the average tick that ran the stage.
//
//     TICK slow stages over 60 s: NAME max X ms avg Y ms Z reads; NAME max ...
//
// lists the stages whose slowest tick took over 1 ms, the most total time first; X and Y are milliseconds per tick,
// Z the average memory reads (discovery.h Sampler::reads) per tick. Game thread only (the tick holds the runtime lock).
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace mod::tickstages {

// The stage's name in the TICK line: a feature call's text up to "(" ("tickSpawners(now)" -> "tickSpawners").
inline std::string label(const char* name) {
    if (!name) return {};
#ifdef MUTANT_TICKSTAGES_FULL_CALL
    return name;
#else
    const char* end = std::strchr(name, '(');
    return end ? std::string(name, size_t(end - name)) : std::string(name);
#endif
}

struct Clock {
    struct Stat { uint64_t n = 0, total = 0, max = 0, reads = 0; };
    const char* name = nullptr;          // the stage running now (a string literal; rows are found by its address)
    uint64_t at = 0, since = 0, readsAt = 0;
    const uint64_t* reads = nullptr;     // the sampler's read counter, when there is a sampler
    std::vector<std::string> names;      // one row per stage name (two literals with one name are one stage)
    std::vector<Stat> stats, now;        // whole ticks folded in by tick(); the tick in progress
    std::unordered_map<const char*, size_t> rows;
    uint64_t worst = 0, hitchAt = 0; const std::string* worstName = nullptr;   // of the tick just folded in (valid until the next stage)

    size_t row(const char* n) {
        auto it = rows.find(n);
        if (it != rows.end()) return it->second;
        const auto l = label(n);
        size_t i = size_t(std::find(names.begin(), names.end(), l) - names.begin());
        if (i == names.size()) { names.push_back(l); stats.emplace_back(); now.emplace_back(); }
        return rows[n] = i;
    }
    // The time since the last enter goes to the stage that was running; `next` runs from `us` on.
    void enter(const char* next, uint64_t us) {
        const uint64_t r = reads ? *reads : 0;
        if (name && us >= at) { auto& t = now[row(name)]; t.n = 1; t.total += us - at; t.reads += r - readsAt; }
        name = next; at = us; readsAt = r;
        if (!since) since = us;
    }
    // A new tick starts with stage `first`: the tick before is folded in, one sample per stage it ran.
    void tick(const char* first, uint64_t us) {
        enter(first, us);
        worst = 0; worstName = nullptr;
        for (size_t i = 0; i < now.size(); ++i) {
            if (!now[i].n) continue;
            if (now[i].total > worst && names[i] != "idle") { worst = now[i].total; worstName = &names[i]; }
            auto& t = stats[i]; ++t.n; t.total += now[i].total; t.max = std::max(t.max, now[i].total); t.reads += now[i].reads;
            now[i] = {};
        }
    }
    // The slowest stage of the tick just folded in, when it took `fromUs` or more: what the player feels as a hitch. "" else, and for
    // `quietUs` after a line. "idle" is the time between ticks.
    std::string hitch(uint64_t us, uint64_t fromUs = 25000, uint64_t quietUs = 5000000) {
        if (!worstName || worst < fromUs || (hitchAt && us - hitchAt < quietUs)) return {};
        hitchAt = us;
        std::ostringstream o; o << std::fixed << std::setprecision(1) << "TICK hitch: " << *worstName << " took " << worst / 1000. << " ms\n";
        return o.str();
    }
    // A feature's call as a stage of its own; returns the stage to resume after it (end).
    const char* begin(const char* call, uint64_t us) { const char* outer = name; enter(call, us); return outer; }
    void end(const char* outer, uint64_t us) {
#ifndef MUTANT_TICKSTAGES_NO_RESUME
        enter(outer, us);
#else
        (void)outer; (void)us;
#endif
    }
    // Once `windowUs` has passed since the last report: the line (with its newline) of the stages whose slowest tick
    // took over `slowUs`, or "" when none did; the counts start again. Before that: "".
    std::string report(uint64_t us, uint64_t windowUs = 60000000, uint64_t slowUs = 1000) {
        if (!since || us < since || us - since < windowUs) return {};
        std::vector<size_t> order;
        for (size_t i = 0; i < stats.size(); ++i) order.push_back(i);
#ifndef MUTANT_TICKSTAGES_BY_NAME
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return stats[a].total > stats[b].total; });
#else
        std::sort(order.begin(), order.end(), [&](size_t a, size_t b) { return names[a] < names[b]; });
#endif
        std::ostringstream o; bool any = false;
        o << std::fixed << std::setprecision(2) << "TICK slow stages over 60 s:";
        for (size_t i : order) {
            const auto& t = stats[i];
            if (!t.n || t.max <= slowUs) continue;
            any = true;
            o << ' ' << names[i] << " max " << t.max / 1000. << " ms avg " << double(t.total) / t.n / 1000. << " ms " << double(t.reads) / t.n << " reads;";
        }
        for (auto& t : stats) t = {};
        since = us;
        return any ? o.str() + "\n" : std::string();
    }
};

}  // namespace mod::tickstages
