// Receiver-only visual prop placement and cleanup for received throws (throwprops.h):
// exact pre-existing cinematic descriptors, fail-closed on unsupported kinds (including WarShell),
// identity, range, lifespan, bounded caps, cleanup, world change forget, load timeout, and code pin.
#include "throwprops.h"
#include "throwsend.h"
#include "warshell.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <set>
#include "../common/test_support.h"
using namespace mod::throwprops;
namespace tr = mod::throwrules;
// The receiver's bound outlasts every sender's own tracker bound by a staleness window: the sender ends a throw first.
static_assert(mod::throwprops::MaxLifeMs >= double(mod::throwsend::Tracker::MaxLifeMs) + tr::StaleMs, "receiver outlives throw sender");
static_assert(mod::throwprops::MaxLifeMs >= double(mod::warshell::Tracker::MaxLifeMs) + tr::StaleMs, "receiver outlives shell sender");
namespace {
tr::Sample makeSample(uint16_t id, uint16_t seq, tr::Kind k = tr::Kind::Lethal, tr::Type t = tr::Type::Sample,
                      float x = 10.0f, float y = 0.0f, float z = 5.0f, float vx = 0.0f) {
    tr::Sample s;
    s.type = t; s.kind = k; s.id = id; s.seq = seq;
    s.pos[0] = x; s.pos[1] = y; s.pos[2] = z;
    s.vel[0] = vx; s.vel[1] = 0; s.vel[2] = 0;
    s.q[0] = 0; s.q[1] = 0; s.q[2] = 0; s.q[3] = 1;
    return s;
}

Frame settledFrame(uint64_t nowMs, uint64_t world = 0x1000, uint64_t self = 99) {
    Frame f;
    f.settled = true;
    f.world = world;
    f.self = self;
    f.sam = {0.0, 0.0, 0.0};
    f.nowMs = nowMs;
    return f;
}

struct FakeWorld {
    struct Rec {
        std::string key, path, guid;
        uint64_t entity = 0;
        bool shown = false, ended = false, realized = false;
        unsigned places = 0;
        mod::puppet::Transform last{};
    };
    std::map<uint64_t, Rec> recs;
    std::set<uint64_t> dead;
    uint64_t nextToken = 0x8000;
    unsigned loadTicks = 1, refuseBegin = 0, failLoad = 0, failPlace = 0;
    unsigned begins = 0, ends = 0, places = 0, placesOnDead = 0;
    std::map<uint64_t, unsigned> polls;

    Api api() {
        Api a;
        a.begin = [this](const mod::held::Prop& p, const mod::puppet::Transform& at) -> uint64_t {
            if (refuseBegin) { --refuseBegin; return 0; }
            ++begins;
            const uint64_t tok = nextToken += 0x10;
            Rec r; r.key = p.key; r.path = p.path; r.guid = p.guid; r.last = at;
            recs[tok] = r;
            return tok;
        };
        a.poll = [this](uint64_t tok, uint64_t& entity) -> mod::held::Poll {
            auto& r = recs.at(tok);
            if (failLoad) { --failLoad; return mod::held::Poll::Failed; }
            if (loadTicks == 0) return mod::held::Poll::Loading;
            if (++polls[tok] < loadTicks) return mod::held::Poll::Loading;
            r.realized = true;
            r.entity = tok + 8;
            entity = r.entity;
            return mod::held::Poll::Ready;
        };
        a.visible = [this](uint64_t ent, bool on) {
            recs.at(ent - 8).shown = on;
        };
        a.place = [this](uint64_t ent, const mod::puppet::Transform& at) -> bool {
            if (dead.count(ent)) { ++placesOnDead; return false; }
            if (failPlace) { --failPlace; return false; }
            ++places;
            auto& r = recs.at(ent - 8);
            ++r.places;
            r.last = at;
            return true;
        };
        a.end = [this](uint64_t tok, uint64_t) {
            ++ends;
            recs.at(tok).ended = true;
        };
        a.alive = [this](uint64_t ent) -> bool {
            return !dead.count(ent);
        };
        a.forgetWorld = [this] { recs.clear(); };
        return a;
    }

