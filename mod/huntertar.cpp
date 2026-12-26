#include "huntertar.h"
#include "image.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace mod::huntertar {

InsideResult insideTest(const std::array<double, 3>& me, const TarRecord& rec) {
    InsideResult out;
    if (!std::isfinite(me[0]) || !std::isfinite(me[1]) || !std::isfinite(me[2])) return out;
    if (!std::isfinite(rec.pos[0]) || !std::isfinite(rec.pos[1]) || !std::isfinite(rec.pos[2])) return out;
    if (!std::isfinite(rec.radius) || !std::isfinite(rec.height)) return out;
    const double dx = me[0] - rec.pos[0];
    const double dy = me[1] - rec.pos[1];
    out.dist2d = std::sqrt(dx * dx + dy * dy);
#ifdef MUTANT_HUNTERTAR_INSIDE_MIN
    out.innerRadius = static_cast<double>(rec.radius) - InsideInsetM;
#else
    out.innerRadius = std::fmax(static_cast<double>(rec.radius) - InsideInsetM, static_cast<double>(InsideMinRadiusM));
#endif
    out.topZ = rec.pos[2] + static_cast<double>(rec.height);
    out.inside = out.dist2d < out.innerRadius && me[2] < out.topZ;
    return out;
}

float clampRadius(float r) {
    if (!std::isfinite(r)) return MinRadiusM;
    return std::clamp(r, MinRadiusM, MaxRadiusM);
}

bool needsRefresh(const TarRecord& cur, const TarRecord& want) {
    const double dx = cur.pos[0] - want.pos[0];
    const double dy = cur.pos[1] - want.pos[1];
    const double dz = cur.pos[2] - want.pos[2];
    const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    return dist >= MoveRefreshM || std::fabs(cur.radius - want.radius) >= RadiusRefreshM;
}

bool listAdd(int32_t& count, uint64_t* ptrs, uint64_t rec) {
    if (!ptrs || rec == 0) return false;
#ifdef MUTANT_HUNTERTAR_CAP_OVERFLOW
    if (count < 0) return false;
#else
    if (count < 0 || count >= TarCapacity) return false;
#endif
    ptrs[count++] = rec;
    return true;
}

bool listRemove(int32_t& count, uint64_t* ptrs, uint64_t rec) {
    if (!ptrs || count <= 0 || count > TarCapacity) return false;
    for (int32_t i = 0; i < count; ++i) {
        if (ptrs[i] != rec) continue;
#ifdef MUTANT_HUNTERTAR_REMOVE_NO_SHIFT
        ptrs[i] = 0;
        --count;
#else
        for (int32_t j = i + 1; j < count; ++j) ptrs[j - 1] = ptrs[j];
        ptrs[--count] = 0;
#endif
        return true;
    }
    return false;
}

const char* reasonName(TarReason r) {
    switch (r) {
        case TarReason::None: return "none";
        case TarReason::Emergency: return "emergency";
        case TarReason::Off: return "off";
        case TarReason::NoSource: return "no_source";
        case TarReason::Cleared: return "cleared";
        case TarReason::Quiet: return "quiet";
        case TarReason::Loading: return "loading";
        case TarReason::Carried: return "carried";
        case TarReason::RealSave: return "real_save";
        case TarReason::HmNotReady: return "hm_not_ready";
        case TarReason::TooFar: return "too_far";
        case TarReason::NotPlaying: return "not_playing";
        case TarReason::ListFull: return "list_full";
    }
    return "unknown";
}

TarVerdict tarGate(const TarGateIn& in) {
    auto out = [](TarReason r) { return TarVerdict{TarAction::Out, r}; };
    if (in.emergency) return out(TarReason::Emergency);
    if (!in.enabled) return out(TarReason::Off);
    if (!in.sourceOk) return out(TarReason::NoSource);
    if (!in.huntUp) return out(TarReason::Cleared);
    if (in.sinceHuntMs > TarQuietMs) return out(TarReason::Quiet);
    if (in.loading) return out(TarReason::Loading);
    if (in.carried) return out(TarReason::Carried);
#ifndef MUTANT_HUNTERTAR_REALSAVE_ALLOW
    if (in.realSave && !in.realSaveOk) return out(TarReason::RealSave);
#endif
    if (in.requireHmReady && !in.hmReady) return out(TarReason::HmNotReady);
#ifndef MUTANT_HUNTERTAR_DIST_UNCHECKED
    if (!(in.distM >= 0.0) || in.distM > MaxTarRangeM) return out(TarReason::TooFar);
#endif
    if (in.notPlaying) return TarVerdict{TarAction::Hold, TarReason::NotPlaying};
    if (!in.oursIn && in.listCount >= TarCapacity) return TarVerdict{TarAction::Hold, TarReason::ListFull};
    return TarVerdict{TarAction::In, TarReason::None};
}

