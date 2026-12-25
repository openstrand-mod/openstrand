#include "cues.h"
#include <algorithm>
namespace mod::cues {
void Box::want(bool on,uint64_t now){
    if(on){on_=true;offAt_=0;
        for(auto& s:Sounds){auto& o=all_[size_t(s.cue)];if(o.file||o.failed)continue;
            gamefile::Uuid u{};std::string why;o.file=gamefile::parseUuid(s.uuid,u)?api_.files.open(s.file,u,why):0;if(!o.file){o.failed=true;if(why_.empty())why_=std::string(s.file)+": "+why;}}
        return;}
    if(on_&&!offAt_)offAt_=now;}
bool Box::idle() const {for(auto& o:all_)if(o.file)return false;return plays_.empty();}
size_t Box::here() const {size_t n=0;for(auto& o:all_)n+=o.object!=0;return n;}
bool Box::play(Cue c,const std::array<double,3>& at,uint64_t now){
    auto& o=all_[size_t(c)];if(!o.object||plays_.size()>=Together||(o.last&&now<o.last+SameMs))return false;
    const uint64_t i=api_.play(o.object,at);if(!i)return false;
    o.last=now;plays_.push_back({i,now,c,false});return true;}
void Box::stop(Cue c,unsigned ms){for(auto& p:plays_)if(p.cue==c)api_.stop(p.instance,ms);}
void Box::step(uint64_t now){
    for(size_t i=0;i<Count;++i){auto& o=all_[i];if(!o.file||o.failed)continue;   // looked at every time: a file that went is no pointer to play
        std::string why;o.object=api_.files.object(o.file,why);if(!o.object&&!why.empty()){o.failed=true;api_.files.close(o.file);o.file=0;if(why_.empty())why_=std::string(Sounds[i].file)+": "+why;}}
    for(size_t i=0;i<plays_.size();){auto& p=plays_[i];const bool plays=api_.playing(p.instance);p.seen|=plays;
#ifndef MUTANT_CUES_CUT
        const bool over=now>=p.since+uint64_t(of(p.cue).longest)*1000||(!plays&&(p.seen||now>=p.since+BeginMs));   // it takes a moment to begin
#else
        const bool over=!plays;
#endif
        if(!over){++i;continue;}
        if(plays)api_.stop(p.instance,300);
        api_.destroy(p.instance);plays_.erase(plays_.begin()+long(i));}
#ifndef MUTANT_CUES_KEPT
    if(offAt_&&now>=offAt_+LetGoMs&&plays_.empty()){for(auto& o:all_){if(o.file)api_.files.close(o.file);o=One();}offAt_=0;on_=false;}
#endif
}
Api nativeApi(const discovery::Sampler& s){
    Api a;a.files=gamefile::native(s);const auto m=music::nativeApi(s);a.play=m.play;a.playing=m.playing;a.stop=m.stop;a.destroy=m.destroy;return a;}
}
