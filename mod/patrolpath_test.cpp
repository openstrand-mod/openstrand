// Game-free tests for mod-owned DSPatrolPath registration, switching, safe teardown, world-change safety,
// readback (path/node/count) and visited-node tracking (patrolpath.h).
#include "patrolpath.h"
#include "xboxpins_test.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "../common/test_support.h"
using namespace mod::patrolpath;
namespace {

struct SparseMem {
    std::map<uint64_t, uint8_t> bytes;
    void write(uint64_t at, const void* p, size_t n) {
        const auto* b = static_cast<const uint8_t*>(p);
        for (size_t i = 0; i < n; ++i) bytes[at + i] = b[i];
    }
    bool read(uint64_t at, void* out, size_t n) const {
        auto* b = static_cast<uint8_t*>(out);
        for (size_t i = 0; i < n; ++i) {
            auto it = bytes.find(at + i);
            if (it == bytes.end()) return false;
            b[i] = it->second;
        }
        return true;
    }
    template<class T> void put(uint64_t at, const T& v) { write(at, &v, sizeof(T)); }
    template<class T> T get(uint64_t at) const {
        T v{};
        read(at, &v, sizeof(T));
        return v;
    }
};

constexpr uint64_t Image = 0x140000000ULL;
constexpr uint64_t WorldW = 0x20000000ULL;
constexpr uint64_t WorldW2 = 0x20001000ULL;
constexpr uint64_t MgrList = 0x20002000ULL;
constexpr uint64_t ObjMgr = 0x20003000ULL;
constexpr uint64_t Buckets = 0x20004000ULL;
constexpr uint64_t ActorMgr = 0x20005000ULL;
constexpr uint64_t PorterEnt = 0x20006000ULL;
constexpr uint64_t GamePath = 0x20007000ULL;
constexpr uint64_t ActorA = 0x20010000ULL;
constexpr uint64_t EntityA = 0x20011000ULL;
constexpr uint64_t CompsA = 0x20012000ULL;
constexpr uint64_t PatrolCompA = 0x20013000ULL;
constexpr uint64_t RouteStateA = 0x20014000ULL;
constexpr uint64_t ActorB = 0x20020000ULL;
constexpr uint64_t HeapBase = 0x30000000ULL;

struct FakeGame {
    SparseMem mem;
    uint64_t nextAlloc = HeapBase;
    std::set<uint64_t> allocated, freed;
    std::set<uint64_t> registered;
    std::set<uint64_t> cache;
    std::map<uint32_t, uint64_t> actors;
    std::vector<std::string> events;
    std::string logged;
    bool allocFailAt = false;
    int allocCountdown = -1;
    bool regAddFails = false;
    bool detachIgnores = false;
    int gameBaselinePaths = 3;

    FakeGame() {
        setupWorld(WorldW);
        // Two live actors (A realized with DSWarriorPatrolComponent, B unrealized).
        actors[0x2001] = ActorA;
        mem.put<uint8_t>(ActorA + ActorLive, 1);
        mem.put<uint32_t>(ActorA + ActorLod, 2);
        mem.put<uint64_t>(ActorA + ActorEntity, EntityA + EntityBias);
        mem.put<uint64_t>(ActorA + ActorPatrolPath, 0);
        mem.put<int32_t>(EntityA + ComponentCount, 1);
        mem.put<uint64_t>(EntityA + ComponentArray, CompsA);
        mem.put<uint64_t>(CompsA, PatrolCompA);
        mem.put<uint64_t>(PatrolCompA, Image + WarriorPatrolCompVtable);
        mem.put<uint64_t>(PatrolCompA + CompPrimaryRoute, RouteStateA);
        mem.put<uint64_t>(RouteStateA, Image + RouteStateVtable);
        mem.put<uint64_t>(RouteStateA + RouteAssigned, 0);
        mem.put<uint64_t>(RouteStateA + RouteActive, 0);
        mem.put<int32_t>(RouteStateA + RouteNodeIndex, -1);

        actors[0x2002] = ActorB;
        mem.put<uint8_t>(ActorB + ActorLive, 1);
        mem.put<uint32_t>(ActorB + ActorLod, 0);
        mem.put<uint64_t>(ActorB + ActorPatrolPath, 0);
        mem.put<int32_t>(ActorB + ActorSavedNode, -1);
    }

    void setupWorld(uint64_t W) {
        mem.put<uint64_t>(Image + WorldRegistrySlot, W);
        mem.put<uint64_t>(W, Image + WorldRegistryVtable);
        mem.put<int32_t>(W + WorldRegistryDefer, 0);
        mem.put<uint8_t>(W + WorldRegistryTeardown, 0);
        mem.put<int32_t>(W + WorldRegistryManagers, 1);
        mem.put<uint64_t>(W + WorldRegistryManagers + 8, MgrList);
        mem.put<uint64_t>(MgrList, ObjMgr);
        // Two TypeBuckets: one unrelated RTTI (count 5) and one DSPatrolPath (count = baseline + registered.size()).
        mem.put<int32_t>(ObjMgr + ManagerBuckets, 2);
        mem.put<uint64_t>(ObjMgr + ManagerBuckets + 8, Buckets);
        mem.put<uint64_t>(Buckets + BucketType, Image + 0x45969f0);
        mem.put<int32_t>(Buckets + BucketCount, 5);
        mem.put<uint64_t>(Buckets + BucketStride + BucketType, Image + PathTypeRtti);
        syncBucketCount();
    }