    std::vector<std::pair<uint64_t, uint16_t>> flights, impacts;
    uint32_t hold = 2000;
    void effects(Api& a) {
        a.flight = [this](uint64_t ent, uint16_t tag) { flights.push_back({ent, tag}); };
        a.impact = [this](uint64_t ent, uint16_t tag) -> uint32_t { impacts.push_back({ent, tag}); return hold; };
    }

    unsigned live() const {
        unsigned n = 0;
        for (const auto& kv : recs) if (!kv.second.ended) ++n;
        return n;
    }
};
}  // namespace

int main() {
    // 1. Exact pre-existing safe visual prop descriptors only; fail closed on unsupported/non-exact kinds.
    {
        const struct { tr::Kind kind; const char* key; int propId; } exactKinds[] = {
            {tr::Kind::Lethal, "w_grenade", mod::held::PropGrenade},
            {tr::Kind::Hematic, "w_blood_grenade", mod::held::PropBloodGrenade},
            {tr::Kind::Electric, "w_electric_grenade", mod::held::PropElectricGrenade},
            {tr::Kind::Smoke, "w_smoke_grenade", mod::held::PropSmokeGrenade},
            {tr::Kind::Spear, "w_multi_rod", mod::held::PropMultiRod},
        };
        for (const auto& e : exactKinds) {
            auto d = descriptorFor(e.kind);
            REQUIRE(d);
            CHECK(d->kind == e.kind && d->propId == e.propId);
            CHECK(std::strcmp(d->key, e.key) == 0);
            CHECK(std::strncmp(d->path, "ds/entities/cinematics/", 23) == 0);
            uint8_t guid[16]{};
            CHECK(mod::held::parseGuid(d->guid, guid));
        }
        // Fail closed on every non-exact / unsupported kind, including WarShell.
        for (tr::Kind bad : {tr::Kind::None, tr::Kind::Ex, tr::Kind::Shell, tr::Kind::Enemy,
                             tr::Kind::Other, tr::Kind::WarShell, tr::Kind(99)}) {
            CHECK(!descriptorFor(bad));
        }
    }

    // 2. Pure verdict gate: opt-in, settled, receiver-only identity, unsupported, ended, lifespan, pose, range.
    {
        tr::Throw t;
        t.used = true; t.id = 1; t.kind = tr::Kind::Lethal;
        t.pos[0] = 20.0f; t.pos[1] = 0.0f; t.pos[2] = 5.0f;
        t.vel[0] = 10.0f; t.startMs = 1000.0; t.rxMs = 1000.0;
        double pred[3]{};
        const Frame f = settledFrame(1050);

        CHECK(verdict(true, f, 7, t, pred) == Refuse::Ok);
        CHECK(std::fabs(pred[0] - 20.5) < 1e-6);
        CHECK(verdict(false, f, 7, t, pred) == Refuse::Off);
        { Frame u = f; u.settled = false; CHECK(verdict(true, u, 7, t, pred) == Refuse::NotSettled); }
        { Frame u = f; u.world = 0; CHECK(verdict(true, u, 7, t, pred) == Refuse::NotSettled); }
        // Identity: owner 0, self unknown (0), or own playerId are refused.
        CHECK(verdict(true, f, 0, t, pred) == Refuse::BadOwner);
        CHECK(verdict(true, f, f.self, t, pred) == Refuse::BadOwner);
        { Frame u = f; u.self = 0; CHECK(verdict(true, u, 7, t, pred) == Refuse::BadOwner); }
        // Unsupported resources fail closed.
        // A war shell goes by war_shells_draw (Frame::warShells), not by throw_props_apply.
        { tr::Throw ws = t; ws.kind = tr::Kind::WarShell; CHECK(verdict(true, f, 7, ws, pred) == Refuse::Off);
          Frame wf = f; wf.warShells = true; CHECK(verdict(false, wf, 7, ws, pred) == Refuse::Ok);
          CHECK(verdict(false, wf, 7, t, pred) == Refuse::Off); }
        { tr::Throw ex = t; ex.kind = tr::Kind::Ex; CHECK(verdict(true, f, 7, ex, pred) == Refuse::Unsupported); }
        // Ended throws are refused.
        { tr::Throw e = t; e.ended = true; CHECK(verdict(true, f, 7, e, pred) == Refuse::Ended); }
        { tr::Throw e = t; e.used = false; CHECK(verdict(true, f, 7, e, pred) == Refuse::Ended); }
        // Lifespan & staleness bounds.
        { tr::Throw old = t; old.rxMs = 1000.0 + MaxLifeMs;
          CHECK(verdict(true, settledFrame(uint64_t(1000 + MaxLifeMs)), 7, old, pred) == Refuse::Ok);
          CHECK(verdict(true, settledFrame(uint64_t(1000 + MaxLifeMs + 1)), 7, old, pred) == Refuse::Expired); }
        CHECK(verdict(true, settledFrame(uint64_t(1000 + tr::StaleMs)), 7, t, pred) == Refuse::Ok);
        CHECK(verdict(true, settledFrame(uint64_t(1000 + tr::StaleMs + 1)), 7, t, pred) == Refuse::Expired);
        // Pose bounds (NaN / out-of-range).
        { tr::Throw bad = t; bad.pos[0] = std::numeric_limits<float>::quiet_NaN();
          CHECK(verdict(true, f, 7, bad, pred) == Refuse::BadPose); }
        { tr::Throw bad = t; bad.pos[0] = 2e6f; CHECK(verdict(true, f, 7, bad, pred) == Refuse::BadPose); }
        { Frame badF = f; badF.sam[0] = std::numeric_limits<double>::quiet_NaN();
          CHECK(verdict(true, badF, 7, t, pred) == Refuse::BadPose); }
        // Range bound (DrawM = 250 m).
        { tr::Throw near = t; near.pos[0] = 250.0f; near.pos[2] = 0.0f; near.vel[0] = 0.0f;
          CHECK(verdict(true, settledFrame(1000), 7, near, pred) == Refuse::Ok);
          near.pos[0] = 250.1f;
          CHECK(verdict(true, settledFrame(1000), 7, near, pred) == Refuse::TooFar); }
        CHECK(std::strcmp(refuseText(Refuse::Ok), "ok") == 0);
        CHECK(std::strcmp(refuseText(Refuse::Unsupported), "no exact safe visual prop for this throw kind") == 0);
    }

    // 3. Transform construction & quaternion fallback.
    {
        const double p[3] = {1.0, 2.0, 3.0};
        const float idQ[4] = {0, 0, 0, 1};
        auto t0 = transformFrom(p, idQ);
        CHECK(t0.position[0] == 1.0 && t0.position[1] == 2.0 && t0.position[2] == 3.0);
        CHECK(std::fabs(t0.rotation[0] - 1.0f) < 1e-6f && std::fabs(t0.rotation[4] - 1.0f) < 1e-6f && std::fabs(t0.rotation[8] - 1.0f) < 1e-6f);
        // 90 deg rotation about Z.
        const float s45 = std::sqrt(0.5f);
        const float rz[4] = {0, 0, s45, s45};
        auto t1 = transformFrom(p, rz);
        CHECK(std::fabs(t1.rotation[0]) < 1e-5f && std::fabs(t1.rotation[1] + 1.0f) < 1e-5f && std::fabs(t1.rotation[3] - 1.0f) < 1e-5f && std::fabs(t1.rotation[8] - 1.0f) < 1e-5f);
        // Zero and NaN quaternions fall back safely to finite identity rotation.
        const float zeroQ[4] = {0, 0, 0, 0};
        auto t2 = transformFrom(p, zeroQ);
        for (float v : t2.rotation) CHECK(std::isfinite(v));
        CHECK(t2.rotation[0] == 1.0f && t2.rotation[4] == 1.0f && t2.rotation[8] == 1.0f);
        const float nanQ[4] = {std::numeric_limits<float>::quiet_NaN(), 0, 0, 1};
        auto t3 = transformFrom(p, nanQ);
        for (float v : t3.rotation) CHECK(std::isfinite(v));
        CHECK(t3.rotation[0] == 1.0f && t3.rotation[4] == 1.0f && t3.rotation[8] == 1.0f);
    }

    // 4. Manager end-to-end: opt-in off, exact spawn/place, composite identity, unsupported fail-closed, end cleanup.
    {
        FakeWorld w;
        Manager m(w.api());
        tr::Table tbl;
        CHECK(tbl.apply(10, makeSample(5, 1, tr::Kind::Lethal, tr::Type::Sample, 10.0f, 0.0f, 5.0f, 10.0f), 1000) == tr::Rx::Started);
        CHECK(tbl.apply(20, makeSample(5, 1, tr::Kind::Smoke, tr::Type::Sample, 15.0f, 0.0f, 5.0f, 0.0f), 1000) == tr::Rx::Started);
        CHECK(tbl.apply(30, makeSample(1, 1, tr::Kind::Ex, tr::Type::Sample, 20.0f, 0.0f, 5.0f, 0.0f), 1000) == tr::Rx::Started);
        CHECK(tbl.apply(99, makeSample(2, 1, tr::Kind::Lethal, tr::Type::Sample, 12.0f, 0.0f, 5.0f, 0.0f), 1000) == tr::Rx::Started); // own self=99

        // Opt-in off: nothing spawns or places.
        m.tick(false, settledFrame(1000), tbl);
        CHECK(w.begins == 0 && w.places == 0 && m.active() == 0);

        // Opt-in on: BeginsPerTick=1 starts first exact remote throw; an EX grenade and self=99 fail closed.
        m.tick(true, settledFrame(1000), tbl);
        CHECK(w.begins == 1 && m.active() == 1 && m.ready() == 0);
        CHECK(m.counters().unsupported == 1 && m.counters().badOwner == 1);
        // Next tick: first realizes & places, second exact throw begins (same throw id=5 from player 20).
        m.tick(true, settledFrame(1050), tbl);
        CHECK(w.begins == 2 && m.active() == 2 && m.ready() == 1);
        const uint64_t e10 = m.entity(10, 5);
        CHECK(e10 != 0 && w.recs.at(e10 - 8).key == "w_grenade" && w.recs.at(e10 - 8).shown);
        CHECK(std::fabs(w.recs.at(e10 - 8).last.position[0] - 10.5) < 1e-5); // predicted 50 ms at 10 m/s
        // Third tick: second realizes too; unsupported/badOwner are NOT double-counted for the same keys.
        m.tick(true, settledFrame(1100), tbl);
        CHECK(m.ready() == 2 && m.counters().unsupported == 1 && m.counters().badOwner == 1);
        const uint64_t e20 = m.entity(20, 5);
        CHECK(e20 != 0 && e20 != e10 && w.recs.at(e20 - 8).key == "w_smoke_grenade");
        CHECK(std::fabs(w.recs.at(e10 - 8).last.position[0] - 11.0) < 1e-5); // predicted 100 ms at 10 m/s

        // Player 10's throw ends (still retained in Table during RetainMs): prop is cleaned up immediately!
        CHECK(tbl.apply(10, makeSample(5, 2, tr::Kind::Lethal, tr::Type::End, 12.0f, 0.0f, 5.0f, 0.0f), 1150) == tr::Rx::Ended);
        m.tick(true, settledFrame(1150), tbl);
        CHECK(m.active() == 1 && m.entity(10, 5) == 0 && w.recs.at(e10 - 8).ended && w.ends == 1);
        CHECK(m.entity(20, 5) == e20 && !w.recs.at(e20 - 8).ended);

        // Turning opt-in off cleans up remaining prop in the same world.
        m.tick(false, settledFrame(1160), tbl);
        CHECK(m.active() == 0 && w.live() == 0 && w.ends == 2);
    }

    // 5. Range exit cleanup, world change forget (never calls end on stale world), alive identity loss, load timeout.
    {
        FakeWorld w;
        Manager m(w.api());
        tr::Table tbl;
        CHECK(tbl.apply(10, makeSample(1, 1, tr::Kind::Hematic, tr::Type::Sample, 50.0f, 0.0f, 5.0f), 1000) == tr::Rx::Started);
        m.tick(true, settledFrame(1000), tbl);
        m.tick(true, settledFrame(1010), tbl);
        const uint64_t e1 = m.entity(10, 1);
        REQUIRE(e1 != 0);
        // Move local Sam 300 m away -> beyond DrawM (250 m) -> prop cleaned up!
        Frame far = settledFrame(1020); far.sam = {350.0, 0.0, 0.0};
        m.tick(true, far, tbl);
        CHECK(m.active() == 0 && w.ends == 1 && w.live() == 0);

        // Respawn in range, then simulate external entity loss (alive -> false): must NOT call place on dead entity!
        m.tick(true, settledFrame(1030), tbl);
        m.tick(true, settledFrame(1040), tbl);
        const uint64_t e2 = m.entity(10, 1);
        REQUIRE(e2 != 0);
        w.dead.insert(e2);
        const unsigned endsBefore = w.ends;
        m.tick(true, settledFrame(1050), tbl);
        CHECK(w.placesOnDead == 0 && m.active() == 0 && m.counters().lost == 1 && w.ends == endsBefore + 1);

        // World change: active prop must be forgotten WITHOUT calling api.end!
        tbl.drop(10, 1);
        CHECK(tbl.apply(10, makeSample(2, 1, tr::Kind::Spear, tr::Type::Sample, 20.0f, 0.0f, 5.0f), 2000) == tr::Rx::Started);
        m.tick(true, settledFrame(2000, 0x1000), tbl);
        m.tick(true, settledFrame(2010, 0x1000), tbl);
        CHECK(m.ready() == 1);
        const unsigned endsBeforeWorld = w.ends;
        m.tick(true, settledFrame(2020, 0x2000), tbl); // world changed!
        CHECK(w.ends == endsBeforeWorld && m.counters().worldForgot == 1);
        // In the new world it starts fresh (1 begin in new world).
        CHECK(m.active() == 1 && m.ready() == 0 && w.recs.size() == 1);
        w.failPlace = 1;
        m.tick(true, settledFrame(2030, 0x2000), tbl);
        CHECK(m.active() == 0 && w.ends == endsBeforeWorld + 1 && m.counters().failed == 1);
        CHECK(!w.recs.begin()->second.shown);
    }

    // 6. Stuck load timeout and bounded caps (PerSourceProps = 4, MaxProps = 8).
    {
        FakeWorld w;
        w.loadTicks = 0; // never finishes loading
        Manager m(w.api());
        tr::Table tbl;
        CHECK(tbl.apply(10, makeSample(1, 1, tr::Kind::Electric, tr::Type::Sample, 10.0f, 0.0f, 5.0f), 1000) == tr::Rx::Started);
        m.tick(true, settledFrame(1000), tbl);
        CHECK(m.active() == 1 && w.ends == 0);
        // Keep throw fresh with updates until LoadTimeoutMs expires.
        for (uint64_t t = 1500; t < 1000 + LoadTimeoutMs; t += 500) {
            CHECK(tbl.apply(10, makeSample(1, uint16_t(t), tr::Kind::Electric, tr::Type::Sample, 10.0f, 0.0f, 5.0f), double(t)) == tr::Rx::Updated);
            m.tick(true, settledFrame(t), tbl);
            CHECK(m.active() == 1 && w.ends == 0);
        }
        CHECK(tbl.apply(10, makeSample(1, 9999, tr::Kind::Electric, tr::Type::Sample, 10.0f, 0.0f, 5.0f), double(1000 + LoadTimeoutMs)) == tr::Rx::Updated);
        m.tick(true, settledFrame(1000 + LoadTimeoutMs), tbl);
        CHECK(m.active() == 0 && w.ends == 1 && m.counters().timedOut == 1);
        // Does not spin-recreate the timed-out throw on the next tick.
        const unsigned beginsAfterTimeout = w.begins;
        m.tick(true, settledFrame(1000 + LoadTimeoutMs + 10), tbl);
        CHECK(w.begins == beginsAfterTimeout && m.active() == 0);
    }
    {
        FakeWorld w;
        Manager m(w.api());
        tr::Table tbl;
        // 5 throws from one source -> capped at PerSourceProps (4).
        for (uint16_t id = 1; id <= PerSourceProps + 1; ++id) {
            CHECK(tbl.apply(10, makeSample(id, 1, tr::Kind::Lethal, tr::Type::Sample, float(id), 0.0f, 5.0f), 1000) == tr::Rx::Started);
        }
        for (int i = 0; i < 8; ++i) m.tick(true, settledFrame(1000 + uint64_t(i) * 10), tbl);
        CHECK(m.active() == PerSourceProps && m.counters().capFull > 0);
        // Add throws from two more sources (4 + 4 + 4 > MaxProps=8) -> global cap MaxProps (8).
        for (uint64_t src : {uint64_t(20), uint64_t(30)}) {
            for (uint16_t id = 1; id <= PerSourceProps; ++id) {
                CHECK(tbl.apply(src, makeSample(id, 1, tr::Kind::Hematic, tr::Type::Sample, float(id), 1.0f, 5.0f), 1100) == tr::Rx::Started);
            }
        }
        for (int i = 0; i < 16; ++i) m.tick(true, settledFrame(1100 + uint64_t(i) * 10), tbl);
        CHECK(m.active() == MaxProps);
    }

    // 7. Code pin check over a fake memory map & non-Windows nativeApi fail-closed.
    // 4b. War shells (war_shells_draw): the stand-in carrier with the shell's own effects. Drawn by Frame::warShells alone (not by
    //     throw_props_apply); the flight effects once placed; where it burst (FlagImpact or FlagGone) the carrier is moved there,
    //     the explosion played and the carrier held for the hold, then removed; a shell that ends otherwise just goes.
    {
        auto d = drawnAs(tr::Kind::WarShell, true);
        CHECK(d && d->kind == tr::Kind::WarShell && std::strcmp(d->key, "w_grenade") == 0 && d->propId == mod::held::PropGrenade);
        CHECK(!drawnAs(tr::Kind::WarShell, false) && !descriptorFor(tr::Kind::WarShell) && drawnAs(tr::Kind::Smoke, false));
        FakeWorld w;
        Api a = w.api();
        w.effects(a);
        Manager m(a);
        tr::Table tbl;
        auto war = [](uint16_t id, uint16_t seq, tr::Type t, float x, uint8_t flags = 0) {
            tr::Sample s = makeSample(id, seq, tr::Kind::WarShell, t, x, 0.0f, 5.0f, 0.0f);
            tr::setWarTag(s, 0xbeef); s.flags = flags; return s;
        };
        auto wf = [](uint64_t now, bool on = true) { Frame f = settledFrame(now); f.warShells = on; return f; };
        CHECK(tbl.apply(30, war(1, 1, tr::Type::Sample, 20.0f), 1000) == tr::Rx::Started);
        CHECK(tbl.apply(10, makeSample(5, 1, tr::Kind::Lethal), 1000) == tr::Rx::Started);   // a grenade: throw_props_apply's, off here
        m.tick(false, wf(1000, false), tbl);
        CHECK(w.begins == 0 && m.active() == 0);                                        // war_shells_draw off: nothing
        m.tick(false, wf(1000), tbl);
        CHECK(w.begins == 1 && m.active() == 1 && w.flights.empty());
        m.tick(false, wf(1050), tbl);
        const uint64_t e = m.entity(30, 1);
        CHECK(e && w.recs.at(e - 8).key == "w_grenade" && w.recs.at(e - 8).shown && w.begins == 1);   // the grenade stays undrawn
        CHECK(w.flights.size() == 1 && w.flights[0].first == e && w.flights[0].second == 0xbeef && m.counters().warDrawn == 1);
        m.tick(false, wf(1100), tbl);
        CHECK(w.flights.size() == 1 && w.impacts.empty());                             // the flight effects once
        // It burst at x = 50: moved there, the explosion played, held (not removed) until the hold is over.
        CHECK(tbl.apply(30, war(1, 2, tr::Type::End, 50.0f, tr::FlagImpact), 1150) == tr::Rx::Ended);
        m.tick(false, wf(1150), tbl);
        CHECK(w.impacts.size() == 1 && w.impacts[0].first == e && w.impacts[0].second == 0xbeef && m.bursting() == 1);
        CHECK(std::fabs(w.recs.at(e - 8).last.position[0] - 50.0) < 1e-5 && !w.recs.at(e - 8).ended);
        tbl.expire(1150 + tr::RetainMs + 1);                                              // the row retires; the burst stays
        const unsigned places = w.places;
        m.tick(false, wf(1150 + w.hold - 1), tbl);
        CHECK(m.bursting() == 1 && !w.recs.at(e - 8).ended && w.places == places && w.impacts.size() == 1);
        m.tick(false, wf(1150 + w.hold), tbl);
        CHECK(m.active() == 0 && w.recs.at(e - 8).ended && m.counters().burstsDone == 1 && m.counters().impacts == 1);
        // A shell the game removed (FlagGone) bursts too; one that ended otherwise (lost, expired) just goes, no explosion.
        CHECK(tbl.apply(30, war(2, 1, tr::Type::Sample, 20.0f), 2000) == tr::Rx::Started);
        CHECK(tbl.apply(30, war(3, 1, tr::Type::Sample, 30.0f), 2000) == tr::Rx::Started);
        for (uint64_t t = 2000; t <= 2150; t += 50) m.tick(false, wf(t), tbl);
        CHECK(m.ready() == 2 && w.flights.size() == 3);
        CHECK(tbl.apply(30, war(2, 2, tr::Type::End, 25.0f, tr::FlagGone), 2200) == tr::Rx::Ended);
        CHECK(tbl.apply(30, war(3, 2, tr::Type::End, 35.0f, 0), 2200) == tr::Rx::Ended);
        m.tick(false, wf(2200), tbl);
        CHECK(w.impacts.size() == 2 && m.bursting() == 1 && m.active() == 1);
        // An explosion effect that removes its own carrier ends the burst early (nothing else to tear down).
        w.dead.insert(w.impacts.back().first);
        m.tick(false, wf(2250), tbl);
        CHECK(m.active() == 0 && m.counters().burstsDone == 2);
        // No explosion played (the shell look was not known): the carrier goes at once.
        w.hold = 0;
        CHECK(tbl.apply(30, war(4, 1, tr::Type::Sample, 20.0f), 3000) == tr::Rx::Started);
        for (uint64_t t = 3000; t <= 3100; t += 50) m.tick(false, wf(t), tbl);
        CHECK(m.ready() == 1);
        CHECK(tbl.apply(30, war(4, 2, tr::Type::End, 22.0f, tr::FlagImpact), 3150) == tr::Rx::Ended);
        m.tick(false, wf(3150), tbl);
        CHECK(m.active() == 0 && w.impacts.size() == 3);
        // A burst in flight when the world is not settled any more is removed with the rest.
        w.hold = 5000;
        CHECK(tbl.apply(30, war(5, 1, tr::Type::Sample, 20.0f), 4000) == tr::Rx::Started);
        for (uint64_t t = 4000; t <= 4100; t += 50) m.tick(false, wf(t), tbl);
        CHECK(tbl.apply(30, war(5, 2, tr::Type::End, 22.0f, tr::FlagImpact), 4150) == tr::Rx::Ended);
        m.tick(false, wf(4150), tbl);
        CHECK(m.bursting() == 1);
        Frame un = wf(4200); un.settled = false;
        m.tick(false, un, tbl);
        CHECK(m.active() == 0 && w.live() == 0);
    }

    {
        const uint64_t base = 0x140000000ull;
        std::map<uint64_t, uint8_t> mem;
        const auto& pinRows = pins();
        REQUIRE(pinRows.size() == 1 && pinRows[0].rva == SetWorldTransform && pinRows[0].bytes.size() == 28);
        for (size_t i = 0; i < pinRows[0].bytes.size(); ++i) mem[base + SetWorldTransform + i] = uint8_t(pinRows[0].bytes[i]);
        mod::discovery::Sampler s([&](uint64_t a, void* out, size_t n) {
            for (size_t i = 0; i < n; ++i) {
                auto it = mem.find(a + i);
                if (it == mem.end()) return false;
                static_cast<uint8_t*>(out)[i] = it->second;
            }
            return true;
        }, base);
        s.sections = {{base + 0x2000000, 0x1000000, true}};
        CHECK(mod::codepins::check(s, pinRows).empty());
        mem[base + SetWorldTransform + 10] ^= 1;
        CHECK(mod::codepins::check(s, pinRows).find("differs") != std::string::npos);
#ifndef _WIN32
        bool threw = false;
        try { (void)nativeApi(s, []() -> uint64_t { return 0; }); } catch (const std::runtime_error&) { threw = true; }
        CHECK(threw);
#endif
    }

    if (!failures) std::puts("throw props checks passed");
    return failures ? 1 : 0;
}
