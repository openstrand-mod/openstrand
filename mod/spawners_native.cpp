#include "spawners.h"
#include "image.h"
#include "ordergate.h"
#include "codepatch.h"
#include "codepins.h"
#include "buildsel.h"
#include "census.h"
#include "bodypool.h"
#include "multiboss.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#include "enemy_poses.h"
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif
#include "spawners_internal.h"
namespace mod::spawners {
using namespace detail;

// ---- Natives ----
// The pin tables: the pinned build's bytes, the Xbox build's own where they differ (codepins.h). Each is a function so a test
// can lay it out in a fake image; the natives check them once when they install.
namespace detail {
const codepins::Table& catcherPins(){
    static const codepins::Table t={
        {"the fight request 0x29fafb0",game::CatcherNative::Request,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x55,0x56,0x57,0x48,0x83,0xec,0x30,0x48,0x8b,0x3d,-1}}}},
        {"the running-fight guard 0x2a15050",game::CatcherNative::FightRuns,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0xe8,0x00,0x00}},
        {"the cleared-sphere guard 0x2a158e0",game::CatcherNative::InSphere,{0xc5,0xfb,0x10,0x52,0x10,0xc5,0xfb,0x10,0x4a,0x08,0xc5,0xfb,0x10,0x02,0x48,0x8b}},
        {"the catcher command 0x2a928c0",game::CatcherNative::Command,{0x40,0x55,0x48,0x8d,0x6c,0x24,0xa9,0x48,0x81,0xec,0xd0,0x00,0x00,0x00,0x48,0x8b},{{"xbox",{0x4c,0x8b,0xdc,0x48,0x81,0xec,0xf8,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1}}}},
        {"the territory check 0x2a15c00",game::CatcherNative::Eligible,{0x48,0x8b,0xc4,0x48,0x89,0x58,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56}},
        {"the actor lookup 0x22fa980",game::GameActorManager::ActorById,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}},
        {"the kind check 0x19f4770",KindOf,{0x80,0x79,0x04,0x04,0x75,0x1e,0x80,0x7a,0x04,0x04,0x75,0x18,0x80,0x79,0x06,0x00}},
        {"the actor release 0x22fbd10",ActorRelease,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57}}}},
    };return t;}

const codepins::Table& catcherSteamPins(){
    static const codepins::Table t={
        {"the fight end message 0x2a6cf20",game::CatcherNative::EndReason,{0x4c,0x8b,0xdc,0x55,0x53,0x49,0x8d,0x6b,0xa9,0x48,0x81,0xec,0xb8,0x00,0x00,0x00},{{"xbox",{}}}},
    };return t;}

const codepins::Table& mulePins(){
    static const codepins::Table t={
        {"the reinforcement request 0x2b2dce0",Reinforce,{0x4c,0x8b,0xdc,0x49,0x89,0x73,0x18,0x49,0x89,0x7b,0x20,0x41,0x55,0x41,0x56,0x41},{{"xbox",{0x4c,0x8b,0xdc,0x41,0x54,0x41,0x56,0x48,0x81,0xec,0xc8,0x02,0x00,0x00,0xc4,0xc1}}}},
        {"the actor release 0x22fbd10",ActorRelease,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57}}}},
        {"the game's free 0x19d5870",game::Engine::Free,{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc1,0x48,0x85,0xc9,0x0f,0x84,0xbb,0x00,0x00,0x00},{{"xbox",{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc9,0x48,0x85,0xc9,0x0f,0x84,-1,-1,-1,-1}}}},
        {"the registry query 0x1a8fab0",RegistryQuery,{0x48,0x8b,0xc4,0x57,0x48,0x81,0xec,0x90,0x00,0x00,0x00,0x48,0x89,0x58,0x20,0x48},{{"xbox",{0x48,0x8b,0xc4,0x57,0x48,0x81,0xec,0x80,0x00,0x00,0x00,0x48,0x89,0x58,0x20,0x48}}}},
        {"the map erase 0x1982ef0",MapErase,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57}}}},
        {"the actor lookup 0x22fa980",game::GameActorManager::ActorById,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}},
    };return t;}

const codepins::Table& warriorPins(){
    static const codepins::Table t={
        {"the actor manager's loaded-objects handler 0x22facd0",ListUnits,{0x40,0x53,0x55,0x56,0x57,0x48,0x83,0xec,0x78,0x48,0x8b,0x05,0x50,0x63,0xc6,0x02},{{"xbox",{0x40,0x53,0x55,0x56,0x57,0x41,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,-1,-1}}}},
        {"the actor manager's removed-objects handler 0x22fb000",UnlistUnits,{0x4c,0x8b,0xdc,0x53,0x55,0x56,0x57,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57}}}},
        {"the MULE actor's body creation 0x2ab4db0",MuleBodyCreate,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57}},
        {"the LOD finish 0x22f6e90",LodFinish,{0x40,0x53,0x48,0x83,0xec,0x20,0x80,0x79,0x20,0x00,0x48,0x8b,0xd9,0x74,0x14,0x48},{{"xbox",{0x44,0x38,-1,0x20,0x74,0x19,0x48,0x8b,-1,0x33,0xd2,0x48,0x8b,-1,0xff,0x90,0x00,0x01,0x00,0x00,0x84,0xc0,0x74,0x07,0xc7,-1,0x24,0x02,0x00,0x00,0x00}}}},
        {"the collection index 0x1907da0",CollectionIndex,{0x40,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x70,0x48,0x8d},{{"xbox",{0x40,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x60,0x48,0x8d}}}},
        {"the engine release 0x19f5e50",ObjectRelease,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f}},
        {"the streaming manager's link 0x1ddb370",StreamLink,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48}},
        {"the streaming manager's request 0x1ddf0f0",StreamRequest,{0x48,0x8b,0x02,0x4c,0x8b,0x08,0x4d,0x85,0xc9,0x74,0x20,0x49,0x83,0x79,0x10,0x00},{{"xbox",{0x48,0x8b,0x02,0x4c,0x8b,0x08,0x4d,0x85,0xc9,0x74,0x1c,0x49,0x83,0x79,0x10,0x00}}}},
        {"the streaming reference's teardown 0x1dda190",StreamRefDestroy,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0x82,0xa1,0x00,0x00,0x48,0x8b}},
        {"the streaming handle's allocator 0x1a0d9d0",StreamHandleAlloc,{0xe9,0x7b,0x7c,0xfc,0xff,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}},   // a one-jump stub on both builds
        {"the weapon system's loaded-objects handler 0x29281f0",WeaponRegister,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x18,0x48,0x89,0x7c,0x24,0x20,0x55}}}},
        {"the weapon system's removed-objects handler 0x292b820",WeaponUnregister,{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x54,0x41,0x56},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}}}},
    };return t;}

const codepins::Table& warriorSteamPins(){
    static const codepins::Table t={
        {"the collection add 0x1c17b40",CollectionAdd,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48,0x89,0x74,0x24,0x38,0x48},{{"xbox",{}}}},
        {"the collection destructor 0x19064f0",CollectionDestroy,{0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48},{{"xbox",{}}}},
    };return t;}

