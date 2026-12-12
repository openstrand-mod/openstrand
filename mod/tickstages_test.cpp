// Game-free test of the tick profiler (tickstages.h): a feature's call is a stage of its own and its block goes on after
// it, every value is per tick, the TICK line lists the costliest stage first and names a call without its arguments.
#define TEST_LABEL "tickstages"
#include "../common/test_support.h"
#include "tickstages.h"

using mod::tickstages::Clock;

namespace {
// The value after "NAME max " ... in the line: max, avg and reads of one stage (-1 when the stage is not listed).
struct Row { double max = -1, avg = -1, reads = -1; size_t at = std::string::npos; };
Row row(const std::string& line, const std::string& name) {
    Row r;
    const auto key = " " + name + " max ";
    r.at = line.find(key);
    if (r.at == std::string::npos) return r;
    std::sscanf(line.c_str() + r.at + key.size(), "%lf ms avg %lf ms %lf reads;", &r.max, &r.avg, &r.reads);
    return r;
}
bool near(double a, double b) { return a > b - 0.005 && a < b + 0.005; }
}  // namespace

int main() {
    Clock c;
    uint64_t reads = 0;
    c.reads = &reads;
    // Two ticks of 20 ms. Tick 1: "start" twice (1 ms + 1 ms), the "help" block 2 ms of its own around two features:
    // tickSpawners 10 ms with 50 reads, tickHelp 4 ms. Tick 2: the same with tickSpawners 6 ms.
    const uint64_t t0 = 1000000;
    auto oneTick = [&](uint64_t base, uint64_t spawnersUs) {
        c.tick("start", base);
        c.enter("provider", base + 1000);
        c.enter("start", base + 3000);
        c.enter("help", base + 4000);
        const char* outer = c.begin("tickSpawners(now)", base + 5000);
        reads += 50;
        c.end(outer, base + 5000 + spawnersUs);
        outer = c.begin("tickHelp(now)", base + 5000 + spawnersUs);
        c.end(outer, base + 9000 + spawnersUs);
        c.enter("idle", base + 10000 + spawnersUs);
    };
    oneTick(t0, 10000);
    oneTick(t0 + 30000, 6000);
    c.tick("start", t0 + 60000);   // folds the second tick in
    CHECK(c.report(t0 + 60000).empty());   // within the minute: nothing yet
    const auto line = c.report(t0 + 61000000, 60000000, 1000);
    CHECK(line.rfind("TICK slow stages over 60 s:", 0) == 0);
    CHECK(!line.empty() && line.back() == '\n');
    // The feature is its own stage, named without its arguments; its block keeps the 2 ms around it.
    const auto spawners = row(line, "tickSpawners"), help = row(line, "help"), helpCall = row(line, "tickHelp"), start = row(line, "start");
    CHECK(line.find("tickSpawners(") == std::string::npos);
    CHECK(near(spawners.max, 10.0) && near(spawners.avg, 8.0) && near(spawners.reads, 50.0));
    CHECK(near(helpCall.max, 4.0) && near(helpCall.avg, 4.0));
    CHECK(near(help.max, 2.0) && near(help.avg, 2.0) && near(help.reads, 0.0));
    // Per tick: "start" ran twice in each tick (1 + 1 ms), one sample of 2 ms.
    CHECK(near(start.max, 2.0) && near(start.avg, 2.0));
    // The costliest stage first: idle (to the next tick) 24 ms in all, tickSpawners 16, tickHelp 8, then 4 each.
    CHECK(row(line, "idle").at < spawners.at);
    CHECK(spawners.at != std::string::npos && helpCall.at != std::string::npos && spawners.at < helpCall.at && helpCall.at < start.at && start.at < help.at);
    CHECK(row(line, "provider").at != std::string::npos);
    // A stage whose slowest tick took 1 ms or less is not listed.
    {
        Clock q;
        q.tick("start", 1000); q.enter("quick", 2000); q.enter("slow", 3000); q.tick("start", 5000);
        const auto l = q.report(61000000);
        CHECK(row(l, "slow").at != std::string::npos && row(l, "quick").at == std::string::npos && row(l, "start").at == std::string::npos);
    }
    // Counted again from the report on.
    CHECK(c.report(t0 + 122000000, 60000000, 1000).empty());
    // Two literals with one name (a call written in two places) are one stage.
    {
        Clock d;
        static const char a[] = "tickChat(now)", b[] = "tickChat(now,true)";
        d.tick("start", 1000);
        const char* outer = d.begin(a, 1000); d.end(outer, 4000);
        outer = d.begin(b, 4000); d.end(outer, 6000);
        d.tick("start", 7000);
        const auto l = d.report(61000000);
        const auto chat = row(l, "tickChat");
        CHECK(near(chat.max, 5.0) && l.find("tickChat", chat.at + 2) == std::string::npos);
    }
    // A tick with a stage of 25 ms or more is said at once, with the stage, at most every 5 s; the time between ticks is not one.
    {
        Clock h;
        h.tick("start", 1000); h.enter("tickA(now)", 2000); h.enter("idle", 42000); h.tick("start", 300000);
        CHECK(h.hitch(300000) == "TICK hitch: tickA took 40.0 ms\n");
        CHECK(h.hitch(300001).empty());
        h.enter("tickB", 301000); h.enter("idle", 331000); h.tick("start", 400000);
        CHECK(h.hitch(400000).empty() && h.hitch(5300000) == "TICK hitch: tickB took 30.0 ms\n");
        h.enter("idle", 400100); h.enter("tickA(now)", 5400000); h.enter("idle", 5410000); h.tick("start", 11000000);
        CHECK(h.hitch(11000000).empty());
    }
    if (!failures) std::puts("tickstages: per-feature stages, per-tick values, costliest first, call names passed");
    return failures ? 1 : 0;
}
