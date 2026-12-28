// The joiner's question dialog (joinerask.h), game-free: the words, the safe answer last, each button to its answer, "later" and timeout.
#include "joinerask.h"
#include <cstdio>
#include "../common/test_support.h"
using namespace mod::joinerask;
namespace sd=mod::storydialog;
static void words(){
    mod::caseledger::Core::Question q;q.active=true;q.have=50;q.order=34;q.merge=12;q.deadline=130000;q.id=1;
    CHECK(title(q,10000)=="You joined with a copy of another player's cargo (34 items). Keep it, or put it aside? What is put aside is kept safe. (120 s)");
    CHECK(title(q,129500)=="You joined with a copy of another player's cargo (34 items). Keep it, or put it aside? What is put aside is kept safe. (1 s)");
    auto r=rows(q);CHECK(r.size()==3&&r[0]=="Put it aside (34)"&&r[1]=="Only what they carry (12)"&&r[2]=="Keep it");
    q.merge=0;q.order=1;CHECK(rows(q)==std::vector<std::string>({"Put it aside (1)","Keep it"})&&title(q,0).find("(1 item)")!=std::string::npos);
}
static void flow(){
    mod::caseledger::Core::Question q;q.active=true;q.have=3;q.order=2;q.merge=1;q.deadline=130000;q.id=7;
    Asker a;CHECK(a.wants(mod::caseledger::Core::Question{},0).empty());
    auto w=a.wants(q,10000);CHECK(w.size()==1&&w[0].id=="joiner:ask:7"&&w[0].deadline==130000&&w[0].rows.size()==3&&w[0].rows.back()=="Keep it");
    auto result=[&](sd::Outcome o,int row){sd::Result r;r.id="joiner:ask:7";r.outcome=o;r.row=row;return r;};
    CHECK(a.answered(result(sd::Outcome::Row,0),11000)=="order"&&a.answered(result(sd::Outcome::Row,1),11000)=="merge"&&a.answered(result(sd::Outcome::Row,2),11000)=="host");
    CHECK(a.answered(result(sd::Outcome::Timeout,-1),11000)=="timeout");
    // Answered: the card does not come back while the server's word is under way.
    CHECK(a.wants(q,11001).empty()&&a.wants(q,11000+LaterMs).size()==1);
    sd::Result other;other.id="early:ask:1:2:3";other.outcome=sd::Outcome::Row;other.row=0;CHECK(a.answered(other,0).empty()&&!Asker::ours(other.id));
    // Put off: not asked again for a while, then asked again; another question is asked at once.
    CHECK(a.answered(result(sd::Outcome::Later,-1),20000).empty()&&a.wants(q,21000).empty()&&a.wants(q,20000+LaterMs-1).empty()&&a.wants(q,20000+LaterMs).size()==1);
    q.id=8;CHECK(a.wants(q,21000).size()==1);
    // Nothing the others carry is among it: two buttons, and the second one keeps.
    q.merge=0;q.id=9;auto two=a.wants(q,22000);CHECK(two.size()==1&&two[0].rows.size()==2);
    auto said=[&](int row){sd::Result r;r.id="joiner:ask:9";r.outcome=sd::Outcome::Row;r.row=row;return a.answered(r,23000);};
    CHECK(said(0)=="order"&&said(1)=="host"&&said(2).empty()&&said(-1).empty());
}
int main(){words();flow();if(failures){std::fprintf(stderr,"%u joinerask oracle failures\n",failures);return 1;}std::puts("joinerask tests passed");return 0;}
