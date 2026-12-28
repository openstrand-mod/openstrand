// The overlay's scene in the player's language (common/tongue.h): every line the mod itself says. What players wrote and called things (a job's
// name, a message, a player's name, a song) is not in the tables and stays.
#include "overlay.h"
#include "../common/ownkeys.h"
#include "../common/tongue.h"
namespace mod::overlay {
namespace {
template<class S,class F> void each(S& s,F f){      // f(text,0), for what is parted by bars f(text,'|'), for what may be a name somebody gave f(text,'n'), for a key that stands alone f(text,'k')
    // A button of a controller is called what is written on it: "Start" is not where something begins.
    auto cap=[&](auto& k){if(k!="Start"&&k!="Back")f(k,'k');};
    auto card=[&](auto& c){f(c.name,'n');f(c.text,'n');f(c.tag,'n');f(c.facts,'|');f(c.about,0);f(c.verb,0);cap(c.also.first);f(c.also.second,0);};
    auto keys=[&](auto& v){for(auto& k:v){cap(k.first);f(k.second,0);}};
    f(s.blind.text,0);cap(s.hint.key);f(s.hint.text,0);f(s.hint.sub,0);f(s.speech.who,'n');keys(s.speech.keys);f(s.film.text,'n');f(s.film.sub,0);keys(s.film.keys);   // (the line itself is there in his language: its letters are counted)
    f(s.greeting.title,0);f(s.greeting.tip,0);for(auto& r:s.greeting.rows){f(r.name,0);f(r.text,0);}
    f(s.score.zone,0);f(s.score.big,0);f(s.score.small,0);for(auto& x:s.score.sides)f(x.name,0);
    f(s.run.under,0);f(s.run.step,0);f(s.run.sub,0);f(s.run.of,0);f(s.run.gap,0);f(s.run.big,0);f(s.run.small,0);f(s.run.peril,0);for(auto& r:s.run.field)f(r.text,0);
    for(auto& r:s.racers){f(r.name,'n');f(r.sub,0);}
    for(auto& l:s.labels){f(l.text,'n');f(l.sub,0);}
    if(s.goal){f(s.goal->text,'n');f(s.goal->sub,0);}
    for(auto& q:s.signs)f(q.text,0);   // (whole: in another language it is parted elsewhere)
    for(auto& q:s.pops)f(q.text,0);for(auto& b:s.boons)f(b.text,0);
    f(s.title,'n');for(auto& c:s.chips)f(c.text,0);f(s.status,0);f(s.action,0);f(s.say,0);
    for(auto& c:s.bar)card(c);
    f(s.panel.title,'n');f(s.panel.sub,0);f(s.panel.help,0);for(auto& r:s.panel.rows){f(r.label,0);f(r.value,0);}
    f(s.catalogue.title,0);for(auto& x:s.catalogue.shelves)f(x.name,0);for(auto& c:s.catalogue.cards)card(c);f(s.catalogue.nothing,0);f(s.catalogue.say,0);
    {auto& m=s.menu;f(m.title,0);f(m.under,'n');f(m.nothing,0);f(m.say,0);for(auto& x:m.pages)f(x.name,0);keys(m.keys);
     for(auto& r:m.rows){f(r.head,'n');f(r.text,'n');f(r.sub,'|');f(r.side,0);}
     auto& d=m.detail;f(d.title,'n');f(d.text,0);for(auto& x:d.facts){f(x.first,0);f(x.second,'n');}for(auto& x:d.points)f(x,':');for(auto& a:d.acts){cap(a.key);f(a.text,0);}}
    f(s.tidings.title,0);cap(s.tidings.key);f(s.tidings.more,0);for(auto& r:s.tidings.rows){f(r.text,'n');f(r.sub,'|');}
    keys(s.question.keys);keys(s.chat.keys);
    f(s.asks,0);keys(s.keys);for(auto& g:s.sheets){f(g.title,0);keys(g.rows);}cap(s.sheetsEnd.first);f(s.sheetsEnd.second,0);
    cap(s.wheel.key);for(auto& w:s.wheel.words)f(w,0);
    f(s.waiting,0);
    for(auto& n:s.news)f(n.text,'n');
    f(s.steps.title,0);for(auto& r:s.steps.rows){cap(r.key);f(r.text,0);}
}
}
void speak(Scene& s){
    each(s,[](std::string& t,char cut){
        // "Off: Calls are silent.": both sides are lines of their own, where the table has both.
        if(cut==':'){const auto e=t.find(": ");if(e!=std::string::npos){const auto l=t.substr(0,e),r=t.substr(e+2),a=common::tongue::say(l),b=common::tongue::say(r);if(a!=l&&b!=r){t=a+": "+b;return;}}cut=0;}
        if(cut=='k'&&common::tongue::finishes()&&t.size()>1&&t[0]=='F')t=common::ownkeys::Mark+t;   // F4 by itself is always one of ours; a letter is one when who draws it says so (keyCap)
        if(cut!='|'){t=common::tongue::say(t,cut=='n'?common::tongue::Said::Name:common::tongue::Said::Line);return;}
        std::string out;for(size_t at=0;at<=t.size();){size_t e=t.find(cut,at);if(e==std::string::npos)e=t.size();out+=(at?std::string(1,cut):std::string())+common::tongue::say(t.substr(at,e-at));at=e+1;}
        t=out;});}
unsigned scriptsOf(const Scene& s){
    unsigned v=0;each(s,[&](const std::string& t,char){v|=common::tongue::scripts(t);});
    v|=common::tongue::scripts(s.typed)|common::tongue::scripts(s.catalogue.search)|common::tongue::scripts(s.song.title)|common::tongue::scripts(s.song.artist)|common::tongue::scripts(s.score.job)|common::tongue::scripts(s.speech.text)|common::tongue::scripts(s.film.title);
    v|=common::tongue::scripts(s.question.head)|common::tongue::scripts(s.question.text)|common::tongue::scripts(s.question.left);for(auto& r:s.question.rows)v|=common::tongue::scripts(r);
    for(const auto* n:{&s.story,&s.handIn,&s.vote})for(auto& r:n->rows)for(auto& b:r)v|=common::tongue::scripts(b.text);
    v|=common::tongue::scripts(s.chat.text);for(auto& l:s.chat.lines)v|=common::tongue::scripts(l.name)|common::tongue::scripts(l.text);
    for(auto& a:s.speech.answers)v|=common::tongue::scripts(a);
    for(auto& r:s.run.field)v|=common::tongue::scripts(r.name);
    for(auto& h:s.greeting.here)v|=common::tongue::scripts(h);
    return v;}
}
