#include "huntertar.h"
#include "discovery.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <map>

namespace {
using namespace mod::huntertar;
using namespace mod::game;

// A fake non-blocking SRW shared lock: the tests count the calls, and can make the lock busy.
struct FakeLockState {
    bool busy = false;
    int tries = 0;
    int releases = 0;
};
FakeLockState* g_lock = nullptr;
bool fakeTry(void*) {
    ++g_lock->tries;
    return !g_lock->busy;
}
void fakeRelease(void*) { ++g_lock->releases; }
SnapshotLocks groundedLocks() {
    SnapshotLocks l;
    l.gameThread = true;
    l.tryShared = &fakeTry;
    l.releaseShared = &fakeRelease;
    return l;
}

struct FakeMem {
    uint64_t imageBase = 0x140000000ull;
    std::map<uint64_t, std::vector<uint8_t>> mem;
    mod::discovery::Sampler makeSampler() const {
        mod::discovery::Sampler s(
            [this](uint64_t addr, void* out, size_t n) -> bool {
                for (const auto& [start, bytes] : mem) {
                    if (addr >= start && addr + n <= start + bytes.size()) {
                        std::memcpy(out, bytes.data() + (addr - start), n);
                        return true;
                    }
                }
                return false;
            },
            imageBase);
        s.sections.push_back({imageBase, 0x4000000ull, true});
        return s;
    }
    template <typename T>
    void writeVal(uint64_t addr, const T& v) {
        std::vector<uint8_t> b(sizeof(T));
        std::memcpy(b.data(), &v, sizeof(T));
        mem[addr] = std::move(b);
    }
};

void testInsideTest() {
    TarRecord rec;
    rec.pos[0] = 100.0;
    rec.pos[1] = 200.0;
    rec.pos[2] = 10.0;
    rec.radius = 6.0f;
    rec.height = 2.0f;

    auto r = insideTest({105.0, 200.0, 11.0}, rec);
    assert(r.inside);
    assert(std::fabs(r.innerRadius - 5.5) < 1e-6);

    auto out2d = insideTest({105.6, 200.0, 11.0}, rec);
    assert(!out2d.inside);

    auto outZ = insideTest({100.0, 200.0, 12.1}, rec);
    assert(!outZ.inside);

    // Small radius clamps innerRadius to at least 1.0 m (0x14280aec4).
    rec.radius = 1.0f;
    auto small = insideTest({100.8, 200.0, 11.0}, rec);
    assert(std::fabs(small.innerRadius - 1.0) < 1e-6);
    assert(small.inside);
}

void testTarList() {
    uint64_t ptrs[TarCapacity + 2]{};
    int32_t count = 0;
    for (int i = 0; i < TarCapacity; ++i) {
        assert(listAdd(count, ptrs, 0x1000ull + uint64_t(i) * 0x20));
    }
    assert(count == TarCapacity);
    // Must refuse when full (kills MUTANT_HUNTERTAR_CAP_OVERFLOW).
    assert(!listAdd(count, ptrs, 0x9999ull));
    assert(count == TarCapacity);

    // Remove middle element: shifts subsequent entries down and zeroes tail (kills MUTANT_HUNTERTAR_REMOVE_NO_SHIFT).
    assert(listRemove(count, ptrs, 0x1000ull + 2 * 0x20));
    assert(count == TarCapacity - 1);
    assert(ptrs[2] == 0x1000ull + 3 * 0x20);
    assert(ptrs[TarCapacity - 1] == 0);
}

void testTarGate() {
    TarGateIn in;
    in.enabled = true;
    in.sourceOk = true;
    in.huntUp = true;
    in.sinceHuntMs = 500.0;
    in.distM = 50.0;
    in.hmReady = true;
    in.listCount = 0;

    assert(tarGate(in).action == TarAction::In);

    // Real-save safety gate refuses when realSaveOk is false (kills MUTANT_HUNTERTAR_REALSAVE_ALLOW).
    auto rs = in;
    rs.realSave = true;
    rs.realSaveOk = false;
    auto v = tarGate(rs);
    assert(v.action == TarAction::Out && v.reason == TarReason::RealSave);

    // Distance gate refuses > 300 m (kills MUTANT_HUNTERTAR_DIST_UNCHECKED).
    auto far = in;
    far.distM = 301.0;
    v = tarGate(far);
    assert(v.action == TarAction::Out && v.reason == TarReason::TooFar);

    // Boss tar on Beach allows hmReady == false when requireHmReady == false.
    auto beach = in;
    beach.hmReady = false;
    beach.requireHmReady = false;
    assert(tarGate(beach).action == TarAction::In);
    beach.requireHmReady = true;
    assert(tarGate(beach).action == TarAction::Out && tarGate(beach).reason == TarReason::HmNotReady);
}

void testCrowdTypes() {
    // The game's own target test is (id & 0x1fe000) != 0 (0x29d925b), not `id != NoActor`. Live target 0 has no
    // actor bits, so the crowd follows the local player; NoActor is a separate sentinel (kills MUTANT_HUNTERTAR_TARGET_ANY).
    assert(!crowdTargetHasActorBits(0));
    assert(!crowdTargetHasActorBits(0x123));
    assert(crowdTargetHasActorBits(0x2000a));
    assert(crowdTargetHasActorBits(GameActor::NoActor));   // NoActor has the bits set; the mask is not a NoActor test

    // The comp+0x150 field is one byte: 0 Normal, 1 Blocker, 2 Gold, 3 Catcher, 4 Hideo (kills MUTANT_HUNTERTAR_KIND_WIDE).
    assert(std::string(crowdKindName(HunterCrowd::KindNormal)) == "normal");
    assert(std::string(crowdKindName(HunterCrowd::KindBlocker)) == "blocker");
    assert(std::string(crowdKindName(HunterCrowd::KindGold)) == "gold");
    assert(std::string(crowdKindName(HunterCrowd::KindCatcher)) == "catcher");
    assert(std::string(crowdKindName(HunterCrowd::KindHideo)) == "hideo");
    assert(std::string(crowdKindName(5)) == "unknown");
    assert(std::string(crowdKindName(0x41)) == "unknown");
}

void testCrowdAndHold() {
    // Local crowd check: comp+0x48 == hm+0x140 - 0x20 (kills MUTANT_HUNTERTAR_CROWD_LOCAL_OFF).
    assert(crowdIsLocal(0x5000 - 0x20, 0x5000));
    assert(!crowdIsLocal(0x5000, 0x5000));
    assert(!crowdIsLocal(0, 0));

    const CrowdIdentity id{4, 2};
    CrowdTargetHold hold;
    auto w = hold.begin(0x7000, 0x42, 7, id);
    assert(w.has_value() && *w == GameActor::NoActor);
    // A second begin while active is refused and keeps the first originalTarget (kills MUTANT_HUNTERTAR_HOLD_REBEGIN).
    assert(!hold.begin(0x7000, 0x99, 7, id).has_value());
    // Restores original target when comp still holds NoActor (kills MUTANT_HUNTERTAR_HOLD_NO_RESTORE).
    auto r = hold.end(0x7000, GameActor::NoActor, 7, id);
    assert(r.has_value() && *r == 0x42);
    assert(!hold.active);

    // A new world epoch clears the hold and restores nothing (kills MUTANT_HUNTERTAR_HOLD_STALE_RESTORE).
    hold.begin(0x7000, 0x42, 7, id);
    assert(!hold.end(0x7000, GameActor::NoActor, 8, id).has_value());
    assert(!hold.active);

    // A reused component address with another identity is not the object the hold was armed on.
    hold.begin(0x7000, 0x42, 7, id);
    assert(!hold.end(0x7000, GameActor::NoActor, 7, CrowdIdentity{5, 2}).has_value());
    assert(!hold.active);

    // Does not clobber if the game already changed target.
    hold.begin(0x7000, 0x42, 7, id);
    assert(!hold.end(0x7000, 0x99, 7, id).has_value());
    assert(!hold.active);
}

void testSnapshotAndPins() {
    FakeMem m;
    const uint64_t base = m.imageBase;
    const uint64_t hm = 0x200000ull;
    const uint64_t gm = 0x300000ull;
    const uint64_t recPtr = 0x400000ull;
    const uint64_t crowdsArr = 0x500000ull;
    const uint64_t comp = 0x600000ull;
    const uint64_t area = 0x700000ull;

    m.writeVal(base + HunterManager::Slot, hm);
    m.writeVal(hm + HunterManager::Hands, int32_t(2));
    m.writeVal(hm + HunterManager::Strength, 0.75f);
    m.writeVal(hm + HunterManager::Level, 1.1f);
    m.writeVal(hm + HunterManager::Grab, uint32_t(1));
    m.writeVal(hm + HunterManager::Resource, uint64_t(0x8888));
    m.writeVal(hm + HunterManager::CrowdWeak, area);
    m.writeVal(hm + HunterManager::Gold, uint8_t(1));
    m.writeVal(hm + HunterManager::TarLock, uint64_t(0));   // readable lock words: the snapshot probes them before locking
    m.writeVal(hm + HunterManager::HuntLock, uint64_t(0));
    m.writeVal(hm + HunterManager::TarCount, int32_t(1));
    m.writeVal(hm + HunterManager::Tars, recPtr);
    TarRecord rec{{10.0, 20.0, 30.0}, 8.0f, 2.0f};
    m.writeVal(recPtr, rec);

    m.writeVal(hm + HunterManager::CrowdCount, int32_t(1));
    m.writeVal(hm + HunterManager::Crowds, crowdsArr);
    m.writeVal(crowdsArr, comp + HunterCrowd::EntryOffset);
    m.writeVal(comp, base + HunterCrowd::Vtable);
    m.writeVal(comp + HunterCrowd::AreaRef, area - HunterCrowd::AreaRefOffset);
    m.writeVal(comp + HunterCrowd::State, uint8_t(1));
    m.writeVal(comp + HunterCrowd::Target, uint32_t(0x2000a));
    // One dword at +0x150: kind byte 2 (Gold), flag byte 1; +0x153 is 0x41 and must not become part of the kind.
    m.writeVal(comp + HunterCrowd::Kind, uint32_t(0x41000102));
    m.writeVal(comp + HunterCrowd::Outside, uint8_t(0));
    std::array<double, 3> centre{11.0, 22.0, 33.0};
    m.writeVal(comp + HunterCrowd::Centre, centre);
    m.writeVal(comp + HunterCrowd::Radius, 12.0f);
    m.writeVal(comp + HunterCrowd::Members, int32_t(3));
    m.writeVal(comp + HunterCrowd::OwnTar, TarRecord{{11.0, 22.0, 33.0}, 4.0f, 2.0f});
    m.writeVal(comp + HunterCrowd::TarDoes, uint8_t(1));

    m.writeVal(base + GazerManager::Slot, gm);
    m.writeVal(gm + GazerManager::VoidoutResource, uint64_t(0x9999));
    m.writeVal(gm + GazerManager::Concentration, 0.5f);

    auto s = m.makeSampler();
    FakeLockState lockState;
    g_lock = &lockState;
    auto snap = readHunterSnapshot(s, base, groundedLocks());
    assert(snap.has_value());
    assert(snap->hands == 2 && snap->gold == 1);
    assert(snap->tarList == ListRead::Read && snap->crowdList == ListRead::Read);
    assert(snap->tars.size() == 1 && snap->tars[0].radius == 8.0f);
    assert(snap->crowds.size() == 1 && snap->crowds[0].local && snap->crowds[0].localKnown &&
           snap->crowds[0].complete && snap->crowds[0].target == 0x2000a && !snap->crowds[0].targetIsNoActor &&
           snap->crowds[0].targetHasActorBits && snap->crowds[0].kind == HunterCrowd::KindGold &&
           snap->crowds[0].state == 1 && snap->crowds[0].flag == 1 && snap->crowds[0].members == 3 &&
           snap->crowds[0].ownTar.radius == 4.0f && snap->crowds[0].ownTar.height == 2.0f &&
           snap->crowds[0].tarDoes == 1 && snap->crowds[0].area == area - HunterCrowd::AreaRefOffset &&
           snap->crowds[0].classProven && snap->crowds[0].vtable == base + HunterCrowd::Vtable);
    assert(snap->gazerKnown && snap->voidoutResource == 0x9999 && std::fabs(snap->concentration - 0.5f) < 1e-6f);
    assert(lockState.tries == 2 && lockState.releases == 2);

    // A first qword that is not the DSHunterCrowdComponent vtable must not be reported as proven
    // (kills MUTANT_HUNTERTAR_CROWD_CLASS_ANY).
    m.writeVal(comp, base + HunterCrowd::Vtable + 8);
    snap = readHunterSnapshot(s, base, groundedLocks());
    assert(snap.has_value() && snap->crowds.size() == 1 && !snap->crowds[0].classProven);

    // Pins must fail on missing/mismatched bytes (kills MUTANT_HUNTERTAR_PINS_UNCHECKED).
    assert(!verify(s).empty());
    for (const auto& p : pins()) {
        std::vector<uint8_t> raw;
        raw.reserve(p.bytes.size());
        for (auto b : p.bytes) raw.push_back(b < 0 ? uint8_t(0) : uint8_t(b));
        m.mem[base + p.rva] = std::move(raw);
    }
    assert(verify(s).empty());
    m.mem[base + pins()[0].rva][0] ^= 0xff;
    assert(!verify(s).empty());
}

void testSnapshotSafety() {
    FakeMem m;
    const uint64_t base = m.imageBase;
    const uint64_t hm = 0x200000ull;
    const uint64_t recPtr = 0x400000ull;
    const uint64_t crowdsArr = 0x500000ull;
    const uint64_t comp = 0x600000ull;
    const uint64_t area = 0x700000ull;

    m.writeVal(base + HunterManager::Slot, hm);
    m.writeVal(hm + HunterManager::Hands, int32_t(1));
    m.writeVal(hm + HunterManager::CrowdWeak, area);
    m.writeVal(hm + HunterManager::TarLock, uint64_t(0));   // readable lock words: probed before locking
    m.writeVal(hm + HunterManager::HuntLock, uint64_t(0));
    m.writeVal(hm + HunterManager::TarCount, int32_t(1));
    m.writeVal(hm + HunterManager::Tars, recPtr);
    m.writeVal(recPtr, TarRecord{{1.0, 2.0, 3.0}, 4.0f, 2.0f});
    m.writeVal(hm + HunterManager::CrowdCount, int32_t(1));
    m.writeVal(hm + HunterManager::Crowds, crowdsArr);
    m.writeVal(crowdsArr, comp + HunterCrowd::EntryOffset);
    m.writeVal(comp, base + HunterCrowd::Vtable);
    m.writeVal(comp + HunterCrowd::AreaRef, area - HunterCrowd::AreaRefOffset);
    m.writeVal(comp + HunterCrowd::State, uint8_t(0));
    m.writeVal(comp + HunterCrowd::Target, uint32_t(0));
    m.writeVal(comp + HunterCrowd::Kind, uint32_t(0x41000001));
    m.writeVal(comp + HunterCrowd::Outside, uint8_t(0));
    m.writeVal(comp + HunterCrowd::Centre, std::array<double, 3>{1.0, 2.0, 3.0});
    m.writeVal(comp + HunterCrowd::Radius, 4.0f);
    m.writeVal(comp + HunterCrowd::Members, int32_t(1));
    m.writeVal(comp + HunterCrowd::OwnTar, TarRecord{{1.0, 2.0, 3.0}, 4.0f, 0.0f});

    auto s = m.makeSampler();
    FakeLockState lockState;
    g_lock = &lockState;

    // No game-thread assertion: the scalars are read but both arrays are refused (kills
    // MUTANT_HUNTERTAR_SNAPSHOT_UNLOCKED, which reads them anyway).
    auto snap = readHunterSnapshot(s, base);
    assert(snap.has_value());
    assert(snap->hands == 1);
    assert(snap->managerClassProven == false);
    assert(snap->tarList == ListRead::NotGameThread && snap->tars.empty());
    assert(snap->crowdList == ListRead::NotGameThread && snap->crowds.empty());
    assert(lockState.tries == 0);

    // Game thread but no lock callbacks: still refused.
    SnapshotLocks noLock;
    noLock.gameThread = true;
    snap = readHunterSnapshot(s, base, noLock);
    assert(snap.has_value());
    assert(snap->tarList == ListRead::NoLock && snap->crowdList == ListRead::NoLock);
    assert(lockState.tries == 0);

    // A busy lock is refused, never waited on.
    lockState.busy = true;
    snap = readHunterSnapshot(s, base, groundedLocks());
    assert(snap.has_value());
    assert(snap->tarList == ListRead::Busy && snap->crowdList == ListRead::Busy);
    assert(lockState.tries == 2 && lockState.releases == 0);

    // A valid shared lock reads the bounded arrays and releases both.
    lockState.busy = false;
    lockState.tries = lockState.releases = 0;
    snap = readHunterSnapshot(s, base, groundedLocks());
    assert(snap.has_value());
    assert(snap->tarList == ListRead::Read && snap->crowdList == ListRead::Read);
    assert(snap->tars.size() == 1 && snap->crowds.size() == 1);
    assert(!snap->crowds[0].targetHasActorBits && !snap->crowds[0].targetIsNoActor);   // live target 0
    assert(lockState.tries == 2 && lockState.releases == 2);

    // Counts above the pinned bounds are refused, never iterated (kills MUTANT_HUNTERTAR_SNAPSHOT_COUNT_UNBOUNDED).
    m.writeVal(hm + HunterManager::TarCount, int32_t(TarCapacity + 1));
    m.writeVal(hm + HunterManager::CrowdCount, int32_t(CrowdCapacity + 1));
    snap = readHunterSnapshot(s, base, groundedLocks());
    assert(snap.has_value());
    assert(snap->tarList == ListRead::BadCount && snap->tars.empty());
    assert(snap->crowdList == ListRead::BadCount && snap->crowds.empty());

    // A non-pointer-looking record and entry array are skipped, not read.
    m.writeVal(hm + HunterManager::TarCount, int32_t(1));
    m.writeVal(hm + HunterManager::Tars, uint64_t(0x10));
    m.writeVal(hm + HunterManager::CrowdCount, int32_t(1));
    m.writeVal(hm + HunterManager::Crowds, uint64_t(0x11));
    snap = readHunterSnapshot(s, base, groundedLocks());
    assert(snap.has_value());
    assert(snap->tarList == ListRead::Read && snap->tars.empty());
    assert(snap->crowdList == ListRead::BadArray && snap->crowds.empty());

    // An unreadable lock word refuses the list before any lock call: TryAcquireSRWLockShared is not fault-safe.
    m.mem.erase(hm + HunterManager::TarLock);
    m.mem.erase(hm + HunterManager::HuntLock);
    lockState.tries = 0;
    snap = readHunterSnapshot(s, base, groundedLocks());
    assert(snap.has_value());
    assert(snap->tarList == ListRead::LockUnreadable && snap->crowdList == ListRead::LockUnreadable);
    assert(lockState.tries == 0);
}
}  // namespace

int main() {
    testInsideTest();
    testTarList();
    testTarGate();
    testCrowdTypes();
    testCrowdAndHold();
    testSnapshotAndPins();
    testSnapshotSafety();
    std::cout << "huntertar-test: OK\n";
    return 0;
}
