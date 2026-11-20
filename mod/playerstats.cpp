#include "playerstats.h"
#include "serverinfo.h"
#include "../world/json.h"
namespace mod::playerstats {
namespace {
std::u16string clean(const std::string& s,size_t limit){auto w=serverinfo::wide(s);if(w.size()>limit){w.resize(limit);if(!w.empty()&&w.back()>=0xd800&&w.back()<=0xdbff)w.pop_back();}return w;}
std::u16string number(int64_t n){auto s=std::to_string(n);return {s.begin(),s.end()};}
}
std::vector<std::u16string> pages(const std::string& body){
    std::vector<std::u16string> out;
    try{
        if(body.size()>65536)return out;
        const auto doc=json::parse(body);if(doc.get("format").integer()!=1||!doc.get("boards").isArray())return out;
        const bool others=doc.get("others").boolean();
        for(auto& board:doc.get("boards").items()){
#ifndef MUTANT_PLAYERSTATS_BOUND
            if(out.size()>=MaxBoards)break;
#endif
            auto label=clean(board.get("label").string(),48);if(label.empty())continue;
            std::u16string page=u"Players\n"+label;
            if(!others)page+=u"\nOther players' stats are private here.";
            size_t shown=0;
            if(others)for(auto& row:board.get("leaders").items()){
                if(shown>=MaxLeaders)break;
                if(!row.get("value").isInt()||row.get("value").integer()<0)continue;
                auto name=clean(row.get("name").string(),NameChars);if(name.empty())name=u"Porter";
                page+=u"\n"+number(int64_t(++shown))+u". "+name+u": "+number(row.get("value").integer());
                if(row.get("own").boolean())page+=u" (you)";
            }
            const auto& me=board.get("me");
#ifndef MUTANT_PLAYERSTATS_OWN
            if(me.get("value").isInt()&&me.get("value").integer()>=0){page+=u"\nYou: "+number(me.get("value").integer());
                if(others&&me.get("rank").integer()>0)page+=u" (rank "+number(me.get("rank").integer())+u")";}
#else
            (void)me;
#endif
            out.push_back(std::move(page));
        }
    }catch(const std::exception&){out.clear();}
    return out;
}
}
