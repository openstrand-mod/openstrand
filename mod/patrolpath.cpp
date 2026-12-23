#include "patrolpath.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include "codepins.h"
#include "image.h"
#include "gamelayout.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <sstream>
#include <stdexcept>
namespace mod::patrolpath {
namespace {
template<class T> bool rd(const discovery::Sampler& s, uint64_t at, T& out) {
    return at != 0 && s.read(at, &out, sizeof(T));
}
template<class T> T get(const discovery::Sampler& s, uint64_t at, T fallback = T{}) {
    T v{};
    return rd(s, at, v) ? v : fallback;
}
std::string hex(uint64_t v) {
    std::ostringstream o;
    o << "0x" << std::hex << v;
    return o.str();
}
bool finitePoint(const Vec3& p) {
    for (double v : p) {
        if (!std::isfinite(v) || std::fabs(v) > MaxCoordinate) return false;
    }
    return true;
}
bool validType(PathType t) {
#ifdef MUTANT_PATROLPATH_ANY_TYPE
    (void)t;
    return true;
#else
    return t == PathType::Mule || t == PathType::Warrior;
#endif
}
// Ok: add/remove act at once. Busy: the registry defers adds and removes now (try again later). Gone: no registry,
// another object, unreadable or tearing down (its objects go with it: never call into it).
enum class Registry { Ok, Busy, Gone };
Registry registryState(const discovery::Sampler& s, mod::ImageBase base, uint64_t W, std::string& why) {
    if (!W) { why = "world object registry W is null"; return Registry::Gone; }
    uint64_t vt = 0;
    if (!rd(s, W, vt) || vt != base + WorldRegistryVtable) {
        why = "world object registry vtable mismatch";
        return Registry::Gone;
    }
    uint8_t tearingDown = 1;
    if (!rd(s, W + WorldRegistryTeardown, tearingDown)) {
        why = "world object registry teardown flag unreadable";
        return Registry::Gone;
    }
#ifndef MUTANT_PATROLPATH_TEARDOWN_ALLOW
    if (tearingDown != 0) {
        why = "world object registry teardown in progress";
        return Registry::Gone;
    }
#endif
    int32_t deferDepth = -1;
    if (!rd(s, W + WorldRegistryDefer, deferDepth)) {
        why = "world object registry defer depth unreadable";
        return Registry::Gone;
    }
#ifndef MUTANT_PATROLPATH_DEFER_ALLOW
    if (deferDepth != 0) {
        why = "world object registry defer depth non-zero (" + std::to_string(deferDepth) + ")";
        return Registry::Busy;
    }
#endif
    return Registry::Ok;
}
}

const char* typeName(PathType t) {
    switch (t) {
        case PathType::Mule: return "mule";
        case PathType::MuleVehicle: return "mule_vehicle";
        case PathType::Warrior: return "warrior";
        case PathType::Cliff: return "cliff";
        default: return "none";
    }
}

std::string refusal(const Gate& g) {
#ifndef MUTANT_PATROLPATH_RELEASE_ALLOW
    if (g.release) return "mod-owned patrol paths are refused in release builds (unverified live)";
#endif
#ifndef MUTANT_PATROLPATH_LAB_ALLOW
    if (!g.lab) return "mod-owned patrol paths are lab-only until verified live (needs puppet_probe)";
#endif
#ifndef MUTANT_PATROLPATH_THREAD_ALLOW
    if (!g.gameThread) return "not on the game thread";
#endif
#ifndef MUTANT_PATROLPATH_LOADED_ALLOW
    if (!g.loaded) return "world is not loaded or settled";
#endif
    if (!g.worldRegistry) return "world object registry unavailable";
    if (!g.manager) return "actor manager unavailable";
    if (!g.porter) return "porter entity unavailable";
    return {};
}

std::vector<Vec3> buildHoldPoints(const Vec3& at, double radius) {
    if (!finitePoint(at)) return {};
    const double r = std::isfinite(radius) && radius >= MinHoldRadius ? std::min(radius, 500.0) : std::max(spawnreg::LeashRingM, MinHoldRadius);
    std::vector<Vec3> out;
    out.reserve(spawnreg::HoldNodes);
    for (size_t i = 0; i < spawnreg::HoldNodes; ++i) {
        const double a = 6.283185307179586 * double(i) / double(spawnreg::HoldNodes);
        out.push_back({at[0] + r * std::cos(a), at[1] + r * std::sin(a), at[2]});
    }
    return out;
}

std::vector<Vec3> preparePoints(std::vector<Vec3> points, const spawnreg::GroundFn& ground) {
    if (ground) points = spawnreg::onGround(std::move(points), ground);
    std::vector<Vec3> out;
    out.reserve(points.size());
    for (const auto& p : points) {
        if (!finitePoint(p)) continue;
        if (!out.empty()) {
            const auto& prev = out.back();
            if (std::hypot(p[0] - prev[0], p[1] - prev[1], p[2] - prev[2]) < MinNodeSpacing) continue;
        }
        out.push_back(p);
        if (out.size() >= MaxNodes) break;
    }
    return out;
}

// Every game function the native adapter calls, by its first bytes. The Xbox build's copies (docs/design/xbox.md) are the same
// functions compiled to other bytes; where an argument is gone there (the registry's add and remove take no flag: they pass 1, what
// the mod always passes) the call keeps its shape. The Xbox build has no copy of the unclaim as a function (inlined into its caller):
// xboxUnclaimPins() holds the two map functions that code calls instead.
const codepins::Table& pinTable() {
    static const codepins::Table t = [] {
        codepins::Table x = {
            {"GameAlloc", GameAlloc, {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x8b,0x15,0x20,0x7c,0x4c,0x06},
                {{"xbox", {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x65,0x48,0x8b,0x04,0x25,0x58,0x00,0x00,0x00}}}},
            {"Free", game::Engine::Free, {0x48,0x83,0xec,0x28,0x4c,0x8b,0xc1,0x48,0x85,0xc9,0x0f,0x84,0xbb,0x00,0x00,0x00},
                {{"xbox", {0x48,0x83,0xec,0x28,0x4c,0x8b,0xc9,0x48,0x85,0xc9,0x0f,0x84,-1,-1,-1,-1}}}},
            {"ObjectRelease", ObjectRelease, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f}},
            {"RegistryAdd", RegistryAdd, {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57},
                {{"xbox", {0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x08}}}},
            {"RegistryRemove", RegistryRemove, {0x48,0x85,0xd2,0x74,0x68,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57},
                {{"xbox", {0x48,0x85,0xd2,0x74,0x5e,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9}}}},
            {"RegistryContains", RegistryContains, {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48},
                {{"xbox", {0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x08}}}},
            {"PathCtor", PathCtor, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0x82,0xc8,0x28,0xff,0xc6,0x43},
                {{"xbox", {0x48,0xc7,0x41,0x08,0x00,0x00,0x00,0x00,0x48,0x8d,0x05,-1,-1,-1,-1,0xc7,0x41,0x10,0x00,0x00,0x00,0x00}}}},
            {"NodeCtorWrap", NodeCtorWrap, {0x48,0x85,0xd2,0x74,0x55,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xda,0x33,0xd2,0x48},
                {{"xbox", {0x48,0x85,0xd2,0x74,0x08,0x48,0x8b,0xca,0xe9,-1,-1,-1,-1,0xc3}}}},
            {"ClearCache", ClearCache, {0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0x1d,0x3b,0xc4,0x02,0x05,0x33,0xd2,0x48},
                {{"xbox", {0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x1d,-1,-1,-1,-1}}}},
            {"UpdateCache", UpdateCache, {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57},
                {{"xbox", {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x18,0x55,0x57,0x41,0x56,0x48,0x8b,0xec}}}},
            {"ActorSendMsg", ActorSendMsg, {0x40,0x55,0x57,0x48,0x83,0xec,0x48,0x48,0x8b,0x05,0xb2,0x57,0xc6,0x02,0x48,0x33},
                {{"xbox", {0x40,0x55,0x56,0x57,0x48,0x83,0xec,0x40,0x49,0x8b,0xf0,0x8b,0xfa,0x48,0x8b,0xe9}}}},
            {"ActorById", game::GameActorManager::ActorById, {0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}},
            {"ClaimPath", ClaimPath, {0x4c,0x8b,0xdc,0x55,0x49,0x8d,0x6b,0xe8,0x48,0x81,0xec,0x10,0x01,0x00,0x00,0x48},
                {{"xbox", {0x4c,0x8b,0xdc,0x55,0x41,0x57,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0xf8,0x00,0x00,0x00}}}},
        };
#ifdef MUTANT_PATROLPATH_PINS_STEAM_BYTES
        for (auto& p : x) p.builds.clear();   // the mutant: the Xbox build is held to the pinned bytes
#endif
        return x;
    }();
    return t;
}

