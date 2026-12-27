#pragma once
// The state of the self view (selfview.h, docs/design/character-choice.md stage 9): read only by mod_runtime_selfview.cpp (and
// restoreHooks through selfViewDrop). Game thread.
#include "runtime.h"
#include "charbody.h"
#include "charpose.h"
#include "selfview.h"
#include <memory>
#include <optional>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::SelfViewState {
    static constexpr uint64_t Key=0;                            // the self body's slot in its Bodies and Poser (not a player id)
    bool started=false;uint8_t pick=0;                          // this player's own pick under the server's rule, taken once
    std::optional<mod::selfview::Api> api;bool apiTried=false;  // the mask and the reads (nativeApi); none: no self view in this game
    std::unique_ptr<mod::charbody::Bodies> bodies;bool bodiesTried=false;
    std::unique_ptr<mod::charpose::Poser> poser;
    uint64_t porter=0;                                          // the porter of the last tick (its change is a new world)
    uint64_t masked=0;bool everSet=false;                       // the porter whose mask has our bit (0: none), and whether we ever set it
    bool onSam=false;                                           // the body was placed on the porter and visible last tick
    uint64_t poseEntity=0;                                      // the body whose pose is on the board (cleared when another takes its place)
    mod::selfview::Gate gate;mod::selfview::Ready ready;mod::selfview::ThrowGuard guard;
    uint64_t samSkeleton=0;std::vector<std::string> samNames;   // the porter's skeleton and joint names (the pose's layout)
    // What the log says: changes, and a line every StatsMs while the self view is wanted.
    mod::selfview::Why told=mod::selfview::Why::Off;bool toldShown=false,toldHook=false;uint64_t statsAt=0;
    uint64_t sets=0,clears=0,repairs=0,shows=0,published=0,unreadable=0,trips=0,lost=0;
    bool camNear=false;uint64_t camNears=0;                     // the camera is inside the body (selfview.h cameraNear): the body is under the ground; times it went
    // Between the ticks (selfViewFrame): what the last tick left standing, and the backpack copy's place against the body (for its cases).
    bool armed=false;uint64_t tickAt=0;std::optional<mod::puppet::Transform> packRel;
    uint64_t rateEntity=0;                                      // the body whose update rate was set
    uint64_t frames=0,followed=0;double frameGap=0,frameGapMax=0;   // since the last stats line: frames seen, followed, body-to-Sam distance on screen (metres, sum and largest)
    double gapMax=0;                                            // the largest body-to-Sam distance read at the tick (metres) since the last stats line
};
// The pose of `source` as his model made it last (the porter, or the figure of the cargo menu) on the board for body `e`, which has his layout.
void selfPose(Runtime&,uint64_t source,uint64_t e,mod::charpose::Player&);
std::unique_ptr<mod::charpose::Poser> selfPoser(Runtime&,const char* tag);
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
