// Controller navigation core (padnav.h). Mutants: MUTANT_PADNAV_* (padnav_test.cpp must fail on each).
#include "padnav.h"
#include <algorithm>
#include <cstdlib>

namespace launcher::padnav {

std::vector<Intent> Mapper::poll(uint32_t nowMs,const Pad& pad) {
    std::vector<Intent> out;
#ifndef MUTANT_PADNAV_DISCONNECT
    if(!pad.connected){reset();return out;}
#endif
    // The direction: the D-pad, else the left stick's stronger axis, with a wider gate to leave than to enter.
    Intent d=Intent::None;
    if(pad.buttons&xi::DpadUp)d=Intent::Up;
    else if(pad.buttons&xi::DpadDown)d=Intent::Down;
    else if(pad.buttons&xi::DpadLeft)d=Intent::Left;
    else if(pad.buttons&xi::DpadRight)d=Intent::Right;
    else {
        int ax=std::abs(int(pad.lx)),ay=std::abs(int(pad.ly));
#ifdef MUTANT_PADNAV_HYSTERESIS
        int gate=t_.engage;
#else
        int gate=dir_!=Intent::None?t_.release:t_.engage;
#endif
#ifdef MUTANT_PADNAV_DEADZONE
        gate=1;
#endif
        if(std::max(ax,ay)>=gate){
            if(ax>ay)d=pad.lx>0?Intent::Right:Intent::Left;
            else d=pad.ly>0?Intent::Up:Intent::Down;
        }
    }
    uint16_t pressed=uint16_t(pad.buttons&~prev_);
#ifdef MUTANT_PADNAV_HELD_BUTTON
    pressed=pad.buttons;
#endif
    if(fresh_){
#ifndef MUTANT_PADNAV_FRESH
        fresh_=false;prev_=pad.buttons;dir_=Intent::None;ignoring_=d!=Intent::None;
        return out;
#else
        fresh_=false;
#endif
    }
    prev_=pad.buttons;
    if(ignoring_&&d==Intent::None)ignoring_=false;
    if(!ignoring_){
        if(d==Intent::None)dir_=Intent::None;
        else if(d!=dir_){
            dir_=d;
#ifdef MUTANT_PADNAV_FIRST_DELAY
            next_=nowMs;
#else
            next_=nowMs+t_.firstMs;
#endif
            out.push_back(d);
        } else if(int32_t(nowMs-next_)>=0){next_=nowMs+t_.repeatMs;out.push_back(d);}
    }
    struct Map {uint16_t bit;Intent intent;};
    static const Map map[]={{xi::A,Intent::Activate},{xi::B,Intent::Back},{xi::LB,Intent::PrevPage},{xi::RB,Intent::NextPage},
                            {xi::Start,Intent::Start},{xi::X,Intent::Erase},{xi::Y,Intent::Space}};
    for(auto& m:map)if(pressed&m.bit)out.push_back(m.intent);
    return out;
}

int pageStep(int page,int delta,int count) {
    if(count<=0)return 0;
#ifdef MUTANT_PADNAV_NO_WRAP
    return std::clamp(page+delta,0,count-1);
#else
    return ((page+delta)%count+count)%count;
#endif
}

int moveFocus(const std::vector<Rect>& items,int current,Intent direction) {
    if(!isDirection(direction)||current<0||current>=int(items.size()))return -1;
    const Rect& c=items[size_t(current)];
    bool horizontal=direction==Intent::Left||direction==Intent::Right;
    int sign=direction==Intent::Right||direction==Intent::Down?1:-1;
    // Centres are kept doubled so that no division is needed.
    long cx=long(c.left)+c.right,cy=long(c.top)+c.bottom;
    // The nearest by the gap between the facing edges (a wide list or field must not win over a small control just
    // because its centre is nearer), then by the gap across the movement, then by how far the centres are across it.
    int best=-1;long bestScore[4]={0,0,0,0};
    for(int i=0;i<int(items.size());++i){
        if(i==current)continue;
        const Rect& r=items[size_t(i)];
        long dx=long(r.left)+r.right-cx,dy=long(r.top)+r.bottom-cy;
        long along=(horizontal?dx:dy)*sign,cross=std::labs(horizontal?dy:dx);
#ifndef MUTANT_PADNAV_FOCUS_BEHIND
        if(along<=0)continue;
#endif
        bool overlap=horizontal?(r.top<c.bottom&&r.bottom>c.top):(r.left<c.right&&r.right>c.left);
        int tier=overlap?0:1;
#ifdef MUTANT_PADNAV_FOCUS_TIER
        tier=0;
#endif
        long edge,gap;
        if(horizontal){
            edge=sign>0?long(r.left)-c.right:long(c.left)-r.right;
            gap=std::max<long>(0,std::max<long>(long(r.top)-c.bottom,long(c.top)-r.bottom));
        } else {
            edge=sign>0?long(r.top)-c.bottom:long(c.top)-r.bottom;
            gap=std::max<long>(0,std::max<long>(long(r.left)-c.right,long(c.left)-r.right));
        }
        if(edge<0)edge=0;
#ifdef MUTANT_PADNAV_FOCUS_EDGE
        long score[4]={tier,std::labs(along)+2*cross,0,0};
#else
        long score[4]={tier,edge,gap,cross};
#endif
        bool better=best<0;
        for(int k=0;k<4&&!better;++k){if(score[k]<bestScore[k])better=true;else if(score[k]>bestScore[k])break;}
        if(better){best=i;for(int k=0;k<4;++k)bestScore[k]=score[k];}
    }
    return best<0?current:best;
}

int firstFocus(const std::vector<Rect>& items) {
    int best=-1;
    for(int i=0;i<int(items.size());++i){
        const Rect& r=items[size_t(i)];
        if(best<0||r.top<items[size_t(best)].top||(r.top==items[size_t(best)].top&&r.left<items[size_t(best)].left))best=i;
    }
    return best;
}

int focusAfterLoss(const std::vector<Rect>& items,const Rect& lost) {
#ifdef MUTANT_PADNAV_LOSS
    (void)lost;return firstFocus(items);
#else
    // The gap between the rectangles (wide controls would otherwise lose to a small one that is further off but centred),
    // then the distance of the centres (doubled, so that no division is needed).
    int best=-1;long bestGap=0,bestCentres=0;
    long cx=long(lost.left)+lost.right,cy=long(lost.top)+lost.bottom;
    for(int i=0;i<int(items.size());++i){
        const Rect& r=items[size_t(i)];
        long gx=std::max<long>(0,std::max<long>(long(r.left)-lost.right,long(lost.left)-r.right));
        long gy=std::max<long>(0,std::max<long>(long(r.top)-lost.bottom,long(lost.top)-r.bottom));
        long dx=long(r.left)+r.right-cx,dy=long(r.top)+r.bottom-cy,gap=gx*gx+gy*gy,centres=dx*dx+dy*dy;
        if(best<0||gap<bestGap||(gap==bestGap&&centres<bestCentres)){best=i;bestGap=gap;bestCentres=centres;}
    }
    return best;
#endif
}

using K=Action::Kind;
static Action act(K kind,Intent direction=Intent::None,int delta=0){Action a;a.kind=kind;a.direction=direction;a.delta=delta;return a;}

Action decide(Scene scene,Widget widget,Edge edge,Intent intent,int page) {
    bool dropped=widget==Widget::ComboOpen;
    switch(intent){
    case Intent::Up:case Intent::Down:{
        bool up=intent==Intent::Up;
        if(scene==Scene::Dialog)return act(K::Focus,intent);
        if(dropped)return act(up?K::ComboKeyUp:K::ComboKeyDown);
#ifdef MUTANT_PADNAV_LIST_EDGE
        if(widget==Widget::List||widget==Widget::JoinList)return act(up?K::ListUp:K::ListDown);
#else
        if((widget==Widget::List||widget==Widget::JoinList)&&!(up?edge.first:edge.last))return act(up?K::ListUp:K::ListDown);
#endif
        if(widget==Widget::Text&&!(up?edge.first:edge.last))return act(up?K::ScrollUp:K::ScrollDown);
        return act(K::Focus,intent);
    }
    case Intent::Left:case Intent::Right:{
        if(scene==Scene::Dialog)return act(K::Focus,intent);
        if(dropped)return act(K::None);
        if(widget==Widget::Combo)return act(intent==Intent::Left?K::ComboPrev:K::ComboNext);
        return act(K::Focus,intent);
    }
    case Intent::Activate:
        switch(widget){
        case Widget::Button:case Widget::Toggle:return act(K::Click);
        case Widget::Edit:return scene==Scene::Keyboard?act(K::None):act(K::TypeInto);
#ifdef MUTANT_PADNAV_JOIN_LIST
        case Widget::List:case Widget::JoinList:return act(K::ListChoose);
#else
        case Widget::JoinList:return act(K::ListChoose);
        case Widget::List:return act(K::None);
#endif
        case Widget::Combo:return act(K::ComboOpen);
        case Widget::ComboOpen:return act(K::ComboAccept);
        case Widget::Text:return act(K::None);
        }
        return act(K::None);
    case Intent::Back:
#ifndef MUTANT_PADNAV_BACK_COMBO
        if(dropped)return act(K::ComboCancel);
#endif
#ifdef MUTANT_PADNAV_DIALOG_BACK
        if(scene==Scene::Dialog)return act(K::None);
#endif
        if(scene!=Scene::Main)return act(K::Close);
        return page!=0?act(K::ShowPlay):act(K::None);
    case Intent::PrevPage:case Intent::NextPage:{
        int delta=intent==Intent::PrevPage?-1:1;
        if(scene==Scene::Keyboard)return intent==Intent::PrevPage?act(K::KeyShift):act(K::None);
#ifndef MUTANT_PADNAV_PAGES_BEHIND
        if(scene!=Scene::Main)return act(K::None);
#endif
        if(dropped)return act(K::None);
        return act(K::Page,Intent::None,delta);
    }
    case Intent::Start:
        if(scene==Scene::Keyboard)return act(K::KeyDone);
        if(scene!=Scene::Main||dropped)return act(K::None);
#ifdef MUTANT_PADNAV_START
        return act(K::PressPlay);
#else
        return page!=0?act(K::ShowPlay):act(K::PressPlay);
#endif
    case Intent::Erase:return scene==Scene::Keyboard?act(K::KeyErase):act(K::None);
    case Intent::Space:return scene==Scene::Keyboard?act(K::KeySpace):act(K::None);
    case Intent::None:break;
    }
    return act(K::None);
}

size_t characters(const std::string& s) {
    size_t n=0;
    for(unsigned char c:s)if((c&0xC0)!=0x80)++n;
    return n;
}

std::vector<std::vector<Key>> Osk::layout() const {
    auto row=[&](const std::string& lower,const std::string& upper){
        std::vector<Key> r;
        const std::string& s=shift_?upper:lower;
        for(char c:s){Key k;k.kind=Key::Kind::Char;k.ch=c;k.label=std::string(1,c);r.push_back(k);}
        return r;
    };
    auto special=[](Key::Kind kind,const char* label){Key k;k.kind=kind;k.label=label;return k;};
    std::vector<std::vector<Key>> rows;
    rows.push_back(row("1234567890","!@#$%&*+=~"));
    if(!numeric_){
        rows.push_back(row("qwertyuiop","QWERTYUIOP"));
        rows.push_back(row("asdfghjkl-","ASDFGHJKL_"));
        rows.push_back(row("zxcvbnm./:","ZXCVBNM,?;"));
        rows.push_back({special(Key::Kind::Shift,shift_?"ABC":"abc"),special(Key::Kind::Space,"Space"),special(Key::Kind::Paste,"Paste"),
                        special(Key::Kind::Clear,"Clear"),special(Key::Kind::Backspace,"Back")});
    } else rows.push_back({special(Key::Kind::Clear,"Clear"),special(Key::Kind::Backspace,"Back")});
    rows.push_back({special(Key::Kind::Done,"Done"),special(Key::Kind::Cancel,"Cancel")});
    return rows;
}

void Osk::add(const std::string& chars) {
    for(char c:chars){
        unsigned char u=static_cast<unsigned char>(c);
        if(u<0x20||u==0x7f||u>=0x80)continue;   // the keys type printable ASCII only
        if(numeric_&&(u<'0'||u>'9'))continue;
#ifndef MUTANT_PADNAV_OSK_LIMIT
        if(characters(text_)>=max_)return;
#endif
        text_.push_back(c);
    }
}

void Osk::backspace() {
    if(text_.empty())return;
#ifdef MUTANT_PADNAV_OSK_UTF8
    text_.pop_back();
#else
    while(!text_.empty()&&(static_cast<unsigned char>(text_.back())&0xC0)==0x80)text_.pop_back();   // a character's tail bytes...
    if(!text_.empty())text_.pop_back();                                                            // ...then its first byte
#endif
}

void Osk::space() {
    if(!numeric_)add(" ");
}

void Osk::press(const Key& key,const std::string& clipboard) {
    switch(key.kind){
    case Key::Kind::Char:add(std::string(1,key.ch));break;
    case Key::Kind::Shift:toggleShift();break;
    case Key::Kind::Space:space();break;
    case Key::Kind::Backspace:backspace();break;
    case Key::Kind::Clear:text_.clear();break;
    case Key::Kind::Paste:
#ifdef MUTANT_PADNAV_OSK_PASTE
        text_+=clipboard;
#else
        add(clipboard);
#endif
        break;
    case Key::Kind::Done:accept();break;
    case Key::Kind::Cancel:cancel();break;
    }
}

}
