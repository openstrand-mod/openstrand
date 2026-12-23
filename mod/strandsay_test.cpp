// What this player has built, said by the mod (strandsay.h), without a game: the way there and back through what the others' games read (livebuild.h), what is
// never said, one call at a time, and when a missing structure counts as gone. Each MUTANT_STRANDSAY_* build must fail.
#include "strandsay.h"
#include "livebuild.h"
#include "../common/json.h"
#include <cmath>
#include "../common/test_support.h"
using namespace mod;
static own_strand::Structure built(uint8_t type,const char* id,double x,double y,double z,std::array<double,3> degrees={0,0,0},std::optional<structures::KindData> kind={}){
    own_strand::Structure s;s.owner=own_strand::Player;s.creator=1;s.online=id;s.record.type=type;s.record.state=2;s.record.id=10001;
    s.record.at.position={x,y,z};s.record.at.rotation=livebuild::rotationOf(degrees[0],degrees[1],degrees[2]);s.record.kind=kind;return s;}
// The server's way of handing it on (world.cpp objectResponse).
static livebuild::Piece through(const std::string& text){
    auto o=json::parse(text),r=json::Value::object();r.set("id",o.get("id"));r.set("t",o.get("t"));r.set("st",o.get("st").string());r.set("exp",o.get("exp"));
    auto l=json::Value::array(),t=json::Value::array();for(auto k:{"px","py","pz"})l.push(o.get(k));for(auto k:{"rx","ry","rz"})t.push(o.get(k));r.set("l",l);r.set("r",t);
    for(auto k:{"ri","bi"})if(o.has(k))r.set(k,o.get(k));
    auto a=livebuild::parse("{\"format\":1,\"version\":\"v\",\"full\":true,\"objects\":["+r.dump()+"]}");
    CHECK(a.read&&a.pieces.size()==1);return a.pieces.empty()?livebuild::Piece{}:a.pieces[0];}
