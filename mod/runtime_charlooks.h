#pragma once
// The state of the looks on character bodies (charlooks.h, docs/design/character-choice.md stage 8): read only by
// mod_runtime_charlooks.cpp. Game thread.
#include "runtime.h"
#include "charlooks.h"
#include "charbody.h"
#include "looks.h"
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::CharLooksState {
    // This porter: the reads checked once, the last known skeleton type, what was said, the lab's stand-ins (puppet.looks).
    bool readsTried=false,readsOk=false;mod::charlooks::ExoReader exo;std::string told;
    std::optional<mod::charlooks::Exo> labExo;std::optional<mod::charlooks::Hood> labHood;std::filesystem::path command;
    // The other players' character bodies this tick: plan, body, character.
    std::map<uint64_t,mod::charlooks::BodyPlan> plans;std::map<uint64_t,uint64_t> bodyOf;std::map<uint64_t,uint8_t> idOf;
    std::map<uint64_t,mod::looks::Looks> sent;   // what each player sent (the carrier's tint)
    // Dressing: the bodies (colour, head items) and the carriers (the exos tint), each with the looks calls.
    std::unique_ptr<mod::looks::Api> api;bool apiTried=false;
    mod::looks::Dressers bodies,carriers;uint64_t dressAt=0;
    // The carriers and their game side (a spawner of their own, the part calls).
    std::unique_ptr<mod::charlooks::Carriers> carrierSet;bool carriersTried=false;
    std::shared_ptr<mod::charbody::Api> spawn;std::shared_ptr<mod::charlooks::PartsApi> parts;
    struct Posed {uint64_t model=0,bodyModel=0;float ratio=0;bool latched=false;};
    std::map<uint64_t,Posed> posed;std::map<uint64_t,uint64_t> carrierOf;   // carrier entity -> its hook registration; player -> posed carrier
    // Head items we hid on covered bodies (copy -> body), and the head heights of the tags (body -> height, read time).
    std::map<uint64_t,uint64_t> hidden;std::set<uint64_t> headsTold;   // headsTold: bodies and copies whose head items were said once
    struct Head {mod::charlooks::HeadHeight height;std::optional<double> z;uint64_t at=0;bool told=false;};
    std::map<uint64_t,Head> heads;
    std::map<uint64_t,uint8_t> tagIdOf;   // body -> character, for the tag's height (filled by charTagBody, looks on or off)
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
