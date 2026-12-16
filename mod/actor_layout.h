#pragma once
// Reads of a game actor's entity, a class name by the game's reflection and an AI's state, shared by the shipped enemy
// code (the enemy authority's animation, hit and pose glue, the gazer authority) and the lab instruments (btprobe,
// the live matrix, the write watch). Guarded reads only: nothing of the game is called.
//
//   actor +0x68 -> the body's entity as a weak pointer (less WeakPtrRTTITarget::Bias);
//   vtable slot 0 of a reflected class is `lea rax,[rip+desc]; ret`, desc+0x40 its name;
//   entity components -> the AI component (DSAIIndividualComponent or its base AIIndividualComponent) -> +0x50 the
//   DSAIIndividual: alert level +0x2d70, wanted level +0x2d74, current target +0x2dd0.
#include "gamelayout.h"
#include "discovery.h"
#include <cstdint>
#include <optional>
#include <string>
namespace mod::actorlayout {
constexpr uint64_t EntityAiObject=0x170;   // the object an AI names an entity by (its threat records, its target)
constexpr uint64_t ComponentOwner=game::EntityComponent::Owner;
constexpr uint64_t AiAlert=game::DSAIIndividual::Alert,AiWanted=0x2d74,AiTarget=game::DSAIIndividual::Target;
constexpr uint32_t MaxComponents=64,MaxName=64;
constexpr uint64_t ImageSpan=0x10000000;

// An actor's entity: *(actor+0x68) less 0x20, or 0 when that does not read as a pointer.
uint64_t actorEntity(const discovery::Sampler&,uint64_t actor);
// The class name of an object by its vtable, as the game's reflection gives it; nothing when the vtable, its getter or
// the descriptor is outside the image, slot 0 is not the getter, or the name is not an identifier.
std::optional<std::string> className(const discovery::Sampler&,mod::ImageBase base,uint64_t vtable);

// The AI of an entity: its first AI component (either class), the AI at +0x50, and three fields of it.
struct AiState {
    std::optional<uint64_t> component,ai;
    std::optional<int32_t> alert,wanted;
    std::optional<uint64_t> target;
};
AiState aiState(const discovery::Sampler&,mod::ImageBase base,uint64_t entity);
}
