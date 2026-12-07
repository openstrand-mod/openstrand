#pragma once
// FNV-1a, the one non-cryptographic hash of every tree (keys, ids, checksums), and the base-62 digits of object ids.
// Many keys are made with the 64-bit FNV-1a over a text and travel on the wire or sit in saved files, so both sides
// must make them the same way: they all come from here.
#include <cstddef>
#include <cstdint>
#include <string>
namespace common {
constexpr uint64_t Fnv64Basis=14695981039346656037ull;   // the standard 64-bit offset basis (0xcbf29ce484222325)
// The basis most of OpenStrand's own keys were made with: the standard one without its last digit. Keys already on the
// wire and in world files use it (supply parties, level keys, object and mission ids, marker ids), so it stays.
constexpr uint64_t Fnv64ShortBasis=1469598103934665603ull;
constexpr uint64_t Fnv64Prime=1099511628211ull;
constexpr uint32_t Fnv32Basis=2166136261u,Fnv32Prime=16777619u;
// Bytes. (A separate name: a string literal would pick a (pointer, size) overload over the text one.)
inline uint64_t fnv1a64Bytes(const void* data,size_t n,uint64_t h=Fnv64Basis){
    auto p=static_cast<const unsigned char*>(data);
    for(size_t i=0;i<n;++i){h^=p[i];h*=Fnv64Prime;}
    return h;}
inline uint64_t fnv1a64(const std::string& s,uint64_t h=Fnv64Basis){return fnv1a64Bytes(s.data(),s.size(),h);}
inline uint32_t fnv1a32Bytes(const void* data,size_t n,uint32_t h=Fnv32Basis){
    auto p=static_cast<const unsigned char*>(data);
    for(size_t i=0;i<n;++i){h^=p[i];h*=Fnv32Prime;}
    return h;}
inline uint32_t fnv1a32(const std::string& s,uint32_t h=Fnv32Basis){return fnv1a32Bytes(s.data(),s.size(),h);}
// The same with the bytes [from, from+count) read as zero: a checksum kept inside the bytes it covers (the wire packet's
// at bytes 120..123, core/core.cpp, core/broadcast_client.cpp and the mod).
inline uint32_t fnv1a32Masked(const uint8_t* b,size_t n,size_t from,size_t count){
    uint32_t h=Fnv32Basis;for(size_t i=0;i<n;++i){h^=(i>=from&&i<from+count)?0:b[i];h*=Fnv32Prime;}return h;}
// The short-basis hash with a seed mixed into the basis: object, road and mission ids, supply parties.
inline uint64_t fnv1a64Seeded(const std::string& s,uint64_t seed){return fnv1a64(s,Fnv64ShortBasis^seed);}
// A 52-bit key (exact in a JSON number read as a double) of a text: the level key of an object id the server and the
// mod both make (seed 0), a player's supply party (seed 0x5199, plus one).
inline int64_t key52(const std::string& s,uint64_t seed=0){return int64_t(fnv1a64Seeded(s,seed)&((uint64_t(1)<<52)-1));}
// A compile-time 32-bit FNV-1a of a C string (switch labels, table keys).
constexpr uint32_t fnv1a32c(const char* s,uint32_t h=Fnv32Basis){return *s?fnv1a32c(s+1,(h^uint8_t(*s))*Fnv32Prime):h;}
// The 62 digits of the game's object ids and ours: 0-9, A-Z, a-z.
constexpr const char* Digits62="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
}
