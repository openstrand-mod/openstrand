#include "arenakinds.h"
#include "arenaload.h"
#include <cstring>
#include <iostream>
#include <map>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod::arenakinds;
namespace al = mod::arenaload;

struct Fake {
    static constexpr uint64_t B = 0x140000000;
    static constexpr uint64_t CM = 0x400000, TA = 0x410000;
    static constexpr uint64_t T_OCT = 0x420000, R_OCT = 0x430000, SC_OCT = 0x440000;
    static constexpr uint64_t T_QUAD = 0x422000, R_QUAD = 0x432000, SC_QUAD = 0x442000;
    static constexpr uint64_t T_GHOST = 0x424000, R_GHOST = 0x434000;
    static constexpr uint64_t AM = 0x600000, UA = 0x610000, U_OCT = 0x620000, U_QUAD = 0x621000, U_GHOST = 0x622000, U_JELLY = 0x623000;
    static constexpr uint64_t ACT_QUAD = 0x630000, A0 = 0x631000, A1 = 0x632000;
    static constexpr uint64_t SMO = 0x500000, BK = 0x510000, BE_LIST = 0x518000;
    static constexpr uint64_t E_OCT = 0x520000, E_QUAD = 0x521000, E_GHOST = 0x522000;
    static constexpr uint64_t C_OCT = 0x530000, OA_OCT = 0x531000, TMPL_OCT = 0x532000;
    static constexpr uint64_t C_QUAD = 0x540000, OA_QUAD = 0x541000, TMPL_QUAD = 0x542000;
    static constexpr uint64_t C_GHOST = 0x550000, OA_GHOST = 0x551000, TMPL_GHOST = 0x552000;
    static constexpr uint64_t H_SO = 0x560000, H_SQ = 0x561000, H_BO = 0x562000, E_BO = 0x563000, H_BQ = 0x564000, E_BQ = 0x565000;
    static constexpr uint64_t H_BG = 0x566000, E_BG = 0x567000;
    static constexpr uint64_t AR = 0x480000;
    // Derived vtables & RTTI descriptors (different from base vtables to prove type-id range matching).
    static constexpr uint64_t DerivedTerritoryVt = 0x3dbf900, DerivedTerritoryFn = 0x2001000, DerivedTerritoryRtti = 0x4c09900;
    static constexpr uint64_t DerivedSceneVt = 0x3d19900, DerivedSceneFn = 0x2001100, DerivedSceneRtti = 0x4b29900;
    static constexpr uint64_t TXT = 0x700000;

    std::map<uint64_t, uint8_t> mem;
    uint64_t nextText = TXT;

    template <class V> void put(uint64_t at, const V& v) {
        auto p = reinterpret_cast<const uint8_t*>(&v);
        for (size_t i = 0; i < sizeof v; ++i) mem[at + i] = p[i];
    }
    template <class V> V get(uint64_t at) const {
        V v{};
        auto p = reinterpret_cast<uint8_t*>(&v);
        for (size_t i = 0; i < sizeof v; ++i) p[i] = mem.at(at + i);
        return v;
    }
    uint64_t putStr(const char* s) {
        uint64_t at = nextText;
        for (size_t i = 0; i <= std::strlen(s); ++i) mem[at + i] = uint8_t(s[i]);
        nextText += (std::strlen(s) + 16) & ~size_t(15);
        return at;
    }
    void zero(uint64_t at, uint64_t n) {
        for (uint64_t i = 0; i < n; ++i) mem[at + i] = 0;
    }
    void putRttiGetter(uint64_t vtRva, uint64_t fnRva, uint64_t rttiRva, uint16_t typeId, uint16_t range) {
        put(B + vtRva, B + fnRva);
        const int32_t disp = int32_t(int64_t(B + rttiRva) - int64_t(B + fnRva + 7));
        std::array<uint8_t, 8> code{{0x48, 0x8d, 0x05, 0, 0, 0, 0, 0xc3}};
        std::memcpy(code.data() + 3, &disp, 4);
        put(B + fnRva, code);
        put(B + rttiRva + mod::game::RTTI::TypeId, typeId);
        put(B + rttiRva + mod::game::RTTI::TypeRange, range);
    }
    void putLink(uint64_t refAt, uint64_t handleAt, uint64_t entryAt, uint8_t flags, uint64_t obj, const char* loc,
                 const Uuid& u) {
        put(refAt, handleAt);
        put(handleAt, entryAt);
        put(handleAt + 8, (uint64_t(flags) << 52) | SMO);
        put(entryAt, putStr(loc));
        put(entryAt + EntryUuid, u);
        put(entryAt + EntryObject, obj);
        put(entryAt + EntryLinks, uint32_t(1));
    }

