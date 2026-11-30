#pragma once
// Read-only diagnostics for build 13300582. Roots and field evidence: game_offsets.md, "Cutscenes".
#include "ui.h"
#include <optional>
namespace mod::cutscene {
constexpr uint64_t Module=0x7be6318,ModuleClass=0x3d5ca18,Movie=0x880,MovieClass=0x3d5c9e8,MovieResourceClass=0x3f16f50;
constexpr uint64_t CurrentRequest=0x7c26e18,QueuedRequest=0x7c26e20,MoviePause=0x7c33c60;
constexpr uint64_t Master=0x7bd21c0,SequenceClass=0x3d293d8,SequenceResourceClass=0x3d270e8;
constexpr uint64_t SkipEventClass=0x3efd6d0,SkipResourceClass=0x3efb4c8;
constexpr uint64_t Ui=0x7c00128,UiClass=0x3e37280,SkipClass=0x3e94640,DemoClass=0x3e6b060,Consumed=0x7be630a;
constexpr uint64_t MovieFunctionClass=0x3e90408,MovieTagClass=0x3f21ea8;
constexpr uint64_t PageClass=0x3bc3c68;
constexpr unsigned MaxName=160,MaxSequences=64,MaxChildren=64,MaxEvents=512,MaxPolicies=64,MaxTags=8192;
constexpr uint64_t SceneMask=ui::CutsceneMask|ui::bit(49);
struct Identity {uint64_t address=0;bool known=false;std::array<uint8_t,16> uuid{};std::optional<uint32_t> hash;std::string name;};
struct Sequence {
    uint64_t address=0;Identity resource;std::optional<uint64_t> parent;std::optional<uint8_t> playing,a01,a02;
    std::optional<int32_t> frame,end,pause; // pause cache: 0 unknown, 1 paused, 2 running; flags also contribute
};
struct SkipPolicy {uint64_t event=0,sequence=0;Identity resource;std::optional<int32_t> behavior,start,stop;
    std::optional<uint64_t> autoFact;std::optional<uint8_t> confirmation,disabled,loading,fade,context;};
struct Fast {uint64_t skip=0;std::optional<uint8_t> bits,demo,done,consumed;};
struct State {
    ui::State ui;Fast fast;Identity requested,current,queued,menuMovie;std::optional<int32_t> moviePause;
    std::optional<uint8_t> stopMovie;std::optional<uint64_t> master;
    std::vector<Sequence> sequences;std::vector<SkipPolicy> policies;
    bool sequencesComplete=true,eventsComplete=true,tagsComplete=true;
};
Fast readFast(const discovery::Sampler&);
State read(const discovery::Sampler&);
std::string describe(const State&);
enum class Callback {Tick,Frame};
// No reads, clocks or strings when off. All state belongs to the existing serialized game callbacks.
class Watch {
public:
    static constexpr uint64_t Every=100,Heartbeat=1000;
    bool command(const std::string& text,const std::string& stamp);
    bool enabled() const {return on_||once_;}
    std::string sample(const discovery::Sampler&,uint64_t now,Callback);
private:
    bool on_=false,once_=false,looked_=false,logged_=false,scene_=false;
    uint64_t lookedAt_=0,loggedAt_=0,callbacks_=0,edge_=0,rise_=0,span_=0,gap_=0;
    bool pending_=false;Fast previous_;
    std::array<std::optional<uint64_t>,2> last_{};std::array<uint64_t,2> gaps_{},counts_{};
    std::optional<uint64_t> lastAny_;
    std::string text_;
};
}