    void syncBucketCount() {
        mem.put<int32_t>(Buckets + BucketStride + BucketCount, gameBaselinePaths + int32_t(registered.size()));
    }

    mod::discovery::Sampler sampler() {
        return mod::discovery::Sampler([this](uint64_t at, void* out, size_t n) { return mem.read(at, out, n); }, Image);
    }

    Gate gate() const {
        Gate g;
        g.lab = true; g.gameThread = true; g.loaded = true; g.release = false;
        g.worldRegistry = WorldW; g.manager = ActorMgr; g.porter = PorterEnt;
        return g;
    }

    Log logFn() {
        return [this](const std::string& line) { logged += line; };
    }

    Api api() {
        Api a;
        a.alloc = [this](uint64_t sz) -> uint64_t {
            if (allocCountdown == 0) return 0;
            if (allocCountdown > 0) --allocCountdown;
            const uint64_t p = nextAlloc;
            nextAlloc += (sz + 0xfffULL) & ~0xfffULL;
            std::vector<uint8_t> z(size_t(sz), 0);
            mem.write(p, z.data(), z.size());
            allocated.insert(p);
            return p;
        };
        a.free = [this](uint64_t p) {
            if (!p) return;
            CHECK(allocated.count(p) && !freed.count(p));
            freed.insert(p);
            events.push_back("free");
        };
        a.constructPath = [this](uint64_t p) {
            mem.put<uint64_t>(p, Image + PathVtable);
            events.push_back("ctor_path");
        };
        a.constructNode = [this](uint64_t nd) {
            mem.put<uint64_t>(nd, Image + NodeVtable);
            events.push_back("ctor_node");
        };
        a.releaseObject = [this](uint64_t obj) {
            if (!obj) return;
            events.push_back("release");
            const uint32_t rc = mem.get<uint32_t>(obj + RefCount);
            CHECK(rc > 0);
            if (rc == 0) return;
            const uint32_t next = rc - 1;
            mem.put<uint32_t>(obj + RefCount, next);
            if (next == 0) {
                // Mirror ~DSPatrolPath: release each node and free Nodes.data, then free path itself.
                if (mem.get<uint64_t>(obj) == Image + PathVtable) {
                    // Crash mode #2 oracle: freeing a path while DSPatrolPathManager cache still holds it!
                    CHECK(!cache.count(obj));
                    const int32_t n = mem.get<int32_t>(obj + PathNodesCount);
                    const uint64_t buf = mem.get<uint64_t>(obj + PathNodesData);
                    for (int32_t i = 0; i < n && buf; ++i) {
                        const uint64_t nd = mem.get<uint64_t>(buf + 8 * uint64_t(i));
                        if (nd) {
                            const uint32_t nrc = mem.get<uint32_t>(nd + RefCount);
                            CHECK(nrc > 0);
                            mem.put<uint32_t>(nd + RefCount, nrc - 1);
                            if (nrc == 1) freed.insert(nd);
                        }
                    }
                    if (buf) freed.insert(buf);
                }
                freed.insert(obj);
            }
        };
        a.registryAdd = [this](uint64_t W, uint64_t obj, uint32_t activate) {
            CHECK(W == WorldW && activate == 1);
            events.push_back("reg_add");
            if (regAddFails) return;
            registered.insert(obj);
            const uint32_t rc = mem.get<uint32_t>(obj + RefCount);
            mem.put<uint32_t>(obj + RefCount, rc + 1);
            syncBucketCount();
        };
        a.registryRemove = [this](uint64_t W, uint64_t obj, uint32_t deactivate) {
            CHECK(W == WorldW && deactivate == 1);
            events.push_back("reg_remove");
            if (registered.erase(obj)) {
                const uint32_t rc = mem.get<uint32_t>(obj + RefCount);
                CHECK(rc > 0);
                mem.put<uint32_t>(obj + RefCount, rc - 1);
                syncBucketCount();
            }
        };
        a.registryContains = [this](uint64_t W, uint64_t obj) -> bool {
            return W == WorldW && registered.count(obj) != 0;
        };
        a.clearCache = [this]() {
            events.push_back("clear_cache");
            cache.clear();
        };
        a.updateCache = [this](uint8_t) {
            events.push_back("update_cache");
            cache = registered;
        };
        a.sendPatrolPath = [this](uint32_t id, uint64_t path) {
            events.push_back(path ? "send_set" : "send_clear");
            if (!path && detachIgnores) return;
            auto it = actors.find(id);
            if (it == actors.end()) return;
            const uint64_t act = it->second;
            mem.put<uint64_t>(act + ActorPatrolPath, path);
            if (act == ActorA) {
                mem.put<uint64_t>(RouteStateA + RouteAssigned, path);
                mem.put<uint64_t>(RouteStateA + RouteActive, path);
                mem.put<int32_t>(RouteStateA + RouteNodeIndex, path ? 0 : -1);
            }
        };
        a.claimPath = [this](uint32_t, uint64_t) { events.push_back("claim"); };
        a.unclaimPath = [this](uint32_t, uint64_t) { events.push_back("unclaim"); };
        a.findActor = [this](uint32_t id) -> uint64_t {
            auto it = actors.find(id);
            return it == actors.end() ? 0 : it->second;   // the manager finds an actor whether live or not
        };
        a.poke = [this](uint64_t at, const void* from, size_t n) { mem.write(at, from, n); };
        return a;
    }
};

void testGates() {
    Gate g;
    g.lab = true; g.gameThread = true; g.loaded = true; g.release = false;
    g.worldRegistry = WorldW; g.manager = ActorMgr; g.porter = PorterEnt;
    CHECK(refusal(g).empty());
    { Gate r = g; r.release = true; CHECK(!refusal(r).empty()); }
    { Gate r = g; r.lab = false; CHECK(!refusal(r).empty()); }
    { Gate r = g; r.gameThread = false; CHECK(!refusal(r).empty()); }
    { Gate r = g; r.loaded = false; CHECK(!refusal(r).empty()); }
    { Gate r = g; r.worldRegistry = 0; CHECK(!refusal(r).empty()); }
    { Gate r = g; r.manager = 0; CHECK(!refusal(r).empty()); }
    { Gate r = g; r.porter = 0; CHECK(!refusal(r).empty()); }
}

void testPoints() {
    auto h = buildHoldPoints({100, 200, 30}, 5.0);
    CHECK(h.size() == 4);
    for (const auto& p : h) CHECK(std::fabs(std::hypot(p[0] - 100, p[1] - 200) - 5.0) < 1e-6 && p[2] == 30.0);
    // Clamps tiny radius to MinHoldRadius.
    auto hSmall = buildHoldPoints({0, 0, 0}, 0.1);
    CHECK(hSmall.size() == 4 && std::fabs(std::hypot(hSmall[0][0], hSmall[0][1]) - mod::spawnreg::LeashRingM) < 1e-6);
    CHECK(buildHoldPoints({std::nan(""), 0, 0}, 4.0).empty());
    // Deduplicates consecutive identical points and applies ground snap.
    auto prep = preparePoints({{0, 0, 1}, {0.01, 0, 1}, {10, 0, 1}, {20, 0, 1}},
                              [](double x, double, double) -> std::optional<double> { return 50.0 + x; });
    CHECK(prep.size() == 3 && prep[0][2] == 50.0 && prep[1][2] == 60.0 && prep[2][2] == 70.0);
}

void testCreateSwitchTeardown() {
    FakeGame f;
    Store st;
    auto s = f.sampler();
    auto api = f.api();
    std::string why;

    // Baseline path count only counts DSPatrolPath bucket (not the 5 objects in the other bucket).
    auto baseCount = countRegisteredPaths(s, Image);
    CHECK(baseCount && *baseCount == 3);

    // Create a 4-node warrior route.
    Spec sp;
    sp.type = PathType::Warrior;
    sp.points = {{10, 20, 5}, {25, 20, 5}, {25, 35, 5}, {10, 35, 5}};
    sp.backAndForth = true;
    const uint64_t path = st.create(s, Image, 7, sp, f.gate(), api, f.logFn(), why);
    CHECK(path != 0 && why.empty() && st.count() == 1 && st.isOurs(path) && !st.isOurs(GamePath));
    CHECK(f.mem.get<uint32_t>(path + RefCount) == 2);
    CHECK(f.mem.get<int32_t>(path + PathNodesCount) == 4);
    CHECK(f.mem.get<uint8_t>(path + PathTypeOffset) == uint8_t(PathType::Warrior));
    CHECK(f.mem.get<uint8_t>(path + PathBackAndForth) == 1);
    // Distinct non-zero UUIDs on path and nodes.
    const Uuid pu = f.mem.get<Uuid>(path + ObjectUuid);
    CHECK(std::memcmp(pu.data(), "openstrp", 8) == 0);
    const auto afterCount = countRegisteredPaths(s, Image);
    CHECK(afterCount && *afterCount == 4);

    // Switch actor A (realized) and actor B (unrealized) onto our path.
    CHECK(st.assign(s, 7, 0x2001, ActorA, f.gate(), api, f.logFn()));
    CHECK(st.assign(s, 7, 0x2002, ActorB, f.gate(), api, f.logFn()));

    // Readback: actor A shows ours + node 0; game path shows "game"; cleared shows "none".
    const auto mpA = readMemberPatrol(s, Image, ActorA);
    CHECK(mpA.readable && mpA.activePath == path && mpA.node && *mpA.node == 0);
    CHECK(st.ownerLabel(mpA) == std::optional<std::string>("ours"));
    // Component path overrides actor+0x348 when component holds a game path.
    f.mem.put<uint64_t>(RouteStateA + RouteActive, GamePath);
    const auto mpGame = readMemberPatrol(s, Image, ActorA);
    CHECK(mpGame.activePath == GamePath && st.ownerLabel(mpGame) == std::optional<std::string>("game"));
    f.mem.put<uint64_t>(RouteStateA + RouteActive, path);

    // Teardown order: send_clear -> unclaim -> reg_remove -> clear_cache -> release (cache cleared BEFORE release!).
    f.events.clear();
    CHECK(st.teardownGroup(s, Image, 7, f.gate(), api, f.logFn()));
    CHECK(st.count() == 0 && !st.isOurs(path));
    auto countBack = countRegisteredPaths(s, Image);
    CHECK(countBack && *countBack == 3);
    // Every allocation (path, nodes buffer, 4 nodes) was freed via releaseObject / ~DSPatrolPath!
    CHECK(f.freed == f.allocated && f.allocated.size() == 6);
    auto posOf = [&](const std::string& ev) {
        return std::find(f.events.begin(), f.events.end(), ev) - f.events.begin();
    };
    CHECK(posOf("send_clear") < posOf("reg_remove"));
    CHECK(posOf("reg_remove") < posOf("clear_cache"));
    CHECK(posOf("clear_cache") < posOf("release"));
    CHECK(f.events.back() == "update_cache" && posOf("release") < posOf("update_cache"));   // refilled without our path
    // After teardown, actor A reads "none".
    const auto mpNone = readMemberPatrol(s, Image, ActorA);
    CHECK(mpNone.readable && mpNone.activePath == 0 && st.ownerLabel(mpNone) == std::optional<std::string>("none"));
}

void testRefusalsAndSafety() {
    // 1. Fewer than 2 nodes refused with honest fallback.
    {
        FakeGame f; Store st; auto s = f.sampler(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{1, 2, 3}};
        CHECK(st.create(s, Image, 1, sp, f.gate(), f.api(), f.logFn(), why) == 0);
        CHECK(!why.empty() && st.fallbackReason(1) == why && f.logged.find("falling back") != std::string::npos);
        CHECK(f.allocated.empty());
    }
    // 2. Unsupported PathType refused.
    {
        FakeGame f; Store st; auto s = f.sampler(); std::string why;
        Spec sp; sp.type = PathType::None; sp.points = {{0, 0, 0}, {10, 0, 0}};
        CHECK(st.create(s, Image, 2, sp, f.gate(), f.api(), f.logFn(), why) == 0);
    }
    // 3. World registry tearing down or deferring refused.
    {
        FakeGame f; Store st; auto s = f.sampler(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}};
        f.mem.put<uint8_t>(WorldW + WorldRegistryTeardown, 1);
        CHECK(st.create(s, Image, 3, sp, f.gate(), f.api(), f.logFn(), why) == 0);
        f.mem.put<uint8_t>(WorldW + WorldRegistryTeardown, 0);
        f.mem.put<int32_t>(WorldW + WorldRegistryDefer, 1);
        CHECK(st.create(s, Image, 4, sp, f.gate(), f.api(), f.logFn(), why) == 0);
    }
    // 4. Failed registry registration rolls back and frees everything cleanly.
    {
        FakeGame f; f.regAddFails = true; Store st; auto s = f.sampler(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}};
        CHECK(st.create(s, Image, 5, sp, f.gate(), f.api(), f.logFn(), why) == 0);
        CHECK(st.count() == 0 && f.freed == f.allocated && !f.allocated.empty());
    }
    // 5. Partial node allocation failure rolls back cleanly without leaking path/buffer/earlier nodes.
    {
        FakeGame f; f.allocCountdown = 3; // path + buf + node 0 succeed; node 1 fails
        Store st; auto s = f.sampler(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}, {20, 0, 0}};
        CHECK(st.create(s, Image, 6, sp, f.gate(), f.api(), f.logFn(), why) == 0);
        CHECK(f.freed == f.allocated && f.allocated.size() == 3);
    }
    // 6. Teardown refused if a live actor still holds the raw pointer (crash mode #1)!
    {
        FakeGame f; Store st; auto s = f.sampler(); auto api = f.api(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}};
        const uint64_t path = st.create(s, Image, 8, sp, f.gate(), api, f.logFn(), why);
        CHECK(path != 0 && st.assign(s, 8, 0x2001, ActorA, f.gate(), api, f.logFn()));
        f.detachIgnores = true;
        CHECK(!st.teardownGroup(s, Image, 8, f.gate(), api, f.logFn()));
        CHECK(st.count() == 1 && f.registered.count(path) == 1 && !f.freed.count(path));
        // Once detach works, teardown succeeds cleanly.
        f.detachIgnores = false;
        CHECK(st.teardownGroup(s, Image, 8, f.gate(), api, f.logFn()));
        CHECK(st.count() == 0 && f.freed.count(path) == 1);
    }
    // 7. World change discards handles WITHOUT calling registryRemove or releaseObject (crash mode #5)!
    {
        FakeGame f; Store st; auto s = f.sampler(); auto api = f.api(); std::string why;
        Spec sp; sp.type = PathType::Warrior; sp.points = {{0, 0, 0}, {10, 0, 0}};
        CHECK(st.create(s, Image, 9, sp, f.gate(), api, f.logFn(), why) != 0);
        f.events.clear();
        CHECK(st.world(WorldW2, ActorMgr, PorterEnt, true, f.logFn()));
        CHECK(st.count() == 0 && f.events.empty());
        // Teardown after world change is also a clean no-op.
        CHECK(st.teardownGroup(s, Image, 9, f.gate(), api, f.logFn()) && f.events.empty());
    }
    // 8. route.mode=once detaches actor once it reaches the last node.
    {
        FakeGame f; Store st; auto s = f.sampler(); auto api = f.api(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}, {20, 0, 0}}; sp.once = true;
        const uint64_t path = st.create(s, Image, 10, sp, f.gate(), api, f.logFn(), why);
        CHECK(path != 0 && st.assign(s, 10, 0x2001, ActorA, f.gate(), api, f.logFn()));
        CHECK(st.finishOnce(s, 10, 0x2001, f.gate(), api, f.logFn()));
        CHECK(f.mem.get<uint64_t>(ActorA + ActorPatrolPath) == 0);
    }
    // 9. release: a follow member given the path to start a walk is detached; again is a no-op (nothing sent).
    {
        FakeGame f; Store st; auto s = f.sampler(); auto api = f.api(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {3, 0, 0}, {3, 3, 0}, {0, 3, 0}};
        CHECK(st.create(s, Image, 12, sp, f.gate(), api, f.logFn(), why) != 0 && st.assign(s, 12, 0x2001, ActorA, f.gate(), api, f.logFn()));
        f.events.clear();
        CHECK(st.release(s, 12, 0x2001, f.gate(), api) && f.mem.get<uint64_t>(ActorA + ActorPatrolPath) == 0);
        CHECK(f.events.size() == 1 && f.events[0] == "send_clear");
        CHECK(st.release(s, 12, 0x2001, f.gate(), api) && f.events.size() == 1);
        CHECK(st.release(s, 99, 0x2001, f.gate(), api));   // no path of that group: nothing held
    }
}

