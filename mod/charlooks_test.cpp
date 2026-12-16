// Looks on character bodies (charlooks.h): the skeleton type and the hood read from fake memory laid out like the game's,
// what a character body wears per fit row, the carrier's tree check and part plan, the carriers' life against a fake game,
// and the name tag height.
#include "charlooks.h"
#include "gamelayout.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include "../common/test_support.h"
using namespace mod::charlooks;
namespace {
constexpr uint64_t Image=0x140000000;
struct Mem : testsup::FlatMemory {
    uint64_t next=0x1000;
    Mem():FlatMemory(0x10000000,0x100000){}
    uint64_t alloc(size_t n){uint64_t a=base+next;next+=(n+15)&~size_t(15);return a;}
    mod::discovery::Sampler sampler{reader(),Image};
};
// A porter with a mesh controller whose reason-5 bits hide every piece but `shown`, and an inventory with a hood.
struct Porter {
    Mem m;uint64_t porter,inv;
    explicit Porter(std::set<unsigned> shown={}){
        porter=m.alloc(0x6000);inv=m.alloc(0x5000);
        m.put(porter,Image+mod::looks::PorterVtable);m.put(porter+mod::looks::PorterInventory,inv);
        m.put(inv,Image+mod::looks::InventoryVtable);m.put(inv+mod::looks::ComponentOwner,porter);
        for(unsigned k=0;k<89;++k)m.put<uint64_t>(porter+PorterController+ControllerMasks+8ull*k,shown.count(k)?0x2:0x22);   // bit 1: another reason, left alone
    }
    void hood(uint32_t state,uint8_t type){m.put(inv+HoodState,state);m.put(inv+HoodType,type);}
};
Pieces pieces(std::set<unsigned> on){
    Pieces p;p.main=on.count(KeyMain);p.sub=on.count(KeySub);p.speed=on.count(KeySpeed);p.pile=on.count(KeyPile);p.battery=on.count(KeyBattery);
    p.heavy=on.count(KeyHeavy);p.heavyEmission=on.count(KeyHeavyEmission);p.support=on.count(KeySupport);p.supportEmission=on.count(KeySupportEmission);return p;}
// The porter suit's tree as the partner decoded it (the parts that matter; the rest hang under the container or the head).
Tree porterTree(){
    Tree t;t.parent.assign(CarrierParts,int(PartContainer));t.shown.assign(CarrierParts,true);
    t.parent[PartSuit]=-1;t.parent[PartContainer]=-1;t.parent[PartHead]=-1;
    for(unsigned p:{PartBattery,PartSub,PartSpeed,PartPile,PartHeavy,PartHeavyEmission})t.parent[p]=int(PartMain);
    t.parent[PartHeavySub]=int(PartHeavy);t.parent[PartSupportEmission]=int(PartSupport);
    for(unsigned p:{53u,54u,68u,69u,70u,71u,76u,83u,84u,60u,61u})t.parent[p]=int(PartHead);   // hoods, hair, face under the head
    t.parent[100]=54;t.parent[101]=69;   // a hood's lamp
    return t;}
std::map<unsigned,bool> asMap(const std::vector<std::pair<unsigned,bool>>& v){std::map<unsigned,bool> m;for(auto [k,on]:v)m[k]=on;return m;}
Tree applied(Tree t,const std::vector<std::pair<unsigned,bool>>& v){for(auto [k,on]:v)t.shown[k]=on;return t;}
// A fake game for the carriers.
struct Game {
    uint64_t nextToken=0x100,nextEntity=0x9000;bool refuseBegin=false,refuseAccept=false,failAll=false;
    std::map<uint64_t,uint64_t> ready;         // token -> entity once loaded
    std::set<uint64_t> loading,alive,posed,shown,failLoad;std::map<uint64_t,Tree> trees;std::map<uint64_t,uint64_t> writes;
    std::vector<std::string> calls;bool tinted=false;std::optional<Tree> badTree;
    unsigned unposeBeforeEnd=0,ends=0;
    CarrierApi api(){CarrierApi a;
        a.begin=[this](const mod::puppet::Transform&)->uint64_t{if(refuseBegin)return 0;const uint64_t t=nextToken++;loading.insert(t);calls.push_back("begin");return t;};
        a.poll=[this](uint64_t t,uint64_t& e){
            if(failAll||failLoad.count(t))return mod::entityspawn::Poll::Failed;
            if(loading.count(t)){loading.erase(t);const uint64_t x=nextEntity+=0x100;ready[t]=x;alive.insert(x);trees[x]=badTree?*badTree:porterTree();}
            auto it=ready.find(t);if(it==ready.end())return mod::entityspawn::Poll::Failed;e=it->second;return mod::entityspawn::Poll::Ready;};
        a.alive=[this](uint64_t e){return alive.count(e)!=0;};
        a.end=[this](uint64_t,uint64_t e){++ends;if(posed.count(e))++unposeBeforeEnd;alive.erase(e);shown.erase(e);calls.push_back("end");};
        a.accept=[this](uint64_t,std::string& why){if(refuseAccept){why="names differ";return false;}return true;};
        a.tree=[this](uint64_t e)->std::optional<Tree>{auto it=trees.find(e);if(it==trees.end())return std::nullopt;return it->second;};
        a.setPart=[this](uint64_t e,unsigned p,bool on){auto it=trees.find(e);if(it==trees.end()||p>=it->second.shown.size())return false;it->second.shown[p]=on;return true;};
        a.place=[](uint64_t,const mod::puppet::Transform&){};
        a.visible=[this](uint64_t e,bool on){if(on)shown.insert(e);else shown.erase(e);};
        a.pose=[this](uint64_t,uint64_t e){posed.insert(e);return true;};
        a.unpose=[this](uint64_t e){posed.erase(e);return true;};
        a.writes=[this](uint64_t e){return writes[e];};
        a.tinted=[this](uint64_t,uint64_t){return tinted;};
        return a;}
};
}
int main(){
    // ---- the sender: skeleton types ----
    {
        CHECK(classify(pieces({KeyMain,KeySub,KeySpeed,KeyBattery}))==Exo::Speed);
        CHECK(classify(pieces({KeyMain,KeySub,KeyPile,KeyBattery}))==Exo::AllTerrain);
        CHECK(classify(pieces({KeyMain,KeyHeavy,KeyHeavyEmission}))==Exo::Power);
        CHECK(classify(pieces({KeySupport,KeySupportEmission}))==Exo::Support);
        CHECK(classify(pieces({}))==Exo::None);
        CHECK(classify(pieces({KeySpeed,KeyBattery}))==Exo::None);   // children keep their bits when the main piece goes
        // Every piece shown (right after a load), two kinds, or the main piece alone: no known type.
        CHECK(!classify(pieces({KeyMain,KeySub,KeySpeed,KeyPile,KeyBattery,KeyHeavy,KeyHeavyEmission,KeySupport,KeySupportEmission})));
        CHECK(!classify(pieces({KeyMain,KeySpeed,KeyPile})));
        CHECK(!classify(pieces({KeyMain})));
        for(Exo e:{Exo::None,Exo::Power,Exo::AllTerrain,Exo::Speed,Exo::Support})CHECK(std::string(exoText(e))!="?");
        // Read from the controller's reason-5 bits (another reason's bit is not ours).
        Porter p({KeyMain,KeySub,KeySpeed,KeyBattery});
        auto r=readPieces(p.m.sampler,p.porter);
        CHECK(r&&r->main&&r->speed&&!r->pile&&!r->heavy&&!r->support&&classify(*r)==Exo::Speed);
        CHECK(!readPieces(p.m.sampler,p.inv));   // not a porter
        // The reader keeps the last known type through unknown readings.
        ExoReader x;
        CHECK(x.update(r)==Exo::Speed);
        CHECK(x.update(pieces({KeyMain,KeySpeed,KeyPile,KeySupport}))==Exo::Speed);
        CHECK(x.update(pieces({KeySupport,KeySupportEmission}))==Exo::Support&&x.now()==Exo::Support);
        CHECK(x.update(std::nullopt)==Exo::None);
    }
    // ---- the sender: the hood ----
    {
        for(uint32_t s:{0u,1u,2u,9u,11u,12u})CHECK(!hoodUp(s));
        for(uint32_t s:{3u,4u,5u,6u,7u,8u,10u})CHECK(hoodUp(s));
        Porter p;p.hood(6,2);
        auto h=readHood(p.m.sampler,p.porter);CHECK(h&&h->up&&h->type==2);
        p.hood(0,1);h=readHood(p.m.sampler,p.porter);CHECK(h&&!h->up&&h->type==1);
        p.hood(6,3);CHECK(!readHood(p.m.sampler,p.porter));    // a type we do not know
        p.hood(13,0);CHECK(!readHood(p.m.sampler,p.porter));   // a state the machine has not
        mod::looks::Looks l;stamp(l,Exo::Power,Hood{true,2});CHECK(l.skeleton==1&&l.hood&&l.hoodType==2);
        stamp(l,Exo::None,Hood{false,2});CHECK(l.skeleton==0&&!l.hood&&l.hoodType==0);
        stamp(l,Exo::Speed,std::nullopt);CHECK(l.skeleton==3&&!l.hood);
    }
    // ---- what a character body wears ----
    {
        mod::looks::Looks l;l.suit=4;l.cap=7;l.lens[0]=1;l.lens[1]=2;l.frame[0]=3;l.frame[1]=4;l.exos=31;l.porterSuit=true;l.skeleton=3;l.hood=true;l.hoodType=2;
        // Fragile (16): a porter suit, no cover row: the hood, the skeleton; never the exos tint on her. The suit colour neither: her
        // model does not read it (live 2026-12-17), and the carrier's raised hood takes her suit's own colour, not the sender's alone.
        auto f=planFor(characters::fitFor(16),l);
        CHECK(f.dress.suit==mod::looks::None&&f.hoodSuit==mod::looks::None&&f.dress.exos==mod::looks::None&&f.hood&&f.hoodType==2&&f.exo==Exo::Speed&&f.carrier());
        CHECK(f.hideCap&&f.dress.cap==mod::looks::None);   // the cap hides under the raised hood
        CHECK(!f.hideGlasses&&f.dress.lens[0]==1&&f.dress.frame[1]==4);
        mod::looks::Looks dry=l;dry.hood=false;auto fd=planFor(characters::fitFor(16),dry);
        CHECK(!fd.hood&&!fd.hideCap&&fd.dress.cap==7&&fd.carrier());
        // A body that wears no porter suit: no colour, no hood (in the rain too); the skeleton still goes on.
        const characters::Fit plain=[]{characters::Fit x;x.porter_suit=false;x.cover=0;return x;}();
        auto d=planFor(plain,l);
        CHECK(d.dress.suit==mod::looks::None&&d.hoodSuit==mod::looks::None&&!d.hood&&d.exo==Exo::Speed&&!d.hideCap&&d.dress.cap==7);
        // Every offered porter-suit body alike (Sam's MULE suit, the Bridges porter, Higgs' disguise): no colour on the body or the hood.
        for(uint8_t id:{2,15,16,23,46,52,53}){auto x=planFor(characters::fitFor(id),l);CHECK(characters::fitFor(id).porter_suit&&x.dress.suit==mod::looks::None&&x.hoodSuit==mod::looks::None&&x.hood);}
        // Cover rows: hats, glasses, both.
        characters::Fit hats=plain;hats.cover=characters::kCoverHats;
        auto h=planFor(hats,dry);CHECK(h.hideCap&&!h.hideGlasses&&h.dress.cap==mod::looks::None&&h.dress.lens[0]==1);
        characters::Fit all=plain;all.cover=characters::kCoverAll;
        auto a=planFor(all,dry);CHECK(a.hideCap&&a.hideGlasses&&a.dress.lens[0]==mod::looks::None&&a.dress.frame[0]==mod::looks::None);
        // The table's rows agree: Die-Hardman's row covers the head; Fragile's suit is a porter suit.
        CHECK(characters::fitFor(16).porter_suit&&!characters::fitFor(4).porter_suit&&characters::fitFor(4).cover!=0);
        // Nothing worn: no carrier.
        mod::looks::Looks bare;CHECK(!planFor(characters::fitFor(16),bare).carrier());
    }
    // ---- the carrier's tree ----
    {
        Tree t=porterTree();
        CHECK(treeProblem(t).empty());
        Tree small=t;small.parent.resize(7);small.shown.resize(7);CHECK(!treeProblem(small).empty());
        Tree moved=t;moved.parent[PartSpeed]=int(PartContainer);CHECK(!treeProblem(moved).empty());
        Tree sub=t;sub.parent[PartHeavySub]=int(PartMain);CHECK(!treeProblem(sub).empty());
        Tree top=t;top.parent[PartHead]=int(PartContainer);CHECK(!treeProblem(top).empty());
        Tree loop=t;loop.parent[60]=61;loop.parent[61]=60;CHECK(!treeProblem(loop).empty());
        CHECK(hoodFits(t,0)&&hoodFits(t,1)&&hoodFits(t,2)&&!hoodFits(t,3));
        Tree off=t;off.parent[69]=int(PartContainer);CHECK(!hoodFits(off,2)&&hoodFits(off,0));
        // Speed: the container and the speed pieces on; the suit, the head, other skeleton pieces and the container's other
        // children off.
        auto set=asMap(partsToSet(t,Exo::Speed,-1));
        CHECK(!set.count(PartContainer)&&!set.count(PartMain)&&!set.count(PartSpeed));   // already shown
        CHECK(set.at(PartSuit)==false&&set.at(PartHead)==false&&set.at(PartPile)==false&&set.at(PartHeavy)==false&&set.at(PartHeavySub)==false&&set.at(PartSupport)==false);
        CHECK(set.at(40)==false&&set.at(42)==false);                // the suit's leg pieces under the container
        CHECK(!set.count(60)&&!set.count(100));                       // under the head (off as a whole): left as they are
        Tree done=applied(t,partsToSet(t,Exo::Speed,-1));
        CHECK(partsToSet(done,Exo::Speed,-1).empty());               // set once, nothing more
        // Power: heavysub with heavy.
        auto pw=asMap(partsToSet(done,Exo::Power,-1));
        CHECK(pw.at(PartHeavy)&&pw.at(PartHeavySub)&&pw.at(PartHeavyEmission)&&!pw.at(PartSpeed)&&!pw.at(PartBattery)&&!pw.at(PartSub));
        // Support: under the container, not the main piece.
        auto sp=asMap(partsToSet(done,Exo::Support,-1));CHECK(sp.at(PartSupport)&&sp.at(PartSupportEmission)&&!sp.at(PartMain));
        // The hood alone: the head on with only the hood under it (the hair, the face, the other hoods off), its lamp left.
        auto hd=asMap(partsToSet(done,Exo::None,int(HoodOnPart[2])));
        CHECK(hd.at(PartHead)&&!hd.count(69)&&hd.at(54)==false&&hd.at(60)==false&&hd.at(71)==false&&!hd.count(101));
        CHECK(hd.at(PartMain)==false&&hd.at(PartContainer)==false);   // no skeleton: its pieces and the container go
        // Nothing: every top-level part off.
        Tree none=applied(done,partsToSet(done,Exo::None,-1));
        CHECK(!none.shown[PartSuit]&&!none.shown[PartContainer]&&!none.shown[PartHead]&&!none.shown[PartMain]);
        CHECK(partsToSet(small,Exo::Speed,-1).empty());
    }
    // ---- the carrier's tree read from fake memory ----
    {
        Mem m;const uint64_t e=m.alloc(0x400),apd=m.alloc(0x200),array=m.alloc(8*CarrierParts);
        const Tree want=porterTree();std::vector<uint64_t> parts;
        for(unsigned i=0;i<CarrierParts;++i)parts.push_back(m.alloc(0x40));
        for(unsigned i=0;i<CarrierParts;++i){m.put(array+8ull*i,parts[i]);m.put<uint64_t>(parts[i]+PartParent,want.parent[i]<0?0:parts[size_t(want.parent[i])]);m.put<uint8_t>(parts[i]+PartFlags,i==PartSpeed?2:3);}
        m.put(e+EntityApd,apd);m.put(apd,Image+ApdVtable);m.put(apd+ApdOwner,e);m.put<int32_t>(apd+ApdParts,int32_t(CarrierParts));m.put(apd+ApdPartArray,array);
        auto t=readTree(m.sampler,e);
        CHECK(t&&t->parent==want.parent&&treeProblem(*t).empty()&&t->shown[PartMain]&&!t->shown[PartSpeed]);
        m.put(apd+ApdOwner,uint64_t(0x55));CHECK(!readTree(m.sampler,e));   // another entity's parts
        m.put(apd+ApdOwner,e);m.put<int32_t>(apd+ApdParts,int32_t(MaxParts+1));CHECK(!readTree(m.sampler,e));
    }
    // ---- the carriers' life ----
    {
        Game g;std::vector<std::string> log;
        Carriers c(g.api(),[&](const std::string& s){log.push_back(s);});
        CarrierWant w;w.player=7;w.body=0x5000;w.shown=true;w.exo=Exo::Speed;
        CarrierContext x;x.world=1;
        auto step=[&](uint64_t ms,std::vector<CarrierWant> ws){for(uint64_t t=0;t<ms;t+=100){x.now+=100;c.tick(x,ws);}};
        x.now=1000;c.tick(x,{w});
        CHECK(c.counters().begun==1&&c.size()==1&&!c.entity(7));
        x.now+=100;c.tick(x,{w});
        const uint64_t e=c.entity(7);
        CHECK(e&&g.alive.count(e)&&!g.shown.count(e)&&g.posed.count(e));
        CHECK(partsToSet(g.trees[e],Exo::Speed,-1).empty());   // its parts are set the tick it is live
        // Not shown before three pose writes and the tint (or 2 s).
        step(300,{w});CHECK(!c.shownEntity(7));
        g.writes[e]=3;g.tinted=true;step(100,{w});
        CHECK(c.shownEntity(7)==e&&g.shown.count(e));
        // The type changes: the parts follow.
        w.exo=Exo::Power;step(100,{w});CHECK(g.trees[e].shown[PartHeavy]&&!g.trees[e].shown[PartSpeed]);
        // The body hidden: the carrier hidden and out of the hook; back: in again, shown after three more writes.
        w.shown=false;step(100,{w});CHECK(!g.shown.count(e)&&!g.posed.count(e)&&c.entity(7)==e);
        w.shown=true;step(100,{w});CHECK(g.posed.count(e)&&!g.shown.count(e));
        g.writes[e]+=3;step(100,{w});CHECK(g.shown.count(e));
        // No skeleton: hidden at once, removed after 10 s (out of the hook before the end).
        w.exo=Exo::None;step(100,{w});CHECK(!g.shown.count(e)&&c.entity(7)==e);
        step(9000,{w});CHECK(c.entity(7)==e);
        step(1100,{w});CHECK(!c.entity(7)&&c.size()==0&&g.ends==1&&g.unposeBeforeEnd==0);
        // The hood alone brings one back; an event takes it away at once.
        w.hood=true;w.hoodType=2;step(1100,{w});
        const uint64_t h=c.entity(7);CHECK(h&&g.trees[h].shown[PartHead]&&g.trees[h].shown[69]&&!g.trees[h].shown[PartMain]);
        x.event=true;step(100,{w});CHECK(!c.entity(7)&&g.unposeBeforeEnd==0);
        x.event=false;
        // Another body for the player: the old carrier goes.
        step(1100,{w});const uint64_t h2=c.entity(7);CHECK(h2&&h2!=h);
        w.body=0x6000;step(100,{w});CHECK(c.entity(7)!=h2);
        // A new world: forgotten (and out of the hook), nothing ended.
        step(1100,{w});const unsigned ends=g.ends;CHECK(c.entity(7)&&g.posed.count(c.entity(7)));
        const uint64_t h3=c.entity(7);x.world=2;x.now+=100;c.tick(x,{w});CHECK(g.ends==ends&&!g.posed.count(h3));
        // While the game stands nothing is begun or shown.
        Game s;Carriers cs(s.api(),{});CarrierContext y;y.world=1;y.now=5000;y.stopped=true;
        CarrierWant v=w;v.body=0x7000;cs.tick(y,{v});CHECK(cs.size()==0);
        // A refused carrier turns carriers off for the session.
        Game r;r.refuseAccept=true;Carriers cr(r.api(),{});CarrierContext z;z.world=1;z.now=5000;
        cr.tick(z,{v});z.now+=100;cr.tick(z,{v});CHECK(cr.off()&&!cr.entity(7));
        z.now+=100;cr.tick(z,{v});CHECK(cr.size()==0&&r.ends==1);
        Game b;b.badTree=porterTree();b.badTree->parent[PartSpeed]=int(PartContainer);Carriers cb(b.api(),{});
        cb.tick(z,{v});z.now+=100;cb.tick(z,{v});CHECK(cb.off());
        // A failing load is tried a few times, then left for this world.
        Game f;Carriers cf(f.api(),{});CarrierContext u;u.world=1;u.now=5000;
        f.failAll=true;
        for(int i=0;i<100;++i){u.now+=100;cf.tick(u,{v});}
        CHECK(std::count(f.calls.begin(),f.calls.end(),std::string("begin"))==int(Carriers::Tries)&&f.ends==Carriers::Tries&&cf.size()==0);
    }
    // ---- the name tag ----
    {
        characters::Fit fit;fit.tag_height_mm=-100;
        CHECK(std::fabs(tagHeight(fit,1.62)-2.02)<1e-9);
        CHECK(std::fabs(tagHeight(fit,std::nullopt)-2.0)<1e-9);
        CHECK(std::fabs(tagHeight(fit,0.1)-2.0)<1e-9&&std::fabs(tagHeight(fit,7.0)-2.0)<1e-9);   // not a head: the column
        CHECK(std::fabs(tagHeight(fit,std::nan(""))-2.0)<1e-9);
        // The tag goes on the character body standing in for the player, else on his Sam body.
        CHECK(tagBody(0xa0,0xc0)==0xc0&&tagBody(0xa0,0)==0xa0&&tagBody(0,0)==0);
        // The tag keeps the tallest plausible head (a fresh body read 0.68 m live, then 1.54 m).
        HeadHeight hh;hh.feed(0.68);CHECK(!hh.z());hh.feed(1.54);hh.feed(1.1);hh.feed(std::nullopt);hh.feed(9.0);
        CHECK(hh.z()&&std::fabs(*hh.z()-1.54)<1e-9);
        // The head joint read from the newest model matrices.
        Mem m;const uint64_t entity=m.alloc(0x400),model=m.alloc(0x300),mats=m.alloc(0x40*80);
        m.put(entity+mod::game::Entity::Model,model);m.put(model,Image+0x3d0adb8);m.put(model+mod::game::EntityComponent::Owner,entity);
        m.put<int32_t>(model+mod::game::SkinnedModel::PoseIndex,1);
        m.put(model+mod::game::SkinnedModel::Poses+mod::game::SkinnedModel::PoseBytes+0x40,mats);
        float head[16]{};head[0]=head[5]=head[10]=head[15]=1;head[12]=0.02f;head[13]=0.1f;head[14]=1.55f;m.put_bytes(mats+0x40*HeadJoint,head,sizeof head);
        auto z=readHeadZ(m.sampler,entity);CHECK(z&&std::fabs(*z-1.55)<1e-6);
        m.put(model+mod::game::EntityComponent::Owner,uint64_t(0x1234));CHECK(!readHeadZ(m.sampler,entity));
    }
    if(failures)return 1;
    std::puts("charlooks tests passed");
    return 0;
}
