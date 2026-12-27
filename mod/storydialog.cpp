#include "storydialog.h"
#include <algorithm>
namespace mod::storydialog {
std::u16string wide(const std::string& s){
    std::u16string out;
    for(size_t i=0;i<s.size();){
        const unsigned char c=static_cast<unsigned char>(s[i]);
        uint32_t cp=c;size_t n=1;
        if(c>=0xf0&&i+3<s.size()){cp=(c&7u)<<18|(s[i+1]&0x3fu)<<12|(s[i+2]&0x3fu)<<6|(s[i+3]&0x3fu);n=4;}
        else if(c>=0xe0&&i+2<s.size()){cp=(c&15u)<<12|(s[i+1]&0x3fu)<<6|(s[i+2]&0x3fu);n=3;}
        else if(c>=0xc0&&i+1<s.size()){cp=(c&31u)<<6|(s[i+1]&0x3fu);n=2;}
        if(cp>=0x10000){cp-=0x10000;out+=char16_t(0xd800+(cp>>10));out+=char16_t(0xdc00+(cp&0x3ff));}else out+=char16_t(cp);
        i+=n;}
    return out;}
std::u16string Dialogs::said(const std::string& english) const {
    const auto text=wide(english);
#ifndef MUTANT_STORYDIALOG_WORDS
    return words?words(text):text;
#else
    return text;
#endif
}
bool mayOpen(const Env& e,bool overMenu){
#ifdef MUTANT_STORYDIALOG_ENV
    return true;
#endif
    if(!e.known||e.loading||e.cutscene||e.gameOver||e.paused||e.pageUp||e.busy)return false;
#ifdef MUTANT_STORYDIALOG_MENU
    return true;
#endif
    return !e.menu||overMenu;
}
void Dialogs::finish(Port& port,const char* why){
#ifndef MUTANT_STORYDIALOG_RESTORE
    port.restore();
#endif
    log_.push_back(std::string("STORYDIALOG closed id=")+id_+" why="+why);
    active_=false;closing_=false;seenCurrent_=false;id_.clear();shown_.clear();
}
std::vector<Result> Dialogs::step(uint64_t now,const std::vector<Want>& wants,const Env& env,Port& port){
    std::vector<Result> out;port_=&port;
    if(active_){
        const Want* want=nullptr;
        for(auto& w:wants)if(w.id==id_){want=&w;break;}
        const Seen s=port.seen();
        if(s.current)seenCurrent_=true;
        const bool gone=!s.up&&!s.current;
        if(s.chosen>=0){
            Result r{id_,Outcome::Row,s.chosen};
#ifdef MUTANT_STORYDIALOG_ROW
            r.row=s.chosen+1;
#endif
            out.push_back(r);finish(port,"chosen");}
        else if(gone&&!closing_&&(seenCurrent_||now>=openedAt_+NeverOpenedMs)){
            if(!seenCurrent_){
                // The game never showed it: not an answer. A dialogue over a menu is not tried there again.
                if(over_)overMenuFailed_=true;
                retryAt_=now+RetryMs;finish(port,"never opened");}
            else if(env.cutscene||env.loading||env.gameOver||!env.known){
#ifdef MUTANT_STORYDIALOG_INTERRUPT
                out.push_back({id_,Outcome::Later,-1});
#endif
                finish(port,"interrupted");}   // the game closed it: not an answer, it comes back
            else{
#ifndef MUTANT_STORYDIALOG_LATER
                out.push_back({id_,Outcome::Later,-1});
#endif
                finish(port,"backed out");}}
        else if(gone&&closing_)finish(port,"closed");
        else if(!closing_){
#ifndef MUTANT_STORYDIALOG_STALE
            if(!want){port.close();closing_=true;log_.push_back("STORYDIALOG close id="+id_+" (no longer wanted)");}
            else
#endif
            if(deadline_&&now>=deadline_){
#ifndef MUTANT_STORYDIALOG_TIMEOUT
                out.push_back({id_,Outcome::Timeout,-1});
#endif
                port.close();closing_=true;log_.push_back("STORYDIALOG close id="+id_+" (time ran out)");}
            else if(!env.known||env.cutscene||env.loading||env.gameOver){port.close();closing_=true;log_.push_back("STORYDIALOG close id="+id_+" (the screen changed)");}
            else if(want){
                deadline_=want->deadline;
                if(want->title!=shown_&&
#ifndef MUTANT_STORYDIALOG_RETITLE
                   now>=retitled_+RetitleMs&&
#endif
                   true){
                    retitled_=now;
                    if(!port.retitle(said(want->title)))log_.push_back("STORYDIALOG title not rewritten id="+id_);
                    shown_=want->title;}}}
        if(active_&&closing_&&now>=openedAt_+NeverOpenedMs+10000){finish(port,"stuck closing");}   // the game never took it down: the slots go back anyway
        return out;}
    if(now<retryAt_)return out;
    const Want* best=nullptr;
    for(auto& w:wants){
        if(w.rows.size()<MinRows||w.rows.size()>MaxRows||w.id.empty())continue;
        if(w.deadline&&now>=w.deadline)continue;
        if(!mayOpen(env,w.overMenu&&!overMenuFailed_))continue;
#ifndef MUTANT_STORYDIALOG_PRIORITY
        if(!best||w.priority>best->priority)best=&w;
#else
        if(!best)best=&w;
#endif
    }
    if(!best)return out;
    std::vector<std::u16string> rows;for(auto& r:best->rows)rows.push_back(said(r));
    const std::string why=port.open(rows,said(best->title),env.menu);
    if(!why.empty()){log_.push_back("STORYDIALOG refused id="+best->id+": "+why);retryAt_=now+RetryMs;port.restore();return out;}
#ifndef MUTANT_STORYDIALOG_NO_HOLD
    hold_.opened();
#endif
    active_=true;closing_=false;seenCurrent_=port.seen().current;id_=best->id;shown_=best->title;openedAt_=now;retitled_=now;deadline_=best->deadline;over_=env.menu;
    log_.push_back("STORYDIALOG opened id="+id_+" rows="+std::to_string(best->rows.size())+(over_?" over a menu":""));
    return out;
}
void Dialogs::settle(Port& port,bool held,uint64_t now){
    port_=&port;
    if(!hold_.locked())return;
    const Seen s=port.seen();
    hold_.tick(s.up||s.current,held,now);
}
void Dialogs::shutdown(Port& port){
    port_=&port;
    if(active_){port.close();finish(port,"unload");}
    else port.restore();
    hold_.release();
}
}
