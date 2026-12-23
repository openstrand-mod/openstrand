// What a new version brought (whatsnew.h): told once, to who had an earlier one, and short enough to be read.
#include "whatsnew.h"
#include "../common/test_support.h"
#include <cstring>
#include <set>
using namespace launcher::whatsnew;
int main(){
    const std::string now=std::string(of())+".0",later=std::string(of())+".3";
    CHECK(series("v0.7.1")=="0.7"&&series("0.10.2")=="0.10"&&series("0.7")=="0.7"&&series("1.2-dev")=="1.2"&&series("").empty()&&series("dev").empty()&&series("7").empty()&&series(".7.1").empty());
    CHECK(due("",now,true)&&due("0.6.1",now,true)&&due("0.6.1",later,true));      // kept nothing yet, or an earlier one: told, by a later patch too
    CHECK(!due(now,now,true)&&!due(now,later,true)&&!due(later,now,true));        // once
    CHECK(!due("",now,false)&&!due("0.6.1","0.6.2",true)&&!due("","0.1.0-dev",true)&&!due("0.6.1","99.0.0",true));   // a new player, another version, a build of our own
    std::set<std::string> titles;CHECK(points().size()>=3&&points().size()<=7);
    for(auto& p:points())CHECK(p.icon&&titles.insert(p.title).second&&std::strlen(p.title)<=32&&std::strlen(p.text)<=170&&p.text[std::strlen(p.text)-1]=='.');
    if(failures)return 1;
    std::puts("what is new: ok");return 0;}