bool crowdIsLocal(uint64_t compAreaRef, uint64_t activeArea) {
#ifdef MUTANT_HUNTERTAR_CROWD_LOCAL_OFF
    return activeArea != 0 && compAreaRef == activeArea;
#else
    return activeArea > game::HunterCrowd::AreaRefOffset &&
           compAreaRef == activeArea - game::HunterCrowd::AreaRefOffset;
#endif
}

bool crowdTargetHasActorBits(uint32_t target) {
#ifdef MUTANT_HUNTERTAR_TARGET_ANY
    return target != game::GameActor::NoActor;   // the old guess: any non-sentinel value is an actor
#else
    return (target & game::HunterCrowd::TargetActorMask) != 0;   // 0x29d925b: test dword [comp+0x140], 0x1fe000
#endif
}

const char* crowdKindName(uint8_t kind) {
    switch (kind) {
        case game::HunterCrowd::KindNormal: return "normal";
        case game::HunterCrowd::KindBlocker: return "blocker";
        case game::HunterCrowd::KindGold: return "gold";
        case game::HunterCrowd::KindCatcher: return "catcher";
        case game::HunterCrowd::KindHideo: return "hideo";
    }
    return "unknown";
}

std::optional<uint32_t> CrowdTargetHold::begin(uint64_t crowdComp, uint32_t curTarget, uint64_t worldEpoch,
                                                const CrowdIdentity& at) {
#ifndef MUTANT_HUNTERTAR_HOLD_REBEGIN
    if (active) return std::nullopt;   // never overwrite the first hold's originalTarget
#endif
    if (crowdComp == 0 || curTarget == game::GameActor::NoActor) return std::nullopt;
    active = true;
    comp = crowdComp;
    originalTarget = curTarget;
    epoch = worldEpoch;
    identity = at;
    return game::GameActor::NoActor;
}

std::optional<uint32_t> CrowdTargetHold::end(uint64_t crowdComp, uint32_t curTarget, uint64_t worldEpoch,
                                              const CrowdIdentity& now) {
    if (!active || crowdComp != comp) return std::nullopt;
#ifndef MUTANT_HUNTERTAR_HOLD_STALE_RESTORE
    // A new world or a reused component address is not the object this hold was armed on: clear it, restore nothing.
    if (worldEpoch != epoch ||
        now.kind != identity.kind || now.members != identity.members) {
        reset();
        return std::nullopt;
    }
#else
    (void)worldEpoch;
    (void)now;
#endif
#ifdef MUTANT_HUNTERTAR_HOLD_NO_RESTORE
    (void)curTarget;
    reset();
    return std::nullopt;
#else
    if (curTarget != game::GameActor::NoActor) {
        reset();   // the game changed it: not ours to write
        return std::nullopt;
    }
    const uint32_t restore = originalTarget;
    reset();
    return restore;
#endif
}

void CrowdTargetHold::reset() {
    active = false;
    comp = 0;
    originalTarget = game::GameActor::NoActor;
    epoch = 0;
    identity = {};
}

const char* listReadName(ListRead r) {
    switch (r) {
        case ListRead::Unknown: return "unknown";
        case ListRead::Read: return "read";
        case ListRead::NotGameThread: return "not_game_thread";
        case ListRead::NoLock: return "no_lock";
        case ListRead::Busy: return "busy";
        case ListRead::BadCount: return "bad_count";
        case ListRead::BadArray: return "bad_array";
        case ListRead::LockUnreadable: return "lock_unreadable";
    }
    return "unknown";
}

namespace {
template <typename T>
bool readVal(const discovery::Sampler& s, uint64_t addr, T& out) {
    std::vector<uint8_t> buf(sizeof(T));
    if (!s.read(addr, buf.data(), sizeof(T))) return false;
    std::memcpy(&out, buf.data(), sizeof(T));
    return true;
}

// Canonical, 8-byte-aligned pointer form. Not a mapping or class test: the sampler's guarded read is what refuses
// unreadable memory; this only keeps the arithmetic and the object starts sane.
bool pointerLike(uint64_t p) {
    return p >= 0x10000 && p < 0x0000800000000000ULL && (p & 7) == 0;
}

// A non-blocking shared lock for one list. Never blocks; false means the caller must refuse the array.
bool lockList(const SnapshotLocks& locks, uint64_t lockAddress, bool& held) {
    held = false;
#ifdef MUTANT_HUNTERTAR_SNAPSHOT_UNLOCKED
    (void)locks;
    (void)lockAddress;
    return true;   // the mutant reads the array with no game-thread assertion and no lock
#else
    if (!locks.gameThread) return false;
    if (!locks.tryShared || !locks.releaseShared) return false;
    auto* lock = reinterpret_cast<void*>(lockAddress);
    if (!locks.tryShared(lock)) return false;
    held = true;
    return true;
#endif
}
}  // namespace

