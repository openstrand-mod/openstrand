#pragma once
// Story checkpoint transport: opaque bytes on the server; the receiving launcher validates the checkpoint.
#include "../common/json.h"
#include "../core/api.h"
#include "storyfinish_format.h"
#include "../dist/sha256.h"
#include <algorithm>
#include <string>
namespace world::storysave {
constexpr size_t MaxBytes=16u*1024*1024,ChunkBytes=256u*1024,TitleBytes=160,HeaderBytes=4096;
inline bool privateTarget(const std::string& target){
#ifndef MUTANT_STORYSAVE_TRACE
    return target.find(api::StorySave)!=std::string::npos||target.find(api::OwnerStorySave)!=std::string::npos||target.find(api::GroupStory)!=std::string::npos||target.find(api::OwnerGroupStory)!=std::string::npos;
#else
    (void)target;return false;
#endif
}
struct Meta { int64_t generation=0,size=0,created=0,age=0;std::string hash,title;json::Value coverage; };
inline std::string hash(const std::string& bytes){sha256_ctx c;sha256_init(&c);sha256_update(&c,bytes.data(),bytes.size());char h[65];sha256_final_hex(&c,h);return h;}
inline bool hashText(const std::string& h){return h.size()==64&&std::all_of(h.begin(),h.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});}
inline std::string title(const std::string& s){std::string out;
    for(size_t at=0;at<s.size();){unsigned char c=s[at];size_t n=c<128?1:c>=194&&c<=223?2:c>=224&&c<=239?3:c>=240&&c<=244?4:0;
        if(!n||at+n>s.size()){++at;continue;}uint32_t cp=c&(n==1?127:n==2?31:n==3?15:7);bool valid=true;
        for(size_t i=1;i<n;++i){auto d=static_cast<unsigned char>(s[at+i]);if((d&192)!=128){valid=false;break;}cp=(cp<<6)|(d&63);}
        if(!valid||(n==2&&cp<128)||(n==3&&cp<2048)||(n==4&&cp<65536)||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff)){++at;continue;}
        if(cp>=32&&cp!=127){if(out.size()+n>TitleBytes)break;out.append(s,at,n);}at+=n;}
    return out;}
inline json::Value document(const Meta& m,int64_t now){auto v=json::Value::object();v.set("generation",m.generation);v.set("size",m.size);v.set("sha256",m.hash);v.set("title",m.title);v.set("created",m.created);v.set("age",std::max<int64_t>(0,now-m.created));if(!m.coverage.isNull())v.set("coverage",m.coverage);return v;}
inline Meta metadata(const json::Value& v){Meta m;m.generation=v.get("generation").integer();m.size=v.get("size").integer();m.hash=v.get("sha256").string();m.title=v.get("title").string();m.created=v.get("created").integer();m.age=v.get("age").integer();
    if(!v.isObject()||!v.get("generation").isInt()||m.generation<0||!v.get("size").isInt()||m.size<0||m.size>int64_t(MaxBytes)||m.title!=title(m.title)||m.age<0
       ||(m.generation&&(!m.size||!hashText(m.hash)))||(!m.generation&&(m.size||!m.hash.empty())))throw std::runtime_error("invalid story save metadata");
    if(v.has("coverage")){
#ifndef MUTANT_HOSTFINISH_COVERAGE_BOUND
        if(!m.generation||!v.get("coverage").isObject()||v.get("coverage").dump().size()>storyfinish::MaxCoverage)throw std::runtime_error("invalid completion coverage");
#endif
        m.coverage=v.get("coverage");}return m;}
inline std::string hex(const std::string& s){static const char* digits="0123456789abcdef";std::string out;out.reserve(s.size()*2);for(unsigned char c:s){out+=digits[c>>4];out+=digits[c&15];}return out;}
inline bool unhex(const std::string& s,std::string& out){if(s.size()>2*ChunkBytes||s.size()%2)return false;out.clear();out.reserve(s.size()/2);
    auto digit=[](char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;};
    for(size_t i=0;i<s.size();i+=2){int a=digit(s[i]),b=digit(s[i+1]);if(a<0||b<0)return false;out+=char(a*16+b);}return true;}
}
