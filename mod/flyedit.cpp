#include "flyedit.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace mod::flyedit {
namespace {
std::string num(double v){char b[32];std::snprintf(b,sizeof b,"%.2f",v);return b;}
std::string place(const Point& p){return num(p.x)+" "+num(p.y)+" "+num(p.z);}
}
Hand::Hand(std::vector<Item> items):items_(std::move(items)){}
void Hand::hold(const std::string& id){index_=0;for(size_t i=0;i<items_.size();++i)if(items_[i].id==id)index_=i+1;}
// A press, and while it is held again and again after a moment.
bool Hand::pressed(bool now,bool was,Repeat& r,uint64_t t) const {
    if(!now)return false;
    if(!was){r.since=r.at=t;return true;}
    if(t<r.since+RepeatFirstMs||t<r.at+RepeatMs)return false;
    r.at=t;return true;
}
std::vector<std::string> Hand::stop(){
    std::vector<std::string> l;if(dragging_)l.push_back("drag end");
    holding_=dragging_=false;was_=Buttons();held_=all();return l;}
namespace {
bool Buttons::* const Every[]={&Buttons::act,&Buttons::remove,&Buttons::copy,&Buttons::left,&Buttons::right,&Buttons::next,&Buttons::prev,&Buttons::more,&Buttons::fewer,&Buttons::undo,&Buttons::play,&Buttons::leave};
}
Buttons Hand::all(){Buttons b;for(auto k:Every)b.*k=true;return b;}
Out Hand::step(const Buttons& given,const Aim& aim,const Seen& seen,uint64_t now){
    Buttons b=given;
#ifndef MUTANT_FLYEDIT_HELD_COUNTS
    for(auto k:Every){held_.*k=held_.*k&&given.*k;if(held_.*k)b.*k=false;}
#endif
    Out out;const Buttons w=was_;was_=b;
    if(b.leave&&!w.leave){out.lines=stop();out.leave=Leave::ToSam;return out;}
    if(b.play&&!w.play){out.lines=stop();out.leave=Leave::Play;return out;}
    // ---- The one button: place, or pick up and drag ----
    if(b.act&&!w.act){
        if(!aim.thing.empty()){out.lines.push_back("sel "+aim.thing);holding_=true;grabbed_=last_=aim.at;}
        else if(!index_){if(seen.chosen)out.lines.push_back("sel none");}
        else if(!aim.found)out.say="Point at the ground to place it.";
        else{out.lines.push_back("put "+item()+" "+place(aim.at));holding_=true;grabbed_=last_=aim.at;}   // held on: it follows the aim
    }else if(b.act&&holding_&&aim.found){
        const double from=route::ground(aim.at,dragging_?last_:grabbed_);
        // A press is not a drag: the hand has to move first, or a click would shift the thing under it.
#ifndef MUTANT_FLYEDIT_CLICK_DRAGS
        if(!dragging_&&from>=DragMetres){dragging_=true;out.lines.push_back("drag begin");dragAt_=0;}
#else
        if(!dragging_){dragging_=true;out.lines.push_back("drag begin");dragAt_=0;}
#endif
        if(dragging_&&now>=dragAt_+DragEveryMs&&(!dragAt_||from>0.05)){out.lines.push_back("moveto "+place(aim.at));last_=aim.at;dragAt_=now;}
    }else if(!b.act&&holding_){
#ifndef MUTANT_FLYEDIT_DRAG_OPEN
        if(dragging_)out.lines.push_back("drag end");
#endif
        holding_=dragging_=false;}
    if(dragging_)return out;   // one thing at a time
    // ---- The others ----
    if(b.remove&&!w.remove){
        if(!aim.thing.empty())out.lines.push_back("sel "+aim.thing);
        if(!aim.thing.empty()||seen.chosen)out.lines.push_back("del");else out.say="Point at something to delete it.";}
    if(b.copy&&!w.copy){
        if(!seen.chosen)out.say="Choose something to copy first.";
        else if(!aim.found)out.say="Point at the ground to place the copy.";
        else out.lines.push_back("dup "+place(aim.at));}
    if(b.undo&&!w.undo)out.lines.push_back("undo");
    const bool turn=b.left!=b.right,turned=w.left!=w.right;
    if(pressed(turn,turned,turn_,now)&&seen.chosen)out.lines.push_back(std::string("turn ")+(b.left?"-":"")+num(TurnDegrees));
    const bool amount=b.more!=b.fewer,amounted=w.more!=w.fewer;
    if(pressed(amount,amounted,amount_,now)&&seen.chosen){
        if(seen.area){const double by=seen.size>=50?10:5,to=std::max(5.0,std::min(500.0,double(seen.size)+(b.more?by:-by)));out.lines.push_back("size "+num(to));}
        else if(seen.count){const unsigned to=b.more?seen.count+1:seen.count>1?seen.count-1:1;if(to!=seen.count)out.lines.push_back("count "+std::to_string(to));}}
    const size_t n=items_.size()+1;
    if(b.next&&!w.next)index_=(index_+1)%n;
    if(b.prev&&!w.prev)index_=(index_+n-1)%n;
    return out;
}
Hand::Hints Hand::hints(const Aim& aim,const Seen& seen,bool pad) const {
    Hints h;auto key=[&](const char* p,const char* k,const std::string& what){h.keys.push_back({pad?p:k,what});};
    const size_t n=items_.size()+1;auto name=[&](size_t i){return i?items_[i-1].name:std::string("Choose");};
    h.before=name((index_+n-1)%n);h.item=name(index_);h.after=name((index_+1)%n);
    if(dragging_){h.action="Let go to leave it here";h.ready=true;}
    else if(!aim.thing.empty()){h.action="Pick up";h.ready=true;}
    else if(!aim.found)h.action="No ground here";
    else if(index_){h.action="Place";h.ready=true;}
    if(dragging_)return h;
    key("A","Click",aim.thing.empty()?"place":"pick up, hold to move");key("< >","R F","item");
    if(seen.chosen){key("X","Right click","delete");key("Y","C","copy");key("LB RB","Z X","turn");key("^ v","T G",seen.area?"size":"how many");}
    key("L3","Backspace","undo");key("Start","Enter","play");key("B","Esc","back to Sam");
    return h;
}
std::string Hand::text(const Aim& aim,const Seen& seen,bool pad) const {
    auto key=[&](const char* p,const char* k){return std::string(pad?p:k);};
    std::string s="In your hand: "+(index_?items_[index_-1].name:std::string("nothing (choose things)"))+"\n";
    if(dragging_)s+="Let go to leave it here";
    else if(!aim.thing.empty())s+=key("A","Click")+": pick up "+aim.thing+", hold to move it";
    else if(!aim.found)s+="Point at the ground";
    else if(index_)s+=key("A","Click")+": place it here";
    else s+="Point at something, or take something in your hand";
    if(seen.chosen&&!dragging_)s+="\n"+key("X","Right click")+" delete   "+key("Y","C")+" copy   "+key("LB RB","Z X")+" turn   "+key("D-pad up/down","T G")+(seen.area?" size":" how many");
    s+="\n"+key("D-pad left/right","R F")+" change item   "+key("Left stick press","Backspace")+" undo   "+key("Start","Enter")+" play   "+key("B","Esc")+" back to Sam";
    return s;
}
}
