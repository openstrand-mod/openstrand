// The sealed envelope's framing (seal.h) and its replay window (docs/design/transport-security.md on the design/st-transport branch, "Sealed
// datagrams" and "Counters and the replay window"). The layout byte for byte; every kind through the wire and back;
// truncation and extension refused; each header field checked; the Appendix A replay table with its exact reasons;
// the order check -> authenticate -> mark; and a random-order model compared against a simple set.
// Framing only: the payload and tag are opaque here, so changed ciphertext is still a well-formed frame.
#include "../seal.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include <vector>
#define TEST_LABEL "seal"
#include "../../common/test_support.h"
using namespace ds::seal;
template<class F> static bool throws(F f){try{f();}catch(const std::invalid_argument&){return true;}return false;}
static uint64_t get(const Buffer& b,size_t at,unsigned n){uint64_t v=0;for(unsigned i=0;i<n;++i)v|=uint64_t(b[at+i])<<(8*i);return v;}

static Buffer payloadOf(size_t n){
    Buffer b(n);
    for(size_t i=0;i<n;++i)b[i]=uint8_t(i*37+11);
    return b;
}
static std::array<uint8_t,TagBytes> tagOf(uint8_t seed){
    std::array<uint8_t,TagBytes> t{};
    for(size_t i=0;i<t.size();++i)t[i]=uint8_t(seed+i*13);
    return t;
}
static Buffer frame(Kind kind,uint64_t counter,size_t body,uint32_t index=0x11223344){
    auto p=payloadOf(body);auto t=tagOf(0x40);
    if(kind==Kind::Refuse)return encode({kind,0,index,counter},p.data(),body,nullptr);
    return encode({kind,0,index,counter},p.data(),body,t.data());
}
static Error parseBuffer(const Buffer& b,Frame& f){return parse(b.data(),b.size(),f);}
static Error parseBuffer(const Buffer& b){Frame f;return parseBuffer(b,f);}

static void layout(){
    {   // DATA: the relay's 8-byte prefix, then index and counter, the body and the tag.
        auto p=payloadOf(4);auto t=tagOf(7);
        auto b=encode({Kind::Data,0,0x11223344,0x0102030405060708ull},p.data(),p.size(),t.data());
        CHECK(b.size()==HeaderSize+4+TagBytes&&b.size()==40);
        CHECK(!std::memcmp(b.data(),"DSR1",4)&&b[4]==4&&b[5]==0&&b[6]==3&&b[7]==0);
        CHECK(get(b,8,4)==0x11223344u&&get(b,12,8)==0x0102030405060708ull);
        CHECK(!std::memcmp(b.data()+HeaderSize,p.data(),p.size()));
        CHECK(!std::memcmp(b.data()+b.size()-TagBytes,t.data(),TagBytes));
        Frame f;CHECK(parseBuffer(b,f)==Error::None&&f.header.kind==Kind::Data&&f.header.flags==0);
        CHECK(f.header.index==0x11223344u&&f.header.counter==0x0102030405060708ull);
        CHECK(f.payload==b.data()+HeaderSize&&f.payloadSize==4&&f.tag==b.data()+b.size()-TagBytes&&f.tagSize==TagBytes);
        CHECK(!std::memcmp(f.payload,p.data(),p.size())&&!std::memcmp(f.tag,t.data(),TagBytes));
        // The index is not a secret and its whole range is allowed. The largest DATA is 1236 bytes.
        for(uint32_t index:{0u,1u,0xffffffffu}){auto c=frame(Kind::Data,1,4,index);CHECK(parseBuffer(c,f)==Error::None&&f.header.index==index);}
        auto big=frame(Kind::Data,1,MaxInner);
        CHECK(big.size()==MaxDatagram&&MaxDatagram==1236&&parseBuffer(big,f)==Error::None&&f.payloadSize==MaxInner);
    }
    {   // Handshake frames: counters stay zero; INIT and REPLY carry a body and a tag.
        auto b=frame(Kind::Init,0,InitSize-HeaderSize-TagBytes);
        CHECK(b.size()==InitSize&&InitSize==196&&b[6]==1&&get(b,12,8)==0);
        Frame f;CHECK(parseBuffer(b,f)==Error::None&&f.header.kind==Kind::Init&&f.payloadSize==InitSize-HeaderSize-TagBytes&&f.tagSize==TagBytes);
        b=frame(Kind::Reply,0,ReplySize-HeaderSize-TagBytes);
        CHECK(b.size()==ReplySize&&ReplySize==92&&parseBuffer(b,f)==Error::None&&f.header.kind==Kind::Reply&&f.tagSize==TagBytes);
        for(size_t n:{RefuseSize-HeaderSize,RefuseTimeSize-HeaderSize}){
            b=frame(Kind::Refuse,0,n);
            CHECK(b.size()==(n==4?RefuseSize:RefuseTimeSize)&&parseBuffer(b,f)==Error::None&&f.header.kind==Kind::Refuse);
            CHECK(f.tag==nullptr&&f.tagSize==0&&f.payloadSize==n);}
    }
}