std::optional<HunterSnapshot> readHunterSnapshot(const discovery::Sampler& s, mod::ImageBase base,
                                                 const SnapshotLocks& locks) {
    uint64_t hm = 0;
    if (!readVal(s, base + game::HunterManager::Slot, hm) || !pointerLike(hm)) return std::nullopt;

    HunterSnapshot snap;
    snap.manager = hm;
    snap.managerClassProven = false;
    // HunterManager is built inline and has no RTTI/vtable (bt_layout.h): there is no class check to make. Report it,
    // and rely on the guarded reads plus the pointer form above. A wild but readable manager is not excluded.
    snap.unknown.emplace_back("hunter manager class unknown (no RTTI/vtable in the pinned layout)");
    auto readScalar = [&](uint64_t addr, auto& out, const char* what) {
        if (!readVal(s, addr, out)) snap.unknown.emplace_back(std::string(what) + " unreadable");
    };
    readScalar(hm + game::HunterManager::Hands, snap.hands, "hands");
    readScalar(hm + game::HunterManager::Strength, snap.strength, "strength");
    readScalar(hm + game::HunterManager::Level, snap.level, "level");
    readScalar(hm + game::HunterManager::Grab, snap.grab, "grab");
    readScalar(hm + game::HunterManager::Resource, snap.resource, "resource");
    snap.activeAreaKnown = readVal(s, hm + game::HunterManager::CrowdWeak, snap.activeArea);
    if (!snap.activeAreaKnown) snap.unknown.emplace_back("active area unreadable");
    readScalar(hm + game::HunterManager::Gold, snap.gold, "gold");

    // Tar list hm+0xc0/+0xd0 under SRW lock +0x130: read only under the game's shared lock, bounded to the pinned cap.
    {
        bool held = false;
        uint64_t lockProbe = 0;
        // Probe the lock word with the guarded reader first: TryAcquireSRWLockShared itself is not fault-safe and must
        // never touch an unreadable/wild manager address.
        const bool lockReadable = readVal(s, hm + game::HunterManager::TarLock, lockProbe);
        const bool allowed = lockReadable && lockList(locks, hm + game::HunterManager::TarLock, held);
        if (allowed) {
            snap.tarList = ListRead::BadCount;
            if (readVal(s, hm + game::HunterManager::TarCount, snap.tarCount)) {
#ifdef MUTANT_HUNTERTAR_SNAPSHOT_COUNT_UNBOUNDED
                const bool bounded = snap.tarCount >= 0;
#else
                const bool bounded = snap.tarCount >= 0 && snap.tarCount <= TarCapacity;
#endif
                if (bounded) {
                    snap.tarList = ListRead::Read;
                    for (int32_t i = 0; i < snap.tarCount; ++i) {
                        uint64_t recPtr = 0;
                        if (!readVal(s, hm + game::HunterManager::Tars + uint64_t(i) * 8, recPtr) ||
                            !pointerLike(recPtr)) {
                            snap.unknown.emplace_back("tar[" + std::to_string(i) + "] not a readable pointer");
                            continue;
                        }
                        TarRecord rec{};
                        if (readVal(s, recPtr, rec)) snap.tars.push_back(rec);
                        else snap.unknown.emplace_back("tar[" + std::to_string(i) + "] unreadable");
                    }
                } else {
                    snap.unknown.emplace_back("tar count " + std::to_string(snap.tarCount) + " outside 0.." +
                                              std::to_string(TarCapacity));
                }
            } else {
                snap.unknown.emplace_back("tar count unreadable");
            }
            if (held) locks.releaseShared(reinterpret_cast<void*>(hm + game::HunterManager::TarLock));
        } else if (!lockReadable) {
            snap.tarList = ListRead::LockUnreadable;
            snap.unknown.emplace_back("tar lock word unreadable");
        } else {
            snap.tarList = !locks.gameThread ? ListRead::NotGameThread
                                             : (!locks.tryShared || !locks.releaseShared) ? ListRead::NoLock
                                                                                          : ListRead::Busy;
            snap.unknown.emplace_back(std::string("tar list refused: ") + listReadName(snap.tarList));
        }
    }

    // Crowd list hm+0x50/+0x58 under SRW lock +0x128: read only under the game's shared lock, bounded to CrowdCapacity.
    {
        bool held = false;
        uint64_t lockProbe = 0;
        const bool lockReadable = readVal(s, hm + game::HunterManager::HuntLock, lockProbe);
        const bool allowed = lockReadable && lockList(locks, hm + game::HunterManager::HuntLock, held);
        if (allowed) {
            snap.crowdList = ListRead::BadCount;
            uint64_t crowdsPtr = 0;
            if (readVal(s, hm + game::HunterManager::CrowdCount, snap.crowdCount)) {
#ifdef MUTANT_HUNTERTAR_SNAPSHOT_COUNT_UNBOUNDED
                const bool bounded = snap.crowdCount >= 0;
#else
                const bool bounded = snap.crowdCount >= 0 && snap.crowdCount <= CrowdCapacity;
#endif
                if (bounded) {
                    snap.crowdList = ListRead::Read;
                    if (snap.crowdCount > 0) {
                        if (!readVal(s, hm + game::HunterManager::Crowds, crowdsPtr) || !pointerLike(crowdsPtr)) {
                            snap.crowdList = ListRead::BadArray;
                            snap.unknown.emplace_back("crowd entry array not a readable pointer");
                        } else {
                            for (int32_t i = 0; i < snap.crowdCount; ++i) {
                                uint64_t entry = 0;
                                if (!readVal(s, crowdsPtr + uint64_t(i) * 8, entry) || !pointerLike(entry) ||
                                    entry <= game::HunterCrowd::EntryOffset) {
                                    snap.unknown.emplace_back("crowd[" + std::to_string(i) + "] not a pointer");
                                    continue;
                                }
                                const uint64_t comp = entry - game::HunterCrowd::EntryOffset;
                                CrowdInfo ci;
                                ci.comp = comp;
                                bool complete = readVal(s, comp, ci.vtable);
#ifdef MUTANT_HUNTERTAR_CROWD_CLASS_ANY
                                ci.classProven = true;   // the mutant accepts any first qword as the class
#else
                                ci.classProven = ci.vtable == base + game::HunterCrowd::Vtable;
#endif
                                uint64_t areaRef = 0;
                                bool areaRead = readVal(s, comp + game::HunterCrowd::AreaRef, areaRef);
                                ci.area = areaRef;
                                ci.localKnown = areaRead && snap.activeAreaKnown;
                                ci.local = ci.localKnown && crowdIsLocal(areaRef, snap.activeArea);
                                complete &= readVal(s, comp + game::HunterCrowd::State, ci.state);
                                complete &= readVal(s, comp + game::HunterCrowd::Target, ci.target);
#ifdef MUTANT_HUNTERTAR_KIND_WIDE
                                // The mutant reads the whole dword and keeps its high byte: that is the old 32-bit
                                // over-read (live 0x41000000 printed +0x153 = 0x41 as the kind), not the field.
                                uint32_t wideKind = 0;
                                complete &= readVal(s, comp + game::HunterCrowd::Kind, wideKind);
                                ci.kind = static_cast<uint8_t>(wideKind >> 24);
#else
                                complete &= readVal(s, comp + game::HunterCrowd::Kind, ci.kind);   // one byte
#endif
                                complete &= readVal(s, comp + game::HunterCrowd::Flag, ci.flag);
                                complete &= readVal(s, comp + game::HunterCrowd::Outside, ci.outside);
                                complete &= readVal(s, comp + game::HunterCrowd::Centre, ci.centre);
                                complete &= readVal(s, comp + game::HunterCrowd::Radius, ci.radius);
                                complete &= readVal(s, comp + game::HunterCrowd::Members, ci.members);
                                complete &= readVal(s, comp + game::HunterCrowd::TarDoes, ci.tarDoes);
                                complete &= readVal(s, comp + game::HunterCrowd::OwnTar, ci.ownTar);
                                ci.targetHasActorBits = crowdTargetHasActorBits(ci.target);
                                ci.targetIsNoActor = ci.target == game::GameActor::NoActor;
                                ci.complete = complete && areaRead;
                                if (!ci.complete)
                                    snap.unknown.emplace_back("crowd[" + std::to_string(i) +
                                                              "] fields incomplete");
                                snap.crowds.push_back(ci);
                            }
                        }
                    }
                } else {
                    snap.unknown.emplace_back("crowd count " + std::to_string(snap.crowdCount) + " outside 0.." +
                                              std::to_string(CrowdCapacity));
                }
            } else {
                snap.unknown.emplace_back("crowd count unreadable");
            }
            if (held) locks.releaseShared(reinterpret_cast<void*>(hm + game::HunterManager::HuntLock));
        } else if (!lockReadable) {
            snap.crowdList = ListRead::LockUnreadable;
            snap.unknown.emplace_back("crowd lock word unreadable");
        } else {
            snap.crowdList = !locks.gameThread ? ListRead::NotGameThread
                                               : (!locks.tryShared || !locks.releaseShared) ? ListRead::NoLock
                                                                                            : ListRead::Busy;
            snap.unknown.emplace_back(std::string("crowd list refused: ") + listReadName(snap.crowdList));
        }
    }

    uint64_t gm = 0;
    if (readVal(s, base + game::GazerManager::Slot, gm) && pointerLike(gm)) {
        uint64_t voidout = 0;
        float concentration = 0.0f;
        if (readVal(s, gm + game::GazerManager::VoidoutResource, voidout) &&
            readVal(s, gm + game::GazerManager::Concentration, concentration)) {
            snap.gazerManager = gm;
            snap.voidoutResource = voidout;
            snap.concentration = concentration;
            snap.gazerKnown = true;
        } else {
            snap.unknown.emplace_back("gazer manager fields unreadable");
        }
    } else if (gm != 0) {
        snap.unknown.emplace_back("gazer manager pointer not readable/pointer-like");
    }
    return snap;
}