    Fake() {
        // Base RTTI ranges: TerritoryType id=100 span=5 (derived=103); SceneType id=200 span=4 (derived=202).
        put(B + TerritoryType + mod::game::RTTI::TypeId, uint16_t(100));
        put(B + TerritoryType + mod::game::RTTI::TypeRange, uint16_t(5));
        put(B + SceneType + mod::game::RTTI::TypeId, uint16_t(200));
        put(B + SceneType + mod::game::RTTI::TypeRange, uint16_t(4));
        putRttiGetter(DerivedTerritoryVt, DerivedTerritoryFn, DerivedTerritoryRtti, 103, 0);
        putRttiGetter(DerivedSceneVt, DerivedSceneFn, DerivedSceneRtti, 202, 0);

        // Area 200
        put(B + AreaSlot, AR);
        put(AR + AreaValid, uint8_t(1));
        put(AR + AreaId, uint16_t(200));

        // Catcher manager: 2 listed territories (octopus base class, quad DERIVED class).
        put(B + mod::game::DSCatcherManager::Slot, CM);
        put(CM + mod::game::DSCatcherManager::TerritoryCount, int32_t(2));
        put(CM + mod::game::DSCatcherManager::Territories, TA);
        put(TA, T_OCT);
        put(TA + 8, T_QUAD);

        // Octopus territory + resource + base Scene.
        zero(T_OCT, 0x200);
        put(T_OCT, B + mod::game::DSCatcherTerritoryLocator::Vtable);
        put(T_OCT + mod::game::DSCatcherTerritoryLocator::UUID, Uuid{{0x10, 0x01}});
        put(T_OCT + mod::game::DSCatcherTerritoryLocator::Centre, std::array<double, 3>{100.0, 200.0, 30.0});
        put(T_OCT + mod::game::DSCatcherTerritoryLocator::Radius, 150.0f);
        put(T_OCT + mod::game::DSCatcherTerritoryLocator::Resource, R_OCT);
        put(T_OCT + mod::game::DSCatcherTerritoryLocator::Param, uint64_t(0x901000));
        put(T_OCT + mod::game::DSCatcherTerritoryLocator::Scene, SC_OCT);

        zero(R_OCT, 0x80);
        put(R_OCT + ResourceUuid, Uuid{{0x10, 0x02}});
        put(R_OCT + mod::game::BtUnitResource::Original, Uuid{{0x10, 0x03}});
        put(R_OCT + mod::game::BtUnitResource::CatcherType, uint8_t(0));
        put(R_OCT + mod::game::BtUnitResource::Pool, uint32_t(1));
        put(R_OCT + mod::game::BtUnitResource::Entities, uint32_t(1));
        putLink(R_OCT + mod::game::BtUnitResource::Body, H_BO, E_BO, 0xf9, 0x801000, "ds/entities/npc/catchers/pe_cto_octopus",
                Uuid{{0x10, 0x04}});

        zero(SC_OCT, 0x3a0);
        put(SC_OCT, B + SceneClass);
        put(SC_OCT + SceneOriginal, Uuid{{0x10, 0x05}});
        putLink(SC_OCT + SceneObjects, H_SO, E_OCT, 0xf8, C_OCT,
                "levels/worlds/_l100_area01/leveldata/gl_ld/gl_ld_mission/00130/enemy/scenes/scn_00130_bt_catcher",
                Uuid{{0x10, 0x06}});

        // Quad territory (DERIVED class!) + resource + DERIVED Scene.
        zero(T_QUAD, 0x200);
        put(T_QUAD, B + DerivedTerritoryVt);
        put(T_QUAD + mod::game::DSCatcherTerritoryLocator::UUID, Uuid{{0x20, 0x01}});
        put(T_QUAD + mod::game::DSCatcherTerritoryLocator::Centre, std::array<double, 3>{668.0, 252.0, 150.0});
        put(T_QUAD + mod::game::DSCatcherTerritoryLocator::Radius, 230.0f);
        put(T_QUAD + mod::game::DSCatcherTerritoryLocator::Resource, R_QUAD);
        put(T_QUAD + mod::game::DSCatcherTerritoryLocator::Scene, SC_QUAD);

        zero(R_QUAD, 0x80);
        put(R_QUAD + ResourceUuid, Uuid{{0x20, 0x02}});
        put(R_QUAD + mod::game::BtUnitResource::Original, Uuid{{0x20, 0x03}});
        put(R_QUAD + mod::game::BtUnitResource::CatcherType, uint8_t(1));
        put(R_QUAD + mod::game::BtUnitResource::Pool, uint32_t(4));
        put(R_QUAD + mod::game::BtUnitResource::Entities, uint32_t(4));
        put(R_QUAD + mod::game::BtUnitResource::Param, uint64_t(0x902000));
        putLink(R_QUAD + mod::game::BtUnitResource::Body, H_BQ, E_BQ, 0xf9, 0x802000, "ds/entities/npc/catchers/pe_ctq_quad",
                Uuid{{0x20, 0x04}});

        zero(SC_QUAD, 0x3a0);
        put(SC_QUAD, B + DerivedSceneVt);
        put(SC_QUAD + SceneOriginal, Uuid{{0x20, 0x05}});
        putLink(SC_QUAD + SceneObjects, H_SQ, E_QUAD, 0xf8, C_QUAD,
                "levels/worlds/_l200_area02/leveldata/gl_ld/bt_area_668_quad", Uuid{{0x20, 0x06}});

        // Ghost unit resource (not in C+0x308 yet, only in actor manager + streaming collection).
        zero(R_GHOST, 0x80);
        put(R_GHOST + ResourceUuid, Uuid{{0x40, 0x02}});
        put(R_GHOST + mod::game::BtUnitResource::Original, Uuid{{0x40, 0x03}});
        put(R_GHOST + mod::game::BtUnitResource::CatcherType, uint8_t(4));
        put(R_GHOST + mod::game::BtUnitResource::Pool, uint32_t(1));
        put(R_GHOST + mod::game::BtUnitResource::Entities, uint32_t(1));
        putLink(R_GHOST + mod::game::BtUnitResource::Body, H_BG, E_BG, 0xf9, 0x804000, "ds/entities/npc/catchers/pe_ctg_ghost",
                Uuid{{0x40, 0x04}});

        // Actor manager units: octopus, quad (pool 4, 1 live), ghost, and jellyfish.
        put(B + mod::game::GameActorManager::Slot, AM);
        put(AM + mod::game::GameActorManager::UnitCount, int32_t(4));
        put(AM + mod::game::GameActorManager::Units, UA);
        put(UA, U_OCT);
        put(UA + 8, U_QUAD);
        put(UA + 16, U_GHOST);
        put(UA + 24, U_JELLY);

        zero(U_OCT, 0x280);
        put(U_OCT, B + mod::game::DSCatcherGameActorUnit::Vtable);
        put(U_OCT + mod::game::GameActorUnit::ActorCount, uint32_t(1));
        put(U_OCT + mod::game::GameActorUnit::Resource, R_OCT);
        put(U_OCT + UnitEntitySlots, int32_t(1));

        zero(U_QUAD, 0x280);
        put(U_QUAD, B + mod::game::DSCatcherGameActorUnit::Vtable);
        put(U_QUAD + mod::game::GameActorUnit::ActorCount, uint32_t(4));
        put(U_QUAD + mod::game::GameActorUnit::Actors, ACT_QUAD);
        put(U_QUAD + mod::game::GameActorUnit::Resource, R_QUAD);
        put(U_QUAD + UnitEntitySlots, int32_t(4));
        put(ACT_QUAD, A0);
        put(ACT_QUAD + 8, A1);
        put(ACT_QUAD + 16, uint64_t(0));
        put(ACT_QUAD + 24, uint64_t(0));
        put(A0 + mod::game::GameActor::Live, uint8_t(1));
        put(A1 + mod::game::GameActor::Live, uint8_t(0));

        zero(U_GHOST, 0x280);
        put(U_GHOST, B + mod::game::DSCatcherGameActorUnit::Vtable);
        put(U_GHOST + mod::game::GameActorUnit::ActorCount, uint32_t(1));
        put(U_GHOST + mod::game::GameActorUnit::Resource, R_GHOST);
        put(U_GHOST + UnitEntitySlots, int32_t(1));

        zero(U_JELLY, 0x100);
        put(U_JELLY, B + mod::game::DSCatcherJellyfishGameActorUnit::Vtable);

        // File ObjectCollections in streaming manager map: each holds a template territory (including DERIVED quad!).
        zero(C_OCT, 0x60);
        put(C_OCT, B + CollectionClass);
        put(C_OCT + CollectionCount, int32_t(1));
        put(C_OCT + CollectionArray, OA_OCT);
        put(OA_OCT, TMPL_OCT);
        zero(TMPL_OCT, 0x200);
        put(TMPL_OCT, B + mod::game::DSCatcherTerritoryLocator::Vtable);
        put(TMPL_OCT + mod::game::DSCatcherTerritoryLocator::UUID, Uuid{{0x10, 0x99}});
        put(TMPL_OCT + mod::game::DSCatcherTerritoryLocator::Resource, R_OCT);

        zero(C_QUAD, 0x60);
        put(C_QUAD, B + CollectionClass);
        put(C_QUAD + CollectionCount, int32_t(1));
        put(C_QUAD + CollectionArray, OA_QUAD);
        put(OA_QUAD, TMPL_QUAD);
        zero(TMPL_QUAD, 0x200);
        put(TMPL_QUAD, B + DerivedTerritoryVt);
        put(TMPL_QUAD + mod::game::DSCatcherTerritoryLocator::UUID, Uuid{{0x20, 0x99}});
        put(TMPL_QUAD + mod::game::DSCatcherTerritoryLocator::Resource, R_QUAD);

        zero(C_GHOST, 0x60);
        put(C_GHOST, B + CollectionClass);
        put(C_GHOST + CollectionCount, int32_t(1));
        put(C_GHOST + CollectionArray, OA_GHOST);
        put(OA_GHOST, TMPL_GHOST);
        zero(TMPL_GHOST, 0x200);
        put(TMPL_GHOST, B + mod::game::DSCatcherTerritoryLocator::Vtable);
        put(TMPL_GHOST + mod::game::DSCatcherTerritoryLocator::UUID, Uuid{{0x40, 0x99}});
        put(TMPL_GHOST + mod::game::DSCatcherTerritoryLocator::Resource, R_GHOST);

        put(E_GHOST, putStr("levels/worlds/_l400_area04/leveldata/gl_ld/ghost_catcher_objects"));
        put(E_GHOST + EntryUuid, Uuid{{0x40, 0x06}});
        put(E_GHOST + EntryObject, C_GHOST);
        put(E_GHOST + EntryLinks, uint32_t(1));

        // Streaming manager map (2 buckets; bucket 1 holds all 3 collection entries).
        put(B + StreamSlot, SMO);
        zero(SMO, 0x100);
        put(SMO + StreamMap, BK);
        put(SMO + StreamMapSize, uint32_t(2));
        zero(BK, 2 * BucketSize);
        put(BK + BucketSize, uint32_t(0x12345));
        put(BK + BucketSize + BucketCount, int32_t(3));
        put(BK + BucketSize + BucketEntries, BE_LIST);
        put(BE_LIST, E_OCT);
        put(BE_LIST + 8, E_QUAD);
        put(BE_LIST + 16, E_GHOST);
    }