static void roundTrip(){
    for(size_t n=1;n<=MaxInner;++n){
        auto p=payloadOf(n);auto t=tagOf(uint8_t(n));
        auto b=encode({Kind::Data,0,uint32_t(n),uint64_t(n)*3},p.data(),n,t.data());
        CHECK(b.size()==HeaderSize+n+TagBytes);
        Frame f;CHECK(parseBuffer(b,f)==Error::None&&f.header.counter==uint64_t(n)*3&&f.payloadSize==n);
        CHECK(!std::memcmp(f.payload,p.data(),n)&&!std::memcmp(f.tag,t.data(),TagBytes));
    }
}

static void refusals(){
    // Fixed-size handshake frames: every cut below their size and every extension is refused, except the 32-byte
    // REFUSE cut to 24, which is exactly the other valid REFUSE size. A refused parse leaves the Frame untouched.
    std::vector<Buffer> fixed={frame(Kind::Init,0,InitSize-HeaderSize-TagBytes),frame(Kind::Reply,0,ReplySize-HeaderSize-TagBytes),
                               frame(Kind::Refuse,0,4),frame(Kind::Refuse,0,12)};
    for(auto& s:fixed){
        for(size_t n=0;n<s.size();++n){
            if(s.size()==RefuseTimeSize&&n==RefuseSize)continue;   // the 24-byte REFUSE
            Frame f;
            CHECK(parse(s.data(),n,f)!=Error::None);
            CHECK(f.header.kind==Kind::Data&&f.header.flags==0&&f.header.index==0&&f.header.counter==0);
            CHECK(f.payload==nullptr&&f.payloadSize==0&&f.tag==nullptr&&f.tagSize==0);
        }
        auto more=s;more.push_back(0);CHECK(parseBuffer(more)!=Error::None);
        // The full frame is accepted, so the loop above is about the cuts and not about a broken sample.
        CHECK(parseBuffer(s)==Error::None);
    }
    {   // DATA is variable length: a cut to 1..1200 inner bytes and an extension within the limit are well-formed
        // frames with another body and tag (the tag check is the caller's). Below 37 bytes is short; 1237 is too long.
        auto good=frame(Kind::Data,1,8);
        for(size_t n=0;n<HeaderSize+TagBytes+1;++n){Frame f;CHECK(parse(good.data(),n,f)!=Error::None);}
        for(size_t n=HeaderSize+TagBytes+1;n<=good.size();++n){Frame f;CHECK(parse(good.data(),n,f)==Error::None&&f.payloadSize==n-HeaderSize-TagBytes);}
        auto more=good;more.push_back(0);Frame f;CHECK(parseBuffer(more,f)==Error::None&&f.payloadSize==9);
        auto big=frame(Kind::Data,1,MaxInner);big.push_back(0);CHECK(parseBuffer(big)==Error::Oversize);
    }
    {   // Header fields. Bad magic, version, kind and flags are refused; a bad index is not (it is not a secret).
        auto good=frame(Kind::Data,1,8);
        for(size_t i=0;i<4;++i){auto b=good;b[i]^=0x01;CHECK(parseBuffer(b)==Error::Magic);}
        for(uint16_t v:{0u,1u,2u,3u,5u,6u,255u,0xffffu}){auto b=good;b[4]=uint8_t(v);b[5]=uint8_t(v>>8);CHECK(parseBuffer(b)==Error::Version);}
        for(uint8_t k:{0,5,6,7,255}){auto b=good;b[6]=k;CHECK(parseBuffer(b)==Error::Kind);}
        auto b=good;b[7]=1;CHECK(parseBuffer(b)==Error::Flags);
        for(uint32_t index:{0u,0xffffffffu,0x80000000u}){b=good;for(unsigned i=0;i<4;++i)b[8+i]=uint8_t(index>>(8*i));CHECK(parseBuffer(b)==Error::None);}
    }
    {   // Counters: DATA refuses 0 and 2^63 and above; the handshake kinds refuse a nonzero counter.
        auto good=frame(Kind::Data,1,8);
        for(uint64_t c:{uint64_t(0),CounterLimit,CounterLimit+5,UINT64_MAX}){
            auto b=good;for(unsigned i=0;i<8;++i)b[12+i]=uint8_t(c>>(8*i));
            CHECK(parseBuffer(b)==Error::Counter);
        }
        auto b=good;for(unsigned i=0;i<8;++i)b[12+i]=uint8_t((CounterLimit-1)>>(8*i));CHECK(parseBuffer(b)==Error::None);   // the largest counter
        for(Kind k:{Kind::Init,Kind::Reply,Kind::Refuse}){
            auto c=(k==Kind::Init?frame(k,0,InitSize-HeaderSize-TagBytes):k==Kind::Reply?frame(k,0,ReplySize-HeaderSize-TagBytes):frame(k,0,4));
            for(unsigned i=0;i<8;++i)c[12+i]=uint8_t(uint64_t(1)>>(8*i));
            CHECK(parseBuffer(c)==Error::Counter);
        }
    }
    {   // Encoders refuse what the wire cannot carry; a malformed header never leaves the parser.
        auto p=payloadOf(4);auto t=tagOf(1);
        Header h{Kind::Data,0,0,1};
        CHECK(throws([&]{encode(h,p.data(),0,t.data());}));
        CHECK(throws([&]{encode(h,p.data(),MaxInner+1,t.data());}));
        CHECK(throws([&]{encode(h,p.data(),4,nullptr);}));
        h.counter=0;CHECK(throws([&]{encode(h,p.data(),4,t.data());}));
        h.counter=CounterLimit;CHECK(throws([&]{encode(h,p.data(),4,t.data());}));
        h={Kind::Data,1,0,1};CHECK(throws([&]{encode(h,p.data(),4,t.data());}));
        h={Kind(0),0,0,1};CHECK(throws([&]{encode(h,p.data(),4,t.data());}));
        h={Kind(5),0,0,1};CHECK(throws([&]{encode(h,p.data(),4,t.data());}));
        auto initBody=payloadOf(InitSize-HeaderSize-TagBytes);
        h={Kind::Init,0,0,1};CHECK(throws([&]{encode(h,initBody.data(),initBody.size(),t.data());}));   // handshake counter must be zero
        h.counter=0;CHECK(!throws([&]{encode(h,initBody.data(),initBody.size(),t.data());}));
        CHECK(throws([&]{encode(h,initBody.data(),initBody.size()-1,t.data());}));
        CHECK(throws([&]{encode(h,initBody.data(),initBody.size(),nullptr);}));
        h={Kind::Reply,0,0,0};CHECK(throws([&]{encode(h,p.data(),ReplySize-HeaderSize-TagBytes-1,t.data());}));
        h={Kind::Refuse,0,0,0};CHECK(throws([&]{encode(h,p.data(),4,t.data());}));
        CHECK(!throws([&]{encode(h,p.data(),4,nullptr);}));
        CHECK(throws([&]{encode(h,p.data(),5,nullptr);}));
        h.counter=1;CHECK(throws([&]{encode(h,p.data(),4,nullptr);}));
    }
}

