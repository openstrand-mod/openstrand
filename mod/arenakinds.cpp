#include "arenakinds.h"
#include <algorithm>
#include <cstring>
#include <iomanip>
#include <set>
#include <sstream>
namespace mod::arenakinds {
namespace {
template <class T> bool rd(const discovery::Sampler& s, uint64_t at, T& v) {
    return s.readStrict(at, &v, sizeof v);
}
std::string hex(uint64_t v) {
    std::ostringstream o;
    o << "0x" << std::hex << v;
    return o.str();
}
std::string num(double v) {
    std::ostringstream o;
    o << std::fixed << std::setprecision(1) << v;
    return o.str();
}
Uuid parseUuid(const char* digits) {
    Uuid u{};
    if (!digits || std::strlen(digits) != 32) return u;
    for (size_t i = 0; i < 16; ++i)
        u[i] = uint8_t(std::stoul(std::string(digits + 2 * i, 2), nullptr, 16));
    return u;
}
std::string cstr(const discovery::Sampler& s, uint64_t at) {
    std::string o;
    if (!at) return o;
    for (size_t i = 0; i < 240; ++i) {
        char c = 0;
        if (!s.readOnce(at + i, &c, 1) || !c) break;
        o += (c >= 32 && c < 127) ? c : '?';
    }
    return o;
}
struct StreamLink {
    bool readable = false;
    uint64_t handle = 0, entry = 0, object = 0, locationPtr = 0;
    uint8_t flags = 0;
    uint32_t links = 0;
    Uuid target{};
    std::string location;
};
StreamLink readLink(const discovery::Sampler& s, uint64_t ref) {
    StreamLink l;
    uint64_t word = 0;
    if (!rd(s, ref, l.handle)) return l;
    l.readable = true;
    if (!l.handle) return l;
    if (!rd(s, l.handle, l.entry) || !rd(s, l.handle + 8, word)) {
        l.readable = false;
        return l;
    }
    l.flags = uint8_t(word >> 52);
    if (l.entry) {
        if (!rd(s, l.entry, l.locationPtr) || !rd(s, l.entry + EntryUuid, l.target) ||
            !rd(s, l.entry + EntryObject, l.object) || !rd(s, l.entry + EntryLinks, l.links)) {
            l.readable = false;
            return l;
        }
        l.location = cstr(s, l.locationPtr);
    }
    return l;
}
std::string describeLink(const StreamLink& l) {
    if (!l.readable) return "unreadable";
    if (!l.handle) return "no handle";
    if (!l.entry) return "handle " + hex(l.handle) + " unlinked flags " + hex(l.flags);
    return "handle " + hex(l.handle) + " entry " + hex(l.entry) + " flags " + hex(l.flags) +
           ((l.flags & 0x80) ? " loaded" : " not loaded") + " object " + hex(l.object) + " links " +
           std::to_string(l.links) + " Location \"" + l.location + "\" UUID " + arenaplan::hexUuid(l.target);
}
bool readCollection(const discovery::Sampler& s, uint64_t collection, std::vector<uint64_t>& out) {
    int32_t n = 0;
    uint64_t arr = 0;
    out.clear();
    if (!collection || !rd(s, collection + CollectionCount, n) || n < 0 ||
        uint32_t(n) > MaxCollectionObjects || !rd(s, collection + CollectionArray, arr) || (n && !arr))
        return false;
    out.resize(size_t(n));
    return !n || s.readStrict(arr, out.data(), 8 * size_t(n));
}
std::string gateWhy(const Gate& g) {
#ifndef MUTANT_ARENAKINDS_LAB
    if (!g.lab) return "needs puppet_probe";
#endif
#ifndef MUTANT_ARENAKINDS_THREAD
    if (!g.thread) return "not on the game thread";
#endif
#ifndef MUTANT_ARENAKINDS_LOADED
    if (!g.loaded) return "world/room unavailable or loading";
#endif
    (void)g;
    return {};
}
// Decode a Decima RTTI getter at vt[0]: `48 8d 05 <disp32> c3` (`lea rax, [rip+disp32]; ret`).
// Purely read-only (no native call). Returns the RTTI descriptor address, or 0 if not that stub.
uint64_t rttiFromVtable(const discovery::Sampler& s, uint64_t vt) {
    uint64_t fn = 0;
    if (!vt || !rd(s, vt, fn) || !fn) return 0;
    std::array<uint8_t, 8> code{};
    if (!rd(s, fn, code)) return 0;
    if (code[0] != 0x48 || code[1] != 0x8d || code[2] != 0x05 || code[7] != 0xc3) return 0;
    int32_t disp = 0;
    std::memcpy(&disp, code.data() + 3, 4);
    return uint64_t(int64_t(fn + 7) + int64_t(disp));
}
} // namespace

bool zeroUuid(const Uuid& u) {
    return std::all_of(u.begin(), u.end(), [](uint8_t b) { return b == 0; });
}

const std::array<KindInfo, size_t(Kind::Count)>& all() {
    static const std::array<KindInfo, size_t(Kind::Count)> table = {{
        {Kind::Titan,
         "titan",
         3,
         true,
         "levels/worlds/_l400_area04/leveldata/gl_ld/gl_ld_mission/00610/enemy/scenes/scn_00610_titan_resource",
         parseUuid("7d6fe06cd3b14947a8323d3cd9601fd5"),
         parseUuid("417f324c37f141738f46ec77921743d7"),
         parseUuid("25077d01fc7d3cc5a0e6b02e0e77d380"),
         "ds/entities/npc/catchers/pe_ctt_titan",
         Boss::Titan,
         289,
         "Boss Battle replay 289 (menu code 33)",
         "live 2026-11-24 (arenascene)"},
        {Kind::Whale,
         "whale",
         2,
         true,
         "levels/worlds/_l100_area01/leveldata/gl_ld/gl_ld_mission/00640/enemy/scenes/scn_00640_bt_catcher_objects",
         parseUuid("6569475c572d451f8d696a35d4f178b3"),
         parseUuid("20c856a9f6eb4f9686f2030869ef3a28"),
         parseUuid("7506205c5d4933c09ab82d917f223e75"),
         "ds/entities/npc/catchers/pe_ctw_whale",
         Boss::Whale,
         291,
         "Boss Battle replay 291 (menu code 35)",
         "live 2026-11-24 (arenascene)"},
        {Kind::Octopus,
         "octopus",
         0,
         true,
         "levels/worlds/_l100_area01/leveldata/gl_ld/gl_ld_mission/00130/enemy/scenes/scn_00130_bt107_boss_octopus_objects",
         parseUuid("cffa46a9fd28403db59eae8e40b5d429"),
         parseUuid("927567060ccc4a688b87b605a56ff575"),
         Uuid{},
         "ds/entities/npc/catchers/pe_cto_octpus",
         std::nullopt,
         287,
         "Boss Battle replay 287 (menu code 31)",
         "live 2026-11-24 (census in replay 287: territory type 0, radius 260, the collection's object 4)"},
        {Kind::Quad,
         "quad",
         1,
         true,
         "levels/worlds/_l200_area02/leveldata/gl_ld/gl_ld_mission/00430/enemy/scenes/scn_00430_bt213_boss_quad_objects",
         parseUuid("322418907717418581efaf3cb38190ca"),
         Uuid{},
         Uuid{},
         "ds/entities/npc/catchers/pe_ctq_quad",
         std::nullopt,
         288,
         "Boss Battle replay 288 (menu code 32), or the BT area by 668,252",
         "live 2026-11-24 (census in replay 296: territory type 1, radius 140, the collection's object 1, unit pool 4)"},
        {Kind::Ghost,
         "ghost",
         4,
         false,
         "",
         Uuid{},
         Uuid{},
         Uuid{},
         "ds/entities/npc/catchers/catcher_ghost",
         std::nullopt,
         0,
         "the open world: unitcensus 2026-11-24 found a ghost catcher unit (pool 1) at open ground, a MULE camp and a BT area, with no listed type-4 territory",
         "body Location live (unitcensus 2026-11-24); its unit comes from the area files (levels/worlds/_l100_area01 and _l200_area02, leveldata/area); no arena file seen yet: catcherloc reads what is listed"},
    }};
    return table;
}

const KindInfo& info(Kind k) {
    const auto& t = all();
    const size_t i = size_t(k);
    return t[i < t.size() ? i : 0];
}

Kind ofBoss(Boss b) { return b == Boss::Titan ? Kind::Titan : Kind::Whale; }

std::optional<Kind> findByName(const std::string& name) {
    for (const auto& entry : all())
        if (name == entry.name) return entry.kind;
    return std::nullopt;
}

std::optional<Kind> findByCatcherType(uint8_t catcherType) {
    for (const auto& entry : all())
        if (entry.catcherType == catcherType) return entry.kind;
    return std::nullopt;
}

const char* typeName(uint8_t catcherType) {
    switch (catcherType) {
        case 0: return "octopus";
        case 1: return "quad";
        case 2: return "whale";
        case 3: return "titan";
        case 4: return "ghost";
        default: return "unknown";
    }
}

std::string refusal(const KindInfo& k) {
#ifdef MUTANT_ARENAKINDS_UNKNOWN_LOC
    (void)k;
    return {};
#else
    if (k.locationKnown && k.objectsLocation && k.objectsLocation[0] && !zeroUuid(k.objectsUuid)) return {};
    return std::string("not verified: the arena file (streaming Location and ObjectCollection UUID) of ") + k.name +
           " (type " + std::to_string(k.catcherType) + ") is not known; run `catcherloc " + k.name + "` in " +
           k.probeHint + " and add the printed row to mod/arenakinds.cpp";
#endif
}

bool isOfType(const discovery::Sampler& s, uint64_t object, uint64_t typeRva,
              std::initializer_list<uint64_t> exactVtables, uint16_t* outTypeId) {
    uint64_t vt = 0;
    if (!object || !rd(s, object, vt) || !vt) return false;
    if (const uint64_t rtti = rttiFromVtable(s, vt)) {
        uint16_t mine = 0xffff, lo = 0xffff, span = 0;
        if (rd(s, rtti + game::RTTI::TypeId, mine) && rd(s, s.base + typeRva + game::RTTI::TypeId, lo) &&
            rd(s, s.base + typeRva + game::RTTI::TypeRange, span) && mine != 0xffff && lo != 0xffff) {
            if (outTypeId) *outTypeId = mine;
#ifndef MUTANT_ARENAKINDS_DERIVED
            if (uint16_t(mine - lo) <= span) return true;
#else
            if (mine == lo) return true;
#endif
        }
    }
    for (uint64_t rva : exactVtables)
        if (vt == s.base + rva) return true;
    return false;
}

bool isTerritory(const discovery::Sampler& s, uint64_t object, uint16_t* outTypeId) {
    return isOfType(s, object, TerritoryType, {game::DSCatcherTerritoryLocator::Vtable}, outTypeId);
}

bool isScene(const discovery::Sampler& s, uint64_t object, uint16_t* outTypeId) {
    return isOfType(s, object, SceneType, {SceneClass, SceneResourceClass}, outTypeId);
}

std::optional<ProbeCommand> parseProbe(const std::string& line, const std::string& stamp) {
    std::istringstream in(line);
    std::vector<std::string> w;
    for (std::string t; in >> t;) w.push_back(t);
    if (w.size() < 2) return std::nullopt;
#ifndef MUTANT_ARENAKINDS_STAMP
    if (stamp.empty() || w.back() != stamp) return std::nullopt;
#else
    (void)stamp;
#endif
    w.pop_back();
    if (w.empty() || w[0] != "catcherloc" || w.size() > 2) return std::nullopt;
    ProbeCommand c;
    if (w.size() == 1) return c;
    if (w[1] == "kinds") {
        c.listKinds = true;
        return c;
    }
    if (auto k = findByName(w[1])) {
        c.filterType = info(*k).catcherType;
        return c;
    }
    if (!w[1].empty() && w[1].size() <= 2 && w[1].find_first_not_of("0123456789") == std::string::npos) {
        const unsigned t = unsigned(std::stoul(w[1]));
#ifndef MUTANT_ARENAKINDS_TYPE
        if (t > 4) return std::nullopt;
#endif
        c.filterType = uint8_t(t);
        return c;
    }
    return std::nullopt;
}

bool probe(const discovery::Sampler& s, const ProbeCommand& c, const Gate& g, const Log& log) {
    const std::string head = "CATCHERLOC: ";
    if (auto why = gateWhy(g); !why.empty()) {
        log(head + "refused: " + why + "\n");
        return false;
    }
    if (c.listKinds) {
        std::ostringstream out;
        out << head << "built-in arena kinds (" << all().size() << "):\n";
        for (const auto& k : all()) {
            out << head << "kind " << k.name << " type " << unsigned(k.catcherType)
                << " known " << (k.locationKnown ? "yes" : "no");
            if (k.locationKnown)
                out << " Location \"" << k.objectsLocation << "\" objects_uuid " << arenaplan::hexUuid(k.objectsUuid)
                    << " body \"" << k.bodyLocation << "\"";
            else
                out << " probe: " << k.probeHint;
            if (k.replayCode) out << " replay " << k.replayCode;
            out << " (" << k.evidence << ")\n";
        }
        log(out.str());
        return true;
    }

    uint64_t C = 0, M = 0, SM = 0;
    const bool hasC = rd(s, s.base + game::DSCatcherManager::Slot, C) && C != 0;
    const bool hasM = rd(s, s.base + game::GameActorManager::Slot, M) && M != 0;
    const bool hasSM = rd(s, s.base + StreamSlot, SM) && SM != 0;
#ifndef MUTANT_ARENAKINDS_MANAGERS
    if (!hasC && !hasM && !hasSM) {
        log(head + "refused: catcher, actor and streaming managers are all unavailable\n");
        return false;
    }
#endif

    std::ostringstream out;
    uint16_t areaId = 0xffff;
    uint64_t A = 0;
    uint8_t areaValid = 0;
    const bool areaKnown = rd(s, s.base + AreaSlot, A) && A && rd(s, A + AreaValid, areaValid) && areaValid &&
                           rd(s, A + AreaId, areaId);
    out << head << "read only; area " << (areaKnown ? std::to_string(areaId) : std::string("unknown"))
        << ", catcher manager " << hex(C) << ", actor manager " << hex(M) << ", streaming manager " << hex(SM);
    if (c.filterType) out << ", filter " << typeName(*c.filterType) << " (" << unsigned(*c.filterType) << ")";
    out << "\n";

    struct SeenTerritory {
        uint64_t addr = 0, resource = 0, scene = 0, param = 0;
        uint64_t vtRva = 0;
        uint16_t typeId = 0xffff;
        Uuid uuid{}, resUuid{}, resOrig{}, sceneOrig{};
        uint8_t catcherType = 0xff;
        uint32_t pool = 0, entities = 0;
        std::array<double, 3> centre{};
        float radius = 0;
        StreamLink body{}, sceneObjects{};
        bool sceneIsScene = false;
    };
    std::vector<SeenTerritory> territories;
    std::set<uint64_t> wantedResources, wantedScenes, wantedTerritories;
    std::vector<Uuid> wantedResourceOriginals;

    // 1. Listed catcher territories (C+0x308/+0x310).
    if (hasC) {
        int32_t n = 0;
        uint64_t arr = 0;
        if (!rd(s, C + game::DSCatcherManager::TerritoryCount, n) || !rd(s, C + game::DSCatcherManager::Territories, arr) || n < 0 ||
#ifndef MUTANT_ARENAKINDS_BOUNDS
            uint32_t(n) > MaxTerritories ||
#endif
            (n && !arr)) {
            log(head + "refused: catcher manager territory list unreadable or count implausible (" +
                std::to_string(n) + ")\n");
            return false;
        }
        out << head << "listed territories: " << n << "\n";
        for (int32_t i = 0; i < n && uint32_t(i) < MaxTerritories; ++i) {
            uint64_t T = 0;
            if (!rd(s, arr + 8 * uint64_t(i), T) || !T) continue;
            SeenTerritory st;
            st.addr = T;
            uint64_t vt = 0;
            if (rd(s, T, vt) && vt >= s.base) st.vtRva = vt - s.base;
            isTerritory(s, T, &st.typeId);
            rd(s, T + game::DSCatcherTerritoryLocator::UUID, st.uuid);
            rd(s, T + game::DSCatcherTerritoryLocator::Centre, st.centre);
            rd(s, T + game::DSCatcherTerritoryLocator::Radius, st.radius);
            rd(s, T + game::DSCatcherTerritoryLocator::Resource, st.resource);
            rd(s, T + game::DSCatcherTerritoryLocator::Param, st.param);
            rd(s, T + game::DSCatcherTerritoryLocator::Scene, st.scene);
            if (st.resource) {
                rd(s, st.resource + ResourceUuid, st.resUuid);
                rd(s, st.resource + game::BtUnitResource::Original, st.resOrig);
                rd(s, st.resource + game::BtUnitResource::CatcherType, st.catcherType);
                rd(s, st.resource + game::BtUnitResource::Pool, st.pool);
                rd(s, st.resource + game::BtUnitResource::Entities, st.entities);
                if (!st.param) rd(s, st.resource + game::BtUnitResource::Param, st.param);
                st.body = readLink(s, st.resource + game::BtUnitResource::Body);
            }
            if (c.filterType && st.catcherType != *c.filterType) continue;
            if (st.scene) {
                st.sceneIsScene = isScene(s, st.scene);
                if (st.sceneIsScene) {
                    rd(s, st.scene + SceneOriginal, st.sceneOrig);
                    st.sceneObjects = readLink(s, st.scene + SceneObjects);
                }
            }
            territories.push_back(st);
            wantedTerritories.insert(st.addr);
            if (st.resource) {
                wantedResources.insert(st.resource);
                if (!zeroUuid(st.resOrig)) wantedResourceOriginals.push_back(st.resOrig);
            }
            if (st.scene) wantedScenes.insert(st.scene);

            out << head << "territory[" << i << "] " << hex(st.addr) << " vt " << hex(st.vtRva)
                << (st.typeId != 0xffff ? " type_id " + std::to_string(st.typeId) : std::string())
                << " UUID " << arenaplan::hexUuid(st.uuid) << " kind " << typeName(st.catcherType)
                << " (" << unsigned(st.catcherType) << ") at " << num(st.centre[0]) << " " << num(st.centre[1])
                << " " << num(st.centre[2]) << " r " << num(st.radius) << " param " << hex(st.param) << "\n";
            out << head << "  resource " << hex(st.resource) << " UUID " << arenaplan::hexUuid(st.resUuid)
                << " OriginalUUID " << arenaplan::hexUuid(st.resOrig) << " pool(R+0x20) " << st.pool
                << " entities(R+0x24) " << st.entities << " body: " << describeLink(st.body) << "\n";
            out << head << "  scene(T+0x1e0) " << hex(st.scene)
                << (st.sceneIsScene ? " Scene OriginalUUID " + arenaplan::hexUuid(st.sceneOrig) +
                                          " objects(+0x158): " + describeLink(st.sceneObjects)
                                    : (st.scene ? std::string(" (not a Scene)") : std::string(" null")))
                << "\n";
            if (st.sceneIsScene && st.sceneObjects.readable && (st.sceneObjects.flags & 0x80) && st.sceneObjects.object) {
                std::vector<uint64_t> objs;
                if (readCollection(s, st.sceneObjects.object, objs)) {
                    unsigned tmpl = 0;
                    for (size_t k = 0; k < objs.size(); ++k) {
                        uint16_t tid = 0xffff;
                        if (!objs[k] || !isTerritory(s, objs[k], &tid)) continue;
                        ++tmpl;
                        Uuid tu{};
                        uint64_t tr = 0, tvt = 0;
                        uint8_t tt = 0xff;
                        rd(s, objs[k] + game::DSCatcherTerritoryLocator::UUID, tu);
                        rd(s, objs[k] + game::DSCatcherTerritoryLocator::Resource, tr);
                        if (tr) rd(s, tr + game::BtUnitResource::CatcherType, tt);
                        if (rd(s, objs[k], tvt) && tvt >= s.base) tvt -= s.base;
                        out << head << "  file template[" << k << "] " << hex(objs[k]) << " vt " << hex(tvt)
                            << " UUID " << arenaplan::hexUuid(tu) << " type " << typeName(tt) << " (" << unsigned(tt)
                            << ") resource " << hex(tr) << "\n";
                    }
                    out << head << "table-row kind=" << typeName(st.catcherType) << " type=" << unsigned(st.catcherType)
                        << " location=\"" << st.sceneObjects.location << "\" objects_uuid="
                        << arenaplan::hexUuid(st.sceneObjects.target) << " scene_uuid="
                        << arenaplan::hexUuid(st.sceneOrig) << " territory_uuid=" << arenaplan::hexUuid(st.uuid)
                        << " body_location=\"" << st.body.location << "\" body_uuid="
                        << arenaplan::hexUuid(st.body.target) << " templates=" << tmpl << "\n";
                }
            }
        }
    }

    // 2. Loaded catcher units in actor manager (M+0x440/+0x448).
    if (hasM) {
        int32_t n = 0;
        uint64_t arr = 0;
        if (!rd(s, M + game::GameActorManager::UnitCount, n) || !rd(s, M + game::GameActorManager::Units, arr) || n < 0 ||
#ifndef MUTANT_ARENAKINDS_BOUNDS
            uint32_t(n) > MaxUnits ||
#endif
            (n && !arr)) {
            log(head + "refused: actor manager unit list unreadable or count implausible (" +
                std::to_string(n) + ")\n");
            return false;
        }
        unsigned catcherUnits = 0, jellyfishUnits = 0;
        for (int32_t i = 0; i < n && uint32_t(i) < MaxUnits; ++i) {
            uint64_t u = 0, vt = 0;
            if (!rd(s, arr + 8 * uint64_t(i), u) || !u || !rd(s, u, vt)) continue;
            const uint64_t vtRva = vt >= s.base ? vt - s.base : vt;
            uint64_t R = 0;
            rd(s, u + game::GameActorUnit::Resource, R);
            if (vtRva == game::DSCatcherJellyfishGameActorUnit::Vtable) {
                ++jellyfishUnits;
                continue;
            }
            const bool knownRes = R && wantedResources.count(R) != 0;
            if (vtRva != game::DSCatcherGameActorUnit::Vtable && !knownRes) continue;
            uint8_t ctype = 0xff;
            uint32_t pool = 0, rPool = 0, rEnt = 0, live = 0;
            int32_t slots = -1;
            uint64_t actors = 0;
            Uuid rOrig{};
            StreamLink body{};
            rd(s, u + game::GameActorUnit::ActorCount, pool);
            rd(s, u + game::GameActorUnit::Actors, actors);
            rd(s, u + UnitEntitySlots, slots);
            if (R) {
                rd(s, R + game::BtUnitResource::CatcherType, ctype);
                rd(s, R + game::BtUnitResource::Pool, rPool);
                rd(s, R + game::BtUnitResource::Entities, rEnt);
                rd(s, R + game::BtUnitResource::Original, rOrig);
                body = readLink(s, R + game::BtUnitResource::Body);
            }
            if (c.filterType && ctype != *c.filterType) continue;
            ++catcherUnits;
            if (R) {
                wantedResources.insert(R);
                if (!zeroUuid(rOrig)) wantedResourceOriginals.push_back(rOrig);
            }
            for (uint32_t j = 0; j < std::min(pool, MaxPool) && actors; ++j) {
                uint64_t a = 0;
                uint8_t isLive = 0;
                if (rd(s, actors + 8 * uint64_t(j), a) && a && rd(s, a + game::GameActor::Live, isLive) && isLive) ++live;
            }
            out << head << "unit[" << i << "] " << hex(u) << " vt " << hex(vtRva) << " kind " << typeName(ctype)
                << " (" << unsigned(ctype) << ") pool " << pool << " (R+0x20 " << rPool << ") slots " << slots
                << " (R+0x24 " << rEnt << ") live " << live << " resource " << hex(R) << " OriginalUUID "
                << arenaplan::hexUuid(rOrig) << " body: " << describeLink(body) << "\n";
        }
        out << head << "actor manager units: " << n << " total, " << catcherUnits << " catcher unit(s), "
            << jellyfishUnits << " jellyfish unit(s) (separate manager 0x7becbc0)\n";
    }

    // 3. Streaming manager map scan (SM+0xa0): find every loaded ObjectCollection holding a matched
    //    territory, template territory (base or derived DSCatcherTerritoryLocator), unit resource, or scene.
    if (hasSM) {
        uint64_t buckets = 0;
        uint32_t size = 0;
        if (!rd(s, SM + StreamMap, buckets) || !rd(s, SM + StreamMapSize, size) || !buckets ||
#ifndef MUTANT_ARENAKINDS_BOUNDS
            size > MaxBuckets
#else
            false
#endif
        ) {
            out << head << "streaming map unreadable (buckets " << hex(buckets) << " size " << size << ")\n";
        } else {
            unsigned entries = 0, collections = 0, holders = 0;
            auto matchesOrig = [&](const Uuid& u) {
                return !zeroUuid(u) &&
                       std::find(wantedResourceOriginals.begin(), wantedResourceOriginals.end(), u) !=
                           wantedResourceOriginals.end();
            };
            for (uint32_t b = 0; b < size && b < MaxBuckets; ++b) {
                uint32_t hash = 0;
                int32_t n = 0;
                uint64_t list = 0;
                const uint64_t bucket = buckets + uint64_t(b) * BucketSize;
                if (!s.readOnce(bucket, &hash, 4) || !hash || !rd(s, bucket + BucketCount, n) || n <= 0 ||
                    uint32_t(n) > MaxBucketEntries || !rd(s, bucket + BucketEntries, list) || !list)
                    continue;
                for (int32_t i = 0; i < n; ++i) {
                    uint64_t entry = 0, obj = 0, vt = 0, locPtr = 0;
                    Uuid target{};
                    if (!rd(s, list + 8 * uint64_t(i), entry) || !entry || !rd(s, entry + EntryObject, obj)) continue;
                    ++entries;
                    if (!obj || !rd(s, obj, vt)) continue;
                    std::vector<uint64_t> allObjs;
                    const bool isColl = (vt == s.base + CollectionClass) && readCollection(s, obj, allObjs);
                    if (isColl) ++collections;

                    auto emitHolder = [&](const std::string& role, int idx) {
                        rd(s, entry, locPtr);
                        rd(s, entry + EntryUuid, target);
                        ++holders;
                        out << head << "holder: " << role
                            << (idx < 0 ? " is the object of"
                                        : " is object " + std::to_string(idx) + " of collection " + hex(obj) + " of")
                            << " entry " << hex(entry) << " Location \"" << cstr(s, locPtr) << "\" UUID "
                            << arenaplan::hexUuid(target) << "\n";
                    };

                    if (wantedTerritories.count(obj)) emitHolder("territory " + hex(obj), -1);
                    if (wantedResources.count(obj)) emitHolder("resource " + hex(obj), -1);
                    if (wantedScenes.count(obj)) emitHolder("scene " + hex(obj), -1);

                    if (!isColl) continue;
                    unsigned templateCount = 0;
                    struct MatchedTemplate {
                        size_t idx = 0;
                        uint64_t addr = 0, res = 0;
                        Uuid uuid{};
                        uint8_t ctype = 0xff;
                        StreamLink body{};
                    };
                    std::vector<MatchedTemplate> matchedTemplates;
                    for (size_t k = 0; k < allObjs.size(); ++k) {
                        const uint64_t o = allObjs[k];
                        if (!o) continue;
                        if (wantedTerritories.count(o)) emitHolder("territory " + hex(o), int(k));
                        if (wantedResources.count(o)) emitHolder("resource " + hex(o), int(k));
                        if (wantedScenes.count(o)) emitHolder("scene " + hex(o), int(k));
                        uint16_t tid = 0xffff;
                        if (isTerritory(s, o, &tid)) {
                            ++templateCount;
                            uint64_t tr = 0;
                            uint8_t tt = 0xff;
                            Uuid tu{}, trOrig{};
                            rd(s, o + game::DSCatcherTerritoryLocator::UUID, tu);
                            rd(s, o + game::DSCatcherTerritoryLocator::Resource, tr);
                            if (tr) {
                                rd(s, tr + game::BtUnitResource::CatcherType, tt);
                                rd(s, tr + game::BtUnitResource::Original, trOrig);
                            }
                            const bool resHit = (tr && wantedResources.count(tr)) || matchesOrig(trOrig);
                            const bool typeHit = c.filterType ? (tt == *c.filterType) : (tt <= 4);
                            if (resHit || (wantedTerritories.empty() && typeHit)) {
                                MatchedTemplate mt;
                                mt.idx = k;
                                mt.addr = o;
                                mt.res = tr;
                                mt.uuid = tu;
                                mt.ctype = tt;
                                if (tr) mt.body = readLink(s, tr + game::BtUnitResource::Body);
                                matchedTemplates.push_back(mt);
                            }
                        }
                    }
                    if (!matchedTemplates.empty()) {
                        rd(s, entry, locPtr);
                        rd(s, entry + EntryUuid, target);
                        const std::string loc = cstr(s, locPtr);
                        for (const auto& mt : matchedTemplates) {
                            ++holders;
                            out << head << "holder: template territory " << hex(mt.addr) << " UUID "
                                << arenaplan::hexUuid(mt.uuid) << " kind " << typeName(mt.ctype) << " ("
                                << unsigned(mt.ctype) << ") resource " << hex(mt.res) << " is object " << mt.idx
                                << " of collection " << hex(obj) << " (" << templateCount
                                << " territory template(s) in file) Location \"" << loc << "\" UUID "
                                << arenaplan::hexUuid(target) << "\n";
                            out << head << "table-row kind=" << typeName(mt.ctype) << " type=" << unsigned(mt.ctype)
                                << " location=\"" << loc << "\" objects_uuid=" << arenaplan::hexUuid(target)
                                << " territory_uuid=" << arenaplan::hexUuid(mt.uuid) << " body_location=\""
                                << mt.body.location << "\" body_uuid=" << arenaplan::hexUuid(mt.body.target)
                                << " templates=" << templateCount << "\n";
                        }
                    }
                }
            }
            out << head << "streaming map: " << size << " buckets, " << entries << " entries, " << collections
                << " loaded collections read, " << holders << " holder(s) found\n";
        }
    }

    log(out.str());
    return true;
}
} // namespace mod::arenakinds