// The Xbox build's map functions behind the unclaim (UnclaimPath is inlined into its caller there): the pinned build's own copies
// are checked too, so the table holds a pin for each build.
const codepins::Table& xboxUnclaimPins() {
    static const codepins::Table t = {
        {"ClaimMapFind", ClaimMapFind, {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},
            {{"xbox", {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x48,0x89,0x7c,0x24,0x18,0x4c,0x8b,0x01}}}},
        {"ClaimMapErase", ClaimMapErase, {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57},
            {{"xbox", {0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20}}}},
    };
    return t;
}

const codepins::Table& msgDtorPin() {
    // `lea rax,[RTTIObject vtable]; mov [obj],rax; ret`: the Xbox build's copy (the pair of the RTTIObject destructor body, whose
    // vtable is the pinned one's through the map) takes the message in rdx (msgDtorInRdx, patrolpath.h).
    static const codepins::Table t = [] {
        codepins::Table x = {
            {"MsgDtor", MsgDtor, {0x48,0x8d,0x05,0xa9,0x62,0x19,0x02,0x48,0x89,0x01,0xc3},
                {{"xbox", {0x48,0x8d,0x05,-1,-1,-1,-1,0x48,0x89,0x02,0xc3}}}}};
#ifdef MUTANT_PATROLPATH_MSGDTOR_BYTES
        for (auto& p : x) p.builds.clear();   // the mutant: the Xbox build is held to the pinned bytes
#endif
        return x;
    }();
    return t;
}

void unclaimByUuid(uint64_t manager, const Uuid& key, const UnclaimOps& ops) {
    if (!manager || !ops.lock || !ops.unlock || !ops.find || !ops.erase) return;
    ops.lock(manager + ClaimLock);
    const int index = ops.find(manager + ClaimMap, key);
#ifndef MUTANT_PATROLPATH_UNCLAIM_ERASE_MISSING
    if (index != -1)
#endif
        ops.erase(manager + ClaimMap, index);
    ops.unlock(manager + ClaimLock);
}

