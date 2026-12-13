// A delete of a duplicate case must not cancel the order (orderstrip.h): what counts as a break, the check 3 s later, and the order
// whose cases are left alone afterwards.
#include "orderstrip.h"
#include "../common/test_support.h"
using namespace mod::orderstrip;
static Seen at(uint16_t state,uint8_t result=2){return {true,state,result};}
int main(){
    const Seen running_=at(Progress),gone=Seen{};
    // the rule
    CHECK(running(running_)&&!running(at(1))&&!running(gone));
    CHECK(broke(running_,at(1,1)));                          // back to available: the delete took the order out of progress
    CHECK(broke(running_,at(64,1)));                         // not available
    CHECK(!broke(running_,running_));                        // still running
    CHECK(!broke(running_,at(Success,Completed))&&!broke(running_,at(Failed,2))&&!broke(running_,at(1,Completed)));   // a player finished or failed it
    CHECK(!broke(at(1,1),at(1,1))&&!broke(at(Success,Completed),at(1,1))&&!broke(gone,at(1,1)));                    // it was not running before
    CHECK(!broke(running_,gone));                            // not in the table now: a load, nothing to say
    // the guard: the state before, the check 3 s later
    {Guard g;double t=1000;g.deleted(130,running_,t);CHECK(g.pending()==1&&!g.blocked(130));
     auto read=[&](uint64_t){return at(1,1);};
     CHECK(g.check(t+CheckMs-1,read).empty());                // not yet
     auto r=g.check(t+CheckMs,read);CHECK(r.size()==1&&r[0].mission==130&&r[0].broke&&g.blocked(130)&&g.broken()==1&&g.pending()==0);
     CHECK(r[0].line.find("order 130 BROKE")==0&&r[0].line.find("state 4 result 2 -> state 1 result 1")!=std::string::npos&&r[0].line.find("no more of its cases")!=std::string::npos);
     CHECK(!g.blocked(131));                                  // only that order
     g.newWorld();CHECK(!g.blocked(130)&&g.pending()==0);}   // a new world forgets it
    // fine: the order still runs, or a player finished it
    {Guard g;g.deleted(130,running_,0);auto r=g.check(CheckMs,[&](uint64_t){return running_;});CHECK(r.size()==1&&!r[0].broke&&!g.blocked(130)&&g.checked()==1&&g.broken()==0);
     g.deleted(131,running_,0);r=g.check(CheckMs,[&](uint64_t){return at(Success,Completed);});CHECK(r.size()==1&&!r[0].broke&&r[0].line.find("finished or failed")!=std::string::npos);}
    // many deletes of one order inside one check: one check, from the first look
    {Guard g;g.deleted(130,running_,0);g.deleted(130,at(1,1),1000);CHECK(g.pending()==1);
     auto r=g.check(CheckMs,[&](uint64_t){return at(1,1);});CHECK(r.size()==1&&r[0].broke);}
    // two orders are checked on their own
    {Guard g;g.deleted(1,running_,0);g.deleted(2,running_,500);auto r=g.check(CheckMs,[&](uint64_t m){return m==1?at(1,1):running_;});
     CHECK(r.size()==1&&r[0].mission==1&&g.pending()==1&&g.blocked(1)&&!g.blocked(2));
     r=g.check(CheckMs+500,[&](uint64_t){return running_;});CHECK(r.size()==1&&r[0].mission==2&&!r[0].broke);}
    // a delete of a record that is no order's cargo (mission 0) is not watched
    {Guard g;g.deleted(0,running_,0);CHECK(g.pending()==0);}
    return failures?1:0;
}
