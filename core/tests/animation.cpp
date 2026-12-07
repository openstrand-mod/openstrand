#include "../core.h"
#include "coopfuzz/net.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>
#include "../../common/test_support.h"
using namespace ds;
namespace {
Protection protection;
void rechecksum(std::vector<uint8_t>& b){uint32_t h=2166136261u;for(size_t i=0;i<b.size();++i){h^=(i>=120&&i<124)?0:b[i];h*=16777619u;}for(int i=0;i<4;++i)b[120+i]=uint8_t(h>>(8*i));}
Animation varied(){Animation a;a.held[0]=5;a.held[17]=128;a.rose[3]=1;a.floats[0]=1.5f;a.floats[17]=-90.f;a.floats[AnimationFloats-1]=4.f;a.handCount=1;a.hands[0]={0xdeadbeef,7,{-3000,120,2999},0xabcdef012345ull};return a;}
void parser() {
    Packet p;p.kind=Kind::Animation;p.sequence=1;p.stamp=5;p.animation=varied();Packet q;
    auto b=encodeAnimation(p);check_msg(b.size()==WireSize+1+2*18+1+3*5+1+AnimationHandBytes+1+1,"animation_size");
    check_msg(decode(b.data(),b.size(),q)==Error::None&&q.kind==Kind::Animation&&q.animation==p.animation&&q.sequence==1&&q.stamp==5,"animation_roundtrip");
    {Packet full=p;for(auto& x:full.animation.held)x=0xff;for(auto& x:full.animation.rose)x=0xff;for(size_t k=0;k<AnimationFloats;++k)full.animation.floats[k]=float(k+1)*(k%2?-1.f:1.f);full.animation.handCount=2;full.animation.hands[1]={1,6,{0,0,0},(1ull<<48)-1};
     auto w=encodeAnimation(full);check_msg(w.size()==WireSize+1+64+1+5*AnimationFloats+1+2*AnimationHandBytes+1+1&&decode(w.data(),w.size(),q)==Error::None&&q.animation==full.animation,"animation_full");}
    {Packet empty=p;empty.animation={};auto w=encodeAnimation(empty);check_msg(w.size()==WireSize+5&&decode(w.data(),w.size(),q)==Error::None&&q.animation==Animation{},"animation_empty");}
    {auto w=b;w.pop_back();w[8]=uint8_t(w.size());rechecksum(w);check_msg(decode(w.data(),w.size(),q)==Error::Length,"animation_short");}
    {auto w=b;w.push_back(0);w[8]=uint8_t(w.size());rechecksum(w);check_msg(decode(w.data(),w.size(),q)==Error::Length,"animation_long");}
    {auto w=b;w[WireSize+5]^=1;check_msg(decode(w.data(),w.size(),q)==Error::Checksum,"animation_checksum");}
    {auto w=b;w[WireSize]=AnimationBoolBytes+1;rechecksum(w);check_msg(decode(w.data(),w.size(),q)==Error::Length,"animation_bool_count");}
    {Packet h=p;h.kind=Kind::Presence;auto w=encode(h);w[6]=uint8_t(Kind::Animation);w[96]=0;
     std::vector<uint8_t> v(w.begin(),w.end());rechecksum(v);check_msg(decode(v.data(),v.size(),q)==Error::Length,"animation_no_payload");}
    {std::vector<uint8_t> v(b);v.resize(AnimationWireMax+1);v[8]=uint8_t(v.size());v[9]=uint8_t(v.size()>>8);rechecksum(v);check_msg(decode(v.data(),v.size(),q)==Error::Length,"animation_oversize");}
    {Packet h=p;h.kind=Kind::Presence;auto w=encode(h);std::vector<uint8_t> v(w.begin(),w.end());v.push_back(0);v.push_back(0);v[8]=uint8_t(v.size());rechecksum(v);
     check_msg(decode(v.data(),v.size(),q)==Error::Length,"animation_only_long_kind");}
    {auto w=b;w[100]=1;rechecksum(w);check_msg(decode(w.data(),w.size(),q)==Error::Reserved,"animation_reserved");}
    // Float entries: [u8 index][f32]; the last entry starts before the hand block (count byte + one case), the joint
    // and cart counts.
    auto entry=[&](unsigned index,float v){auto w=b;size_t at=w.size()-3-AnimationHandBytes-5;w[at]=uint8_t(index);uint32_t bits;std::memcpy(&bits,&v,4);for(int i=0;i<4;++i)w[at+1+i]=uint8_t(bits>>(8*i));rechecksum(w);return w;};
    {auto w=entry(AnimationFloats-1,std::numeric_limits<float>::quiet_NaN());check_msg(decodeForTest(w.data(),w.size(),q,protection)==Error::Range,"animationRange");}
    {auto w=entry(AnimationFloats-1,std::numeric_limits<float>::infinity());check_msg(decodeForTest(w.data(),w.size(),q,protection)==Error::Range,"animationRange");}
    {auto w=entry(AnimationFloats-1,2e6f);check_msg(decodeForTest(w.data(),w.size(),q,protection)==Error::Range,"animationRange");}
    {auto w=entry(AnimationFloats-1,0.f);check_msg(decodeForTest(w.data(),w.size(),q,protection)==Error::Range,"animationRange");}
    {auto w=entry(AnimationFloats,1.f);check_msg(decodeForTest(w.data(),w.size(),q,protection)==Error::Range,"animationRange");}
    {auto w=entry(17,1.f);check_msg(decodeForTest(w.data(),w.size(),q,protection)==Error::Range,"animationRange");}   // not increasing
    {auto w=b;size_t at=w.size()-2-AnimationHandBytes;w[at]=w[at+1]=w[at+2]=w[at+3]=0;rechecksum(w);check_msg(decodeForTest(w.data(),w.size(),q,protection)==Error::Range,"animationRange");}   // no item
    {auto w=b;size_t at=w.size()-2-AnimationHandBytes+5;w[at]=uint8_t(3001&0xff);w[at+1]=uint8_t(3001>>8);rechecksum(w);check_msg(decodeForTest(w.data(),w.size(),q,protection)==Error::Range,"animationRange");}
    {auto w=b;w[w.size()-3-AnimationHandBytes]=3;rechecksum(w);check_msg(decode(w.data(),w.size(),q)==Error::Length,"animation_hand_count");}
    {Packet bad=p;bad.animation.hands[0].position[1]=-3001;bool threw=false;try{encodeAnimation(bad);}catch(const std::invalid_argument&){threw=true;}check_msg(threw,"animation_encode_hand");}
    {   // While driving: no controls, the vehicle's joints.
        Packet r;r.kind=Kind::Animation;r.sequence=2;r.stamp=6;r.animation.skeleton=uint16_t(AnimationJoints+16);r.animation.jointCount=AnimationJoints;
        for(size_t i=0;i<AnimationJoints;++i)r.animation.joints[i]={uint16_t(i+10),{int16_t(i),-32767,5,32767},{-2000,int16_t(i*7),1500}};
        auto w=encodeAnimation(r);check_msg(w.size()==WireSize+5+2+AnimationJoints*AnimationJointBytes&&w.size()<=AnimationWireMax,"animation_joints_size");
        check_msg(decode(w.data(),w.size(),q)==Error::None&&q.animation==r.animation,"animation_joints_roundtrip");
        auto bad=w;bad[WireSize+6+AnimationJointBytes*(AnimationJoints-1)]=uint8_t(AnimationJoints+16);rechecksum(bad);check_msg(decodeForTest(bad.data(),bad.size(),q,protection)==Error::Range,"animationRange");   // index past the skeleton
        bad=w;bad[WireSize+6+AnimationJointBytes]=10;rechecksum(bad);check_msg(decodeForTest(bad.data(),bad.size(),q,protection)==Error::Range,"animationRange");   // not increasing
        bad=w;bad.pop_back();bad[8]=uint8_t(bad.size());bad[9]=uint8_t(bad.size()>>8);rechecksum(bad);check_msg(decode(bad.data(),bad.size(),q)==Error::Length,"animation_joints_short");
        Packet both=r;for(size_t k=0;k<AnimationFloats;++k)both.animation.floats[k]=1;bool threw=false;try{encodeAnimation(both);}catch(const std::invalid_argument&){threw=true;}check_msg(threw,"animation_too_long");
        Packet wrong=r;wrong.animation.joints[3].index=uint16_t(AnimationJoints+16);threw=false;try{encodeAnimation(wrong);}catch(const std::invalid_argument&){threw=true;}check_msg(threw,"animation_encode_joint");}
    {   // Towed floating carriers: two carts after the joints, offsets up to 100 m, nothing past them.
        Packet c=p;c.animation.cartCount=2;c.animation.carts[0]={{-2500,120,-1800},0x123456789abcull,1};c.animation.carts[1]={{-AnimationCartMaxMm,0,AnimationCartMaxMm},0xffffffffffffull,3};
        auto w=encodeAnimation(c);check_msg(w.size()==b.size()+2*AnimationCartBytes,"animation_carts_size");
        check_msg(decode(w.data(),w.size(),q)==Error::None&&q.animation==c.animation,"animation_carts_roundtrip");
        auto bad=w;size_t first=w.size()-2*AnimationCartBytes;bad[first+3]=0x7f;rechecksum(bad);   // offset x past +100 m
        check_msg(decodeForTest(bad.data(),bad.size(),q,protection)==Error::Range,"animationRange");
        bad=w;bad[first-1]=3;rechecksum(bad);check_msg(decode(bad.data(),bad.size(),q)==Error::Length,"animation_carts_count");
        bad=w;bad.push_back(0);bad[8]=uint8_t(bad.size());bad[9]=uint8_t(bad.size()>>8);rechecksum(bad);check_msg(decode(bad.data(),bad.size(),q)==Error::Length,"animation_carts_trailing");
        Packet far=c;far.animation.carts[1].offset[1]=AnimationCartMaxMm+1;bool threw=false;try{encodeAnimation(far);}catch(const std::invalid_argument&){threw=true;}check_msg(threw,"animation_encode_cart");
        Packet many=c;many.animation.cartCount=3;threw=false;try{encodeAnimation(many);}catch(const std::invalid_argument&){threw=true;}check_msg(threw,"animation_encode_carts");}
    {   // The final skeleton pose: [u16 n][n bytes] after the carts, opaque to the core, 1..AnimationPoseMax bytes.
        Packet c=p;c.animation.cartCount=1;c.animation.carts[0]={{10,20,30},5,1};c.animation.pose={1,2,3,250,0,7};
        auto plain=c;plain.animation.pose.clear();auto base=encodeAnimation(plain);
        auto w=encodeAnimation(c);check_msg(w.size()==base.size()+2+6,"animation_pose_size");
        check_msg(decode(w.data(),w.size(),q)==Error::None&&q.animation==c.animation,"animation_pose_roundtrip");
        check_msg(decode(base.data(),base.size(),q)==Error::None&&q.animation.pose.empty(),"animation_pose_absent");
        auto resize=[&](std::vector<uint8_t> v){v[8]=uint8_t(v.size());v[9]=uint8_t(v.size()>>8);rechecksum(v);return v;};
        const size_t at=base.size();   // the pose's length field
        {auto bad=w;bad[at]=0;bad[at+1]=0;bad.resize(at+2);bad=resize(bad);check_msg(decodeForTest(bad.data(),bad.size(),q,protection)==Error::Length,"animationPose");}   // n = 0
        {auto bad=w;bad.push_back(9);bad=resize(bad);check_msg(decodeForTest(bad.data(),bad.size(),q,protection)==Error::Length,"animationPose");}   // a byte past n
        {auto bad=w;bad[at]=5;bad=resize(bad);check_msg(decodeForTest(bad.data(),bad.size(),q,protection)==Error::Length,"animationPose");}   // n short of the bytes
        {auto bad=w;bad[at]=7;bad=resize(bad);check_msg(decode(bad.data(),bad.size(),q)==Error::Length,"animation_pose_past_end");}   // n past the datagram
        {auto bad=base;bad.push_back(1);bad=resize(bad);check_msg(decode(bad.data(),bad.size(),q)==Error::Length,"animation_pose_half_length");}
        {auto bad=base;const size_t n=AnimationPoseMax+1;bad.push_back(uint8_t(n));bad.push_back(uint8_t(n>>8));bad.resize(bad.size()+n,1);bad=resize(bad);
         check_msg(bad.size()<=AnimationWireMax&&decodeForTest(bad.data(),bad.size(),q,protection)==Error::Length,"animationPose");}   // longer than AnimationPoseMax
        {Packet big=c;big.animation.pose.assign(AnimationPoseMax+1,1);bool threw=false;try{encodeAnimationPayload(big.animation);}catch(const std::invalid_argument&){threw=true;}check_msg(threw,"animation_encode_pose");}
        {Packet most=plain;most.animation.pose.assign(AnimationPoseMax,3);auto pay=encodeAnimationPayload(most.animation);Animation back;
         check_msg(decodeAnimationPayload(pay.data(),pay.size(),back)&&back==most.animation,"animation_pose_most");}}
    {   // The payload alone, as a recording keeps it: the same bytes after the header, the same checks.
        auto pay=encodeAnimationPayload(p.animation);check_msg(pay.size()+WireSize==b.size()&&std::equal(pay.begin(),pay.end(),b.begin()+WireSize),"animation_payload_bytes");
        Animation back;check_msg(decodeAnimationPayload(pay.data(),pay.size(),back)&&back==p.animation,"animation_payload_roundtrip");
        auto cut=pay;cut.pop_back();check_msg(!decodeAnimationPayload(cut.data(),cut.size(),back),"animation_payload_short");}
    {Packet bad=p;bad.animation.floats[2]=std::numeric_limits<float>::quiet_NaN();bool threw=false;try{encodeAnimation(bad);}catch(const std::invalid_argument&){threw=true;}check_msg(threw,"animation_encode_nan");}
    {Packet bad=p;bad.animation.floats[2]=-2e6f;bool threw=false;try{encodeAnimation(bad);}catch(const std::invalid_argument&){threw=true;}check_msg(threw,"animation_encode_range");}
}
// Random samples (sparse floats, held cases, joints, carts) survive encode and decode unchanged, and the longest the
// sender can build stays inside the datagram limit.
void roundtrips() {
    unsigned longest=0;
    for(uint64_t seed=1;seed<=2000;++seed){
        coopfuzz::Rng rng(seed*7919);Packet p;p.kind=Kind::Animation;p.sequence=uint32_t(seed);p.stamp=seed*16;Animation& a=p.animation;
        for(auto& x:a.held){x=uint8_t(rng.u32());}for(auto& x:a.rose){x=uint8_t(rng.u32());}
        for(size_t k=0;k<AnimationFloats;++k)if(rng.u32()%5==0)a.floats[k]=float(int(rng.u32()%2001)-1000)/8.f;
        a.handCount=uint8_t(rng.u32()%3);for(size_t i=0;i<a.handCount;++i)a.hands[i]={uint32_t(1+rng.u32()%1000000),uint8_t(rng.u32()),{int16_t(int(rng.u32()%6001)-3000),int16_t(int(rng.u32()%6001)-3000),int16_t(int(rng.u32()%6001)-3000)},uint64_t(rng.next())&((1ull<<48)-1)};
        if(rng.u32()%2){a.skeleton=uint16_t(AnimationJoints+rng.u32()%100);a.jointCount=uint8_t(1+rng.u32()%AnimationJoints);
            for(size_t i=0;i<a.jointCount;++i)a.joints[i]={uint16_t(i),{int16_t(rng.u32()),int16_t(rng.u32()),int16_t(rng.u32()),int16_t(rng.u32())},{int16_t(rng.u32()),int16_t(rng.u32()),int16_t(rng.u32())}};
            for(auto& x:a.floats){x=0;}}
        a.cartCount=uint8_t(rng.u32()%3);for(size_t i=0;i<a.cartCount;++i)a.carts[i]={{int32_t(rng.u32()%200001)-100000,int32_t(rng.u32()%200001)-100000,int32_t(rng.u32()%200001)-100000},uint64_t(rng.next())&((1ull<<48)-1),uint8_t(rng.u32())};
        {const size_t room=AnimationWireMax-WireSize-encodeAnimationPayload(a).size();   // a pose in what the datagram leaves
         if(room>2&&rng.u32()%2){a.pose.resize(1+rng.u32()%std::min<size_t>(room-2,AnimationPoseMax));for(auto& x:a.pose)x=uint8_t(rng.u32());}}
        auto w=encodeAnimation(p);Packet q;longest=std::max<unsigned>(longest,unsigned(w.size()));
        check_msg(w.size()<=AnimationWireMax&&decode(w.data(),w.size(),q)==Error::None&&q.animation==a&&q.sequence==p.sequence&&q.stamp==p.stamp,"animation_fuzz_roundtrip");
        auto pay=encodeAnimationPayload(a);Animation back;check_msg(decodeAnimationPayload(pay.data(),pay.size(),back)&&back==a,"animation_fuzz_payload");
    }
    std::printf("animation round trips: 2000 random samples, longest datagram %u bytes\n",longest);
}
}
int main(int argc,char** argv){
    std::string mutant=argc>1?argv[1]:"";
#define MUTATE(name) if(mutant==#name)protection.name=false
    MUTATE(animationRange);
    MUTATE(animationPose);
#undef MUTATE
    parser();if(mutant.empty()&&!failures)roundtrips();
    std::printf("animation core failures=%u\n",failures);return failures?1:0;
}
