// Host test of the character rules (character_rules.h): own pick, receiver decision, debounce, budget, retry ladder.
// Mutants: CHAR_OWN_RULE_IGNORED, CHAR_NOT_OFFERED_SHOWN, CHAR_RULE_IGNORED, CHAR_FIRST_ID_WAITS, CHAR_DEBOUNCE_OFF,
// CHAR_BUDGET_FLAP, CHAR_NO_HOLD, CHAR_TIE_RANDOM, CHAR_BODIES_OFF, CHAR_KINDS_OFF, CHAR_RETRY_UNBOUNDED.
#include "character_rules.h"
#include <cstdio>
#define TEST_LABEL "character rules"
#include "../common/test_support.h"

using namespace mod::characterrules;
using characters::Rule;

static Rule rule(const char* t) {
    Rule r;
    std::string e;
    check_msg(characters::parseRule(t, r, e), "the test's rule text parses");
    return r;
}
static std::vector<std::uint64_t> V(std::initializer_list<std::uint64_t> l) { return l; }

int main() {
    // offered for the tests: porter 2, fragile 3, fragile_suit 16, die-hardman 4, cliff 5, deadman 7
    characters::setOfferedOverride({2, 3, 4, 5, 7, 16});
    const Rule all = rule("all");

    // ---- own pick
    OwnPick p = chooseOwn(nullptr, all);
    CHECK(p.id == 1 && p.reason == PickReason::NotSet && !p.refused());
    p = chooseOwn("", all);
    CHECK(p.id == 1 && p.reason == PickReason::NotSet);
    p = chooseOwn("Sam", rule("sam"));
    CHECK(p.id == 1 && p.reason == PickReason::Ok && !p.refused());
    p = chooseOwn("SAM", rule("porter"));
    CHECK(p.id == 1 && p.reason == PickReason::Ok);  // never refused
    p = chooseOwn("porter", all);
    CHECK(p.id == 2 && p.reason == PickReason::Ok);
    p = chooseOwn("Fragile_Suit", rule("recommended"));
    CHECK(p.id == 16 && p.reason == PickReason::Ok);
    p = chooseOwn("nobody", all);
    CHECK(p.id == 1 && p.reason == PickReason::Unknown && p.refused());
    p = chooseOwn("lisa", all);  // known, not offered
    CHECK(p.id == 1 && p.reason == PickReason::NotOffered);
    p = chooseOwn("cliff", rule("recommended"));  // offered, not allowed
    CHECK(p.id == 1 && p.reason == PickReason::NotAllowed);
    p = chooseOwn("porter", rule("sam"));
    CHECK(p.id == 1 && p.reason == PickReason::NotAllowed);
    p = chooseOwn("porter", rule("fragile"));
    CHECK(p.id == 1 && p.reason == PickReason::NotAllowed);
    p = chooseOwn("porter", rule("fragile,porter"));
    CHECK(p.id == 2);
    for (PickReason r : {PickReason::Ok, PickReason::NotSet, PickReason::Unknown, PickReason::NotOffered, PickReason::NotAllowed})
        CHECK(*reasonText(r));

    // ---- receiver decision
    Wanted w = wantedFor(true, 3, all, true);
    CHECK(w.id == 3 && w.why == Why::Shown);
    w = wantedFor(false, 3, all, true);
    CHECK(w.id == 1 && w.why == Why::NoEvent);
    w = wantedFor(true, 3, all, false);
    CHECK(w.id == 1 && w.why == Why::ShowOff);
    w = wantedFor(true, 0, all, true);
    CHECK(w.id == 1 && w.why == Why::Unknown);
    w = wantedFor(true, 99, all, true);
    CHECK(w.id == 1 && w.why == Why::Unknown);
    w = wantedFor(true, 17, all, true);  // known, not offered
    CHECK(w.id == 1 && w.why == Why::NotOffered);
    w = wantedFor(true, 3, rule("recommended"), true);  // offered, rule refuses
    CHECK(w.id == 1 && w.why == Why::NotAllowed);
    w = wantedFor(true, 3, rule("sam"), true);
    CHECK(w.id == 1 && w.why == Why::NotAllowed);
    w = wantedFor(true, 16, rule("recommended"), true);
    CHECK(w.id == 16 && w.why == Why::Shown);
    w = wantedFor(true, 1, rule("sam"), true);
    CHECK(w.id == 1 && w.why == Why::Shown);
    w = wantedFor(true, 3, rule("fragile"), true);
    CHECK(w.id == 3);

    // ---- debounce
    {
        Stable s(1000);
        CHECK(!s.known());
        CHECK(s.push(3, 5000) && s.known() && s.shown() == 3);  // the first id at once
        CHECK(!s.push(3, 5100) && s.shown() == 3);
        CHECK(!s.push(16, 6000) && s.shown() == 3);             // a change waits
        CHECK(!s.push(16, 6999) && s.shown() == 3);
        CHECK(s.push(16, 7000) && s.shown() == 16);             // stable for stableMs
        CHECK(!s.push(16, 7500));
        // flapping never respawns: back to the shown id restarts the count
        CHECK(!s.push(3, 8000));
        CHECK(!s.push(3, 8900));
        CHECK(!s.push(16, 8950));
        CHECK(!s.push(3, 9000));
        CHECK(!s.push(3, 9950));  // 950 ms since the restart at 9000
        CHECK(s.shown() == 16);
        CHECK(!s.push(16, 10000));
        CHECK(!s.push(3, 10100) && !s.push(3, 11099) && s.shown() == 16);
        CHECK(s.push(3, 11100) && s.shown() == 3);
        // a third id restarts the count
        CHECK(!s.push(5, 12000) && !s.push(7, 12900) && !s.push(7, 13800) && s.shown() == 3);
        CHECK(s.push(7, 13900) && s.shown() == 7);
        s.reset();
        CHECK(!s.known());
        CHECK(s.push(4, 20000) && s.shown() == 4);
        Stable now(0);
        CHECK(now.push(3, 1) && now.push(16, 2) && now.shown() == 16);
    }

    // ---- budget
    auto cand = [](std::uint64_t pl, std::uint8_t id, double d) { Candidate c; c.player = pl; c.id = id; c.distance = d; return c; };
    {
        Settings s;
        Budget b;
        std::vector<Candidate> in;
        // 20 fake players of 6 characters at 10, 12, ... metres
        const std::uint8_t ids[] = {2, 3, 4, 5, 7, 16};
        for (unsigned i = 0; i < 20; ++i) in.push_back(cand(100 + i, ids[i % 6], 10 + 2 * i));
        std::vector<std::uint64_t> got = b.select(in, s, 0);
        // nearest first: 100(2) 101(3) 102(4) 103(5) then kinds 7, 16 are a 5th kind (limit 4): same four kinds go on
        // 104 is id 7 (5th kind), 105 id 16 (6th), 106 id 2 (ok), 107 id 3 (ok), 108 id 4, 109 id 5, 110 id 7(no) ...
        CHECK(got == V({100, 101, 102, 103, 106, 107, 108, 109}));
        // Sam is never given a body, and a player beyond the distance neither
        Budget c;
        std::vector<Candidate> in2 = {cand(1, 1, 3), cand(2, 3, 50), cand(3, 3, 79.9), cand(4, 3, 80.5)};
        CHECK(c.select(in2, s, 0) == V({2, 3}));
        // no limits: 0 means no limit
        Settings nl;
        nl.bodies = 0; nl.kinds = 0; nl.metres = 0;
        Budget d;
        CHECK(d.select(in, nl, 0).size() == 20);
        std::vector<Candidate> far = {cand(1, 3, 100000)};
        CHECK(Budget().select(far, nl, 0) == V({1}));
        // character_bodies = 1: the nearer is a character, the farther stays Sam
        Settings one;
        one.bodies = 1;
        CHECK(Budget().select({cand(7, 3, 30), cand(8, 16, 10)}, one, 0) == V({8}));
        // kinds limit alone: a second player with a loaded character costs no new kind
        Settings k;
        k.kinds = 1; k.bodies = 0;
        CHECK(Budget().select({cand(1, 3, 10), cand(2, 16, 11), cand(3, 3, 12), cand(4, 5, 13)}, k, 0) == V({1, 3}));
    }
    {   // same pick in every game: equal distances break on the lower player id whatever the input order
        Settings s;
        s.bodies = 2; s.kinds = 0;
        std::vector<Candidate> a = {cand(9, 3, 20), cand(4, 3, 20), cand(7, 3, 20), cand(2, 3, 20)};
        std::vector<Candidate> r(a.rbegin(), a.rend());
        CHECK(Budget().select(a, s, 0) == V({2, 4}));
        CHECK(Budget().select(r, s, 0) == V({2, 4}));
        std::vector<Candidate> m = {cand(7, 3, 20), cand(2, 3, 20), cand(9, 3, 20), cand(4, 3, 20)};
        CHECK(Budget().select(m, s, 0) == V({2, 4}));
    }
    {   // hysteresis: walking near the boundary of the nearest N does not flap
        Settings s;
        s.bodies = 1; s.kinds = 0; s.holdS = 0;
        Budget b;
        std::uint64_t t = 0;
        unsigned changes = 0;
        std::vector<std::uint64_t> last;
        for (int i = 0; i < 100; ++i, t += 500) {
            const double wob = (i % 2) ? 0.5 : -0.5;  // two players pass each other 1 m apart
            auto got = b.select({cand(1, 3, 20 + wob), cand(2, 16, 20 - wob)}, s, t);
            if (got != last) ++changes;
            last = got;
        }
        CHECK(changes == 1);
        // but a clearly nearer one (more than the margin) takes the body
        auto got = b.select({cand(1, 3, 40), cand(2, 16, 20)}, s, t);
        CHECK(got == V({2}) && b.has(2) && !b.has(1));
        // the edge of the distance: kept up to the margin past it, dropped beyond
        Settings e;
        e.holdS = 0; e.bodies = 0; e.kinds = 0;
        Budget c;
        CHECK(c.select({cand(1, 3, 79)}, e, 0) == V({1}));
        CHECK(c.select({cand(1, 3, 83)}, e, 1000) == V({1}));   // within 5 m past the edge: kept
        CHECK(c.select({cand(1, 3, 86)}, e, 2000).empty());     // past the margin: dropped
        CHECK(Budget().select({cand(1, 3, 83)}, e, 0).empty()); // a player without a body does not get one there
    }
    {   // a body is not dropped for the budget within character_hold_s of its show
        Settings s;
        s.bodies = 1; s.kinds = 0; s.holdS = 10;
        Budget b;
        CHECK(b.select({cand(1, 3, 40)}, s, 0) == V({1}));
        // player 2 is much nearer: 1 still keeps the body while held, so 2 waits (count above the limit is not exceeded for 2)
        CHECK(b.select({cand(1, 3, 40), cand(2, 16, 5)}, s, 5000) == V({1}));
        CHECK(b.select({cand(1, 3, 40), cand(2, 16, 5)}, s, 9999) == V({1}));
        CHECK(b.select({cand(1, 3, 40), cand(2, 16, 5)}, s, 10000) == V({2}));
        // beyond the edge, too: hold wins until it ends
        Settings e;
        e.bodies = 0; e.kinds = 0; e.holdS = 10;
        Budget c;
        CHECK(c.select({cand(1, 3, 70)}, e, 0) == V({1}));
        CHECK(c.select({cand(1, 3, 200)}, e, 9000) == V({1}));
        CHECK(c.select({cand(1, 3, 200)}, e, 10000).empty());
        // a player who changes character is a new show; one who is gone loses the body
        Budget d;
        CHECK(d.select({cand(1, 3, 10)}, e, 0) == V({1}));
        CHECK(d.select({}, e, 100).empty() && !d.has(1));
    }

    // ---- retry ladder
    {
        std::vector<unsigned> v;
        CHECK(parseRetryS("60,120,300", v) && v == std::vector<unsigned>({60, 120, 300}));
        CHECK(parseRetryS(" 5 , 10 ", v) && v == std::vector<unsigned>({5, 10}));
        CHECK(parseRetryS("", v) && v == std::vector<unsigned>({60, 120, 300}));
        CHECK(parseRetryS("7", v) && v == std::vector<unsigned>({7}));
        CHECK(!parseRetryS("60,,300", v) && !parseRetryS("60,x", v) && !parseRetryS("-5", v) && !parseRetryS("60,", v) && !parseRetryS("1.5", v));
        Settings s;  // 5 retries, 60,120,300
        CHECK(*retryDelayS(s, 1) == 60 && *retryDelayS(s, 2) == 120 && *retryDelayS(s, 3) == 300);
        CHECK(*retryDelayS(s, 4) == 300 && *retryDelayS(s, 5) == 300);  // the last wait repeats
        CHECK(!retryDelayS(s, 6) && !retryDelayS(s, 1000) && !retryDelayS(s, 0));
        Settings never;
        never.retries = 0;
        CHECK(!retryDelayS(never, 1));
        Settings two;
        two.retries = 2;
        CHECK(retryDelayS(two, 2) && !retryDelayS(two, 3));
        Settings none;
        none.retryS.clear();
        CHECK(!retryDelayS(none, 1));
        // the ladder per id and world
        Ladder l;
        CHECK(l.mayTry(3, 0) && l.failures(3) == 0 && !l.givenUp(3));
        l.failed(3, s, 1000);
        CHECK(!l.mayTry(3, 1000) && !l.mayTry(3, 60999) && l.mayTry(3, 61000) && l.mayTry(16, 1000));
        l.failed(3, s, 61000);
        CHECK(!l.mayTry(3, 180999) && l.mayTry(3, 181000) && l.failures(3) == 2);
        for (int i = 0; i < 3; ++i) l.failed(3, s, 200000);
        CHECK(l.failures(3) == 5 && !l.givenUp(3));
        l.failed(3, s, 300000);
        CHECK(l.givenUp(3) && !l.mayTry(3, 99999999));
        l.reset();
        CHECK(l.mayTry(3, 0) && !l.givenUp(3));
        l.failed(3, never, 0);
        CHECK(l.givenUp(3) && !l.mayTry(3, 1ull << 40));
        l.succeeded(3);
        CHECK(l.mayTry(3, 0) && l.failures(3) == 0);
    }

    characters::clearOfferedOverride();
    if (failures) return 1;
    std::puts("character rules tests passed");
    return 0;
}
