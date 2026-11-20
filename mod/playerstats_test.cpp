#include "playerstats.h"
#include "serverinfo.h"
#include "../world/json.h"
#include <cstdio>
unsigned failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"player stats oracle line %d: %s\n",__LINE__,#__VA_ARGS__);++failures;}}while(0)
int main(){
    using json::Value;auto doc=Value::object();doc.set("format",1);doc.set("others",true);auto boards=Value::array();
    for(int i=0;i<20;++i){auto b=Value::object();b.set("label","Likes\nreceived");auto rows=Value::array();for(int j=0;j<8;++j){auto r=Value::object();r.set("name",std::string(100,'X')+"\n");r.set("value",j);rows.push(r);}b.set("leaders",rows);auto me=Value::object();me.set("value",12);me.set("rank",8);b.set("me",me);boards.push(b);}
    doc.set("boards",boards);auto p=mod::playerstats::pages(doc.dump());CHECK(p.size()==16);
    if(!p.empty()){CHECK(p[0].find(u"Players\nLikesreceived")!=std::u16string::npos);CHECK(p[0].find(u"You: 12 (rank 8)")!=std::u16string::npos);CHECK(p[0].find(u"6. ")==std::u16string::npos);CHECK(p[0].find(std::u16string(25,'X'))==std::u16string::npos);}
    doc.set("others",false);p=mod::playerstats::pages(doc.dump());CHECK(!p.empty()&&p[0].find(u"private here")!=std::u16string::npos&&p[0].find(u"You: 12")!=std::u16string::npos&&p[0].find(u"1. ")==std::u16string::npos);
    auto policy=Value::object();policy.set("format",1);policy.set("leaderboard",doc);auto v=mod::serverinfo::parse(policy.dump());mod::serverinfo::Facts f;f.server=true;CHECK(mod::serverinfo::pages(f,v).size()==17);
    for(auto bad:{"", "[]", "{\"format\":2}","garbage"})CHECK(mod::playerstats::pages(bad).empty());
    return failures?1:0;
}