Api native(const discovery::Sampler& s) {
#ifndef _WIN32
    (void)s;
    throw std::runtime_error("native patrol path registration needs the game (Windows)");
#else
    for (const auto& p : pinTable())
        if (!codepins::differs(s, p).empty())
            throw std::runtime_error("pinned code differs at " + hex(p.rva) + " (" + p.name + ")");
    const bool xbox = codepins::buildName(s) == "xbox";
    if (xbox)
        for (const auto& p : xboxUnclaimPins())
            if (!codepins::differs(s, p).empty())
                throw std::runtime_error("pinned code differs at " + hex(p.rva) + " (" + p.name + ")");
    auto checkPtr = [&](uint64_t rva, uint64_t wantRva, const char* what) {
        uint64_t got = 0;
        if (!s.readStrict(s.base + rva, &got, 8) || got != s.base + wantRva)
            throw std::runtime_error(std::string("pinned vtable/descriptor differs: ") + what);
    };
    checkPtr(PathTypeRtti + 0x20, PathCtorWrap, "DSPatrolPath RTTI ctor");
    checkPtr(NodeTypeRtti + 0x20, NodeCtorWrap, "DSPatrolPathNode RTTI ctor");
    checkPtr(PathVtable + 0x00, PathGetRtti, "DSPatrolPath GetRTTI");
    checkPtr(PathVtable + 0x08, PathDelDtor, "DSPatrolPath dtor");
    checkPtr(NodeVtable + 0x00, NodeGetRtti, "DSPatrolPathNode GetRTTI");
    checkPtr(NodeVtable + 0x08, NodeDelDtor, "DSPatrolPathNode dtor");
    checkPtr(MsgSetPatrolPathVtable + 0x00, MsgSetPatrolGetRtti, "MsgDSSetPatrolPath GetRTTI");
    {
        if (!codepins::differs(s, msgDtorPin()[0]).empty())
            throw std::runtime_error("pinned code differs at 0x19f0360 (MsgDtor)");
    }

    const mod::ImageBase B = s.base;
    Api a;
    a.alloc = [B](uint64_t size) -> uint64_t {
        return reinterpret_cast<uint64_t>(reinterpret_cast<void*(*)(uint64_t)>(B + GameAlloc)(size));
    };
    a.free = [B](uint64_t ptr) {
        if (ptr) reinterpret_cast<void(*)(void*)>(B + game::Engine::Free)(reinterpret_cast<void*>(ptr));
    };
    a.constructPath = [B](uint64_t path) {
        reinterpret_cast<void*(*)(uint64_t)>(B + PathCtor)(path);
    };
    a.constructNode = [B](uint64_t node) {
        // RTTI factory ctor signature: (const RTTI* rtti, void* obj) — node MUST be passed in rdx!
        reinterpret_cast<void(*)(uint64_t, uint64_t)>(B + NodeCtorWrap)(B + NodeTypeRtti, node);
    };
    a.releaseObject = [B](uint64_t obj) {
        if (obj) reinterpret_cast<void(*)(uint64_t)>(B + ObjectRelease)(obj);
    };
    a.registryAdd = [B](uint64_t W, uint64_t obj, uint32_t activate) {
        if (W && obj) reinterpret_cast<void(*)(uint64_t, uint64_t, uint32_t)>(B + RegistryAdd)(W, obj, activate);
    };
    a.registryRemove = [B](uint64_t W, uint64_t obj, uint32_t deactivate) {
        if (W && obj) reinterpret_cast<void(*)(uint64_t, uint64_t, uint32_t)>(B + RegistryRemove)(W, obj, deactivate);
    };
    a.registryContains = [B](uint64_t W, uint64_t obj) -> bool {
        return W && obj && reinterpret_cast<bool(*)(uint64_t, uint64_t)>(B + RegistryContains)(W, obj);
    };
    a.clearCache = [B]() {
        // 0x2bc70f0 dereferences *(B + PatrolManagerSlot) unchecked; guard against null!
        const uint64_t PM = *reinterpret_cast<uint64_t*>(B + PatrolManagerSlot);
        if (PM) reinterpret_cast<void(*)()>(B + ClearCache)();
    };
    a.updateCache = [B](uint8_t flag) {
        const uint64_t PM = *reinterpret_cast<uint64_t*>(B + PatrolManagerSlot);
        const uint64_t W = *reinterpret_cast<uint64_t*>(B + WorldRegistrySlot);
        if (PM && W) reinterpret_cast<void(*)(uint8_t)>(B + UpdateCache)(flag);
    };
    const bool dtorInRdx = msgDtorInRdx(codepins::buildName(s));
    a.sendPatrolPath = [B, dtorInRdx](uint32_t actorId, uint64_t path) {
        const uint64_t M = *reinterpret_cast<uint64_t*>(B + ActorManagerSlot);
        if (!M) return;
        alignas(8) struct { uint64_t vtable; uint64_t state; uint64_t path; } msg{B + MsgSetPatrolPathVtable, 0, path};
        reinterpret_cast<void(*)(uint64_t, uint32_t, const void*, uint8_t)>(B + ActorSendMsg)(M, actorId, &msg, 1);
        if (dtorInRdx) reinterpret_cast<void(*)(void*, void*)>(B + MsgDtor)(nullptr, &msg);
        else reinterpret_cast<void(*)(void*)>(B + MsgDtor)(&msg);
    };
    a.claimPath = [B](uint32_t actorId, uint64_t path) {
        const uint64_t PM = *reinterpret_cast<uint64_t*>(B + PatrolManagerSlot);
        if (PM && path) reinterpret_cast<void(*)(uint64_t, const uint32_t*, uint64_t)>(B + ClaimPath)(PM, &actorId, path);
    };
    if (xbox) {
        a.unclaimPath = [B](uint32_t, uint64_t path) {
            const uint64_t PM = *reinterpret_cast<uint64_t*>(B + PatrolManagerSlot);
            if (!PM || !path) return;
            Uuid key{};
            std::memcpy(key.data(), reinterpret_cast<const void*>(path + ObjectUuid), key.size());
            UnclaimOps ops;
            ops.lock = [](uint64_t lock) {
                auto* l = reinterpret_cast<PSRWLOCK>(lock);
                if (!TryAcquireSRWLockExclusive(l)) AcquireSRWLockExclusive(l);
            };
            ops.unlock = [](uint64_t lock) { ReleaseSRWLockExclusive(reinterpret_cast<PSRWLOCK>(lock)); };
            ops.find = [B](uint64_t map, const Uuid& k) {
                return reinterpret_cast<int(*)(uint64_t, const void*)>(B + ClaimMapFind)(map, k.data());
            };
            ops.erase = [B](uint64_t map, int index) {
                reinterpret_cast<void(*)(uint64_t, int)>(B + ClaimMapErase)(map, index);
            };
            unclaimByUuid(PM, key, ops);
        };
    } else
    a.unclaimPath = [B](uint32_t actorId, uint64_t path) {
        const uint64_t PM = *reinterpret_cast<uint64_t*>(B + PatrolManagerSlot);
        if (PM && path) reinterpret_cast<void(*)(uint64_t, const uint32_t*, uint64_t)>(B + UnclaimPath)(PM, &actorId, path);
    };
    a.findActor = [B](uint32_t actorId) -> uint64_t {
        const uint64_t M = *reinterpret_cast<uint64_t*>(B + ActorManagerSlot);
        return M ? reinterpret_cast<uint64_t(*)(uint64_t, uint32_t)>(B + game::GameActorManager::ActorById)(M, actorId) : 0;
    };
    a.poke = [](uint64_t at, const void* from, size_t n) {
        std::memcpy(reinterpret_cast<void*>(at), from, n);
    };
    return a;
#endif
}

