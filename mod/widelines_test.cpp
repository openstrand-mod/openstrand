// Where a line of Chinese, Japanese or Korean ends (widelines.h).
#include "../common/test_support.h"
#include "widelines.h"
using mod::widelines::broken;using mod::widelines::needed;
int main(){
    auto w=[](char32_t c){return c<0x2e80?1.:2.;};   // a wide character is two narrow ones
    CHECK(needed("\u4f60\u597d")&&needed("a \ud55c")&&needed("\u3042")&&!needed("caf\u00e9 \u0416 \u2026 \u201ca\u201d")&&!needed("")&&!needed("\xe4\xbd"));
    CHECK(broken("\u4e00\u4e8c\u4e09\u56db\u4e94\u516d",6,w)=="\u4e00\u4e8c\u4e09\n\u56db\u4e94\u516d");
    // No line begins with a full stop, a small kana or a closing bracket: what stands before it goes along; none ends with an opening one.
    CHECK(broken("\u4e00\u4e8c\u4e09\u3002\u56db",6,w)=="\u4e00\u4e8c\n\u4e09\u3002\u56db");
    CHECK(broken("\u4e00\u4e8c\u3057\u3087\u3046",6,w)=="\u4e00\u4e8c\n\u3057\u3087\u3046"&&broken("\u4e00\u4e8c\u300c\u4e09\u300d\u56db",6,w)=="\u4e00\u4e8c\n\u300c\u4e09\u300d\n\u56db");
    // A word in between stays whole, Korean breaks at its spaces, a line end of its own counts anew.
    CHECK(broken("\u4e00\u4e8cStrandbox\u4e09",10,w)=="\u4e00\u4e8c\nStrandbox\n\u4e09"&&broken("\ud55c\uad6d \uc5b4\ub9d0 \ud558\ub098",9,w)=="\ud55c\uad6d \uc5b4\ub9d0\n\ud558\ub098");
    CHECK(broken("\u4e00\n\u4e8c\u4e09\u56db",4,w)=="\u4e00\n\u4e8c\u4e09\n\u56db"&&broken("\u4e00\u4e8c\n",9,w)=="\u4e00\u4e8c\n");
    // Longer than any line: cut where it is full. Nothing lost, broken text as it is.
    CHECK(broken("abcdefg\u4e00",3,w)=="abc\ndef\ng\u4e00"&&broken("\xff\u4e00",2,w)=="\xff\u4e00"&&broken("\u4e00",0,w)=="\u4e00"&&broken("\u3002\u3002\u3002",2,w)=="\u3002\n\u3002\n\u3002");
    if(failures)return 1;
    std::puts("wide lines: ok");return 0;}
