#include "../common/ownkeys.h"
#include "handprompt.h"
#include "nametag.h"
#include <algorithm>
#include <exception>
namespace mod::handprompt {
namespace {
// All player-facing English for this prompt. Names use the mod's existing UTF-8 sanitation.
struct Words {const char* log;const char16_t* prefix;const char16_t* action;};
constexpr struct {Words rows[4];const char16_t *countPrefix,*countSuffix,*countOne,*anonymous;} english={
    {{"none",u"",u""},{"giver",u"",u"Hand Over Cargo"},{"taker",u"Cargo from ",u"Take Cargo"},
     {"withdraw",u"Offered to ",u"Take Back"}},u" · ",u" cases",u" case",u"A player"};
}
std::optional<unsigned> caseCount(const std::optional<carry::Summary>& summary){
    if(!summary)return std::nullopt;
#ifndef MUTANT_HANDPROMPT_COUNT_BOUND
    if(summary->size()>=carry::MaxEntries)return std::nullopt;
#endif
    unsigned n=0;for(const auto& entry:*summary)n+=entry.count;return n;
}
Decision decide(const handover::Desk& desk,const handover::Choice& choice,const std::vector<handover::Near>& near,
                const std::array<double,3>& here,uint8_t source,bool keyOwned){
    Decision d;
#ifndef MUTANT_HANDPROMPT_INPUT
    if(!hudrow::keyboardSource(source)){d.why="input source is "+std::to_string(source)+(source==hudrow::SourceNone?" (none)":source==0?" (no device)":" (a controller)")+", not a keyboard (1 or 2)";return d;}
#else
    (void)source;
#endif
#ifndef MUTANT_HANDPROMPT_OWNER
    if(!keyOwned){d.why="H belongs to another action";return d;}
#else
    (void)keyOwned;
#endif
    const auto target=handover::nearest(here,near);
    const auto next=desk.selection(choice,target);
    switch(next.action){
    case handover::KeyAction::Accept:d.kind=Kind::Taker;break;
    case handover::KeyAction::Withdraw:d.kind=Kind::Withdraw;break;
    case handover::KeyAction::Offer:d.kind=Kind::Giver;break;
    case handover::KeyAction::Waiting:d.why="offer is on its way";return d;
    case handover::KeyAction::NoCargo:d.why="no eligible cargo";return d;
    case handover::KeyAction::NoTarget:d.why="nobody within reach";return d;
    }
    d.name=next.name;
    const auto& w=english.rows[unsigned(d.kind)];auto name=nametag::fromUtf8(d.name);
    d.heading=w.prefix;d.heading+=name.empty()?english.anonymous:name;d.action=w.action;
#ifndef MUTANT_HANDPROMPT_COUNT
    if(d.kind==Kind::Giver&&target&&target->cases){
        const auto n=std::to_string(*target->cases);d.heading+=english.countPrefix;
        d.heading.append(n.begin(),n.end());d.heading+=*target->cases==1?english.countOne:english.countSuffix;
    }
#endif
    return d;
}
hudrow::RowRequest request(const Decision& d,uint32_t generation){
    hudrow::RowRequest r;r.gen=generation;if(d.kind==Kind::None)return r;
    r.on=true;r.label=9;r.function=0xf3;r.vk=common::ownkeys::physical(handover::Key);r.details=true;
    r.detail.label=9;r.detail.function=0xf3;
#ifndef MUTANT_HANDPROMPT_HEADING
    r.detail.glyphOff=true;
#endif
    r.keyboardOnly=true;r.strict=true;
    std::copy_n(d.action.begin(),std::min(d.action.size(),hudrow::MaxRowText),r.text.begin());
    std::copy_n(d.heading.begin(),std::min(d.heading.size(),hudrow::MaxRowText),r.detail.text.begin());
    return r;
}
std::vector<std::string> Prompt::report(const std::string& state,uint64_t now){
    if(state!=state_){state_=state;lastReminder_=now;return {"HANDPROMPT shows "+state};}
#ifndef MUTANT_HANDPROMPT_REMIND
    if(waiting_&&!refusal_.empty()&&now-lastReminder_>=60000){lastReminder_=now;return {"HANDPROMPT still not drawn: "+refusal_};}
#endif
    return {};
}
std::vector<std::string> Prompt::stop(const std::string& why,uint64_t now){
    board_.publish(hudrow::RowRequest{});board_.publish(hudrow::RowPicture{});
    showing_=false;
#ifndef MUTANT_HANDPROMPT_STOP
    try{if(installed_&&hook_.uninstall)hook_.uninstall();}
    catch(const std::exception& e){
        cleanupPending_=true;waiting_=true;refusal_=std::string("HUD cleanup refused: ")+e.what();
        return report("none: "+refusal_,now);
    }
#endif
    installed_=false;world_=0;waiting_=false;cleanupPending_=false;wanted_=Decision{};
    board_.reports();hudrow::RowEvent e;while(board_.pop(e)){}
    return report("none: "+why,now);
}
std::vector<std::string> Prompt::tick(bool on,const Decision& d,const hudrow::RowPicture& picture,uint64_t now){
    if(cleanupPending_)return stop("cleanup completed",now);
    if(!on)return stop("disabled",now);
    if(!picture.play||!picture.world)return stop("not in play",now);
#ifndef MUTANT_HANDPROMPT_WORLD
    if(world_&&world_!=picture.world)return stop("world changed",now);
#endif
    if(d.kind==Kind::None)return stop(d.why,now);
    if(!installed_){
        const auto why=hook_.install?hook_.install(board_):(hook_.unavailable.empty()?"HUD hook unavailable":hook_.unavailable);
        if(!why.empty()){refusal_=why;showing_=false;waiting_=true;return report("none: "+why,now);}
        installed_=true;world_=picture.world;
    }
    if(wanted_.kind!=d.kind||wanted_.name!=d.name||wanted_.heading!=d.heading||wanted_.action!=d.action){
        wanted_=d;board_.publish(request(d,++gen_));showing_=false;
    }
    board_.publish(picture);
    // Both callbacks update appearance. Old event-ring diagnostics must not overrule a newer renderer result.
    std::string why;hudrow::RowEvent e;while(board_.pop(e)){}
    board_.reports();
    const auto a=board_.appearance();
    if(a.gen==gen_){if(!a.refusal.empty())why=a.refusal;showing_=a.showing&&why.empty();}
    else showing_=false;
    if(!showing_){
        if(why.empty())why="waiting for native HUD";
        refusal_=why;waiting_=true;return report("none: "+why,now);
    }
    refusal_.clear();waiting_=false;return report(std::string(english.rows[unsigned(d.kind)].log)+" "+d.name,now);
}
}