static void damagedDatagrams(){
    // A damaged frame may still be well formed (the body and tag are opaque); when it is, its spans stay inside it.
    // 30,000 mutations, each in its own allocation so a sanitizer build sees a read past the end.
    uint64_t seed=0x9e3779b97f4a7c15ull;
    auto next=[&]{seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;};
    std::vector<Buffer> samples={frame(Kind::Init,0,InitSize-HeaderSize-TagBytes),frame(Kind::Reply,0,ReplySize-HeaderSize-TagBytes),
                                 frame(Kind::Data,1,1),frame(Kind::Data,5000,MaxInner),frame(Kind::Refuse,0,4),frame(Kind::Refuse,0,12)};
    unsigned accepted=0;
    for(unsigned round=0;round<30000;++round){
        auto b=samples[next()%samples.size()];
        for(unsigned k=next()%4;k;--k)b[next()%b.size()]=uint8_t(next());
        if(next()%5==0)b.resize(next()%(b.size()+2));
        std::vector<uint8_t> exact(b.begin(),b.end());
        Frame f;if(parse(exact.data(),exact.size(),f)!=Error::None)continue;
        ++accepted;
        CHECK(f.payload>=exact.data()&&f.payload+f.payloadSize<=exact.data()+exact.size());
        if(f.tagSize)CHECK(f.tag>=exact.data()&&f.tag+f.tagSize<=exact.data()+exact.size()&&f.tagSize==TagBytes);
        else CHECK(f.tag==nullptr);
        CHECK(f.payloadSize<=MaxInner);
    }
    CHECK(accepted>1000);
}

