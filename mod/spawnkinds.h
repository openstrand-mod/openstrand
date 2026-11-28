#pragma once
// The kinds of the spawn registry (spawnreg.h), as data: every boss and enemy the mod can place at will, which spawner
// runs it, how its unit gets into the world, what a placement may ask of it, and whether it runs in this build (ready)
// or is refused, with the reason. Header-only and pure: the job format (jobs.cpp, shared with the server and the
// launcher), Strandbox (jobeditor.cpp) and the registry read the same table. spawnreg_test checks that each refusal
// agrees with the spawner's own table (arenakinds.h refusal, humanload.h unknownWhy) so a row filled there is filled here.
// See docs/reference/features/spawn-registry.md.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
namespace mod::spawnkinds {
// Which spawner runs a kind:
//   Boss  bossapi.h: the arena's objects streamed by Location (arenaload KIND template pool N), keyed far fights.
//   Human humanload.h: the unit's file streamed by Location (pool N), then warriorat / higgsat / humanat.
//   Mule  muleat.h: the MULE or Demens unit streamed by Location, owned actors at the point.
//   Bt    btareas.h: the gazer and jellyfish units are in every area file (resident); btarea is the game's rain influence.
enum class Family : uint8_t { Boss, Human, Mule, Bt };
enum class Loader : uint8_t { Stream, Resident };   // streamed on demand / already resident in the open world
enum class Behaviour : uint8_t { Hold=0, Roam=1, Toward=2 };
constexpr uint8_t Hold=1,Roam=2,Toward=4,AnyBehaviour=Hold|Roam|Toward;
// The real ceilings (no artificial limits; pools grow on demand): one placement asks for at most CountMax, the game's id
// range of one unit class (0x2000: humanload::PoolCeiling and MaxAt, warriorat's spawners::MaxWarriors). `limit` is the
// kind's own ceiling alive at once: a boss its keyed far fights (multiboss::MaxFights 64), a human kind the id range, a
// resident unit its own pool.
constexpr uint32_t CountMax=0x2000,IdRange=0x2000;
constexpr double SpreadMax=500;   // metres: a group's ring radius, or a BT area's radius
struct Kind {
    const char* name;Family family;Loader loader;
    uint32_t limit;            // alive at once (the spawner's real ceiling)
    uint8_t behaviours;        // Hold | Roam | Toward allowed
    double spread;             // the default ring radius (m); btarea: the area's radius
    bool boss;                 // a boss (the jobs' boss tier; never copied into a convoy member's game)
    const char* refused;       // "" when it runs in this build, else why not
    const char* live;          // the live evidence ("" none yet)
    const char* what;          // one line for the editor and `spawned`
};
inline const Kind* table(size_t& n){
    static const Kind k[]={
        {"titan",Family::Boss,Loader::Stream,64,AnyBehaviour,30,true,"","2026-11-24: 6 titans holding","a titan (its arena's objects streamed where the porter is)"},
        // Hold is live (2026-11-25, docs/VERIFICATION.md "Titans and whales at will"): the whale's own OverridePosition anchors it at
        // its point and the whale mover is clamped to 80 m of the anchor. The `what` text below still says "not run live yet"; it is a value.
        {"whale",Family::Boss,Loader::Stream,64,AnyBehaviour,80,true,"","2026-11-24: 3 whales","a whale (hold: anchored at its point by its own OverridePosition, not run live yet)"},
        {"octopus",Family::Boss,Loader::Stream,64,Roam|Hold,40,true,"","","an octopus catcher (its arena file read live; roams its territory, radius 260 m)"},
        {"quad",Family::Boss,Loader::Stream,64,Roam|Hold,20,true,"","","a quad catcher (its arena file read live; roams its territory, radius 140 m)"},
        {"ghost",Family::Boss,Loader::Resident,1,Roam|Hold,20,true,"",
            "2026-11-25: gt4 (godmode off): the grab, lifted, released, cleared",
            "a ghost catcher: its encounter is the grab; it ends (cleared) once the porter is free; with godmode on the grab ends at once"},
        {"gazer",Family::Bt,Loader::Resident,256,Roam,6,false,"","","a gazer BT (the unit is in every area file, pool 256)"},
        {"jellyfish",Family::Bt,Loader::Resident,400,Roam,6,false,"","","a catcher jellyfish BT (in every area file, pool 400)"},
        {"btarea",Family::Bt,Loader::Resident,64,Roam,60,false,"","","a BT area: timefall at the point (spread is its radius, 10 to 500 m), count gazers on a ring in it"},
        {"hands",Family::Bt,Loader::Resident,1,Roam,60,false,
            "","2026-11-25: huntnear (hn1): a hunting gazer brought to the porter, the game's hands came, caught, freed",
            "the game's hands at the point: place it inside a BT area (the nearest gazer already hunting there is brought to it; waits up to 60 s for one)"},
        {"mule",Family::Mule,Loader::Stream,8192,Roam|Hold,6,false,"","","MULEs at the point, no camp"},
        {"demens",Family::Mule,Loader::Stream,8192,Roam|Hold,6,false,"","","Demens at the point, no camp"},
        {"mule_friendly",Family::Mule,Loader::Resident,8192,Roam|Hold,6,false,"","",
            "friendly MULEs (muleat: a private unit cloned from area02's own friendly MULE unit while the region is loaded)"},
        {"soldier",Family::Human,Loader::Stream,IdRange,Roam|Hold,6,false,"","2026-11-24: humanload soldier, warriorat","Cliff's WW1 soldiers"},
        {"soldier_ww2",Family::Human,Loader::Stream,IdRange,Roam|Hold,6,false,"","","Cliff's WW2 soldiers (the WW2 area file, the warriors_ww2 unit)"},
        {"soldier_vn",Family::Human,Loader::Stream,IdRange,Roam|Hold,6,false,"","","Cliff's Vietnam soldiers (the Vietnam area file, the warriors_vw unit)"},
        {"soldier_afg",Family::Human,Loader::Stream,IdRange,Roam|Hold,6,false,"","","the warriors_afg soldiers (their unit in the WW2 area file)"},
        // Several Higgs (research/multi-higgs.md, built 2026-11-26, not run live): one private 1-actor unit per Higgs (a
        // DSHiggsGameActorUnitResource clone: MaxInstanceCount 1, IsDefaultUnit 0, its own UUIDs and body StreamingRef)
        // and a setup+0 of his own, checked absent from the game's locator set (S+0x38, S+0x68) before the insertion; one
        // unit of pool N is unsafe (0x2ff01a0 makes a fresh body only for actors[0]). Ceiling 64: each Higgs body takes 3
        // of the 288 weapon slots (DSHiggsWeaponComponent vtable 0x3e2bb08, vt[+0x58] 0x1921ef0 returns 3), so at most 88
        // with nothing else armed (24 kept for the game); each is one more unit in the actor manager's list, which the mod
        // reads up to 256 units; 64 is the boss tier's ceiling. More than one at once is lab-only (spawnreg.cpp) until a
        // live run proves it.
        // Higgs roams only: `hold` is refused (live 2026-11-26: with a 4-8 m battle ring he still walked 28-30 m to the porter; his
        // approach is his own AI, not a destination the mod forces as for soldiers and MULEs, and no hold for him is built).
        {"higgs",Family::Human,Loader::Stream,64,Roam,6,true,"","","Higgs (one private unit per Higgs, >1 lab-only until verified live; roams, hold is not built for him; stand-in weapons where his own are not loaded)"},
        {"cliff",Family::Human,Loader::Stream,IdRange,Roam,6,true,"","2026-11-24: humanload cliff, cliffat","Cliff (WW1: the WW1 area file, his locator from it)"},
        {"cliff_ww2",Family::Human,Loader::Stream,IdRange,Roam,6,true,"","","Cliff (WW2: the WW2 area file; refused at the load when no locator of his is in it)"},
        {"cliff_vn",Family::Human,Loader::Stream,IdRange,Roam,6,true,"","","Cliff (Vietnam: the Vietnam area file; refused at the load when no locator of his is in it)"},
        {"gun_ww1",Family::Human,Loader::Stream,IdRange,Roam,6,false,"","","WW1 fixed guns (the WW1 area file)"},
        {"gun_demens",Family::Human,Loader::Resident,48,Roam,6,false,"","","the Demens' fixed guns (the open world's own unit, pool 48)"},
        {"gun_rubber",Family::Human,Loader::Resident,48,Roam,6,false,"","","rubber-bullet fixed guns (the open world's own unit, pool 48)"},
        {"launcher",Family::Human,Loader::Stream,IdRange,Roam,6,false,"","","WW1 shell launchers (the unit the battle runs)"},
        {"launcher_b",Family::Human,Loader::Stream,IdRange,Roam,6,false,"","","WW1 shell launchers (the area file's second launcher unit, with the launcher acting and barrage scenes)"},
        {"plane_ww1",Family::Human,Loader::Stream,IdRange,Roam,6,false,"","","WW1 airplanes and bombers (the plane and bomber scenes)"},
        {"tank",Family::Human,Loader::Stream,IdRange,Roam,6,false,"","","the WW1 tank (the airplane actor class of the tank acting scene)"},
        {"plane_ww2",Family::Human,Loader::Stream,IdRange,Roam,6,false,"","","WW2 fighters (the fighter setting scene)"},
        {"plane_vn",Family::Human,Loader::Stream,IdRange,Roam,6,false,"","","Vietnam helicopters and napalm bombers (the helicopter effect and napalm bomb scenes)"},
        {"launcher_ww2",Family::Human,Loader::Stream,IdRange,Roam,6,false,"","","WW2 shell launchers (the battle's unit and the area file's own locator templates)"},
        {"launcher_vn",Family::Human,Loader::Stream,IdRange,Roam,6,false,"","","Vietnam mortars (the zone 1 mortar scenes)"},
    };
    n=sizeof k/sizeof k[0];return k;
}
inline size_t count(){size_t n=0;table(n);return n;}
inline const Kind* at(size_t i){size_t n=0;const Kind* k=table(n);return i<n?&k[i]:nullptr;}
inline const Kind* find(const std::string& name){size_t n=0;const Kind* k=table(n);for(size_t i=0;i<n;++i)if(name==k[i].name)return &k[i];return nullptr;}
inline size_t indexOf(const std::string& name){size_t n=0;const Kind* k=table(n);for(size_t i=0;i<n;++i)if(name==k[i].name)return i;return n;}
// Tests only: one kind refused at run time with a reason, so the refused path stays tested while every row runs.
struct TestRefusal {std::string name,why;};
inline TestRefusal& testRefusal(){static TestRefusal t;return t;}
// Why a kind does not run in this build ("" when it runs).
inline const char* refusal(const Kind& k){
    if(*k.refused)return k.refused;
    const auto& t=testRefusal();return !t.name.empty()&&t.name==k.name?t.why.c_str():"";
}
inline bool ready(const Kind& k){
#ifdef MUTANT_SPAWNREG_REFUSED_RUNS
    (void)k;return true;   // the mutant: a refused kind runs
#else
    return !*refusal(k);
#endif
}
inline const char* behaviourName(Behaviour b){static const char* const n[]={"hold","roam","toward"};return n[size_t(b)];}
inline bool behaviourNamed(const std::string& t,Behaviour& b){for(uint8_t i=0;i<3;++i)if(t==behaviourName(Behaviour(i))){b=Behaviour(i);return true;}return false;}
inline bool allows(const Kind& k,Behaviour b){return (k.behaviours&(1u<<unsigned(b)))!=0;}
inline const char* familyName(Family f){static const char* const n[]={"boss","human","mule","bt"};return n[size_t(f)];}
inline const char* loaderName(Loader l){return l==Loader::Stream?"streamed on demand":"resident";}
}