MemberPatrol readMemberPatrol(const discovery::Sampler& s, mod::ImageBase base, uint64_t actor) {
    MemberPatrol out;
    if (!actor) return out;
    uint64_t actorPath = 0;
    if (!rd(s, actor + ActorPatrolPath, actorPath)) return out;
    out.readable = true;
    out.actorPath = actorPath;
    out.activePath = actorPath;

    uint32_t lod = 0;
    const bool hasLod = rd(s, actor + ActorLod, lod);
    if (hasLod && lod == 2) {
        uint64_t weak = 0;
        if (rd(s, actor + ActorEntity, weak) && weak > EntityBias) {
            const uint64_t entity = weak - EntityBias;
            int32_t count = 0;
            uint64_t comps = 0;
            if (rd(s, entity + ComponentCount, count) && count > 0 && count <= int32_t(MaxComponents)
                && rd(s, entity + ComponentArray, comps) && comps) {
                for (int32_t i = 0; i < count; ++i) {
                    uint64_t comp = 0, vt = 0;
                    if (!rd(s, comps + 8 * uint64_t(i), comp) || !comp || !rd(s, comp, vt)) continue;
                    const bool isPatrol = vt == base + PatrolCompVtable
                        || vt == base + WarriorPatrolCompVtable
                        || vt == base + CliffPatrolCompVtable;
                    if (!isPatrol) continue;
                    uint8_t poi = 0;
                    rd(s, comp + CompPoiMode, poi);
                    out.poi = poi != 0;
                    uint64_t rs = 0;
                    if (out.poi) rd(s, comp + CompPoiRoute, rs);
                    if (!rs) rd(s, comp + CompPrimaryRoute, rs);
                    uint64_t rsvt = 0;
                    if (rs && rd(s, rs, rsvt) && rsvt == base + RouteStateVtable) {
                        uint64_t assigned = 0, active = 0;
                        int32_t idx = -1;
                        rd(s, rs + RouteAssigned, assigned);
                        rd(s, rs + RouteActive, active);
                        out.compPath = active ? active : assigned;
#ifndef MUTANT_PATROLPATH_IGNORE_COMP
                        if (out.compPath) out.activePath = out.compPath;
#endif
                        if (rd(s, rs + RouteNodeIndex, idx) && idx >= 0) out.node = idx;
                    }
                    break;
                }
            }
        }
    } else if (hasLod) {
        int32_t saved = -1;
        if (rd(s, actor + ActorSavedNode, saved) && saved >= 0) out.node = saved;
    }
    return out;
}

std::optional<int64_t> countRegisteredPaths(const discovery::Sampler& s, mod::ImageBase base) {
    uint64_t W = 0, vt = 0;
    if (!rd(s, base + WorldRegistrySlot, W) || !W || !rd(s, W, vt) || vt != base + WorldRegistryVtable)
        return std::nullopt;
    int32_t mgrCount = 0;
    uint64_t mgrData = 0;
    if (!rd(s, W + WorldRegistryManagers, mgrCount) || mgrCount < 0 || mgrCount > int32_t(MaxManagers)
        || !rd(s, W + WorldRegistryManagers + 8, mgrData) || (mgrCount && !mgrData))
        return std::nullopt;
    int64_t total = 0;
    const uint64_t wantRtti = base + PathTypeRtti;
    for (int32_t i = 0; i < mgrCount; ++i) {
        uint64_t G = 0;
        if (!rd(s, mgrData + 8 * uint64_t(i), G) || !G) continue;
        int32_t bCount = 0;
        uint64_t bData = 0;
        if (!rd(s, G + ManagerBuckets, bCount) || bCount < 0 || bCount > int32_t(MaxBuckets)
            || !rd(s, G + ManagerBuckets + 8, bData) || (bCount && !bData))
            return std::nullopt;
        for (int32_t j = 0; j < bCount; ++j) {
            const uint64_t bucket = bData + BucketStride * uint64_t(j);
            uint64_t rtti = 0;
            if (!rd(s, bucket + BucketType, rtti)) return std::nullopt;
#ifndef MUTANT_PATROLPATH_COUNT_ALL_TYPES
            if (rtti != wantRtti) continue;
#endif
            int32_t n = 0;
            if (!rd(s, bucket + BucketCount, n) || n < 0) return std::nullopt;
            total += n;
        }
    }
    return total;
}

