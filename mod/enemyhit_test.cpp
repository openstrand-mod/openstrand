// Hits on an enemy's copy (enemyhit.h): the ACT container carries animation samples, hits, acks and conditions within the
// budget and reads a legacy payload; the Sender resends until acked and merges bursts; the Receiver applies each hit once
// (wrap safe, re-acking duplicates, leaving hits on members that are not its own); conditions come from the current
// authority only, newest rev wins, and the puppet changes only after the grace. A simulated three-game network (loss,
// duplicates, reordering, a hand-over in flight) ends with every hit applied exactly once.
#include "enemyhit.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <map>
#include <queue>
#include <random>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod::enemyhit;
using namespace mod::enemyact;
namespace en=mod::enemies;
namespace {
static_assert(mod::enemyanim::Version<0x40&&Magic>=0x40,"the container cannot be taken for a plain enemyanim payload");
Hit hit(uint64_t key,float life=5,uint8_t kind=1,uint8_t cond=en::Up){Hit h;h.key=key;h.life=life;h.stamina=1;h.kind=kind;h.condition=cond;h.direction=100;h.flags=FlagHeavy;return h;}
uint8_t Up_(){return en::Up;}
bool throws(auto f){try{f();}catch(const std::invalid_argument&){return true;}return false;}
mod::enemyanim::Sample sample(uint64_t key,int values=0){
    mod::enemyanim::Sample s;s.key=key;s.at={1.25,-2.5,30};s.heading=0.5;s.layout=0xabcdef01;s.records=uint8_t(values+2);
    for(int i=0;i<values;++i){mod::enemyanim::Value v;v.index=uint8_t(i);v.kind=mod::enemyanim::Kind::Float;float f=1.5f+float(i);std::memcpy(&v.raw[0],&f,4);s.values.push_back(v);}
    return s;
}
Payload full(){
    Payload p;p.anim={sample(7,3),sample(8)};
    p.hits={hit(11,2.5f),hit(12,7,3,en::Knocked)};p.hits[0].seq=65535;p.hits[1].seq=3;p.hits[1].ageMs=120;p.hits[1].direction=-1234;
    p.acks={{9,11,65535},{4,12,3}};
    p.says={{11,en::Up,1000,500,3,2},{12,en::Fainted,0,1000,255,1}};
    return p;
}
std::vector<uint8_t> enc(const Payload& p){return encodeAct(p);}
bool refused(const std::vector<uint8_t>& b){return !decodeAct(b.data(),b.size()).has_value();}
void put16(std::vector<uint8_t>& b,size_t at,unsigned v){b[at]=uint8_t(v);b[at+1]=uint8_t(v>>8);}
// Where a section starts in a container, by id (npos when absent).
size_t sectionAt(const std::vector<uint8_t>& b,uint8_t id){
    for(size_t i=1;i+3<=b.size();){size_t len=b[i+1]|(size_t(b[i+2])<<8);if(b[i]==id)return i;i+=3+len;}
    return std::string::npos;
}
void container(){
    Payload p=full();
    auto bytes=enc(p);
    CHECK(!bytes.empty()&&bytes[0]==0x41&&bytes.size()<=mod::enemyanim::PayloadMax);
    auto got=decodeAct(bytes.data(),bytes.size());
    CHECK(got&&got->hits==p.hits&&got->acks==p.acks&&got->says==p.says&&got->anim.size()==2);
    if(got&&got->anim.size()==2){CHECK(got->anim[0].key==7&&got->anim[0].values.size()==3&&got->anim[1].key==8);}
    // each section alone
    Payload h;h.hits=p.hits;auto hb=enc(h);auto hg=decodeAct(hb.data(),hb.size());CHECK(hg&&hg->hits==p.hits&&hg->acks.empty()&&hg->anim.empty()&&hg->says.empty());
    Payload a;a.acks=p.acks;auto ab=enc(a);auto ag=decodeAct(ab.data(),ab.size());CHECK(ag&&ag->acks==p.acks&&ag->hits.empty());
    Payload c;c.says=p.says;size_t sent=0;auto cb=encodeAct(c,mod::enemyanim::PayloadMax,&sent);auto cg=decodeAct(cb.data(),cb.size());CHECK(cg&&cg->says==p.says&&sent==2);
    CHECK(enc(Payload{}).empty());
    // extremes
    Payload x;Hit e=hit(KeyMax,0);e.seq=0;e.life=LifeMax;e.stamina=LifeMax;e.condition=en::Dead;e.direction=32767;e.flags=3;e.ageMs=AgeMax;x.hits={e};
    x.says={{KeyMax,en::Dead,1000,0,0}};
    auto xb=enc(x);auto xg=decodeAct(xb.data(),xb.size());CHECK(xg&&xg->hits==x.hits&&xg->says==x.says);
}
void legacy(){
    auto plain=mod::enemyanim::encode({sample(5,2),sample(6)});
    CHECK(!plain.empty()&&plain[0]<0x40);
    auto got=decodeAct(plain.data(),plain.size());
    CHECK(got&&got->anim.size()==2&&got->hits.empty()&&got->acks.empty()&&got->says.empty()&&got->anim[0].key==5);
    plain.push_back(0);CHECK(refused(plain));   // a legacy payload is judged by enemyanim
    std::vector<uint8_t> bad{0x3f,1};CHECK(refused(bad));
}
void unknownSections(){
    auto good=enc(full());
    std::vector<uint8_t> b{Magic,9,3,0,1,2,3,0,0,0};   // an unknown id with 3 bytes, then another with none
    b.insert(b.end(),good.begin()+1,good.end());
    auto got=decodeAct(b.data(),b.size());
    CHECK(got&&got->hits==full().hits&&got->says==full().says);
    std::vector<uint8_t> only{Magic,200,2,0,9,9};auto og=decodeAct(only.data(),only.size());CHECK(og&&og->hits.empty());
}
void poses(){
    Payload p=full();
    size_t room=poseRoom(p);
    CHECK(room>0&&room<mod::enemyanim::PayloadMax);
    p.poses.assign(room,0x5a);
    auto b=encodeAct(p);
    CHECK(b.size()<=mod::enemyanim::PayloadMax);
    auto g=decodeAct(b.data(),b.size());
    CHECK(g&&g->poses==p.poses&&g->hits==p.hits&&g->says==p.says&&g->anim.size()==2);
    p.poses.assign(room+1,0x5a);   // too big: left out whole, the rest as without
    auto b2=encodeAct(p);
    p.poses.clear();
    CHECK(b2==encodeAct(p));
    CHECK(b2.size()<=mod::enemyanim::PayloadMax);
    // a payload of poses alone; a section of length 0 and a second one are malformed
    Payload only;only.poses={1,2,3};
    auto ob=encodeAct(only);CHECK(ob.size()==1+3+3);
    auto og=decodeAct(ob.data(),ob.size());CHECK(og&&og->poses==only.poses);
    std::vector<uint8_t> z{Magic,SectionPoses,0,0};CHECK(refused(z));
    std::vector<uint8_t> two=ob;two.insert(two.end(),ob.begin()+1,ob.end());CHECK(refused(two));
    CHECK(poseRoom(Payload{})==mod::enemyanim::PayloadMax-1-3);
}
void malformed(){
    auto good=enc(full());
    // truncation: only whole sections are a payload
    std::vector<size_t> bounds{1};
    for(size_t i=1;i<good.size();){i+=3+(good[i+1]|(size_t(good[i+2])<<8));bounds.push_back(i);}
    CHECK(bounds.back()==good.size());
    for(size_t k=1;k<good.size();++k){
        bool whole=std::find(bounds.begin(),bounds.end(),k)!=bounds.end();
        CHECK(decodeAct(good.data(),k).has_value()==whole);
    }
    CHECK(!decodeAct(good.data(),0));
    auto t=good;t.push_back(0);CHECK(refused(t));
    t=good;t.push_back(1);t.push_back(0);CHECK(refused(t));
    t=good;t[0]=0x42;CHECK(refused(t));t[0]=0x40;CHECK(refused(t));t[0]=0xff;CHECK(refused(t));
    // a known section twice
    size_t hs=sectionAt(good,SectionHits);std::vector<uint8_t> twice=good;size_t hl=3+(good[hs+1]|(size_t(good[hs+2])<<8));
    twice.insert(twice.end(),good.begin()+long(hs),good.begin()+long(hs+hl));CHECK(refused(twice));
    // counts and lengths
    size_t hits=hs;
    t=good;t[hits+3]=0;CHECK(refused(t));
    t=good;t[hits+3]=17;CHECK(refused(t));
    t=good;t[hits+3]=3;CHECK(refused(t));                                  // count disagrees with the length
    t=good;put16(t,hits+1,(good[hits+1]|(good[hits+2]<<8))+1);CHECK(refused(t));
    size_t body=hits+4;   // first hit: key 7, seq 2, life 4, stamina 4, kind, condition, direction 2, flags, age 4
    auto setf=[&](size_t at,float f){std::memcpy(&t[at],&f,4);};
    t=good;setf(body+9,std::numeric_limits<float>::quiet_NaN());CHECK(refused(t));
    t=good;setf(body+9,std::numeric_limits<float>::infinity());CHECK(refused(t));
    t=good;setf(body+9,-1.f);CHECK(refused(t));
    t=good;setf(body+9,2e9f);CHECK(refused(t));
    t=good;setf(body+13,std::numeric_limits<float>::quiet_NaN());CHECK(refused(t));
    t=good;setf(body+13,-3.f);CHECK(refused(t));
    t=good;t[body+18]=4;CHECK(refused(t));                                  // not a condition
    t=good;t[body+18]=Up_();CHECK(!refused(t));
    t=good;t[body+19]=0;t[body+20]=0x80;CHECK(refused(t));                  // direction -32768
    t=good;t[body+21]=8;CHECK(refused(t));                                  // unknown flag
    t=good;t[body+21]=FlagThreatOnly;CHECK(!refused(t));
    t=good;for(int i=0;i<7;++i)t[body+i]=0;CHECK(refused(t));               // key 0
    t=good;t[body+6]=0x10;CHECK(refused(t));                                // key above 2^52
    t=good;put16(t,body+22,0);t[body+24]=0xff;t[body+25]=0xff;CHECK(refused(t));   // age beyond a minute
    // acks, conditions
    size_t as=sectionAt(good,SectionAcks);
    t=good;t[as+3]=0;CHECK(refused(t));
    t=good;for(int i=0;i<8;++i)t[as+4+i]=0;CHECK(refused(t));               // to nobody
    size_t ss=sectionAt(good,SectionConditions);
    t=good;t[ss+3]=0;CHECK(refused(t));
    t=good;t[ss+4+7]=9;CHECK(refused(t));
    t=good;put16(t,ss+4+8,1001);CHECK(refused(t));
    t=good;put16(t,ss+4+10,1001);CHECK(refused(t));
    t=good;t[ss+4+13]=3;CHECK(refused(t));                                  // engaged beyond 2
    t=good;t[ss+4+13]=0;CHECK(!refused(t));
    // animation section
    size_t ans=sectionAt(good,SectionAnim);
    t=good;t[ans+3]=0;CHECK(refused(t));
    t=good;t[ans]=SectionAnim;t.resize(ans+3);put16(t,ans+1,0);CHECK(refused(t));
}
void fuzz(){
    std::mt19937_64 rng(7);
    auto good=enc(full());
    auto plain=mod::enemyanim::encode({sample(5,2),sample(6)});
    size_t okCount=0;
    for(int i=0;i<20000;++i){
        std::vector<uint8_t> b;
        int mode=i%4;
        if(mode==0){b.resize(rng()%300);for(auto& x:b)x=uint8_t(rng());}
        else if(mode==1){b.resize(rng()%300);for(auto& x:b)x=uint8_t(rng());if(!b.empty())b[0]=rng()&1?Magic:uint8_t(rng()%0x40);}
        else{b=mode==2?good:plain;int n=1+int(rng()%4);for(int k=0;k<n;++k)b[rng()%b.size()]=uint8_t(rng());if(rng()%5==0)b.resize(rng()%b.size());}
        auto got=decodeAct(b.data(),b.size());
        if(got){++okCount;for(const auto& h:got->hits)CHECK(valid(h));for(const auto& s:got->says)CHECK(valid(s));for(const auto& a:got->acks)CHECK(valid(a));}
    }
    CHECK(okCount>0);
}
void budget(){
    Payload p;for(int i=0;i<16;++i){p.hits.push_back(hit(100+uint64_t(i),float(i)));p.hits.back().seq=uint16_t(i);p.acks.push_back({3,200+uint64_t(i),uint16_t(i)});}
    for(int i=0;i<32;++i)p.says.push_back({300+uint64_t(i),en::Up,1000,1000,uint8_t(i)});
    for(int i=0;i<12;++i)p.anim.push_back(sample(500+uint64_t(i),40));
    for(size_t b=700;b<=1100;b+=100){
        size_t sent=0;auto bytes=encodeAct(p,b,&sent);
        CHECK(bytes.size()<=b);
        auto got=decodeAct(bytes.data(),bytes.size());
        CHECK(got&&got->hits==p.hits&&got->acks==p.acks&&got->says.size()==sent&&sent<=32);
        if(got)CHECK(sent==0||std::equal(got->says.begin(),got->says.end(),p.says.begin()));
    }
    // the animation gets what is left: with a few hits it still has room for whole samples, never beyond the budget
    Payload q;q.hits={hit(5)};for(int i=0;i<12;++i)q.anim.push_back(sample(500+uint64_t(i),40));
    auto bytes=encodeAct(q);auto got=decodeAct(bytes.data(),bytes.size());
    CHECK(bytes.size()<=mod::enemyanim::PayloadMax&&got&&got->anim.size()>=2&&got->anim.size()<12&&got->hits.size()==1);
    CHECK(bytes.size()>mod::enemyanim::PayloadMax-2*(7+12+2+4+1+1+1+1+1+40*6+3));   // whole samples fill it up to one sample
    // a budget the hits do not fit, a list too long, invalid entries
    CHECK(throws([&]{encodeAct(p,100);}));
    Payload l;l.hits.assign(17,hit(1));CHECK(throws([&]{encodeAct(l);}));
    l=Payload{};l.acks.assign(17,Ack{1,1,1});CHECK(throws([&]{encodeAct(l);}));
    l=Payload{};l.hits={hit(0)};CHECK(throws([&]{encodeAct(l);}));
    l=Payload{};l.hits={hit(1,std::numeric_limits<float>::quiet_NaN())};CHECK(throws([&]{encodeAct(l);}));
    l=Payload{};l.hits={hit(1,-2)};CHECK(throws([&]{encodeAct(l);}));
    l=Payload{};l.hits={hit(1,1e9f)};CHECK(throws([&]{encodeAct(l);}));
    l=Payload{};l.says={{1,9,0,0,0}};CHECK(throws([&]{encodeAct(l);}));
    // 32 conditions alone fit
    Payload c;for(int i=0;i<40;++i)c.says.push_back({1+uint64_t(i),en::Up,1,1,0});size_t sent=0;encodeAct(c,mod::enemyanim::PayloadMax,&sent);CHECK(sent==32);
}
void points_(){
    Hit h=hit(1,0);h.flags=0;
    CHECK(points(h)==0.5);
    h.life=25;CHECK(std::fabs(points(h)-1.0)<1e-9);
    h.life=1e5f;CHECK(points(h)==4);
    h.life=1e5f;h.flags=3;CHECK(points(h)==4);
    h.life=10;h.flags=FlagHeavy;double heavy=points(h);h.flags=0;CHECK(heavy>points(h));
    h.flags=FlagTied;CHECK(points(h)>0.5+10/50.0);
    h.life=std::numeric_limits<float>::quiet_NaN();h.flags=0;CHECK(points(h)==0.5);
    h.life=-5;CHECK(points(h)==0.5);
}
const auto anyAuth=[](uint64_t,uint64_t){return true;};
const auto anyPlayer=[](uint64_t){return true;};
void sender(){
    Sender s(65534);
    auto a=s.add(hit(1,2,1),1000);CHECK(a&&*a==65534);
    auto b=s.add(hit(2,3,1),1500);CHECK(b&&*b==65535);
    auto c=s.add(hit(3,3,1),1500);CHECK(c&&*c==0);   // the seq wraps
    CHECK(!s.add(hit(0),0)&&!s.add(hit(1,std::numeric_limits<float>::quiet_NaN()),0)&&s.counters().rejected==2);
    auto p=s.pending(1500);
    CHECK(p.size()==3&&p[0].key==1&&p[1].key==2&&p[2].key==3&&p[0].ageMs==500&&p[1].ageMs==0);   // oldest first
    CHECK(s.pending(1600).empty()&&s.pending(1649).empty());
    p=s.pending(1650);CHECK(p.size()==3);   // 150 ms after the send
    CHECK(s.inFlight(2));
    CHECK(s.ack(9,2,65535,anyAuth)&&!s.ack(9,2,65535,anyAuth)&&!s.inFlight(2)&&s.size()==2);
    CHECK(!s.ack(9,3,5,anyAuth));   // another seq
    p=s.pending(1800);CHECK(p.size()==2&&p[0].key==1&&p[1].key==3);
    p=s.pending(3999);CHECK(p.size()==2&&s.counters().expired==0);   // 2999 ms old
    p=s.pending(4150);CHECK(p.size()==1&&p[0].key==3&&s.counters().expired==1);   // key 1 is 3150 ms old: gone
    Sender t;t.add(hit(1),0);
    CHECK(t.pending(0).size()==1);
    for(uint64_t k=150;k<3000;k+=150)CHECK(t.pending(k).size()==1);   // resent every 150 ms until 3 s
    CHECK(t.pending(3000).empty()&&t.size()==0&&t.counters().expired==1);
    // at most 16 at a time, oldest first; the rest next time
    Sender m;for(int i=0;i<20;++i)m.add(hit(10+uint64_t(i),1,uint8_t(i)),uint64_t(i*10));
    auto first=m.pending(500);CHECK(first.size()==HitsMax&&first[0].key==10&&first[15].key==25&&m.size()==20);
    auto second=m.pending(501);CHECK(second.size()==4&&second[0].key==26);
    // a full queue drops the oldest
    Sender f;for(size_t i=0;i<PendingMax+5;++i)f.add(hit(1+i,1,uint8_t(i)),0);CHECK(f.size()==PendingMax&&f.counters().dropped==5);
}
void merging(){
    Sender s;
    auto a=s.add(hit(5,2,1),1000);
    auto b=s.add(hit(5,3,1),1100);   // same member and kind within 100 ms
    CHECK(a&&b&&*a==*b&&s.size()==1&&s.counters().merged==1);
    auto p=s.pending(1100);CHECK(p.size()==1&&p[0].life==5&&p[0].stamina==2&&p[0].flags==FlagHeavy);
    auto c=s.add(hit(5,4,1),1100);CHECK(c&&*c!=*a&&s.size()==2);   // the first was sent: no merge
    auto d=s.add(hit(5,1,2),1160);CHECK(d&&*d!=*c);                 // another kind
    auto e=s.add(hit(6,1,1),1160);CHECK(e&&*e!=*d);                 // another member
    auto f=s.add(hit(7,1,1),2000);auto g=s.add(hit(7,1,1),2101);CHECK(f&&g&&*f!=*g);   // too late
    Hit tied=hit(8,1,1,en::Knocked);tied.flags=FlagTied;tied.direction=9;
    s.add(hit(8,1,1),3000);auto m=s.add(tied,3050);CHECK(m);
    auto q=s.pending(3050);bool found=false;for(const auto& h:q)if(h.key==8){found=true;CHECK(h.life==2&&h.flags==(FlagTied|FlagHeavy)&&h.condition==en::Knocked&&h.direction==9);}CHECK(found);
    Sender cap;cap.add(hit(1,LifeMax),0);cap.add(hit(1,LifeMax),10);auto cq=cap.pending(10);CHECK(cq.size()==1&&cq[0].life==LifeMax);
}
std::vector<Applied> takeAll(Receiver& r,uint64_t from,std::vector<Hit> hits,uint64_t now,bool mine=true){return r.take(from,hits,[&](uint64_t){return mine;},now);}
Hit seqd(uint64_t key,uint16_t seq){Hit h=hit(key);h.seq=seq;return h;}
void receiver(){
    Receiver r;
    auto ap=takeAll(r,2,{seqd(1,10),seqd(2,11)},100);
    CHECK(ap.size()==2&&ap[0].from==2&&ap[0].hit.seq==10&&ap[1].hit.seq==11);
    CHECK(takeAll(r,2,{seqd(1,10),seqd(2,11)},150).empty());          // again: nothing
    CHECK(takeAll(r,2,{seqd(1,12),seqd(1,12)},160).size()==1);        // twice in one payload
    CHECK(takeAll(r,3,{seqd(1,10)},170).size()==1);                   // another sender, the same seq
    CHECK(r.counters().duplicates==3);
    // acks: to the sender, repeated for 1 s, refreshed by a duplicate
    auto a=r.acks(170);CHECK(a.size()==4);
    bool has=false;for(const auto& x:a)if(x.toPlayer==2&&x.key==2&&x.seq==11)has=true;CHECK(has);
    CHECK(r.acks(1099).size()==4);                                    // 99 + 1000 > ... newest was 170, all live until 1170
    CHECK(r.acks(1160).size()>=1);
    takeAll(r,2,{seqd(1,10)},1200);                                   // re-acked
    auto late=r.acks(1300);CHECK(late.size()==1&&late[0].seq==10&&late[0].toPlayer==2);
    CHECK(r.acks(2199).size()==1&&r.acks(2200).empty());
    // a hit for a member that is not ours: no apply, no ack, and it still delivers later
    Receiver n;
    auto none=n.take(2,{seqd(9,1)},[](uint64_t){return false;},0);
    CHECK(none.empty()&&n.acks(1).empty()&&n.counters().notMine==1);
    auto later=n.take(2,{seqd(9,1)},[](uint64_t){return true;},150);CHECK(later.empty()&&n.counters().settling==1);   // it became ours between the two: it settles first
    later=n.take(2,{seqd(9,1)},[](uint64_t){return true;},1000);CHECK(later.size()==1&&n.acks(1001).size()==1);   // and still delivers
    // arrival out of order
    Receiver o;size_t total=0;for(uint16_t q:{5,3,4,1,2,5,3,0,4})total+=takeAll(o,2,{seqd(1,q)},10).size();CHECK(total==6);
    // across the wrap and a window of 256
    Receiver w;size_t applied=0;
    for(uint32_t i=0;i<400;++i)applied+=takeAll(w,2,{seqd(1,uint16_t(65400+i))},i).size();
    CHECK(applied==400);
    CHECK(takeAll(w,2,{seqd(1,uint16_t(65400+399)),seqd(1,uint16_t(65400+300)),seqd(1,uint16_t(65400+144))},500).empty());   // the last 256 are remembered
    Receiver ord;CHECK(takeAll(ord,2,{seqd(1,65535)},0).size()==1&&takeAll(ord,2,{seqd(1,0)},1).size()==1&&takeAll(ord,2,{seqd(1,1)},2).size()==1);   // a wrapped seq is a new one
    CHECK(takeAll(ord,2,{seqd(1,65534)},3).size()==1&&takeAll(ord,2,{seqd(1,65534)},4).empty());   // behind the newest, once
    // invalid hits are not applied
    Hit bad=hit(1);bad.life=-1;Receiver v;CHECK(takeAll(v,2,{bad},0).empty()&&v.acks(0).empty());
    // forget a silent sender after 60 s
    Receiver g;takeAll(g,2,{seqd(1,1)},0);takeAll(g,3,{seqd(1,1)},50000);CHECK(g.senders()==2);
    takeAll(g,3,{seqd(1,2)},59999);CHECK(g.senders()==2);
    takeAll(g,3,{seqd(1,3)},60000);CHECK(g.senders()==1&&g.counters().forgotten==1);
    CHECK(takeAll(g,2,{seqd(1,1)},60001).size()==1);                  // forgotten: new
    // more than 16 acks: the newest first
    Receiver m;for(uint16_t i=0;i<20;++i)takeAll(m,2,{seqd(1,i)},uint64_t(i));
    auto ma=m.acks(20);CHECK(ma.size()==AcksMax&&ma[0].seq==19);
}
void handover(){
    // hits heard acked elsewhere are never applied here
    Receiver r;
    r.heard(5,{{2,1,7}},anyAuth,anyPlayer,0);
    CHECK(takeAll(r,2,{seqd(1,7)},10).empty()&&r.acks(10).size()==1);   // acked for the sender: it is applied somewhere
    CHECK(takeAll(r,2,{seqd(1,8)},10).size()==1);
    r.heard(5,{Ack{0,1,1}},anyAuth,anyPlayer,0);   // invalid ack ignored
    // a member gained by a hand-over: its hits wait for SettleMs, and the old authority's acks arrive meanwhile
    Receiver g;g.gained(1,1000);
    CHECK(takeAll(g,2,{seqd(1,1),seqd(1,2)},1100).empty()&&g.acks(1100).empty()&&g.counters().settling==2);
    g.heard(5,{{2,1,1}},anyAuth,anyPlayer,1500);
    CHECK(takeAll(g,2,{seqd(1,1),seqd(1,2),seqd(5,3)},1600).size()==1);   // seq 1 was acked elsewhere; seq 2 still waits
    auto after=takeAll(g,2,{seqd(1,1),seqd(1,2)},1800);CHECK(after.size()==1&&after[0].hit.seq==2);
    CHECK(takeAll(g,2,{seqd(1,9)},1801).size()==1);   // the settle is over for good
}
void conditions(){
    Speaker sp;
    sp.set(1,en::Up,1000,1000);sp.set(2,en::Up,900,1000);
    auto d=sp.due(0);CHECK(d.size()==2&&d[0].rev==0);
    CHECK(sp.due(100).empty()&&sp.due(499).empty());
    CHECK(sp.due(500).size()==2);                                      // at least every 500 ms
    sp.set(1,en::Up,1000,1000);CHECK(sp.due(600).empty());             // nothing changed: no new rev
    sp.set(1,en::Knocked,0,1000);d=sp.due(600);CHECK(d.size()==1&&d[0].key==1&&d[0].rev==1&&d[0].condition==en::Knocked);
    sp.set(2,en::Up,5000,7);d=sp.due(601);CHECK(d.size()==1&&d[0].life==1000&&d[0].stamina==7&&d[0].rev==1);   // clamped
    sp.set(1,en::Up,1,1);sp.set(2,en::Up,1,1);sp.set(2,en::Up,2,2);d=sp.due(602,1);CHECK(d.size()==1);   // at most max
    sp.forget(1);sp.forget(2);CHECK(sp.due(9999).empty());
    Speaker wrap;wrap.set(1,en::Up,1000,1000);for(int i=0;i<256;++i){wrap.set(1,i&1?en::Up:en::Knocked,1000,1000);}
    CHECK(wrap.due(0)[0].rev==0);   // 256 changes wrap the rev
    // receiving
    auto authority=[](uint64_t){return uint64_t(5);};
    Conditions c;
    auto say=[](uint8_t cond,uint8_t rev,uint16_t life=1000){Say s;s.key=1;s.condition=cond;s.life=life;s.rev=rev;return s;};
    c.hear(6,{say(en::Knocked,1)},authority,100);CHECK(!c.latest(1,100));   // not the authority
    c.hear(5,{say(en::Up,10)},authority,100);CHECK(c.latest(1,100)&&c.latest(1,100)->say.rev==10);
    c.hear(5,{say(en::Knocked,11,0)},authority,150);CHECK(c.latest(1,150)->say.condition==en::Knocked);
    c.hear(5,{say(en::Up,10)},authority,160);CHECK(c.latest(1,160)->say.condition==en::Knocked);   // a late packet cannot undo it
    c.hear(5,{say(en::Up,11)},authority,170);CHECK(c.latest(1,170)->say.condition==en::Knocked&&c.latest(1,170)->at==170);   // same rev refreshes
    c.hear(5,{say(en::Up,250)},authority,180);CHECK(c.latest(1,180)->say.rev==11);                  // 250 is behind 11 in serial arithmetic
    c.hear(5,{say(en::Fainted,44)},authority,190);CHECK(c.latest(1,190)->say.rev==44);
    Conditions w;w.hear(5,{say(en::Up,254)},authority,0);w.hear(5,{say(en::Knocked,1)},authority,1);CHECK(w.latest(1,1)->say.condition==en::Knocked);   // across the wrap
    w.hear(5,{say(en::Up,255)},authority,2);CHECK(w.latest(1,2)->say.condition==en::Knocked);
    // another authority replaces it, whatever its rev; the old one's late word is dropped
    auto now6=[](uint64_t){return uint64_t(6);};
    w.hear(6,{say(en::Dead,3)},now6,10);CHECK(w.latest(1,10)->from==6&&w.latest(1,10)->say.condition==en::Dead);
    w.hear(5,{say(en::Up,9)},now6,11);CHECK(w.latest(1,11)->from==6);
    // old news is not news
    CHECK(w.latest(1,10+HeardMaxAgeMs)&&!w.latest(1,11+HeardMaxAgeMs)&&!w.latest(2,10));
    // invalid says are dropped
    Conditions iv;Say bad=say(9,1);iv.hear(5,{bad},authority,0);CHECK(!iv.latest(1,0));
}
// A hurt member whose authority goes silent: latest() has forgotten the word by the time the silence hands the member over
// (HeardMaxAgeMs == authority StaleMs), lastWord() has not, until a new authority speaks, the member is forgotten or a minute passes.
void lastWordKept(){
    auto say=[](uint8_t cond,uint8_t rev,uint16_t life){Say s;s.key=1;s.condition=cond;s.life=life;s.stamina=900;s.rev=rev;return s;};
    uint64_t auth=5;auto authority=[&](uint64_t){return auth;};
    Conditions c;c.hear(5,{say(en::Up,1,600)},authority,1000);
    CHECK(c.latest(1,1000+HeardMaxAgeMs)&&c.lastWord(1,1000+HeardMaxAgeMs)->say.life==600);
    const uint64_t handOver=1000+HeardMaxAgeMs+1;   // the silent authority is given up exactly as the word expires
    CHECK(!c.latest(1,handOver)&&c.lastWord(1,handOver)&&c.lastWord(1,handOver)->from==5&&c.lastWord(1,handOver)->say.life==600);
    CHECK(!c.lastWord(2,handOver)&&!c.lastWord(1,500));                                                      // another member; a clock that went back
    CHECK(c.decide(1,en::Up,handOver,false).kind==Action::None);                                             // decide() still does not act on a stale word
    CHECK(c.lastWord(1,1000+LastWordMaxMs)&&!c.lastWord(1,1001+LastWordMaxMs));                              // but not for ever
    // two candidates in a row: the second never spoke, the first one's word still stands; when it speaks, its word replaces it
    auth=6;c.hear(5,{say(en::Up,2,100)},authority,handOver);CHECK(c.lastWord(1,handOver)->say.life==600);   // the old authority back (older epoch): not the authority now, dropped
    c.hear(6,{say(en::Up,1,550)},authority,handOver+10);CHECK(c.lastWord(1,handOver+10)->from==6&&c.lastWord(1,handOver+10)->say.life==550);
    c.forget(1);CHECK(!c.lastWord(1,handOver+11));                                                           // used (or the member is gone): forgotten
    // a defeated member: its word is a down condition with no life, the carried pools stay at the floor
    auth=5;Conditions d;d.hear(5,{say(en::Dead,3,0)},authority,0);
    Say s=d.lastWord(1,HeardMaxAgeMs+5)->say;auto k=carried(1500,1500,1500,1500,s);CHECK(s.condition==en::Dead&&k.life==Epsilon);
    // the carried value only ever lowers: a word above the copy leaves it
    Say hi=say(en::Up,1,1000);k=carried(700,1500,1500,1500,hi);CHECK(k.life==700);
}
// The member's engagement rides in its Say: set apart from the condition, a change advances rev (so it is heard), the wire
// carries it, and a game hears it only from the authority.
void engagement(){
    Speaker sp;sp.set(1,en::Up,1000,1000);auto d=sp.due(0);CHECK(d.size()==1&&d[0].engaged==0&&d[0].rev==0);
    sp.engaged(1,2);d=sp.due(1);CHECK(d.size()==1&&d[0].engaged==2&&d[0].rev==1&&d[0].condition==en::Up);   // dirty at once
    sp.engaged(1,2);CHECK(sp.due(2).empty());                                                               // unchanged: no rev, not dirty
    sp.set(1,en::Knocked,500,1000);d=sp.due(3);CHECK(d.size()==1&&d[0].engaged==2&&d[0].rev==2&&d[0].life==500);   // set keeps it
    sp.engaged(1,9);CHECK(sp.due(4).empty());                                                               // clamped to 2: the same
    sp.engaged(1,1);d=sp.due(5);CHECK(d.size()==1&&d[0].engaged==1&&d[0].rev==3);
    sp.engaged(7,2);d=sp.due(6);CHECK(d.size()==1&&d[0].key==7&&d[0].engaged==2&&d[0].condition==en::Up&&d[0].life==1000);   // an entry made by engaged
    // Said, carried, heard.
    Payload p;p.says={d[0]};auto b=enc(p);auto g=decodeAct(b.data(),b.size());CHECK(g&&g->says.size()==1&&g->says[0].engaged==2&&g->says[0]==p.says[0]);
    auto authority=[](uint64_t){return uint64_t(5);};Conditions c;
    Say s;s.key=1;s.rev=4;s.engaged=2;c.hear(5,{s},authority,10);CHECK(c.latest(1,10)->say.engaged==2);
    s.rev=5;s.engaged=0;c.hear(5,{s},authority,20);CHECK(c.latest(1,20)->say.engaged==0);
    s.rev=4;s.engaged=2;c.hear(5,{s},authority,30);CHECK(c.latest(1,30)->say.engaged==0);                   // a late packet cannot bring it back
    s.rev=9;s.engaged=2;c.hear(6,{s},authority,40);CHECK(c.latest(1,40)->say.engaged==0);                   // not the authority
    CHECK(!valid(Say{1,en::Up,1000,1000,0,3})&&valid(Say{1,en::Up,1000,1000,0,2}));
    // A packet of the old size (no engaged byte) is malformed, not read as calm.
    std::vector<uint8_t> old=enc(p);size_t at=sectionAt(old,SectionConditions);const size_t len=old[at+1]|(size_t(old[at+2])<<8);
    old.erase(old.begin()+long(at+3+len-1));put16(old,at+1,unsigned(len-1));CHECK(refused(old));
}
void deciding(){
    CHECK(wanted(en::Up,en::Up).kind==Action::None);
    CHECK(wanted(en::Up,en::Fainted)==Action{Action::Down,en::Fainted});
    CHECK(wanted(en::Up,en::Dead)==Action{Action::Down,en::Dead});
    CHECK(wanted(en::Knocked,en::Up).kind==Action::Up&&wanted(en::Asleep,en::Up).kind==Action::Up&&wanted(en::Fainted,en::Up).kind==Action::Up);
    CHECK(wanted(en::Dead,en::Up).kind==Action::None);                  // never up from dead
    CHECK(wanted(en::Dead,en::Knocked).kind==Action::None);
    CHECK(wanted(en::Knocked,en::Fainted).kind==Action::None);          // already down: the kind stays
    CHECK(wanted(en::Knocked,en::Dead)==Action{Action::Down,en::Dead});
    CHECK(wanted(en::Knocked,en::Knocked).kind==Action::None);
    auto authority=[](uint64_t){return uint64_t(5);};
    Conditions c;Say s;s.key=1;s.condition=en::Knocked;c.hear(5,{s},authority,1000);
    CHECK(c.decide(1,en::Up,1000).kind==Action::None);                  // the grace
    CHECK(c.decide(1,en::Up,1000+GraceMs-1).kind==Action::None);
    CHECK(c.decide(1,en::Up,1000+GraceMs)==Action{Action::Down,en::Knocked});
    CHECK(c.decide(1,en::Knocked,1500).kind==Action::None);             // agreed: no action, the timer resets
    CHECK(c.decide(1,en::Up,1600).kind==Action::None);                  // differs again: the grace starts again
    CHECK(c.decide(1,en::Up,1600+GraceMs).kind==Action::Down);
    CHECK(c.decide(2,en::Up,1600).kind==Action::None);                  // nothing heard of it
    // up again after the grace, unless a hit of ours is in flight, never for dead
    s.condition=en::Up;s.rev=1;c.hear(5,{s},authority,2000);
    CHECK(c.decide(1,en::Knocked,2000).kind==Action::None);
    CHECK(c.decide(1,en::Knocked,2000+GraceMs,true).kind==Action::None);
    CHECK(c.decide(1,en::Knocked,2000+GraceMs).kind==Action::None);     // the in-flight call restarted nothing: the timer was reset
    CHECK(c.decide(1,en::Knocked,2000+2*GraceMs).kind==Action::Up);
    CHECK(c.decide(1,en::Dead,2000+3*GraceMs).kind==Action::None);
    // a stale word is not acted on
    CHECK(c.decide(1,en::Knocked,2000+HeardMaxAgeMs+1).kind==Action::None);
}
// Three games, 30% loss, duplicates, reordering, 80-300 ms; the authority passes from game 1 to game 2 with hits in flight.
struct Packet { uint64_t at;int to;uint64_t from;std::vector<uint8_t> bytes; bool operator<(const Packet& o) const {return at>o.at;} };
struct Truth { int life=100;uint16_t stamina=1000; uint8_t cond=en::Up; };
// Who may stop a hit's resend, say it was applied, or have a hit applied at all.
void forged(){
    const auto authority=[](uint64_t from,uint64_t key){return key==7&&(from==2||from==3);};   // 2 holds member 7, 3 held it a moment ago
    const auto roster=[](uint64_t id){return id>=1&&id<=9;};
    // an ack stops the resend only from the member's authority
    Sender s;s.add(hit(7),0);
    CHECK(!s.ack(4,7,0,authority)&&s.inFlight(7));            // a third game: ignored
    CHECK(!s.ack(2,8,0,authority)&&s.inFlight(7));            // authority of another member
    CHECK(s.ack(3,7,0,authority)&&!s.inFlight(7));            // the one that just left counts
    // a heard ack marks a hit as applied elsewhere only from the authority, for a roster player
    Receiver r;
    r.heard(4,{{1,7,1}},authority,roster,0);
    CHECK(takeAll(r,1,{seqd(7,1)},10).size()==1);              // forged: not taken for applied
    r.heard(2,{{1,7,2}},authority,roster,20);
    CHECK(takeAll(r,1,{seqd(7,2)},30).empty()&&r.acknowledged(1,7,2)&&!r.acknowledged(1,7,3));
    r.heard(2,{{99,7,5}},authority,roster,40);                // a recipient that is nobody
    CHECK(takeAll(r,99,{seqd(7,5)},50).size()==1&&!r.acknowledged(99,7,5));
    // acks to ever new recipients do not grow the table of senders
    Receiver f;for(uint64_t id=100;id<400;++id)f.heard(2,{{id,7,1}},authority,[](uint64_t){return true;},id);
    CHECK(f.senders()<=PeersMax);
    Receiver t;for(uint64_t id=100;id<400;++id)takeAll(t,id,{seqd(1,1)},id);CHECK(t.senders()<=PeersMax);
    // an ack heard after the hit was queued: the queued copy is not applied
    Receiver q;auto ap=takeAll(q,1,{seqd(7,9)},0);CHECK(ap.size()==1&&!q.acknowledged(1,7,9));
    q.heard(2,{{1,7,9}},authority,roster,5);CHECK(q.acknowledged(1,7,9));
    // a member that became ours settles even when the hit is the first thing the receiver hears of it
    Receiver h;bool mine=false;auto isMine=[&](uint64_t){return mine;};
    h.take(1,{seqd(7,1)},isMine,0);   // not ours: nothing
    mine=true;CHECK(h.take(1,{seqd(7,1)},isMine,100).empty()&&h.counters().settling==1);   // ours, just now: it waits for the old authority's acks
    CHECK(h.take(1,{seqd(7,1)},isMine,100+SettleMs).size()==1);
    // observe() alone does the same
    Receiver o;o.observe(7,false,0);o.observe(7,true,10);CHECK(takeAll(o,1,{seqd(7,1)},20).empty());
    Receiver n;n.observe(7,true,0);CHECK(takeAll(n,1,{seqd(7,1)},1).size()==1);   // always ours: no settle
}
Hit blow(uint64_t key,float life,float stamina){Hit h=hit(key);h.life=life;h.stamina=stamina;return h;}
void admission(){
    Admission a;Origin ok;ok.known=true;ok.placeKnown=true;ok.metres=120;
    Hit h=hit(7,5,1);
    CHECK(a.admit(2,h,ok,0)==Refused::None);
    Origin st=ok;st.known=false;CHECK(a.admit(2,h,st,0)==Refused::Stranger);
    Origin away=ok;away.metres=300.5;CHECK(a.admit(2,h,away,0)==Refused::Far);away.metres=300;CHECK(a.admit(2,h,away,0)==Refused::None);
    away.metres=std::numeric_limits<double>::quiet_NaN();CHECK(a.admit(2,h,away,0)==Refused::Far);
    Origin np;np.known=true;CHECK(a.admit(2,h,np,0)==Refused::Unplaced);np.nearby=true;CHECK(a.admit(2,h,np,0)==Refused::None);   // no place: only when on the nearby roster
    Hit big=blow(7,5001,1);CHECK(a.admit(2,big,ok,0)==Refused::Amount);big=blow(7,5,5001);CHECK(a.admit(2,big,ok,0)==Refused::Amount);
    big=blow(7,5000,5000);CHECK(a.admit(2,big,ok,0)==Refused::None);
    Hit dead=blow(7,0,0);dead.condition=en::Dead;CHECK(a.admit(2,dead,ok,0)==Refused::Down);      // a defeat with no blow
    dead.life=1;CHECK(a.admit(2,dead,ok,0)==Refused::None);dead.life=0;dead.stamina=2;CHECK(a.admit(2,dead,ok,0)==Refused::None);
    dead.stamina=0;dead.flags=FlagNative;CHECK(a.admit(2,dead,ok,0)==Refused::None);
    CHECK(a.screen(dead,ok)==Refused::None&&a.screen(dead,st)==Refused::Stranger);
    // 60 a second per sender, a second's window
    Admission r;int passed=0;for(int i=0;i<100;++i)passed+=r.admit(2,h,ok,5000+uint64_t(i))==Refused::None;
    CHECK(passed==60&&r.counters().rate==40);
    CHECK(r.admit(3,h,ok,5100)==Refused::None);                   // another sender has his own
    CHECK(r.admit(2,h,ok,6000)==Refused::None);                   // a second after the first of the 60
    CHECK(a.counters().distant==2&&a.counters().stranger==1&&a.counters().refused()>=6);
    // through the receiver: a refused hit is not applied, not acked and passes when it is allowed later
    Receiver rc;Admission g;bool allowed=false;
    auto gate=[&](const Hit& x){return allowed&&g.admit(2,x,ok,0)==Refused::None;};
    CHECK(rc.take(2,{seqd(7,1)},[](uint64_t){return true;},0,gate).empty()&&rc.acks(1).empty());
    allowed=true;CHECK(rc.take(2,{seqd(7,1)},[](uint64_t){return true;},150,gate).size()==1&&rc.acks(151).size()==1);
    // the receiver never applies a stranger's hit through a gate that refuses strangers
    Receiver rs;Admission g2;auto gate2=[&](const Hit& x){return g2.admit(2,x,st,0)==Refused::None;};
    CHECK(rs.take(2,{seqd(7,1),seqd(7,2)},[](uint64_t){return true;},0,gate2).empty()&&g2.counters().stranger==2);
}
void simulate(unsigned seed,uint64_t handoverAt){
    std::mt19937_64 rng(seed);
    auto rnd=[&](uint64_t n){return uint64_t(rng()%n);};
    constexpr int N=3;constexpr uint64_t Id[N]={1,2,3};
    struct Game { Sender snd;Receiver rcv;Speaker spk;Conditions cond;uint64_t believed=1;uint64_t lag=0;bool learned=false;std::vector<Applied> queue; } g[N];
    std::vector<uint64_t> keys{101,102,103,104,105};
    std::map<uint64_t,Truth> truth;for(auto k:keys)truth[k]=Truth{};
    std::map<std::pair<uint64_t,uint16_t>,int> applied;   // (sender, seq) -> times
    std::map<std::pair<uint64_t,uint16_t>,uint64_t> madeAt;
    std::priority_queue<Packet> net;
    auto apply=[&](uint64_t sender,const Hit& h){
        ++applied[{sender,h.seq}];Truth& t=truth[h.key];
        t.life=std::max(0,t.life-int(h.life));t.stamina=uint16_t(std::max(0,int(t.stamina)-int(h.stamina)));
        if(t.life==0)t.cond=en::Knocked;
    };
    for(int i=0;i<N;++i){g[i].lag=rnd(100);g[i].snd=Sender(uint16_t(rnd(65536)));}
    constexpr uint64_t End=20000,HitsEnd=15000;
    for(uint64_t now=0;now<End;now+=5){
        for(int i=0;i<N;++i){
            Game& me=g[i];
            if(!me.learned&&now>=handoverAt+me.lag){
                me.learned=true;me.believed=2;   // the game's own look at who owns what comes at the end of its tick, after the packets
            }
        }
        while(!net.empty()&&net.top().at<=now){
            Packet p=net.top();net.pop();
            int i=p.to;Game& me=g[i];
            auto mine=[&](uint64_t){return me.believed==Id[i];};
            auto got=decodeAct(p.bytes.data(),p.bytes.size());
            CHECK(got.has_value());if(!got)continue;
            const auto authority=[](uint64_t from,uint64_t){return from==1||from==2;};const auto roster=[](uint64_t id){return id>=1&&id<=3;};
            for(const auto& a:got->acks){if(a.toPlayer==Id[i])me.snd.ack(p.from,a.key,a.seq,authority);}
            me.rcv.heard(p.from,got->acks,authority,roster,now);
            for(const auto& ap:me.rcv.take(p.from,got->hits,mine,now))me.queue.push_back(ap);
            me.cond.hear(p.from,got->says,[&](uint64_t){return me.believed;},now);
        }
        for(int i=0;i<N;++i){   // the tick: ownership is looked at, then the queued hits are applied unless an ack for them was heard meanwhile
            Game& me=g[i];
            for(auto k:keys)me.rcv.observe(k,me.believed==Id[i],now);
            for(const auto& ap:me.queue)if(!me.rcv.acknowledged(ap.from,ap.hit.key,ap.hit.seq))apply(ap.from,ap.hit);
            me.queue.clear();
        }
        for(int i=0;i<N;++i){
            Game& me=g[i];
            auto mine=[&](uint64_t){return me.believed==Id[i];};
            // landing hits on the copies of members that are not ours
            if(now<HitsEnd&&me.believed!=Id[i]&&rnd(100)<6){
                Hit h=hit(keys[rnd(keys.size())],float(1+rnd(8)),uint8_t(rnd(3)));
                auto s=me.snd.add(h,now);CHECK(s.has_value());if(s){h.seq=*s;madeAt[{Id[i],*s}]=now;applied[{Id[i],*s}]+=0;}
            }
            if(now%50!=(Id[i]*10)%50)continue;
            // a member that became ours: its own hits come back to us, never go out
            auto pend=me.snd.pending(now);
            std::vector<Hit> out;
            for(const auto& h:pend){
                if(mine(h.key)){
                    for(const auto& ap:me.rcv.take(Id[i],{h},mine,now))me.queue.push_back(ap);
                }else out.push_back(h);
            }
            auto own=me.rcv.acks(now);
            std::vector<Ack> toOthers;
            for(const auto& a:own){if(a.toPlayer==Id[i])me.snd.ack(Id[i],a.key,a.seq,[&](uint64_t,uint64_t){return true;});else toOthers.push_back(a);}
            Payload pl;pl.hits=out;pl.acks=toOthers;
            if(me.believed==Id[i]){
                for(auto k:keys){const Truth& t=truth[k];me.spk.set(k,t.cond,uint16_t(t.life*10),t.stamina);}
                pl.says=me.spk.due(now);
            }
            pl.anim={sample(101,10)};
            auto bytes=encodeAct(pl);
            CHECK(bytes.size()<=mod::enemyanim::PayloadMax);
            if(bytes.empty())continue;
            for(int j=0;j<N;++j){
                if(j==i||rnd(100)<30)continue;
                uint64_t d=80+rnd(221);
                net.push({now+d,j,Id[i],bytes});
                if(rnd(100)<10)net.push({now+80+rnd(221),j,Id[i],bytes});
            }
        }
    }
    size_t exact=0,total=0;
    for(const auto& kv:applied){++total;if(kv.second==1)++exact;CHECK(kv.second<=1);}
    CHECK(total>50&&exact==total);
    for(const auto& kv:madeAt)CHECK(applied[kv.first]==1);
    // conditions converge in the copies
    for(int i=0;i<N;++i){
        if(Id[i]==2)continue;
        for(auto k:keys){
            auto h=g[i].cond.latest(k,End-5);
            CHECK(h&&h->from==2&&h->say.condition==truth[k].cond&&h->say.life==uint16_t(truth[k].life*10)&&h->say.stamina==truth[k].stamina);
        }
    }
    // everything was acked in the end
    for(int i=0;i<N;++i)CHECK(g[i].snd.size()==0);
}
}
void threatOnly(){
    Hit t=hit(5,2);t.flags=FlagThreatOnly;
    // merging: a threat-only hit never joins a real one, nor the reverse
    Sender s;auto a=s.add(hit(5,2,1),1000);auto b=s.add(t,1050);CHECK(a&&b&&*a!=*b&&s.size()==2);
    auto c=s.add(t,1060);CHECK(c&&*c==*b&&s.size()==2);   // two threat-only hits do
    // sent ThreatSends times, then gone without an ack
    Sender u;u.add(t,0);size_t sent=0;for(uint64_t now=0;now<2000;now+=ResendMs)sent+=u.pending(now).size();
    CHECK(sent==ThreatSends&&u.size()==0);
    Sender real;real.add(hit(5,2),0);sent=0;for(uint64_t now=0;now<2000;now+=ResendMs)sent+=real.pending(now).size();CHECK(sent>ThreatSends&&real.size()==1);
    // the receiver never applies or acks it; witness() counts every hit once
    Receiver r;Hit x=t;x.seq=7;Hit y=hit(5);y.seq=8;
    CHECK(takeAll(r,3,{x},1000).empty()&&r.acks(1000).empty()&&r.counters().threatOnly==1);
    CHECK(takeAll(r,3,{x,y},1010).size()==1);
    auto w=r.witness(3,{x,y},1020);CHECK(w.size()==2&&w[0].hit.flags==FlagThreatOnly&&w[0].from==3);
    CHECK(r.witness(3,{x,y},1030).empty());                       // resent: not again
    CHECK(r.witness(4,{x},1030).size()==1);                       // another sender's seq 7 is another hit
    Hit bad=hit(5);bad.life=-1;CHECK(r.witness(3,{bad},1040).empty());
    // the other games' witnesses and the authority's receiver stay apart: a witnessed hit is still applied once
    Receiver q;q.witness(3,{y},1000);CHECK(takeAll(q,3,{y},1000).size()==1);
}
void able(){
    Payload p;p.able=0;auto b=enc(p);auto got=decodeAct(b.data(),b.size());CHECK(got&&got->able==0&&got->hits.empty());
    p.able=1;b=enc(p);got=decodeAct(b.data(),b.size());CHECK(got&&got->able==1);
    p=full();p.able=1;b=enc(p);got=decodeAct(b.data(),b.size());CHECK(got&&got->able==1&&got->hits==full().hits&&got->anim.size()==2);
    Payload none=full();b=enc(none);got=decodeAct(b.data(),b.size());CHECK(got&&got->able==-1);
    size_t at=sectionAt(enc(p),SectionAble);auto g=enc(p);
    auto t=g;t[at+3]=2;CHECK(refused(t));                        // not 0 or 1
    t=g;put16(t,at+1,2);t.insert(t.begin()+long(at+4),0);CHECK(refused(t));   // two bytes
    t=g;t.insert(t.end(),g.begin()+long(at),g.begin()+long(at+4));CHECK(refused(t)); // twice
    p.able=2;CHECK(throws([&]{enc(p);}));
}
void parsing(){
    auto a=parse("enemyhit tag 3 member 1 12.5 4 2 run","run");
    CHECK(a&&a->tag==3&&a->member==1&&a->life==12.5f&&a->stamina==4.f&&a->kind==2&&a->condition==en::Up);
    auto b=parse("enemyhit tag 3 member 0 0 0 255 knocked run","run");CHECK(b&&b->condition==en::Knocked&&b->kind==255);
    auto c=parse("enemyhit tag 3 member 0 1 1 0 dead run","run");CHECK(c&&c->condition==en::Dead);
    CHECK(parse("enemyhit tag 3 member 0 1 1 0 asleep run","run")->condition==en::Asleep&&parse("enemyhit tag 3 member 0 1 1 0 fainted run","run")->condition==en::Fainted);
    CHECK(!parse("enemyhit tag 3 member 1 12.5 4 2 other","run"));CHECK(!parse("enemyhit tag 3 member 1 12.5 4 2","run"));
    CHECK(!parse("enemyhit tag 3 member 256 1 1 0 run","run"));CHECK(!parse("enemyhit tag 3 member 1 1 1 256 run","run"));
    CHECK(!parse("enemyhit tag 3 member 1 -1 1 0 run","run"));CHECK(!parse("enemyhit tag 3 member 1 nan 1 0 run","run"));CHECK(!parse("enemyhit tag 3 member 1 1e9 1 0 run","run"));
    CHECK(!parse("enemyhit tag 3 member 1 1 1 0 gone run","run"));CHECK(!parse("enemyhit tag 3 member 1 1 1 run","run"));
    CHECK(!parse("enemyhit tag x member 1 1 1 0 run","run"));
    CHECK(std::string(conditionName(en::Up))=="up"&&std::string(conditionName(en::Dead))=="dead"&&std::string(conditionName(9))=="?");
}
void detecting(){
    Seen s;CHECK(!detect(s,5,100,50,en::Up));                     // the first poll learns
    CHECK(!detect(s,5,100,50,en::Up)&&!detect(s,5,100.005f,50,en::Up)&&!detect(s,5,100,50,en::Up));   // a rise, and a drop of 0.005: noise
    auto h=detect(s,5,90,50,en::Up);CHECK(h&&h->key==5&&std::fabs(h->life-10)<0.01&&h->stamina==0&&h->condition==en::Up&&valid(*h));
    h=detect(s,5,90,30,en::Up);CHECK(h&&h->life==0&&h->stamina==20);
    CHECK(!detect(s,5,95,40,en::Up));                              // a rise only moves what was seen
    h=detect(s,5,94,40,en::Up);CHECK(h&&h->life==1);               // measured from the risen value
    h=detect(s,5,94,40,en::Knocked);CHECK(h&&h->life==0&&h->condition==en::Knocked);   // down without a drop
    CHECK(!detect(s,5,94,40,en::Knocked));                          // still down: nothing new
    CHECK(!detect(s,5,94,40,en::Up));                               // got up: not a hit
    h=detect(s,5,0,0,en::Dead);CHECK(h&&h->life==94&&h->condition==en::Dead);
    Seen n;detect(n,1,10,10,en::Up);CHECK(!detect(n,1,std::numeric_limits<float>::quiet_NaN(),10,en::Up)&&!detect(n,1,5,5,77));
    Seen big;detect(big,1,3e9f,10,en::Up);h=detect(big,1,0,10,en::Up);CHECK(h&&h->life==LifeMax&&valid(*h));
}
void planning(){
    Hit h;h.key=1;h.life=10;h.stamina=0;
    auto p=plan(100,50,h);CHECK(p.life==90&&p.stamina==50&&!p.defeat);
    h.life=500;p=plan(100,50,h);CHECK(p.defeat&&p.kind==en::Dead&&p.life==Epsilon);             // life out: dead
    h.life=0;h.stamina=60;p=plan(100,50,h);CHECK(p.defeat&&p.kind==en::Knocked&&p.stamina==Epsilon&&p.life==100);   // stamina out: knocked
    h.life=1;h.stamina=1;h.condition=en::Asleep;p=plan(100,50,h);CHECK(p.defeat&&p.kind==en::Asleep&&p.life==99);   // the hit's own down condition
    h.condition=en::Fainted;p=plan(100,50,h);CHECK(p.kind==en::Fainted);
    h.condition=en::Up;h.life=0;h.stamina=0;p=plan(100,50,h);CHECK(!p.defeat&&p.life==100&&p.stamina==50);   // a hit of nothing changes nothing
    h.life=5;p=plan(0.2f,50,h);CHECK(p.life==0.2f);                                           // never raised
    p=plan(0.2f,50,h);CHECK(p.defeat);                                                         // 0.2 - 5 <= 0
    h.life=0.1f;p=plan(3,50,h);CHECK(!p.defeat&&p.life>=Epsilon&&p.life<3);
    CHECK(permille(50,100)==500&&permille(0,100)==0&&permille(200,100)==1000&&permille(5,0)==1000&&permille(-1,100)==0);
}
void carrying(){
    // A hand-over: the old authority's copy was hit to 1200 of 1500 life and 300 of 1500 stamina; the new authority's copy
    // (a puppet until now: no blow taken) wakes at full and starts from that word.
    Say s;s.key=1;s.life=800;s.stamina=200;
    auto c=carried(1500,1500,1500,1500,s);CHECK(c.changed&&c.life==1200&&c.stamina==300);
    c=carried(1000,1500,100,1500,s);CHECK(!c.changed&&c.life==1000&&c.stamina==100);   // never raised: the copy stood lower
    s.life=1000;s.stamina=1000;c=carried(1500,1500,1500,1500,s);CHECK(!c.changed&&c.life==1500&&c.stamina==1500);   // nothing lost
    s.life=0;s.stamina=0;c=carried(1500,1500,1500,1500,s);CHECK(c.changed&&c.life==Epsilon&&c.stamina==Epsilon);   // down: the defeat is the condition's
    c=carried(0.2f,1500,1500,1500,s);CHECK(c.life==0.2f&&c.stamina==Epsilon);           // below Epsilon already: kept
    s.life=500;c=carried(50,0,40,0,s);CHECK(!c.changed&&c.life==50&&c.stamina==40);       // unknown full amounts: left alone
    c=carried(std::numeric_limits<float>::quiet_NaN(),100,40,100,s);CHECK(std::isnan(c.life)&&c.stamina==Epsilon);
}
void following(){
    // The authority says 800 / 200 permille of 1500 / 1500: the copy that stood at full is written to 1200 / 300, a raised word raises it.
    Say s;s.key=1;s.life=800;s.stamina=200;
    auto f=follow(s,en::Up,1500,1500,1500,1500);CHECK(f.write&&f.life==1200&&f.stamina==300);
    s.life=1000;s.stamina=1000;f=follow(s,en::Up,1200,1500,300,1500);CHECK(f.write&&f.life==1500&&f.stamina==1500);   // regeneration raises (carried() would not)
    f=follow(s,en::Up,1500,1500,1500,1500);CHECK(!f.write&&f.life==1500);                                              // already there: nothing written
    s.life=800;f=follow(s,en::Up,1200.4f,1500,1500,1500);CHECK(!f.write&&f.life==1200.4f);                              // within the tolerance
    f=follow(s,en::Up,1199.0f,1500,1500,1500);CHECK(f.write&&f.life==1200);                                              // beyond it
    // not written on a copy that is down, asleep or dead, nor when the authority says it is down
    for(uint8_t c:{en::Knocked,en::Fainted,en::Asleep,en::Dead}){f=follow(s,c,1500,1500,1500,1500);CHECK(!f.write);}
    s.condition=en::Knocked;f=follow(s,en::Up,1500,1500,1500,1500);CHECK(!f.write);s.condition=en::Up;
    // never at the floor: a word of 0 permille on either pool is the defeat, not a pool; a low word is clamped to the floor
    s.life=0;f=follow(s,en::Up,1500,1500,1500,1500);CHECK(!f.write);s.life=800;
    s.stamina=0;f=follow(s,en::Up,1500,1500,1500,1500);CHECK(!f.write);
    s.life=1;s.stamina=1;f=follow(s,en::Up,1500,1500,1500,1500);CHECK(f.write&&std::fabs(f.life-1.5f)<1e-3f&&std::fabs(f.stamina-1.5f)<1e-3f);
    s.life=1;f=follow(s,en::Up,1500,500,1500,1500);CHECK(f.life==FollowFloor);                                           // 0.5 clamps up to 1
    s.life=2000;s.stamina=1000;f=follow(s,en::Up,100,1500,1500,1500);CHECK(f.life==1500);                                 // the wire's own clamp is the receiver's too
    // unknown full amounts and non-finite pools are left alone
    s.life=500;s.stamina=500;f=follow(s,en::Up,50,0,40,0);CHECK(!f.write&&f.life==50&&f.stamina==40);
    f=follow(s,en::Up,std::numeric_limits<float>::quiet_NaN(),1500,1500,1500);CHECK(!f.write);
    // the pin: three writes in a row that do not take turn the feature off; one that does clears the count
    FollowPin p;p.note(false);p.note(false);CHECK(!p.off());p.note(true);p.note(false);p.note(false);CHECK(!p.off());p.note(false);CHECK(p.off());p.note(true);CHECK(p.off());
}
Hit nativeHit(uint64_t key,uint16_t attack=0x117){
    Hit h=hit(key,3,0);h.flags=FlagNative;Native& n=h.native;n.attackId=attack;n.joint=-1;n.reaction=1.5f;n.conscious=4.25f;
    n.posCm[0]=-123456;n.posCm[1]=7;n.posCm[2]=2147483647;n.normal[0]=32767;n.normal[1]=-32767;n.normal[2]=0;n.impulse[0]=-1;n.impulse[1]=2;n.impulse[2]=3;
    n.impulseMag=8.5f;n.attackFlag=0x8000000000000001ull;return h;}