void testTeardownEdges() {
    // 1. The registry defers removes (W+0x30 != 0): teardown waits (path kept, registered, not freed), then runs.
    {
        FakeGame f; Store st; auto s = f.sampler(); auto api = f.api(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}};
        const uint64_t path = st.create(s, Image, 11, sp, f.gate(), api, f.logFn(), why);
        CHECK(path != 0 && st.made() == 1);
        f.mem.put<int32_t>(WorldW + WorldRegistryDefer, 2);
        CHECK(!st.teardownGroup(s, Image, 11, f.gate(), api, f.logFn()));
        CHECK(st.count() == 1 && f.registered.count(path) && !f.freed.count(path) && st.discarded() == 0);
        // Off the game thread: also waits.
        f.mem.put<int32_t>(WorldW + WorldRegistryDefer, 0);
        Gate off = f.gate(); off.gameThread = false;
        CHECK(!st.teardownGroup(s, Image, 11, off, api, f.logFn()) && st.count() == 1);
        CHECK(st.teardownGroup(s, Image, 11, f.gate(), api, f.logFn()));
        CHECK(st.count() == 0 && !f.registered.count(path) && f.freed.count(path) && st.torn() == 1);
    }
    // 2. A member not live (derealized) that still holds our path at +0x348 is cleared before the path is freed.
    {
        FakeGame f; Store st; auto s = f.sampler(); auto api = f.api(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}};
        const uint64_t path = st.create(s, Image, 12, sp, f.gate(), api, f.logFn(), why);
        CHECK(st.assign(s, 12, 0x2001, ActorA, f.gate(), api, f.logFn()));
        CHECK(st.assign(s, 12, 0x2002, ActorB, f.gate(), api, f.logFn()));
        f.mem.put<uint8_t>(ActorB + ActorLive, 0);
        CHECK(st.teardownGroup(s, Image, 12, f.gate(), api, f.logFn()));
        CHECK(f.mem.get<uint64_t>(ActorB + ActorPatrolPath) != path && f.freed.count(path));
    }
    // 3. A member not live whose clear is ignored: the path is kept (logged once), freed once it lets go.
    {
        FakeGame f; Store st; auto s = f.sampler(); auto api = f.api(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}};
        const uint64_t path = st.create(s, Image, 13, sp, f.gate(), api, f.logFn(), why);
        CHECK(st.assign(s, 13, 0x2002, ActorB, f.gate(), api, f.logFn()));
        f.mem.put<uint8_t>(ActorB + ActorLive, 0);
        f.detachIgnores = true;
        CHECK(!st.teardownGroup(s, Image, 13, f.gate(), api, f.logFn()));
        CHECK(!st.teardownGroup(s, Image, 13, f.gate(), api, f.logFn()));
        size_t told = 0;
        for (size_t at = 0; (at = f.logged.find("teardown deferred", at)) != std::string::npos; ++at) ++told;
        CHECK(told == 1 && !f.freed.count(path));
        f.detachIgnores = false;
        CHECK(st.teardownGroup(s, Image, 13, f.gate(), api, f.logFn()) && f.freed.count(path));
    }
    // 3b. An assigned id the game gave to another actor since (it walks a game path): left alone.
    {
        FakeGame f; Store st; auto s = f.sampler(); auto api = f.api(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}};
        const uint64_t path = st.create(s, Image, 16, sp, f.gate(), api, f.logFn(), why);
        CHECK(st.assign(s, 16, 0x2001, ActorA, f.gate(), api, f.logFn()));
        f.mem.put<uint64_t>(ActorA + ActorPatrolPath, GamePath);
        f.mem.put<uint64_t>(RouteStateA + RouteAssigned, GamePath);
        f.mem.put<uint64_t>(RouteStateA + RouteActive, GamePath);
        f.events.clear();
        CHECK(st.teardownGroup(s, Image, 16, f.gate(), api, f.logFn()) && f.freed.count(path));
        CHECK(std::find(f.events.begin(), f.events.end(), "send_clear") == f.events.end());
        CHECK(f.mem.get<uint64_t>(ActorA + ActorPatrolPath) == GamePath);
    }
    // 3c. Its component still walks our path though +0x348 changed: cleared before the free.
    {
        FakeGame f; Store st; auto s = f.sampler(); auto api = f.api(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}};
        const uint64_t path = st.create(s, Image, 17, sp, f.gate(), api, f.logFn(), why);
        CHECK(st.assign(s, 17, 0x2001, ActorA, f.gate(), api, f.logFn()));
        f.mem.put<uint64_t>(ActorA + ActorPatrolPath, GamePath);
        f.events.clear();
        CHECK(st.teardownGroup(s, Image, 17, f.gate(), api, f.logFn()) && f.freed.count(path));
        CHECK(f.mem.get<uint64_t>(RouteStateA + RouteActive) != path);
    }
    // 4. No claim made (no claim callback): no unclaim either.
    {
        FakeGame f; Store st; auto s = f.sampler(); auto api = f.api(); api.claimPath = nullptr; std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}};
        CHECK(st.create(s, Image, 14, sp, f.gate(), api, f.logFn(), why) != 0);
        CHECK(st.assign(s, 14, 0x2001, ActorA, f.gate(), api, f.logFn()));
        f.events.clear();
        CHECK(st.teardownGroup(s, Image, 14, f.gate(), api, f.logFn()));
        CHECK(std::find(f.events.begin(), f.events.end(), "unclaim") == f.events.end());
    }
    // 5. A world change counts discarded paths; resetCounts starts the counts again.
    {
        FakeGame f; Store st; auto s = f.sampler(); auto api = f.api(); std::string why;
        Spec sp; sp.type = PathType::Mule; sp.points = {{0, 0, 0}, {10, 0, 0}};
        CHECK(st.create(s, Image, 15, sp, f.gate(), api, f.logFn(), why) != 0);
        CHECK(st.world(WorldW2, ActorMgr, PorterEnt, true, f.logFn()) && st.discarded() == 1 && st.torn() == 0);
        st.resetCounts();
        CHECK(st.made() == 0 && st.discarded() == 0);
    }
}

