#include "throwprops.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
namespace mod::throwprops {
namespace {
constexpr std::array<float,9> IdentityRot{1,0,0, 0,1,0, 0,0,1};
constexpr const char* CinematicPrefix = "ds/entities/cinematics/";

bool finitePos(const double (&p)[3]) {
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(p[k]) || std::fabs(p[k]) > double(throwrules::MaxCoord)) return false;
    }
    return true;
}

bool finiteArr(const std::array<double,3>& p) {
    const double d[3]{p[0], p[1], p[2]};
    return finitePos(d);
}

double dist3(const double (&a)[3], const std::array<double,3>& b) {
    double s = 0;
    for (int k = 0; k < 3; ++k) {
        const double d = a[k] - b[size_t(k)];
        s += d * d;
    }
    return std::sqrt(s);
}

bool guidNonZero(const uint8_t (&g)[16]) {
    for (uint8_t b : g) if (b != 0) return true;
    return false;
}

[[maybe_unused]] bool transformValid(const puppet::Transform& t) {
    if (!finiteArr(t.position)) return false;
    for (float v : t.rotation) if (!std::isfinite(v) || std::fabs(v) > 2.0f) return false;
    return true;
}
}  // namespace

const codepins::Table& pins() {
    // Entity_ExportedSetWorldTransform (0x2361ea0), exact 28-byte signature pinned in puppet.cpp / double.cpp / spectate.cpp.
    static const codepins::Table table = {
        {"throw prop SetWorldTransform", SetWorldTransform,
         {0x48,0x85,0xc9,0x74,0x1c,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,
          0xce,0xe0,0xf7,0xff,0x33,0xd2,0x48,0x8b,0xcb,0xe8,0xa4,0xa0,0xff,0xff}},
    };
    return table;
}

std::optional<Descriptor> descriptorFor(throwrules::Kind kind) {
    if (uint8_t(kind) == 0 || uint8_t(kind) > throwrules::KindMax) return std::nullopt;
    bool exact = false;
    const char* key = throwrules::propKey(kind, &exact);
    if (!key) return std::nullopt;
#ifndef MUTANT_THROWPROP_UNSUPPORTED
    if (!exact) return std::nullopt;
#endif
    for (int i = 0; i < held::PropCount; ++i) {
        const held::Prop& p = held::prop(i);
        if (!p.key || std::strcmp(p.key, key) != 0) continue;
        if (!p.path || std::strncmp(p.path, CinematicPrefix, std::strlen(CinematicPrefix)) != 0) return std::nullopt;
        uint8_t guid[16]{};
        if (!p.guid || !held::parseGuid(p.guid, guid) || !guidNonZero(guid)) return std::nullopt;
        return Descriptor{kind, i, p.key, p.path, p.guid};
    }
    return std::nullopt;
}

std::optional<Descriptor> drawnAs(throwrules::Kind kind, bool warShells) {
    if (kind != throwrules::Kind::WarShell) return descriptorFor(kind);
#ifndef MUTANT_THROWPROP_WAR_GATE
    if (!warShells) return std::nullopt;
#else
    (void)warShells;
#endif
    // The stand-in carrier: the grenade's film prop (an exact descriptor of its own kind), carrying the shell's own effects.
    auto d = descriptorFor(throwrules::Kind::Lethal);
    if (!d) return std::nullopt;
    d->kind = throwrules::Kind::WarShell;
    return d;
}

const char* refuseText(Refuse r) {
    switch (r) {
        case Refuse::Ok: return "ok";
        case Refuse::Off: return "throw_props_apply is off";
        case Refuse::NotSettled: return "world not settled";
        case Refuse::BadOwner: return "unknown or local throw owner";
        case Refuse::Unsupported: return "no exact safe visual prop for this throw kind";
        case Refuse::Ended: return "throw already ended";
        case Refuse::Expired: return "throw lifespan or staleness exceeded";
        case Refuse::BadPose: return "non-finite or out-of-bounds throw pose";
        case Refuse::TooFar: return "beyond draw range";
        case Refuse::CapFull: return "receiver prop cap reached";
        default: return "refused";
    }
}