void VisitTracker::observe(uint64_t actor, int32_t node) {
    if (!actor || node < 0) return;
    auto it = byActor_.find(actor);
    if (it == byActor_.end() || it->second.last < 0) {   // first native read (the entry may exist from steering)
        Entry& e = byActor_[actor];
        e.last = node;
#ifdef MUTANT_PATROLPATH_VISIT_INITIAL
        e.reached.insert(node);   // mutant: counts the initial target before any movement
#endif
        return;
    }
    if (node != it->second.last) {
        it->second.reached.insert(it->second.last);
        it->second.native.insert(it->second.last);
        it->second.last = node;
    }
}

void VisitTracker::steered(uint64_t actor, int32_t node) {
    if (!actor || node < 0) return;
#ifndef MUTANT_PATROLPATH_STEER_UNCOUNTED
    byActor_[actor].reached.insert(node);
#endif
}

std::optional<int64_t> VisitTracker::visited(uint64_t actor) const {
    auto it = byActor_.find(actor);
    if (it == byActor_.end()) return std::nullopt;
#ifdef MUTANT_PATROLPATH_VISIT_DOUBLE
    return int64_t(it->second.reached.size() + it->second.native.size());   // mutant: a node reached both ways twice
#else
    return int64_t(it->second.reached.size());
#endif
}

std::optional<int64_t> VisitTracker::nativeVisited(uint64_t actor) const {
    auto it = byActor_.find(actor);
    if (it == byActor_.end()) return std::nullopt;
#ifndef MUTANT_PATROLPATH_STEERED_NATIVE_READ
    if (it->second.last < 0) return std::nullopt;   // only steered so far: the game's patrol gave no node
#endif
#ifdef MUTANT_PATROLPATH_STALL_COUNTS_STEERED
    return int64_t(it->second.reached.size());
#else
    return int64_t(it->second.native.size());
#endif
}

DriveOut drive(const DriveIn& in) {
    DriveOut out;
#ifndef MUTANT_PATROLPATH_ENGAGE_IGNORED
    if (in.engaged) { out.drive = Drive::Free; return out; }   // move.engage: its own AI, the leash let go
#endif
    if (!in.ownsPath || in.stalled) { out.drive = Drive::Steer; return out; }
#ifndef MUTANT_PATROLPATH_LEASH_NEVER
    if (in.hold && std::isfinite(in.fromHold)) {
#ifdef MUTANT_PATROLPATH_LEASH_NO_HYSTERESIS
        out.leashed = in.fromHold > in.radius + LeashMarginM;
#else
        out.leashed = in.leashed ? in.fromHold > in.radius : in.fromHold > in.radius + LeashMarginM;
#endif
    }
#endif
    out.drive = out.leashed ? Drive::Steer : Drive::Native;
    return out;
}

const char* driveName(Drive d) {
    switch (d) {
    case Drive::Native: return "native";
    case Drive::Steer: return "steer";
    case Drive::Free: return "free";
    }
    return "?";
}

spawnreg::Patrol steerPatrol(const std::vector<Vec3>& points, spawnreg::RouteMode mode, size_t member, size_t count, std::optional<int32_t> nativeNode) {
    auto p = spawnreg::routePatrol(points, mode, member, count);
#ifndef MUTANT_PATROLPATH_STEER_FROM_ZERO
    if (nativeNode && *nativeNode >= 0 && size_t(*nativeNode) < p.nodes.size()) p.next = size_t(*nativeNode);
#endif
    return p;
}

bool nativeStalled(uint64_t sinceMs, uint64_t nowMs, std::optional<int64_t> visited, uint64_t movedMs) {
    if (!sinceMs || nowMs < sinceMs) return false;
#ifdef MUTANT_PATROLPATH_STALL_EARLY
    return visited.value_or(0) == 0;
#else
#ifndef MUTANT_PATROLPATH_UNREAD_WAITS
    if (!visited) return nowMs - sinceMs >= UnreadStallMs;
#endif
#ifndef MUTANT_PATROLPATH_LONG_LEG
    if (movedMs > sinceMs && movedMs <= nowMs) sinceMs = movedMs;
#else
    (void)movedMs;
#endif
    return nowMs - sinceMs >= StallMs && visited.value_or(0) == 0;
#endif
}

Uuid Store::nextUuid() {
    Uuid u{};
    const char tag[8] = {'o','p','e','n','s','t','r','p'};
    std::memcpy(u.data(), tag, 8);
    const uint64_t n = seq_++;
    for (int i = 0; i < 8; ++i) u[size_t(8 + i)] = uint8_t((n >> (8 * i)) & 0xff);
    return u;
}

bool Store::world(uint64_t W, uint64_t M, uint64_t porter, bool loaded, const Log& log) {
    const bool changed = !loaded || !W || !M || !porter
        || (worldReg_ && W != worldReg_)
        || (manager_ && M != manager_)
        || (porter_ && porter != porter_);
    if (changed) {
        const size_t n = paths_.size();
#ifndef MUTANT_PATROLPATH_WORLD_KEEP
        paths_.clear();
        fallbacks_.clear();
        discarded_ += n;
#endif
        if (n && log) {
            log("PATROLPATH world changed: " + std::to_string(n) + " mod-owned patrol path(s) discarded without native calls\n");
        }
        worldReg_ = loaded ? W : 0;
        manager_ = loaded ? M : 0;
        porter_ = loaded ? porter : 0;
        return n > 0;
    }
    worldReg_ = W;
    manager_ = M;
    porter_ = porter;
    return false;
}