void testStall() {
    CHECK(!nativeStalled(0, 100000, std::nullopt));                   // not watched yet
    CHECK(!nativeStalled(1000, 1000 + UnreadStallMs - 1, std::nullopt));   // too early
    CHECK(nativeStalled(1000, 1000 + UnreadStallMs, std::nullopt));    // no node read: the game's patrol is not running it
    CHECK(!nativeStalled(1000, 1000 + UnreadStallMs, int64_t(0)));     // a node read: it gets StallMs to move
    CHECK(!nativeStalled(1000, 1000 + StallMs - 1, int64_t(0)));
    CHECK(nativeStalled(1000, 1000 + StallMs, int64_t(0)));
    CHECK(!nativeStalled(1000, 1000 + StallMs, int64_t(1)));          // it walks
    CHECK(!nativeStalled(5000, 1000, std::nullopt));                  // clock before since
    CHECK(!nativeStalled(1000, 1000 + 2 * StallMs, int64_t(0), 1000 + 2 * StallMs - 500));   // on his way to a node 80 m off
    CHECK(nativeStalled(1000, 1000 + 2 * StallMs, int64_t(0), 1000 + StallMs));               // he walked, and stands since
    CHECK(nativeStalled(1000, 1000 + UnreadStallMs, std::nullopt, 1000 + UnreadStallMs));      // no node read: wandering is not walking the path
}

