#pragma once
// Lab diagnostics independent of BossBattle/replay gating. Build 13300582; game_offsets.md,
// "Boss state outside a replay". Unknown fields stay null; a health write is not proof of combat damage acceptance.
#include "codepins.h"
#include "discovery.h"
#include "multiboss.h"
#include <array>
#include <functional>
#include <optional>
#include <string>
#include <vector>
namespace mod::census { class Census; }
namespace mod::bossstate {
// The pins of the boss functions that identify the build (the Xbox build's own first bytes included), checked before a lab hit.
const codepins::Table& pinTable();
constexpr uint32_t NoActor=game::GameActor::NoActor;   // also read by the runtime
struct Command { bool hit=false; unsigned damage=0; };
std::optional<Command> parse(const std::string&,const std::string& stamp);
struct Gate { bool lab=false,thread=false,loaded=false,inWorld=false,event=false,riding=false; };
std::string refusal(const Gate&,bool hit);
struct Life { float current=0,full=0; };
struct Action { uint32_t id=0; uint64_t result=0; std::optional<float> timer; };
struct Actor {
    uint64_t address=0,unit=0,entity=0,component=0,state=0,lifeAddress=0;
    uint32_t id=NoActor; unsigned kind=255;
    std::optional<uint32_t> lod;
    std::optional<uint64_t> realizationFlags;
    std::optional<std::array<double,3>> position; // actor+0x28, native x,y,z-up; never a territory centre
    std::optional<Life> life;
    std::optional<uint32_t> phaseFlags;
    std::vector<std::optional<Life>> parts;
    std::vector<Action> actions;
    std::vector<uint64_t> componentVtables;
    bool componentsKnown=false;
    std::optional<multiboss::TitanMind> mind;     // a titan's controller (multiboss.h): the place it follows, flags, distances
};
struct Record { uint64_t address=0,entity=0,territory=0;uint32_t id=NoActor;unsigned kind=255;bool active=false;std::optional<float> percent; };
struct Porter {
    uint64_t entity=0;std::optional<uint32_t> id;
    std::optional<uint64_t> destructibility; // nullopt unreadable; 0 absent, legitimate on the porter
    std::optional<float> damage,extraLife,destructibilityFull;
    std::optional<Life> blood;
};
struct Snapshot { bool actorsKnown=false,recordsKnown=false;std::vector<Actor> actors;std::vector<Record> records;Porter porter; };
Snapshot read(const discovery::Sampler&,uint64_t porter);
Snapshot read(const census::Census&,uint64_t porter);   // the catcher units from a census read already (census.h)
std::string json(const Snapshot&);
// Same lowering writer as storybosshit: N percentage points, never zero/healing. The owning far-fight receipt,
// its world, active record, actor identity, health chain and prologues must all still agree at the point of use.
struct Owned { uint32_t id=NoActor;uint64_t territory=0,porter=0,manager=0;bool farFight=false; };
using Hurt=std::function<void(const Actor&,float percent)>;
struct Hit { bool changed=false;std::string detail; };
Hit hit(const discovery::Sampler&,uint64_t porter,const Gate&,const Owned&,unsigned damage,const Hurt&);
}