uint64_t Store::create(const discovery::Sampler& s, mod::ImageBase base, uint32_t groupKey, const Spec& spec,
                       const Gate& gate, const Api& api, const Log& log, std::string& why) {
    auto refuse = [&](const std::string& reason) -> uint64_t {
        why = reason;
        fallbacks_[groupKey] = reason;
        if (log) log("PATROLPATH group " + std::to_string(groupKey) + " refused (" + reason + "); falling back to forced-destination steering\n");
        return 0;
    };
    if (auto g = refusal(gate); !g.empty()) return refuse(g);
    if (!api.alloc || !api.free || !api.constructPath || !api.constructNode || !api.releaseObject
        || !api.registryAdd || !api.registryRemove || !api.registryContains || !api.poke)
        return refuse("patrol path native callbacks unavailable");
    if (paths_.count(groupKey)) return refuse("group already owns a registered patrol path");
    if (!validType(spec.type)) return refuse("unsupported patrol path type");
#ifndef MUTANT_PATROLPATH_MIN_NODES
    if (spec.points.size() < MinNodes) return refuse("patrol path requires at least 2 points (got " + std::to_string(spec.points.size()) + ")");
#endif
    if (spec.points.size() > MaxNodes) return refuse("too many patrol nodes (" + std::to_string(spec.points.size()) + " > " + std::to_string(MaxNodes) + ")");
    for (const auto& p : spec.points) {
        if (!finitePoint(p)) return refuse("patrol node coordinates non-finite or out of bounds");
    }
    std::string regWhy;
    if (registryState(s, base, gate.worldRegistry, regWhy) != Registry::Ok) return refuse(regWhy);

    // Step 1: allocate and natively construct DSPatrolPath on the game heap.
    const uint64_t path = api.alloc(PathSize);
    if (!path) return refuse("game allocator failed for DSPatrolPath");
    api.constructPath(path);
    if (get<uint64_t>(s, path) != base + PathVtable) {
        api.free(path);
        return refuse("constructed DSPatrolPath vtable mismatch");
    }
    const uint32_t initialRef = 1;
#ifndef MUTANT_PATROLPATH_ZERO_REF
    api.poke(path + RefCount, &initialRef, 4);
#endif

    // Step 2: allocate Nodes pointer array and each DSPatrolPathNode on the game heap.
    const size_t n = spec.points.size();
    const uint64_t nodesBuf = api.alloc(8 * uint64_t(n));
    if (!nodesBuf) {
        api.releaseObject(path);
        return refuse("game allocator failed for DSPatrolPath::Nodes buffer");
    }
    std::vector<uint64_t> nodes;
    nodes.reserve(n);
    auto rollbackNodes = [&]() {
        for (uint64_t nd : nodes) api.releaseObject(nd);
        api.free(nodesBuf);
        api.releaseObject(path);
    };
    for (size_t i = 0; i < n; ++i) {
        const uint64_t node = api.alloc(NodeSize);
        if (!node) { rollbackNodes(); return refuse("game allocator failed for DSPatrolPathNode " + std::to_string(i)); }
        api.constructNode(node);
        if (get<uint64_t>(s, node) != base + NodeVtable) {
            api.free(node);
            rollbackNodes();
            return refuse("constructed DSPatrolPathNode vtable mismatch");
        }
        api.poke(node + RefCount, &initialRef, 4);
        const Uuid nuuid = nextUuid();
        api.poke(node + ObjectUuid, nuuid.data(), 16);
        api.poke(node + NodePosition, spec.points[i].data(), 24);
        const uint8_t moveType = 0;   // Walk
        api.poke(node + NodeMoveType, &moveType, 1);
        api.poke(nodesBuf + 8 * uint64_t(i), &node, 8);
        nodes.push_back(node);
    }

    // Step 3: populate path metadata and link Nodes array (path now owns all nodes).
    const Uuid puuid = nextUuid();
    api.poke(path + ObjectUuid, puuid.data(), 16);
    api.poke(path + PathPosition, spec.points[0].data(), 24);
    const int32_t count32 = int32_t(n);
    api.poke(path + PathNodesCount, &count32, 4);
    api.poke(path + PathNodesCap, &count32, 4);
    api.poke(path + PathNodesData, &nodesBuf, 8);
    const uint8_t ptype = uint8_t(spec.type);
    const uint8_t baf = spec.backAndForth ? 1 : 0;
    api.poke(path + PathTypeOffset, &ptype, 1);
    api.poke(path + PathBackAndForth, &baf, 1);

    // Step 4: register in W via thread-safe RegistryAdd(W, path, 1) and verify.
    api.registryAdd(gate.worldRegistry, path, 1);
    const bool inW = api.registryContains(gate.worldRegistry, path);
    const uint32_t refsNow = get<uint32_t>(s, path + RefCount) & RefMask;
#ifndef MUTANT_PATROLPATH_NO_VERIFY_REG
    if (!inW || refsNow < 2) {
        if (inW) api.registryRemove(gate.worldRegistry, path, 1);
        if (api.clearCache) api.clearCache();
        api.releaseObject(path);
        return refuse("world registry verification failed (contains=" + std::to_string(inW) + ", refcount=" + std::to_string(refsNow) + ")");
    }
#endif
    if (api.updateCache) api.updateCache(1);

    OwnedPath own;
    own.groupKey = groupKey;
    own.address = path;
    own.base = base;
    own.worldRegistry = gate.worldRegistry;
    own.manager = gate.manager;
    own.porter = gate.porter;
    own.uuid = puuid;
    own.nodes = std::move(nodes);
    own.points = spec.points;
    own.type = spec.type;
    own.backAndForth = spec.backAndForth;
    own.once = spec.once;
    worldReg_ = gate.worldRegistry;
    manager_ = gate.manager;
    porter_ = gate.porter;
    paths_[groupKey] = std::move(own);
    fallbacks_.erase(groupKey);
    ++made_;
    if (log) {
        log("PATROLPATH group " + std::to_string(groupKey) + " registered " + hex(path) + " type=" + typeName(spec.type)
            + " nodes=" + std::to_string(n) + " mode=" + (spec.once ? "once" : spec.backAndForth ? "pingpong" : "loop")
            + " refcount=" + std::to_string(refsNow) + "\n");
    }
    return path;
}

