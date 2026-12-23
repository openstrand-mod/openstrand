#include "cargolabels.h"
#include "../common/test_support.h"
#include <cstring>
using namespace mod::cargolabels;
int main(){
    CHECK(showOf("few")==Show::Few&&showOf("none")==Show::None&&showOf("all")==Show::All&&!showOf("")&&!showOf("off"));
    // Twelve of one thing for one order on a truck, two of another, one on the ground, one on his back, one on a cart.
    std::vector<Case> v;for(uint64_t i=0;i<12;++i)v.push_back({100+i,Truck,7,0xaa,5});v.push_back({200,Truck,7,0xbb,5});v.push_back({201,Truck,7,0xbb,5});v.push_back({300,0,0,0xaa,5});v.push_back({301,1,1,0xaa,5});v.push_back({302,Cart,9,0xaa,5});
    CHECK(hidden(v,Show::All).empty()&&hidden(v,Show::None).size()==15);
    const auto few=hidden(v,Show::Few);CHECK(few.size()==12&&few.front()==101&&few.back()==201);                         // one of each stays: 100, 200 and the cart's
    CHECK(hidden({},Show::None).empty()&&hidden(std::vector<Case>(3,{0,Truck,1,1,1}),Show::None).empty());
    // The list: only what is to be hidden, with all that lies over it; nothing of another kind or without a cargo marker.
    alignas(8) uint8_t marker[4][0x40]{};for(auto& m:marker)m[MarkerType]=BaggageMarker;marker[1][MarkerState]=Reached;marker[2][MarkerType]=1;
    uint8_t list[8*RecordSize]{};auto put=[&](int i,uint8_t kind,int m,uint64_t id){uint8_t* r=list+size_t(i)*RecordSize;r[RecordKind]=kind;const uint8_t* p=m<0?nullptr:marker[m];std::memcpy(r+RecordMarker,&p,8);std::memcpy(r+RecordId,&id,8);};
    put(0,0x33,0,101);put(1,0x49,0,101);put(2,0x33,1,102);put(3,0x33,2,103);put(4,0x34,3,104);put(5,0x09,0,101);put(6,0x33,-1,105);put(7,0x33,0,999);
    Board b;b.publish(few);const auto c=apply(list,8,b.now());auto kind=[&](int i){return list[size_t(i)*RecordSize+RecordKind];};
    CHECK(c.records==8&&c.cargo==5&&c.hidden==2&&kind(0)==0&&kind(1)==0);                                                // the package and the "empty" over it
    CHECK(kind(2)==0x33&&kind(3)==0x33&&kind(4)==0x34&&kind(5)==0x09&&kind(6)==0x33&&kind(7)==0x33);                  // reached for, not cargo, never carried, a goal, no marker, not on the list
    const auto* was=&b.now();b.publish(few);CHECK(was==&b.now());b.publish({});CHECK(b.now().count==0&&was->count==12&&apply(list,8,b.now()).hidden==0&&apply(nullptr,8,b.now()).records==0&&apply(list,-1,b.now()).records==0);
    std::vector<uint64_t> many;for(uint64_t i=1;i<=900;++i)many.push_back(i);b.publish(many);CHECK(b.now().count==Most&&b.now().has(1)&&!b.now().has(900));
    if(!failures)std::puts("cargolabels: one of a kind or none on vehicles, the rest untouched");
    return failures?1:0;
}