    mod::discovery::Sampler sampler() const {
        mod::discovery::Sampler s{[this](uint64_t a, void* p, size_t n) {
            for (size_t i = 0; i < n; ++i) {
                auto it = mem.find(a + i);
                if (it == mem.end()) return false;
                static_cast<uint8_t*>(p)[i] = it->second;
            }
            return true;
        }, B};
        s.sections.push_back({B, 0x3b00000, true});   // the pinned code (codepins.h checks it lies in an executable section)
        return s;
    }
};

// Minimal fake world for generalized arenaload KIND template [pool N] testing (octopus / quad / ghost).
struct StreamWorld {
    static constexpr uint64_t B = 0x140000000;
    static constexpr uint64_t MG = 0x100000, RA = 0x110000, AA = 0x118000, ROOT = 0x200000;
    static constexpr uint64_t CM = 0x400000, TA = 0x410000, T = 0x420000, RES = 0x430000;
    static constexpr uint64_t SMO = 0x500000, REF = 0x510000, HANDLE = 0x511000, LOC = 0x512000, LTXT = 0x513000, REC = 0x514000;
    static constexpr uint64_t SE = 0x520000, COLL = 0x530000, OA = 0x531000, BH = 0x550000, BE = 0x551000, BODY = 0x552000;
    static constexpr uint64_t AM = 0x600000, UL = 0x601000;
    static constexpr uint64_t DerivedVt = 0x3dbf900, DerivedFn = 0x2001000, DerivedRtti = 0x4c09900;

