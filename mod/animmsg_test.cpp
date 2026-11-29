// The animation network events' block encoding (animmsg.h): round trip, the oldest dropped past EventsMax, and every
// malformed block refused as a whole.
#include "animmsg.h"
#include <cstdio>
using namespace mod::animmsg;
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"animmsg oracle line %d: %s\n",__LINE__,#x);++failures;}}while(0)
int main(){
    std::vector<Event> v={{Kind::State,7,0xffff,0},{Kind::Message,0x471c03c7u,0xffff,1},{Kind::NodeMessage,3,12,0}};
    auto b=encode(v);CHECK(b.size()==3*EventBytes);CHECK(decode(b)==v);
    std::vector<Event> many;for(uint32_t i=0;i<20;++i)many.push_back({Kind::Message,i,0xffff,0});
    auto m=decode(encode(many));CHECK(m.size()==EventsMax&&m.front().id==20-EventsMax&&m.back().id==19);   // the newest kept
    auto bad=b;bad[0]=0;CHECK(decode(bad).empty());bad[0]=4;CHECK(decode(bad).empty());
    bad=b;bad[7]=2;CHECK(decode(bad).empty());
    bad=b;bad.pop_back();CHECK(decode(bad).empty());
    std::vector<uint8_t> big((EventsMax+1)*EventBytes,0);for(size_t i=0;i<big.size();i+=EventBytes)big[i]=2;CHECK(decode(big).empty());
    CHECK(decode({}).empty()&&encode({}).empty());
    CHECK(!installed()&&replay(1,v)==0);   // nothing replays before install
    if(failures){std::fprintf(stderr,"animmsg test: %d failure(s)\n",failures);return 1;}
    std::puts("animmsg: all checks passed");return 0;}