const codepins::Table& missionPins(){
    static const codepins::Table t={
        {"the mission start check 0x33b0bc0",MissionCanStart,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57},{{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x56,0x41,0x57,0x48,0x81,0xec,0xb0}}}},
        {"the mission lookup 0x333b210",MissionLookup,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,0x0f,0x5e,0xc2},{{"xbox",{0x40,0x53,0x48,0x83,0xec,0x40,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4}}}},
        {"the running/queued check 0x33a1890",MissionBusy,{0x4c,0x63,0x81,0x00,0x15,0x08,0x00,0x45,0x85,0xc0,0x74,0x22,0x48,0x8b,0x81,0x08}},
        {"the replay id table 0x33cb020",0x33cb020,{0x48,0x81,0xf9,0xa0,0x50,0x00,0x00}},
        {"the mission record reset 0x3348020",MissionReset,{0x40,0x53,0x48,0x83,0xec,0x20,0x66,0x83,0x79,0x2c,0x40,0x48,0x8b,0xd9,0x0f,0x84},{{"xbox",{0x41,0x56,0x48,0x83,0xec,0x30,0x66,0x83,0x79,0x2c,0x40,0x4c,0x8b,0xf1,0x0f,0x84}}}},
        {"the mission start 0x33b80a0",MissionStartCall,{0x40,0x53,0x56,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x48,0x45,0x0f,0xb6,0xf8,0x45},{{"xbox",{0x40,0x53,0x55,0x41,0x56,0x48,0x83,0xec,0x30,0x45,0x33,0xc0,0x45,0x0f,0xb6,0xf1}}}},
        {"the mission fact read 0x33acd40",MissionFact,{0x48,0x83,0xec,0x28,0x0f,0xb6,0xc2,0xff,0xc8,0x83,0xf8,0x0c,0x0f,0x87,0xd3,0x01},{{"xbox",{0x48,0x83,0xec,0x48,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89}}}},
    };return t;}

const codepins::Table& factPins(){
    static const codepins::Table t={
        {"the fact read 0x1afcc10",FactGet,{0x48,0x89,0x5c,0x24,0x20,0x55,0x56,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x59,0x18}},
        {"the fact write 0x1afd260",FactSet,{0x40,0x53,0x55,0x56,0x41,0x56,0x48,0x83,0xec,0x58,0x48,0x8b,0x05,0xbf,0x3d,0x46},{{"xbox",{0x40,0x53,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec}}}},
    };return t;}

const codepins::Table& factSteamPins(){
    static const codepins::Table t={
        {"the current fact context 0x1b0a700",0x1b0a700,{0x48,0x8d,0x05,0xa9,0xe0,0xd7,0x02,0xc3},{{"xbox",{}}}},
    };return t;}

const codepins::Table& farPins(){
    static const codepins::Table t={
        {"the catcher manager's loaded-objects handler 0x2a1cc50",game::CatcherNative::List,{0x4c,0x8b,0xdc,0x53,0x48,0x81,0xec,0xb0,0x00,0x00,0x00,0x48,0x8b,0x05,0xce,0x43},{{"xbox",{0x4c,0x8b,0xdc,0x55,0x53,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0xa8,0x00,0x00,0x00}}}},
        {"the catcher manager's removed-objects handler 0x2a270c0",game::CatcherNative::Unlist,{0x48,0x89,0x5c,0x24,0x18,0x55,0x56,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57},{{"xbox",{0x4c,0x8b,0xdc,0x55,0x41,0x56,0x49,0x8d,0x6b,0xa1,0x48,0x81,0xec,0xd8,0x00,0x00}}}},
        {"the collection index 0x1907da0",CollectionIndex,{0x40,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x70,0x48,0x8d},{{"xbox",{0x40,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x60,0x48,0x8d}}}},
        {"the engine release 0x19f5e50",ObjectRelease,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xb8,0xff,0xff,0xff,0xff,0xf0,0x0f}},
        {"the spawn-point query 0x2e69c10",0x2e69c10,{0x40,0x53,0x55,0x56,0x57,0x41,0x57,0x48,0x83,0xec,0x60,0x4c,0x89,0x44,0x24,0x30},{{"xbox",{0x40,0x53,0x56,0x57,0x48,0x83,0xec,0x70,0x48,0x89,0xac,0x24,0xa0,0x00,0x00,0x00}}}},
        {"the actor release 0x22fbd10",ActorRelease,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57}}}},
        {"the actor lookup 0x22fa980",game::GameActorManager::ActorById,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}},
        {"the catcher unit kind 7",0x19be0d0,{0xb8,0x07,0x00,0x00,0x00,0xc3}},
    };return t;}

const codepins::Table& holdPins(){
    static const codepins::Table t={
        {"the weak reference link 0x191c790",WeakLink,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x74}},
        {"the weak reference unlink 0x191c810",WeakUnlink,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0x48,0x8b,0x09,0x48,0x85,0xc9,0x0f}},
    };return t;}
