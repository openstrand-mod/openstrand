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
