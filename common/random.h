#pragma once
// The system's random generator, the one source of secrets, nonces and tokens in every tree: BCryptGenRandom on
// Windows, /dev/urandom elsewhere. Never std::random_device (MinGW's could be a fixed sequence) and never a fallback to
// a clock: a failure is reported, not hidden.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>
#ifdef _WIN32
#include "win_include.h"
#include <bcrypt.h>
#endif
namespace common {
inline bool osRandom(void* out,size_t n){
#ifdef _WIN32
    return BCryptGenRandom(nullptr,static_cast<PUCHAR>(out),ULONG(n),BCRYPT_USE_SYSTEM_PREFERRED_RNG)==0;
#else
    std::FILE* f=std::fopen("/dev/urandom","rb");if(!f)return false;
    const bool ok=std::fread(out,1,n,f)==n;std::fclose(f);return ok;
#endif
}
// A random 64-bit number that is not zero (zero means "none" in many places); throws when the system gives nothing.
inline uint64_t random64(){
    for(int attempt=0;attempt<4;++attempt){uint64_t v=0;if(osRandom(&v,sizeof v)&&v)return v;}
    throw std::runtime_error("the system's random number generator gave nothing");}
inline uint32_t random32(){
    for(int attempt=0;attempt<4;++attempt){uint32_t v=0;if(osRandom(&v,sizeof v)&&v)return v;}
    throw std::runtime_error("the system's random number generator gave nothing");}
// `n` random lower-case hex digits.
inline std::string randomHex(size_t n){
    std::string bytes((n+1)/2,'\0');
    if(!osRandom(&bytes[0],bytes.size()))throw std::runtime_error("the system's random number generator gave nothing");
    static const char* hex="0123456789abcdef";std::string out;
    for(unsigned char b:bytes){out+=hex[b>>4];if(out.size()<n)out+=hex[b&15];}
    out.resize(n);return out;}
}