    std::map<uint64_t, uint8_t> mem;
    KindInfo custom{};
    al::State state{};
    std::string order, logged;

    template <class V> void put(uint64_t at, const V& v) {
        auto p = reinterpret_cast<const uint8_t*>(&v);
        for (size_t i = 0; i < sizeof v; ++i) mem[at + i] = p[i];
    }
    template <class V> V get(uint64_t at) const {
        V v{};
        auto p = reinterpret_cast<uint8_t*>(&v);
        for (size_t i = 0; i < sizeof v; ++i) p[i] = mem.at(at + i);
        return v;
    }
    void pin(uint64_t rva, std::initializer_list<uint8_t> bytes) {
        uint64_t at = B + rva;
        for (uint8_t b : bytes) mem[at++] = b;
    }

    StreamWorld(Kind k, const char* path, const Uuid& objUuid, uint8_t ctype, bool derivedTerritory = false) {
        custom = info(k);
        custom.locationKnown = true;
        custom.objectsLocation = path;
        custom.objectsUuid = objUuid;
        custom.catcherType = ctype;

        put(B + al::ManagerSlot, MG);
        put(MG + al::ManagerState, uint32_t(1));
        put(MG + al::RootCount, int32_t(1));
        put(MG + al::RootArray, RA);
        put(RA, ROOT);
        put(MG + al::AllCount, int32_t(0));
        put(MG + al::AllArray, AA);
        put(B + mod::game::DSCatcherManager::Slot, CM);
        put(CM + mod::game::DSCatcherManager::TerritoryCount, int32_t(0));
        put(CM + mod::game::DSCatcherManager::Territories, TA);
        put(B + mod::game::GameActorManager::Slot, AM);
        put(AM + mod::game::GameActorManager::UnitCount, int32_t(0));
        put(AM + mod::game::GameActorManager::Units, UL);

        put(B + al::StreamSlot, SMO);
        for (uint64_t i = 0; i < 0x100; ++i) mem[SMO + i] = 0;
        put(SMO, B + al::StreamClass);
        put(B + al::StreamClass + 0x10, B + al::StreamLinkFn);
        put(B + al::StreamClass + 0x20, B + al::StreamUnlinkFn);
        put(B + al::StreamClass + 0x38, B + al::StreamAskFn);
        pin(al::StreamLinkFn, {0x48, 0x89, 0x5c, 0x24, 0x20, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57});
        pin(al::StreamAskFn, {0x48, 0x8b, 0x02, 0x4c, 0x8b, 0x08, 0x4d, 0x85, 0xc9, 0x74, 0x20, 0x49, 0x83, 0x79, 0x10, 0x00});
        pin(al::StreamRequestFn, {0x40, 0x55, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xec, 0x58, 0x48, 0x8b, 0x05, 0x9f, 0x1e, 0x18});
        pin(al::StreamReleaseFn, {0x40, 0x56, 0x41, 0x54, 0x48, 0x81, 0xec, 0x88, 0x00, 0x00, 0x00, 0x80, 0xb9, 0x99, 0x00, 0x00});
        pin(al::StreamUnlinkFn, {0x40, 0x56, 0x57, 0x48, 0x83, 0xec, 0x28, 0x80, 0xb9, 0x99, 0x00, 0x00, 0x00, 0x00, 0x48, 0x8b});

        put(REF, HANDLE);
        put(HANDLE, uint64_t(0));
        put(HANDLE + 8, uint64_t(0));
        put(LOC, LTXT);
        put(LOC + 8, uint64_t(0xffffffff));
        for (size_t i = 0; i <= std::strlen(path); ++i) mem[LTXT + i] = uint8_t(path[i]);
        for (uint64_t i = 0; i < al::RecordSize; ++i) mem[REC + i] = 0;

        if (derivedTerritory) {
            put(B + TerritoryType + mod::game::RTTI::TypeId, uint16_t(100));
            put(B + TerritoryType + mod::game::RTTI::TypeRange, uint16_t(5));
            put(B + DerivedVt, B + DerivedFn);
            const int32_t disp = int32_t(int64_t(B + DerivedRtti) - int64_t(B + DerivedFn + 7));
            std::array<uint8_t, 8> code{{0x48, 0x8d, 0x05, 0, 0, 0, 0, 0xc3}};
            std::memcpy(code.data() + 3, &disp, 4);
            put(B + DerivedFn, code);
            put(B + DerivedRtti + mod::game::RTTI::TypeId, uint16_t(104));
            put(B + DerivedRtti + mod::game::RTTI::TypeRange, uint16_t(0));
        }
    }

