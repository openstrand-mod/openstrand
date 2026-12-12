// The native body lookup must refuse an observation whose entity has since gone or changed class.
#include "drivenative.h"
#include "../common/test_support.h"
#include <vector>
using namespace mod::drivenative;
int main(){
    Api api;bool live=true;std::vector<int> calls;int index=-1;
    api.alive=[&](uint64_t e,uint8_t kind){calls.push_back(1);return live&&e==0x10000&&kind==2;};
    auto native=[&](uint64_t e,int* idx){calls.push_back(2);CHECK(e==0x10000);*idx=3;return uint64_t(0x20000);};
    CHECK(firstInstance(api,0x10000,2,&index,native)==0x20000&&index==3);
    CHECK(calls==std::vector<int>({1,2}));
    calls.clear();live=false;index=-1;
    CHECK(firstInstance(api,0x10000,2,&index,native)==0&&index==-1);
    CHECK(calls==std::vector<int>({1}));
    calls.clear();live=true;
    CHECK(firstInstance(api,0x10000,1,&index,native)==0&&calls==std::vector<int>({1}));
    api.alive={};calls.clear();CHECK(firstInstance(api,0x10000,2,&index,native)==0&&calls.empty());
    return failures?1:0;
}