codepins::Table pins() {
    using namespace game::HunterNative;
    return {
        // Xbox: the same functions (the four BT managers' tick 0x2e108b0, the gazer action handler's hunt start, the
        // locomotion's tar read) take the hunter manager from its slot instead of rcx; the layout is the same.
        {"tar_read", TarRead, {0x40, 0x55, 0x48, 0x83, 0xec, 0x40, 0x48, 0x89, 0x5c, 0x24, 0x58, 0x48, 0x8d, 0xa9, 0x30, 0x01},
            {{"xbox", {0x41, 0x57, 0x48, 0x83, 0xec, 0x50, 0x48, 0x89, 0x5c, 0x24, 0x60, 0x48, 0x8b, 0xda, 0x48, 0x89}}}},
        {"hunt_start", HuntStart, {0x40, 0x55, 0x53, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x48, 0x8b, 0xec, 0x48, 0x83, 0xec, 0x70},
            {{"xbox", {0x40, 0x55, 0x53, 0x57, 0x41, 0x54, 0x41, 0x57, 0x48, 0x8b, 0xec, 0x48, 0x83, 0xec, 0x70, 0x48}}}},
        {"found_handler", FoundHandler, {0x4c, 0x8b, 0xdc, 0x56, 0x57, 0x48, 0x81, 0xec, 0xb8, 0x01, 0x00, 0x00},
            {{"xbox", {0x4c, 0x8b, 0xdc, 0x56, 0x41, 0x56, 0x48, 0x81, 0xec, 0xf8, 0x00, 0x00}}}},
        {"tar_add", TarAddSite, {0x8b, 0x83, 0xc0, 0x00, 0x00, 0x00, 0x83, 0xf8, 0x0a, 0x74, 0x0e, 0x48, 0x89, 0xac, 0xc3, 0xd0}},
        {"crowd_ctor_target", CrowdCtorTarget, {0xc7, 0x87, 0x40, 0x01, 0x00, 0x00, 0xff, 0xff, 0x1f, 0x00},
            {{"xbox", {0xc7, 0x81, 0x40, 0x01, 0x00, 0x00, 0xff, 0xff, 0x1f, 0x00}}}},   // the component in rcx
        {"loco_tar_read", LocoTarRead, {0x48, 0x85, 0xc9, 0x0f, 0x84, 0x01, 0x01, 0x00, 0x00, 0x48, 0x8d, 0x94, 0x24, 0x48, 0x0a, 0x00},
            {{"xbox", {0x48, 0x85, 0xc9, 0x0f, 0x84, 0xfd, 0x00, 0x00, 0x00, 0x48, 0x8d, 0x94, 0x24, 0x10, 0x01, 0x00}}}},   // its own frame
    };
}

std::string verify(const discovery::Sampler& s) {
#ifdef MUTANT_HUNTERTAR_PINS_UNCHECKED
    (void)s;
    return "";
#else
    return codepins::check(s, pins());
#endif
}

}  // namespace mod::huntertar