const codepins::Table& higgsTable(){
    static const codepins::Table t={
        {"native head 0x2dc9210",0x2dc9210,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0x82,0xe9,0x52,0xff,0x48,0x8b},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x8b,0x02,0x48,0x8b,0xda,0x89}}}},
        {"native head 0x2fc58e0",0x2fc58e0,{0x40,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe8,0xc2,0x23,0x33,0xff,0x48,0x8b},{{"xbox",{0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0xf9,0xe8,-1,-1}}}},
        {"native head 0x22f8aa0",0x22f8aa0,{0xc5,0xf8,0x10,0x02,0xc5,0xf8,0x11,0x41,0x28,0xc5,0xfb,0x10,0x4a,0x10,0xc5,0xfb}},
        {"native head 0x2fdd890",0x2fdd890,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,0x8f,0x37,0xf8},{{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x50,0x48}}}},
        {"native head 0x2dcffb0",0x2dcffb0,{0x48,0x89,0x5c,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8b,0x41,0x48,0x48,0x8b}},
        {"native head 0x2dc9ed0",0x2dc9ed0,{0x48,0x63,0x81,0x20,0x02,0x00,0x00,0x4c,0x8b,0xd1,0x85,0xc0,0x74,0x58,0x4c,0x8b},{{"xbox",{0x4c,0x8b,0xc1,0x48,0x63,0x89,0x20,0x02,0x00,0x00,0x85,0xc9,0x74,0x3e,0x49,0x8b}}}},
        {"native head 0x18e9b10",0x18e9b10,{0xc2,0x00,0x00,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc,0xcc}},
        {"native head 0x2dcff20",0x2dcff20,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48}},
        {"native head 0x2fc2610",0x2fc2610,{0x40,0x53,0x55,0x56,0x57,0x41,0x56,0x48,0x83,0xec,0x50,0x4c,0x89,0x6c,0x24,0x48},{{"xbox",{0x48,0x8b,0xc4,0x48,0x83,0xec,0x68,0x48,0x89,0x58,0x18,0x48,0x89,0x68,0xf8,0x48}}}},
        {"native head 0x22f7ba0",0x22f7ba0,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x8b,0x02,0x48,0x8b,0xda,0x89}},
        {"native head 0x2dc9f40",0x2dc9f40,{0x40,0x53,0x48,0x83,0xec,0x20,0x83,0xb9,0x20,0x02,0x00,0x00,0x00,0x48,0x8b,0xda}},
        {"native head 0x2fc90d0",0x2fc90d0,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0xe8,0x32,0x0a,0x92,0xfe,0x48,0x8b},{{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xd9,0x48,0x8b,0x89,0x80,0x01,0x00,0x00}}}},
        {"native head 0x2ff0010",0x2ff0010,{0x40,0x56,0x48,0x83,0xec,0x30,0x80,0xb9,0x54,0x01,0x00,0x00,0x03,0x48,0x8b,0xf1},{{"xbox",{0x40,0x56,0x48,0x83,0xec,0x20,0x80,0xb9,0x54,0x01,0x00,0x00,0x03,0x48,0x8b,0xf1}}}},
        {"native head 0x2fe3320",0x2fe3320,{0x48,0x83,0xec,0x28,0x88,0x91,0x54,0x01,0x00,0x00,0xc6,0x81,0x72,0x01,0x00,0x00}},
        {"native head 0x19d5770",0x19d5770,{0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x65,0x48,0x8b,0x04,0x25,0x58}},
        {"native head 0x19d5870",game::Engine::Free,{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc1,0x48,0x85,0xc9,0x0f,0x84,0xbb,0x00,0x00,0x00},{{"xbox",{0x48,0x83,0xec,0x28,0x4c,0x8b,0xc9,0x48,0x85,0xc9,0x0f,0x84,-1,-1,-1,-1}}}},
        {"native head 0x22fbd10",0x22fbd10,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x48},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57}}}},
        {"native head 0x22fa980",0x22fa980,{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x6c,0x24,0x18,0x56,0x57,0x41,0x56,0x48,0x83}},
        {"native head 0x19f12f0",0x19f12f0,{0x40,0x53,0x48,0x83,0xec,0x20,0x0f,0xb6,0x51,0x04,0x33,0xdb,0x83,0xfa,0x06,0x77},{{"xbox",{0x40,0x55,0x56,0x57,0x48,0x83,0xec,0x20,0x33,0xff,0x48,0x8b,0xea,0x48,0x8b,0xf1}}}},
        {"native head 0x2e3e130",0x2e3e130,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48},{{"xbox",{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57}}}},
        {"native head 0x2b914b0",0x2b914b0,{0x48,0x8b,0xc4,0x48,0x83,0xec,0x78,0x48,0x89,0x58,0xf8,0x41,0x8b,0xd8,0x48,0x89},{{"xbox",{0x4c,0x8b,0xdc,0x41,0x57,0x48,0x81,0xec,0x90,0x00,0x00,0x00,0x48,0x8b,0x05,-1}}}},
        {"native head 0x19f4830",0x19f4830,{0x48,0x89,0x5c,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x44,0x0f,0xb6,0x49,0x04,0x4c},{{"xbox",{0x48,0x89,0x6c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x57,0x48,0x83,0xec,0x20,0x48}}}},
        {"native head 0x2faa840",HiggsResourceCtor,{0x48,0x85,0xd2,0x74,0x1f,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xca,0x48,0x8b,0xda}},
        {"native head 0x2646eb0",HiggsResourceDtor,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8d,0x4a,0x38,0x48,0x8b,0xda,0xe8,0xce,0x32}},
    };return t;}
const codepins::Table& higgsSteamPins(){
    static const codepins::Table t={
                {"native head 0x2afa9c0",0x2afa9c0,{0x48,0x8d,0x41,0x50,0xb9,0x04,0x00,0x00,0x00,0x0f,0x1f,0x80,0x00,0x00,0x00,0x00},{{"xbox",{}}}},
    };return t;}

const codepins::Table& catcherXboxPins(){
    // What the Xbox build's by-id end message sends with: the engine's send (0x235c990), whose Xbox function takes the same three
    // arguments (the fight, the message, 1) as the all-fights loop of the Xbox build's own end function calls it with.
    static const codepins::Table t={
        {"the engine's send 0x235c990",EndNotifySend,{0x4c,0x8b,0xdc,0x53,0x55,0x57,0x48,0x83,0xec,0x50,0x48,0x8b,0x05,-1,-1,-1},{{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x6c,0x24,0x20,0x56,0x57,0x41,0x56,0x48,0x83}}}},
    };return t;}
const codepins::Table& warriorXboxPins(){
    // The collection's destructor as the Xbox build has it (the pinned build's own thunk to 0x19064f0 is `mov rcx,rdx; jmp`).
    static const codepins::Table t={
        {"the collection destructor 0x1906220",CollectionDtor,{0x48,0x8b,0xca,0xe9,-1,-1,-1,-1},{{"xbox",{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8d,0x05,-1,-1,-1,-1}}}},
    };return t;}