void testVisitTracker() {
    VisitTracker vt;
    CHECK(!vt.visited(ActorA).has_value());
    // Observing the initial node does NOT count as visited yet (must actually reach/leave nodes).
    vt.observe(ActorA, 0);
    CHECK(vt.visited(ActorA) && *vt.visited(ActorA) == 0);
    vt.observe(ActorA, 0);
    CHECK(*vt.visited(ActorA) == 0);
    // Moving 0 -> 1 -> 2 -> 3 marks nodes {0, 1, 2} = 3 visited!
    vt.observe(ActorA, 1);
    CHECK(*vt.visited(ActorA) == 1);
    vt.observe(ActorA, 2);
    CHECK(*vt.visited(ActorA) == 2);
    vt.observe(ActorA, 3);
    CHECK(*vt.visited(ActorA) == 3);
    // Looping back 3 -> 0 marks node 3 too = 4 visited.
    vt.observe(ActorA, 0);
    CHECK(*vt.visited(ActorA) == 4);
    vt.clear();
    CHECK(!vt.visited(ActorA).has_value());
}

// One counter per member: nodes reached by the game's patrol and by the forced-destination fallback (live mx9: a route
// member that stalled walked by steering and kept visited=0), each node once; the stall check reads the native ones.
void testVisitBothWays() {
    VisitTracker vt;
    // Native: target 0, then 1 (node 0 reached); then the stall fallback steers it past 1 and 2 and back to 0.
    vt.observe(ActorA, 0);
    vt.observe(ActorA, 1);
    CHECK(*vt.visited(ActorA) == 1 && *vt.nativeVisited(ActorA) == 1);
    vt.steered(ActorA, 1);
    CHECK(*vt.visited(ActorA) == 2);
    vt.steered(ActorA, 2);
    vt.steered(ActorA, 0);                      // node 0 again: reached natively before, counted once
    CHECK(*vt.visited(ActorA) == 3);
    CHECK(*vt.nativeVisited(ActorA) == 1);      // steering does not make a dead patrol look alive
    // A member that only ever walked by steering (its native node unread): counted from the first node it passed.
    vt.steered(ActorB, 0);
    CHECK(vt.visited(ActorB) && *vt.visited(ActorB) == 1);
    CHECK(!vt.nativeVisited(ActorB));   // steered only: the game's patrol gave no node yet
    // A native read after steering starts its own transitions (no phantom node -1).
    vt.observe(ActorB, 2);
    CHECK(*vt.visited(ActorB) == 1 && *vt.nativeVisited(ActorB) == 0);
    vt.observe(ActorB, 3);
    CHECK(*vt.visited(ActorB) == 2 && *vt.nativeVisited(ActorB) == 1);
    vt.steered(ActorB, -1);
    CHECK(*vt.visited(ActorB) == 2);
    // The stall check fed from nativeVisited: a member steered past nodes with a dead native patrol still stalls.
    VisitTracker only;
    only.steered(ActorA, 0); only.steered(ActorA, 1);
    CHECK(nativeStalled(1000, 1000 + StallMs, only.nativeVisited(ActorA)));
    // Live 2026-11-27 (solo.mule.route, visited null): a member steered by the leash before any native node is still
    // unread natively and hands over after UnreadStallMs, not StallMs.
    CHECK(nativeStalled(1000, 1000 + UnreadStallMs, only.nativeVisited(ActorA)));
    // A native node read, then steered past two: the stall check still counts the native ones alone.
    VisitTracker read;
    read.observe(ActorA, 0); read.steered(ActorA, 1); read.steered(ActorA, 2);
    CHECK(*read.visited(ActorA) == 2);
    CHECK(nativeStalled(1000, 1000 + StallMs, read.nativeVisited(ActorA)));
}

