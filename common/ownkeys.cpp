#include "ownkeys.h"
#include <cstring>
namespace common::ownkeys {
namespace {
struct Live {std::array<std::atomic<uint8_t>,256> key;std::atomic<bool> changed{false};Live(){for(unsigned i=0;i<256;++i)key[i].store(uint8_t(i),std::memory_order_relaxed);}};
Live& live(){static Live l;return l;}
bool latin(char32_t c){return (c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z')||(c>=0xc0&&c<0x250&&c!=0xd7&&c!=0xf7)||(c>=0x400&&c<0x530);}   // a letter or digit of a script that has words as Latin has
// What stands at i, and before i: every letter that counts is one byte or two (Latin with its accents, Cyrillic); anything longer is no letter here.
char32_t two(uint8_t a,uint8_t b){return a>=0xc3&&a<0xd5?char32_t(a&0x1f)<<6|(b&0x3f):0;}
char32_t at(const std::string& s,size_t i){const auto a=uint8_t(s[i]);return a<0x80?a:i+1<s.size()?two(a,uint8_t(s[i+1])):0;}
char32_t before(const std::string& s,size_t i){const auto b=uint8_t(s[i-1]);return b<0x80?b:i>1?two(uint8_t(s[i-2]),b):0;}
bool alone(const std::string& s,size_t i,size_t n){
    if(i){const auto c=before(s,i);if(latin(c)||c=='\''||c=='-'||c=='{')return false;}
    return i+n>=s.size()||(!latin(at(s,i+n))&&s[i+n]!='\''&&s[i+n]!='-'&&s[i+n]!='}');}
bool starts(const std::string& s,size_t i,const char* t){return s.compare(i,std::strlen(t),t)==0;}
bool ends(const std::string& s,size_t i,const char* t){const size_t n=std::strlen(t);return i>=n&&s.compare(i-n,n,t)==0;}
// Whether the key `key` is what stands at i of an English text. "F4" always is, but for "F4 is the default"; a letter only where our texts speak of keys: a
// player may be called "Ann K", and one that stands alone is a button of the controller or a key of the editor. Who draws one of ours asks shown().
bool meant(const std::string& s,size_t i,const std::string& key){
    if(!alone(s,i,key.size()))return false;
    const size_t e=i+key.size();
    if(starts(s,e," is the default")||(!i&&e==s.size()))return false;
    if(key.size()>1&&key[0]=='F')return true;
#ifndef MUTANT_OWNKEYS_ANY_LETTER
    // A digit is a number nearly everywhere: "(6 put aside)", "hold 6 s".
#ifndef MUTANT_OWNKEYS_ANY_DIGIT
    if(key[0]>='0'&&key[0]<='9')return (ends(s,i,"ress ")||ends(s,i," tap ")||ends(s,i,"Tap "))&&!starts(s,e," s")?true:(!i||ends(s,i,"\n"))&&starts(s,e,"  ");
#endif
    for(auto* t:{"ress ","old ","olds ","olding "," tap ","Tap ","elease ","Try ","(",": "})if(ends(s,i,t))return !starts(s,e," held")&&!starts(s,e," stick");
    if(i&&!ends(s,i,". ")&&!ends(s,i,"\n"))return false;
    for(auto* t:{"  "," (",", then"," again"," is also"," also "})if(starts(s,e,t))return true;
    return false;
#else
    return true;
#endif
}
bool names(const std::string& s,const std::string& key){for(size_t i=s.find(key);i!=std::string::npos;i=s.find(key,i+1))if(meant(s,i,key))return true;return false;}
}
Board usual(){Board b{};for(unsigned i=0;i<256;++i)b[i]=uint8_t(i);return b;}
const std::vector<Choice>& choices(){
    static const std::vector<Choice> all{{'A',"A"},{'B',"B"},{'C',"C"},{'D',"D"},{'E',"E"},{'F',"F"},{'G',"G"},{'H',"H"},{'I',"I"},{'J',"J"},{'K',"K"},{'L',"L"},{'M',"M"},{'N',"N"},{'O',"O"},{'P',"P"},
        {'Q',"Q"},{'R',"R"},{'S',"S"},{'T',"T"},{'U',"U"},{'V',"V"},{'W',"W"},{'X',"X"},{'Y',"Y"},{'Z',"Z"},{'6',"6"},{'7',"7"},{'8',"8"},{'9',"9"},{'0',"0"},
        {0x70,"F1"},{0x71,"F2"},{0x72,"F3"},{0x73,"F4"},{0x74,"F5"},{0x75,"F6"},{0x76,"F7"},{0x77,"F8"},{0x78,"F9"},{0x79,"F10"},{0x7a,"F11"},{0x7b,"F12"},
        {0x2d,"Insert"},{0x2e,"Delete"},{0x24,"Home"},{0x23,"End"}};
    return all;}
std::string name(unsigned vk){for(auto& c:choices())if(c.vk==vk)return c.name;return {};}
unsigned byName(const std::string& n){for(auto& c:choices())if(n==c.name)return c.vk;return 0;}
unsigned of(const Board& b,size_t key){return key<Count?b[Keys[key].usual&255]:0;}
unsigned codeOf(const Board& b,unsigned vk){for(unsigned i=0;i<256;++i)if(b[i]==vk)return i;return vk;}
namespace {
// The board of what each of the mod's keys is read from: every key of the board that one of them took leaves its own work to one they left free, in order.
Board board(const std::array<unsigned,Count>& has){
    Board b=usual();std::array<bool,256> ours{},read{};
    for(size_t n=0;n<Count;++n){ours[Keys[n].usual]=true;read[has[n]&255]=true;b[Keys[n].usual]=uint8_t(has[n]);}
    unsigned free=0;
    for(unsigned c=0;c<256;++c)if(!ours[c]&&read[c]){while(free<255&&!(ours[free]&&!read[free]))++free;b[c]=uint8_t(free);++free;}
    return b;}
std::array<unsigned,Count> had(const Board& b){std::array<unsigned,Count> v{};for(size_t n=0;n<Count;++n)v[n]=of(b,n);return v;}
void exchange(std::array<unsigned,Count>& v,size_t key,unsigned vk){
#ifndef MUTANT_OWNKEYS_NO_EXCHANGE
    for(auto& x:v)if(x==vk)x=v[key];
#endif
    v[key]=vk;}
}
void choose(Board& b,size_t key,unsigned vk){
    if(key>=Count||name(vk).empty())return;
    auto v=had(b);exchange(v,key,vk);b=board(v);}
Board parse(const std::string& s){
    std::array<unsigned,Count> want{};std::array<bool,256> taken{};
    for(size_t i=0;i<s.size();){size_t e=s.find(',',i);if(e==std::string::npos)e=s.size();const auto one=s.substr(i,e-i);i=e+1;
        const auto eq=one.find('=');if(eq==std::string::npos)continue;
        const unsigned vk=byName(one.substr(eq+1));if(!vk||taken[vk])continue;
        for(size_t n=0;n<Count;++n)if(!want[n]&&one.substr(0,eq)==Keys[n].id){want[n]=vk;taken[vk]=true;break;}}
    // One after the other moves what stands already only in a text somebody wrote by hand: the whole list again until it holds.
    auto v=had(usual());
    for(size_t again=0;again<=Count;++again){bool all=true;for(size_t n=0;n<Count;++n)if(want[n]&&v[n]!=want[n]){exchange(v,n,want[n]);all=false;}if(all)break;}
    return board(v);}
std::string format(const Board& b){
    std::string s;for(size_t n=0;n<Count;++n)if(of(b,n)!=Keys[n].usual)s+=(s.empty()?"":",")+std::string(Keys[n].id)+"="+name(of(b,n));
    return s;}
Game gameUse(unsigned vk){
    if((vk>='1'&&vk<='5')||(vk&&vk<0x5b&&std::strchr("ACDEFGIQRSTVWZ",int(vk))))return Game::Key;
    return vk==0x77?Game::List:vk==0x7b?Game::Picture:Game::Nothing;}
void use(const Board& b){auto& l=live();for(unsigned i=0;i<256;++i)l.key[i].store(b[i],std::memory_order_relaxed);l.changed.store(b!=usual(),std::memory_order_release);}
unsigned physical(unsigned code){return code<256?live().key[code].load(std::memory_order_relaxed):code;}
std::string shown(unsigned code){return name(physical(code));}
bool changed(){return live().changed.load(std::memory_order_acquire);}
std::string cap(unsigned code,const std::string& usual){return changed()&&!name(code).empty()?Mark+usual:usual;}
std::string words(const Board& b,const std::string& english,std::string said){
    if(!said.empty()&&said[0]==Mark){const auto was=said.substr(1);const unsigned c=byName(was);return c&&b[c]!=c?name(b[c]):was;}
    std::vector<std::pair<std::string,std::string>> v;
    for(auto& c:choices())if(b[c.vk]!=c.vk&&names(english,c.name))v.push_back({c.name,name(b[c.vk])});
    if(v.empty())return said;
    const bool same=said==english;std::string out;
    for(size_t i=0;i<said.size();){
        const std::pair<std::string,std::string>* hit=nullptr;
        for(auto& x:v)if(said.compare(i,x.first.size(),x.first)==0&&(same?meant(said,i,x.first):alone(said,i,x.first.size())&&
            // "O anfitrião", "Y luego": words of their own at the beginning of a sentence there.
            !((x.first=="O"||x.first=="Y")&&(!i||ends(said,i,". "))&&i+2<said.size()&&said[i+1]==' '&&english.compare(0,1,x.first)!=0))){hit=&x;break;}
        if(hit){out+=hit->second;i+=hit->first.size();}else out+=said[i++];}
    return out;}
std::string words(const std::string& english,std::string said){
    if(!changed())return said;
    Board b;for(unsigned i=0;i<256;++i)b[i]=uint8_t(physical(i));
    return words(b,english,std::move(said));}
}
