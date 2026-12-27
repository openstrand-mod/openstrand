#pragma once
// The rows drawn with the game's own text elements (hudtext.h: the lines about a shared order, the card at the terminal, the card of a vote) in the
// player's language. They are built in English from pieces, with tags for a colour and for the player's own buttons between them. The table of
// words knows a button as one letter that no language uses; the colour comes back on the same words. A row the table does not know as a whole is
// taken apart at its spaces, brackets and commas, piece by piece; what is left are names and numbers. Pure: say is common::tongue::say.
#include "hudcover.h"
#include "hudtext.h"
#include <functional>
#include <string>
#include <vector>
namespace mod::rowwords {
using Say=std::function<std::string(const std::string&)>;
constexpr char16_t FirstTag=0xe000,Less=0xe0ff;
inline bool number(const std::string& s){return !s.empty()&&s.find_first_not_of("0123456789")==std::string::npos;}
inline bool knows(const std::string& s,const Say& say){return !s.empty()&&say(s)!=s;}
// "case 4 by Bob, cases 5 by Cy": a list the table knows every part of; else "". Asked before the whole row, where Bob's name would reach to the end.
inline std::string list(const std::string& s,const Say& say){
    std::string out;size_t from=0,n=0;
    for(;;++n){
        const size_t e=s.find(", ",from);if(e==std::string::npos&&!n)return {};
        const auto part=s.substr(from,e==std::string::npos?e:e-from);if(!knows(part,say))return {};
        out+=(n?", ":"")+say(part);if(e==std::string::npos)return out;
        from=e+2;}}
inline std::string words(const std::string& s,const Say& say,int depth=0){
    if(s.empty()||depth>12)return s;
    const auto again=[&](const std::string& part){return words(part,say,depth+1);};
    if(s.front()==' ')return " "+again(s.substr(1));
    if(s.back()==' ')return again(s.substr(0,s.size()-1))+" ";
    if(const auto e=s.find("  ");e!=std::string::npos)return again(s.substr(0,e))+"  "+again(s.substr(e+2));
    if(const auto e=s.find(" . ");e!=std::string::npos)return again(s.substr(0,e))+" . "+again(s.substr(e+3));
    if(s.size()>4&&s[0]=='['&&s[2]==']'&&s[3]==' ')return s.substr(0,4)+again(s.substr(4));   // whose case, as one letter
#ifndef MUTANT_ROWWORDS_LIST
    if(const auto l=list(s,say);!l.empty())return l;
#endif
    // What stands behind a button and is known by itself: the seconds left, a word in brackets, the number of cases behind a title.
#ifndef MUTANT_ROWWORDS_BEHIND
    if(const auto e=s.rfind(", ");e!=std::string::npos&&s.size()>e+4&&s.compare(s.size()-2,2," s")==0&&number(s.substr(e+2,s.size()-e-4)))return again(s.substr(0,e))+s.substr(e);
    if(const auto b=s.rfind(" (");b!=std::string::npos&&s.back()==')'&&knows(s.substr(b+2,s.size()-b-3),say))return again(s.substr(0,b))+" ("+again(s.substr(b+2,s.size()-b-3))+")";
    for(size_t e=s.find(": ");e!=std::string::npos;e=s.find(": ",e+1))if(knows(s.substr(0,e),say)&&knows(s.substr(e+2),say))return again(s.substr(0,e))+": "+again(s.substr(e+2));
#endif
    if(knows(s,say))return say(s);
    if(const auto b=s.rfind(" (");b!=std::string::npos&&s.back()==')')return again(s.substr(0,b))+" ("+again(s.substr(b+2,s.size()-b-3))+")";
    for(const char* cut:{"; ",". ",", ",": "," & "}){
        const std::string c=cut;const size_t e=c==", "?s.rfind(c):s.find(c);if(e==std::string::npos)continue;
        const size_t left=c==". "?e+1:e;   // the full stop belongs to its sentence
        return again(s.substr(0,left))+s.substr(left,e+c.size()-left)+again(s.substr(e+c.size()));}
    return s;}
// The words of a row. "1, 2, 5 .." is one number to the table: a list of cases is not taken apart.
inline std::string said(const std::string& s,const Say& say){
    std::string in;std::vector<std::string> lists;
    const auto digit=[&](size_t i){return i<s.size()&&s[i]>='0'&&s[i]<='9';};
    for(size_t i=0;i<s.size();){
        if(!digit(i)){in+=s[i++];continue;}
        size_t e=i;while(digit(e))++e;
        size_t end=e;int n=1;
        for(;;){size_t k=end;if(s.compare(k,2,", ")!=0||!digit(k+2))break;k+=2;while(digit(k))++k;if(k<s.size()&&s[k]!=' '&&s[k]!=','&&s[k]!=')')break;if(s.compare(k,3," s)")==0||s.compare(k,2," s")==0)break;end=k;++n;}
#ifdef MUTANT_ROWWORDS_NUMBERS
        n=1;end=e;
#endif
        if(n>1&&s.compare(end,3," ..")==0)end+=3;
        if(n>1&&lists.size()<10){in+="987650"+std::to_string(lists.size());lists.push_back(s.substr(i,end-i));}
        else in+=s.substr(i,e-i),end=e;
        i=end;}
    auto out=words(in,say);
    for(size_t k=0;k<lists.size();++k){const auto mark="987650"+std::to_string(k);const auto at=out.find(mark);if(at==std::string::npos)return s;out.replace(at,mark.size(),lists[k]);}
    return out;}
inline std::u16string row(const std::u16string& t,const Say& say){
    struct Colour {std::u16string tag;size_t from=0,to=0;};
    std::u16string plain;std::vector<std::u16string> tags;std::vector<Colour> colours;bool open=false;
    for(size_t i=0;i<t.size();++i){
        if(t.compare(i,4,u"&lt;")==0){plain+=Less;i+=3;continue;}
        const size_t e=t[i]==u'<'?t.find(u'>',i):std::u16string::npos;
        if(e==std::u16string::npos){plain+=t[i];continue;}
        const auto tag=t.substr(i,e+1-i);i=e;
        if(tag.compare(0,7,u"<color ")==0){if(open)return t;colours.push_back({tag,plain.size(),plain.size()});open=true;}
        else if(tag==u"</color>"){if(!open)return t;colours.back().to=plain.size();open=false;}
        else{plain+=char16_t(FirstTag+tags.size());tags.push_back(tag);}}
    if(open||tags.size()>16)return t;
    const auto told=[&](const std::u16string& u){return hudtext::escape(said(hudcover::plain(u),say));};
    std::u16string out=told(plain);size_t from=0;bool lost=false;
    for(auto& c:colours){
        const auto inner=told(plain.substr(c.from,c.to-c.from));const size_t at=inner.empty()?std::u16string::npos:out.find(inner,from);
        if(at==std::u16string::npos){lost=true;break;}
        const auto with=c.tag+inner+u"</color>";out.replace(at,inner.size(),with);from=at+with.size();}
    if(lost)out=colours[0].tag+told(plain)+u"</color>";   // the words stand differently in this language: the whole row has the colour
    std::u16string done;
    for(char16_t c:out){if(c==Less)done+=u"&lt;";else if(c>=FirstTag&&c<FirstTag+tags.size())done+=tags[size_t(c-FirstTag)];else done+=c;}
    return done;}
inline std::vector<std::u16string> rows(std::vector<std::u16string> r,const Say& say){for(auto& x:r)x=row(x,say);return r;}
}
