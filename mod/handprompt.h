#pragma once
// The hand-over's next key action in the native HUD. Selection and lifecycle are game-free;
// hudrow owns the checked native calls. A refusal never disables hand-over.
#include "handover.h"
#include "hudrow.h"
namespace mod::handprompt {
enum class Kind:uint8_t {None,Giver,Taker,Withdraw};
struct Decision {
    Kind kind=Kind::None;std::string name,why;std::u16string heading,action;
};
// source 1 or 2 is a keyboard (hudrow::keyboardSource); none, unknown (7) and controllers have no H prompt.
Decision decide(const handover::Desk&,const handover::Choice&,const std::vector<handover::Near>&,
                const std::array<double,3>& here,uint8_t source,bool keyOwned=true);
std::optional<unsigned> caseCount(const std::optional<carry::Summary>&);
hudrow::RowRequest request(const Decision&,uint32_t generation);
class Prompt {
public:
    void bind(hudrow::RowHook h){hook_=std::move(h);}
    std::vector<std::string> tick(bool on,const Decision&,const hudrow::RowPicture&,uint64_t nowMs);
    std::vector<std::string> stop(const std::string& why,uint64_t nowMs);
    bool showing() const {return showing_;}
    const std::string& lastRefusal() const {return refusal_;}
    hudrow::RowBoard& board(){return board_;}
private:
    hudrow::RowHook hook_;hudrow::RowBoard board_;bool installed_=false,showing_=false,waiting_=false,cleanupPending_=false;
    uint64_t world_=0,lastReminder_=0;uint32_t gen_=0;Decision wanted_;
    std::string state_,refusal_;
    std::vector<std::string> report(const std::string&,uint64_t);
};
}