bool Store::assign(const discovery::Sampler& s, uint32_t groupKey, uint32_t actorId, uint64_t expectedActor,
                   const Gate& gate, const Api& api, const Log& log) {
    auto it = paths_.find(groupKey);
    if (it == paths_.end()) return false;
    auto& own = it->second;
    if (!refusal(gate).empty()) return false;
    if (gate.worldRegistry != own.worldRegistry || gate.manager != own.manager || gate.porter != own.porter) return false;
    if (!api.sendPatrolPath || !api.findActor) return false;
    const uint64_t actor = api.findActor(actorId);
    if (!actor || (expectedActor && actor != expectedActor)) return false;
    uint8_t live = 0;
    if (!rd(s, actor + ActorLive, live) || !live) return false;

    if (api.claimPath) {
        api.claimPath(actorId, own.address);
        own.claimed = true;
    }
#ifndef MUTANT_PATROLPATH_NO_SWITCH
    api.sendPatrolPath(actorId, own.address);
#endif
    if (std::find(own.assignedActors.begin(), own.assignedActors.end(), actorId) == own.assignedActors.end()) {
        own.assignedActors.push_back(actorId);
    }
    const uint64_t after = get<uint64_t>(s, actor + ActorPatrolPath);
    if (log) {
        log("PATROLPATH group " + std::to_string(groupKey) + " actor " + hex(actorId) + " switched to " + hex(own.address)
            + " (actor+0x348=" + hex(after) + ")\n");
    }
    return after == own.address;
}

bool Store::detachGroup(const discovery::Sampler& s, uint32_t groupKey, const Gate& gate, const Api& api, const Log& log) {
    auto it = paths_.find(groupKey);
    if (it == paths_.end()) return true;
    auto& own = it->second;
    if (!gate.loaded || gate.worldRegistry != own.worldRegistry || gate.manager != own.manager || gate.porter != own.porter) {
        return true;   // another world: caller discards via world() or teardownGroup()
    }
    bool allClear = true;
    for (uint32_t actorId : own.assignedActors) {
        const uint64_t actor = api.findActor ? api.findActor(actorId) : 0;
        if (!actor) continue;
        uint8_t live = 0;
        rd(s, actor + ActorLive, live);
        // A member not live (or not realized) keeps its raw DSPatrolPath* at +0x348 and hands it to its patrol
        // component when realized again: it is cleared too. Its handler (0x2ae7350) only writes the actor's fields
        // while the actor is not realized. An actor holding neither (+0x348 unreadable counts as holding) is not ours
        // any more: the game may have given the id to another actor, whose own patrol must stay.
        auto holds = [&]() {
            uint64_t held = 0;
            if (!rd(s, actor + ActorPatrolPath, held) || held == own.address) return true;
            return readMemberPatrol(s, own.base, actor).compPath == own.address;
        };
#ifdef MUTANT_PATROLPATH_DETACH_LIVE_ONLY
        if (!live) continue;
#elif defined(MUTANT_PATROLPATH_DETACH_ANY)
        (void)holds;
#else
        if (!holds()) continue;
#endif
#ifndef MUTANT_PATROLPATH_NO_DETACH
        if (api.sendPatrolPath) api.sendPatrolPath(actorId, 0);
#endif
        if (holds()) {
            allClear = false;
            if (log && !own.toldHeld) {
                log("PATROLPATH group " + std::to_string(groupKey) + " actor " + hex(actorId)
                    + " still references " + hex(own.address) + " after detach\n");
            }
        }
    }
    return allClear;
}

