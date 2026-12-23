#pragma once
// Where a line of Chinese, Japanese or Korean ends. The drawing library breaks a line at spaces and otherwise wherever it is full, which puts a full stop
// alone on the next line. Here: Chinese and Japanese between any two characters, but no line begins with a closing mark or a small kana, and
// none ends with an opening one; Korean and everything with spaces at the spaces. Pure: the caller knows how wide a character is.
#include "../common/utf8.h"
#include <cstring>
#include <functional>
#include <string>
#include <vector>
namespace mod::widelines {
inline bool wide(char32_t c){return (c>=0x2e80&&c<0xa4d0)||(c>=0xf900&&c<0xfb00)||(c>=0xff00&&c<0xff61)||c>=0x20000;}
inline bool among(char32_t c,const char32_t* set){for(;*set;++set)if(*set==c)return true;return false;}
inline bool beginsNone(char32_t c){return among(c,U"\u3001\u3002\uff0c\uff0e\u30fb\uff1a\uff1b\uff01\uff1f\uff09\uff3d\uff5d\u3009\u300b\u300d\u300f\u3011\u3015\u2019\u201d\u2026\u30fc\u3005\u309d\u309e\uff05"
    U"\u3041\u3043\u3045\u3047\u3049\u3063\u3083\u3085\u3087\u30a1\u30a3\u30a5\u30a7\u30a9\u30c3\u30e3\u30e5\u30e7,.!?)]}:;%");}
inline bool endsNone(char32_t c){return among(c,U"\uff08\uff3b\uff5b\u3008\u300a\u300c\u300e\u3010\u3014\u2018\u201c([{");}
inline bool needed(const std::string& s){for(size_t i=0;i+2<s.size();++i){const auto c=static_cast<unsigned char>(s[i]);if(c>=0xe2&&c<0xf8){size_t at=i;const char32_t v=unicode::next(s,at);if(wide(v)||(v>=0xac00&&v<0xd7b0))return true;i=at-1;}}return false;}
// s with a line end where each line of `most` is full.
inline std::string broken(const std::string& s,double most,const std::function<double(char32_t)>& width){
    if(!unicode::valid(s)||most<=0)return s;
    struct Unit { std::string text;double w=0,tail=0;bool end=false; };std::vector<Unit> units(1);char32_t before=0;   // tail: the spaces behind it
    for(size_t i=0;i<s.size();){
        const size_t from=i;const char32_t c=unicode::next(s,i);
        if(c=='\n'){units.back().end=true;units.emplace_back();before=0;continue;}
        const bool may=before&&c!=' '&&(before==' '||((wide(before)||wide(c))&&!beginsNone(c)&&!endsNone(before)));
        if(may)units.emplace_back();
        auto& u=units.back();u.text.append(s,from,i-from);const double w=width(c);if(c==' ')u.tail+=w;else{u.w+=u.tail+w;u.tail=0;}
        before=c;}
    std::string out;double at=0;auto fresh=[&]{while(!out.empty()&&out.back()==' ')out.pop_back();out+='\n';at=0;};
    for(auto& u:units){
        if(at>0&&at+u.w>most)fresh();
        if(u.w>most){for(size_t i=0;i<u.text.size();){const size_t from=i;const double w=width(unicode::next(u.text,i));if(at>0&&at+w>most)fresh();out.append(u.text,from,i-from);at+=w;}}   // a word longer than the line
        else{out+=u.text;at+=u.w+u.tail;}
        if(u.end){while(!out.empty()&&out.back()==' ')out.pop_back();out+='\n';at=0;}}
    return out;}
}
