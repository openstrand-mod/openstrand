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
// The real ceilings (no artificial limits; pools grow on demand): one placement asks for at most CountMax, the most any
// spawner takes in one line (multiboss::MaxFights 64 keyed far fights; humanload::PoolCeiling 64, ids below 0x2000 per
// class; humanload::MaxAt 64). `limit` is the kind's own ceiling alive at once.
constexpr uint32_t CountMax=64;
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
        {"whale",Family::Boss,Loader::Stream,64,Roam|Toward,80,true,"","2026-11-24: 3 whales","a whale (cannot hold: it always closes on the porter; the game's placement does not hold it; anchoring needs its 112 porter-position reads)"},
        {"octopus",Family::Boss,Loader::Stream,64,Roam,40,true,"","","an octopus catcher (its arena file read live; roams its territory, radius 260 m)"},
        {"quad",Family::Boss,Loader::Stream,64,Roam,20,true,"","","a quad catcher (its arena file read live; roams its territory, radius 140 m)"},
        {"ghost",Family::Boss,Loader::Resident,1,Roam,20,true,
            "crashed live (sk3, 2026-11-24): its fight on the mod's territory copy ran, then a job thread sampled an empty curve (0x32d5440 from 0x32d50e0: no keys) about 30 s later; the copy is the whole territory (0x200 bytes, the class size); which ghost data is empty is not known",
            "","a ghost catcher (lab only: bossplace ghost, ghostkeep)"},
        {"gazer",Family::Bt,Loader::Resident,256,Roam,6,false,"","","a gazer BT (the unit is in every area file, pool 256)"},
        {"jellyfish",Family::Bt,Loader::Resident,400,Roam,6,false,"","","a catcher jellyfish BT (in every area file, pool 400)"},
        {"btarea",Family::Bt,Loader::Resident,64,Roam,60,false,"","","a BT area: timefall at the point (spread is its radius, 10 to 500 m), count gazers on a ring in it"},
        {"hands",Family::Bt,Loader::Resident,0,Roam,6,false,"not verified: no call that makes a hunter crowd at a point is known (the hunter manager *(image+0x7becbd0) read in ds.exe); whether a btarea with gazers brings the game's own hunters when they see the porter is a live question","","the hands (hunters)"},
        {"mule",Family::Mule,Loader::Stream,64,Roam,6,false,"","","MULEs at the point, no camp"},
        {"demens",Family::Mule,Loader::Stream,64,Roam,6,false,"","","Demens at the point, no camp"},
        {"mule_friendly",Family::Mule,Loader::Resident,64,Roam,6,false,"","",
            "friendly MULEs (muleat: a private unit cloned from area02's own friendly MULE unit while the region is loaded)"},
        {"soldier",Family::Human,Loader::Stream,64,Roam,6,false,"","2026-11-24: humanload soldier, warriorat","Cliff's WW1 soldiers"},
        {"soldier_ww2",Family::Human,Loader::Stream,64,Roam,6,false,"","","Cliff's WW2 soldiers (the WW2 area file, the warriors_ww2 unit)"},
        {"soldier_vn",Family::Human,Loader::Stream,64,Roam,6,false,"","","Cliff's Vietnam soldiers (the Vietnam area file, the warriors_vw unit)"},
        {"soldier_afg",Family::Human,Loader::Stream,64,Roam,6,false,"","","the warriors_afg soldiers (their unit in the WW2 area file)"},
        {"higgs",Family::Human,Loader::Stream,64,Roam,6,true,"","","Higgs (stand-in weapons where his own are not loaded)"},
        {"cliff",Family::Human,Loader::Stream,64,Roam,6,true,"","2026-11-24: humanload cliff, cliffat","Cliff (WW1: the WW1 area file, his locator from it)"},
        {"cliff_ww2",Family::Human,Loader::Stream,64,Roam,6,true,"","","Cliff (WW2: the WW2 area file; refused at the load when no locator of his is in it)"},
        {"cliff_vn",Family::Human,Loader::Stream,64,Roam,6,true,"","","Cliff (Vietnam: the Vietnam area file; refused at the load when no locator of his is in it)"},
        {"gun_ww1",Family::Human,Loader::Stream,64,Roam,6,false,"","","WW1 fixed guns (the WW1 area file)"},
        {"gun_demens",Family::Human,Loader::Resident,48,Roam,6,false,"","","the Demens' fixed guns (the open world's own unit, pool 48)"},
        {"gun_rubber",Family::Human,Loader::Resident,48,Roam,6,false,"","","rubber-bullet fixed guns (the open world's own unit, pool 48)"},
        {"launcher",Family::Human,Loader::Stream,64,Roam,6,false,"","","WW1 shell launchers (the unit the battle runs)"},
        {"launcher_b",Family::Human,Loader::Stream,64,Roam,6,false,"","","WW1 shell launchers (the area file's second launcher unit, with the launcher acting and barrage scenes)"},
        {"plane_ww1",Family::Human,Loader::Stream,64,Roam,6,false,"","","WW1 airplanes and bombers (the plane and bomber scenes)"},
        {"tank",Family::Human,Loader::Stream,64,Roam,6,false,"","","the WW1 tank (the airplane actor class of the tank acting scene)"},
        {"plane_ww2",Family::Human,Loader::Stream,64,Roam,6,false,"","","WW2 fighters (the fighter setting scene)"},
        {"tank_ww2",Family::Human,Loader::Stream,64,Roam,6,false,"","","the WW2 tank (an airplane-class locator of the fighter setting naming a tank entity)"},
        {"plane_vn",Family::Human,Loader::Stream,64,Roam,6,false,"","","Vietnam helicopters and napalm bombers (the helicopter effect and napalm bomb scenes)"},
        {"launcher_ww2",Family::Human,Loader::Stream,64,Roam,6,false,"not verified: the WW2 area file holds three launcher units and lists no launcher scene (humanload launcher_ww2 lists them)","","WW2 shell launchers"},
        {"launcher_vn",Family::Human,Loader::Stream,64,Roam,6,false,"","","Vietnam mortars (the zone 1 mortar scenes)"},
        {"gun_ww2",Family::Human,Loader::Stream,64,Roam,6,false,"not verified: the WW2 area file holds no fixed gun unit and its scene list no gun scene","","WW2 fixed guns"},
        {"gun_vn",Family::Human,Loader::Stream,64,Roam,6,false,"","","Vietnam fixed guns (the north, south, east, west and zone 2 gun scenes)"},
    };
    n=sizeof k/sizeof k[0];return k;
}
inline size_t count(){size_t n=0;table(n);return n;}
inline const Kind* at(size_t i){size_t n=0;const Kind* k=table(n);return i<n?&k[i]:nullptr;}
inline const Kind* find(const std::string& name){size_t n=0;const Kind* k=table(n);for(size_t i=0;i<n;++i)if(name==k[i].name)return &k[i];return nullptr;}
inline size_t indexOf(const std::string& name){size_t n=0;const Kind* k=table(n);for(size_t i=0;i<n;++i)if(name==k[i].name)return i;return n;}
inline bool ready(const Kind& k){
#ifdef MUTANT_SPAWNREG_REFUSED_RUNS
    (void)k;return true;   // the mutant: a refused kind runs
#else
    return !*k.refused;
#endif
}
inline const char* behaviourName(Behaviour b){static const char* const n[]={"hold","roam","toward"};return n[size_t(b)];}
inline bool behaviourNamed(const std::string& t,Behaviour& b){for(uint8_t i=0;i<3;++i)if(t==behaviourName(Behaviour(i))){b=Behaviour(i);return true;}return false;}
inline bool allows(const Kind& k,Behaviour b){return (k.behaviours&(1u<<unsigned(b)))!=0;}
inline const char* familyName(Family f){static const char* const n[]={"boss","human","mule","bt"};return n[size_t(f)];}
inline const char* loaderName(Loader l){return l==Loader::Stream?"streamed on demand":"resident";}
}
