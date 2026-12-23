#pragma once
// UTF-8 checks and cuts for every tree (valid, validText, cut), and conversions. UTF-8 is the one narrow encoding
// of the paths and text the launcher, the proxy and the mod hand each other: the start ticket
// (redirect/startup_policy.h), the environment the launcher sets for a test copy, mod_init's config path.
// Strict in both directions, like MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS) and
// WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS), which redirect/unicode_test.cpp checks it against on Windows:
// overlong forms, encoded surrogates, values above U+10FFFF, cut sequences and unpaired UTF-16 surrogates are refused,
// never replaced. wchar_t is UTF-16 on Windows and UTF-32 elsewhere (the host tests).
#include <filesystem>
#include <stdexcept>
#include <string>
namespace unicode {
inline void append(std::wstring& out,char32_t cp) {
    if(sizeof(wchar_t)==2&&cp>=0x10000) {cp-=0x10000;out+=wchar_t(0xD800+(cp>>10));out+=wchar_t(0xDC00+(cp&0x3FF));}
    else out+=wchar_t(cp);
}
inline bool decode(const std::string& in,std::wstring& out) {
    out.clear();
    for(size_t i=0;i<in.size();) {
        unsigned char c=static_cast<unsigned char>(in[i]);
        if(c<0x80) {out+=wchar_t(c);++i;continue;}
        size_t len;char32_t cp,least;
        if(c>=0xC2&&c<=0xDF) {len=2;cp=c&0x1F;least=0x80;}
        else if(c>=0xE0&&c<=0xEF) {len=3;cp=c&0x0F;least=0x800;}
        else if(c>=0xF0&&c<=0xF4) {len=4;cp=c&0x07;least=0x10000;}
        else return false;
        if(in.size()-i<len) return false;
        for(size_t k=1;k<len;++k) {
            unsigned char d=static_cast<unsigned char>(in[i+k]);
            if((d&0xC0)!=0x80) return false;
            cp=(cp<<6)|(d&0x3F);
        }
        if(cp<least||cp>0x10FFFF||(cp>=0xD800&&cp<=0xDFFF)) return false;
        append(out,cp);i+=len;
    }
    return true;
}
inline bool encode(const std::wstring& in,std::string& out) {
    out.clear();
    for(size_t i=0;i<in.size();++i) {
        char32_t cp=char32_t(in[i]);
        if(cp>=0xD800&&cp<=0xDBFF&&sizeof(wchar_t)==2) {
            if(i+1==in.size()||char32_t(in[i+1])<0xDC00||char32_t(in[i+1])>0xDFFF) return false;
            cp=0x10000+((cp-0xD800)<<10)+(char32_t(in[++i])-0xDC00);
        } else if((cp>=0xD800&&cp<=0xDFFF)||cp>0x10FFFF) return false;
        if(cp<0x80) out+=char(cp);
        else if(cp<0x800) {out+=char(0xC0|(cp>>6));out+=char(0x80|(cp&0x3F));}
        else if(cp<0x10000) {out+=char(0xE0|(cp>>12));out+=char(0x80|((cp>>6)&0x3F));out+=char(0x80|(cp&0x3F));}
        else {out+=char(0xF0|(cp>>18));out+=char(0x80|((cp>>12)&0x3F));out+=char(0x80|((cp>>6)&0x3F));out+=char(0x80|(cp&0x3F));}
    }
    return true;
}
// Text checks shared by the server, the directory, the launcher and the mod (the decoder's rules, without the copy):
// valid() is well-formed UTF-8; validText() is that without control characters (C0 and DEL), the rule for names and
// lines a player or a server shows.
inline bool valid(const std::string& s,bool controls=true){
    for(size_t i=0;i<s.size();){
        unsigned char c=static_cast<unsigned char>(s[i]);
        if(c<0x80){
#ifndef MUTANT_UTF8_CONTROLS
            if(!controls&&(c<0x20||c==0x7f))return false;
#endif
            ++i;continue;}
        size_t len;char32_t cp,least;
        if(c>=0xC2&&c<=0xDF){len=2;cp=c&0x1F;least=0x80;}
        else if(c>=0xE0&&c<=0xEF){len=3;cp=c&0x0F;least=0x800;}
        else if(c>=0xF0&&c<=0xF4){len=4;cp=c&0x07;least=0x10000;}
        else return false;
        if(s.size()-i<len)return false;
        for(size_t k=1;k<len;++k){
            unsigned char d=static_cast<unsigned char>(s[i+k]);
            if((d&0xC0)!=0x80)return false;
            cp=(cp<<6)|(d&0x3F);}
#ifndef MUTANT_UTF8_OVERLONG
        if(cp<least||cp>0x10FFFF||(cp>=0xD800&&cp<=0xDFFF))return false;
#else
        (void)least;
#endif
        i+=len;}
    return true;}
inline bool validText(const std::string& s){return valid(s,false);}
// The first `most` bytes of `s` or fewer, never cutting a character in two (a cut lands before the character's lead).
inline std::string cut(std::string s,size_t most){
    if(s.size()<=most)return s;
    size_t n=most;
#ifndef MUTANT_UTF8_CUT
    while(n&&(static_cast<unsigned char>(s[n])&0xC0)==0x80)--n;
#endif
    s.resize(n);return s;}
// ---- What a player writes for others to read: his name, a job's name and texts
// One character that shows: no control characters, nothing without a width or that turns the direction of the line (a name must
// not hide, nor put the text around it in another order), no private signs (the game's own button pictures).
inline bool shows(char32_t c){
    if((c>=0x2000&&c<=0x200a)||c==0xa0||c==0x1680||c==0x202f||c==0x205f||c==0x2800||c==0x3164||c==0xffa0||c==0x115f||c==0x1160||c==0x34f||c==0x61c||(c>=0x180b&&c<=0x180f)||(c>=0xfe00&&c<=0xfe0f))return false;   // odd spaces, letters that are empty, marks without a shape
    return !(c<0x20||(c>=0x7f&&c<0xa0)||c==0xad||(c>=0x200b&&c<=0x200f)||(c>=0x2028&&c<=0x202e)||(c>=0x2060&&c<=0x206f)||(c>=0xd800&&c<=0xdfff)||(c>=0xe000&&c<=0xf8ff)||c==0xfeff||(c>=0xfff0&&c<=0xffff)||c>=0xe0000);}
// The character at i of well-formed UTF-8, and i behind it.
inline char32_t next(const std::string& s,size_t& i){
    const auto c=static_cast<unsigned char>(s[i++]);if(c<0x80)return c;
    const int more=c>=0xf0?3:c>=0xe0?2:1;char32_t v=c&(more==3?7:more==2?15:31);
    for(int k=0;k<more&&i<s.size();++k)v=v<<6|(static_cast<unsigned char>(s[i++])&0x3f);
    return v;}
inline void append(std::string& out,char32_t c){
    if(c<0x80)out+=char(c);
    else if(c<0x800){out+=char(0xc0|c>>6);out+=char(0x80|(c&63));}
    else if(c<0x10000){out+=char(0xe0|c>>12);out+=char(0x80|((c>>6)&63));out+=char(0x80|(c&63));}
    else{out+=char(0xf0|c>>18);out+=char(0x80|((c>>12)&63));out+=char(0x80|((c>>6)&63));out+=char(0x80|(c&63));}}
inline size_t characters(const std::string& s){size_t n=0;for(unsigned char c:s)n+=(c&0xc0)!=0x80;return n;}
inline std::string first(const std::string& s,size_t most){size_t i=0;for(size_t n=0;i<s.size()&&n<most;++n)next(s,i);return s.substr(0,i);}   // the first `most` characters
inline constexpr const char* WideSpace="\xe3\x80\x80";   // the space of Japanese and Chinese texts, U+3000: inside a name, not at its ends
// Letters of any language, at most `most` characters, no space at either end.
inline bool playerText(const std::string& s,size_t most){
#ifndef MUTANT_UTF8_PLAYER
    if(s.empty()||s.front()==' '||s.back()==' '||s.rfind(WideSpace,0)==0||(s.size()>=3&&s.compare(s.size()-3,3,WideSpace)==0)||!valid(s)||characters(s)>most)return false;
    for(size_t i=0;i<s.size();)if(!shows(next(s,i)))return false;
#else
    (void)most;
#endif
    return true;}
// What of `raw` may be such a text: the rest is left out, spaces at the ends too; at most `most` characters and `bytes` bytes. "" when nothing is left.
inline std::string playerTextOf(const std::string& raw,size_t most,size_t bytes=std::string::npos){
    std::string s;size_t n=0;
    for(size_t i=0;i<raw.size()&&n<most;){
        const auto lead=static_cast<unsigned char>(raw[i]);const size_t len=lead<0x80?1:lead>=0xf0?4:lead>=0xe0?3:2;
        if(raw.size()-i<len||!valid(raw.substr(i,len))){++i;continue;}
        size_t at=i;const char32_t c=next(raw,at);
        if(!shows(c)||((c==' '||c==0x3000)&&s.empty())){i=at;continue;}
        if(s.size()+len>bytes)break;
        s.append(raw,i,len);i=at;++n;}
    for(;;)if(!s.empty()&&s.back()==' ')s.pop_back();else if(s.size()>=3&&s.compare(s.size()-3,3,WideSpace)==0)s.resize(s.size()-3);else break;
    return s;}
// A name as the end of a web address: letters and digits (others than English ones as %XX), a dash for what stands between words; at most `bytes`.
inline std::string slug(const std::string& name,size_t bytes=120){
    std::string s;bool gap=false;
    for(size_t i=0;i<name.size();){const size_t at=i;const char32_t c=next(name,i);
        const bool plain=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9'),word=plain||(c>=0xc0&&c!=0xd7&&c!=0xf7&&!(c>=0x2000&&c<0x2e80)&&!(c>=0x3000&&c<=0x303f)&&!(c>=0xff00&&c<=0xff0f));
        if(!word){gap=!s.empty();continue;}
        std::string one;if(gap)one="-";
        if(plain)one+=char(c);else for(size_t k=at;k<i;++k){static const char* const x="0123456789ABCDEF";const auto b=static_cast<unsigned char>(name[k]);one+='%';one+=x[b>>4];one+=x[b&15];}
        if(s.size()+one.size()>bytes)break;
        s+=one;gap=false;}
    return s;}
// As the game's own texts have it: UTF-16; what is not text is left out.
inline std::u16string units(const std::string& raw){
    std::u16string out;out.reserve(raw.size());
    for(size_t i=0;i<raw.size();){
        const auto lead=static_cast<unsigned char>(raw[i]);const size_t len=lead<0x80?1:lead>=0xf0?4:lead>=0xe0?3:2;
        if(raw.size()-i<len||!valid(raw.substr(i,len),false)){++i;continue;}
        const char32_t c=next(raw,i);if(c<0x10000)out+=char16_t(c);else{out+=char16_t(0xd800+((c-0x10000)>>10));out+=char16_t(0xdc00+((c-0x10000)&0x3ff));}}
    return out;}
// Small letters, for a search: Latin, Greek and Cyrillic; other letters have one size.
inline std::string small(const std::string& s){
    if(!valid(s))return s;
    std::string out;out.reserve(s.size());
    for(size_t i=0;i<s.size();){
        char32_t c=next(s,i);
        if((c>='A'&&c<='Z')||(c>=0xc0&&c<=0xde&&c!=0xd7)||(c>=0x391&&c<=0x3a9)||(c>=0x410&&c<=0x42f))c+=32;
        else if(c>=0x400&&c<=0x40f)c+=80;
        else if(((c>=0x100&&c<=0x137)||(c>=0x14a&&c<=0x177)||(c>=0x460&&c<=0x481))&&!(c&1)&&c!=0x130)++c;
        else if(((c>=0x139&&c<=0x148)||(c>=0x179&&c<=0x17e))&&(c&1))++c;
        append(out,c);}
    return out;}
inline std::wstring wide(const std::string& s) {std::wstring w;if(!decode(s,w))throw std::runtime_error("invalid UTF-8 text");return w;}
inline std::string narrow(const std::wstring& w) {std::string s;if(!encode(w,s))throw std::runtime_error("invalid UTF-16 text");return s;}
// A path handed over as UTF-8. On Windows std::filesystem::path(std::string) would read the bytes in another code page
// (libstdc++ uses the C library's multibyte conversion), so the text is decoded here; elsewhere the bytes are the path.
inline std::filesystem::path path(const std::string& s) {
#ifdef _WIN32
    return std::filesystem::path(wide(s));
#else
    return std::filesystem::path(s);
#endif
}
}
