#include "tongue.h"
#include <algorithm>
#include <atomic>
#include <cstring>
#include <unordered_map>
namespace common::tongue {
namespace {
struct Built { const char* code;const char* tsv; };
#if !defined(TONGUE_NO_TABLES)&&__has_include("build/tongue_tables.inc")
#include "build/tongue_tables.inc"       // tools/lang.py embed, a prerequisite of the programs that speak
#else
constexpr Built Tables[]={{"",""}};      // the tests bring their own
#endif
constexpr int Deepest=4;
// The launcher's compiler has no std::mutex (win32 threads); these are held for a look or a line, never long.
struct Lock { std::atomic_flag f=ATOMIC_FLAG_INIT;void lock(){while(f.test_and_set(std::memory_order_acquire)){}}void unlock(){f.clear(std::memory_order_release);} };
struct Held { Lock& l;explicit Held(Lock& x):l(x){l.lock();}~Held(){l.unlock();}Held(const Held&)=delete;Held& operator=(const Held&)=delete; };
constexpr size_t CacheMost=20000;
bool numberLike(const std::string& s){   // 3, 15,165, 2.4, 0:15.2, 250 %
    if(s.empty()||s.size()>16)return false;
    bool digit=false;for(char c:s){if(c>='0'&&c<='9')digit=true;else if(!std::strchr(".,:%+- /",c))return false;}
    return digit&&s.front()!=' '&&s.back()!=' ';}
std::string low(std::string s){for(auto& c:s)if(c>='A'&&c<='Z')c=char(c+32);return s;}
}
struct Table::Hidden {
    std::unordered_map<std::string,std::string> exact;std::vector<Pattern> patterns;
    Lock lock;std::unordered_map<std::string,std::string> said;std::set<std::string> missed;
};
std::vector<Table::Part> Table::parts(const std::string& s,bool& good){
    std::vector<Part> v;std::string text;
    for(size_t i=0;i<s.size();){
        if(s[i]=='{'){
            size_t j=i+1;const bool number=j<s.size()&&s[j]=='#',name=j<s.size()&&s[j]=='*';j+=number||name;
            if(j+1<s.size()&&s[j]>='1'&&s[j]<='9'&&s[j+1]=='}'){v.push_back({text,s[j]-'0',number,name});text.clear();i=j+2;continue;}
            good=false;}
        text+=s[i++];}
    if(!text.empty()||v.empty())v.push_back({text});
    return v;}
Table::Table(const std::string& tsv,std::string* why):h_(std::make_shared<Hidden>()){
    size_t line=0;if(why)why->clear();
    for(size_t at=0;at<tsv.size();){
        size_t end=tsv.find('\n',at);if(end==std::string::npos)end=tsv.size();
        std::string l=tsv.substr(at,end-at);at=end+1;++line;
        if(!l.empty()&&l.back()=='\r')l.pop_back();
        if(l.empty()||l[0]=='#')continue;
        const auto tab=l.find('\t');auto bad=[&](const char* what){if(why&&why->empty())*why="line "+std::to_string(line)+": "+what;};
        if(tab==std::string::npos||!tab){bad("no tab");continue;}
        const std::string from=l.substr(0,tab),to=l.substr(tab+1);
        if(from[0]=='@'){if(from=="@name")own_=to;else if(from=="@join")join_=to;else if(from=="@comma")comma_=to;else if(from=="@stop")stop_=to;else bad("unknown setting");continue;}
        if(to.empty())continue;                                      // not translated yet
        if(from.find('{')==std::string::npos){h_->exact[from]=to;++lines_;continue;}
        Pattern p;bool good=true;p.from=parts(from,good);p.to=parts(to,good);
        std::set<int> a,b;for(auto& x:p.from){if(x.hole&&!a.insert(x.hole).second)good=false;if(x.name)p.names[size_t(x.hole)]=true;p.weight+=x.text.size();}for(auto& x:p.to)if(x.hole)b.insert(x.hole);
        for(size_t i=0;i+1<p.from.size();++i)if(p.from[i].hole&&p.from[i+1].text.empty()&&p.from[i+1].hole)good=false;   // two holes side by side: nobody knows where one ends
        if(!good||!std::includes(a.begin(),a.end(),b.begin(),b.end())||!p.weight){bad("the places in braces do not fit");continue;}
        p.loose=p.from.size()==1&&p.from[0].hole&&!p.from[0].number&&p.from[0].text.find(' ')+1==p.from[0].text.size()&&p.from[0].text!="Leave "&&p.from[0].text!="By ";   // these two stand around a name on a card of our own
        {size_t letters=0,words=0;for(auto& x:p.from){for(char c:x.text)letters+=(c>='a'&&c<='z')||(c>='A'&&c<='Z');words+=x.hole&&!x.number;}p.weak=words>1&&letters<4;}
        h_->patterns.push_back(std::move(p));++lines_;}
    std::stable_sort(h_->patterns.begin(),h_->patterns.end(),[](const Pattern& x,const Pattern& y){return x.weight>y.weight;});   // the one that says most
}
namespace {
// With a large first letter: Latin, Latin with a mark, Cyrillic; other scripts have none.
std::string raised(std::string s){
    if(s.empty())return s;
    const auto a=uint8_t(s[0]),b=s.size()>1?uint8_t(s[1]):uint8_t(0);
    if(a>='a'&&a<='z')s[0]=char(a-32);
    else if(a==0xc3&&b>=0xa0&&b<=0xbe&&b!=0xb7)s[1]=char(b-32);
    else if(a==0xd0&&b>=0xb0&&b<=0xbf)s[1]=char(b-32);
    else if(a==0xd1&&b>=0x80&&b<=0x8f){s[0]=char(0xd0);s[1]=char(b+32);}
    return s;}
// Where a sentence ends: at ". ", but not inside "No. 25", which the game's saves are named with.
size_t sentenceEnd(const std::string& s,size_t from){
    for(size_t i=s.find(". ",from);i!=std::string::npos;i=s.find(". ",i+2))
        if(!(i>=2&&s.compare(i-2,2,"No")==0&&i+2<s.size()&&s[i+2]>='0'&&s[i+2]<='9'))return i;
    return std::string::npos;}
}
bool Table::find(const std::string& s,std::string& out,int depth,Said as,bool whole) const {
    if(auto i=h_->exact.find(s);i!=h_->exact.end()){out=i->second;return true;}
    if(depth>=Deepest)return false;
    for(auto& p:h_->patterns){
        if(p.loose&&as==Said::Name)continue;
        std::string held[10];size_t at=0;bool fits=true;
        for(size_t i=0;i<p.from.size()&&fits;++i){
            const auto& x=p.from[i];
            if(s.compare(at,x.text.size(),x.text)!=0){fits=false;break;}
            at+=x.text.size();
            if(!x.hole){fits=at==s.size();break;}
            // Up to where the next text begins; the last hole has the rest.
            const std::string next=i+1<p.from.size()?p.from[i+1].text:std::string();size_t end=std::string::npos;
            if(next.empty())end=s.size();
            else for(size_t e=s.find(next,at+1);e!=std::string::npos;e=s.find(next,e+1)){
                const bool last=i+2==p.from.size()&&!p.from[i+1].hole;       // nothing after it: it has to be the end of the line
                if(last&&e+next.size()!=s.size())continue;
                if(x.number&&!numberLike(s.substr(at,e-at)))continue;
                end=e;break;}
            if(end==std::string::npos||end<=at){fits=false;break;}
            held[x.hole]=s.substr(at,end-at);at=end;
            // A place holds no end of a sentence and the beginning of the next, but for "What it is: all the rest" and "[New] all the rest".
            if(sentenceEnd(held[x.hole],0)!=std::string::npos&&!(i+1==p.from.size()&&x.text.size()>1&&(x.text.compare(x.text.size()-2,2,": ")==0||x.text.compare(x.text.size()-2,2,"] ")==0)))fits=false;
            if(x.number&&!numberLike(held[x.hole]))fits=false;
            if(i+1==p.from.size()&&at!=s.size())fits=false;}
        // One word and then a whole sentence is not that word's line ("Place one thing, hold Ctrl and click where ...").
        if(fits&&p.loose){const auto& h=held[p.from[0].hole];std::string v;if(h.size()>40&&!find(h,v,depth+1,Said::Name))fits=false;}
        // Where hardly a word holds two places together, both are to be known: any sentence has an "and".
        if(fits&&p.weak)for(auto& x:p.from)if(x.hole&&!x.number&&fits){std::string v;fits=numberLike(held[x.hole])||find(held[x.hole],v,depth+1,Said::Name);}
        if(!fits)continue;
        // The full stop of the sentence is not part of what stands in its last place: "Playing: {1}" had a "no save yet." that nothing knows.
        if(p.from.back().hole&&s.size()>2&&s.back()=='.'&&s[s.size()-2]!='.'){std::string v;if(find(s.substr(0,s.size()-1),v,depth+1,as,whole)){out=v+stop_;return true;}}
        out.clear();
        for(auto& x:p.to){out+=x.text;if(x.hole){std::string v;out+=p.names[size_t(x.hole)]||numberLike(held[x.hole])||!find(held[x.hole],v,depth+1,Said::Name)?held[x.hole]:v;}}
        return true;}
    if((!whole&&split(s,out,depth,as,true))||split(s,out,depth,as,false))return true;
    // "Trampled by the giant" at the beginning of a line, where the table has it as a part of one.
    if(as==Said::Name||s.size()<4||s[0]<'A'||s[0]>'Z'||s[1]<'a'||s[1]>'z')return false;
    std::string low=s,v;low[0]=char(low[0]+32);if(!find(low,v,depth+1,as,whole)||v==low)return false;
    out=raised(v);return true;}
// "Two sentences. Or parts, with commas": each on its own, when all of them are known.
bool Table::split(const std::string& s,std::string& out,int depth,Said as,bool sentences) const {
    if(depth>=Deepest)return false;
    std::vector<std::string> v;size_t at=0;for(size_t i;(i=sentences?sentenceEnd(s,at):s.find(", ",at))!=std::string::npos;at=i+2)v.push_back(s.substr(at,i-at));
    if(v.empty())return false;
    v.push_back(s.substr(at));std::string all;
    if(!sentences){
        for(size_t i=0;i<v.size();++i){std::string t;if(numberLike(v[i]))t=v[i];else if(!find(v[i],t,depth+1,as))return false;all+=(i?comma_:"")+t;}
        out=all;return true;}
    // The longest run of sentences the table has as one line, then on from there; it may have the last one with its full stop or without.
    for(size_t i=0;i<v.size();){
        bool found=false;
        for(size_t n=v.size()-i;n>0&&!found;--n){
            if(n==v.size())continue;                                 // the whole line was tried already
            std::string part;for(size_t k=0;k<n;++k)part+=(k?". ":"")+v[i+k];
            const bool end=i+n==v.size();if(!end)part+='.';
            std::string t;
            if(find(part,t,depth+1,as,true)){}
            else if(part.size()>1&&part.back()=='.'&&find(part.substr(0,part.size()-1),t,depth+1,as,true))t+=stop_;
            else if(part.back()!='.'&&find(part+'.',t,depth+1,as,true)){if(t.size()>=stop_.size()&&t.compare(t.size()-stop_.size(),stop_.size(),stop_)==0)t.resize(t.size()-stop_.size());}
            else continue;
            all+=(i?join_:"")+t;i+=n;found=true;}
        if(!found)return false;}
    out=all;return true;}
std::string Table::say(const std::string& s,Said as) const {
    if(s.size()<2||s.size()>2000)return s;
    Held g(h_->lock);
    const std::string key=as==Said::Name?"\n"+s:s;
    if(auto i=h_->said.find(key);i!=h_->said.end())return i->second;
    if(h_->said.size()>CacheMost)h_->said.clear();
    std::string out;
    const bool letters=std::any_of(s.begin(),s.end(),[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');});
    if(!letters||!find(s,out,0,as)){if(letters&&h_->missed.size()<CacheMost)h_->missed.insert(s);out=s;}
    h_->said[key]=out;return out;}
// ---- The one in use
namespace {
struct Use { std::string code="en";std::shared_ptr<const Table> table,own; };
Lock swap_;Use now_;std::atomic<bool> foreign_{false};std::atomic<Finish> finish_{nullptr};
Use look(){Held g(swap_);return now_;}
}
const std::vector<Language>& languages(){
    static const std::vector<Language> all=[]{std::vector<Language> v{{"en","English"}};for(auto& t:Tables)if(*t.code)v.push_back({t.code,Table(t.tsv).own()});return v;}();
    return all;}
std::string ofGame(unsigned v){
    static const char* const Codes[]={"","en","fr","es","de","it","nl","pt-BR","zh-Hant","ko","ru","pl","da","fi","no","sv","ja","es","pt-BR","tr","ar","zh-Hans","en","el","cs","hu"};
    if(!v||v>=sizeof Codes/sizeof*Codes)return "";
    for(auto& x:languages())if(x.code==Codes[v])return x.code;
    return "en";}
std::string closest(const std::string& locale){
    const std::string l=low(locale);auto has=[](const char* c){for(auto& x:languages())if(x.code==c)return true;return false;};
    if(l.rfind("zh",0)==0){const bool old=l.find("hant")!=std::string::npos||l.find("tw")!=std::string::npos||l.find("hk")!=std::string::npos||l.find("mo")!=std::string::npos;
        if(old&&has("zh-Hant"))return "zh-Hant";
        return has("zh-Hans")?"zh-Hans":"en";}
    const std::string* best=nullptr;for(auto& x:languages()){const auto c=low(x.code);if(c==l)return x.code;if(l.substr(0,l.find('-'))==c.substr(0,c.find('-'))&&!best)best=&x.code;}
    return best?*best:"en";}
bool use(const std::string& code,const std::string& more){
    Use u;
    if(!code.empty()&&code!="en"){const Built* found=nullptr;for(auto& t:Tables)if(*t.code&&code==t.code)found=&t;if(!found&&more.empty())return false;u.code=code;if(found)u.table=std::make_shared<Table>(found->tsv);}
    if(!more.empty())u.own=std::make_shared<Table>(more);
    Held g(swap_);now_=u;foreign_=u.table||u.own;return true;}
std::string code(){return look().code;}
void finish(Finish f){finish_.store(f,std::memory_order_release);}
bool finishes(){return finish_.load(std::memory_order_relaxed)!=nullptr;}
bool foreign(){return foreign_.load(std::memory_order_relaxed)||finish_.load(std::memory_order_relaxed);}
namespace {
std::string inTables(const std::string& s,Said as){
    if(!foreign_.load(std::memory_order_relaxed))return s;
    const auto u=look();
    if(u.own){auto t=u.own->say(s,as);if(t!=s)return t;}
    if(u.table){auto t=u.table->say(s,as);if(t!=s)return t;}
    return s;}
}
std::string say(const std::string& s,Said as){
    auto t=inTables(s,as);const auto f=finish_.load(std::memory_order_acquire);
    return f?f(s,std::move(t)):t;}
std::string sayCells(const std::string& s,Said as){
    auto t=inTables(s,as);
    if(t==s&&s.find("  ")!=std::string::npos){t.clear();
        for(size_t i=0;i<s.size();){size_t w=i;while(w<s.size()&&s[w]==' ')++w;const size_t end=std::min(s.find("  ",w),s.size());t+=s.substr(i,w-i)+inTables(s.substr(w,end-w),as);i=end;}}
    const auto f=finish_.load(std::memory_order_acquire);
#ifndef MUTANT_TONGUE_CELLS_UNFINISHED
    return f?f(s,std::move(t)):t;
#else
    (void)f;return t;
#endif
}
std::set<std::string> misses(){
    const auto u=look();std::set<std::string> v;if(u.table){Held g(u.table->hidden().lock);v=u.table->hidden().missed;}return v;}
unsigned scripts(const std::string& s){
    unsigned v=0;
    for(size_t i=0;i+2<s.size();++i){
        const auto c=static_cast<unsigned char>(s[i]);
        if(c==0xf0&&static_cast<unsigned char>(s[i+1])>=0xa0){v|=Han;i+=3;continue;}                    // rare Chinese, beyond the usual planes
        if(c<0xe0||c>0xef)continue;
        const unsigned u=(c&15u)<<12|(static_cast<unsigned char>(s[i+1])&63u)<<6|(static_cast<unsigned char>(s[i+2])&63u);i+=2;
        if(u>=0x3040&&u<0x3100)v|=Kana;
        else if((u>=0x1100&&u<0x1200)||(u>=0x3130&&u<0x3190)||(u>=0xac00&&u<0xd7b0))v|=Hangul;
        else if((u>=0x2e80&&u<0xa4d0)||(u>=0xf900&&u<0xfb00)||(u>=0xff00&&u<0xfff0))v|=Han;}
    return v;}
unsigned scriptsOf(const std::string& code){return code.rfind("zh",0)==0?Han:code=="ja"?Han|Kana:code=="ko"?Hangul:0;}
}
