#pragma once
// The keys an enemy is known by, from its locator's UUID: one definition of each scheme (the names the features use,
// enemies::key, bts::key, groupscan::uuidKey, worldmules::worldKey and bt_identity::memberKey, are these). The keys go
// on the wire: a change here is a change of the protocol.
//  - prefixKey: the UUID's first 52 bits, little-endian (the group enemy events, the MULE and gazer tables, scan marks);
//  - hashKey: FNV-1a 64 over the 16 bytes, cut to 40 bits under a kind bit; `fold` mixes the high 24 bits into the low
//    first (the world MULEs' keys) or not (the BT members' keys).
// A mod's own clone (muleat.cpp) has a locator UUID that starts with "openstra": isClone.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
namespace mod::enemykey {
using Uuid=std::array<uint8_t,16>;
constexpr uint64_t PrefixMask=(uint64_t(1)<<52)-1,HashMask=(uint64_t(1)<<40)-1;
inline uint64_t prefixKey(const Uuid& u){
    uint64_t v=0;std::memcpy(&v,u.data(),8);
#ifndef MUTANT_ENEMYKEY_PREFIX_SHORT
    return v&PrefixMask;
#else
    return v&((uint64_t(1)<<48)-1);
#endif
}
inline uint64_t fnv1a(const uint8_t* p,size_t n){
    uint64_t h=0xcbf29ce484222325ULL;
    for(size_t i=0;i<n;++i){h^=p[i];h*=0x100000001b3ULL;}
    return h;}
inline uint64_t hashKey(const Uuid& u,uint64_t kindBit,bool fold){
    uint64_t h=fnv1a(u.data(),u.size());
#ifndef MUTANT_ENEMYKEY_NO_FOLD
    if(fold)h^=h>>40;
#endif
    return kindBit|(h&HashMask);}
inline bool isClone(const Uuid& u){return std::memcmp(u.data(),"openstra",8)==0;}
}