Refuse verdict(bool on, const Frame& f, uint64_t source, const throwrules::Throw& t, double (&predPos)[3]) {
    predPos[0] = predPos[1] = predPos[2] = 0.0;
    const bool war = t.kind == throwrules::Kind::WarShell;   // war shells go by war_shells_draw, every other kind by throw_props_apply
#ifndef MUTANT_THROWPROP_OFF
    if (!(war ? f.warShells : on)) return Refuse::Off;
#endif
    if (!f.settled || !f.world) return Refuse::NotSettled;
#ifndef MUTANT_THROWPROP_POSE
    if (!finiteArr(f.sam)) return Refuse::BadPose;
#endif
#ifndef MUTANT_THROWPROP_SELF
    if (source == 0 || f.self == 0 || source == f.self) return Refuse::BadOwner;
#endif
    if (!drawnAs(t.kind, f.warShells)) return Refuse::Unsupported;
#ifndef MUTANT_THROWPROP_ENDED
    if (!t.used || t.ended) return Refuse::Ended;
#else
    if (!t.used) return Refuse::Ended;
#endif
    const double now = double(f.nowMs);
    const double lifeMs = now >= t.startMs ? now - t.startMs : 0.0;
    const double sinceRxMs = now >= t.rxMs ? now - t.rxMs : 0.0;
#ifndef MUTANT_THROWPROP_LIFESPAN
    if (lifeMs > MaxLifeMs || sinceRxMs > throwrules::StaleMs) return Refuse::Expired;
#else
    (void)lifeMs;
#endif
    throwrules::predict(t.pos, t.vel, sinceRxMs / 1000.0, predPos);
#ifndef MUTANT_THROWPROP_POSE
    if (!finitePos(predPos)) return Refuse::BadPose;
#endif
    const double dist = dist3(predPos, f.sam);
#ifndef MUTANT_THROWPROP_RANGE
    if (!throwrules::drawnHere(dist)) return Refuse::TooFar;
#else
    (void)dist;
#endif
    return Refuse::Ok;
}

puppet::Transform transformFrom(const double (&pos)[3], const float (&q)[4]) {
    puppet::Transform out;
    out.position = {pos[0], pos[1], pos[2]};
    out.rotation = IdentityRot;
#ifndef MUTANT_THROWPROP_QUAT_FALLBACK
    for (float c : q) if (!std::isfinite(c)) return out;
#endif
    const double n = std::sqrt(double(q[0])*q[0] + double(q[1])*q[1] + double(q[2])*q[2] + double(q[3])*q[3]);
#ifndef MUTANT_THROWPROP_QUAT_FALLBACK
    if (!(n > 1e-6)) return out;
#endif
    const double x = double(q[0]) / n, y = double(q[1]) / n, z = double(q[2]) / n, w = double(q[3]) / n;
    out.rotation = {
        float(1.0 - 2.0*(y*y + z*z)), float(2.0*(x*y - z*w)),       float(2.0*(x*z + y*w)),
        float(2.0*(x*y + z*w)),       float(1.0 - 2.0*(x*x + z*z)), float(2.0*(y*z - x*w)),
        float(2.0*(x*z - y*w)),       float(2.0*(y*z + x*w)),       float(1.0 - 2.0*(x*x + y*y))
    };
    return out;
}

void Manager::endSlot(const Slot& s) {
    if ((s.token || s.entity) && api_.end) {
        api_.end(s.token, s.entity);
        ++c_.ended;
    }
}

void Manager::clear() {
    for (const auto& kv : slots_) endSlot(kv.second);
    slots_.clear();
    failedKeys_.clear();
    notedUnsupported_.clear();
    notedBadOwner_.clear();
}

void Manager::forget() {
    if (!slots_.empty()) c_.worldForgot += slots_.size();
    if (api_.forgetWorld) api_.forgetWorld();
    slots_.clear();
    failedKeys_.clear();
    notedUnsupported_.clear();
    notedBadOwner_.clear();
}

size_t Manager::ready() const {
    size_t n = 0;
    for (const auto& kv : slots_) if (kv.second.state == State::Ready) ++n;
    return n;
}

size_t Manager::bursting() const {
    size_t n = 0;
    for (const auto& kv : slots_) if (kv.second.state == State::Burst) ++n;
    return n;
}

uint64_t Manager::entity(uint64_t source, uint16_t id) const {
    auto it = slots_.find(Key{source, id});
    return (it != slots_.end() && it->second.state == State::Ready) ? it->second.entity : 0;
}