uint64_t missionRecords(const image::Base& base,uint64_t system){
    // The pinned build's lookup takes the record table (the system + 0xa8); the Xbox build's takes the system itself.
    const uint64_t records=system+game::DSMissionSystem::Records;
#ifndef MUTANT_SPAWNERS_MISSION_RECORDS
    return buildsel::missionRecordsThis(base,records);
#else
    (void)base;return records;
#endif
}
std::array<uint8_t,0x28> endMessage(uint64_t vtable,uint32_t reason,uint32_t a,uint32_t b){
    std::array<uint8_t,0x28> m{};
    std::memcpy(m.data(),&vtable,8);std::memcpy(m.data()+EndReasonAt,&reason,4);
#ifndef MUTANT_SPAWNERS_END_MESSAGE
    std::memcpy(m.data()+EndFirstAt,&a,4);std::memcpy(m.data()+EndSecondAt,&b,4);
#endif
    return m;
}
bool collectionAdd(uint8_t* c,uint64_t object,const std::function<void(uint64_t)>& addRef,const std::function<void(uint64_t)>& release,
                   const std::function<uint64_t(uint64_t,size_t)>& grow,const std::function<void(uint64_t)>& freeBlock){
    int32_t count=0,capacity=0;uint64_t data=0,index=0;
    std::memcpy(&count,c+CollectionCount,4);std::memcpy(&capacity,c+CollectionCapacity,4);std::memcpy(&data,c+CollectionData,8);std::memcpy(&index,c+CollectionIndexBlock,8);
#ifndef MUTANT_SPAWNERS_COLLECTION_REF
    if(object)addRef(object);
#endif
    const int32_t need=count+1;
    if(capacity<need){
        // The game's own growth (0x1c17b40): count + 3 + need/8 slots.
        const int32_t room=count+3+((need+((need>>31)&7))>>3);
        const uint64_t block=grow(data,size_t(room)<<3);
        if(!block){if(object)release(object);return false;}
        data=block;capacity=room;std::memcpy(c+CollectionData,&data,8);std::memcpy(c+CollectionCapacity,&capacity,4);
    }
    std::memcpy(reinterpret_cast<void*>(data+uint64_t(count)*8),&object,8);
    std::memcpy(c+CollectionCount,&need,4);
    // Whatever index was cached is stale now: freed and cleared, as the game's add does.
#ifndef MUTANT_SPAWNERS_COLLECTION_INDEX
    if(index)freeBlock(index);
    const uint64_t none=0;std::memcpy(c+CollectionIndexAt,&none,8);std::memcpy(c+CollectionIndexBlock,&none,8);
#endif
    return true;
}
void lodFinishXbox(uint8_t* actor,const std::function<bool(uint8_t*)>& body){
    // The pinned build's 0x22f6e90, as the Xbox build has it inline: the flag byte at +0x20, the actor's virtual at +0x100, then +0x24 = 2.
#ifndef MUTANT_SPAWNERS_LOD_FLAG
    if(!actor[0x20])return;
#endif
    if(body(actor)){const uint32_t two=2;std::memcpy(actor+LodStage,&two,4);}
}
uint64_t fightById(uint64_t manager,uint32_t id){
    int32_t n=0;uint64_t array=0;
    std::memcpy(&n,reinterpret_cast<const void*>(manager+FightCount),4);std::memcpy(&array,reinterpret_cast<const void*>(manager+FightArray),8);
    if(!array||n<=0)return 0;
    for(int32_t i=0;i<n;++i){
        const uint64_t record=array+uint64_t(i)*FightStride;uint32_t at=0;uint64_t first=0;
        std::memcpy(&at,reinterpret_cast<const void*>(record+FightId),4);
        if(at!=id)continue;
#ifdef MUTANT_SPAWNERS_FIGHT_FIRST
        return record;
#endif
        std::memcpy(&first,reinterpret_cast<const void*>(record),8);
        return first?first-FightBack:0;}
    return 0;
}
std::string compareAll(const discovery::Sampler& s,const codepins::Table& pins){
    for(const auto& p:pins)if(auto why=codepins::compare(s,p);!why.empty())return why;
    return {};
}
void check(discovery::Sampler& s,const codepins::Table& pins){
    if(auto why=codepins::check(s,pins);!why.empty())throw std::runtime_error(why);
}
// The pins of a native set on the running build: the tables of its own bytes, then the pinned build's own pins (code the Xbox
// build has inlined or split) on the pinned build or the Xbox build's own for the same places there. "" when they all hold.
static bool pinnedBuild(const discovery::Sampler& s){
#ifdef MUTANT_SPAWNERS_PIN_BUILD
    (void)s;return true;
#else
    return !buildsel::xbox(s);
#endif
}
static std::string both(const discovery::Sampler& s,const codepins::Table& common,const codepins::Table& steam,const codepins::Table* xbox){
    if(auto why=codepins::check(s,common);!why.empty())return why;
    if(pinnedBuild(s))return codepins::check(s,steam);
    return xbox?codepins::check(s,*xbox):std::string();
}
std::string catcherProblems(const discovery::Sampler& s){return both(s,catcherPins(),catcherSteamPins(),&catcherXboxPins());}
std::string mulesProblems(const discovery::Sampler& s){return codepins::check(s,mulePins());}
std::string warriorProblems(const discovery::Sampler& s){return both(s,warriorPins(),warriorSteamPins(),&warriorXboxPins());}
std::string missionProblems(const discovery::Sampler& s){return codepins::check(s,missionPins());}
std::string factProblems(const discovery::Sampler& s){return both(s,factPins(),factSteamPins(),nullptr);}
std::string farProblems(const discovery::Sampler& s){
    if(auto why=codepins::check(s,farPins());!why.empty())return why;
    // the collection helpers it builds its calls with
    if(pinnedBuild(s))return codepins::check(s,warriorSteamPins());
    return codepins::check(s,warriorXboxPins());
}
std::string holdProblems(const discovery::Sampler& s){return codepins::check(s,holdPins());}
void require(const std::string& why){if(!why.empty())throw std::runtime_error(why);}
#ifdef _WIN32
// The game's object collection (vtable, two index words, count, capacity, data) built, indexed and destroyed on either build:
// the pinned build calls the game's add and destructor; the Xbox build has the add inline and its destructor behind a thunk that
// takes the collection in the second argument, so the add is done here (collectionAdd) and the thunk called by its Xbox shape.
struct Collection{uint64_t vtable,index0,index1;int32_t count,capacity;uint64_t data;};
struct CollectionCalls{std::function<void(Collection*,uint64_t)> add;std::function<void(Collection*)> index,destroy;};
CollectionCalls collectionCalls(const discovery::Sampler& s){
    const mod::ImageBase B=s.base;CollectionCalls c;
    c.index=[B](Collection* x){reinterpret_cast<void(*)(Collection*)>(B+CollectionIndex)(x);};
    if(!buildsel::xbox(s)){
        c.add=[B](Collection* x,uint64_t o){reinterpret_cast<void(*)(Collection*,uint64_t)>(B+CollectionAdd)(x,o);};
        c.destroy=[B](Collection* x){reinterpret_cast<void(*)(Collection*)>(B+CollectionDestroy)(x);};
    }else{
        c.add=[B](Collection* x,uint64_t o){
            const bool ok=collectionAdd(reinterpret_cast<uint8_t*>(x),o,
                [](uint64_t object){if(object)__atomic_fetch_add(reinterpret_cast<uint32_t*>(object+RefCount),1u,__ATOMIC_SEQ_CST);},
                [B](uint64_t object){reinterpret_cast<void(*)(uint64_t)>(B+ObjectRelease)(object);},
                [B](uint64_t data,size_t bytes){return reinterpret_cast<uint64_t(*)(uint64_t,size_t)>(B+GameRealloc)(data,bytes);},
                [B](uint64_t block){reinterpret_cast<void(*)(uint64_t)>(B+game::Engine::Free)(block);});
            if(!ok)throw std::runtime_error("the collection could not grow");};
        c.destroy=[B](Collection* x){reinterpret_cast<void(*)(void*,Collection*)>(B+CollectionDtor)(nullptr,x);};
    }
    return c;
}
#endif
}
CatcherApi nativeCatcher(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the catcher natives need the game (Windows)");
#else
    require(catcherProblems(s));
    const mod::ImageBase B=s.base;CatcherApi a;
    auto manager=[B]{return *reinterpret_cast<uint64_t*>(B+game::DSCatcherManager::Slot);};
    a.running=[B,manager]{const uint64_t C=manager();return C&&reinterpret_cast<bool(*)(uint64_t)>(B+game::CatcherNative::FightRuns)(C);};
    a.cleared=[B,manager](const Vec3& p){const uint64_t C=manager();return !C||reinterpret_cast<bool(*)(uint64_t,const double*)>(B+game::CatcherNative::InSphere)(C,p.data());};
    a.usable=[B,manager](uint64_t territory){const uint64_t C=manager();return C&&territory&&reinterpret_cast<bool(*)(uint64_t,uint64_t)>(B+game::CatcherNative::Eligible)(C,territory);};
    a.request=[B,manager](const Vec3& p,uint8_t type)->uint32_t{
        const uint64_t C=manager();if(!C)return game::GameActor::NoActor;
        // puppet::Transform: 3 f64 and 9 f32; command 0 passes the identity rotation (image+0x4591d70).
        alignas(16) uint8_t t[0x40]{};std::memcpy(t,p.data(),24);const float identity[9]={1,0,0,0,1,0,0,0,1};std::memcpy(t+24,identity,36);
        return reinterpret_cast<uint32_t(*)(uint64_t,const uint8_t*,uint8_t,uint64_t,uint32_t)>(B+game::CatcherNative::Request)(C,t,type,0,1);};
    a.mark=[B,manager](uint32_t id){
        // Catcher command 0 after its request (0x2a92b85..0x2a92c0e): the actor's flag bit 47 at +0xe0 when it is of the
        // catcher kind (image+0x4c00660), then C+0x112 = 1, and C+0x111 = 1 while C+0x110 is set.
        const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);
        if(M)if(uint64_t actor=reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(B+game::GameActorManager::ActorById)(M,id&game::GameActor::NoActor)){
            auto* vt=*reinterpret_cast<uint64_t**>(actor);const uint64_t info=reinterpret_cast<uint64_t(*)(uint64_t)>(vt[0])(actor);
            const uint16_t mine=*reinterpret_cast<uint16_t*>(info),lo=*reinterpret_cast<uint16_t*>(B+CatcherKind),span=*reinterpret_cast<uint16_t*>(B+CatcherKind+2);
            const bool kind=int16_t(mine|lo)<0?reinterpret_cast<bool(*)(uint64_t,uint64_t)>(B+KindOf)(info,B+CatcherKind):uint16_t(mine-lo)<=span;
            if(kind)*reinterpret_cast<uint64_t*>(actor+0xe0)|=0x800000000000ull;}
        const uint64_t C=manager();
        if(C){*reinterpret_cast<uint8_t*>(C+0x112)=1;if(*reinterpret_cast<uint8_t*>(C+0x110))*reinterpret_cast<uint8_t*>(C+0x111)=1;}};
    a.command=[B](uint8_t k){reinterpret_cast<void(*)(uint8_t)>(B+game::CatcherNative::Command)(k);};
    a.find=[B](uint32_t id){const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);return M?reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(B+game::GameActorManager::ActorById)(M,id&game::GameActor::NoActor):0;};
    a.release=[B](uint32_t id){const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);return M&&reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(B+ActorRelease)(M,&id);};
    // The end message to one fight. The pinned build's function (catcher command 1 calls it with id -1 at 0x2a92aa4): rcx C, edx
    // the id, r8 a u32 reason, r9d 0, [rsp+0x20] 0; it takes the manager's lock C+0xe8 itself. The Xbox build has only the
    // every-fight loop of it, so there the same is done here: under the lock, the fight with that id (the manager's array of
    // 0x110-byte records, the id at +0x20, the fight 0x20 before the pointer the record starts with) gets the end message
    // (the 0x28-byte message with its vtable and the reason hash) through the engine's send, the way the loop sends it.
    const bool xbox=buildsel::xbox(s);
    a.endOne=[B,manager,xbox](uint32_t id){
        const uint64_t C=manager();if(!C||!id||id==0xffffffffu)return;   // never 0 (the newest) or -1 (every fight)
        const uint32_t reason=EndReason;
        if(!xbox){
            reinterpret_cast<void(*)(uint64_t,uint32_t,const uint32_t*,uint32_t,uint32_t)>(B+game::CatcherNative::EndReason)(C,id,&reason,0,0);return;}
        auto* lock=reinterpret_cast<CRITICAL_SECTION*>(C+FightLock);
        EnterCriticalSection(lock);
        try{
            if(const uint64_t fight=fightById(C,id)){
                alignas(16) auto message=endMessage(B+EndNotifyVtable,reason,0,0);
                reinterpret_cast<void(*)(uint64_t,void*,uint32_t)>(B+EndNotifySend)(fight,message.data(),1);}
        }catch(...){LeaveCriticalSection(lock);throw;}
        LeaveCriticalSection(lock);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    return a;
#endif
}
MuleApi nativeMules(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the MULE natives need the game (Windows)");
#else
    require(mulesProblems(s));
    auto teleport=mod::enemyposes::nativeTeleport(s);
    const mod::ImageBase B=s.base;MuleApi a;
    a.objects=[B](uint64_t type){
        // As 0x2b2dce0 finds them: a query {type, 0, 0, 1} on the world registry, an Array<ptr> freed with the game's free.
        std::vector<uint64_t> out;const uint64_t registry=*reinterpret_cast<uint64_t*>(B+RegistrySlot);if(!registry)return out;
        struct {uint64_t type,a,b;uint32_t one,pad;} query{B+type,0,0,1,0};
        struct {int32_t count,capacity;uint64_t* data;} array{0,0,nullptr};
        reinterpret_cast<void(*)(uint64_t,void*,void*,uint32_t)>(B+RegistryQuery)(registry,&query,&array,1);
        for(int32_t i=0;i<array.count&&array.data;++i)out.push_back(array.data[i]);
        if(array.data)reinterpret_cast<void(*)(void*)>(B+game::Engine::Free)(array.data);
        return out;};
    a.paths=[objects=a.objects]{return objects(PatrolPathType);};
    a.findActor=[B](uint32_t id){const auto M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);
        return M?reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(B+game::GameActorManager::ActorById)(M,id):0;};
    a.reinforceSelected=[B,&s](uint64_t path,uint32_t n,uint64_t resource){
        return requestWarriors(s,B,reinterpret_cast<ReinforceFn>(B+Reinforce),reinterpret_cast<FreeFn>(B+game::Engine::Free),path,n,resource);};
    a.reinforce=[B](uint64_t path,uint32_t n){return request(reinterpret_cast<ReinforceFn>(B+Reinforce),reinterpret_cast<FreeFn>(B+game::Engine::Free),path,n);};
    a.move=[teleport](uint64_t actor,const Vec3& at,float yaw){mod::enemyposes::Place p;p.position=at;const float r=yaw*3.14159265f/180,c=std::cos(r),n=std::sin(r);p.rotation={c,-n,0,n,c,0,0,0,1};return teleport(actor,p);};
    a.release=[B](uint32_t id){const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);return M&&reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(B+ActorRelease)(M,&id);};
    a.erase=[B](uint64_t map,int32_t slot){reinterpret_cast<void(*)(uint64_t,int32_t)>(B+MapErase)(map,slot);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    return a;
#endif
}
WarriorApi nativeWarriors(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the warrior natives need the game (Windows)");
#else
    require(warriorProblems(s));
    if(get<uint64_t>(s,s.base+StreamManagerVtable+0x38)!=s.base+StreamRequest)throw std::runtime_error("the streaming manager's request slot changed");
    if(*reinterpret_cast<uint64_t*>(s.base+CollectionVtable)!=s.base+0x1906230)throw std::runtime_error("the object collection's vtable differs from the pinned image");
    if(get<uint64_t>(s,s.base+game::DSMuleGameActor::Vtable+0x100)!=s.base+MuleBodyCreate)throw std::runtime_error("the MULE actor's body creation slot changed");
    if(get<uint64_t>(s,s.base+StreamManagerVtable+0x18)!=s.base+StreamLink)throw std::runtime_error("the streaming manager's link slot changed");
    const mod::ImageBase B=s.base;WarriorApi a;const auto calls=collectionCalls(s);
    a.addRef=[](uint64_t object){__atomic_fetch_add(reinterpret_cast<uint32_t*>(object+RefCount),1u,__ATOMIC_SEQ_CST);};
    a.release=[B](uint64_t object){reinterpret_cast<void(*)(uint64_t)>(B+ObjectRelease)(object);};
    // A collection holding the unit resource, handed to the actor manager's handler as its file's load (or unload) does
    // (the catcher manager's handler passes its collection on the same way, 0x2a1cf47 / 0x2a27700).
    auto handle=[B,calls](uint64_t handler,uint64_t resource){
        const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);if(!M)return;
        Collection c{B+CollectionVtable,0,0,0,0,0};
        calls.add(&c,resource);
        calls.index(&c);
        try{reinterpret_cast<void(*)(uint64_t,Collection*)>(B+handler)(M,&c);}
        catch(...){calls.destroy(&c);throw;}
        calls.destroy(&c);};
    // The same for the weapon system: its handlers take the weapon and projectile parameters of a collection
    // (0x366b38b / 0x366b75a hand every loaded and removed collection to them).
    auto weapons=[B,calls](uint64_t handler,const std::vector<uint64_t>& objects){
        const uint64_t system=*reinterpret_cast<uint64_t*>(B+WeaponSystemSlot);if(!system||objects.empty())return;
        Collection c{B+CollectionVtable,0,0,0,0,0};
        for(const auto object:objects)calls.add(&c,object);
        calls.index(&c);
        try{reinterpret_cast<void(*)(uint64_t,Collection*)>(B+handler)(system,&c);}
        catch(...){calls.destroy(&c);throw;}
        calls.destroy(&c);};
    // A StreamingRef as its type's constructor 0x1dd55f0 makes it (a zeroed 16-byte handle from 0x1a0d9d0), in a
    // cell of the mod's own: linked to the object (mode 0), then requested as a unit's start requests its body.
    a.streamOpen=[B](uint64_t object)->uint64_t{
        const uint64_t manager=*reinterpret_cast<uint64_t*>(B+StreamManagerSlot);
        if(!manager||*reinterpret_cast<uint64_t*>(manager)!=B+StreamManagerVtable||!object)return 0;
        auto* handle=reinterpret_cast<uint64_t*>(reinterpret_cast<uint64_t(*)(size_t)>(B+StreamHandleAlloc)(0x10));
        if(!handle)return 0;
        handle[0]=handle[1]=0;auto* cell=new uint64_t(reinterpret_cast<uint64_t>(handle));
        reinterpret_cast<void(*)(uint64_t,uint64_t*,uint64_t,uint8_t)>(B+StreamLink)(manager,cell,object,0);
        reinterpret_cast<void(*)(uint64_t,uint64_t*,uint8_t)>(B+StreamRequest)(manager,cell,7);
        return reinterpret_cast<uint64_t>(cell);};
    a.streamClose=[B](uint64_t ref){if(!ref)return;
        auto* cell=reinterpret_cast<uint64_t*>(ref);
        if(*cell)reinterpret_cast<void(*)(uint64_t*)>(B+StreamRefDestroy)(cell);
        delete cell;};
    a.registerWeapons=[weapons](const std::vector<uint64_t>& objects){weapons(WeaponRegister,objects);};
    a.unregisterWeapons=[weapons](const std::vector<uint64_t>& objects){weapons(WeaponUnregister,objects);};
    a.list=[handle](uint64_t r){handle(ListUnits,r);};
    a.unlist=[handle](uint64_t r){handle(UnlistUnits,r);};
    if(buildsel::xbox(s))a.promote=[B](uint64_t actor){
        lodFinishXbox(reinterpret_cast<uint8_t*>(actor),[B](uint8_t* x){
            auto* vt=*reinterpret_cast<uint64_t**>(x);
            return reinterpret_cast<bool(*)(uint64_t,uint64_t)>(vt[0x100/8])(uint64_t(x),0);});};
    else a.promote=[B](uint64_t actor){reinterpret_cast<void(*)(uint64_t)>(B+LodFinish)(actor);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    // vt[+0x18](manager, ref, object, mode): links the reference to the object's stream entry; mode 0 requests nothing.
    a.link=[B](uint64_t ref,uint64_t object){
        const uint64_t manager=*reinterpret_cast<uint64_t*>(B+StreamManagerSlot);
        if(!manager||*reinterpret_cast<uint64_t*>(manager)!=B+StreamManagerVtable)return;
        reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(B+StreamLink)(manager,ref,object,0);};
    return a;
#endif
}
bool higgsPins(const discovery::Sampler& s,mod::ImageBase b){
#ifndef MUTANT_HIGGS_PINS
    if(!compareAll(s,higgsTable()).empty())return false;
    if(pinnedBuild(s)&&!compareAll(s,higgsSteamPins()).empty())return false;
    for(auto slot:{std::pair<uint64_t,uint64_t>{HiggsUnitVtable+0x28,HiggsInsert},{HiggsUnitVtable+0x130,0x2dc9f40},
        {HiggsActorVtable+0xb8,HiggsInit},{HiggsActorVtable+0xb0,0x2fc90d0},{HiggsActorVtable+0xe0,0x2ff0010},{HiggsActorVtable+0x10,0x22f8aa0},
        {HiggsActorVtable+0x48,0x2fc58e0},{HiggsActorVtable+0x50,0x2fdd890},{HiggsUnitVtable+0x100,0x18e9b10},
        {HiggsUnitVtable+0x30,0x2dcffb0},{HiggsUnitVtable+0x138,0x2dc9ed0},
        {HiggsResourceType+0x20,HiggsResourceCtor},{HiggsResourceType+0x28,HiggsResourceDtor}})
        if(get<uint64_t>(s,b+slot.first)!=b+slot.second)return false;
#else
    (void)s;(void)b;
#endif
    return true;
}
HiggsApi nativeHiggs(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("Higgs natives need Windows");
#else
    if(!higgsPins(s,s.base))throw std::runtime_error("Higgs native prologue/vtable pins differ");
    const auto b=s.base;HiggsApi a;a.resources=nativeWarriors(s);a.destroyBody=bodypool::native(s);
    a.find=[&s,b](uint32_t id){if(!higgsPins(s,b))throw std::runtime_error("Higgs lookup pins changed");
        const auto m=get<uint64_t>(s,b+game::GameActorManager::Slot);return m?reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(b+game::GameActorManager::ActorById)(m,id):0;};
    a.release=[&s,b](uint32_t id){if(!higgsPins(s,b))throw std::runtime_error("Higgs release pins changed");
        const auto m=get<uint64_t>(s,b+game::GameActorManager::Slot);return m&&reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(b+ActorRelease)(m,&id);};
    a.allocate=[&s,b](size_t n){if(!higgsPins(s,b))throw std::runtime_error("Higgs allocation pins changed");
        return reinterpret_cast<uint64_t(*)(uint64_t,size_t)>(b+GameRealloc)(0,n);};
    a.free=[&s,b](uint64_t p){if(!higgsPins(s,b))throw std::runtime_error("Higgs free pins changed");reinterpret_cast<void(*)(uint64_t)>(b+game::Engine::Free)(p);};
    a.insert=[&s,b](uint64_t unit,const Vec3& at,uint64_t locator,uint32_t serial,uint32_t& id){
        if(!higgsPins(s,b))throw std::runtime_error("Higgs insertion pins changed");
        for(auto rva:{0x7bf29b8u,0x7bf9a48u,uint32_t(game::MuleManager::Slot),uint32_t(game::DSGameState::Slot)})
            if(!get<uint64_t>(s,b+rva)||!imageObject(s,b,get<uint64_t>(s,b+rva)))throw std::runtime_error("Higgs initializer/update singleton missing");
        KeptWarrior k;k.resource=get<uint64_t>(s,unit+game::GameActorUnit::Resource);k.uuid=uuidAt(s,k.resource+game::BtUnitResource::Original);
        const auto p=higgsPool(s,b,k);higgsBody(s,b,k.resource);
        const auto* freeSlot=p.free();
        if(p.units.unit!=unit||!freeSlot||!finite(at))throw std::runtime_error("Higgs pool changed (no free actor) at native boundary");
        if(const auto why=bodypool::serialAvailable(s,freeSlot->id,serial);!why.empty())throw std::runtime_error("Higgs serial invalid at native boundary: "+why);
        alignas(16) std::array<uint8_t,0x58> setup{};
        std::memcpy(setup.data(),&serial,4);std::memcpy(setup.data()+8,at.data(),24);
        const float rotation[9]={1,0,0,0,1,0,0,0,1};std::memcpy(setup.data()+0x20,rotation,36);
        // +0x48 the actor's own counted locator (higgsat made it), or null; +0x50 = 0.
        std::memcpy(setup.data()+0x48,&locator,8);
        return reinterpret_cast<bool(*)(uint64_t,const void*,uint32_t*)>(b+HiggsInsert)(unit,setup.data(),&id);};
    // One private DSHiggsGameActorUnitResource clone per Higgs (0x19f4830 + 0x4cac490, ctor 0x2faa840): pool 1,
    // IsDefaultUnit 0, unique ObjectUUID (+0x8) and OriginalUUID (+0x40), its own StreamingRef (+0x38) linked and
    // requested at level 8 to Higgs's loaded body data (never memcpy'd from the template).
    {auto wa=a.resources;
     a.cloneUnit=[&s,b,wa](uint64_t source,uint64_t body)->uint64_t{
         if(!higgsPins(s,b))throw std::runtime_error("Higgs clone pins changed");
         const uint64_t sm=get<uint64_t>(s,b+StreamManagerSlot);
         if(!sm||get<uint64_t>(s,sm)!=b+StreamManagerVtable||!source||!body)return 0;
         const uint64_t r=reinterpret_cast<uint64_t(*)(uint64_t)>(b+0x19f4830)(b+HiggsResourceType);if(!r)return 0;
         wa.addRef(r);
         try{
             // "higgsunt" and the new object's own address: unique among live objects, also after a hot reload
             // (a counter restarts there while units listed before it still carry its UUIDs).
             std::array<uint8_t,16> id{{0x68,0x69,0x67,0x67,0x73,0x75,0x6e,0x74}};std::memcpy(id.data()+8,&r,8);
             wa.poke(r+8,id.data(),16);wa.poke(r+game::BtUnitResource::Original,id.data(),16);
             const uint32_t one=1,impostors=get<uint32_t>(s,source+0x28),initial=get<uint32_t>(s,source+0x2c);
             const uint8_t noDefault=0;
             wa.poke(r+0x20,&one,4);wa.poke(r+0x24,&one,4);wa.poke(r+0x28,&impostors,4);wa.poke(r+0x2c,&initial,4);
             wa.poke(r+ResourceDefault,&noDefault,1);
             wa.link(r+BodyStream,body);
             reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t)>(b+StreamRequest)(sm,r+BodyStream,8);
             return r;
         }catch(...){wa.release(r);throw;}};
     a.destroyUnit=[wa](uint64_t r){if(r)wa.release(r);};}
    // His own locator: the type factory 0x19f4830 with DSHiggsGameActorLocator (descriptor 0x4cac610, constructor
    // 0x2faaec0 in its +0x20), counted once (the mod's reference), a new id in +0x8 and +0x88, the place, the config.
    if(get<uint64_t>(s,b+0x4cac610+0x20)==b+0x2faaec0){
         auto wa=a.resources;
         a.locator=[b,wa](const Vec3& at,uint64_t config)->uint64_t{
             static uint64_t serial=0;std::array<uint8_t,16> id{{0x68,0x75,0x6d,0x61,0x6e,0x6c,0x6f,0x63}};const uint64_t n=++serial;std::memcpy(id.data()+8,&n,8);
             const uint64_t p=reinterpret_cast<uint64_t(*)(uint64_t)>(b+0x19f4830)(b+0x4cac610);if(!p)return 0;
             wa.addRef(p);wa.poke(p+8,id.data(),16);wa.poke(p+LocatorOriginal,id.data(),16);wa.poke(p+LocatorPlace,at.data(),24);
             wa.addRef(config);wa.poke(p+HiggsLocatorConfigSlot,&config,8);
             const uint32_t none=game::GameActor::NoActor;wa.poke(p+LocatorActorId,&none,4);return p;};
         a.destroyLocator=[wa](uint64_t p){wa.release(p);};}
    return a;
