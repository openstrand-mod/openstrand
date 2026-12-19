#include "freebuild.h"
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <map>
#include <vector>
#include "../common/test_support.h"
using namespace mod::freebuild;
constexpr uint64_t Base=0x140000000;
struct Game {
    std::map<uint64_t,uint8_t> m;unsigned writes=0;int failAt=-1;
    Game(){for(auto& p:Patches){for(unsigned i=0;i<4;++i)m.emplace(Base+p.rva-4+i,p.before[i]);m[Base+p.rva]=p.off;for(unsigned i=0;i<5;++i)m.emplace(Base+p.rva+1+i,p.after[i]);}
        for(auto& p:Patches)m[Base+p.rva]=p.off;}
    Read reader(){return [this](uint64_t a,uint8_t* o,size_t n){for(size_t i=0;i<n;++i){auto it=m.find(a+i);if(it==m.end())return false;o[i]=it->second;}return true;};}
    Write writer(){return [this](uint64_t a,uint8_t v){if(failAt>=0&&int(writes)==failAt){++writes;return false;}++writes;m[a]=v;return true;};}
    bool all(bool on){for(auto& p:Patches)if(m[Base+p.rva]!=(on?p.on:p.off))return false;return true;}
};
int main(){
    {   Game g;CHECK(apply(Base,true,g.reader(),g.writer())==State::On&&g.all(true)&&g.writes==Patches.size());
        CHECK(apply(Base,true,g.reader(),g.writer())==State::On&&g.writes==Patches.size());   // nothing left to do
        CHECK(apply(Base,false,g.reader(),g.writer())==State::Off&&g.all(false));}
    {   // Another build: a byte differs anywhere near any place, and nothing is written.
        for(auto& p:Patches)for(int at:{-4,-1,0,1,5}){Game g;const uint64_t a=Base+p.rva+at;bool neighbour=false;for(auto& q:Patches)neighbour=neighbour||(at&&Base+q.rva==a);if(neighbour)continue;
            g.m[a]=uint8_t(g.m[a]^0x5a);if(at==0&&(g.m[a]==p.on||g.m[a]==p.off))g.m[a]=0xcc;CHECK(apply(Base,true,g.reader(),g.writer())==State::Differs&&!g.writes);}
        Game g;g.m.erase(Base+Patches.back().rva+5);CHECK(apply(Base,true,g.reader(),g.writer())==State::Differs&&!g.writes);}
    {   // A write refused half way: everything back as it was.
        Game g;g.failAt=5;CHECK(apply(Base,true,g.reader(),g.writer())==State::Failed&&g.all(false));}
    {   // The Xbox app's build: each rule where the map puts it, with that build's own bytes (two for the refusal text).
        static const uint64_t XboxAt[13]={0x2dedf87,0x2dedfcd,0x2ded034,0x299f5e9,0x2dc4d74,0x2dc4d77,0x2dc4d8d,0x2deb42b,0x2dfaf1e,0x2dfc2c5,0x2e30322,0x2e30326,0x2dc5b40};
        std::vector<mod::image::Run> runs;
        for(size_t k=0;k<Patches.size();++k)runs.push_back({Patches[k].rva,uint32_t(XboxAt[k]),1});
        std::sort(runs.begin(),runs.end(),[](auto& a,auto& b){return a.pinned<b.pinned;});
        static std::vector<mod::image::Run> kept;kept=runs;
        static const mod::image::Map XboxMap{"xbox","",kept.data(),kept.size()};
        const mod::ImageBase xb(Base,&XboxMap);
        struct XGame {
            std::map<uint64_t,uint8_t> m;unsigned writes=0;
            XGame(){for(size_t k=0;k<Patches.size();++k){const auto& v=XboxPatches[k];const uint64_t at=Base+XboxAt[k];
                for(unsigned i=0;i<4;++i)m.emplace(at-4+i,v.before[i]);
                for(unsigned i=0;i<5;++i)m.emplace(at+v.n+i,v.after[i]);}
                for(size_t k=0;k<Patches.size();++k)for(unsigned i=0;i<XboxPatches[k].n;++i)m[Base+XboxAt[k]+i]=XboxPatches[k].off[i];}
            Read reader(){return [this](uint64_t a,uint8_t* o,size_t n){for(size_t i=0;i<n;++i){auto it=m.find(a+i);if(it==m.end())return false;o[i]=it->second;}return true;};}
            Write writer(){return [this](uint64_t a,uint8_t v){++writes;m[a]=v;return true;};}
            bool all(bool on){for(size_t k=0;k<Patches.size();++k)for(unsigned i=0;i<XboxPatches[k].n;++i)if(m[Base+XboxAt[k]+i]!=(on?XboxPatches[k].on[i]:XboxPatches[k].off[i]))return false;return true;}
        };
        {XGame g;CHECK(apply(xb,true,g.reader(),g.writer())==State::On&&g.all(true));
         CHECK(g.m[Base+0x299f5e9]==0x90&&g.m[Base+0x299f5ea]==0xe9);   // je rel32 -> nop; jmp rel32: the same target
         CHECK(apply(xb,false,g.reader(),g.writer())==State::Off&&g.all(false));}
        {   // The pinned build's bytes at the Xbox places: refused, nothing written.
            XGame g;for(size_t k=0;k<Patches.size();++k){const uint64_t at=Base+XboxAt[k];const auto& p=Patches[k];
                for(unsigned i=0;i<4;++i)g.m[at-4+i]=p.before[i];
                g.m[at]=p.off;
                for(unsigned i=0;i<5;++i)g.m[at+1+i]=p.after[i];}
            CHECK(apply(xb,true,g.reader(),g.writer())==State::Differs&&!g.writes);}
        {   // A byte after the two-byte rule differs: refused.
            XGame g;g.m[Base+0x299f5e9+2]^=0x5a;CHECK(apply(xb,true,g.reader(),g.writer())==State::Differs&&!g.writes);}
        {   // A rule the map has no place for: refused, nothing written.
            std::vector<mod::image::Run> fewer(kept.begin()+1,kept.end());
            const mod::image::Map partial{"xbox","",fewer.data(),fewer.size()};
            XGame g;CHECK(apply(mod::ImageBase(Base,&partial),true,g.reader(),g.writer())==State::Differs&&!g.writes);}
    }
    if(!failures)std::puts("free build checks passed");
    return failures?1:0;
}