    void arrive(uint32_t initPool, uint32_t initEnt, bool derivedTerritory = false) {
        put(HANDLE + 8, (uint64_t(0xf8) << 52) | SMO);
        put(SE + EntryObject, COLL);
        for (uint64_t i = 0; i < 0x60; ++i) mem[COLL + i] = 0;
        put(COLL, B + CollectionClass);
        put(COLL + CollectionCount, int32_t(1));
        put(COLL + CollectionArray, OA);
        put(OA, T);
        for (uint64_t i = 0; i < 0x200; ++i) mem[T + i] = 0;
        put(T, B + (derivedTerritory ? DerivedVt : mod::game::DSCatcherTerritoryLocator::Vtable));
        put(T + 8, Uuid{{0x77, custom.catcherType}});
        put(T + mod::game::DSCatcherTerritoryLocator::Resource, RES);
        put(T + mod::game::DSCatcherTerritoryLocator::Centre, std::array<double, 3>{10.0, 20.0, 30.0});
        put(T + mod::game::DSCatcherTerritoryLocator::Radius, 180.0f);
        for (uint64_t i = 0; i < 0x80; ++i) mem[RES + i] = 0;
        put(RES + mod::game::BtUnitResource::Pool, initPool);
        put(RES + mod::game::BtUnitResource::Entities, initEnt);
        put(RES + mod::game::BtUnitResource::CatcherType, custom.catcherType);
        put(RES + mod::game::BtUnitResource::Body, BH);
        put(BH, BE);
        put(BH + 8, uint64_t(0));
        put(BE, LTXT);
        put(BE + EntryUuid, Uuid{{0x88, custom.catcherType}});
        put(BE + EntryObject, uint64_t(0));
        put(BE + EntryLinks, uint32_t(1));
    }
    void bodyIn() {
        put(BH + 8, uint64_t(0xf9) << 52);
        put(BE + EntryObject, BODY);
    }
    mod::discovery::Sampler sampler() const {
        mod::discovery::Sampler s{[this](uint64_t a, void* p, size_t n) {
            for (size_t i = 0; i < n; ++i) {
                auto it = mem.find(a + i);
                if (it == mem.end()) return false;
                static_cast<uint8_t*>(p)[i] = it->second;
            }
            return true;
        }, B};
        s.sections.push_back({B, 0x3b00000, true});   // the pinned code (codepins.h checks it lies in an executable section)
        return s;
    }
    al::Api api(bool useCustom) {
        al::Api a;
        if (useCustom) a.lookupKind = [this](Kind k) { return k == custom.kind ? &custom : &info(k); };
        a.storageFor = [](Kind) { return al::Storage{REF, LOC, REC}; };
        a.link = [this](uint64_t ref, uint64_t loc, const Uuid& target) {
            order += 'l';
            REQUIRE(ref == REF && loc == LOC);
            put(HANDLE, SE);
            put(HANDLE + 8, SMO);
            put(SE, LTXT);
            put(SE + 8, uint64_t(0));
            put(SE + EntryUuid, target);
            put(SE + EntryObject, uint64_t(0));
            put(SE + EntryLinks, uint64_t(1));
        };
        a.request = [this](uint64_t, uint8_t level) {
            order += 'r';
            if (!level) {
                put(HANDLE + 8, SMO);
                put(SE + EntryObject, uint64_t(0));
            }
        };
        a.unlink = [this](uint64_t) {
            order += 'u';
            put(HANDLE, uint64_t(0));
        };
        a.place = [this](uint64_t record, const std::array<double, 3>& at, float radius) {
            order += 'p';
            put(record + al::RecordPosition, at);
            put(record + al::RecordRadius, radius);
        };
        a.poke = [this](uint64_t at, uint64_t val) {
            order += 'k';
            put(at, val);
        };
        a.poke32 = [this](uint64_t at, uint32_t val) {
            order += 'w';
            put(at, val);
        };
        a.list = [this](uint64_t territory) {
            order += 'L';
            put(CM + mod::game::DSCatcherManager::TerritoryCount, int32_t(1));
            put(TA, territory);
        };
        a.unlist = [this](uint64_t) {
            order += 'U';
            put(CM + mod::game::DSCatcherManager::TerritoryCount, int32_t(0));
        };
        return a;
    }
};