#endif
}

MissionApi nativeMissions(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the mission natives need the game (Windows)");
#else
    require(missionProblems(s));
    const mod::ImageBase B=s.base;MissionApi a;
    auto S=[B]{return *reinterpret_cast<uint64_t*>(B+game::DSMissionSystem::Slot);};
    a.lookup=[B,S](uint32_t id){const uint64_t s_=S();return s_?reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint8_t)>(B+MissionLookup)(missionRecords(B,s_),uint64_t(id),0xff):0;};
    a.canStart=[B,S](uint32_t id,bool flag){const uint64_t s_=S();return s_&&reinterpret_cast<bool(*)(uint64_t,uint64_t,bool)>(B+MissionCanStart)(s_,uint64_t(id),flag);};
    a.busy=[B,S](uint32_t id){const uint64_t s_=S();return s_&&reinterpret_cast<bool(*)(uint64_t,uint64_t)>(B+MissionBusy)(s_,uint64_t(id));};
    a.replayId=[B](uint32_t id){return reinterpret_cast<bool(*)(uint64_t)>(B+0x33cb020)(uint64_t(id));};
    a.reset=[B](uint64_t rec){reinterpret_cast<void(*)(uint64_t)>(B+MissionReset)(rec);};
    a.start=[B,S](uint32_t id){mod::ordergate::Bypass own;const uint64_t s_=S();if(s_)reinterpret_cast<void(*)(uint64_t,uint64_t,uint8_t,uint8_t)>(B+MissionStartCall)(s_,uint64_t(id),0,0);};
    a.replayRuns=[B,S]{const uint64_t s_=S();return s_?(reinterpret_cast<bool(*)(uint64_t,uint8_t)>(B+MissionFact)(s_,12)?1:0):-1;};
    return a;
