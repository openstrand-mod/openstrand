#pragma once
// The two boss damage appliers (Cliff 0x2fb6fb0, Higgs 0x2fea2e0), detoured: while a boss copy is frozen to follow the owner's boss,
// the local damage its game would apply to the copy is dropped and the hit is captured to go to the owner instead (a visitor's hit
// must not hurt a copy that is only a picture). A copy that is not watched is untouched: the call goes on to the game's code.
// Pins and patch use codepins.h / codepatch.h (docs/design/hot-reload.md). Static only; Windows.
#include "bossmirror_rules.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <vector>
namespace mod::bossmirror::hook {
struct Captured {
    Kind kind=Kind::Cliff;
    uint16_t attack=0;
    float amount=0;                        // the life damage the applier would have taken, capped at the gate's most
    bool hasPoint=false;
    std::array<float,3> point{};           // world, game axes (the hit point of the entry), when it has one
};
// Install both detours (throws when this build differs); idempotent. uninstall() puts the code back.
void install(discovery::Sampler&);
void uninstall();
bool installed();
// Watch the copy whose actor is `actor` (0: none): its damage is dropped and captured. One per kind.
void watch(Kind,uint64_t actor);
// What was captured since the last call (oldest first); at most 64 are kept.
std::vector<Captured> take();
uint64_t dropped();                        // calls dropped for a watched copy
}
