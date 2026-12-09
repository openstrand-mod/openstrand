#include "cutnames.h"
#include "cutscene_game.h"
#include "../data/story/native/story_catalogue.hpp"
#include <cstring>
#include <map>
#include <mutex>
namespace mod::cutnames {
namespace {
namespace sc=st::storycat;
Name make(const sc::RootRow* r,const sc::CutRow* c){
    Name n;
    if(r){
        n.known=true;n.mission=r->mission;n.cls=sc::RootClassOf(*r);n.story=n.cls==sc::kRootStory;
        char text[200];sc::RootText(r->guid,text,sizeof text);n.text=text;
        const sc::DemoRow* d=sc::Demo(r->row);n.name=d?d->name:r->name;
    }else if(c){n.known=true;n.name=c->name;n.text=std::string(c->name)+" (cutscene table)";}
    return n;
}
struct Index {
    std::map<int64_t,Name> byKey;
    Index(){
        using mod::cutscene::Kind;
        auto add=[&](const uint8_t* guid,const Name& n){
            std::array<uint8_t,16> g;std::memcpy(g.data(),guid,16);
#ifndef MUTANT_CUTNAMES_KINDS
            for(auto k:{Kind::Movie,Kind::Realtime,Kind::Acting})
#else
            for(auto k:{Kind::Realtime})
#endif
                byKey.emplace(mod::cutscene::keyOf(mod::cutscene::sequenceId(g,k)),n);
        };
        for(int i=0;i<sc::kRootCount;++i)add(sc::kRoots[i].guid,make(&sc::kRoots[i],nullptr));
#ifndef MUTANT_CUTNAMES_CUTS
        for(int i=0;i<sc::kCutCount;++i)add(sc::kCuts[i].guid,make(nullptr,&sc::kCuts[i]));   // emplace keeps a root's name over a cut's
#endif
    }
};
}
Name ofRoot(const cutstate::Guid& g){
    int i=sc::FindRoot(g.data());
    if(i>=0)return make(sc::Root(i),nullptr);
    if(const sc::CutRow* c=sc::Cut(sc::FindCut(g.data())))return make(nullptr,c);
    return {};
}
Name ofKey(int64_t key){
    static const Index index;
    auto it=index.byKey.find(key);return it==index.byKey.end()?Name{}:it->second;
}
}
