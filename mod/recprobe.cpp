#include "recprobe.h"
#include <cmath>
#include <cstring>
#include <iomanip>
#include <sstream>
#include <vector>
namespace mod::recprobe {
unsigned width(Type t){return t==Type::U8?1:t==Type::U64?8:4;}
static bool number(const std::string& s,uint64_t& v){
    if(s.empty()||s.size()>20)return false;
    try{size_t used=0;v=std::stoull(s,&used,s.rfind("0x",0)==0?16:10);return used==s.size()&&s[0]!='-';}catch(...){return false;}
}
std::optional<Command> parse(const std::string& text,const std::string& stamp){
    std::istringstream in(text);std::vector<std::string> w;for(std::string s;in>>s;)w.push_back(s);
    if(w.size()<3||w.back()!=stamp)return std::nullopt;
    Command c;uint64_t n=0;
    if(!number(w[1],n)||n>=MaxIndex)return std::nullopt;c.index=unsigned(n);
    if(w[0]=="rec"&&w.size()==3)return c;
    if(w[0]=="move"&&w.size()==6){
        for(int k=0;k<3;++k){try{size_t used=0;double d=std::stod(w[2+k],&used);if(used!=w[2+k].size()||!std::isfinite(d)||std::fabs(d)>1e6)return std::nullopt;c.at[k]=d;}catch(...){return std::nullopt;}}
        c.move=true;return c;}
    if(w[0]!="field"||w.size()!=6)return std::nullopt;
    c.write=true;
#ifndef MUTANT_RECPROBE_BOUNDS
    if(!number(w[2],n)||n<FirstWritable||n>=RecordSize)return std::nullopt;
#else
    if(!number(w[2],n))return std::nullopt;
#endif
    c.offset=unsigned(n);
    if(w[3]=="u8")c.type=Type::U8;else if(w[3]=="u32")c.type=Type::U32;else if(w[3]=="u64")c.type=Type::U64;else if(w[3]=="f32")c.type=Type::F32;else return std::nullopt;
#ifndef MUTANT_RECPROBE_BOUNDS
    if(c.offset+width(c.type)>RecordSize)return std::nullopt;
#endif
    if(c.type==Type::F32){
        try{size_t used=0;double d=std::stod(w[4],&used);if(used!=w[4].size()||!std::isfinite(d)||std::fabs(d)>1e9)return std::nullopt;c.real=float(d);}catch(...){return std::nullopt;}
    }else{
        if(!number(w[4],c.value))return std::nullopt;
        if((c.type==Type::U8&&c.value>0xff)||(c.type==Type::U32&&c.value>0xffffffffull))return std::nullopt;
    }
    return c;
}
template<class T> static T at(const uint8_t* r,unsigned o){T v;std::memcpy(&v,r+o,sizeof v);return v;}
bool guidNull(const uint8_t* g){for(unsigned i=0;i<16;++i)if(g[i])return false;return true;}
std::string guidText(const uint8_t* g){
    if(guidNull(g))return "none";
    static const char* digits="0123456789abcdef";std::string s;
    for(unsigned i=0;i<16;++i){s+=digits[g[i]>>4];s+=digits[g[i]&15];}
    return s;
}
std::optional<std::array<uint8_t,16>> parseGuid(const std::string& t){
    if(t.size()!=32)return std::nullopt;
    std::array<uint8_t,16> g{};
    for(unsigned i=0;i<32;++i){
        const char c=t[i];int v;
        if(c>='0'&&c<='9')v=c-'0';else if(c>='a'&&c<='f')v=c-'a'+10;else if(c>='A'&&c<='F')v=c-'A'+10;else return std::nullopt;
        g[i/2]=uint8_t(g[i/2]*16+v);}
    return g;
}
std::string dump(const uint8_t* r,unsigned index,int64_t amountOfItem,int64_t itemHash){
    std::ostringstream o;o<<"CARGO rec "<<index<<std::hex
        <<" handle=0x"<<at<uint64_t>(r,0x18)<<" state=0x"<<at<uint32_t>(r,0x20)<<" loc="<<std::dec<<unsigned(r[0x21])<<" kind="<<unsigned(r[0x20])<<std::hex
        <<" item=0x"<<at<uint64_t>(r,0x28)<<" hash=0x"<<at<uint32_t>(r,0xc8)
        <<" carrier=0x"<<at<uint32_t>(r,0x80)<<" holder84=0x"<<at<uint32_t>(r,0x84)<<" slot90=0x"<<at<uint64_t>(r,0x90)
        <<" mission=0x"<<at<uint64_t>(r,0xb0)<<" d4=0x"<<at<uint32_t>(r,0xd4)<<" f8=0x"<<at<uint32_t>(r,0xf8)
        <<" flags=0x"<<at<uint32_t>(r,0x204)<<",0x"<<at<uint32_t>(r,0x208)<<",0x"<<at<uint32_t>(r,0x20c)<<std::dec<<std::setprecision(7)
        <<" life="<<at<float>(r,0x30)<<","<<at<float>(r,0x34)<<" amount="<<at<float>(r,0x100);
    if(amountOfItem>=0)o<<" itemAmount="<<amountOfItem;
    o<<" at="<<at<double>(r,0x38)<<","<<at<double>(r,0x40)<<","<<at<double>(r,0x48);
    o<<" guid="<<guidText(r+GuidOffset)<<" cat="<<unsigned(r[0x104])<<" unit="<<unsigned(r[0xdc])<<"/"<<unsigned(r[0xdd])<<std::hex
     <<" c4=0x"<<at<uint32_t>(r,0xc4)<<" o88=0x"<<at<uint32_t>(r,0x88)<<" f0=0x"<<at<uint32_t>(r,0xf0)<<" f4=0x"<<at<uint32_t>(r,0xf4)
     <<" fc=0x"<<at<uint32_t>(r,0xfc)<<" nm=0x"<<at<uint32_t>(r,0x23c);
    if(itemHash>=0)o<<" item34=0x"<<uint32_t(itemHash);
    o<<"\n";
    return o.str();
}
}