// Hits that carry the game's own record: wire form, byte budget, no merging, validation, and old hits unchanged.
void native(){
    static_assert(PlainHitBytes==26&&NativeBytes==48,"the wire sizes");
    static_assert(1+HitsMax*PlainHitBytes<=HitsBytesMax&&1+6*(PlainHitBytes+NativeBytes)<=HitsBytesMax&&1+7*(PlainHitBytes+NativeBytes)>HitsBytesMax,"16 plain or 6 native hits fit");
    Payload p;p.hits={nativeHit(11),hit(12,2),nativeHit(13,0x104)};p.hits[0].seq=9;p.hits[2].seq=65535;p.hits[2].native.joint=511;
    auto b=enc(p);auto g=decodeAct(b.data(),b.size());CHECK(g&&g->hits==p.hits);
    if(g)CHECK(g->hits[0].native.attackFlag==0x8000000000000001ull&&g->hits[0].native.posCm[2]==2147483647&&g->hits[0].native.impulse[0]==-1&&g->hits[1].flags==FlagHeavy);
    CHECK(b.size()==1+3+1+2*(PlainHitBytes+NativeBytes)+PlainHitBytes);
    // a plain hit's bytes are the old ones (no native part, whatever its Native holds)
    Payload q;Hit plain=hit(5,1);plain.native.attackId=77;q.hits={plain};auto qb=enc(q);CHECK(qb.size()==1+3+1+PlainHitBytes);
    auto qg=decodeAct(qb.data(),qb.size());CHECK(qg&&qg->hits.size()==1&&qg->hits[0].native.attackId==0&&qg->hits[0]==plain);
    // truncated or padded native part
    auto t=b;t.pop_back();CHECK(refused(t));t=b;t.push_back(0);CHECK(refused(t));
    // the section as sent never goes beyond HitsBytesMax: 20 native hits come out 6 at a time, oldest first, all of them in the end
    Sender s;for(int i=0;i<20;++i)s.add(nativeHit(100+uint64_t(i)),uint64_t(i));
    auto first=s.pending(1000);CHECK(first.size()==6&&first[0].key==100&&first[5].key==105);
    Payload r;r.hits=first;CHECK(!throws([&]{enc(r);}));
    size_t total=first.size();for(int k=0;k<5&&total<20;++k){auto more=s.pending(1000+uint64_t(k));total+=more.size();Payload m;m.hits=more;CHECK(!throws([&]{enc(m);}));}
    CHECK(total==20);
    // mixed: 16 plain hits still go together; one native hit among them cuts the list by the bytes
    Sender mix;for(int i=0;i<16;++i)mix.add(i==3?nativeHit(200+uint64_t(i)):hit(200+uint64_t(i),1,uint8_t(i)),uint64_t(i)*5);
    auto all=mix.pending(200);size_t bytes=1;for(const auto& h:all)bytes+=wireBytes(h);CHECK(all.size()==15&&bytes==1+14*PlainHitBytes+PlainHitBytes+NativeBytes&&bytes<=HitsBytesMax);   // 465 bytes for all 16: two wait
    {Sender big;for(int i=0;i<9;++i)big.add(i%2?hit(300+uint64_t(i),1,uint8_t(i)):nativeHit(300+uint64_t(i)),uint64_t(i)*5);
     auto some=big.pending(200);size_t by=1;for(const auto& h:some)by+=wireBytes(h);CHECK(by<=HitsBytesMax&&!some.empty()&&some.size()<9&&some[0].key==300);}
    Payload over;for(int i=0;i<7;++i)over.hits.push_back(nativeHit(1+uint64_t(i)));CHECK(throws([&]{enc(over);}));   // the caller's list beyond the byte limit
    // never merged: two native hits within MergeMs stay two; a plain after a native stays its own
    Sender m;auto a=m.add(nativeHit(5),1000);auto c=m.add(nativeHit(5),1010);auto d=m.add(hit(5,1,0),1020);auto e=m.add(hit(5,1,0),1030);
    CHECK(a&&c&&d&&e&&*a!=*c&&*c!=*d&&*d==*e&&m.size()==3&&m.counters().merged==1);
    // validation
    Hit v=nativeHit(1);CHECK(valid(v));
    v=nativeHit(1);v.native.reaction=std::numeric_limits<float>::quiet_NaN();CHECK(!valid(v));
    v=nativeHit(1);v.native.conscious=-1;CHECK(!valid(v));v=nativeHit(1);v.native.conscious=LifeMax*2;CHECK(!valid(v));
    v=nativeHit(1);v.native.impulseMag=-1;CHECK(!valid(v));v=nativeHit(1);v.native.impulseMag=std::numeric_limits<float>::infinity();CHECK(!valid(v));
    v=nativeHit(1);v.native.joint=512;CHECK(!valid(v));v=nativeHit(1);v.native.joint=-2;CHECK(!valid(v));
    v=nativeHit(1);v.native.normal[1]=INT16_MIN;CHECK(!valid(v));v=nativeHit(1);v.native.impulse[2]=INT16_MIN;CHECK(!valid(v));
    v=nativeHit(1);v.flags=16;CHECK(!valid(v));
    v=nativeHit(1);v.native.reaction=-3;CHECK(valid(v));   // a reaction may be negative
    // a malformed native part is refused whole
    {Payload w;w.hits={nativeHit(1)};auto wb=enc(w);size_t at=sectionAt(wb,SectionHits)+3+1+PlainHitBytes+4;
     auto x=wb;x[at]=0xff;x[at+1]=0xff;x[at+2]=0xff;x[at+3]=0x7f;CHECK(refused(x));   // reaction NaN? (0x7fffffff)
     x=wb;x[at+4]=0;x[at+5]=0;x[at+6]=0;x[at+7]=0xc0;CHECK(refused(x));}   // conscious: negative
    // the lab line
    auto la=parse("enemyhit tag 3 member 1 12.5 4 2 attack 117 run","run");CHECK(la&&la->attack==0x117&&la->condition==en::Up&&la->life==12.5f);
    la=parse("enemyhit tag 3 member 1 0 0 0 knocked attack 11A run","run");CHECK(la&&la->attack==0x11a&&la->condition==en::Knocked);
    CHECK(parse("enemyhit tag 3 member 1 1 1 0 run","run")->attack==-1);
    CHECK(!parse("enemyhit tag 3 member 1 1 1 0 attack 0 run","run")&&!parse("enemyhit tag 3 member 1 1 1 0 attack 10000 run","run")&&!parse("enemyhit tag 3 member 1 1 1 0 attack zz run","run"));
    CHECK(!parse("enemyhit tag 3 member 1 1 1 0 attack run","run")&&!parse("enemyhit tag 3 member 1 1 1 0 attack 117","run"));
}
int main(){
    native();detecting();planning();carrying();following();threatOnly();able();parsing();
    container();legacy();unknownSections();poses();malformed();fuzz();budget();points_();sender();merging();receiver();handover();forged();admission();conditions();lastWordKept();engagement();deciding();
    for(unsigned seed=1;seed<=24;++seed)simulate(seed,3000+uint64_t(seed)*173);
    if(failures){std::fprintf(stderr,"enemyhit test: %d failure(s)\n",failures);return 1;}
    std::puts("enemyhit: all checks passed");return 0;
}
