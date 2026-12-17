// Game-free test of featureoff.h: the core is only the core; a pin refusal is told from other errors; a part's features
// take their registry children with them; each name goes off once; the parts name features the status screen knows.
#define TEST_LABEL "featureoff"
#include "../common/test_support.h"
#include "featureoff.h"
#include <algorithm>

using namespace mod::featureoff;

int main() {
    // The core refuses the mod; no part of a feature is core, and no core name is a part.
    CHECK(isCore("discovery") && isCore("dispatch") && isCore("presence"));
    CHECK(!isCore("puppet") && !isCore("cargo_give") && !isCore("gear") && !isCore(""));
    for (auto& p : parts()) CHECK(!isCore(p.name));

    // Pin refusals (codepins.h wording) are mismatches; other errors are not.
    CHECK(isMismatch("puppet functions: actor resource (0x2362ba0) has no place in this game build (xbox)"));
    CHECK(isMismatch("cargo give: cargo give (0x2cd6a60) differs from the pinned build"));
    CHECK(isMismatch("part toggle signature differs"));
    CHECK(isMismatch("cargo give (0x2cd6a60) differs from this build's own bytes (xbox)"));   // codepins.h Pin::builds
    CHECK(!isMismatch("test fault") && !isMismatch("puppet entity no longer readable") && !isMismatch(""));

    // The children of a part's features follow it (case ledger -> order cargo, markers, shared lost cargo -> its veto, MULE
    // loot); a feature with no children takes none; unrelated features stay.
    {
        auto d = dependents({"case_ledger"});
        auto has = [&](const char* k) { return std::find(d.begin(), d.end(), k) != d.end(); };
        CHECK(has("order_cargo") && has("case_markers") && has("share_world_cargo") && has("world_cargo_veto") && has("mule_cargo"));
        CHECK(!has("case_ledger") && !has("story_panel") && !has("group_roster"));
        CHECK(dependents({"others_bodies"}) == std::vector<std::string>{"others_gear"});
        CHECK(dependents({"story_panel"}).empty());
        auto h = dependents({"group_handover"});
        CHECK(h == std::vector<std::string>{"group_load"});
    }

    // Each part's features are declared on the status screen (a refusal of an undeclared key would show in "Other").
    for (auto& p : parts()) for (auto* k : p.keys) {
        bool declared = false;
        for (auto& f : mod::modstatus::registry()) declared |= std::string(k) == f.key;
        CHECK(declared);
    }
    CHECK(part("puppet") && part("double") && !part("discovery") && !part("nothing"));

    // Once per name: the first reason stays; the log line has the agreed form.
    {
        Ledger l;
        CHECK(l.off("puppet", "a (0x1) has no place in this game build (xbox)"));
        CHECK(!l.off("puppet", "another reason"));
        CHECK(l.off("others_bodies", "needs puppet", "puppet"));
        CHECK(l.isOff("puppet") && l.isOff("others_bodies") && !l.isOff("gear"));
        CHECK(l.entries().size() == 2 && l.entries()[0].why.find("0x1") != std::string::npos);
        CHECK(l.json() == "[{\"name\":\"puppet\",\"why\":\"a (0x1) has no place in this game build (xbox)\",\"needs\":\"\"},"
                          "{\"name\":\"others_bodies\",\"why\":\"needs puppet\",\"needs\":\"puppet\"}]");
        CHECK(line("puppet", "why") == "FEATURE puppet off: why");
        Ledger q; q.off("a\"b", "c\\d");
        CHECK(q.json() == "[{\"name\":\"a\\\"b\",\"why\":\"c\\\\d\",\"needs\":\"\"}]");
    }
    // The player's sentences name what differs and that the rest runs.
    CHECK(reasonFor(*part("puppet"), "x").find("keeps running") != std::string::npos);
    CHECK(reasonNeeds("Other players' characters") == "off: needs Other players' characters, which is off in this game build");
    // The status screen's Problems page shows a feature a part turned off, with its reason; its dependent says what it needs.
    {
        mod::modstatus::Health h;
        h.ask("others_bodies", true, 1); h.ask("others_gear", true, 1);
        h.unavailable("others_bodies", reasonFor(*part("puppet"), "actor resource (0x2362ba0) has no place in this game build (xbox)"), 2);
        h.unavailable("others_gear", reasonNeeds("Other players' characters"), 2);
        auto es = h.entries(3);
        CHECK(mod::modstatus::problemCount(es) == 2);
        auto ps = mod::modstatus::pages(es, mod::modstatus::Summary{});
        std::string problems;
        for (auto& p : ps) if (p.title.rfind("Problems", 0) == 0) for (auto& r : p.rows) problems += r.text + "\n";
        CHECK(problems.find("Other players' characters") != std::string::npos && problems.find("0x2362ba0") != std::string::npos);
        CHECK(problems.find("needs Other players' characters") != std::string::npos);
    }
    if (!failures) std::puts("featureoff: core only refuses, pin refusals told apart, dependents follow, once per name passed");
    return failures ? 1 : 0;
}
