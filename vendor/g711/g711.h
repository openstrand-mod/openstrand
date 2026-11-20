#pragma once
// Original MIT implementation of G.711 mu-law; no third-party source is included.
#include <cstdint>
namespace ds::g711 {
inline uint8_t encode(int16_t sample) {
    int n=sample; const int sign=n<0?0x80:0;
    if(n<0)n=-n;
    if(n>32635)n=32635;
    n+=132;
    int exponent=7;
    for(int bit=0x4000;exponent>0&&!(n&bit);bit>>=1)--exponent;
    return uint8_t(~(sign|(exponent<<4)|((n>>(exponent+3))&15)));
}
inline int16_t decode(uint8_t code) {
    unsigned n=uint8_t(~code);
    int magnitude=int(((n&15)<<3)+132)<<((n>>4)&7);
    magnitude-=132;
    return int16_t(n&128?-magnitude:magnitude);
}
}