// The hold leash and what drives a member (live mx9: an alert soldier on hold left its loop for the porter, 23.5 m out).
void testDrive() {
    DriveIn in; in.ownsPath = true; in.hold = true; in.radius = 5;
    in.fromHold = 4; CHECK(drive(in).drive == Drive::Native && !drive(in).leashed);
    in.fromHold = 5 + LeashMarginM; CHECK(drive(in).drive == Drive::Native);          // on the edge: still the patrol
    in.fromHold = 5 + LeashMarginM + 0.1;
    auto out = drive(in); CHECK(out.drive == Drive::Steer && out.leashed);
    // Hysteresis: steered back until within move.radius, then the game's patrol again.
    in.leashed = true; in.fromHold = 6; out = drive(in); CHECK(out.drive == Drive::Steer && out.leashed);
    in.fromHold = 5; out = drive(in); CHECK(out.drive == Drive::Native && !out.leashed);
    // Far off (23.5 m): leashed whatever its awareness (an alert member is held as well).
    in.leashed = false; in.fromHold = 23.5; CHECK(drive(in).drive == Drive::Steer);
    // move.engage and the porter inside it: its own AI, the leash let go.
    in.engaged = true; out = drive(in); CHECK(out.drive == Drive::Free && !out.leashed);
    in.engaged = false;
    // A route is not leashed (it walks its points wherever they are).
    DriveIn r = in; r.hold = false; r.fromHold = 100; CHECK(drive(r).drive == Drive::Native);
    // Stalled, or no path of its own: forced destination throughout.
    DriveIn st = in; st.fromHold = 1; st.stalled = true; CHECK(drive(st).drive == Drive::Steer);
    DriveIn none = in; none.fromHold = 1; none.ownsPath = false; CHECK(drive(none).drive == Drive::Steer);
    DriveIn nan = in; nan.fromHold = std::nan(""); CHECK(drive(nan).drive == Drive::Native);
    CHECK(std::string(driveName(Drive::Free)) == "free" && std::string(driveName(Drive::Steer)) == "steer");
}

