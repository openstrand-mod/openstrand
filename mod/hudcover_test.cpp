#include "hudcover.h"
#include <cstdio>
#include <vector>
#define CHECK(x) do{if(!(x)){std::printf("FAIL %d: %s\n",__LINE__,#x);return 1;}}while(0)
using mod::hudcover::Cover;
int main(){
    Cover c;bool vis=true;std::vector<std::pair<uint64_t,bool>> calls;auto show=[&](uint64_t e,bool on){calls.push_back({e,on});vis=on;};
    // Nothing is touched while nobody builds.
    for(int i=0;i<3;++i)c.step(1,10,vis,false,show);
    CHECK(calls.empty()&&!c.covered());
    // Hidden once, held, shown again once.
    for(int i=0;i<3;++i)c.step(1,10,vis,true,show);
    CHECK(calls.size()==1&&!vis&&c.covered());
    vis=true;c.step(1,10,vis,true,show);CHECK(calls.size()==2&&!vis);        // the game showed it meanwhile: hidden again
    for(int i=0;i<3;++i)c.step(1,10,vis,false,show);
    CHECK(calls.size()==3&&vis&&!c.covered());
    // What the game hid itself stays hidden.
    vis=false;calls.clear();c.step(1,10,vis,true,show);c.step(1,10,vis,false,show);CHECK(calls.empty()&&!vis);
    // A new HUD after a load: the old element is not touched, the new one is covered and given back.
    vis=true;c.step(1,10,vis,true,show);calls.clear();vis=true;c.step(2,20,vis,false,show);CHECK(calls.empty()&&vis);
    c.step(2,20,vis,true,show);CHECK(calls.size()==1&&calls[0].first==20);c.step(2,20,vis,false,show);CHECK(vis&&calls.back().first==20);
    // No root found: nothing.
    calls.clear();c.step(3,0,false,true,show);c.step(3,0,false,false,show);CHECK(calls.empty());
    // A notice's words.
    using mod::hudcover::plain;
    CHECK(plain(u"Bea: hello")=="Bea: hello"&&plain(u"<color name=blue>Bea</color>: 3 < 4")=="Bea: 3 < 4"&&plain(u"caf\u00e9 \u2192 \U0001F44D")=="caf\xc3\xa9 \xe2\x86\x92 \xf0\x9f\x91\x8d");
    CHECK(plain(std::u16string{u'a',char16_t(0xd800),u'b',u'\n',u'c'})=="a?b c");
    std::puts("hudcover: ok");return 0;}
