// Players this one does not want to hear (quietlist.h): turned on and off, kept, and a damaged file harms nothing.
#include "../common/test_support.h"
#include "quietlist.h"
using mod::quietlist::List;
int main(){
    List l;CHECK(!l.has(7)&&l.turn(7,"Bea")&&l.has(7)&&!l.has(8)&&!l.has(0)&&!l.turn(0,"x"));
    CHECK(l.turn(18446744073709551615ull,"\u0411\u043e\u0431\n5 Ann")&&l.size()==2);const List k(l.text());CHECK(k.size()==2&&k.has(7)&&k.has(18446744073709551615ull)&&!k.has(5)&&k.text()==l.text());   // a name cannot add a line
    CHECK(l.turn(7,"Bea")&&!l.has(7)&&l.ids()==std::set<uint64_t>{18446744073709551615ull});
    CHECK(List("").size()==0&&List("nonsense\n12\n0 Ann\n9 \n10 Cy").ids()==std::set<uint64_t>({9,10}));
    List full;for(uint64_t i=1;i<=mod::quietlist::Most;++i)CHECK(full.turn(i,"a"));CHECK(!full.turn(9999,"b")&&full.turn(3,"a")&&full.turn(9999,"b"));
    if(failures)return 1;
    std::puts("quiet list: ok");return 0;}