// The fallback's patrol uses the path's own node indices and goes on from the native node.
void testSteerPatrol() {
    const std::vector<Vec3> pts{{0, 0, 0}, {10, 0, 0}, {10, 10, 0}};
    auto p = steerPatrol(pts, mod::spawnreg::RouteMode::Loop, 0, 1, 2);
    CHECK(p.nodes.size() == 3 && p.next == 2 && p.nodes[2] == pts[2]);
    CHECK(steerPatrol(pts, mod::spawnreg::RouteMode::Loop, 0, 1, std::nullopt).next == 0);
    CHECK(steerPatrol(pts, mod::spawnreg::RouteMode::Loop, 0, 1, 7).next == 0);     // out of range: from the first
    CHECK(steerPatrol(pts, mod::spawnreg::RouteMode::Loop, 0, 1, -1).next == 0);
    auto two = steerPatrol(pts, mod::spawnreg::RouteMode::Loop, 1, 2, 1);           // a little apart, same indices
    CHECK(two.next == 1 && two.nodes.size() == 3 && two.nodes[1] != pts[1]);
}
}

// The Xbox build: the message release's pin holds that build's bytes and refuses the pinned ones there, and the message goes in rdx.
void testXboxMsgDtor() {
    const auto& t = msgDtorPin();
    CHECK(t.size() == 1 && mod::xboxpins::withXbox(t) == 1);
    const std::string why = mod::xboxpins::problems(t);
    if (!why.empty()) std::fprintf(stderr, "%s\n", why.c_str());
    CHECK(why.empty());
    CHECK(msgDtorInRdx("xbox") && !msgDtorInRdx("") && !msgDtorInRdx("epic"));
}

