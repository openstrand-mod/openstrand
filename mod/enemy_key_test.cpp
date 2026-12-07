// enemy_key.h and the five names that use it: the same keys as before the schemes were shared (the wire format), the
// three prefix names equal, and the clone prefix. Mutants: Makefile ENEMYKEY_MUTANTS.
#include "enemy_key.h"
#include "bt_identity.h"
#include "bts.h"
#include "enemies.h"
#include "groupscan.h"
#include "trapsteer.h"
#include "worldmules.h"
#include <cstdio>
static int failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"enemy key oracle: %s (line %d)\n",#x,__LINE__);++failures;}}while(0)
int main(){
    using mod::enemykey::Uuid;
    Uuid a{},b{},zero{},c{};
    for(int i=0;i<16;++i){a[i]=uint8_t(i*17+3);b[i]=uint8_t(0xff-i*5);}
    c[15]=1;
    // Keys the five functions gave before they shared one definition (prefix x3, world MULE, BT member).
    const struct {const Uuid* u;uint64_t prefix,world,member;} golden[]={
        {&a,0x9584736251403ull,0x40087e7797ce2ull,0x20087e7e4d275ull},
        {&b,0x1e6ebf0f5faffull,0x400c528e7df2aull,0x200c5286662e5ull},
        {&c,0x0ull,0x400b9607742acull,0x200b960ff62b2ull}};
    for(const auto& g:golden){
        CHECK(mod::enemies::key(*g.u)==g.prefix);CHECK(mod::bts::key(*g.u)==g.prefix);CHECK(mod::groupscan::uuidKey(*g.u)==g.prefix);
        CHECK(mod::worldmules::worldKey(*g.u)==g.world);CHECK(mod::bt_identity::memberKey(*g.u)==g.member);
        CHECK(mod::enemykey::prefixKey(*g.u)==g.prefix);
        CHECK(mod::enemykey::hashKey(*g.u,mod::trapsteer::WorldBit,true)==g.world);
        CHECK(mod::enemykey::hashKey(*g.u,mod::bt_identity::KeyBit,false)==g.member);
    }
    CHECK(mod::bt_identity::memberKey(zero)==0);   // a null UUID is not an identity
    // The prefix takes 52 bits: the 7th byte's high nibble is out, its low nibble in.
    Uuid d{};d[6]=0xff;CHECK(mod::enemykey::prefixKey(d)==0xf000000000000ull);
    // Clones: the mod's own MULEs.
    Uuid clone{};std::memcpy(clone.data(),"openstra",8);clone[8]=7;
    CHECK(mod::enemykey::isClone(clone)&&mod::enemies::isClone(clone));CHECK(!mod::enemykey::isClone(a));
    clone[7]='b';CHECK(!mod::enemykey::isClone(clone));
    if(failures){std::fprintf(stderr,"enemy key test: %d failures\n",failures);return 1;}
    std::puts("enemy key test: the five key names give the keys they gave before, clones by prefix");
    return 0;
}