bool Store::teardownGroup(const discovery::Sampler& s, mod::ImageBase base, uint32_t groupKey, const Gate& gate,
                          const Api& api, const Log& log) {
    fallbacks_.erase(groupKey);
    auto it = paths_.find(groupKey);
    if (it == paths_.end()) return true;
    const OwnedPath own = it->second;

    // World changed or its registry tearing down: discard the handle without native calls (crash mode #5); the
    // registry releases its reference with the world, ours stays (a leak of one path, never a dangling pointer).
    std::string regWhy;
    const bool sameWorld = gate.loaded
        && gate.worldRegistry == own.worldRegistry
        && gate.manager == own.manager
        && gate.porter == own.porter;
    const Registry reg = sameWorld ? registryState(s, base, own.worldRegistry, regWhy) : Registry::Gone;
    if (sameWorld && (!gate.gameThread || reg == Registry::Busy)) {
#ifndef MUTANT_PATROLPATH_DISCARD_BUSY
        // Same world, only not now (off the game thread, or the registry defers removes): asked again next step.
        return false;
#endif
    }
    if (!sameWorld || reg != Registry::Ok) {
#ifndef MUTANT_PATROLPATH_WORLD_KEEP
        paths_.erase(it);
        ++discarded_;
#endif
        if (log) {
            log("PATROLPATH group " + std::to_string(groupKey) + " discarded " + hex(own.address)
                + " without native calls (world changed or registry unavailable"
                + (regWhy.empty() ? std::string() : ": " + regWhy) + ")\n");
        }
        return true;
    }

    // Step 1: detach every live actor and refuse teardown if any live actor still holds the raw pointer!
    const bool clear = detachGroup(s, groupKey, gate, api, log);
#ifndef MUTANT_PATROLPATH_FREE_WHILE_HELD
    if (!clear) {
        if (log && !it->second.toldHeld) {
            log("PATROLPATH group " + std::to_string(groupKey) + " teardown deferred: an actor still references "
                + hex(own.address) + " (asked again each step, logged once)\n");
        }
        it->second.toldHeld = true;
        return false;
    }
#endif
    // 0x2baa3f0 drops the path's whole claim entry (by its UUID); the actor id argument is not read.
#ifdef MUTANT_PATROLPATH_UNCLAIM_ALWAYS
    if (api.unclaimPath) {
#else
    if (api.unclaimPath && own.claimed) {
#endif
        const uint32_t id = own.assignedActors.empty() ? 0u : own.assignedActors.front();
        api.unclaimPath(id, own.address);
    }

    // Step 2: remove from world registry W (2 -> 1).
    if (api.registryRemove) api.registryRemove(own.worldRegistry, own.address, 1);

    // Step 3: clear DSPatrolPathManager raw-pointer cache BEFORE releasing final ref!
#if !defined(MUTANT_PATROLPATH_NO_CACHE_CLEAR) && !defined(MUTANT_PATROLPATH_CACHE_AFTER_FREE)
    if (api.clearCache) api.clearCache();
#endif

    // Step 4: drop mod's final reference (1 -> 0 -> ~DSPatrolPath + GameFree).
#ifndef MUTANT_PATROLPATH_LEAK_REF
    if (api.releaseObject) api.releaseObject(own.address);
#endif
#ifdef MUTANT_PATROLPATH_CACHE_AFTER_FREE
    if (api.clearCache) api.clearCache();
#endif
    // Step 5: refill DSPatrolPathManager's cache from W at once (0x2bc7280 reads W; our path is no longer in it), so the
    // game's own NPCs do not query an empty cache until its next periodic refresh.
#ifndef MUTANT_PATROLPATH_NO_CACHE_REFILL
    if (api.updateCache) api.updateCache(1);
#endif

    paths_.erase(it);
    ++torn_;
    if (log) {
        log("PATROLPATH group " + std::to_string(groupKey) + " torn down " + hex(own.address)
            + " (detached, unclaimed, unregistered, cache cleared, released, cache refilled)\n");
    }
    return true;
}

bool Store::finishOnce(const discovery::Sampler& s, uint32_t groupKey, uint32_t actorId,
                       const Gate& gate, const Api& api, const Log& log) {
    auto it = paths_.find(groupKey);
    if (it == paths_.end() || !it->second.once) return false;
    auto& own = it->second;
    if (own.onceFinished.count(actorId)) return true;
    if (!gate.loaded || gate.worldRegistry != own.worldRegistry || !api.sendPatrolPath || !api.findActor) return false;
    const uint64_t actor = api.findActor(actorId);
    if (!actor) return false;
    uint8_t live = 0;
    if (!rd(s, actor + ActorLive, live) || !live) return false;
    api.sendPatrolPath(actorId, 0);
    own.onceFinished.insert(actorId);
    if (log) {
        log("PATROLPATH group " + std::to_string(groupKey) + " actor " + hex(actorId)
            + " reached final node of route.mode=once: detached from " + hex(own.address) + "\n");
    }
    return true;
}

bool Store::release(const discovery::Sampler& s, uint32_t groupKey, uint32_t actorId, const Gate& gate, const Api& api) {
    auto it = paths_.find(groupKey);
    if (it == paths_.end()) return true;
    if (!refusal(gate).empty() || gate.worldRegistry != it->second.worldRegistry) return false;
    if (!api.sendPatrolPath || !api.findActor) return false;
    const uint64_t actor = api.findActor(actorId);
    uint8_t live = 0;
    if (!actor || !rd(s, actor + ActorLive, live) || !live) return false;
    if (get<uint64_t>(s, actor + ActorPatrolPath) != it->second.address) return true;   // another path, or none: left alone
    api.sendPatrolPath(actorId, 0);
    return get<uint64_t>(s, actor + ActorPatrolPath) != it->second.address;
}

const OwnedPath* Store::forGroup(uint32_t groupKey) const {
    auto it = paths_.find(groupKey);
    return it == paths_.end() ? nullptr : &it->second;
}

OwnedPath* Store::forGroupMut(uint32_t groupKey) {
    auto it = paths_.find(groupKey);
    return it == paths_.end() ? nullptr : &it->second;
}

bool Store::isOurs(uint64_t pathAddress) const {
    if (!pathAddress) return false;
    for (const auto& [k, p] : paths_) {
        if (p.address == pathAddress) return true;
    }
    return false;
}

std::string Store::fallbackReason(uint32_t groupKey) const {
    auto it = fallbacks_.find(groupKey);
    return it == fallbacks_.end() ? std::string() : it->second;
}

std::vector<uint32_t> Store::groupKeys() const {
    std::vector<uint32_t> out;
    out.reserve(paths_.size());
    for (const auto& [k, p] : paths_) out.push_back(k);
    return out;
}

std::optional<std::string> Store::ownerLabel(const MemberPatrol& p) const {
    if (!p.readable) return std::nullopt;
    if (!p.activePath) return std::string("none");
#ifdef MUTANT_PATROLPATH_LABEL_ALWAYS_OURS
    return std::string("ours");
#else
    return isOurs(p.activePath) ? std::string("ours") : std::string("game");
#endif
}
}