// The Xbox build: every called function's pin names that build's bytes (the ones with other bytes there), and refuses the pinned ones.
void testXboxPins() {
    for (const auto* t : {&pinTable(), &xboxUnclaimPins()}) {
        const std::string why = mod::xboxpins::problems(*t);
        if (!why.empty()) std::fprintf(stderr, "%s\n", why.c_str());
        CHECK(why.empty());
    }
    CHECK(pinTable().size() == 13 && mod::xboxpins::withXbox(pinTable()) == 11);   // the release and the actor lookup keep their bytes
    CHECK(xboxUnclaimPins().size() == 2 && mod::xboxpins::withXbox(xboxUnclaimPins()) == 2);
}

// The Xbox build's unclaim: lock, find the uuid in the claim map, erase what was found, unlock; nothing erased for a missing uuid.
void testUnclaimByUuid() {
    std::vector<std::string> log;
    UnclaimOps ops;
    int found = 3;
    ops.lock = [&](uint64_t l) { log.push_back("lock " + std::to_string(l)); };
    ops.unlock = [&](uint64_t l) { log.push_back("unlock " + std::to_string(l)); };
    ops.find = [&](uint64_t m, const Uuid& k) { log.push_back("find " + std::to_string(m) + " " + std::to_string(k[0])); return found; };
    ops.erase = [&](uint64_t m, int i) { log.push_back("erase " + std::to_string(m) + " " + std::to_string(i)); };
    Uuid key{}; key[0] = 9;
    unclaimByUuid(1000, key, ops);
    CHECK((log == std::vector<std::string>{"lock 1216", "find 1120 9", "erase 1120 3", "unlock 1216"}));
    log.clear(); found = -1;
    unclaimByUuid(1000, key, ops);
    CHECK((log == std::vector<std::string>{"lock 1216", "find 1120 9", "unlock 1216"}));
    log.clear();
    unclaimByUuid(0, key, ops);
    CHECK(log.empty());
}

int main() {
    testXboxPins();
    testUnclaimByUuid();
    testXboxMsgDtor();
    testGates();
    testPoints();
    testCreateSwitchTeardown();
    testRefusalsAndSafety();
    testTeardownEdges();
    testStall();
    testVisitTracker();
    testVisitBothWays();
    testDrive();
    testSteerPatrol();
    if (failures) {
        std::fprintf(stderr, "patrolpath: %d oracle(s) failed\n", failures);
        return 1;
    }
    std::puts("patrolpath: gates, registration, switching, teardown, world-change and reads ok");
    return 0;
}
