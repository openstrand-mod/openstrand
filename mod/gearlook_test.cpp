// Gear looks (gearlook.h): half floats, the wire events, reading a piece and the BB from fake memory laid out like the game's,
// the variation resources a game holds, the sender's hold, the BB tiers, and the dressing of copies in a fake world (variations
// added and removed, shader variables set again after a variation change, a piece with nothing sent left alone, the pod's light),
// and the model parts a copy has: a sender's part index is never passed for a copy that does not have that part.
#include "gearlook.h"
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include "../common/test_support.h"
using namespace mod::gearlook;

namespace {
constexpr uint64_t Image=0x140000000;
struct Mem : testsup::FlatMemory {
    uint64_t next=0x1000;
    Mem():FlatMemory(0x10000000,0x200000){}
    uint64_t alloc(size_t n){uint64_t a=base+next;next+=(n+15)&~size_t(15);return a;}
    mod::discovery::Sampler sampler{reader(),Image};
};
struct Entry {uint32_t hash;uint16_t part;uint8_t count;float v[4];uint8_t removed=0;};
// A resource of the variation kind with a GUID.
uint64_t variationResource(Mem& m,uint8_t seed){
    uint64_t r=m.alloc(0x80);m.put(r,Image+VariationResourceVtable);uint8_t g[16];for(unsigned i=0;i<16;++i)g[i]=uint8_t(seed+i);m.put_bytes(r+ResourceGuid,g,16);return r;
}
uint64_t idOf(uint8_t seed){uint8_t g[16];for(unsigned i=0;i<16;++i)g[i]=uint8_t(seed+i);return guidId(g);}
// An entity with components: the variation components given and a shader variable component with the entries.
struct Piece1 {
    uint64_t entity=0,apd=0,sv=0,array=0;uint32_t count=0;
    std::vector<uint64_t> comps;
};
Piece1 makePiece(Mem& m,const std::vector<std::pair<uint8_t,uint8_t>>& variations,const std::vector<Entry>& entries,bool withSv=true,uint64_t ownerOverride=0){
    Piece1 p;p.entity=m.alloc(0x200);p.array=m.alloc(8*16);
    for(auto& [seed,applied]:variations){
        uint64_t c=m.alloc(0x60);m.put(c,Image+VariationVtable);m.put(c+ComponentOwner,ownerOverride?ownerOverride:p.entity);
        m.put(c+ComponentResource,variationResource(m,seed));m.put<uint8_t>(c+VariationApplied,applied);p.comps.push_back(c);
    }
    m.put<uint32_t>(p.entity+mod::gear::ComponentCount,uint32_t(p.comps.size()));m.put(p.entity+mod::gear::ComponentArray,p.array);
    for(size_t i=0;i<p.comps.size();++i)m.put(p.array+8*i,p.comps[i]);
    p.apd=m.alloc(0x140);m.put(p.apd,Image+ApdVtable);m.put(p.apd+ApdOwner,p.entity);m.put(p.entity+EntityApd,p.apd);
    if(withSv){
        p.sv=m.alloc(0x90);m.put(p.sv,Image+SvVtable);m.put(p.sv+SvApd,p.apd);m.put(p.apd+ApdSv,p.sv);
        uint64_t arr=m.alloc(SvEntrySize*(entries.size()+1));m.put<int32_t>(p.sv+SvCount,int32_t(entries.size()));m.put(p.sv+SvEntries,arr);
        for(size_t i=0;i<entries.size();++i){
            uint8_t b[SvEntrySize]{};uint64_t key=uint64_t(entries[i].part)<<18<<32|entries[i].hash;std::memcpy(b,&key,8);std::memcpy(b+8,&entries[i].hash,4);
            std::memcpy(b+0xc,entries[i].v,16);b[0x1c]=entries[i].count;b[0x20]=entries[i].removed;m.put_bytes(arr+SvEntrySize*i,b,SvEntrySize);
        }
    }
    return p;
}
Var var(uint32_t hash,uint16_t part,std::vector<float> v){
    Var x;x.hash=hash;x.part=part;x.count=uint8_t(v.size());for(size_t i=0;i<v.size();++i)x.half[i]=*toHalf(v[i]);return x;
}
Piece piece(uint8_t index,std::vector<uint64_t> variations,std::vector<Var> vars){
    Piece p;p.index=index;p.variations=std::move(variations);p.vars=std::move(vars);
    std::sort(p.variations.begin(),p.variations.end());std::sort(p.vars.begin(),p.vars.end(),[](const Var& a,const Var& b){return std::make_pair(a.hash,a.part)<std::make_pair(b.hash,b.part);});
    return p;
}
// A fake game: each copy's applied variations and shader variables, and what was called.
struct World {
    std::map<uint64_t,std::vector<uint64_t>> variations;std::map<uint64_t,std::vector<Var>> vars;std::set<uint64_t> alive;
    std::map<uint64_t,uint64_t> held;   // id -> resource this game holds
    unsigned adds=0,removes=0,sets=0;bool refuseSet=false;uint64_t nextResource=0x9000;std::map<uint64_t,uint64_t> resourceId;
    // A copy's model parts (not listed: it has every part asked for). The game's calls index them unchecked: a set with a part
    // the copy does not have is what crashed (0x22b32e0 called through data[part]), counted here instead.
    std::map<uint64_t,uint32_t> parts;unsigned crashes=0;
    Api api(){Api a;
        a.part=[this](uint64_t e,uint16_t part){auto it=parts.find(e);return part==AllParts||it==parts.end()||part<it->second;};
        a.valid=[this](uint64_t e){return alive.count(e)!=0;};
        a.applied=[this](uint64_t e){auto v=variations[e];std::sort(v.begin(),v.end());return v;};
        a.resolve=[this](const Target&,uint64_t id)->uint64_t{auto it=held.find(id);if(it==held.end())return 0;resourceId[it->second]=id;return it->second;};
        a.add=[this](uint64_t e,uint64_t r){++adds;variations[e].push_back(resourceId[r]);vars[e].clear();return true;};   // a variation rebuilds the materials
        a.remove=[this](uint64_t e,uint64_t id){auto& v=variations[e];auto it=std::find(v.begin(),v.end(),id);if(it==v.end())return false;v.erase(it);++removes;vars[e].clear();return true;};
        a.vars=[this](uint64_t e){return vars[e];};
        a.setVar=[this](uint64_t e,const Var& v){
            auto pc=parts.find(e);if(v.part!=AllParts&&pc!=parts.end()&&v.part>=pc->second){++crashes;return false;}
            if(refuseSet)return false;
            ++sets;auto& list=vars[e];
            auto it=std::find_if(list.begin(),list.end(),[&](const Var& o){return o.sameKey(v);});if(it!=list.end())*it=v;else list.push_back(v);return true;};
        return a;}
};
// Runs the dress every StepMs.
uint64_t run(Dress& d,World& w,Api& a,const std::vector<Target>& targets,const Looks& looks,uint64_t from,uint64_t ms,std::vector<std::string>* log=nullptr){
    uint64_t t=from;(void)w;
    for(;t<from+ms;t+=Dress::StepMs)d.step(targets,looks,a,t,[&](const std::string& row){if(log)log->push_back(row);});
    return t;
}
}
int main(){
    // ---- half floats ----
    {
        for(float f:{0.f,1.f,-1.f,0.5f,22.f,2.5f,0.04f,65504.f,-65504.f,0.15f,1000.f}){
            auto h=toHalf(f);CHECK(h);
            float back=fromHalf(*h);CHECK(std::fabs(back-f)<=std::fabs(f)*0.001f+1e-6f);
            CHECK(*toHalf(back)==*h);   // a half goes back to itself
        }
        CHECK(*toHalf(22.f)==0x4d80&&fromHalf(0x4d80)==22.f&&*toHalf(1.f)==0x3c00&&*toHalf(-2.f)==0xc000);
        CHECK(!toHalf(NAN)&&!toHalf(INFINITY)&&!toHalf(-INFINITY)&&!toHalf(70000.f));
        CHECK(*toHalf(1e-9f)==0);   // under the smallest half
        // The mutant that lets NaN through is the lack of this check; the wire refuses a NaN half itself (below).
    }
    // ---- the wire ----
    {
        Looks l;l.pieces={piece(0,{idOf(1),idOf(2)},{var(0x3a3714ed,AllParts,{22.f}),var(0x11111111,3,{0.25f,0.5f,0.75f,1.f})}),piece(5,{},{var(0x22222222,0,{2.5f})}),piece(23,{0xfedcba9876543210ull},{})};
        l.bb=Bb{45,FlagPod};
        auto events=encode(l,40);
        CHECK(events.size()==1+2+2+1+1);
        for(auto& e:events){CHECK(e.type==WireType&&isEvent(e)&&e.ref<(1ull<<53)&&std::fabs(e.position[0])<100000.&&std::fabs(e.yaw)<3.15);}
        CHECK((events[0].ref>>32)==5&&(events[1].ref>>32)==3&&(events[3].ref>>32)==4);   // the BB first, then variations, then variables
        auto back=decode(events,24);CHECK(back&&*back==l);
        CHECK(back->pieces[2].variations[0]==0xfedcba9876543210ull&&back->bb->pct==45);
        // Only some events fit: the BB and the first piece's items come first, the rest is left out.
        auto few=encode(l,3);CHECK(few.size()==3&&(few[0].ref>>32)==5&&(few[1].ref>>32)==3&&(few[2].ref>>32)==3);
        auto fewBack=decode(few,24);CHECK(fewBack&&fewBack->pieces.size()==1&&fewBack->pieces[0].variations.size()==2&&fewBack->bb);
        CHECK(encode(l,0).empty());
        // Not ours: gear, looks (high word 1), held items (2), the character (6), another type, a mark past 9.
        ds::CargoEvent e;e.type=WireType;e.item=7;e.ref=5;CHECK(!isEvent(e));
        e.ref=1ull<<32;CHECK(!isEvent(e));e.ref=2ull<<32;CHECK(!isEvent(e));e.ref=6ull<<32;CHECK(!isEvent(e));e.ref=10ull<<32;CHECK(!isEvent(e));
        e.type=6;e.ref=MarkVar;CHECK(!isEvent(e));
        // Malformed: an index at or past the set, a repeat, too many for a piece, a spare value, no values, a NaN half, a second BB.
        Looks one;one.pieces={piece(3,{idOf(9)},{})};auto ev=encode(one,40);
        CHECK(decode(ev,4)&&!decode(ev,3));
        auto twice=ev;twice.push_back(ev[0]);CHECK(!decode(twice,4));
        Looks many;many.pieces={piece(0,{1,2,3,4},{})};auto manyEv=encode(many,40);CHECK(manyEv.size()==4&&!decode(manyEv,1));
        Looks vars;vars.pieces={piece(0,{},{var(1,0,{1.f}),var(2,0,{1.f}),var(3,0,{1.f}),var(4,0,{1.f}),var(5,0,{1.f}),var(6,0,{1.f}),var(7,0,{1.f})})};
        CHECK(!decode(encode(vars,40),1));
        Looks sp;sp.pieces={piece(0,{},{var(1,0,{1.f})})};Piece p0=sp.pieces[0];p0.vars[0].half[2]=0x3c00;   // a value past the count
        Looks spare;spare.pieces={p0};CHECK(encode(spare,40).empty());   // the encoder skips it...
        auto sv=encode(sp,40);CHECK(sv.size()==1&&decode(sv,1));
        Looks two;two.pieces={piece(0,{},{var(1,0,{1.f,2.f})})};auto tv=encode(two,40);CHECK(tv.size()==1&&decode(tv,1));
        tv[0].ref=(tv[0].ref&~(7ull<<5))|(1ull<<5);CHECK(!decode(tv,1));   // ...and the decoder refuses one a sender patched: a second value with a count of one
        tv[0].ref=(tv[0].ref&~(7ull<<5));CHECK(!decode(tv,1));              // a count of none
        Looks nan;nan.pieces={piece(0,{},{var(1,0,{1.f})})};nan.pieces[0].vars[0].half[0]=0x7e00;CHECK(encode(nan,40).empty());   // a NaN half is not sent either
        {
            Looks b2;b2.bb=Bb{20,FlagPod};auto bev=encode(b2,5);auto two=bev;two.push_back(bev[0]);CHECK(!decode(two,1));
            Looks bad;bad.bb=Bb{101,FlagPod};CHECK(!decode(encode(bad,5),1));
            Looks bad2;bad2.bb=Bb{20,uint8_t(FlagPod|0x40)};CHECK(!decode(encode(bad2,5),1));
            Looks nopod;nopod.bb=Bb{20,0};CHECK(!decode(encode(nopod,5),1));
            Looks unknown;unknown.bb=Bb{PctUnknown,FlagPod};auto u=decode(encode(unknown,5),1);CHECK(u&&u->bb&&u->bb->pct==PctUnknown);
        }
        CHECK(decode({},0)&&decode({},0)->empty());
    }
    // ---- reading a piece ----
    {
        Mem m;
        auto p=makePiece(m,{{10,1},{20,1},{30,0}},{{0x3a3714ed,0x1ff,1,{22,0,0,0}},{0x42a726aa,0x1ff,1,{1,0,0,0}},{0x2967e719,0x1ff,1,{9,0,0,0}},
            {0x33333333,4,3,{0.5f,0.25f,1.f,0}},{0x44444444,0x1ff,1,{3,0,0,0},1}});
        auto r=readPiece(m.sampler,p.entity,7);
        std::vector<uint64_t> expect={idOf(10),idOf(20)};std::sort(expect.begin(),expect.end());
        CHECK(r&&r->index==7&&r->variations==expect);   // the applied ones, not the one with applied 0
        CHECK(r->vars.size()==2);   // not the camera's dither, not the suit colour, not a removed entry
        bool ok=false;for(auto& v:r->vars)if(v.hash==0x33333333){ok=v.part==4&&v.count==3&&fromHalf(v.half[0])==0.5f&&v.half[3]==0;}
        CHECK(ok);
        // A component of another entity, a missing ArtPartsData, a shader component that does not point back.
        auto other=makePiece(m,{{40,1}},{},true,0x1234);CHECK(readPiece(m.sampler,other.entity,0)->variations.empty());
        auto bare=makePiece(m,{{50,1}},{},false);auto rb=readPiece(m.sampler,bare.entity,0);CHECK(rb&&rb->vars.empty()&&rb->variations.size()==1);
        auto bad=makePiece(m,{},{{1,0,1,{1,0,0,0}}});m.put<uint64_t>(bad.sv+SvApd,uint64_t(5));CHECK(readPiece(m.sampler,bad.entity,0)->vars.empty());
        auto none=makePiece(m,{},{});CHECK(readPiece(m.sampler,none.entity,0)->empty());
        CHECK(!readPiece(m.sampler,0,0)&&!readPiece(m.sampler,p.entity,mod::gear::MaxPieces));
        // Too many are cut to the limits, a count of 5 is not an entry.
        std::vector<Entry> lots;for(unsigned i=0;i<9;++i)lots.push_back({0x100+i,0x1ff,1,{1,0,0,0}});lots.push_back({0x999,0x1ff,5,{1,0,0,0}});
        auto many=makePiece(m,{{1,1},{2,1},{3,1},{4,1},{5,1}},lots);auto rm=readPiece(m.sampler,many.entity,0);
        CHECK(rm&&rm->vars.size()==MaxVars&&rm->variations.size()==MaxVariations);
        {   // The BB pod as live: nine values, the four light ones left out, so the five of its look all fit. Another piece keeps them.
            const std::vector<Entry> nine={{0x94f9e,0x1ff,1,{0.09f,0,0,0}},{HashBottomLightColour,0x1ff,3,{0.01f,0.1f,1.f,0}},{0xe31c57a,0x1ff,1,{1,0,0,0}},
                {HashBottomLightIntensity,0x1ff,1,{200,0,0,0}},{0x32d5ae44,0x1ff,1,{0.01f,0,0,0}},{HashLightIntensity,0x1ff,1,{1100,0,0,0}},
                {0x3a3714ed,0x1ff,1,{13,0,0,0}},{HashLightColour,0x1ff,3,{0.55f,0.3f,0.05f,0}},{0x79c2f0fa,0x1ff,1,{0,0,0,0}}};
            auto podPiece=makePiece(m,{{60,1}},nine);uint64_t array=0,component=0;
            m.sampler.read(podPiece.entity+mod::gear::ComponentArray,&array,8);m.sampler.read(array,&component,8);m.put(component,Image+PodVtable);
            auto rp=readPiece(m.sampler,podPiece.entity,1);CHECK(rp&&rp->vars.size()==5);
            for(uint32_t h:{0x94f9eu,0xe31c57au,0x32d5ae44u,0x3a3714edu,0x79c2f0fau})CHECK(rp&&std::any_of(rp->vars.begin(),rp->vars.end(),[&](const Var& v){return v.hash==h;}));
            auto cuffs=makePiece(m,{{61,1}},{{HashBottomLightColour,1,3,{0.01f,0.1f,1.f,0}}});CHECK(readPiece(m.sampler,cuffs.entity,3)->vars.size()==1);
        }
        // read(): only pieces with something to say, by index.
        Looks l=read(m.sampler,{p.entity,none.entity,bare.entity},0);CHECK(l.pieces.size()==2&&l.pieces[0].index==0&&l.pieces[1].index==2&&!l.bb);
    }
    // ---- the BB ----
    {
        Mem m;uint64_t porter=m.alloc(0x6000),params=m.alloc(0x8400),inv=m.alloc(0x5000),pod=m.alloc(0x200),arr=m.alloc(32),comp=m.alloc(0x40);
        m.put(porter+PorterParams,params);m.put(porter+PorterInventory,inv);m.put(params,Image+ParamsVtable);m.put(params+ComponentOwner,porter);
        m.put(inv,Image+mod::gear::InventoryVtable);m.put(inv+ComponentOwner,porter);m.put(inv+InventoryPod,pod+0x20);
        m.put<uint32_t>(pod+mod::gear::ComponentCount,1);m.put(pod+mod::gear::ComponentArray,arr);m.put(arr,comp);m.put(comp,Image+PodVtable);
        m.put<float>(params+ParamStress,37.f);m.put<float>(params+ParamMax,100.f);
        auto b=readBb(m.sampler,porter);CHECK(b&&b->pct==35&&b->flags==FlagPod);   // 37 percent, in steps of 5
        CHECK(stressAt(m.sampler,porter)==params+ParamStress&&!stressAt(m.sampler,porter+8)&&!stressAt(m.sampler,0));
        {   // what upsets it: the landing, a gazer; not what soothes it, nor what is over
            const uint64_t list=params+0x9000;m.put<int32_t>(params+ParamWorries,0);auto w=worries(m.sampler,porter);CHECK(w.lock==params+ParamWorryLock&&w.all.empty());
            auto one=[&](int i,int32_t kind,uint8_t soothes,float rate,float left){const uint64_t e=list+uint64_t(i)*WorryBytes;m.put<int32_t>(e,kind);m.put<uint8_t>(e+WorrySoothes,soothes);m.put<float>(e+WorryRate,rate);m.put<float>(e+WorryLeft,left);};
            one(0,WorryDeed,0,2.5f,4.f);one(1,7,1,3.f,9.f);one(2,1,0,1.f,2.f);one(3,WorryDeed,0,2.f,0.f);m.put(params+ParamWorryList,list);m.put<int32_t>(params+ParamWorries,4);w=worries(m.sampler,porter);
            CHECK(w.all.size()==2&&w.all[0].kind==WorryDeed&&w.all[0].at==list+WorryLeft&&w.all[0].rate==2.5f&&w.all[0].left==4.f&&w.all[1].kind==1&&w.all[1].at==list+2*WorryBytes+WorryLeft);
            m.put<int32_t>(params+ParamWorries,4000);CHECK(!worries(m.sampler,porter).lock);m.put<int32_t>(params+ParamWorries,-1);CHECK(!worries(m.sampler,porter).lock&&!worries(m.sampler,porter+8).lock);
            m.put<int32_t>(params+ParamWorries,3);m.put<uint64_t>(params+ParamWorryList,0);CHECK(!worries(m.sampler,porter).lock);}
        m.put<float>(params+ParamStress,38.f);CHECK(readBb(m.sampler,porter)->pct==40);
        m.put<float>(params+ParamStress,250.f);CHECK(readBb(m.sampler,porter)->pct==100);
        m.put<float>(params+ParamStress,-3.f);CHECK(readBb(m.sampler,porter)->pct==0);
        m.put<uint8_t>(inv+InventoryBlack,BlackMask);CHECK(readBb(m.sampler,porter)->flags==(FlagPod|FlagBlack));
        m.put<uint8_t>(inv+InventoryBlack,0x10);CHECK(readBb(m.sampler,porter)->flags==FlagPod);
        m.put<float>(params+ParamMax,0.f);CHECK(readBb(m.sampler,porter)->pct==PctUnknown);
        m.put<float>(params+ParamMax,100.f);
        // No pod, a pod entity that is not one, other components.
        m.put<uint64_t>(inv+InventoryPod,0);CHECK(!readBb(m.sampler,porter));m.put(inv+InventoryPod,pod+0x20);
        m.put(comp,Image+0x1234);CHECK(!readBb(m.sampler,porter));m.put(comp,Image+PodVtable);
        m.put(params+ComponentOwner,uint64_t(1));CHECK(!readBb(m.sampler,porter));m.put(params+ComponentOwner,porter);
        m.put(inv+ComponentOwner,uint64_t(1));CHECK(!readBb(m.sampler,porter));
    }
    // ---- the BB's tiers and light ----
    {
        Tier t=Tier::Calm;auto step=[&](uint8_t pct){t=tierOf(Bb{pct,FlagPod},t);return t;};
        CHECK(step(10)==Tier::Calm&&step(34)==Tier::Calm&&step(35)==Tier::Uneasy&&step(30)==Tier::Uneasy&&step(29)==Tier::Calm);   // back below 30
        CHECK(step(69)==Tier::Uneasy&&step(70)==Tier::Stressed&&step(65)==Tier::Stressed&&step(64)==Tier::Uneasy&&step(100)==Tier::Stressed);
        CHECK(tierOf(Bb{80,uint8_t(FlagPod|FlagBlack)},Tier::Calm)==Tier::Out&&tierOf(Bb{80,0},Tier::Calm)==Tier::Out);
        CHECK(tierOf(Bb{PctUnknown,FlagPod},Tier::Stressed)==Tier::Calm);
        auto calm=lightOf(Tier::Calm),stressed=lightOf(Tier::Stressed),out=lightOf(Tier::Out);
        CHECK(calm.on&&stressed.on&&out.on&&out.intensity==0&&stressed.rgb[0]==1.0f&&stressed.rgb[1]<calm.rgb[1]&&stressed.intensity>calm.intensity);
        auto vars=lightVars(stressed);CHECK(vars.size()==2&&vars[0].hash==HashLightColour&&vars[0].count==3&&vars[1].hash==HashLightIntensity&&vars[1].count==1&&fromHalf(vars[1].half[0])==2.5f);
        // The stress-driven inside light is not the pod's static bottom light (game_offsets.md, "Gear looks and the BB pod light").
        CHECK(HashLightColour==0x4358c509&&HashLightIntensity==0x381eb25b);
        CHECK(HashBottomLightColour==0x0978e0a1&&HashBottomLightIntensity==0x2b11751d);
        CHECK(HashLightColour!=HashBottomLightColour&&HashLightIntensity!=HashBottomLightIntensity);
        // The game's part argument is a model-part index; 0xffffffff is every part, the wire's 0x1ff sentinel.
        CHECK(gamePart(AllParts)==0xffffffffu&&gamePart(0)==0&&gamePart(3)==3&&gamePart(MaxPartsMask)==0xffffffffu);
        CHECK(lightVars(Light{}).empty());
        CHECK(std::string(tierName(Tier::Out))=="not working");
    }
    // ---- the variation resources a game holds ----
    {
        Mem m;
        auto p=makePiece(m,{{10,1}},{});   // one applied
        // A component whose resource holds a pointer and an array of variation resources.
        uint64_t c=m.alloc(0x60),res=m.alloc(0x200),r1=variationResource(m,60),r2=variationResource(m,70),r3=variationResource(m,80),data=m.alloc(32);
        m.put(c,Image+0x1234);m.put(c+ComponentOwner,p.entity);m.put(c+ComponentResource,res);
        m.put(p.array+8,c);m.put<uint32_t>(p.entity+mod::gear::ComponentCount,2);
        m.put(res+0x20,r1);m.put<uint32_t>(res+0x40,2);m.put<uint32_t>(res+0x44,4);m.put(res+0x48,data);m.put(data,r2);m.put(data+8,r3);
        auto found=resourcesOf(m.sampler,{p.entity});
        CHECK(found.size()==4&&found.count(idOf(10))&&found.at(idOf(60))==r1&&found.at(idOf(70))==r2&&found.at(idOf(80))==r3);
        CHECK(resourcesOf(m.sampler,{0}).empty()&&resourcesOf(m.sampler,{}).empty());
        // A pointer to something else is not taken.
        m.put(res+0x20,uint64_t(Image+0x5000));CHECK(!resourcesOf(m.sampler,{p.entity}).count(idOf(60)));
    }
    // ---- the sender ----
    {
        Sender s;Looks a;a.pieces={piece(0,{idOf(1)},{})};Looks b;b.pieces={piece(0,{idOf(2)},{})};
        CHECK(!s.due(std::nullopt,0,false));
        CHECK(!s.due(a,0,false)&&!s.due(a,1000,false)&&s.due(a,2000,false)&&!s.due(a,3000,false));   // held 2 s, then once
        CHECK(!s.due(b,4000,false)&&!s.due(a,5000,false)&&!s.due(b,5001,false)&&s.due(b,7001,false));   // a flicker back and forth never goes out
        CHECK(s.due(b,8000,true)&&!s.due(b,9000,false));   // a resend
        CHECK(s.sent()&&*s.sent()==b);
    }
    {   // A value that creeps all the time (live: 0x32d5ae44, 0.0204 to 0.0231): sent at once, then a step at a time.
        Sender s;unsigned n=0;auto at=[&](float v){Looks l;l.pieces={piece(0,{},{var(0x32d5ae44,AllParts,{v}),var(0x3a3714ed,AllParts,{13.f})})};return l;};
        for(uint64_t t=0;t<=10000;t+=1000)n+=s.due(at(0.02f+0.0003f*float(t/1000)),t,false);
        CHECK(n==1&&s.sent());
        for(uint64_t t=11000;t<=1000000;t+=1000)n+=s.due(at(0.02f+0.0003f*float(t/1000)),t,false);
        CHECK(n>=5&&n<=8);                                              // 0.02 to 0.32: one per step, not one per second
        CHECK(std::fabs(fromHalf(s.sent()->pieces[0].vars[0].half[0])-0.32f)<=0.05f);
        const Looks rest=at(fromHalf(s.sent()->pieces[0].vars[0].half[0])+0.02f);n=0;   // it stops within a step of what was sent
        for(uint64_t t=1001000;t<=1015000;t+=1000)n+=s.due(rest,t,false);
        CHECK(n==0&&*s.sent()!=rest);
        for(uint64_t t=1016000;t<=1100000;t+=1000)n+=s.due(rest,t,false);
        CHECK(n==1&&*s.sent()==rest);   // the exact value once it rests
        CHECK(!close(at(0.1f),at(0.2f))&&close(at(0.1f),at(0.12f)));
        Looks other=at(0.1f);other.pieces[0].vars[1]=var(0x3a3714ed,AllParts,{22.f});CHECK(!close(at(0.1f),other));   // a choice, not a creep
        Looks bb=at(0.1f);bb.bb=Bb{};CHECK(!close(at(0.1f),bb));
        Looks vary=at(0.1f);vary.pieces[0].variations={idOf(1)};CHECK(!close(at(0.1f),vary));
    }
    // ---- dressing copies ----
    {   // The game writes a variable of one piece itself: left to it after a few tries, and the next piece gets its own.
        World w;w.alive={0x100,0x200};auto api=w.api();Dress d;std::vector<std::string> log;unsigned fought=0;
        auto plain=api.setVar;api.setVar=[&](uint64_t e,const Var& v){if(e==0x100){++fought;return true;}return plain(e,v);};   // it says yes, the value is the game's again
        Looks l;l.pieces={piece(0,{},{var(0x32d5ae44,AllParts,{0.5f})}),piece(1,{},{var(0x3a3714ed,AllParts,{13.f})})};
        std::vector<Target> targets={{0,0x100,0x900,false},{1,0x200,0x901,false}};
        uint64_t t=run(d,w,api,targets,l,1000,Dress::SettleMs+60000,&log);
        CHECK(fought==5&&w.vars[0x200].size()==1&&std::any_of(log.begin(),log.end(),[](const std::string& r){return r.find("left to the game")!=std::string::npos;}));
        l.pieces[0].vars[0]=var(0x32d5ae44,AllParts,{0.9f});run(d,w,api,targets,l,t,Dress::SettleMs+60000);CHECK(fought==10);   // another value is tried again
    }
    {
        const uint64_t A=idOf(1),B=idOf(2),C=idOf(3);
        auto setup=[&](World& w){w.alive={0x100,0x200};w.held={{A,0x5001},{B,0x5002}};};
        // A variation added, the unwanted one removed, the variables set after the variation change.
        {
            World w;setup(w);auto api=w.api();Dress d;std::vector<std::string> log;
            w.variations[0x100]={C};
            Looks l;l.pieces={piece(2,{A,B},{var(0x3a3714ed,AllParts,{22.f})})};
            std::vector<Target> targets={{2,0x100,0x900,false}};
            // Nothing happens before the settle time...
            d.step(targets,l,api,1000,nullptr);CHECK(w.adds==0&&w.removes==0&&w.sets==0);
            run(d,w,api,targets,l,1250,Dress::SettleMs-250);CHECK(w.adds==0&&w.removes==0);
            // ...then one change a step: the unwanted off first, each wanted on, the variables last.
            uint64_t t=run(d,w,api,targets,l,1250+Dress::SettleMs-250,Dress::StepMs,&log);CHECK(w.removes==1&&w.adds==0);
            t=run(d,w,api,targets,l,t,Dress::StepMs,&log);CHECK(w.removes==1&&w.adds==1&&w.sets==0);
            t=run(d,w,api,targets,l,t,Dress::StepMs,&log);CHECK(w.adds==2&&w.sets==0);
            t=run(d,w,api,targets,l,t,Dress::StepMs,&log);CHECK(w.sets==1&&w.vars[0x100].size()==1);
            std::vector<uint64_t> want={A,B};std::sort(want.begin(),want.end());auto got=w.variations[0x100];std::sort(got.begin(),got.end());CHECK(got==want);
            CHECK(d.counters().adds==2&&d.counters().removes==1&&d.counters().vars==1);
            // Nothing more once it holds, also over a long time.
            t=run(d,w,api,targets,l,t,6000);CHECK(w.adds==2&&w.removes==1&&w.sets==1&&d.counters().again==0);
            // The game rebuilds the materials (the variable is gone): set again at the next check.
            w.vars[0x100].clear();t=run(d,w,api,targets,l,t,Dress::RecheckMs+Dress::StepMs*2);CHECK(w.sets==2&&d.counters().again==1);
            // A new copy is dressed again.
            w.alive.insert(0x300);targets[0].copy=0x300;t=run(d,w,api,targets,l,t,Dress::SettleMs+Dress::StepMs*6);CHECK(w.adds==4&&w.sets==3);
        }
        // A variation this game does not hold: left out, said once per retry, and nothing is removed for it.
        {
            World w;setup(w);auto api=w.api();Dress d;std::vector<std::string> log;
            w.variations[0x100]={C};
            Looks l;l.pieces={piece(0,{0xabcdef},{})};std::vector<Target> targets={{0,0x100,0x900,false}};
            uint64_t t=run(d,w,api,targets,l,1000,3000,&log);
            CHECK(w.adds==0&&w.removes==0&&d.counters().unresolved==1&&log.size()==1);
            t=run(d,w,api,targets,l,t,Dress::RetryMs+1000,&log);CHECK(d.counters().unresolved==2&&w.removes==0);
        }
        // A piece the sender said nothing about is left as it is (the copy's own variations and variables stay).
        {
            World w;setup(w);auto api=w.api();Dress d;w.variations[0x100]={C};w.vars[0x100]={var(5,0,{1.f})};
            Looks l;l.pieces={piece(1,{A},{})};std::vector<Target> targets={{0,0x100,0x900,false},{1,0x200,0x901,false}};
            run(d,w,api,targets,l,1000,4000);
            CHECK(w.variations[0x100]==std::vector<uint64_t>{C}&&w.vars[0x100].size()==1&&w.variations[0x200]==std::vector<uint64_t>{A});
        }
        // A refused variable is tried again later, not every step.
        {
            World w;setup(w);auto api=w.api();Dress d;w.refuseSet=true;
            Looks l;l.pieces={piece(0,{},{var(5,0,{1.f})})};std::vector<Target> targets={{0,0x100,0x900,false}};
            run(d,w,api,targets,l,1000,5000);CHECK(d.counters().refused==1&&w.sets==0);
            w.refuseSet=false;run(d,w,api,targets,l,6000,Dress::RetryMs);CHECK(w.sets==1);
        }
        // The pod: its light follows the BB tier, also when the piece has nothing else to say, and only on the pod.
        {
            World w;setup(w);auto api=w.api();Dress d;std::vector<std::string> log;
            Looks l;l.bb=Bb{20,FlagPod};std::vector<Target> targets={{4,0x100,0x900,true},{5,0x200,0x901,false}};
            w.variations[0x100]={C};
            uint64_t t=run(d,w,api,targets,l,1000,Dress::SettleMs+Dress::StepMs*5,&log);
            CHECK(w.vars[0x100].size()==2&&w.vars[0x200].empty()&&w.variations[0x100]==std::vector<uint64_t>{C}&&d.tier()==Tier::Calm);   // the pod's own variation stays
            auto intensity=[&](){for(auto& v:w.vars[0x100])if(v.hash==HashLightIntensity)return fromHalf(v.half[0]);return -1.f;};
            CHECK(intensity()==1.0f);
            l.bb=Bb{80,FlagPod};t=run(d,w,api,targets,l,t,Dress::StepMs*4);CHECK(d.tier()==Tier::Stressed&&intensity()==2.5f);   // changed at once: the tier moved, no settle
            l.bb=Bb{66,FlagPod};t=run(d,w,api,targets,l,t,Dress::StepMs*4);CHECK(d.tier()==Tier::Stressed&&intensity()==2.5f);   // the hysteresis keeps it
            l.bb=Bb{60,FlagPod};t=run(d,w,api,targets,l,t,Dress::StepMs*4);CHECK(d.tier()==Tier::Uneasy&&intensity()==1.5f);
            l.bb=Bb{60,uint8_t(FlagPod|FlagBlack)};t=run(d,w,api,targets,l,t,Dress::StepMs*4);CHECK(d.tier()==Tier::Out&&intensity()==0.f);
            CHECK(!log.empty());
        }
        // The light overrides a variable the sender sent for the same key; the pod target needs the BB to get a light.
        {
            World w;setup(w);auto api=w.api();Dress d;
            Looks l;l.pieces={piece(4,{},{var(HashLightIntensity,AllParts,{9.f})})};std::vector<Target> targets={{4,0x100,0x900,true}};
            run(d,w,api,targets,l,1000,3000);CHECK(w.vars[0x100].size()==1&&fromHalf(w.vars[0x100][0].half[0])==9.f);
            l.bb=Bb{10,FlagPod};run(d,w,api,targets,l,5000,3000);
            float got=-1;for(auto& v:w.vars[0x100])if(v.hash==HashLightIntensity)got=fromHalf(v.half[0]);CHECK(got==1.0f);
        }
        // Dressers: a player not listed is forgotten; no looks from a player, nothing is done for him.
        {
            World w;setup(w);auto api=w.api();Dressers ds;
            Looks l;l.pieces={piece(0,{},{var(5,0,{1.f})})};
            Dressers::Wearer a;a.key=1;a.targets={{0,0x100,0x900,false}};a.looks=l;Dressers::Wearer b;b.key=2;b.targets={{0,0x200,0x901,false}};
            for(uint64_t t=1000;t<3000;t+=250)ds.tick({a,b},api,t,nullptr);
            CHECK(ds.size()==1&&ds.of(1)&&!ds.of(2)&&w.vars[0x100].size()==1&&w.vars[0x200].empty());
            ds.tick({b},api,4000,nullptr);CHECK(ds.size()==0);
        }
        // One change a step, over all the pieces.
        {
            World w;setup(w);auto api=w.api();Dress d;
            Looks l;l.pieces={piece(0,{},{var(5,0,{1.f})}),piece(1,{},{var(6,0,{1.f})})};std::vector<Target> targets={{0,0x100,0x900,false},{1,0x200,0x901,false}};
            d.step(targets,l,api,1000,nullptr);d.step(targets,l,api,1250,nullptr);CHECK(w.sets==0);
            d.step(targets,l,api,1500,nullptr);CHECK(w.sets==1);
            d.step(targets,l,api,1600,nullptr);CHECK(w.sets==1);   // not before the next step
            d.step(targets,l,api,1750,nullptr);CHECK(w.sets==2);
        }
        {   // a settled body is left alone until the recheck; any change is looked at at once
            World w;setup(w);auto api=w.api();Dressers ds;Looks l;l.pieces={piece(0,{},{var(5,0,{1.f})})};
            std::vector<Dressers::Wearer> on(1);on[0].key=7;on[0].targets={{0,0x100,0x900,false}};on[0].looks=l;
            ds.tick(on,api,1000,nullptr);CHECK(!ds.settled(1000));ds.tick(on,api,1500,nullptr);CHECK(w.sets==1&&!ds.settled(1500));
            ds.tick(on,api,1750,nullptr);CHECK(w.sets==1&&ds.settled(1750)&&ds.settled(1749+Dress::RecheckMs)&&!ds.settled(1750+Dress::RecheckMs));
            const Idle::Shown a{7,l,{{0x900,0x100}}};auto other=a;other.copies[0].second=0x101;auto bb=a;bb.looks.bb=Bb{};
            Idle idle;CHECK(!idle.skip(1,{a},true,1000));CHECK(idle.skip(1,{a},true,1250));
            CHECK(!idle.skip(1,{a},false,1500));CHECK(!idle.skip(1,{other},true,1750));CHECK(!idle.skip(1,{bb},true,2000));
            CHECK(!idle.skip(2,{bb},true,2250));CHECK(!idle.skip(2,{},true,2500));CHECK(idle.skip(2,{},true,2499+Dress::RecheckMs));
            CHECK(!idle.skip(2,{},true,2500+Dress::RecheckMs));}
    }
    // ---- the model parts a copy has (partOk; tester crash 2026-12-15) ----
    {
        Mem m;
        // The image for the region checks: a data section with the vtables, a code section the slots point into (never read).
        const uint64_t code=0x7000000000ull;const uint64_t rdata=m.alloc(0x400);
        m.sampler.sections={{code,0x100000,true},{rdata,0x400,false}};
        auto vtable=[&](uint64_t at,uint64_t fn){for(uint64_t slot=0;slot<=PartSlotKind;slot+=8)m.put(at+slot,fn);};
        vtable(rdata,code+0x100);                                    // a part's vtable: every slot in the code
        vtable(rdata+0x100,rdata+0x10);                              // a vtable in the data whose slots point at data
        const uint64_t heapVt=m.alloc(0x80);vtable(heapVt,heapVt+0x40);   // the crash: a "vtable" in the heap, its slot in the heap
        auto part=[&](uint64_t vt){uint64_t o=m.alloc(0x40);m.put(o,vt);return o;};
        auto p=makePiece(m,{},{});const uint64_t data=m.alloc(8*8);
        for(unsigned i=0;i<4;++i)m.put(data+8*i,part(rdata));
        m.put(data+8*4,part(rdata));      // past the count: a stale part from before, still looking like one
        m.put(data+8*5,part(heapVt));     // past the count: what the crash's data[4] held
        m.put<int32_t>(p.apd+ApdParts,4);m.put<int32_t>(p.apd+ApdParts+4,6);m.put(p.apd+ApdPartArray,data);
        CHECK(modelParts(m.sampler,p.entity)==std::optional<uint32_t>(4));
        for(uint16_t i=0;i<4;++i)CHECK(partOk(m.sampler,p.entity,i));
        CHECK(!partOk(m.sampler,p.entity,4)&&!partOk(m.sampler,p.entity,5)&&!partOk(m.sampler,p.entity,MaxPartsMask-1));
        CHECK(partOk(m.sampler,p.entity,AllParts));
        // Within the count but not one of the game's parts: a heap vtable, slots into the data, no object.
        m.put(data+8*1,part(heapVt));CHECK(!partOk(m.sampler,p.entity,1));
        m.put(data+8*2,part(rdata+0x100));CHECK(!partOk(m.sampler,p.entity,2));
        m.put<uint64_t>(data+8*3,0);CHECK(!partOk(m.sampler,p.entity,3));
        CHECK(partOk(m.sampler,p.entity,0));
        // No parts yet: only every part.
        m.put<int32_t>(p.apd+ApdParts,0);CHECK(modelParts(m.sampler,p.entity)==std::optional<uint32_t>(0)&&!partOk(m.sampler,p.entity,0)&&partOk(m.sampler,p.entity,AllParts));
        // A count that does not check out (negative, above the capacity) or no array: nothing, no part.
        m.put<int32_t>(p.apd+ApdParts,-1);CHECK(!modelParts(m.sampler,p.entity)&&!partOk(m.sampler,p.entity,0));
        m.put<int32_t>(p.apd+ApdParts,7);CHECK(!modelParts(m.sampler,p.entity)&&!partOk(m.sampler,p.entity,0));
        m.put<int32_t>(p.apd+ApdParts,4);m.put<uint64_t>(p.apd+ApdPartArray,0);CHECK(!modelParts(m.sampler,p.entity)&&!partOk(m.sampler,p.entity,0));
        // Not the entity's own ArtPartsData; no entity.
        auto other=makePiece(m,{},{});m.put(other.apd+ApdOwner,uint64_t(0x1234));
        CHECK(!modelParts(m.sampler,other.entity)&&!partOk(m.sampler,other.entity,AllParts));
        CHECK(!modelParts(m.sampler,0)&&!partOk(m.sampler,0,AllParts));
    }
    // ---- dressing a copy of another model (the tester's sequence, 2026-12-15) ----
    // The host dressed the joiner's body while that player's character body was being made: pieces 0 and 1 (the pod) got their
    // every-part variables, then piece 3 the sender's part-indexed ones (bottom light on part 1, 0x7bd1fee2 on parts 3 and 4).
    // The host's copy of piece 3 had 4 parts: part 4 went to the game, which called through data[4] (a heap pointer). Now a
    // part the copy does not have is left out, said once, and never passed; the rest of the look still goes on.
    {
        World w;w.alive={0x100,0x200,0x300,0x301};w.parts[0x300]=4;auto api=w.api();Dress d;std::vector<std::string> log;
        Looks l;l.bb=Bb{0,FlagPod};
        l.pieces={piece(0,{},{var(0x32d5ae44,AllParts,{0.02f}),var(0x3a3714ed,AllParts,{13.f})}),
                  piece(1,{},{var(0x94f9e,AllParts,{0.09f}),var(0x0e31c57a,AllParts,{1.f}),var(0x79c2f0fa,AllParts,{0.f})}),
                  piece(3,{},{var(HashBottomLightColour,1,{0.01f,0.1f,1.f}),var(HashBottomLightIntensity,1,{200.f}),var(0x7bd1fee2,3,{1.f}),var(0x7bd1fee2,4,{1.f})})};
        std::vector<Target> targets={{0,0x100,0x900,false},{1,0x200,0x901,true},{3,0x300,0x903,false}};
        auto said=[&]{return std::count_if(log.begin(),log.end(),[](const std::string& r){return r.find("has no such part")!=std::string::npos;});};
        uint64_t t=run(d,w,api,targets,l,1000,Dress::SettleMs+Dress::StepMs*20,&log);
        CHECK(w.crashes==0);
        CHECK(w.vars[0x100].size()==2&&w.vars[0x200].size()==5);   // the pod: its three and the BB's light
        CHECK(w.vars[0x300].size()==3&&std::none_of(w.vars[0x300].begin(),w.vars[0x300].end(),[](const Var& v){return v.part==4;}));
        CHECK(d.counters().noPart==1&&said()==1);
        // It settles: the part it does not have is not asked for again and again, nor said again.
        const unsigned sets=w.sets;t=run(d,w,api,targets,l,t,Dress::RecheckMs*3,&log);
        CHECK(w.sets==sets&&w.crashes==0&&d.counters().noPart==1&&said()==1&&d.settled(t-Dress::StepMs));
        // The copy is made again under it (another model, two parts): asked again, for the new copy.
        w.parts[0x301]=2;targets[2].copy=0x301;t=run(d,w,api,targets,l,t,Dress::SettleMs+Dress::StepMs*20,&log);
        CHECK(w.crashes==0&&w.vars[0x301].size()==2&&d.counters().noPart==3&&said()==3);
        // A new want is asked again too.
        l.pieces[2].vars[3]=var(0x7bd1fee2,4,{0.5f});t=run(d,w,api,targets,l,t,Dress::SettleMs+Dress::StepMs*20,&log);
        CHECK(w.crashes==0&&w.vars[0x301].size()==2&&d.counters().noPart==5);
        // An Api that cannot tell: only the variables for every part are set.
        World w2;w2.alive={0x100,0x300};w2.parts[0x300]=4;auto api2=w2.api();api2.part=nullptr;Dress d2;
        run(d2,w2,api2,{{0,0x100,0x900,false},{3,0x300,0x903,false}},l,1000,Dress::SettleMs+Dress::StepMs*20);
        CHECK(w2.crashes==0&&w2.vars[0x100].size()==2&&w2.vars[0x300].empty()&&d2.counters().noPart==4);
    }
    if(failures)return 1;
    std::printf("gearlook tests passed\n");
    return 0;
}
