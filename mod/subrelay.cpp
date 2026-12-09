#include "subrelay.h"
#include "../world/orderflags.h"
namespace mod::subrelay {
uint64_t hashKey(const uint8_t k[16]){
    uint64_t h=1469598103934665603ull;
    for(int i=0;i<16;++i){h^=k[i];h*=1099511628211ull;}
    return (h^(h>>52))&world::orderflags::SubtitleKeyMost;
}
groupevents::Event show(const Line& l){
    groupevents::Event e;e.kind="subtitle";e.key=int64_t(l.key);e.value=1;e.text=l.text;e.speaker=l.speaker;
    e.data={double(l.kind),double(l.word5),double(l.word6),double(l.mode)};return e;
}
groupevents::Event remove(uint64_t key){groupevents::Event e;e.kind="subtitle";e.key=int64_t(key);e.value=0;return e;}
bool Book::hear(const groupevents::Event& e,Line& out){
    if(e.kind!="subtitle"||e.own||e.value!=1||e.party<=0||e.key<1||e.data.size()!=4)return false;
    const uint64_t k=uint64_t(e.key);
#ifndef MUTANT_SUBRELAY_LOCAL
    if(local_.count(k))return false;     // this game plays the scene: it shows the line itself
#endif
#ifndef MUTANT_SUBRELAY_REPEAT
    if(shown_.count(k))return false;
#endif
    shown_[k]=true;
    out.key=k;out.text=e.text;out.speaker=e.speaker;out.kind=uint8_t(e.data[0]);out.word5=uint32_t(e.data[1]);out.word6=uint32_t(e.data[2]);out.mode=uint8_t(e.data[3]);
    return true;
}
bool Book::removeOf(const groupevents::Event& e,uint64_t& key){
    if(e.kind!="subtitle"||e.own||e.value!=0||e.key<1)return false;
    key=uint64_t(e.key);return shown_.erase(key)>0;
}
}