static void there(){
    for(auto turn:std::vector<std::array<double,3>>{{0,0,90},{10,-20,30},{-45,5,170}}){
        const auto s=built(25,"lAbCdEf123456",-1234.5678,2000.25,-31.4,turn);const auto p=through(strandsay::object(s));
        CHECK(p.id=="lAbCdEf123456"&&p.type==26);
        for(int i=0;i<3;++i)CHECK(std::fabs(p.at.position[size_t(i)]-s.record.at.position[size_t(i)])<1e-3);
        for(int i=0;i<9;++i)CHECK(std::fabs(p.at.rotation[size_t(i)]-s.record.at.rotation[size_t(i)])<1e-4);}
    // A climbing rope's line and a bridge's angle come through; without them they are not said (a rope with no line crashed a game).
    const float n=1/std::sqrt(3.0f);const auto rope=through(strandsay::object(built(28,"rAbCdEf123456",1,2,3,{0,0,0},structures::KindData{17.5f,n,-n,-n})));
    CHECK(rope.type==29&&rope.data&&std::fabs((*rope.data)[0]-17.5f)<1e-3&&std::fabs((*rope.data)[1]-n)<1e-4&&std::fabs((*rope.data)[2]+n)<1e-4&&std::fabs((*rope.data)[3]+n)<1e-4);
    CHECK(strandsay::object(built(28,"rAbCdEf123456",1,2,3)).empty());
    const auto bridge=through(strandsay::object(built(31,"bAbCdEf123456",1,2,3,{0,0,12},structures::KindData{0,0.21f,0,0})));CHECK(bridge.type==32&&bridge.data&&std::fabs((*bridge.data)[1]-0.21f)<1e-4);
    CHECK(through(strandsay::object(built(34,"bAbCdEf123456",1,2,3,{0,0,12},structures::KindData{0,-0.1f,0,0}))).type==35);
}
static void never(){
    CHECK(strandsay::object(built(25,"",1,2,3)).empty());                         // the service has not taken it yet
    for(auto id:{"lAbCdEf12345","cAbCdEf123456","lAbCdEf12345\"","lAbCdEf1234567"})CHECK(strandsay::object(built(25,id,1,2,3)).empty());
    auto theirs=built(26,"lAbCdEf123456",1,2,3);theirs.owner=own_strand::Net;CHECK(strandsay::object(theirs).empty());   // another player's is not mine to say
    CHECK(strandsay::object(built(25,"lAbCdEf123456",std::nan(""),2,3)).empty());
}
static void talk(){
    strandsay::Say say;const std::array<double,3> here{0,0,0};uint64_t now=1000;
    const auto a=built(25,"lAAAAAAAAAAAA",10,0,0),b=built(15,"cBBBBBBBBBBBB",5000,0,0);auto other=built(26,"lCCCCCCCCCCCC",3,0,0);other.owner=own_strand::Net;
    std::vector<own_strand::Structure> all{a,b,other};
    // First what the server knows of him, then what is new; one call at a time.
    auto body=say.look(all,here,true,now);CHECK(body&&json::parse(*body).get("list").boolean()&&json::parse(*body).get("objects").items().empty());
    CHECK(!say.look(all,here,true,now+strandsay::LookMs));
    CHECK(say.answered(200,R"({"format":1,"taken":[],"refused":[],"mine":[{"id":"cBBBBBBBBBBBB","l":[5000,0,0],"exp":1},{"id":"lOOOOOOOOOOOO","l":[200000,0,0],"exp":4}]})",now)&&say.said()==2);
    CHECK(!say.look(all,here,true,now+1));   // not before the next look
    now+=strandsay::LookMs;body=say.look(all,here,true,now);
    CHECK(body&&json::parse(*body).get("objects").items().size()==1&&json::parse(*body).get("objects").items()[0].get("id").string()=="lAAAAAAAAAAAA"&&!json::parse(*body).get("list").boolean(true));
    // No answer: the same again, after a wait that grows.
    CHECK(!say.answered(0,"",now)&&!say.look(all,here,true,now+strandsay::FailMs-1));
    now+=strandsay::FailMs;body=say.look(all,here,true,now);CHECK(body&&json::parse(*body).get("objects").items().size()==1);
    CHECK(say.answered(200,R"({"format":1,"taken":["lAAAAAAAAAAAA"],"refused":[],"mine":[]})",now)&&say.added==1&&say.said()==3);
    // The one from an earlier start that no longer stands, 20 m away: gone after three looks. The far one is missing too, and nobody can tell from here.
    std::vector<own_strand::Structure> less{a};std::string gone;
    for(int i=0;i<6&&gone.empty();++i){now+=strandsay::LookMs;if(auto g=say.look(less,here,true,now)){gone=*g;CHECK(i==0);}}
    CHECK(gone.find("lOOOOOOOOOOOO")!=std::string::npos&&gone.find("cBBBB")==std::string::npos&&gone.find("lAAAA")==std::string::npos);
    CHECK(say.answered(200,R"({"format":1,"taken":[],"refused":[],"mine":[]})",now)&&say.removed==1);
    // A load: nothing in the table and the porter's place not known, then back again: nothing is said to be gone.
    for(int i=0;i<5;++i){now+=strandsay::LookMs;CHECK(!say.look({},here,false,now));}
    for(int i=0;i<2;++i){now+=strandsay::LookMs;CHECK(!say.look({},here,true,now));}
    now+=strandsay::LookMs;CHECK(!say.look(less,here,true,now));
    // One the server does not take is said once, not every three seconds.
    less.push_back(built(25,"lRRRRRRRRRRRR",11,0,0));now+=strandsay::LookMs;CHECK(say.look(less,here,true,now));
    CHECK(say.answered(200,R"({"format":1,"taken":[],"refused":["lRRRRRRRRRRRR"],"mine":[]})",now)&&say.refused==1);
    now+=strandsay::LookMs;CHECK(!say.look(less,here,true,now));
    // More than a call holds: the rest with the next one.
    for(int i=0;i<60;++i){char id[14];std::snprintf(id,sizeof id,"lM%011d",i);less.push_back(built(25,id,20,i,0));}
    now+=strandsay::LookMs;body=say.look(less,here,true,now);CHECK(body&&json::parse(*body).get("objects").items().size()==strandsay::PerCall);
}
int main(){there();never();talk();if(failures)return 1;std::puts("PASS: what this player built, said by the mod");return 0;}