int main() {
    try {
        // 1. Built-in kinds table invariants.
        REQUIRE(all().size() == size_t(Kind::Count));
        REQUIRE(findByName("titan") == Kind::Titan && info(Kind::Titan).catcherType == 3 && info(Kind::Titan).locationKnown);
        REQUIRE(findByName("whale") == Kind::Whale && info(Kind::Whale).catcherType == 2 && info(Kind::Whale).locationKnown);
        REQUIRE(findByName("octopus") == Kind::Octopus && info(Kind::Octopus).catcherType == 0 && info(Kind::Octopus).locationKnown);
        REQUIRE(findByName("quad") == Kind::Quad && info(Kind::Quad).catcherType == 1 && info(Kind::Quad).locationKnown);
        REQUIRE(findByName("ghost") == Kind::Ghost && info(Kind::Ghost).catcherType == 4 && !info(Kind::Ghost).locationKnown);
        REQUIRE(!findByName("catcher") && !findByName("higgs") && !findByName(""));
        REQUIRE(findByCatcherType(0) == Kind::Octopus && findByCatcherType(1) == Kind::Quad &&
              findByCatcherType(2) == Kind::Whale && findByCatcherType(3) == Kind::Titan &&
              findByCatcherType(4) == Kind::Ghost && !findByCatcherType(5));
        REQUIRE(refusal(info(Kind::Titan)).empty() && refusal(info(Kind::Whale)).empty() && refusal(info(Kind::Octopus)).empty() &&
              refusal(info(Kind::Quad)).empty());
        for (Kind k : {Kind::Ghost}) {
            const std::string r = refusal(info(k));
            REQUIRE(!r.empty() && r.find("not verified: ") == 0 && r.find("catcherloc") != std::string::npos);
        }

        // 2. Generalized arenaload parse (octopus/quad/ghost) & refusal for an unknown Location (ghost).
        for (const char* name : {"octopus", "quad", "ghost"}) {
            auto c = al::parse(std::string("arenaload ") + name + " template pool 3 run", "run");
            REQUIRE(c && c->verb == al::Verb::Load && c->templateRoute && c->pool == 3 && !c->boss && c->kind == findByName(name));
            auto u = al::parse(std::string("arenaunload ") + name + " run", "run");
            REQUIRE(u && u->verb == al::Verb::Unload && u->kind == findByName(name));
            auto l = al::parse(std::string("arenaloaded ") + name + " run", "run");
            REQUIRE(l && l->verb == al::Verb::Loaded && l->kind == findByName(name));
            auto sc = al::parse(std::string("arenaload ") + name + " scene run", "run");
            REQUIRE(sc && sc->sceneRoute && !sc->boss);
            // Default table: an unknown Location (the ghost's) refuses cleanly with zero writes.
            StreamWorld sw(*c->kind, "dummy", Uuid{{1}}, info(*c->kind).catcherType);
            const auto before = sw.mem;
            auto s = sw.sampler();
            if (*c->kind == Kind::Ghost) {
                REQUIRE(!al::load(s, *c, {true, true, true}, sw.api(false), sw.state, [&](const std::string& r) { sw.logged += r; }));
                REQUIRE(sw.order.empty() && sw.mem == before && !sw.state.active && sw.logged.find("catcherloc") != std::string::npos);
            }
            // Scene route refused for non-mission-plan kinds.
            REQUIRE(!al::load(s, *sc, {true, true, true}, sw.api(false), sw.state, [&](const std::string& r) { sw.logged += r; }));
            REQUIRE(sw.order.empty() && sw.mem == before);
        }

        // 3. Full arenaload KIND template [pool N] -> arenaloaded -> arenaunload for octopus, quad (DERIVED territory!), ghost.
        for (auto tc : {std::tuple<Kind, const char*, uint8_t, uint32_t, uint32_t, bool>{
                            Kind::Octopus, "levels/worlds/_l100_area01/octopus_objects", 0, 1, 2, false},
                        std::tuple<Kind, const char*, uint8_t, uint32_t, uint32_t, bool>{
                            Kind::Quad, "levels/worlds/_l200_area02/quad_objects", 1, 4, 4, true},
                        std::tuple<Kind, const char*, uint8_t, uint32_t, uint32_t, bool>{
                            Kind::Ghost, "levels/worlds/_l400_area04/ghost_objects", 4, 1, 2, false}}) {
            const auto [k, path, ctype, initPool, askPool, derived] = tc;
            StreamWorld sw(k, path, Uuid{{0xaa, ctype}}, ctype, derived);
            auto c = al::parse(std::string("arenaload ") + info(k).name + " template pool " + std::to_string(askPool) + " run", "run");
            REQUIRE(c);
            auto s = sw.sampler();
            auto api = sw.api(true);
            auto log = [&](const std::string& r) { sw.logged += r; };
            REQUIRE(al::load(s, *c, {true, true, true}, api, sw.state, log));
            REQUIRE(sw.order == "lr" && sw.state.active && sw.state.stream && sw.state.kind == k);
            sw.order.clear();
            REQUIRE(al::loaded(s, {true, true, true}, api, sw.state, log) == al::Progress::Waiting);
            sw.arrive(initPool, initPool, derived);
            REQUIRE(al::loaded(s, {true, true, true}, api, sw.state, log) == al::Progress::Waiting);
            REQUIRE(sw.state.listed && sw.state.poolSet && sw.get<uint32_t>(StreamWorld::RES + mod::game::BtUnitResource::Pool) == askPool);
            REQUIRE(sw.get<uint32_t>(StreamWorld::RES + mod::game::BtUnitResource::Entities) == askPool);
            sw.bodyIn();
            REQUIRE(al::loaded(s, {true, true, true}, api, sw.state, log) == al::Progress::Complete);
            sw.order.clear();
            REQUIRE(al::unload(s, {true, true, true}, api, sw.state, log));
            REQUIRE(!sw.state.active && sw.get<uint32_t>(StreamWorld::RES + mod::game::BtUnitResource::Pool) == initPool &&
                  sw.get<uint32_t>(StreamWorld::RES + mod::game::BtUnitResource::Entities) == initPool &&
                  sw.get<uint64_t>(StreamWorld::T + mod::game::DSCatcherTerritoryLocator::Scene) == 0);
        }

        // 4. `catcherloc` command parsing (stamp & type protections).
        {
            auto p = parseProbe("catcherloc run", "run");
            REQUIRE(p && !p->listKinds && !p->filterType);
            auto pk = parseProbe("catcherloc kinds run", "run");
            REQUIRE(pk && pk->listKinds);
            auto po = parseProbe("catcherloc octopus run", "run");
            REQUIRE(po && po->filterType == 0);
            auto pq = parseProbe("catcherloc quad run", "run");
            REQUIRE(pq && pq->filterType == 1);
            auto pg = parseProbe("catcherloc ghost run", "run");
            REQUIRE(pg && pg->filterType == 4);
            auto pn = parseProbe("catcherloc 1 run", "run");
            REQUIRE(pn && pn->filterType == 1);
            for (const char* bad : {"catcherloc", "catcherloc wrong", "catcherloc 5 run", "catcherloc 8 run",
                                    "catcherloc catcher run", "catcherloc a b run", "other run"})
                REQUIRE(!parseProbe(bad, "run"));
            REQUIRE(!parseProbe("catcherloc run", ""));
        }

        // 5. `catcherloc` gate protections (lab, thread, loaded).
        {
            Fake f;
            const auto before = f.mem;
            auto s = f.sampler();
            for (int i = 0; i < 3; ++i) {
                Gate g{true, true, true};
                if (i == 0) g.lab = false;
                if (i == 1) g.thread = false;
                if (i == 2) g.loaded = false;
                std::string out;
                REQUIRE(!probe(s, {}, g, [&](const std::string& r) { out += r; }));
                REQUIRE(out.find("refused") != std::string::npos && f.mem == before);
            }
        }

        // 6. `catcherloc kinds` output.
        {
            Fake f;
            std::string out;
            REQUIRE(probe(f.sampler(), {true, std::nullopt}, {true, true, true}, [&](const std::string& r) { out += r; }));
            REQUIRE(out.find("kind titan type 3 known yes") != std::string::npos);
            REQUIRE(out.find("kind octopus type 0 known yes") != std::string::npos);
            REQUIRE(out.find("kind quad type 1 known yes") != std::string::npos);
            REQUIRE(out.find("kind ghost type 4 known no") != std::string::npos);
        }

        // 7. `catcherloc` full read-only scan: base + DERIVED territories & scenes, units, streaming map holders, table-rows.
        {
            Fake f;
            const auto before = f.mem;
            std::string out;
            REQUIRE(probe(f.sampler(), {}, {true, true, true}, [&](const std::string& r) { out += r; }));
            REQUIRE(f.mem == before);
            REQUIRE(out.find("area 200") != std::string::npos);
            REQUIRE(out.find("scn_00130_bt_catcher") != std::string::npos);
            REQUIRE(out.find("pe_cto_octopus") != std::string::npos);
            // Derived quad territory + derived quad scene MUST be matched via RTTI type-id range!
            REQUIRE(out.find("type_id 103") != std::string::npos);
            REQUIRE(out.find("bt_area_668_quad") != std::string::npos);
            REQUIRE(out.find("pe_ctq_quad") != std::string::npos);
            REQUIRE(out.find("table-row kind=quad type=1 location=\"levels/worlds/_l200_area02/leveldata/gl_ld/bt_area_668_quad\"") != std::string::npos);
            // Unlisted ghost unit resource found in actor manager + streaming map holder!
            REQUIRE(out.find("ghost_catcher_objects") != std::string::npos);
            REQUIRE(out.find("pe_ctg_ghost") != std::string::npos);
            REQUIRE(out.find("1 jellyfish unit(s)") != std::string::npos);

            // Filtered probe: quad only omits octopus and ghost.
            std::string qout;
            REQUIRE(probe(f.sampler(), {false, uint8_t(1)}, {true, true, true}, [&](const std::string& r) { qout += r; }));
            REQUIRE(qout.find("bt_area_668_quad") != std::string::npos);
            REQUIRE(qout.find("scn_00130_bt_catcher") == std::string::npos);
            REQUIRE(qout.find("ghost_catcher_objects") == std::string::npos);
        }

        // 8. Bounds & managers protections.
        {
            Fake f;
            f.put(Fake::CM + mod::game::DSCatcherManager::TerritoryCount, int32_t(MaxTerritories + 1));
            std::string out;
            REQUIRE(!probe(f.sampler(), {}, {true, true, true}, [&](const std::string& r) { out += r; }));
            REQUIRE(out.find("implausible") != std::string::npos);
        }
        {
            Fake f;
            f.put(Fake::B + mod::game::DSCatcherManager::Slot, uint64_t(0));
            f.put(Fake::B + mod::game::GameActorManager::Slot, uint64_t(0));
            f.put(Fake::B + StreamSlot, uint64_t(0));
            std::string out;
            REQUIRE(!probe(f.sampler(), {}, {true, true, true}, [&](const std::string& r) { out += r; }));
            REQUIRE(out.find("unavailable") != std::string::npos);
        }

        std::cout << "arenakinds: kinds table, generalized arenaload and catcherloc probe passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
