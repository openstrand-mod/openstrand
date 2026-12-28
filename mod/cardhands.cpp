#include "cardhands.h"
#include "debugmenu.h"
#include "overlay.h"
#include <algorithm>
#ifdef _WIN32
#include "../common/win_include.h"
#endif
namespace mod::cardhands {
namespace {constexpr float QuickMouse=1.5f;constexpr uint16_t PadX=0x4000,PadY=0x8000;constexpr unsigned LeftButton=0x01;}
#if defined(_WIN32)&&!defined(MOD_FAKE_NETWORK)
Hands::Hands():Hands(chat::nativeKeyboard(),spectate::nativeInput()){}
#else
Hands::Hands():Hands({[]{return true;},[]{},[]{return std::vector<chat::Press>{};}},{[]{return true;},[]{},[]{return spectate::InputSample{};}}){}
#endif
void Hands::hold(bool on,bool typing){
    if(on==held_)return;
    if(on&&controls_)controls_->opened();
    held_=fresh_=on;cursor_=false;click_=true;moved_=false;wheel_=0;overlay::cursor(-1,-1);   // click_: a button that is down already is no click here
    if(on){if(mouse_.take)mouse_.take();keyboard_.take();}
    else{if(!typing)keyboard_.give();if(mouse_.give)mouse_.give();}
    holds_=on;}
void Hands::release(){hold(false);if(controls_)controls_->release();}
void Hands::frame(){
    if(!holds_.load()||!mouse_.poll)return;
    const auto s=mouse_.poll();if(s.wheel)wheel_+=s.wheel;
    if(!s.mouseDx&&!s.mouseDy)return;
    const auto z=picture_?picture_():overlay::size();if(!z.first)return;
    const float quick=QuickMouse*std::max(1.f,float(z.second)/1080);
    if(!moved_.exchange(true)){x_=float(z.first)/2;y_=float(z.second)/2;}
    x_=std::clamp(x_.load()+float(s.mouseDx)*quick,0.f,float(z.first));y_=std::clamp(y_.load()+float(s.mouseDy)*quick,0.f,float(z.second));
    overlay::cursor(x_,y_);}
Did Hands::look(uint16_t pad,const std::function<bool(unsigned)>& down){
    Did d;const uint16_t was=pad_,fresh=uint16_t(pad&~was);pad_=pad;
    if(!held_)return d;
#ifndef MUTANT_CARDHANDS_LATE_POINTER
    frame();   // where the mouse has gone since the last frame counts for this click already
#endif
    for(auto& p:keyboard_.presses()){using P=chat::Press;
        switch(p.kind){
            case P::Up:d.keys.push_back({Press::Up});break;case P::Down:d.keys.push_back({Press::Down});break;
            case P::Left:d.keys.push_back({Press::Left});break;case P::Right:d.keys.push_back({Press::Right});break;
            case P::PageUp:d.keys.push_back({Press::PageUp});break;case P::PageDown:d.keys.push_back({Press::PageDown});break;
            case P::Enter:d.keys.push_back({Press::Enter});break;case P::Escape:case P::Back:d.keys.push_back({Press::Back});break;
            case P::Delete:d.keys.push_back({Press::More});break;
            case P::Char:if(p.ch>=u'1'&&p.ch<=u'9')d.keys.push_back({Press::Digit,false,unsigned(p.ch-u'0')});else if(p.ch==u' ')d.keys.push_back({Press::Third});break;}}
    for(int n=wheel_.exchange(0);n;n+=n>0?-1:1)d.keys.push_back({n>0?Press::Up:Press::Down});
    if(moved_&&!cursor_){cursor_=true;d.pointed=true;}
    d.x=x_;d.y=y_;if(cursor_&&(d.x!=seenX_||d.y!=seenY_)){seenX_=d.x;seenY_=d.y;d.pointed=true;}
    bool click=down(LeftButton);
#ifdef _WIN32
    taps_.begin(keytaps::taken());click=taps_.down(LeftButton,click,GetTickCount());
#endif
    d.click=click&&!click_&&cursor_;click_=click;
    // What opened the card with a controller is no press in it.
#ifndef MUTANT_CARDHANDS_OPENING_PRESS
    if(fresh_){fresh_=false;return d;}
#endif
    if(fresh){
        d.pad=true;cursor_=false;moved_=false;overlay::cursor(-1,-1);
        if(fresh&PadX)d.keys.push_back({Press::More,true});
        if(fresh&PadY)d.keys.push_back({Press::Third,true});
        if(!debugmenu::padChord(was,pad))for(auto n:debugmenu::padKeys(was,pad)){using N=debugmenu::Nav;
            d.keys.push_back({n==N::Up?Press::Up:n==N::Down?Press::Down:n==N::Left?Press::Left:n==N::Right?Press::Right:n==N::Enter?Press::Enter:n==N::Back?Press::Back:n==N::PageUp?Press::PageUp:Press::PageDown,true});}}
    return d;}
void Hands::settle(uint16_t pad,const std::function<bool(unsigned)>& down,uint64_t now){
    if(!controls_||!controls_->locked())return;
    bool any=pad!=0;for(const unsigned k:dialog::AnswerKeys)any=any||down(k);
    controls_->tick(held_,any,now);}
}
