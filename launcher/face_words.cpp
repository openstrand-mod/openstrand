// What the launcher's face says, in the player's language (common/tongue.h). The controls behind it (main.cpp) keep their English: it is what the
// launcher reads back and logs. What the player types is his own and stays.
#include "face.h"
#include "../common/tongue.h"
#include <algorithm>
#include <atomic>
namespace launcher::face {
namespace {
namespace t=common::tongue;
std::atomic<unsigned> needed{0};
void one(std::string& s,bool name=false){
    if(s.find('\r')!=std::string::npos)s.erase(std::remove(s.begin(),s.end(),'\r'),s.end());   // a control's own line ends
    if(name&&s.find(" | ")!=std::string::npos){   // a row of a list: cell by cell
        std::string out;for(size_t at=0;at<=s.size();){const size_t e=std::min(s.find(" | ",at),s.size());out+=(at?" | ":"")+t::say(s.substr(at,e-at),t::Said::Name);at=e+3;}
        s=out;return;}
    const auto as=name?t::Said::Name:t::Said::Line;if(s.find('\n')==std::string::npos){s=t::say(s,as);return;}
    std::string out;for(size_t at=0;at<=s.size();){size_t e=s.find('\n',at);if(e==std::string::npos)e=s.size();out+=(at?"\n":"")+t::say(s.substr(at,e-at),as);at=e+1;}   // line by line
    s=out;}
// "What it is: [New - please test] what it does. Who it is for." (options_text.h helpLine)
void guide(std::string& s){
    const auto whole=t::say(s);const auto at=s.find(": ");if(whole!=s||at==std::string::npos){s=whole;return;}
    s=t::say(s.substr(0,at))+": "+t::say(s.substr(at+2));}
template<class S,class F> void view(S& v,F f){
    f(v.title);for(auto& n:v.nodes){if(n.is!=Is::Field)f(n.text,n.theirs?1:0);f(n.sub);f(n.tag);f(n.hint);f(n.help,2);for(auto& i:n.items)f(i,n.is==Is::List);}}
// f(text) or f(text, 1: it may hold what somebody named, 2: the help of an option)
template<class S,class F> void box(S& b,F f){f(b.title);f(b.text);f(b.yes);f(b.no);}
template<class S,class F> void each(S& s,F f){
    view(s.page,f);for(auto& v:s.over)view(v,f);box(s.box,f);
    f(s.playing.title);f(s.playing.text);for(auto& p:s.playing.does)f(p.name);
    for(auto& m:s.home.modes){f(m.name);f(m.text);f(m.tag);}f(s.home.online);f(s.home.dayBest);f(s.home.day,1);f(s.home.story);f(s.home.news);for(auto& p:s.home.answersTo)f(p.name);
    for(auto& x:s.tabs)f(x.name);for(auto& p:s.parts)f(p.name);f(s.help,2);f(s.update);f(s.version);}
template<class S,class F> void eachSetup(S& s,F f){
    f(s.title);f(s.text);f(s.primary);f(s.version);for(auto& g:s.games){f(g.store);f(g.state);}box(s.box,f);}
template<class S,class E> void prepare(S& s,E e){
    if(t::foreign())e(s,[](std::string& x,int kind=0){if(kind==2&&x.find('\n')==std::string::npos)guide(x);else one(x,kind==1);});
    unsigned v=t::scriptsOf(t::code());e(s,[&](std::string& x,int=0){v|=t::scripts(x);});needed.fetch_or(v);}
}
void speak(Scene& s){
    prepare(s,[](auto& x,auto f){each(x,f);});
    unsigned v=0;for(auto& n:s.page.nodes)if(n.is==Is::Field)v|=t::scripts(n.text);for(auto& w:s.over)for(auto& n:w.nodes)if(n.is==Is::Field)v|=t::scripts(n.text);needed.fetch_or(v|t::scripts(s.home.name));}
void speak(Setup& s){prepare(s,[](auto& x,auto f){eachSetup(x,f);});}
unsigned scripts(){return needed.load();}
std::string say(const std::string& english){std::string s=english;if(t::foreign())one(s);return s;}
}