void Manager::tick(bool on, const Frame& f, const throwrules::Table& table) {
    // 1. World change: old entities belong to the previous world; forget without touching them.
    if (f.world != world_) {
#ifndef MUTANT_THROWPROP_WORLD_CHANGE
        forget();
#else
        clear();
#endif
        world_ = f.world;
        if (!world_) return;
    }
    // 2. Opt-in or unsettled world: cleanly tear down active props in this world.
#ifndef MUTANT_THROWPROP_OFF
    if (!on && !f.warShells) { clear(); return; }
#endif
    if (!f.settled || !f.world) { clear(); return; }

    // 3. Evaluate all current table entries through the pure gate.
    struct Want { Descriptor desc; puppet::Transform at; uint16_t tag = 0; };
    std::map<Key, Want> wanted;
    std::map<Key, puppet::Transform> bursts;   // war shells whose End said they burst: where
    std::set<Key> presentKeys;
    for (const auto& row : table.all()) {
        const uint64_t source = row.first;
        const throwrules::Throw* th = row.second;
        if (!th || !th->used) continue;
        const Key key{source, th->id};
        presentKeys.insert(key);
        if (th->ended && th->kind == throwrules::Kind::WarShell && f.warShells && (th->impact || th->gone)) {
            const double at[3]{th->pos[0], th->pos[1], th->pos[2]};
            if (finitePos(at)) bursts.emplace(key, transformFrom(at, th->q));
        }
        double predPos[3]{};
        const Refuse r = verdict(on, f, source, *th, predPos);
        if (r != Refuse::Ok) {
            if (r == Refuse::Unsupported && notedUnsupported_.insert(key).second) ++c_.unsupported;
            else if (r == Refuse::BadOwner && notedBadOwner_.insert(key).second) ++c_.badOwner;
            else if (r == Refuse::TooFar) ++c_.tooFar;
            else if (r == Refuse::Expired) ++c_.expired;
            else if (r == Refuse::BadPose) ++c_.badPose;
            continue;
        }
        auto desc = drawnAs(th->kind, f.warShells);
        if (!desc) continue;
        wanted.emplace(key, Want{*desc, transformFrom(predPos, th->q), throwrules::warTag(*th)});
    }

    // Prune bounded deduplication sets to keys still present in the table.
    for (auto it = failedKeys_.begin(); it != failedKeys_.end();) {
        it = presentKeys.count(*it) ? std::next(it) : failedKeys_.erase(it);
    }
    for (auto it = notedUnsupported_.begin(); it != notedUnsupported_.end();) {
        it = presentKeys.count(*it) ? std::next(it) : notedUnsupported_.erase(it);
    }
    for (auto it = notedBadOwner_.begin(); it != notedBadOwner_.end();) {
        it = presentKeys.count(*it) ? std::next(it) : notedBadOwner_.erase(it);
    }

    // 4. A war shell that burst stays where it burst while its explosion plays; clean up active slots that are no longer
    //    wanted or whose kind changed. A bursting carrier ends at its hold's end (or when the effect removed it).
    for (auto it = slots_.begin(); it != slots_.end();) {
        Slot& s = it->second;
        if (s.state == State::Burst) {
            const bool gone = !api_.alive || !api_.alive(s.entity);
#ifndef MUTANT_THROWPROP_BURST_END
            if (gone || f.nowMs >= s.burstUntil) {
#else
            if (gone) {
#endif
                ++c_.burstsDone;
                endSlot(s);
                it = slots_.erase(it);
                continue;
            }
            ++it;
            continue;
        }
        auto b = bursts.find(it->first);
        if (b != bursts.end() && s.state == State::Ready && s.kind == throwrules::Kind::WarShell) {
            uint32_t hold = 0;
            if (api_.alive && api_.alive(s.entity) && (!api_.place || api_.place(s.entity, b->second)) && api_.impact) {
                hold = api_.impact(s.entity, s.tag);
                ++c_.impacts;
            }
#ifndef MUTANT_THROWPROP_BURST
            if (hold > 0) {
                s.state = State::Burst;
                s.burstUntil = f.nowMs + hold;
                ++it;
                continue;
            }
#endif
            ++c_.burstsDone;
            endSlot(s);
            it = slots_.erase(it);
            continue;
        }
        auto w = wanted.find(it->first);
        if (w == wanted.end() || it->second.kind != w->second.desc.kind) {
#ifndef MUTANT_THROWPROP_CLEANUP
            endSlot(it->second);
#endif
            it = slots_.erase(it);
            continue;
        }
        ++it;
    }

    // 5. Step existing slots: poll loading spawners, verify entity identity, update world transform.
    for (auto it = slots_.begin(); it != slots_.end();) {
        Slot& s = it->second;
        if (s.state == State::Burst) { ++it; continue; }
        const Want& w = wanted.at(it->first);
        const bool newlyReady = s.state == State::Loading;
        if (newlyReady) {
            uint64_t ent = 0;
            held::Poll r = api_.poll ? api_.poll(s.token, ent) : held::Poll::Failed;
#ifndef MUTANT_THROWPROP_LOAD_TIMEOUT
            if (r == held::Poll::Loading && f.nowMs >= s.startedAt && f.nowMs - s.startedAt >= LoadTimeoutMs) {
                ++c_.timedOut;
                endSlot(s);
                failedKeys_.insert(it->first);
                it = slots_.erase(it);
                continue;
            }
#endif
            if (r == held::Poll::Loading) { ++it; continue; }
            if (r == held::Poll::Failed || !ent || (api_.alive && !api_.alive(ent))) {
                ++c_.failed;
                if (api_.end) { api_.end(s.token, ent); ++c_.ended; }
                failedKeys_.insert(it->first);
                it = slots_.erase(it);
                continue;
            }
            s.entity = ent;
            s.state = State::Ready;
            ++c_.realized;
        }
        // State::Ready
#ifndef MUTANT_THROWPROP_ALIVE
        if (!api_.alive || !api_.alive(s.entity)) {
            ++c_.lost;
            endSlot(s);
            failedKeys_.insert(it->first);
            it = slots_.erase(it);
            continue;
        }
#endif
        if (api_.place && api_.place(s.entity, w.at)) {
            ++c_.placed;
#ifndef MUTANT_THROWPROP_PLACE_FAIL
        } else {
            ++c_.failed;
            endSlot(s);
            failedKeys_.insert(it->first);
            it = slots_.erase(it);
            continue;
#endif
        }
        if (newlyReady && api_.visible) api_.visible(s.entity, true);
        if (newlyReady && s.kind == throwrules::Kind::WarShell) {
            ++c_.warDrawn;
            if (api_.flight) { api_.flight(s.entity, s.tag); ++c_.flights; }
        }
        ++it;
    }

    // 6. Begin new spawners for eligible wanted throws within global, per-source, and per-tick caps.
    std::map<uint64_t, size_t> perSource;
    for (const auto& kv : slots_) ++perSource[kv.first.source];
    unsigned budget = BeginsPerTick;
    for (const auto& kv : wanted) {
        const Key& key = kv.first;
        const Want& w = kv.second;
        if (slots_.count(key) || failedKeys_.count(key)) continue;
#ifndef MUTANT_THROWPROP_CAP
        if (slots_.size() >= MaxProps || perSource[key.source] >= PerSourceProps) {
            ++c_.capFull;
            continue;
        }
#endif
        if (budget == 0) continue;
        --budget;
        const held::Prop prop{w.desc.key, w.desc.path, w.desc.guid};
        const uint64_t token = api_.begin ? api_.begin(prop, w.at) : 0;
        if (!token) {
            ++c_.failed;
            failedKeys_.insert(key);
            continue;
        }
        Slot s;
        s.state = State::Loading;
        s.kind = w.desc.kind;
        s.propId = w.desc.propId;
        s.tag = w.tag;
        s.token = token;
        s.entity = 0;
        s.startedAt = f.nowMs;
        slots_.emplace(key, s);
        ++perSource[key.source];
        ++c_.begun;
    }
}

Api nativeApi(discovery::Sampler& s, std::function<uint64_t()> porter, std::function<void(const std::string&)> log) {
#ifndef _WIN32
    (void)s; (void)porter; (void)log;
    throw std::runtime_error("native throw-prop API requires Windows");
#else
    // Reuse held::nativeApi (pins all 13 spawner/streaming/remove/visible functions, identity checks, teardownPlan),
    // and additionally pin Entity_ExportedSetWorldTransform (0x2361ea0) for free-prop world placement.
    held::Api base = held::nativeApi(s, std::move(porter), std::move(log));
    static codepins::Once checkedPlace;
    checkedPlace.require(s, pins(), "throw prop placement");
    auto placeFn = reinterpret_cast<puppet::PlaceFn>(s.base + SetWorldTransform);
    Api a;
    a.begin = base.begin;
    a.poll = base.poll;
    a.visible = base.visible;
    a.end = base.end;
    a.alive = base.alive;
    a.forgetWorld = base.forgetWorld;
    a.place = [alive = base.alive, placeFn](uint64_t entity, const puppet::Transform& at) -> bool {
        if (!entity || !alive || !alive(entity) || !transformValid(at)) return false;
        placeFn(entity, &at);
        return true;
    };
    return a;
#endif
}
}  // namespace mod::throwprops