static void windowTable(){
    // Appendix A, in order, with the exact reason for each refusal.
    ReplayWindow w;
    struct Step{uint64_t counter;Freshness result;uint64_t highest;};
    const std::vector<Step> table={
        {1,Freshness::Fresh,1},{1,Freshness::Duplicate,1},{2,Freshness::Fresh,2},{5,Freshness::Fresh,5},
        {3,Freshness::Fresh,5},{3,Freshness::Duplicate,5},{0,Freshness::Zero,5},{1026,Freshness::Fresh,1026},
        {2,Freshness::Old,1026},{3,Freshness::Duplicate,1026},{4,Freshness::Fresh,1026},{1025,Freshness::Fresh,1026},
        {1025,Freshness::Duplicate,1026},{5000,Freshness::Fresh,5000},{3976,Freshness::Old,5000},{3977,Freshness::Fresh,5000},
        {5000,Freshness::Duplicate,5000},{CounterLimit-1,Freshness::Fresh,CounterLimit-1},
        {CounterLimit,Freshness::Limit,CounterLimit-1},{CounterLimit+5,Freshness::Limit,CounterLimit-1}};
    for(auto& s:table){
        CHECK(w.check(s.counter)==s.result);
        const bool accepted=w.accept(s.counter,[]{return true;});
        CHECK(accepted==(s.result==Freshness::Fresh));
        CHECK(w.highest()==s.highest);
    }
    // A fresh window refuses the edges without moving.
    ReplayWindow fresh;
    CHECK(fresh.check(0)==Freshness::Zero&&fresh.check(CounterLimit)==Freshness::Limit&&fresh.check(UINT64_MAX)==Freshness::Limit);
    CHECK(!fresh.accept(0,[]{return true;})&&fresh.highest()==0);
    CHECK(fresh.check(1)==Freshness::Fresh&&fresh.accept(1,[]{return true;})&&fresh.highest()==1);
}

static void windowClearsAndOrder(){
    {   // A jump of 1024 or more clears the bitmap: a stale bit from before the jump must not refuse a fresh counter.
        ReplayWindow w;
        CHECK(w.accept(1026,[]{return true;}));
        CHECK(w.accept(905,[]{return true;}));           // reordered, within the window; sets bit 905
        CHECK(w.seen(905));
        CHECK(w.accept(5000,[]{return true;}));          // jump of 3974, clears the bitmap
        CHECK(!w.seen(905));
        CHECK(w.check(3977)==Freshness::Fresh);          // 1023 below 5000; bit index 905 is new
        CHECK(w.accept(3977,[]{return true;}));
        CHECK(w.check(905)==Freshness::Old);
    }
    {   // The order is check, authenticate, mark: a forged huge counter that fails authentication changes nothing.
        ReplayWindow w;
        CHECK(w.accept(1,[]{return true;}));
        CHECK(!w.accept(1000000,[]{return false;}));
        CHECK(w.highest()==1);
        CHECK(w.check(2)==Freshness::Fresh);
        CHECK(!w.accept(3,[]{return false;}));
        CHECK(w.check(3)==Freshness::Fresh);             // not marked by the failed authentication
        CHECK(w.accept(2,[]{return true;}));
        CHECK(w.highest()==2&&w.check(1)==Freshness::Duplicate);
    }
    {   // A duplicate is refused before authentication runs.
        ReplayWindow w;unsigned calls=0;
        CHECK(w.accept(7,[&]{++calls;return true;}));
        CHECK(!w.accept(7,[&]{++calls;return true;})&&calls==1);
    }
}

static void windowModel(){
    // Random order against a simple set: the same accept/refuse decision and the same highest.
    ReplayWindow w;
    uint64_t highest=0;
    std::set<uint64_t> seen;
    uint64_t seed=0x243f6a8885a308d3ull;
    auto next=[&]{seed^=seed<<13;seed^=seed>>7;seed^=seed<<17;return seed;};
    unsigned accepted=0;
    for(unsigned round=0;round<20000;++round){
        uint64_t c;
        switch(next()%4){
        case 0:c=1+next()%100000;break;
        case 1:c=highest+1+next()%2000;break;
        case 2:c=1+next()%8;break;
        default:c=next()%2?0:(next()%2?CounterLimit:CounterLimit+next()%100);break;
        }
        bool expect=!(c==0||c>=CounterLimit);
        if(expect){
            if(c>highest)expect=true;
            else if(highest-c>=ReplayWindowBits)expect=false;
            else expect=!seen.count(c);
        }
        const bool got=w.accept(c,[]{return true;});
        CHECK(got==expect);
        if(got){
            ++accepted;
            if(c>highest)highest=c;
            seen.insert(c);
            const uint64_t lowest=highest>=ReplayWindowBits-1?highest-(ReplayWindowBits-1):0;
            seen.erase(seen.begin(),seen.lower_bound(lowest));
        }
        CHECK(w.highest()==highest);
    }
    CHECK(accepted>5000);
}

int main(){
    layout();roundTrip();refusals();damagedDatagrams();windowTable();windowClearsAndOrder();windowModel();
    if(failures)return 1;
    std::puts("seal tests passed");return 0;
}
