#include "catcherattack.h"
#include <cmath>
#include <cstdio>
#include <cstring>
using namespace mod::catcherattack;
namespace {
unsigned failures=0;
#define CHECK(x) do{if(!(x)){++failures;std::fprintf(stderr,"catcherattack_test.cpp oracle: %s (line %d)\n",#x,__LINE__);}}while(0)
std::vector<uint8_t> records(size_t n){return std::vector<uint8_t>(n*RecordBytes,0);}
void setBool(std::vector<uint8_t>& r,size_t i,uint8_t v){r[i*RecordBytes+KindAt]=0;r[i*RecordBytes+ValueAt]=v;}
void setFloat(std::vector<uint8_t>& r,size_t i,float v){r[i*RecordBytes+KindAt]=1;std::memcpy(&r[i*RecordBytes+ValueAt],&v,4);}
}
int main(){
    // the live catcher's names (a part): the attack records are found by name, in order
    const std::vector<std::string> names{"Distance_To_Camera","Teleported","Move","Turn","Squat","Jump","Is_On_Ground","Speed","Gesture","Rush","Long_Range_Attack","Annihilation","Gesture_Hit"};
    const auto at=attackRecords(names);
    CHECK((at==std::vector<size_t>{4,5,9,10,11,12}));
    CHECK(attackRecords({"Move","Turn","Speed"}).empty());
    // a BT-area catcher's Gesture is no attack (it gestures searching); the story catcher's is
    CHECK((attackRecords(names,true)==std::vector<size_t>{8}));
    {const std::vector<std::string> story{"Distance_To_Camera","Move","Gesture","Gesture_Type_1","Gesture_Target_Enable","Jump_Warp_Enabled","IsBoss","NearAttackType"};
     CHECK((attackRecords(story,true)==std::vector<size_t>{2,4,5}));CHECK(attackRecords(story).empty());}
    auto r=records(names.size());
    // hunting: moving, turning, a gesture, a speed: not an attack
    setBool(r,2,1);setBool(r,8,1);setFloat(r,7,0.5f);setFloat(r,3,12.f);
    CHECK(!attacking(r.data(),names.size(),at));
    // the crouch, the pounce, the grab, a float record set
    {auto x=r;setBool(x,4,1);CHECK(attacking(x.data(),names.size(),at));}
    {auto x=r;setBool(x,5,1);CHECK(attacking(x.data(),names.size(),at));}
    {auto x=r;setBool(x,11,1);CHECK(attacking(x.data(),names.size(),at));}
    {auto x=r;setFloat(x,10,0.7f);CHECK(attacking(x.data(),names.size(),at));}
    {auto x=r;setFloat(x,10,std::nanf(""));CHECK(!attacking(x.data(),names.size(),at));}
    {auto x=r;x[4*RecordBytes+KindAt]=2;x[4*RecordBytes+ValueAt]=1;CHECK(!attacking(x.data(),names.size(),at));}   // a vector: not read
    // a record past the end, no records
    {auto x=records(5);setBool(x,4,1);CHECK(attacking(x.data(),5,at));CHECK(!attacking(x.data(),4,at));CHECK(!attacking(nullptr,5,at));}
    // the lock: held through the attack and TailMs after its last sight, not before any
    Lock l;CHECK(!l.locked(1000));
    l.see(false,1000);CHECK(!l.locked(1000));
    l.see(true,2000);CHECK(l.locked(2000)&&l.locked(2000+TailMs-1)&&!l.locked(2000+TailMs));
    l.see(true,3000);l.see(false,3016);CHECK(l.locked(3016)&&l.locked(3000+TailMs-1)&&!l.locked(3000+TailMs));
    // the engage: at its Sam, charging at it; not hunting nor far, and not a charge from afar
    {Engage e;e.see(25,0);CHECK(!e.engaged());
     e.see(24,250);CHECK(!e.engaged());              // hunting: 4 m/s
     e.see(21,500);CHECK(e.engaged());               // 12 m/s within 30 m: the charge begins
    }
    {Engage e;e.see(21,0);e.see(18,250);CHECK(e.engaged());   // 12 m/s within 30 m: a charge
     e.see(17.5,500);CHECK(!e.engaged());            // 2 m/s at 17.5 m: over
     e.see(9.5,750);CHECK(e.engaged());              // close
     e.see(6,1000);CHECK(e.engaged());
     e.see(12,1250);CHECK(!e.engaged());             // backing off
     e.see(-1,1500);CHECK(!e.engaged());e.see(8,1750);CHECK(e.engaged());e.see(11,1800);CHECK(!e.engaged());}
    {Engage e;e.see(80,0);e.see(60,250);CHECK(!e.engaged());}   // 80 m/s from afar (a teleport, a wrong read): no charge
    {Engage e;e.see(25,0);e.see(24,50);e.see(20,90);CHECK(!e.engaged());   // too short a span to judge: the 0 ms sample kept
     e.see(19,300);CHECK(e.engaged());}                                     // 6 m in 300 ms: 20 m/s
    if(failures){std::fprintf(stderr,"catcherattack: %u failure(s)\n",failures);return 1;}
    std::puts("catcherattack: an attack is read from the records and holds the lock through its tail");return 0;
}
