#include "hudcards.h"
#include "hudcover.h"
#include <map>
namespace mod::hudcards {
namespace {
using overlay::Bit;using Is=Bit::Is;
// The marks storypanel.cpp writes for a case: whose it is by a letter, or where it is.
Bit mark(char c){
    static const std::map<char,Is> all={{'Y',Is::Mine},{'s',Is::Stored},{'g',Is::Ground},{'+',Is::Delivered},{'x',Is::Lost},{' ',Is::Open}};
    const auto i=all.find(c);if(i!=all.end())return {{},i->second};
    return {std::string(1,c),Is::Friend};}
void put(std::vector<Bit>& out,const std::string& t,Is is){
    if(t.empty())return;
    if(!out.empty()&&out.back().is==is)out.back().text+=t;else out.push_back({t,is});}
void marks(std::vector<Bit>& out,const std::string& t,Is is){
    for(size_t i=0;i<t.size();){
#ifndef MUTANT_HUDCARDS_MARKS
        if(t[i]=='['&&i+2<t.size()&&t[i+2]==']'){out.push_back(mark(t[i+1]));i+=3;continue;}
#endif
        const size_t e=t.find('[',i+1);put(out,t.substr(i,e==std::string::npos?e:e-i),is);if(e==std::string::npos)break;i=e;}}
}
std::vector<Bit> bits(const std::u16string& row,bool title){
    std::vector<Bit> out;
    // Tags: a colour is the one that calls (storypanel.h Attention), the player's own button has no picture here.
    std::u16string part;bool calls=false;const auto flush=[&]{auto t=hudcover::plain(part);part.clear();for(size_t at=0;(at=t.find(" . ",at))!=std::string::npos;at+=4)t.replace(at,3," \xC2\xB7 ");if(title)put(out,t,Is::Text);else marks(out,t,calls?Is::Call:Is::Text);};
    for(size_t i=0;i<row.size();){
        if(row.compare(i,4,u"&lt;")==0){part+=u'<';i+=4;continue;}
        const size_t e=row[i]==u'<'?row.find(u'>',i):std::u16string::npos;
        if(e==std::u16string::npos){part+=row[i++];continue;}
        flush();if(row.compare(i,7,u"<color ")==0)calls=true;else if(row.compare(i,8,u"</color>")==0)calls=false;
        // "Confirm (its button) asks Bea": the button has no picture here, so what it does stands behind a colon.
        else if(e+1<row.size()&&row[e+1]==u' '&&!out.empty()){auto& t=out.back().text;while(!t.empty()&&t.back()==' ')t.pop_back();t+=':';}
        i=e+1;}
    flush();
    if(title&&out.size()==1){auto& t=out[0].text;const auto a=t.find('['),e=t.find(']');
        if(a!=std::string::npos&&e!=std::string::npos&&e>a+2){const std::string head=t.substr(0,a),number=t.substr(a+1,e-a-1),rest=t.substr(e+1);out.clear();
            put(out,head,Is::Text);out.push_back({number,Is::Number});put(out,rest,Is::Text);}}
    // What a button's picture left behind.
    if(!out.empty()&&!out.back().text.empty()){auto& t=out.back().text;while(!t.empty()&&t.back()==' ')t.pop_back();if(t.empty()&&(out.back().is==Is::Text||out.back().is==Is::Call))out.pop_back();}
    return out;}
overlay::Note note(const std::vector<std::u16string>& rows){
    overlay::Note n;for(size_t i=0;i<rows.size();++i){auto b=bits(rows[i],i==0&&rows[i].find(u'<')==std::u16string::npos);if(!b.empty())n.rows.push_back(std::move(b));}
    n.on=!n.rows.empty();return n;}
std::string key(const overlay::Note& n){std::string k;for(auto& r:n.rows){for(auto& b:r)k+=char('0'+int(b.is))+b.text;k+='/';}return k;}
}
