#include "jobboard.h"
#include <algorithm>
namespace mod::jobboard {
const char* sourceName(Source s){return s==Source::Community?"community":"story";}
const char* filterName(Filter f){return f==Filter::All?"all modes":f==Filter::Convoy?"convoy":"race";}
namespace {
std::string modes(const Row& r){return r.convoy&&r.race?"convoy, race":r.convoy?"convoy":"race";}
std::string plural(int64_t n,const char* one){return std::to_string(n)+" "+one+(n==1?"":"s");}
}
Row rowOf(const jobclient::Listed& l){
    Row r;r.source=Source::Community;r.id=l.id;r.name=l.name;r.digest=l.digest;r.tier=l.tier;r.version=l.version;r.runs=l.runs;r.likes=l.likes;
    r.convoy=r.race=l.modes.empty();
    for(auto& m:l.modes){if(m=="coop")r.convoy=true;if(m=="race")r.race=true;}
    if(!jobclient::serverId(l.id))r.why="not a server job id";
    return r;
}
Row rowOf(const jobs::StoryEntry& e){
    Row r;r.source=Source::Story;r.id=e.id;r.name=e.name;r.tier=jobs::tierName(e.tier());
    if(!e.verified)r.why="not verified: "+e.why;
    return r;
}
std::vector<Choice> choices(const Row& r){
    std::vector<Choice> c;
#ifndef MUTANT_JOBBOARD_UNUSABLE_LOADS
    if(!r.why.empty()){c.push_back({"Not available: "+r.why,""});return c;}
#endif
    const std::string load=r.source==Source::Community?"fetch "+r.id:"story "+r.id;
    if(r.convoy)c.push_back({"Load as a convoy",load+" coop"});
    if(r.race)c.push_back({"Load as a race",load+" race"});
    c.push_back({"Start the loaded job (the countdown)","go"});
    if(r.source==Source::Community){
        c.push_back({"Show its board",r.digest.empty()?std::string():"board "+r.id+" "+r.digest});
        c.push_back({"Like it","like "+r.id});}
    return c;
}
Board::Board(std::function<bool(const std::string&)> post):post_(std::move(post)){}
void Board::open(bool server){
    shown_=true;server_=server;level_=0;
    if(server)send("list","the community list asked");
}
void Board::community(const std::vector<jobclient::Listed>& l){
    community_.clear();for(auto& x:l)community_.push_back(rowOf(x));listed_=true;
    if(source_==Source::Community)row_=std::min(row_,community_.empty()?size_t(0):community_.size()-1);
}
void Board::story(const std::vector<jobs::StoryEntry>& c){
    story_.clear();for(auto& e:c)if(!e.family)story_.push_back(rowOf(e));
}
void Board::scores(const std::string& id,const std::vector<std::string>& lines){scoresFor_=id;scores_=lines;}
void Board::note(const std::string& line){log_.push_back(line);while(log_.size()>LogKept)log_.pop_front();}
void Board::send(const std::string& line,const std::string& what){
    if(line.empty()){++refused_;note("refused: "+what);return;}
    if(post_&&post_(line)){++posts_;note(what);}else{++refused_;note("refused (the command queue is full): "+what);}
}
std::vector<Row> Board::visible() const {
    std::vector<Row> v;
    for(auto& r:source_==Source::Community?community_:story_)
        if(filter_==Filter::All||(filter_==Filter::Convoy&&r.convoy)||(filter_==Filter::Race&&r.race))v.push_back(r);
    return v;
}
std::optional<Row> Board::selected() const {auto v=visible();if(v.empty())return std::nullopt;return v[std::min(row_,v.size()-1)];}
void Board::key(Key k){
    if(!shown_)return;
    const auto v=visible();
    if(level_==0){
        switch(k){
        case Key::Up:if(row_)--row_;break;
        case Key::Down:if(row_+1<v.size())++row_;break;
        case Key::Left:case Key::Right:source_=source_==Source::Community?Source::Story:Source::Community;row_=0;break;
        case Key::PageUp:filter_=Filter((unsigned(filter_)+2)%3);row_=0;break;
        case Key::PageDown:filter_=Filter((unsigned(filter_)+1)%3);row_=0;break;
        case Key::Enter:if(!v.empty()){level_=1;choice_=0;}break;
        case Key::Back:close();break;}
        return;}
    const auto r=selected();if(!r){level_=0;return;}
    const auto c=choices(*r);
    switch(k){
    case Key::Up:if(choice_)--choice_;break;
    case Key::Down:if(choice_+1<c.size())++choice_;break;
    case Key::Enter:if(choice_<c.size())send(c[choice_].line,c[choice_].name+(c[choice_].line.empty()?std::string():": "+r->name));break;
    case Key::Back:level_=0;break;
    default:break;}
}
std::string Board::title() const {
    return std::string("Job board: ")+(source_==Source::Community?"Community":"Story")+" jobs ("+filterName(filter_)+")";
}
std::string Board::body() const {
    std::string b;const auto v=visible();
    if(level_==0){
        if(source_==Source::Community&&!server_)b+="Community jobs need the server (job_token and online_server).\n";
        else if(source_==Source::Community&&!listed_)b+="Asking the server for its jobs...\n";
        else if(v.empty())b+="No jobs in this list.\n";
        const size_t first=row_>=RowsShown?row_-RowsShown+1:0;
        for(size_t i=first;i<v.size()&&i<first+RowsShown;++i){
            const Row& r=v[i];b+=(i==row_?"> ":"  ")+r.name+" ("+modes(r)+")";
            if(!r.why.empty())b+=" - not available";
            else if(r.source==Source::Community)b+=" - "+r.tier+", "+plural(r.runs,"run")+", "+plural(r.likes,"like");
            else b+=" - "+r.tier;
            b+="\n";}
        b+="Left/Right: community or story. PgUp/PgDn: mode. Enter: actions. Esc: close.\n";
    }else if(const auto r=selected()){
        b+=r->name+"\n";
        const auto c=choices(*r);
        for(size_t i=0;i<c.size();++i)b+=(i==choice_?"> ":"  ")+c[i].name+"\n";
        if(scoresFor_==r->id){b+="Board:\n";for(size_t i=0;i<scores_.size()&&i<ScoresShown;++i)b+="  "+scores_[i]+"\n";if(scores_.empty())b+="  nobody yet\n";}
    }
    const size_t from=log_.size()>LogShown?log_.size()-LogShown:0;
    for(size_t i=from;i<log_.size();++i)b+="- "+log_[i]+"\n";
    if(!b.empty()&&b.back()=='\n')b.pop_back();
    return b;
}
}
