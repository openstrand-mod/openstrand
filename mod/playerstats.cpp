#include "playerstats.h"
#include "serverinfo.h"
#include "../world/json.h"
namespace mod::playerstats {
namespace {
std::u16string clean(const std::string& s,size_t limit){auto w=serverinfo::wide(s);if(w.size()>limit){w.resize(limit);if(!w.empty()&&w.back()>=0xd800&&w.back()<=0xdbff)w.pop_back();}return w;}
std::u16string number(int64_t n){auto s=std::to_string(n);return {s.begin(),s.end()};}
bool ends(const std::string& s,const char* tail){const std::string t(tail);return s.size()>=t.size()&&s.compare(s.size()-t.size(),t.size(),t)==0;}
struct Board {std::u16string label;std::string stat;std::vector<std::pair<std::u16string,int64_t>> leaders;bool mine=false;int64_t me=0,rank=0;};
}
std::u16string value(const std::string& stat,int64_t n){
    if(n<0)n=0;
#ifndef MUTANT_PLAYERSTATS_UNITS
    if(ends(stat,"_cm")){
        if(n<100000)return number(n/100)+u" m";
        const int64_t tenths=(n+5000)/10000;return number(tenths/10)+u"."+number(tenths%10)+u" km";}
    if(ends(stat,"_ms")){
        const int64_t minutes=n/60000;if(minutes<60)return number(minutes)+u" min";
        const int64_t m=minutes%60;return number(minutes/60)+u" h "+(m<10?u"0":u"")+number(m)+u" min";}
#else
    (void)ends;(void)stat;
#endif
    return number(n);
}
std::vector<std::u16string> pages(const std::string& body){
    std::vector<std::u16string> out;
    try{
        if(body.size()>MaxBody)return out;
        const auto doc=json::parse(body);if(doc.get("format").integer()!=1||!doc.get("boards").isArray())return out;
        const bool others=doc.get("others").boolean();
        std::vector<Board> boards;
        for(auto& b:doc.get("boards").items()){
#ifndef MUTANT_PLAYERSTATS_BOUND
            if(boards.size()>=MaxBoards)break;
#endif
            Board board;board.label=clean(b.get("label").string(),LabelChars);board.stat=b.get("stat").string();if(board.label.empty())continue;
            if(others)for(auto& row:b.get("leaders").items()){
                if(board.leaders.size()>=MaxLeaders)break;
                if(!row.get("value").isInt()||row.get("value").integer()<0)continue;
                auto name=clean(row.get("name").string(),NameChars);if(name.empty())name=u"Porter";
                if(row.get("own").boolean())name+=u" (you)";
                board.leaders.emplace_back(name,row.get("value").integer());
            }
            const auto& me=b.get("me");
#ifndef MUTANT_PLAYERSTATS_OWN
            if(me.get("value").isInt()&&me.get("value").integer()>=0){board.mine=true;board.me=me.get("value").integer();board.rank=me.get("rank").integer();}
#else
            (void)me;
#endif
            boards.push_back(std::move(board));
        }
        if(!others){
            // Only his own: his totals, a few to a page; nothing about anybody else.
            std::vector<std::u16string> lines;
            for(auto& b:boards)if(b.mine)lines.push_back(b.label+u": "+value(b.stat,b.me));
            const size_t count=(lines.size()+OwnPerPage-1)/OwnPerPage;
            for(size_t k=0;k<count;++k){
                std::u16string page=u"Your statistics "+number(int64_t(k+1))+u" of "+number(int64_t(count))+u"\nOther players' statistics are private here.";
                for(size_t i=k*OwnPerPage;i<lines.size()&&i<(k+1)*OwnPerPage;++i)page+=u"\n"+lines[i];
                out.push_back(std::move(page));
            }
            if(out.empty()&&!boards.empty())out.push_back(u"Your statistics\nOther players' statistics are private here.\nNothing counted for you yet.");
            return out;
        }
        std::vector<const Board*> shown;
        for(auto& b:boards){
            bool any=b.mine&&b.me>0;for(auto& l:b.leaders)if(l.second>0)any=true;
#ifndef MUTANT_PLAYERSTATS_EMPTY
            if(!any)continue;   // a statistic nobody has counted yet takes no page
#endif
            shown.push_back(&b);
        }
        for(size_t k=0;k<shown.size();++k){
            auto& b=*shown[k];
            std::u16string page=u"Players "+number(int64_t(k+1))+u" of "+number(int64_t(shown.size()))+u"\n"+b.label;
            int64_t place=0;
            for(auto& l:b.leaders)page+=u"\n"+number(++place)+u". "+l.first+u": "+value(b.stat,l.second);
            if(b.mine){page+=u"\nYou: "+value(b.stat,b.me);if(b.rank>0)page+=u" (rank "+number(b.rank)+u")";}
            out.push_back(std::move(page));
        }
        if(out.empty()&&!boards.empty())out.push_back(u"Players\nNothing counted on this server yet.");
    }catch(const std::exception&){out.clear();}
    return out;
}
std::string withLeaderboard(const std::string& policy,const std::string& stats){
    if(stats.size()>MaxBody)return policy;
    try{auto doc=json::parse(policy);if(!doc.isObject())return policy;doc.set("leaderboard",json::parse(stats));return doc.dump();}
    catch(const std::exception&){return policy;}
}
}
