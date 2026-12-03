#include "pickuptarget.h"
#include <cstdio>
#include <cstring>
#include <vector>
using namespace mod::pickuptarget;
unsigned failures=0;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"pickuptarget oracle: %s\n",#x);++failures;}}while(0)
int main(){
    const uint64_t base=0x140000000,heap=0x20000000;std::vector<unsigned char> mem(0x100000);
    auto q=[&](uint64_t a,uint64_t v){std::memcpy(mem.data()+(a-heap),&v,8);};
    mod::discovery::Sampler s{[&](uint64_t a,void* o,size_t n){if(a<heap||a-heap+n>mem.size())return false;std::memcpy(o,mem.data()+(a-heap),n);return true;},base};
    const uint64_t E=heap+0x1000,C=heap+0x8000,P=heap+0x10000,H=heap+0x18000,manager=heap+0x20000;
    q(E+PorterController,C);q(C,base+ControllerVtable);q(C+ControllerState,P);q(P,base+StateVtable);q(P+StateHandler,H);q(H,base+HandlerVtable);
    std::string why;
    q(H+HandlerCandidate,manager+Records+RecordStride*37);
    auto t=read(s,base,E,manager,why);CHECK(t&&t->candidate==37&&t->committed==-1);                              // the chosen record's index
    q(H+HandlerCandidate,0);t=read(s,base,E,manager,why);CHECK(t&&t->candidate==-1);           // none chosen yet
    q(H+HandlerCandidate,manager+Records+RecordStride*37+8);t=read(s,base,E,manager,why);CHECK(t&&t->candidate==-1);   // inside a record
    q(H+HandlerCandidate,manager+Records+RecordStride*uint64_t(MaxRecords));t=read(s,base,E,manager,why);CHECK(t&&t->candidate==-1);   // past the table
    q(H+HandlerCandidate,manager);t=read(s,base,E,manager,why);CHECK(t&&t->candidate==-1);      // before the records
    q(H+HandlerCandidate,manager+Records);t=read(s,base,E,manager,why);CHECK(t&&t->candidate==0);
    q(H+HandlerCommitted,manager+Records+RecordStride*12);t=read(s,base,E,manager,why);CHECK(t&&t->candidate==0&&t->committed==12);   // a pick-up under way
    q(H+HandlerCommitted,0);
    q(H,base+0x1234);t=read(s,base,E,manager,why);CHECK(!t&&why.find("handler")!=std::string::npos);   // another object: unknown
    q(H,base+HandlerVtable);q(P,base+0x99);t=read(s,base,E,manager,why);CHECK(!t);
    q(P,base+StateVtable);CHECK(!read(s,base,0,manager,why)&&!read(s,base,E,0,why));
    if(failures){std::fprintf(stderr,"%u pickuptarget failures\n",failures);return 1;}
    std::puts("pickuptarget oracles passed");return 0;
}