#endif
}
FactApi nativeFacts(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the fact natives need the game (Windows)");
#else
    require(factProblems(s));
    const mod::ImageBase B=s.base;FactApi a;
    a.get=[B](uint64_t fact){const uint64_t db=*reinterpret_cast<uint64_t*>(B+game::FactDatabase::Slot);
        return db&&reinterpret_cast<bool(*)(uint64_t,uint64_t,uint64_t)>(B+FactGet)(db,B+FactContext,fact);};
    a.set=[B](uint64_t fact,bool v){const uint64_t db=*reinterpret_cast<uint64_t*>(B+game::FactDatabase::Slot);
        if(db)reinterpret_cast<void(*)(uint64_t,uint64_t,uint64_t,uint8_t)>(B+FactSet)(db,B+FactContext,fact,v?1:0);};
    return a;
#endif
}
FarApi nativeFar(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the far-fight natives need the game (Windows)");
#else
    check(s,farPins());
    if(buildsel::xbox(s))check(s,warriorXboxPins());else check(s,warriorSteamPins());   // the collection helpers it builds its call with
    if(*reinterpret_cast<uint64_t*>(s.base+CollectionVtable)!=s.base+0x1906230)throw std::runtime_error("the object collection's vtable differs from the pinned image");
    if(get<uint64_t>(s,s.base+game::DSCatcherGameActorUnit::Vtable+0x38)!=s.base+0x19be0d0)throw std::runtime_error("catcher unit kind vtable changed");
    const mod::ImageBase B=s.base;FarApi a;const auto calls=collectionCalls(s);
    a.findActor=[B](uint32_t id){const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);return M?reinterpret_cast<uint64_t(*)(uint64_t,uint32_t)>(B+game::GameActorManager::ActorById)(M,id):0;};
    a.releaseActor=[B](uint32_t id){const uint64_t M=*reinterpret_cast<uint64_t*>(B+game::GameActorManager::Slot);return M&&reinterpret_cast<bool(*)(uint64_t,const uint32_t*)>(B+ActorRelease)(M,&id);};
    a.addRef=[](uint64_t object){__atomic_fetch_add(reinterpret_cast<uint32_t*>(object+RefCount),1u,__ATOMIC_SEQ_CST);};
    a.release=[B](uint64_t object){reinterpret_cast<void(*)(uint64_t)>(B+ObjectRelease)(object);};
    // A collection holding the territory, handed to the catcher manager's handler as its file's load (or unload) does.
    auto handle=[B,calls](uint64_t handler,uint64_t territory){
        const uint64_t C=*reinterpret_cast<uint64_t*>(B+game::DSCatcherManager::Slot);if(!C)return;
        Collection c{B+CollectionVtable,0,0,0,0,0};
        calls.add(&c,territory);
        calls.index(&c);
        try{reinterpret_cast<void(*)(uint64_t,Collection*)>(B+handler)(C,&c);}
        catch(...){calls.destroy(&c);throw;}
        calls.destroy(&c);};
    a.list=[handle](uint64_t t){handle(game::CatcherNative::List,t);};
    a.unlist=[handle](uint64_t t){handle(game::CatcherNative::Unlist,t);};
    // One spawn-point group of one point, the manager's group array swapped for a copy with it for the call. Nothing of
    // the game's is allocated or freed here; the game reads a group's name hash, count and points, and a point's transform
    // and radius only (0x2e69c10, 0x2a01b00, 0x2a0db30).
    struct Added{uint64_t manager=0,oldArray=0;int32_t oldCount=0;std::vector<uint64_t> array;alignas(16) uint8_t group[GroupSize]{},point[PointSize]{},name[32]{};uint64_t points[1]{};};
    auto added=std::make_shared<std::optional<Added>>();
    a.addPoint=[B,added](const Vec3& at){
        const uint64_t Q=*reinterpret_cast<uint64_t*>(B+SpawnPointManagerSlot);if(!Q||*added)return;
        added->emplace();Added& x=**added;x.manager=Q;
        // The name String: text at +0x10, its hash cached 0xc before it, length 0.
        const uint32_t hash=SpawnPointKey;std::memcpy(x.name+4,&hash,4);
        const uint64_t text=uint64_t(x.name+0x10);std::memcpy(x.group+GroupName,&text,8);
        std::memcpy(x.point+PointPosition,at.data(),24);const float identity[9]={1,0,0,0,1,0,0,0,1};std::memcpy(x.point+PointRotation,identity,36);
        x.points[0]=uint64_t(x.point);const int32_t one=1;std::memcpy(x.group+GroupPoints,&one,4);std::memcpy(x.group+GroupPoints+4,&one,4);
        const uint64_t pts=uint64_t(x.points);std::memcpy(x.group+GroupPointArray,&pts,8);
        x.oldCount=*reinterpret_cast<int32_t*>(Q+GroupCount);x.oldArray=*reinterpret_cast<uint64_t*>(Q+GroupArray);
        x.array.assign(reinterpret_cast<uint64_t*>(x.oldArray),reinterpret_cast<uint64_t*>(x.oldArray)+std::max(x.oldCount,0));
        x.array.push_back(uint64_t(x.group));
        *reinterpret_cast<uint64_t*>(Q+GroupArray)=uint64_t(x.array.data());*reinterpret_cast<int32_t*>(Q+GroupCount)=int32_t(x.array.size());};
    a.removePoint=[added]{
        if(!*added)return;
        Added& x=**added;
        *reinterpret_cast<uint64_t*>(x.manager+GroupArray)=x.oldArray;*reinterpret_cast<int32_t*>(x.manager+GroupCount)=x.oldCount;
        added->reset();};
    // One stand-in scene record at a time (a far fight's territory holds it until catcherfar_drop): zeroed, the place and
    // the radius where 0x29fb820's null path would read them.
    a.standIn=[](const Vec3& at,float radius)->uint64_t{
        alignas(16) static uint8_t record[StandInSize];
        std::memset(record,0,sizeof record);std::memcpy(record+SceneRecordPosition,at.data(),24);std::memcpy(record+SceneRecordRadius,&radius,4);
        return uint64_t(record);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    // ghostkeep's copy: pages of the mod's own (zeroed), given back whole (its bytes are not touched).
    a.allocate=[](size_t n)->uint64_t{return uint64_t(codepatch::dataPages(n));};
    a.freeCopy=[](uint64_t at){if(at)codepatch::releasePages(reinterpret_cast<void*>(at));};
    return a;
#endif
}
HoldApi nativeHold(discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("the hold natives need the game (Windows)");
#else
    require(holdProblems(s));
    if(get<uint64_t>(s,s.base+multiboss::MoveHelperClass)!=s.base+0x29f9960||get<uint64_t>(s,s.base+multiboss::MoveHelperClass+8)!=s.base+0x2a0e010)
        throw std::runtime_error("the titan move helper's vtable differs from the pinned image");
    // The routes: memory of the mod's own, never freed, and not the DLL's image, so it stays mapped after a lab reload
    // unloads the DLL (a helper's destructor unlinks itself from it at any time; a live titan reads it every update).
    static const uint64_t routes=uint64_t(codepatch::dataPages(HoldBlocks*HoldBlockSize));
    if(!routes)throw std::runtime_error("no memory for the hold routes");
    const mod::ImageBase B=s.base;HoldApi a;a.blocks=routes;
    a.weakSet=[B](uint64_t ref,uint64_t target){   // as the helper's init 0x2a0e010 does it
        reinterpret_cast<void(*)(uint64_t)>(B+WeakUnlink)(ref);
        *reinterpret_cast<uint64_t*>(ref)=target;
        reinterpret_cast<void(*)(uint64_t)>(B+WeakLink)(ref);};
    a.poke=[](uint64_t at,const void* from,size_t n){std::memcpy(reinterpret_cast<void*>(at),from,n);};
    return a;
#endif
}
}
