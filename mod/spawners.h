#pragma once
// Open-world spawners, lab commands only (puppet.cargo; research/open-world-spawners.md, game_offsets.md "Open-world
// spawners"). UNVERIFIED live: every call below was read in the pinned executable and none has run in a game yet.
//
//   catcherat X Y Z [type]       a BT catcher fight at a point, with the game's own fight request 0x29fafb0(C, &at,
//                                type, 0, source 1), the call catcher command 0 makes at the porter. Guards first, in
//                                the game's order: a fight already runs (0x2a15050), the point is in a cleared sphere
//                                (0x2a158e0). Refused outside every territory whose catcher unit is loaded.
//   catcherat X Y Z T K          keyed (K 1..MaxTrapKey, T required): one fight of several (research/multiple-bosses.md).
//                                Instead of the running-fight guard, the census's rules for one more fight
//                                (multiboss::refusal: at most Command::fights active (4 effect slots), no ended record
//                                waiting for removal, C+0xc0's fight on a listed or kept territory, no whale without its
//                                entity, a free actor of the type); the new id must have a record of its own. The fight is
//                                kept under K (Made::fights) for catcherat_end 2|7 ID.
//   catcherat_move X Y Z [type]  the same outside a territory: a loaded territory's centre is moved to the point for the
//                                call and put back right after it (variant A of the research), whatever the call returned.
//                                The game's own territory check (0x2a15c00) must pass at the point: catcher spawn points
//                                (BT-area world data) within the territory's point range. Refused otherwise (live st2:
//                                350 m outside the BT area by 668,252 the game picked nothing).
//   catcherat_end 2|102 ID       one fight by its catcher's id: the end message 0x2a6cf20(C, ID, &0x3dc0213f, 0, 0) that
//                                command 1 sends to every fight (id -1), sent to that one only; ID must be a fight the
//                                spawner lines made here with an active record (never 0, the newest, or -1, all).
//   catcherat_end 7|107 ID       the release route below for that one fight id.
//   catcherat_end 1|4|0|101|104  the catcher command 1 (send it back: cleared sphere) or 4 (force off, untested); 0
//                                reads only. Logs the fight records and cleared spheres before and after. The command is
//                                sent only while an active fight record carries the catcher the last catcherat or
//                                catcherfar made (record +0x20, the catcher's actor id: inferred, not read live), so it
//                                never ends a fight the game started. 101 / 104: the same, then for KeepClearMs every
//                                cleared sphere that was not there before is taken out of the list again while the porter
//                                stays in the world (a trap must not leave one in the save; live st1: command 1 wrote one
//                                at the territory's centre a few seconds after the call); a load, a Game Over or another
//                                world ends that at once (KeepClear). Commands 1 and 4 end EVERY fight (command 1 sends
//                                0x2a6cf20 with id -1, command 4 messages the manager): refused while more than one
//                                fight record is active (catcherat_end 2 ID ends one).
//                                7 / 107: for a boss that does not answer command 1 (a titan or whale recreated away
//                                from its arena): the fight's catcher actor is released through 0x22fbd10, whose own
//                                cleanup (0x29ff390 -> 0x2a6ad30) marks its fight record ended. Only the catcher the
//                                last catcherat / catcherfar made (also after a command 1 or 4 was sent to it), only
//                                while its record is active and its id resolves; verified after (id gone, record
//                                inactive), else the fight is kept. No cleared sphere comes from this end.
//   mulereinforce N [X Y Z [K]]  N new MULEs from the game's reinforcement request 0x2b2dce0 on the nearest loaded
//                                patrol path, no camp, with a valid id list (the game writes to it unchecked); then,
//                                with X Y Z, each moved there with the MULE actor's own teleport. K: the job trap's key
//                                (1..MaxTrapKey; 0 or none: the lab's own), under which the ids are kept.
//   mulerelease [0|1 [K]]        the MULEs made here under key K (0 or none: the lab's own): 0 releases each (0x22fbd10)
//                                and removes it from the reinforcement lists and the id->route map as the game's expiry
//                                does; 1 lets the game's expiry do it (their lifetime set to a tick). A new world (a
//                                load) forgets every id: they name other actors there.
//   humaninv                     read only: one line per loaded Higgs, Cliff or warrior unit resource, per actor of their
//                                pools (looked up with the game's 0x22fa980: an id holds the actor's kind, not the
//                                unit's place in the manager's array) and per mission gate (20615, 25320, replay fact,
//                                mission scenes). Also in the private room; needs a loaded world.
//   warriorat N X Y Z [0xR]      N of Cliff's battle warriors: the reinforcement request with the loaded Warriors_Battle
//                                unit resource R (none given: the only one loaded) as its argument 6, its config and
//                                variation with it; refused before the call when the resource, its unit, body data,
//                                pool room or a patrol path is missing, or when one of the config's weapon ids has
//                                no weapon parameter (the body's weapon component would fault on it). Each new
//                                actor's own weapon id list is checked the same way before it is moved (set to the
//                                ids recorded at the keep when a kept config's read differently now); an actor that
//                                fails is released at once, or held without a LOD when the release fails.
//                                A weapon id counts only with a complete parameter (its magazines, their
//                                projectiles and attacks, its parts). weapon=0xNN as the last word: every slot
//                                of each new actor's list is set to that id instead (a weapon the world's table
//                                holds, warriorkept prints them), after the same check.
//   warriorrelease               the warriors warriorat made (a ledger of its own, not mulerelease's): each released
//                                and taken off the reinforcement lists and the route map; a load forgets them.
//   warriorkeep [0xR]            lab, inside the Cliff replay: one engine reference on the Warriors_Battle unit resource,
//                                its config (+0x60), unit config (+0x68), low-LOD data (+0x70) and variation (+0x80)
//                                when set, the body data its stream names now and that data's two resources
//                                (+0x38 entity resource, +0x40), and one level down what the low-LOD data and
//                                the entity resource name. Refused when the resource, its unit, config or
//                                loaded body data is missing; a failed reference gives the new ones back.
//                                Also held: the weapon parameter of each of the config's weapon ids and of id 0,
//                                what it references, what its entity resources reference, and its magazines'
//                                projectile parameters. weapon=0xNN: a fallback id warriorat uses when the
//                                unit's own weapon has no complete parameter in the world.
//   warriorkept                  read only: the kept resource still the same object, every held object the same with
//                                its reference count, each reference of the resource recorded at the keep (as kept,
//                                null with its object held = restorable, or another object), the unit (pool, live)
//                                and the body stream now; then what a body's realization needs (the config's
//                                weapon ids now and at the keep, the weapon parameters) and what of it is missing.
//   warriorrestore               settled open world only (after the replay ended): each recorded reference of the
//                                resource that the replay's unload cleared (+0x60, +0x68, +0x70, +0x80) is set to its
//                                held object again with a reference; a body stream without a link is linked again
//                                from the held body data (streaming manager vt[+0x18]); then the kept resource is
//                                handed to the actor manager's loaded-objects handler 0x22facd0 in a collection of
//                                its own, which makes its unit and asks for its body stream again. Refused when a
//                                reference names another object or a cleared one's object is no longer held. Then
//                                warriorat works once warriorkept shows the body loaded. Before the unit: each
//                                held weapon or projectile parameter the weapon system's table lacks is registered
//                                with the game's own loaded-objects handler (0x29281f0), when it is complete. A
//                                soldier's weapon component reads the weapon entity untested, so a weapon
//                                parameter is registered only with a loaded entity resource: the restore asks
//                                for it again through a stream of its own and a second warriorrestore, once
//                                warriorkept shows `stream loaded`, sets the loaded object and registers. Until
//                                then warriorat uses weapon=0xNN, the keep's fallback or the first usable of the
//                                world weapons 0x3b, 0x4f, 0x3f, or refuses.
//   warriordrop                  gives everything back: refused while warriorat's warriors are owned or the restored
//                                unit has a live actor; a unit warriorrestore made is taken away first (0x22fb000),
//                                then the references warriorrestore set are nulled again and given back. The
//                                weapon parameters it registered are unregistered first (0x292b820), no others.
//   higgskeep / higgskept / higgsrestore [entity] / higgsat / higgsdrop
//                                the same weapon handling for Higgs, whose weapon component asks for the ids
//                                0x3c, 0x4e and 0 itself: held at the keep, registered at the restore, checked
//                                before and after higgsat's insertion, unregistered at the drop. His component
//                                works without a weapon entity (live 2026-11-24): the entity resources stay null
//                                unless the word entity is given (the held objects set back; lab).
//                                higgsat makes one Higgs per free actor of the unit's pool (several with humanload higgs
//                                pool N); higgsrelease releases every one it made. humanload (humanload.h) hands a unit it
//                                streamed by Location to higgsat / warriorat as a streamed keep (KeptWarrior::streamed):
//                                restore and drop refuse it, humanunload gives it back.
//   warriorbody                  the owned warriors' realization: LOD, body and stream of each; one still at LOD 0
//                                with no body while the stream is loaded gets the unit update's own promotion
//                                (0x22f6e90, as 0x2ae2218 calls it), logged before and after. It prints what the
//                                realization needs and never promotes an actor whose weapon ids have no parameter:
//                                that one is held without a LOD (+0x1086) for warriorrelease.
//   catcherkeep [type]           keeps the nearest loaded territory of the type (8: any) to the porter and its catcher unit
//                                resource alive: one engine reference on each (+0x18, as 0x19f5e50 counts), so they outlive
//                                their file (a BT area left behind, a replay arena ended). At most MaxKept. In a BT area for
//                                an octopus/quad, in a replay arena for the titan (3) or whale (2).
//   catcherkept                  reads the kept ones: still the same objects (vtable, UUID, reference count), listed by the
//                                catcher manager, their unit loaded. Read only.
//   catcherfar X Y Z [type [S]]  a catcher fight at any point with a kept territory (of the type; 8: any kept): listed again
//                                the game's way when its file is gone (the catcher manager's own loaded-objects handler
//                                0x2a1cc50 on a collection holding it, which also makes its catcher unit with 0x22facd0),
//                                moved to the point, and for the territory check and the request a catcher spawn point at
//                                the point (a group with the key 0x2e8bd95a added to the spawn-point lists for the call
//                                only). It stays moved and listed for the fight, until catcherfar_drop. A territory whose
//                                scene record (T+0x1e0) is null (its BT area gone; the game's pick reads it: live sf1 crash)
//                                is refused and unlisted at once, unless S is 1: then a mod-owned stand-in record (the
//                                point, the territory's radius) is set there while it is listed, null again at the drop.
//                                A whale or titan territory there is refused unless S is 2 (live sf4: the fight began,
//                                then the game crashed in their own components, whose data went with the arena's file).
//   catcherfar ... path=MODE     (any place after the verb) a titan's fight: keep the titan path where it is, move it
//                                with the territory (the default), or lay it from the point towards the porter (toward;
//                                the job driver's choice, spawners::JobPath). See "The titan path" below. hold: the titan
//                                path stays where it is and this titan gets its own path, a small ring around its point,
//                                so it stays there (several titans each at their own point). See "path=hold" below.
//   catcherfar X Y Z T S K       keyed: one far fight of several, under K (FarState::keyed), with the census's rules as for
//                                catcherat ... K. A territory another keyed far fight borrows is shared, never moved again
//                                (the research's rule 7): the point must lie within the territory's radius of its moved
//                                centre, a spawn point is added there for the call, nothing is listed or put back for
//                                it. One stand-in scene record at a time (S 1 refused while another far fight has it).
//   catcherfar_drop [0|1] K      keyed: K's territory back (as below) once no active record names it, no other keyed fight
//                                shares it, and C+0xc0 does not name its parameter (multiboss::firstData); a shared one is
//                                only forgotten. 1 also gives every kept reference back, refused while any far fight stays.
//   catcherfar_drop [0|1]        after the fight (catcherat_end 1 or 101, then no active record): the territory back to its
//                                own centre and, when catcherfar listed it and the catcher manager still lists it,
//                                unlisted the game's way (0x2a270c0, which also takes its catcher unit away); 1 also gives
//                                the kept references back, refused while arenarestore has a territory listed (arenadrop
//                                first: the reference is all that keeps a listed territory alive).
//   scenefact M 0|1|2            the activation fact (M+0x30, a BooleanFact) of the mission scene resource M (a
//                                DSMissionSceneResource; kit bossdata_read.py --missions lists them): 2 reads it, 0/1 set it
//                                with the game's FactDatabase SetBooleanFact in the current fact context, then read it back.
//                                Whether setting it loads the scene in the open world is the question it answers.
//   missioncheck ID [F]          read only: the game's own start check 0x33b0bc0(S, ID, F) (S = *(image+0x7c0aff8); the
//                                mod's `replay N` start 0x33b80a0 asks it with F 0 and does nothing when it says no), and
//                                each of its conditions logged apart, to name the one that refuses a Boss Battle replay in
//                                the open world (the start was refused there on 2026-11-20).
//   missionstart ID              one of the 17 Boss Battle replay ids (0x33cb020), started where the porter is, as the
//                                private room's replay node does in its state 0xfdc (0x2dd28d4): the record reset
//                                0x3348020(rec), then the start 0x33b80a0(S, ID, 0, 0). Refused unless the game's own
//                                check (0x33b0bc0) says yes; every field before and after logged. Not done: the node's
//                                own reset 0x2dcdf80 (it clears the room's replay node and stops three sound/event hashes
//                                with 0x1da9af0) and 0x2dd38d0(ID) (it tells the facility nearest the porter, through its
//                                graph at facility+0x300, that ID started); the game's end of it is the replay's own
//                                (Game Over, Return to Private Room): no missionstop yet.
//   catcherkeep_near             for the jobs runner: keeps the nearest loaded octopus or quad territory (its unit loaded)
//                                unless an intact octopus/quad one is kept already (then nothing): call it whenever the
//                                porter passes a BT area so a far boss trap (catcherfar) can be armed later.
//   arenakeep [1] / arenadrop    lab experiment: whale/titan require 1, which FIRST releases their live catcher actors
//                                via 0x22fbd10 while the arena is intact. Only after unit live 0, native ids gone and
//                                no catcher-slot/retained-data actor links are verified are scene/collection/body-data
//                                references taken. A refusal never authorizes ending the replay with a hold.
//                                arenadrop gives the arena references back; catcherkept reads the state.
//   arenarestore                 lab, settled open world only (after roomexit, or after a save load: roomload): a kept territory with its held arena scene listed again (scene record = the held
//                                scene, no stand-in), its unit made; arenadrop unlists it and gives everything back (a
//                                territory that is no longer the kept object is left alone: nothing written to it).
// warriorkeep, warriorkept, warriorrestore and warriorat in the world ran live (2026-11-23; the game faulted realizing that warrior, see the weapon ids below); the weapon id checks, warriordrop's undo and warriorbody: read in the executable and tested on fake memory.
// Job actions (docs/reference/features/jobs.md) route to these: boss_trap with boss catcher -> catcherat (catcherat_move when the
// place is in no loaded territory), its cleanup -> catcherat_end 1; spawn_mules / a MULE trap -> mulereinforce N X Y Z,
// cleanup -> mulerelease. As built (jobaction.h): a catcher boss trap -> catcherat only (the refusal is the trap's
// message), cleanup catcherat_end 101; mule_trap -> mulereinforce N X Y Z, cleanup mulerelease 0. A titan or whale
// boss_trap (bosstrap.h) -> arenaload BOSS template, arenaloaded, catcherkeep, catcherfar X Y Z T; its release
// catcherat_end 107, catcherfar_drop 0, giveBack(type), arenaunload, called as functions (not lines) by mod.cpp. Not
// wired into the jobs yet: a catcher boss_trap anywhere (any catcher type kept) -> catcherfar. Higgs has lab-only
// creation commands; Cliff has no open-world spawner.
#include "discovery.h"
#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include "bt_layout.h"
#include "census.h"
namespace mod::spawners {
using Vec3=std::array<double,3>;
using Log=std::function<void(const std::string&)>;
using Poke=std::function<void(uint64_t at,const void* from,size_t n)>;

// The command names, for the debug menu and the job runner.
constexpr const char* CatcherAt="catcherat";            // boss trap (catcher), inside a loaded BT territory
constexpr const char* CatcherAtMove="catcherat_move";   // boss trap (catcher), anywhere
constexpr const char* CatcherAtEnd="catcherat_end";     // boss trap cleanup
constexpr const char* MuleReinforce="mulereinforce";    // MULE trap
constexpr const char* MuleRelease="mulerelease";        // MULE trap cleanup
constexpr const char* CatcherKeep="catcherkeep";        // boss trap preparation: keep a territory (BT area / replay arena)
constexpr const char* GhostKeep="ghostkeep";            // a mod-owned type-4 territory copied from a kept octopus or quad one (ghostKeep below)
constexpr const char* CatcherKept="catcherkept";        // its state (read only)
constexpr const char* CatcherKeepNear="catcherkeep_near"; // jobs: keep the nearest loaded octopus/quad territory unless one is kept
constexpr const char* ArenaKeep="arenakeep";            // experiment: hold a kept territory's arena scene, its objects and body data
constexpr const char* ArenaDrop="arenadrop";            // gives those references back
constexpr const char* ArenaRestore="arenarestore";      // lists a kept territory again with its held arena scene as its record
constexpr const char* CatcherFar="catcherfar";          // boss trap anywhere, with a kept territory
constexpr const char* CatcherFarDrop="catcherfar_drop"; // its cleanup
constexpr const char* SceneFact="scenefact";            // a mission scene's activation fact: read or set (lab)
constexpr const char* MissionCheck="missioncheck";      // why the game would refuse to start a mission (read only)
// Human experiments use a separate ownership ledger; they never start group sharing.
constexpr const char* HumanInv="humaninv",*WarriorAt="warriorat",*WarriorRelease="warriorrelease";
constexpr const char* WarriorKeep="warriorkeep",*WarriorKept="warriorkept",*WarriorDrop="warriordrop",*WarriorRestore="warriorrestore",*WarriorBody="warriorbody";
constexpr const char* HiggsInv="higgsinv",*HiggsKeep="higgskeep",*HiggsKept="higgskept",*HiggsRestore="higgsrestore",*HiggsDrop="higgsdrop",*HiggsAt="higgsat",*HiggsRelease="higgsrelease";
constexpr uint64_t HiggsActorVtable=0x3e2b738,HiggsConfigType=0x4cac550,HiggsConfigVtable=0x3e2ba00;
constexpr uint64_t HiggsInsert=0x2dcff20,HiggsInit=0x2fc2610,HiggsPhase=0x2fe3320,GameRealloc=0x19d5770;
constexpr uint64_t MuleResourceType=0x4c0dc60,HiggsResourceType=0x4cac490,CliffResourceType=0x4cae690;
constexpr uint64_t HiggsResourceCtor=0x2faa840,HiggsResourceDtor=0x2646eb0;
constexpr uint64_t WarriorActorVtable=game::DSMuleGameActor::Vtable,HiggsUnitVtable=0x3e2b878,CliffUnitVtable=0x3e2a8b0;
constexpr const char* MissionStart="missionstart";      // start a Boss Battle replay mission where the porter is (lab)

// Build 13300582 (RVAs).
constexpr uint64_t CatcherManagerSlot=game::DSCatcherManager::Slot,ActorManagerSlot=game::GameActorManager::Slot;
constexpr uint64_t KindOf=0x19f4770,CatcherKind=0x4c00660;
constexpr uint64_t Reinforce=0x2b2dce0,ActorRelease=0x22fbd10,MapErase=0x1982ef0;
constexpr uint64_t RegistrySlot=0x578c120,RegistryQuery=0x1a8fab0,PatrolPathType=0x4c1aa30;
// The reinforcement lists: arrays of {i32 count, i32 capacity, data} (ids u32, identifier hashes u32, lifetimes f32,
// in step) and two maps keyed by id ({entries, i32 count at +8, i32 capacity at +0xc}; entry: u32 hash, u32 id, ...).
constexpr uint64_t ReinforceIds=0x7bf0fe0,ReinforceHashes=0x7bf0ff0,ReinforceLifetimes=0x7bf1050,ReinforceCamps=0x7bf1060,ReinforceRoutes=0x7bf1080;
constexpr uint64_t CampEntry=12,RouteEntry=24;
// The catcher manager C: territories (count +0x308, array +0x310), fight records (+0x88/+0x90, stride 0x110, active
// while +0xf0 is 0), cleared spheres (+0xa8/+0xb0: x, y, radius, seconds left), the territory the last request picked (+0x328).
// A territory's parameters: its own (T+0x88) or its resource's (+0x60); the range for catcher spawn points at +0x20.
constexpr uint64_t ParamRange=0x20;
// The actor manager M: units (+0x440/+0x448); a unit: first index +0x30, pool +0x40, actors +0x48, resource +0x80,
// reinforcements made +0x250; its resource: default unit byte +0x30, OriginalUUID +0x40, catcher type +0x58,
// ReinforceMaxCount +0x78 (negative: no limit). An actor: live byte +0x20, position +0x28 (3 f64).
constexpr uint64_t Units=game::GameActorManager::UnitCount,UnitArray=game::GameActorManager::Units,UnitFirst=game::GameActorUnit::FirstId,UnitPool=game::GameActorUnit::ActorCount,UnitActors=game::GameActorUnit::Actors,UnitResource=game::GameActorUnit::Resource,UnitReinforced=0x250;
constexpr uint64_t ResourceDefault=0x30,ResourceUuid=game::BtUnitResource::Original,ResourceCatcherType=game::BtUnitResource::CatcherType,ResourceReinforceMax=0x78,ActorLive=game::GameActor::Live,ActorPosition=game::GameActor::Place;
// A patrol path: nodes +0x80 (count) / +0x88 (array of node pointers); a node's position +0x20.
constexpr uint64_t PathNodes=0x80,PathNodeArray=0x88,NodePosition=0x20;
constexpr uint8_t AnyType=8;
constexpr uint32_t NoActor=game::GameActor::NoActor,MaxMules=8,MaxWarriors=8192,MaxUnits=census::MaxUnits,MaxPool=8192,MaxTerritories=512;
constexpr double MaxCoordinate=100000,RingMetres=2.5;
constexpr float ExpireSeconds=0.05f,TimerLow=5.f,TimerHigh=10.f;
constexpr uint32_t NoSphere=100;           // catcherat_end 100 + command: the cleared spheres the end adds are taken out
constexpr uint32_t EndOne=2;               // catcherat_end 2 / 102 ID: the end message to that one fight (0x2a6cf20 with its id)
constexpr uint32_t EndReason=0x3dc0213f;   // 0x2a6cf20(C, id, &reason, 0, 0): id 0 the newest, -1 all
// The Xbox build's own end message (docs/design/xbox.md): its 0x2a6cf20 is the all-fights case only, so a single fight gets the
// same MsgDsNotify (vtable image+0x3d603f0, built as above) from the engine's send 0x235c990(fight, &message, 1) under the
// manager's lock C+0xe8, the fight found as 0x2a08960 does it: C+0x88 records of 0x110 bytes at C+0x90, the id at +0x20, the
// fight at the record's first word minus 0x20.
constexpr uint64_t EndReasonAt=0x10,EndFirstAt=0x18,EndSecondAt=0x20;   // the end message: its vtable, the reason, two values
constexpr uint64_t EndNotifySend=0x235c990,EndNotifyVtable=0x3d603f0,FightLock=0xe8,FightCount=0x88,FightArray=0x90,FightStride=0x110,FightId=0x20,FightBack=0x20;
// The object collection's destructor as a function of its own (its vtable's slot, rdx the collection; 0x19064f0 is inside it on
// the pinned build, which the Xbox build has split differently).
constexpr uint64_t CollectionDtor=0x1906220,CollectionIndexAt=0x08,CollectionIndexBlock=0x10,CollectionCount=0x18,CollectionCapacity=0x1c,CollectionData=0x20;
constexpr uint32_t EndRelease=7;           // catcherat_end 7 / 107: the fight's catcher actor released (0x22fbd10), its record ended by the game
constexpr uint32_t CatcherUnitKind=7;      // an actor id is (unit kind << 13) | index; the catcher unit's kind (its vt[+0x38] 0x19be0d0)
constexpr uint64_t KeepClearMs=60000;      // how long after such an end new cleared spheres are taken out
const char* typeName(int type);    // 0 octopus, 1 quad, 2 whale, 3 titan, 4 ghost, 8 any

// ---- Commands ----
// catcherfar path=keep|move|toward|hold (a titan's fight; see "The titan path" below): keep leaves the titan path where
// it is, move moves it with the territory (the default of the lab line), toward lays it from the point towards the
// porter, hold leaves it where it is and gives this titan its own path at its point ("path=hold" below).
enum class PathMode:uint8_t {Keep,Move,Toward,Hold,Route,Follow};
const char* pathName(PathMode);
enum class Verb:uint8_t {CatcherAt,CatcherAtMove,CatcherAtEnd,MuleReinforce,MuleRelease,CatcherKeep,CatcherKept,CatcherFar,CatcherFarDrop,SceneFact,MissionCheck,MissionStart,CatcherKeepNear,ArenaKeep,ArenaDrop,ArenaRestore,HumanInv,WarriorAt,WarriorRelease,WarriorKeep,WarriorKept,WarriorDrop,WarriorRestore,WarriorBody,HiggsInv,HiggsKeep,HiggsKept,HiggsRestore,HiggsDrop,HiggsAt,HiggsRelease,GhostKeep};
struct Command {
    Verb verb=Verb::CatcherAt;
    Vec3 at{};bool hasAt=false;   // catcherat*, mulereinforce with X Y Z
    uint8_t type=AnyType;          // catcherat*
    uint32_t count=0;              // mulereinforce N
    uint32_t mode=0;               // catcherat_end 0|1|4|7|101|104|107, mulerelease 0|1, catcherfar_drop 0|1, catcherfar's S 0|1|2, scenefact 0|1|2
    uint64_t address=0;            // scenefact: the DSMissionSceneResource; missioncheck: the mission id
    uint32_t trap=0;               // mulereinforce / mulerelease K: the job trap's key (0: the lab's own); catcherat / catcherfar / catcherfar_drop K
    bool keyed=false;              // catcherat / catcherfar / catcherfar_drop with K: one fight of several
    uint32_t id=0x1fffff;          // catcherat_end 2|7|102|107 ID: the fight's catcher actor id (NoActor: none given)
    uint8_t fights=4;              // keyed requests: the most fights active with this one (multiboss::EffectSlots; lab lines multiboss cap; jobs 2)
    int weapon=-1;                 // warriorat / warriorkeep weapon=0xNN: a weapon id for every slot of a new warrior's list
    PathMode path=PathMode::Move;  // catcherfar path=keep|move|toward|hold|route|follow: what a titan's fight does with the titan path
    uint8_t routeMode=0;           // path=route: 0 loop, 1 pingpong, 2 once
    float yaw=0;                   // warriorat: which way they stand, degrees from +y to +x
    std::vector<Vec3> spots;       // warriorat: each warrior's point (as many as count), else a ring of RingMetres
    std::vector<Vec3> route;       // path=route: the drawn route's points (2..RouteNodesMax; the boss API's titanRoute, or path=route:X,Y,Z/X,Y,Z... on the lab line)
    float ring=0;                  // higgsat: his battle ring's radius (0: 12 m, 4 m on hold; the trap option kind.ring)
    float life=1;                  // higgsat: his phase lives scaled (the trap option life, %/100)
    uint64_t patrolPath=0;         // warriorat: mod-owned DSPatrolPath* (when set, creates directly on it without borrowing a world path)
};
constexpr uint32_t MaxTrapKey=0xffffff;
// The cleanup lines of a trap (catcherat_end, mulerelease): they run whenever the porter is in a loaded world, also while
// riding or in a game event, so a trap never stays behind because of when its stage ended.
bool cleanup(const Command&);
// The lab's own verbs, not in the player build (spawners_lab.cpp; a release build refuses them): the inventories, the
// mission scene facts and the mission check and start, keeping and restoring the warrior and Higgs resources.
bool labOnly(Verb);
// "VERB ARGS.. STAMP" as the lab command files carry it; nothing when the verb is not one of these or a value is out
// of range (N 1..MaxMules, type 0..4 or 8, catcherat_end 0|1|4, mulerelease 0|1, catcherfar_drop 0|1, coordinates finite and within
// MaxCoordinate). The values are refused here, before anything reads the game.
std::optional<Command> parse(const std::string& text,const std::string& stamp);

// When the commands may run: the lab's command files (puppet_probe), on the game thread, in the world, not in a game
// event, not riding a vehicle. Empty when they may. A cleanup line (cleanup()) needs only the first two and a loaded
// world (`loaded`: the porter readable, no load, Game Over or cutscene); the caller tries it again until it runs.
struct Gate { bool puppetProbe=false,gameThread=false,inWorld=false,inEvent=false,riding=false,loaded=false; };
std::string gate(const Gate&);
std::string gate(const Gate&,const Command&);

// ---- Reads (the sampler's guarded reads) ----
struct Unit { uint64_t address=0,vtable=0,resource=0;   // vtable: its RVA
    uint32_t index=0,first=0,pool=0,live=0; std::array<uint8_t,16> uuid{}; bool isDefault=false; int32_t reinforceMax=-1,reinforced=0; };
std::vector<Unit> readUnits(const discovery::Sampler&,mod::ImageBase base);
struct Territory { uint64_t address=0,resource=0,parameter=0; std::array<uint8_t,16> uuid{}; Vec3 centre{}; float radius=0,pointRange=0; int type=-1; bool unitLoaded=false; uint32_t unitFree=0; };
std::vector<Territory> readTerritories(const discovery::Sampler&,mod::ImageBase base,const std::vector<Unit>&);
// ids: the catcher identifier (+0x20, the catcher's actor id) of each active record.
struct Fight { uint64_t manager=0,picked=0; uint32_t records=0,active=0; std::vector<std::array<float,4>> cleared; std::vector<uint32_t> ids; };
Fight readFight(const discovery::Sampler&,mod::ImageBase base);
// Legacy diagnostic array-index shortcut. IDs encode kind, NOT manager-array index.
// Never use this for human/warrior operations; use native lookup and exact pool membership.
uint64_t actorOf(const discovery::Sampler&,mod::ImageBase base,uint32_t id);
std::string uuidText(const std::array<uint8_t,16>&);

// ---- Catcher fights ----
// The territory the game's pick would take for a fight at `at` (0x2a0b790, as far as the mod reads it): the nearest
// whose sphere holds the point, of the type asked (8: any), whose catcher unit is loaded with a free actor.
const Territory* containing(const std::vector<Territory>&,const Vec3& at,uint8_t type);
// The territory catcherat_move moves: the nearest to the point whose unit is loaded with a free actor, of the type
// asked (8: an octopus or a quad territory; whale and titan only by name).
const Territory* movable(const std::vector<Territory>&,const Vec3& at,uint8_t type);
struct CatcherApi {
    std::function<bool()> running;                          // 0x2a15050(C)
    std::function<bool(const Vec3&)> cleared;               // 0x2a158e0(C, &position)
    std::function<bool(uint64_t)> usable;                   // 0x2a15c00(C, territory): the pick's own check (spawn points, craters, streamed)
    std::function<uint32_t(const Vec3&,uint8_t)> request;   // 0x29fafb0(C, &transform (identity rotation), type, 0, 1)
    std::function<void(uint32_t)> mark;                     // what catcher command 0 does after its request
    std::function<void(uint8_t)> command;                   // 0x2a928c0(command)
    std::function<uint64_t(uint32_t)> find;                 // 0x22fa980(M, id): the actor an id names (may be unset)
    std::function<bool(uint32_t)> release;                  // 0x22fbd10(M, &id): a catcher made without its parameter resource
    std::function<void(uint32_t)> endOne;                   // 0x2a6cf20(C, id, &0x3dc0213f, 0, 0): the end message to one fight
    Poke poke;                                              // the territory centre, moved and put back
};
struct CatcherResult {
    std::string refused;              // empty when a fight started
    uint32_t id=game::GameActor::NoActor;
    uint64_t territory=0,picked=0;    // the territory chosen here / the one the game's request picked (C+0x328)
    bool moved=false,restored=false;
    Vec3 original{};                  // the moved territory's own centre
};
// A catcher's parameter resource P (DSCatcherParameterBaseResource; game_offsets.md "The boss actor's parameter
// resource"): the request's spawn step 0x2a01b00 and the actor's init 0x2a0db30 store it at actor+0xf0, uncounted, as
// the territory's OverraideParameterResource (T+0x88) or else the unit resource's ParameterResource (R+0x60). The catcher
// component hands actor+0xf0 to the titan's damage component, which reads it unchecked (0x29be0f0: the difficulty
// parameter P+0x38 + 8 * level; live re3: a recreated titan with both references null crashed the game there); the
// whale's strand-object controller reads the fight territory's P (0x2a07b10) and its P+0x28 unchecked.
constexpr uint64_t ActorParameter=0xf0,ParamStrandObject=0x28,ParamHunter=0x30,ParamDifficulty=0x38;
constexpr int ParamDifficulties=5;
// The P the game would store for a catcher of this territory (T+0x88, else R+0x60); 0 when both are null or unreadable.
uint64_t territoryParameter(const discovery::Sampler&,uint64_t territory,uint64_t resource);
// Empty when the game's own code can run a fight of the type on this territory's parameter: nothing asked of an
// octopus, quad or ghost; a titan (3) needs P; a whale (2) needs P and its strand-object parameter (P+0x28).
std::string parameterGap(const discovery::Sampler&,uint64_t territory,uint64_t resource,int type);
// catcherat and catcherat_move. Every step is logged. A titan or whale territory without its parameter is refused before
// the request; a titan made with a null actor+0xf0 all the same is released at once (api.release) and refused.
CatcherResult catcherAt(const discovery::Sampler&,mod::ImageBase base,const Command&,const CatcherApi&,const Log&);
// catcherat_end: the command (1, 4; 0 none) between two reads of the fight; `last` = the last catcherat's (or
// catcherfar's) fight, its point and the moved territory's own centre, for the distance of a new cleared sphere to each.
// The command goes only to that fight: refused when no active record carries its catcher, and (1, 4: they end every
// fight) while more than one record is active. True when it was sent. 2 / 102 ID: the end message to that one fight.
// 7 / 107 (EndRelease): no command; that fight's catcher actor is released and the end verified. True when verified.
// With an ID, `last` must be the fight of that id (the caller looks it up among the fights made here).
bool catcherEnd(const discovery::Sampler&,mod::ImageBase base,const Command&,const CatcherApi&,const CatcherResult* last,const Vec3* lastAt,const Log&);

// A cleared sphere is 4 floats {x, y, radius, seconds left}: the fight record's territory centre, the territory's
// encounter radius and 300 s counting down (0x2a1c526; live st1: 717.3, 252.4, 230, 286 -> 52). The spheres whose place
// and radius are not in `before` are taken out of the catcher manager's list (C+0xa8 count, C+0xb0 data); the others
// keep their order. The number taken out.
using Sphere=std::array<float,4>;
std::vector<Sphere> clearedSpheres(const discovery::Sampler&,mod::ImageBase base);
size_t removeNewSpheres(const discovery::Sampler&,mod::ImageBase base,const std::vector<Sphere>& before,const Poke&);
// The window of catcherat_end 101/104. Each tick: Write (take out the new spheres now) while the porter is in the world
// with the same porter and catcher manager as at the end; Wait in a game event or a cutscene (`inWorld` false); Ended for
// good at a load or a Game Over (`loaded` false), another porter or catcher manager (another world: the spheres there are
// the save's), or KeepClearMs.
class KeepClear {
public:
    enum class Step : uint8_t { Off, Wait, Write, Ended };
    struct Look { bool loaded=false,inWorld=false;uint64_t porter=0,manager=0; };
    void arm(std::vector<Sphere> before,const Look& at,uint64_t now){before_=std::move(before);porter_=at.porter;manager_=at.manager;until_=now+KeepClearMs;taken=0;}
    Step step(const Look&,uint64_t now);
    void stop(){until_=0;}
    bool on() const {return until_!=0;}
    const std::vector<Sphere>& before() const {return before_;}
    size_t taken=0;
private:
    std::vector<Sphere> before_;uint64_t porter_=0,manager_=0,until_=0;
};
// What the spawner lines made in this world, for their cleanup (mod.cpp keeps one): the MULEs by trap key, the last
// catcher fight catcherat or catcherfar started (catcherat_end sends its command only to that one), the keep-clear window.
// world(porter) forgets all of it when the porter entity changes (a load): the ids and the fight were the old world's.
struct Keyed { CatcherResult fight;Vec3 point{}; };   // a keyed fight (catcherat / catcherfar ... K)
struct Made {
    std::map<uint32_t,std::vector<uint32_t>> mules;
    std::map<uint32_t,Keyed> fights;                     // keyed fights by K; world() forgets them (another world's ids)
    const Keyed* byId(uint32_t id) const;                // the keyed fight of that catcher id, if any
    void forget(uint32_t id);                            // a keyed fight ended for good (released)
    std::optional<CatcherResult> fight;std::optional<Vec3> point;
    std::optional<CatcherResult> sent;   // the fight a command 1 or 4 went to: catcherat_end 7 may still end it
    KeepClear keep;
    uint64_t porter=0;
    bool world(uint64_t porter);                         // true when it forgot
    void addMules(uint32_t key,const std::vector<uint32_t>& ids);
    std::vector<uint32_t> takeMules(uint32_t key);       // the ids of that key only; the caller gives back those still the game's
    size_t muleCount() const;
};

// ---- Far fights: a kept territory anywhere (catcherkeep, catcherkept, catcherfar, catcherfar_drop) ----
// Build 13300582 (RVAs). The territory check 0x2a15c00 and the request's spawn step (0x2a01b00, and the catcher actor's
// init 0x2a0db30) read catcher spawn points from the spawn-point manager Q = *(image+0x7bfa138): groups (Q+0x8 count, Q+0x10
// array); a group's name String at +0x80 (its hash cached 0xc bytes before the text, the key 0x2e8bd95a), its points at
// +0x88 count / +0x90 array; a point's transform at +0x20 (3 f64, rotation 9 f32 at +0x38) and radius at +0x60. A point
// counts when |point - territory centre| <= range + radius. Nothing else of a point or a group is read on those paths.
constexpr uint64_t SpawnPointManagerSlot=0x7bfa138,GroupCount=0x8,GroupArray=0x10,GroupName=0x80,GroupPoints=0x88,GroupPointArray=0x90;
constexpr uint64_t PointPosition=0x20,PointRotation=0x38,PointRadius=0x60,GroupSize=0x98,PointSize=0x68;
constexpr uint32_t SpawnPointKey=0x2e8bd95a;
// The catcher manager's loaded / removed objects handlers (its vtable 0x3daf2e8 / 0x3daf2f0), an object collection
// (vtable 0x3b880f8: +0x18 count, +0x1c capacity, +0x20 data; 0x1c17b40 add (adds a reference), 0x1907da0 index,
// 0x19064f0 destroy), the engine's release (0x19f5e50: a reference count in the low 22 bits of +0x18).
constexpr uint64_t CollectionVtable=0x3b880f8,CollectionAdd=0x1c17b40,CollectionIndex=0x1907da0,CollectionDestroy=0x19064f0,ObjectRelease=0x19f5e50;
constexpr uint64_t RefCount=0x18;constexpr uint32_t RefMask=0x3fffff;
// A territory's scene record (T+0x1e0, not reflected: after TarCubemapZoneList, before ActiveNavAreaUUID): the game's pick
// tests each listed territory with 0x29fb820(T, at), which returns true at once when it is set and otherwise reads the
// null record's +0x20/+0x28/+0x30 and +0x22c (live sf1: access violation at 0x29fb885 reading 0x30, a kept territory
// listed again after its BT area had gone). A record keeps an area's position at +0x20 and radius at +0x22c.
constexpr uint64_t SceneRecordPosition=0x20,SceneRecordRadius=0x22c,StandInSize=0x400;
constexpr size_t MaxKept=8;   // titan, whale, octopus, quad and the ghost's copy kept at once (live pm1: the ghost was the fifth)
// A reference the boss's parameter had in its arena: the slot (T+0x88 or R+0x60 naming P, or one of P's own references:
// strand-object +0x28, hunter +0x30, the five difficulty parameters +0x38..+0x58) and the object it named. arenakeep
// holds the object; arenarestore writes a slot that is null again (with a reference of its own, `set`); arenadrop
// takes that back.
struct ParamLink { enum Owner:uint8_t {InTerritory,InResource,InParameter}; uint64_t slot=0,object=0; Owner owner=InTerritory; bool set=false; };
struct Kept { uint64_t territory=0,resource=0,vtable=0,resourceVtable=0,scene=0;   // vtables: RVAs; scene: T+0x1e0 when kept
    bool arenaReleased=false;    // successful release receipt; no actor/entity pointer or engine reference retained
    uint64_t parameter=0;        // arenakeep of a whale or titan: the boss actor's parameter resource (actor+0xf0), held
    std::vector<ParamLink> links;
    std::array<uint8_t,16> uuid{},resourceUuid{}; int type=-1; Vec3 centre{}; float radius=0;
    bool copy=false; uint64_t source=0; };   // copy: ghostkeep's mod-owned territory (mod memory, never released to the engine); source: the template it was copied from
// The titan's path follows its territory (game_offsets.md, "A titan far from its arena walks to the arena's path"). The
// titan's AI facts has_path, player_position_on_path and to_player_on_path_distance (DSCatcherTitanComponent's
// MsgUpdateAIFact 0x2a67990) come from the one titan path the game knows: *(image+0x7befe48) holds path+0x90 of the
// DSCatcherTitanPath (vtable 0x3db4d88) whose MsgInit ran last (0x2ae6ee0 -> 0x2aba090); the arena's file holds one. Its
// nodes (Route +0x70 count, +0x78 array) are read with their world places at +0x20 as they are (0x2aabc90, 0x2aacb70).
// The template's path lies around the template territory's own centre (0,0,0), so a titan made far from it walked
// towards the world's origin (live dtitan, mb4: on the line to 0,0 within 2 degrees) and away from a porter on the
// other side (alo1, alo2). catcherfar of a titan moves every node by the territory's move when all of them lie within
// its radius (+ TitanPathMargin) of its own centre and no other far fight moved it; catcherfar_drop (and a refusal after
// the move) puts each node back, only while the slot still names that path, its node pointers are the same and each
// node is where the move put it.
constexpr uint64_t TitanPathWeak=0x90,TitanPathNodes=0x70,TitanPathNodeArray=0x78,TitanNodePlace=0x20;
constexpr uint32_t MaxTitanPathNodes=256;constexpr double TitanPathMargin=50;
// How the titan uses the path (game_offsets.md, "How a titan picks where to go"): its move action (update 0x2a4ad40)
// steers to the point up to 30 m along the path from its own nearest path point towards the porter's nearest path
// point; it starts only while the porter is farther than DefaultStartMoveDistance AND the porter's nearest path point
// is more than 15 m from it, and stops within DefaultEndMoveDistance of the porter or 15 m of that point. It never
// walks straight at the porter. Moved with the territory (path=move) the template's path runs through the point in -y,
// so a porter standing east or west of the trap has his nearest path point beside the titan: it never starts (live
// ate1). path=toward lays the same nodes (their spacing and heights kept) on a straight line through the point towards
// the porter's place at the call: from TitanPathBehind m behind the point to at least TitanPathBeyond m past the porter
// (stretched when the template's line is shorter), so his nearest path point is his own place. Without a readable porter
// (or one within 1 m of the point) toward moves the path as path=move does.
constexpr double TitanPathBehind=30,TitanPathBeyond=60;
struct PathMove { uint64_t path=0; std::vector<uint64_t> nodes; std::vector<Vec3> original,placed; Vec3 by{};
    PathMode mode=PathMode::Move; double turn=0,stretch=1; };   // placed: each node's place as written; turn: degrees
// The job driver's titan fights (mod.cpp arenaStep): the path laid towards the porter.
constexpr PathMode JobPath=PathMode::Toward;
// path=hold (game_offsets.md, "Each titan's own path: path=hold"). The global titan path is not written. Each titan's
// move helper (multiboss::moveHelper) keeps its own weak reference to a path (helper+0x80), the only path its move
// action reads; holdStep points it at a mod-owned route: a ring of HoldRingNodes nodes HoldRing m around the fight's
// point at the titan's height. The porter's nearest point on it is always within HoldRing m of the point, so the move
// action starts only once the titan is more than about 15 m from the point (13 to 17 m with the ring) and then walks
// back until it is within 15 m of it: the titan stays by its point (inferred from the move action; not seen live yet). The reference is set as the helper's init sets
// it (0x2a0e010: the engine's unlink 0x191c810, the store, the engine's link 0x191c790), so the route's own list head
// (+0x98) names every helper linked to it and the helper's destructor (0x29f9960) unlinks it. The routes are memory the
// mod allocates once and never frees (not the DLL's image, so a lab reload keeps it mapped): a helper torn down with its
// world unlinks itself from memory that is still there. A route
// is laid (written) only while nothing links it (head 0), so it is never rewritten under a titan of an old fight; while
// its own titan links it only its nodes' height follows the titan's (game thread, as every reader of it). The helper is
// set only on the game thread, in a loaded world (no load, no Game Over), in the world the fight was made in (the far
// state's world count and the catcher manager unchanged, the same porter entity), while the catcher manager's record of
// the fight is active and a titan with an entity; set again when the helper names another path (a new entity). Once the
// world changed the hold is over: nothing of the game's is written for it again.
// path=route and path=follow (2026-11-25; trap option move.mode): the same own path with other nodes. The move action
// walks a path towards the porter's nearest point on it and stops there (live pr3: a titan given the whole drawn loop
// went to the loop's edge nearest the porter and stood). So route patrols: its path is the hold ring around one route
// point at a time (RouteArriveM: then the next, in the route's mode), which it walks to as a held titan walks back to
// its point. follow: FollowNodes nodes on the line from the titan to the porter, laid again every FollowEveryMs (the move
// action reads only the route's node list and each node's place, nothing cached: game_offsets.md).
constexpr double RouteArriveM=20;
// The route point a patrolling titan heads for next: from `target` by `step` (1 or -1), loop wrapping, pingpong turning
// at the ends, once stopping at the last (it stays). Returns the index and sets step.
int nextRoutePoint(size_t points,int target,int& step,uint8_t mode);
constexpr uint32_t HoldBlocks=16,HoldRingNodes=9,RouteNodesMax=40,FollowNodes=9;   // a ring of 8 segments, closed (the 9th node is the first again)
constexpr uint64_t HoldBlockSize=0x1000,HoldHead=0x98,HoldArray=0xa0,HoldNodes=0x200,HoldNodeSize=0x40,HoldEveryMs=250,FollowEveryMs=2000;
static_assert(HoldArray+8*RouteNodesMax<=HoldNodes&&HoldNodes+HoldNodeSize*RouteNodesMax<=HoldBlockSize,"a route block holds RouteNodesMax nodes");
constexpr uint64_t WeakUnlink=0x191c810,WeakLink=0x191c790;
constexpr double HoldRing=2,HoldFollowZ=1;
struct Hold { bool on=false,gone=false,laid=false; int block=-1; uint32_t worlds=0,links=0; uint64_t manager=0,porter=0,helper=0,next=0;
    double z=0; std::string waiting; std::vector<Vec3> route; bool follow=false; uint64_t relay=0; uint32_t nodes=0;
    uint8_t routeMode=0; int target=-1, step=1; };   // route/follow: path=route|follow; target: the route point it heads for, step its direction   // waiting: the last reason it was not set (logged once per reason)
// id: the fight's catcher (keyed far fights; NoActor once a world change made it another world's). shared: a keyed far
// fight on a territory another one borrows: nothing moved, listed or put back for it. path: the titan path moved with it.
// hold: path=hold's own path for this fight's titan.
struct Far { bool active=false,listedHere=false,standIn=false,shared=false; uint64_t territory=0; Vec3 original{},at{}; uint32_t id=0x1fffff; PathMove path; Hold hold; };
// arenakeep: one engine reference on each of a kept territory's scene record (T+0x1e0, a Scene), the scene's object
// collection (Scene+0x80, an ObjectCollection: it holds a reference on every object of the arena's scene) and the unit
// resource's body data (R+0x38 resolved as 0x1dde990 does: handle h = *(R+0x38), entry *h, loaded while bit 7 of the byte
// *(h+8) >> 52 is set, the object *(entry+0x20)). Whether the arena's objects and the body data outlive the replay with
// those references was measured in ak2; release before holding is game-free tested only, still lab-gated with 1.
// For a whale or titan also the parameter resource read from the boss actor before its release (actor+0xf0) and each
// object P itself names (ParamLink): live re3 showed a titan recreated after the arena's unload with a null actor+0xf0.
struct ArenaHold { uint64_t object=0,vtable=0; std::string what; };
constexpr uint64_t SceneCollection=0x80;
struct Restored { uint64_t territory=0; bool sceneSet=false; };
struct FarState { std::vector<Kept> kept; Far borrowed; std::map<uint32_t,Far> keyed; std::vector<ArenaHold> arena; std::vector<Restored> restored;
    uint64_t porter=0,manager=0; bool between=false; uint32_t worlds=0; };   // farWorld's: the world last seen, world changes since
// A save load (or any other world change) with a territory kept. Nothing in FarState is the world's: every pointer in
// it is an object the mod holds an engine reference on, used again by its address and checked first (vtable, UUID, the
// resource it names, a count above 0); a load forgets none of it. What a load does change is around them: the catcher
// manager's list and the actor manager's units are the new world's, so a listing arenarestore made and a far fight are
// the old world's. farWorld follows the world (false: a load or a Game Over, no porter or no catcher manager; then the
// porter entity and the catcher manager) while something is kept or held: true once at each new world, with one line
// and catcherkept's census of the held set. It writes nothing of the game's and forgets nothing: arenarestore lists a
// kept territory again in the new world (an old listing's receipt is used again, not doubled), arenadrop and
// catcherfar_drop still own the cleanup.
struct FarApi;
// A ghostkeep copy is the old world's at a world change: it is taken out of the held set with every far fight that
// borrows it (their fights were the old world's), its resource reference given back and its memory freed without a read
// or a write of it (freeCopy); the api is needed for that (an empty api: the copy is only forgotten).
bool farWorld(const discovery::Sampler&,mod::ImageBase base,FarState&,bool loaded,uint64_t porter,uint64_t manager,const Log&,const FarApi* api=nullptr);
// ---- The ghost catcher (type 4) by a territory of the mod's own: game_offsets.md "A ghost far fight" ----
// The request's pick 0x2a0b790 takes only a listed territory whose unit resource's type byte (R+0x58) is the type, and
// no file holds a type-4 territory. ghostkeep copies a kept octopus or quad template territory (CopyBytes: the whole
// object, DSCatcherTerritoryLocator's size in its type descriptor +0x14 is 0x200; into mod memory) and makes the copy name the resident ghost unit's resource: T+0x70 the ghost resource (the one catcher unit of
// type 4, its body data loaded, no live actor), T+0x88 null (its parameter is then the ghost resource's own, R+0x60),
// T+0x1e0 null (catcherfar's stand-in record, S 1), its UUID's last byte changed, its count (T+0x18) CopyRefs so no
// engine release ever reaches 0. The listing handler 0x2a1cc50 reuses the ghost's unit (no second unit is made) and its
// unlisting does not take it away. The source stays kept while the copy is. catcherfar X Y Z 4 1 [K] then fights it;
// catcherfar_drop 1 (giveBack) frees the copy once nothing borrows or lists it.
// Lab only: live sk3 (2026-11-24) the ghost's fight ran on the copy and the game crashed about 30 s later on a job
// thread sampling an empty curve (0x32d5440 via 0x32d50e0); the spawn registry refuses the ghost.
constexpr size_t CopyBytes=0x200,CopyAlloc=0x400;constexpr uint32_t CopyRefs=0x100000;constexpr uint8_t GhostType=4;
// The ghost unit's resource: exactly one catcher unit whose resource's type byte is 4, with its body data loaded; why not.
uint64_t ghostResource(const discovery::Sampler&,mod::ImageBase base,std::string& why,uint32_t* live=nullptr);
bool ghostKeep(const discovery::Sampler&,mod::ImageBase base,FarState&,const FarApi&,const Log&);
// Higgs is placed and his battle ring (actor+0x130/+0x140, where he teleports in his fight) laid HiggsLift above the
// point: live sc4/sh1, put at the point's height on rising ground (about 2 m under the terrain there) he fell through the
// world (to z -4149 in sc4, then a crash); from above he lands on it. The mod reads no terrain height.
constexpr double GroundLift=0.5,HiggsLift=4.0,HiggsRingM=12,HiggsHoldRingM=4;   // his battle ring's radius (hold: close to the point)
// ---- The empty emitter path guard (game_offsets.md "The empty curve's owner") ----
// Live sk3: about 30 s into a ghost fight a job thread faulted in 0x32d5440, which samples a
// DSFreeEmitableParticleComponent's emission path (+0x90 count, +0x98 points of 16 bytes) and reads point 0 with no
// test of the count. Its one caller is the call at 0x32d51a3 (in 0x32d50e0); the path is built by 0x32db200 (from
// 0x3304170) only when its own test passes, so an emitter may sample an empty path. The guard sends that call through
// a stub of the mod's (near the image, executable): with a count of 0 it returns what the function returns past its
// range (the value 0 through the fifth argument, both vectors zero, rax = the second argument), so the caller writes
// its default and emits nothing; otherwise it jumps to 0x32d5440 unchanged. Installed by ghostkeep, once; it stays.
constexpr uint64_t PathSampleCall=0x32d51a3,PathSample=0x32d5440;constexpr uint64_t PathCount=0x90;
constexpr std::array<uint8_t,5> PathSampleCallBytes{{0xe8,0x98,0x02,0x00,0x00}};
constexpr std::array<uint8_t,16> PathSampleBytes{{0x40,0x53,0x44,0x8b,0x91,0x90,0x00,0x00,0x00,0x45,0x33,0xc0,0x41,0xff,0xca,0x48}};
// The stub's bytes for an original at `target` (absolute): cmp count,0; jne -> jmp [rip] target; the empty return.
std::vector<uint8_t> emptyPathStub(uint64_t target);
// "" when both the call site and the function read as pinned.
std::string emptyPathPins(const discovery::Sampler&);
std::string installEmptyPathGuard(const discovery::Sampler&);   // Windows; "" when in place
// path=hold: `blocks` HoldBlocks routes of HoldBlockSize bytes (the mod's own memory), weakSet(ref, target) the
// engine's way of pointing a weak reference elsewhere (unlink 0x191c810, store, link 0x191c790), poke for the routes.
struct HoldApi { uint64_t blocks=0; std::function<void(uint64_t ref,uint64_t target)> weakSet; Poke poke; };
// The ring's node places around the point at height z (HoldRingNodes, the last the first again).
std::vector<Vec3> holdRing(const Vec3& at,double z);
// path=follow's nodes: FollowNodes evenly from `from` (the titan) to `to` (the porter).
std::vector<Vec3> followLine(const Vec3& from,const Vec3& to);
// Each held titan fight, every HoldEveryMs: the checks above, then its route chosen and laid once, its height kept with
// the titan's, and the titan's move helper pointed at it when it names another path. Game thread only. `loaded`: no
// load, no Game Over; `porter`: the porter entity now.
void holdStep(const discovery::Sampler&,mod::ImageBase base,FarState&,const HoldApi&,bool loaded,uint64_t porter,uint64_t now,const Log&);
// "MULTIBOSS mod hold ..." lines: each held fight's point, route, links and its titan's place and distance from the point.
std::string holdText(const discovery::Sampler&,mod::ImageBase base,const FarState&,const HoldApi&);
bool holding(const FarState&);   // any fight with path=hold whose hold is not over
// The body data a unit resource's R+0x38 names now (0 when not loaded).
uint64_t bodyData(const discovery::Sampler&,uint64_t resource);
struct FarApi {
    std::function<uint64_t(uint32_t)> findActor;       // 0x22fa980(M, id), not the unit's position in M+0x448
    std::function<bool(uint32_t)> releaseActor;        // 0x22fbd10(M, &id): unit cleanup, then actor cleanup
    std::function<void(uint64_t)> addRef,release;      // lock xadd [object+0x18], 1 / 0x19f5e50(object)
    std::function<void(uint64_t)> list,unlist;         // 0x2a1cc50 / 0x2a270c0 (C, collection holding the territory)
    std::function<void(const Vec3&)> addPoint;         // a spawn-point group with one point at the place, in Q for one call
    std::function<void()> removePoint;
    std::function<uint64_t(const Vec3&,float)> standIn; // a mod-owned scene record at the place with the radius (one at a time)
    Poke poke;                                         // the territory centre and scene record
    std::function<uint64_t(size_t)> allocate;          // ghostkeep: zeroed mod memory for the copy (0: none)
    std::function<void(uint64_t)> freeCopy;            // ... and its release (the pages given back: the copy's bytes are not read or written)
    std::optional<Vec3> porter;                        // the porter's place at the call (catcherfar path=toward); none: unreadable
};
void catcherKeepNear(const discovery::Sampler&,mod::ImageBase base,const Command&,const std::optional<Vec3>& porter,FarState&,const FarApi&,const Log&);
void arenaKeep(const discovery::Sampler&,mod::ImageBase base,const Command&,FarState&,const FarApi&,const Log&);
void arenaDrop(const discovery::Sampler&,mod::ImageBase base,FarState&,const FarApi&,const Log&);
// arenarestore: the caller requires roomexit::restoreGate (settled open world, no replay). Each kept territory whose
// arena scene is held and which nobody lists: its scene record (T+0x1e0) set to
// the held scene when it is null, each parameter reference (ParamLink) that is null again set to its held object, then
// listed the game's way (0x2a1cc50, which makes its catcher unit and with it asks for the unit's body data again);
// logged: listed, unit free, body link. arenadrop unlists those first and nulls the references arenarestore set.
// After a load the same holds: the territory is the held object, not looked up; one the new world lists by itself under
// the same UUID (another object: its arena is loaded here) is left alone, never listed twice.
void arenaRestore(const discovery::Sampler&,mod::ImageBase base,FarState&,const FarApi&,const Log&);
// Empty when the kept objects are still the ones kept (vtables, UUIDs, the resource at T+0x70, both referenced).
std::string intact(const discovery::Sampler&,mod::ImageBase base,const Kept&);
// How many times the catcher manager lists the territory (C+0x308).
uint32_t listings(const discovery::Sampler&,mod::ImageBase base,uint64_t territory);
void catcherKeep(const discovery::Sampler&,mod::ImageBase base,const Command&,const std::optional<Vec3>& porter,FarState&,const FarApi&,const Log&);
void catcherKept(const discovery::Sampler&,mod::ImageBase base,const FarState&,const Log&);
// A whale or titan: refused before the request when the territory names no parameter resource (parameterGap; a titan
// may go on when arenakeep still holds its P) or when the held P lost a reference it had in the arena. After the
// request and before the game updates the new actor: a titan's or whale's actor+0xf0 must be set. A null one is set to
// the held P when that is what the actor had in the arena and the territory names none now; otherwise the new actor is
// released at once (0x22fbd10) and the fight refused, the territory left borrowed for catcherfar_drop. S 2 bypasses none.
CatcherResult catcherFar(const discovery::Sampler&,mod::ImageBase base,const Command&,const CatcherApi&,const FarApi&,FarState&,const Log&);
// The kept references of one catcher type given back (AnyType: all, as catcherfar_drop 1 does; a titan or whale trap's
// cleanup gives back its own type only, bosstrap.h); a kept territory that is no longer the kept object is forgotten and
// left alone. Kept still (and counted in `held`): a territory a far fight borrows, and one whose parameter C+0xc0 names
// (multiboss::firstData: the first fight's data stays until every fight record is gone). The number given back.
// A ghostkeep copy: freed (freeCopy) instead of released, once no far fight borrows it and nothing lists it; its source
// stays kept while the copy is.
size_t giveBack(const discovery::Sampler&,mod::ImageBase base,FarState&,const FarApi&,uint8_t type,const Log&,size_t* held=nullptr);
// False when refused (a fight still runs on the borrowed territory; keyed: the rules above).
bool catcherFarDrop(const discovery::Sampler&,mod::ImageBase base,const Command&,const FarApi&,FarState&,const Log&);

// ---- Mission scene facts (scenefact) ----
// Build 13300582. DSMissionSceneResource (vtable 0x3ebe9e8): Scene (LargeSceneUUIDRef) +0x20, SceneActivationFact +0x30,
// SceneUnloadingFact +0x38 (BooleanFacts, vtable 0x3bbaf58; live bd1: 67 records in a replay, 65 with an activation fact).
// The game reads a fact as 0x1afcc10(*(image+0x5794720), image+0x48887b0 (the current context's UUID, 0x1b0a700), fact) and
// sets it as 0x1afd260(the same two, fact, u8 value) (FactDatabase_sExportedGet/SetBooleanFact 0x1b09ba0 / 0x1b0a380).
constexpr uint64_t MissionSceneVtable=0x3ebe9e8,BooleanFactVtable=0x3bbaf58,MissionScene=0x20,ActivationFact=0x30,UnloadingFact=0x38;
constexpr uint64_t FactContext=0x48887b0,FactGet=0x1afcc10,FactSet=0x1afd260;
struct FactApi { std::function<bool(uint64_t)> get; std::function<void(uint64_t,bool)> set; };
// False when refused (not a mission scene resource, or its activation fact is not a BooleanFact).
bool sceneFact(const discovery::Sampler&,mod::ImageBase base,const Command&,const FactApi&,const Log&);

// ---- The mission start check (missioncheck) ----
// Build 13300582, 0x33b0bc0(S, id, flag) read instruction by instruction: rec = 0x333b210(S+0xa8, id, 0xff) (none: no);
// res = *rec; without flag, a mission kind (res+0x46, 2 without res) of 0..3 or 5 is refused while one of that kind runs
// (0x3355ee0/0x3355cb0 gather them; kind 0 skips it for a replay id (0x33cb020), and for 320/500/615/630 (0x33cfa10) when
// rec+0x2a is 4); then allowed when res+0x46 < 2 or res+0x44 == 4, else with flag when bit (res+0x48) is bit 0, without flag when bit 7 of res+0x74
// (rec+0x38 bit 62 without res), bit (res+0x48) < 2, or bit 12 of res+0x74 (rec+0x38 bit 61); then rec+0x8's version
// *(*(rec+0x8)+0x10)+0x2c must be 1; then 0x33a1890(S, id) (running S+0x81500 or queued S+0x814f0) must say no.
constexpr uint64_t MissionLookup=0x333b210,MissionCanStart=0x33b0bc0,MissionBusy=0x33a1890;
struct MissionApi { std::function<uint64_t(uint32_t)> lookup; std::function<bool(uint32_t,bool)> canStart; std::function<bool(uint32_t)> busy;
    std::function<bool(uint32_t)> replayId;      // 0x33cb020: one of the 17 replay ids
    std::function<void(uint64_t)> reset;         // 0x3348020(rec)
    std::function<void(uint32_t)> start;         // 0x33b80a0(S, id, 0, 0)
    std::function<int()> replayRuns; };          // 0x33acd40(S, 12): 1 while a boss replay runs, -1 unread
constexpr uint64_t MissionReset=0x3348020,MissionStartCall=0x33b80a0,MissionFact=0x33acd40;
// missionstart: true when the start was asked (the game's check said yes and the record was reset).
bool missionStart(const discovery::Sampler&,mod::ImageBase base,const Command&,const MissionApi&,const Log&);
struct MissionVerdict { bool found=false,kindGated=false,allowed=false,version=false,busy=false,canStart=false; int kind=-1; uint16_t versionValue=0; };
// The pieces read and the game's own answer, all logged; nothing starts a mission.
MissionVerdict missionCheck(const discovery::Sampler&,mod::ImageBase base,const Command&,const MissionApi&,const Log&);

// ---- MULE reinforcements ----
// The game's id list (Array<u32>): the request appends to it without a check, so it is always a real one.
struct IdList { int32_t count=0,capacity=0; uint32_t* data=nullptr; };
using ReinforceFn=void(*)(uint64_t path,uint32_t count,bool flag,bool lifetime,float seconds,uint64_t unitResource,uint64_t config,uint64_t camp,
                          const char* identifier,uint64_t variation,float timerLow,float timerHigh,IdList* out);
using FreeFn=void(*)(void*);
// One request: n MULEs on `path`, no camp, no lifetime, the default unit; the ids it made (the list freed with the
// game's own free).
std::vector<uint32_t> request(ReinforceFn,FreeFn,uint64_t path,uint32_t n,uint64_t resource=0,uint64_t config=0,uint64_t variation=0,const char* identifier="coop");
struct Path { uint64_t address=0; uint32_t nodes=0; Vec3 first{}; };
// The nearest path with nodes, by its first node; nothing when there is none.
std::optional<Path> nearestPath(const discovery::Sampler&,const std::vector<uint64_t>& paths,const Vec3& to);
// The default MULE unit (its resource is the default unit) and how many reinforcements it still takes now: its free
// actors, and its ReinforceMaxCount less those made (no limit when negative).
struct Room { const Unit* unit=nullptr; uint32_t free=0; std::string refused; };
Room room(const std::vector<Unit>&);
struct MuleApi {
    std::function<std::vector<uint64_t>()> paths;                 // the loaded DSPatrolPaths (the world registry)
    std::function<std::vector<uint32_t>(uint64_t,uint32_t)> reinforce;
    std::function<bool(uint64_t actor,const Vec3&,float yaw)> move;   // the MULE actor's own teleport; yaw: degrees from +y to +x
    std::function<bool(uint32_t)> release;                         // 0x22fbd10(M, &id)
    std::function<void(uint64_t map,int32_t slot)> erase;          // 0x1982ef0(map, slot)
    std::function<uint64_t(uint32_t)> findActor;                    // native 0x22fa980, never a unit-array shortcut
    std::function<std::vector<uint64_t>(uint64_t)> objects;          // world registry by exact type descriptor RVA
    std::function<std::vector<uint32_t>(uint64_t,uint32_t,uint64_t)> reinforceSelected;
    Poke poke;                                                     // the reinforcement lists
};
// mulereinforce: the ids it made (empty when refused). `porter` is where to look for a path without X Y Z.
std::vector<uint32_t> muleReinforce(const discovery::Sampler&,mod::ImageBase base,const Command&,const MuleApi&,const std::optional<Vec3>& porter,const Log&);
// Where an id lies in the reinforcement list, or -1.
int32_t listed(const discovery::Sampler&,mod::ImageBase base,uint32_t id);
// The map slot of an id (the game's probe: hash = crc32c(0, id) | 0x80000000, linear from hash & (capacity - 1)), or -1.
uint32_t mapHash(uint32_t id);
int32_t mapSlot(const discovery::Sampler&,uint64_t map,uint64_t entrySize,uint32_t id);
// mulerelease: the ids still the game's after it (those not released).
std::vector<uint32_t> muleRelease(const discovery::Sampler&,mod::ImageBase base,const Command&,const MuleApi&,const std::vector<uint32_t>& ids,const Log&);

// ---- Human inventory and owned warrior experiments ----
// Reads the reflected getter (lea rax,[rip+type]; ret), without executing an untrusted virtual method.
uint64_t reflectedType(const discovery::Sampler&,mod::ImageBase base,uint64_t object);
struct WarriorOwned;
// owned: warriorat's ledger, to mark its actors (may be null).
void humanInventory(const discovery::Sampler&,mod::ImageBase base,const MuleApi&,const MissionApi&,const Log&,const std::vector<WarriorOwned>* owned=nullptr);
struct WarriorOwned { uint32_t id=game::GameActor::NoActor;uint64_t actor=0,unit=0,resource=0;std::array<uint8_t,16> uuid{};uint64_t locator=0;std::array<uint8_t,16> locatorKey{};bool privateUnit=false;uint32_t serial=0; };
// Build 13300582, read in the pinned executable (game_offsets.md "Warriors in the open world").
// The MULE unit resource owns a reference on +0x60 config, +0x68 unit config, +0x70 low-LOD data and +0x80 variation
// (its destructor 0x2a9a920 releases each with 0x19f5e50). The MULE actor's setup 0x2aae2d0 stores the unit at +0x10,
// &resource+0x38 at +0xb0, the config at +0xb8, the unit config at +0xc0 (both read at once, never tested for null), the
// variation at +0xc8 (may be null) and a pending spawn record at +0xe58.
constexpr uint64_t MuleConfig=0x60,MuleUnitConfig=0x68,MuleLowLod=0x70,MuleVariation=0x80,BodyStream=0x38,BodyEntityResource=0x38,BodySecondResource=0x40;
constexpr uint64_t ActorUnit=game::GameActor::Unit,ActorLod=game::GameActor::Lod,ActorBody=game::GameActor::EntityWeak,ActorStream=0xb0,ActorConfig=0xb8,ActorUnitConfig=0xc0,ActorVariation=0xc8,ActorPending=0xe58,ActorFlags=0xea4,ActorNoLod=0x1086;
// The actor manager's loaded / removed objects handlers (a collection holding unit resources), the LOD finish every
// unit update uses (actor vt[+0x100], then LOD 2 when it returned true) and the MULE actor's vt[+0x100].
constexpr uint64_t LodStage=0x24;   // the actor's stage after the lod call (2: done)
constexpr uint64_t ListUnits=0x22facd0,UnlistUnits=0x22fb000,LodFinish=0x22f6e90,MuleBodyCreate=0x2ab4db0;
// The replay's unload clears the resource's own references (live 2026-11-23: +0x60 and +0x68 read null in the world
// while every held object was still the same object with only the mod's reference). Each one recorded at the keep
// (WarriorSlot) is set again by warriorrestore, with a reference for the slot, and nulled again by warriordrop.
// The setup reads config and unit config untested; 0x2aa42e0 (the actor's necrosis effect) reads *(resource+0x70)+0x28
// untested, so the low-LOD data is required as well.
// The body link R+0x38 is a StreamingRef: a 16-byte handle h the reference owns (never null), h+0 the streaming
// manager's entry {+0 Location string, +0x10 the target's ObjectUUID, +0x20 the object while loaded, +0x28 links},
// h+8 the manager with a flags byte above bit 52. The manager (*(image+0x7ae90e0), vtable 0x3c1dec8) links a
// reference to a target object with vt[+0x18] 0x1ddb370(manager, ref, object, u8 mode): the entry is found or made
// from the object's Location (StreamingRefTarget +0x8) and ObjectUUID; a mode under 3 requests nothing. A request on
// a reference without a link is a no-op (vt[+0x38] 0x1ddf0f0), so a unit made without one never gets a body.
constexpr uint64_t StreamManagerSlot=0x7ae90e0,StreamManagerVtable=0x3c1dec8,StreamLink=0x1ddb370;
// Live 2026-11-23 (second run): the unload clears the held objects' own references as well (the low-LOD data's two
// effects, the body data's entity resource). So the keep also holds, one level down, what those objects name: the
// low-LOD data's effects (+0x20, +0x28), and the body entity resource's activation policy (+0x48), model (+0x58),
// default faction (+0x68), its component resources (Array at +0x90: u32 count, data at +0x98) and, for a
// DSControlledEntityResource (vtable 0x3def7a8), aim (+0x138), impact effect (+0x140) and updater (+0x148). The config
// and the unit config have no reflected reference. Not held: the entity resource's two cptr<EntityAction> (+0x80,
// +0x88; not known to be counted objects) and anything two levels down.
constexpr uint64_t ControlledEntityVtable=0x3def7a8,EntityComponents=0x90,MaxComponents=96;
// One reference slot recorded at the keep: in the object owner (the kept resource or a held object) at the address at.
// An element of the owner's Array at owner+array is only valid while that array still has the count and data it had.
struct WarriorSlot { uint64_t owner=0,at=0,object=0; std::string what; bool set=false;   // set: warriorrestore wrote it
    uint64_t array=0,arrayData=0; uint32_t arrayCount=0;
    bool entity=false,taken=false; };   // a weapon parameter's entity resource; taken: nulled by the restore, the reference kept by the mod
// The weapons of a new body (crash of 2026-11-23, game_offsets.md "The weapon ids a body needs"). Once the body
// entity exists, the MULE actor's 0x2ac07c0 hands the actor's own weapon id list (actor+0x378, an Array<u8>: i32
// count, i32 capacity, data at +8; the setup 0x2aae58e copies the config's InitWeaponIds, config+0x20, into it) to the
// body's DSMuleWeaponComponent, and 0x293adb0 looks each id up among the DSWeaponSystem's parameters
// (*(image+0x7beb0f8): i32 count at +0x10, DSWeaponParameter* array at +0x18, the id byte at parameter+0x20). An id
// without a parameter gives a null to 0x293a580, which reads it untested. So every id of a new actor's list is
// checked against that table before the actor can be realized; a kept config whose ids no longer read as they did at
// the keep has them written into the actor's list in place.
constexpr uint64_t WeaponSystemSlot=0x7beb0f8,WeaponTableCount=0x10,WeaponTableData=0x18,WeaponParameterType=0x4bde4f0,WeaponParameterId=0x20;
constexpr uint64_t ConfigWeaponIds=0x20,ActorWeaponIds=0x378;
constexpr uint32_t MaxWeaponIds=16,MaxWeaponTable=1024;
// The weapon parameters of a kept unit (game_offsets.md "Weapon parameters in the open world"), shared by the
// warrior and the Higgs commands. The DSWeaponSystem keeps five tables of pointers (i32 count, i32 capacity, data
// at +8; the id at entry+0x20): weapons +0x10, magazines +0x20, projectiles +0x30, parts +0x40 and attacks +0x60
// (a u16 id). Its init fills all five from one collection; afterwards only its loaded-objects handler
// 0x29281f0(system, collection) appends the DSWeaponParameter and DSProjectileParameter objects of a file that
// loads, and its removed-objects handler 0x292b820 takes them out again. The Cliff replay's file brings 20 weapon
// parameters (live 2026-11-24: 89 in the replay, 69 in the world), among them the soldiers' 0x40.
// 0x293a580(slot, parameter) reads, with no test for a missing entry: the magazine parameter of each id of the
// parameter's Magazine (+0x148) and SubMagazine (+0x158) lists (at most 10 fit the slot), each magazine's
// projectile (byte +0x4a) in the projectile table, that projectile's attack (u16 +0x38) in the attack table, and
// the parts parameter of each id of WeaponParts (+0xa8). A weapon parameter is complete when all of those exist.
// The weapon entity is made from the parameter's EntityResource (+0x80) by 0x291af40, which does nothing while it
// is null, and otherwise reads the new entity's resolved resource stream untested (0x291b0b0).
constexpr uint64_t WeaponMagazineTable=0x20,WeaponProjectileTable=0x30,WeaponPartsTable=0x40,WeaponAttackTable=0x60;
constexpr uint64_t MagazineParameterType=0x4bde5b0,ProjectileParameterType=0x4bde670,PartsParameterType=0x4bde730,AttackParameterType=0x4bde8b0,WeaponEntityType=0x4bde1f0;
constexpr uint64_t ParameterEntity=0x80,ParameterInCase=0xf0,ParameterParts=0xa8,ParameterMagazines=0x148,ParameterSubMagazines=0x158,ParameterExSounds=0x168;
constexpr uint64_t MagazineProjectile=0x4a,ProjectileAttack=0x38;
constexpr uint64_t WeaponRegister=0x29281f0,WeaponUnregister=0x292b820;
constexpr uint32_t MaxMagazines=10;
// Higgs's weapon component asks for these three ids itself (0x2fcf7e0 builds the list in code).
constexpr uint8_t HiggsRifle=0x3c,HiggsKnife=0x4e;
const char* weaponName(uint8_t id);   // EDSWeaponId, from the executable's reflection data
struct WeaponTables { bool read=false; std::string why; uint64_t system=0;
    std::vector<std::pair<uint16_t,uint64_t>> weapons,magazines,projectiles,parts,attacks; };
WeaponTables weaponTables(const discovery::Sampler&,mod::ImageBase base);
// Why the weapon id has no valid, complete parameter in these tables; empty when it has one.
std::string weaponIncomplete(const discovery::Sampler&,const WeaponTables&,uint8_t id);
// The first of the ids without a valid, complete parameter, as text; empty when each has one.
std::string weaponsMissing(const discovery::Sampler&,mod::ImageBase base,const std::vector<uint8_t>& ids);
// A weapon or projectile parameter held at a keep; registered: the restore put it into the system's table.
struct KeptWeapon { uint64_t object=0; uint16_t id=0; bool projectile=false,registered=false; };
// The weapon entity (crash of 2026-11-24, game_offsets.md "The weapon entity a MULE weapon component needs"). The
// MULE weapon component's vt[+0x200] 0x2af2640 looks a DSLaserBeamComponent up in the slot's weapon entity
// (slot+0x308) with no test for a slot without one (0x2af28f2), and the equip 0x2bac8d0 calls it for every slot
// whose id is not 0. 0x291af40 makes that entity from the parameter's EntityResource (+0x80) and reads the new
// entity's resolved resource stream untested (0x291b0b0), which is null unless the streaming manager knows the
// resource as a loaded object. So a soldier's weapon parameter needs an entity resource that is loaded: one the game
// registered with its file, or one the mod streamed again. A stream of the mod's own: ref is a StreamingRef cell
// (the 16-byte handle it names made with the game's allocator), linked to the held entity resource (vt[+0x18],
// mode 0) and requested as a unit's start requests its body (vt[+0x38], level 7); set: the loaded object written
// into the parameter's +0x80 with a reference.
// A weapon entity resource has no model of its own (live 2026-11-24: +0x58 null on the soldiers' rifle in the replay);
// the checks look at its class, ObjectUUID and component resources, and print the model only.
constexpr uint64_t StreamRequest=0x1ddf0f0,StreamRefDestroy=0x1dda190,StreamHandleAlloc=0x1a0d9d0,EntityModel=0x58;
struct WeaponStream { uint64_t ref=0,parameter=0,held=0,set=0; };
// How a restore treats the entity resources of a parameter it registers: None leaves them null (Higgs: his weapon
// component works without a weapon entity, live 2026-11-24), Held sets the held objects back (lab), Stream waits
// for a stream of the mod's own to load the resource again and sets the loaded object (soldiers).
enum class WeaponEntity:uint8_t {None,Held,Stream};
// The loaded object of a StreamingRef cell (0x1dde990's reads); 0 while it is not loaded.
uint64_t streamLoaded(const discovery::Sampler&,uint64_t ref);
// The weapon ids a restored soldier is given when its own have no usable parameter and no weapon=0xNN was given:
// the first of these the world's table holds complete, with a loaded entity resource.
constexpr uint8_t DefaultWorldWeapons[]={0x3b,0x4f,0x3f};   // EnemyAssaultRifle, DemensAssaultRifle, EnemyRubberAssaultRifle
struct KeptWarrior { uint64_t resource=0,resourceVtable=0,body=0,manager=0;   // body: the held body data; manager: where warriorrestore listed it
    std::array<uint8_t,16> uuid{}; std::vector<ArenaHold> held; std::vector<WarriorSlot> slots; bool listed=false;
    uint64_t config=0; std::vector<uint8_t> weaponIds; bool weaponIdsRead=false;   // the config's weapon ids as they read at the keep
    // The weapon and projectile parameters held for those ids, their recorded references (not in slots: a weapon
    // reference left null is no change of the kept resource), the system they were registered in, whether id 0 had
    // a parameter at the keep, and warriorkeep's weapon=0xNN.
    std::vector<KeptWeapon> weapons; std::vector<WarriorSlot> weaponSlots; std::vector<WeaponStream> weaponStreams; uint64_t weaponSystem=0; bool zeroAtKeep=false; int fallback=-1;
    // streamed: humanload's objects (humanload.h), loaded by the mod's own streaming request: no reference held, nothing to
    // restore; the restore and the drop refuse it (humanunload gives it back).
    bool streamed=false; };
// What the realization of a body needs beyond warriorat's strict read, and what of it is missing. set: the config's
// ids are not the kept ones any more, the kept ones all have a parameter and the lists have one length, so each new
// actor's own list is set to the kept ids (nothing is missing then).
// forced: the list is set to one given weapon id (warriorat weapon=0xNN, or the keep's when the config's ids have no
// complete parameter). bad: the ids of the table whose parameter is incomplete, and why. zero: id 0 must have a
// parameter (it had one at the keep; the weapon component asks for it in every slot past the list).
// chosen: forced to one of DefaultWorldWeapons because the unit's own had no usable parameter.
struct WarriorNeeds { std::vector<uint8_t> config,table,want; bool configRead=false,tableRead=false,set=false,forced=false,zero=false,chosen=false;
    std::map<uint8_t,std::string> bad; std::vector<std::string> missing; };
WarriorNeeds warriorNeeds(const discovery::Sampler&,mod::ImageBase base,uint64_t config,const KeptWarrior* kept,int weapon=-1);
// One line: the ids of the config now and at the keep, the table's size, and what is missing.
std::string warriorNeedsText(uint64_t config,const KeptWarrior* kept,const WarriorNeeds&);
struct WarriorState {
    uint64_t porter=0,manager=0;std::vector<WarriorOwned> owned;
    std::optional<KeptWarrior> kept;     // outlives a load: the references are the mod's until warriordrop
    // A load invalidates identities even if the engine reuses the porter and manager addresses.
    bool world(uint64_t porter,uint64_t manager,bool loaded);
};
struct WarriorApi {
    std::function<void(uint64_t)> addRef,release;      // lock xadd [object+0x18], 1 / 0x19f5e50(object)
    std::function<void(uint64_t)> list,unlist;         // 0x22facd0 / 0x22fb000 (M, a collection holding the unit resource)
    std::function<void(uint64_t)> promote;             // 0x22f6e90(actor)
    std::function<void(uint64_t,const void*,size_t)> poke;   // a write into the kept resource's own reference slots
    std::function<void(uint64_t,uint64_t)> link;       // streaming manager vt[+0x18](ref, object, 0): the body link again
    // The weapon system's own loaded / removed objects handlers on a collection holding these parameters.
    std::function<void(const std::vector<uint64_t>&)> registerWeapons,unregisterWeapons;
    // A StreamingRef of the mod's own, linked to the object and requested (returns the cell), and its teardown
    // (0x1dda190: the load released, unlinked, the handle freed).
    std::function<uint64_t(uint64_t)> streamOpen; std::function<void(uint64_t)> streamClose;
};
// Why the weapon entity of this id cannot be made (0x291af40) for a MULE weapon component, which reads it untested;
// empty when it can, and for id 0 (no equip). kept: to tell a parameter the restore registered from the game's own.
std::string weaponEntityBad(const discovery::Sampler&,mod::ImageBase base,const WeaponTables&,const KeptWarrior* kept,uint8_t id);
// Shared by the warrior and the Higgs commands (tag: the command's name in the log).
// Keep: one reference on the weapon parameter of each id, on what it references (and on what its entity resources
// reference), and on the projectile parameters of its magazines; every reference slot recorded. Never a refusal.
void weaponsKeep(const discovery::Sampler&,mod::ImageBase base,KeptWarrior&,const std::vector<uint8_t>& ids,const WarriorApi&,const Log&,const std::string& tag);
// Restore: recorded references that read null are set again; a held parameter whose id the table lacks is
// registered with the game's own handler when it is complete. entity false: the entity resources (+0x80, +0xf0) of
// a parameter registered here stay null or are taken out, so the game makes no weapon entity from an unloaded
// resource. Returns why nothing could be registered; empty otherwise.
std::string weaponsRestore(const discovery::Sampler&,mod::ImageBase base,KeptWarrior&,const WarriorApi&,WeaponEntity entity,const Log&,const std::string& tag);
// Drop: exactly the parameters the restore registered are unregistered with the game's own handler, the references
// it set are nulled and given back, those it took out are put back. Returns why the holds must stay; empty otherwise.
std::string weaponsDrop(const discovery::Sampler&,mod::ImageBase base,KeptWarrior&,const WarriorApi&,const Log&,const std::string& tag);
// Read only: the tables, each id's parameter (registered by the restore / by the game / missing, complete or not,
// its entity resource, its null references).
// entity: the reader needs a weapon entity (soldiers), so the usable ids are those whose entity can be made.
void weaponsReport(const discovery::Sampler&,mod::ImageBase base,const KeptWarrior&,const std::vector<uint8_t>& ids,const Log&,const std::string& tag,bool entity=false);
// 0 no link (nothing to stream), 1 linked and not loaded, 2 loaded: the reads of 0x1de1350 and 0x1dde990 on R+0x38.
int bodyStream(const discovery::Sampler&,uint64_t resource);
// Preflight is repeated at the native boundary; explicit resource, config and variation are forwarded together.
std::vector<uint32_t> requestWarriors(const discovery::Sampler&,mod::ImageBase base,ReinforceFn,FreeFn,uint64_t path,uint32_t n,uint64_t resource);
void warriorAt(const discovery::Sampler&,mod::ImageBase base,const Command&,const MuleApi&,WarriorState&,const Log&);
void warriorRelease(const discovery::Sampler&,mod::ImageBase base,const MuleApi&,WarriorState&,const Log&);
// Empty when the kept resource and every held object are still the objects kept and every recorded reference of the
// resource names its object. A reference that reads null with its object still held is reported as restorable.
std::string warriorIntact(const discovery::Sampler&,mod::ImageBase base,const KeptWarrior&);
// The same without the references: only whether the resource and the held objects are still those objects.
std::string warriorSame(const discovery::Sampler&,mod::ImageBase base,const KeptWarrior&);
void warriorKeep(const discovery::Sampler&,mod::ImageBase base,const Command&,WarriorState&,const WarriorApi&,const Log&);
void warriorKeptRead(const discovery::Sampler&,mod::ImageBase base,const WarriorState&,const Log&);
// The caller requires roomexit::restoreGate (settled open world, no replay).
void warriorRestore(const discovery::Sampler&,mod::ImageBase base,WarriorState&,const WarriorApi&,const Log&);
void warriorDrop(const discovery::Sampler&,mod::ImageBase base,WarriorState&,const WarriorApi&,const Log&);
void warriorBody(const discovery::Sampler&,mod::ImageBase base,const MuleApi&,const WarriorApi&,WarriorState&,const Log&);

// ---- Higgs: bounded lab experiment; no jobs or group encounter ----
// All guards are supplied at the command boundary as well as checked by the functions that mutate memory.
struct HiggsContext { Gate gate; bool settledWorld=false,replayPending=true; int replay=-1; bool missionKnown=false,mission20615=false; };
struct HiggsArray { uint64_t owner=0,offset=0,data=0;uint32_t count=0,stride=8;bool pointers=true,set=false;
    std::vector<uint8_t> bytes; };
struct KeptHiggs { KeptWarrior refs;uint64_t config=0,locator=0;std::array<float,3> lives{};
    uint32_t stamina=0;std::vector<HiggsArray> arrays; };
// owned: every Higgs higgsat made. Each Higgs gets a private 1-actor DSHiggsGameActorUnitResource clone (MaxInstanceCount
// 1, MaxEntityCount 1, IsDefaultUnit 0, unique ObjectUUID/OriginalUUID, own body StreamingRef), listed via 0x22facd0 and
// unlisted via 0x22fb000 on release (research/multi-higgs.md: one unit of pool > 1 is unsafe because 0x2ff01a0 creates a
// fresh body only for actors[0]). Each Higgs also gets a unique setup+0 serial verified absent from S+0x38 and S+0x68.
// MaxHiggsUnits 64 (spawnkinds.h "higgs"): the boss tier's ceiling, under the 88 bodies the 288-slot weapon pool allows
// (DSHiggsWeaponComponent vtable 0x3e2bb08, constructor 0x2fb49d0: vt[+0x58] 0x1921ef0 returns 3 slots per body; 24 kept)
// and the 256 units the mod reads in the actor manager's list. A released Higgs stays owned until his private unit can
// be unlisted (its body given back from the pending list and destroyed: higgsUnitSweep).
constexpr uint32_t MaxHiggsPool=8192,MaxHiggsUnits=64,HiggsWeaponSlots=3;
struct HiggsState { std::optional<KeptHiggs> kept;std::vector<WarriorOwned> owned;uint64_t porter=0,manager=0;
    std::vector<std::pair<uint32_t,double>> startZ;   // higgsFallGuard: each owned Higgs's height when first seen
    uint32_t serialCounter=0;                         // monotonic counter for unique setup+0 (actor+0xc) serials
    // References survive loads, actor identities do not. A listed receipt is checked against the current manager.
    bool world(uint64_t porter,uint64_t manager,bool loaded); };
struct HiggsApi { WarriorApi resources;std::function<uint64_t(uint32_t)> find;
    std::function<bool(uint32_t)> release;
    std::function<bool(uint64_t,const Vec3&,uint64_t locator,uint32_t serial,uint32_t&)> insert; // setup+0 serial, locator (0: none), out ID
    std::function<uint64_t(size_t)> allocate;std::function<void(uint64_t)> free;
    // One private DSHiggsGameActorUnitResource clone per Higgs (type factory 0x19f4830 with 0x4cac490, ctor 0x2faa840):
    // MaxInstanceCount=1, MaxEntityCount=1, IsDefaultUnit=0, copied +0x28/+0x2c, unique ObjectUUID (+0x8) and
    // OriginalUUID (+0x40), its own body StreamingRef (+0x38) linked and requested to Higgs's loaded body data.
    std::function<uint64_t(uint64_t templateResource,uint64_t body)> cloneUnit;
    std::function<void(uint64_t clonedResource)> destroyUnit;
    // A locator of Higgs's own for each actor (the game creates every story Higgs with one): a DSHiggsGameActorLocator
    // made by the type factory 0x19f4830 (constructor 0x2faaec0), counted, its ObjectUUID (+0x8) and OriginalUUID
    // (+0x88) one new id, its place (+0x20) and config (+0xb0, counted). 0 when not made. Without this callback
    // higgsat inserts with no locator (the replay-keep path). destroyLocator gives its reference back.
    std::function<uint64_t(const Vec3&,uint64_t config)> locator;std::function<void(uint64_t)> destroyLocator;
    // The ground under a place (groundz.h; the hint: the height given): Higgs and each point of his battle ring are put
    // GroundLift above it; without it (or no hit) HiggsLift above the given height.
    std::function<std::optional<double>(double x,double y,double hint)> ground;
    // The unit's own body destroy (bodypool.h, vt[+0xd8] 0x22f8360): higgsat takes every body another Higgs of the unit
    // had out of its pool first (reusing one faults at 0x2fd8a6b, live sc4 and mx1), and waits while one is not given back.
    std::function<bool(uint64_t unit,uint64_t body)> destroyBody;
};
// GameActorLocator's actor bookkeeping (muleat, live 2026-11-24): +0x7c the actor id (0x22fa20d writes it), +0x78 the
// live byte (vt[+0xf0] 0x22fc940), +0x88 the OriginalUUID the actor's deinit erases from a set (it must be its own).
constexpr uint64_t LocatorActorId=0x7c,LocatorLive=0x78,LocatorOriginal=0x88,LocatorPlace=0x20,HiggsLocatorConfigSlot=0xb0;
// Read only: each owned Higgs now (lookup, live, LOD, body, life, phase, pending phase, place, its locator's bookkeeping).
std::string higgsWatch(const discovery::Sampler&,mod::ImageBase base,const HiggsState&);
// Live sc4 (2026-11-25): a Higgs made at z 151 fell through the world (z -320, -1747, -4149 in 40 s); the game then
// unlinked his body (its actor id +0x314 became 0x1fffff) while his actor's update (0x2ff0010) still sent it its place,
// and a body component (0x2fd8990) read the null actor of that id: an access violation. An owned Higgs more than
// HiggsFallM below where he was first seen is released (the game's own release, verified) while still live; the
// returned text is the log ("" when nothing fell).
constexpr double HiggsFallM=50;
std::string higgsFallGuard(const discovery::Sampler&,mod::ImageBase base,HiggsState&,const HiggsApi&);
// Each owned Higgs already gone (released, or by the game) whose private unit waited for his body to be given back:
// the unit unlisted and its cloned resource released now when it can be (higgsrelease leaves it owned until then).
// Run every tick with the body sweep; the rows say what was finished or why not.
std::string higgsUnitSweep(const discovery::Sampler&,mod::ImageBase base,HiggsState&,const HiggsApi&);
bool higgsCommand(Verb);
std::string higgsGate(const HiggsContext&,Verb);
void higgsInventory(const discovery::Sampler&,mod::ImageBase,const MuleApi&,const MissionApi&,const Log&);
void higgsRun(const discovery::Sampler&,mod::ImageBase,const Command&,const HiggsContext&,HiggsState&,const HiggsApi&,const Log&);
// Public for fake-memory pin tests; every Higgs native adapter calls it before returning a callable native.
bool higgsPins(const discovery::Sampler&,mod::ImageBase);
HiggsApi nativeHiggs(discovery::Sampler&);

// ---- Natives (Windows; they throw when the game's code differs from the pinned image, and elsewhere) ----
CatcherApi nativeCatcher(discovery::Sampler&);
MuleApi nativeMules(discovery::Sampler&);
FarApi nativeFar(discovery::Sampler&);
HoldApi nativeHold(discovery::Sampler&);
FactApi nativeFacts(discovery::Sampler&);
MissionApi nativeMissions(discovery::Sampler&);
WarriorApi nativeWarriors(discovery::Sampler&);
}
