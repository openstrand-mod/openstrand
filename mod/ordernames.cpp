#include "ordernames.h"
#include "image.h"
#include "orders.h"
#include <cstring>
#include <set>
namespace mod::ordernames {
namespace {
// The mission system's static order table (orders.h readTable, one guarded bulk copy); an empty one counts as unreadable.
bool loadTable(const discovery::Sampler& s,mod::ImageBase base,orders::Table& t){t=orders::readTable(s,base);return t.ok&&t.count>0;}
bool canonical(uint64_t p,size_t n){return p>=0x10000&&p<0x0000800000000000ull&&n<=0x0000800000000000ull-p;}
// Strict UTF-8; NUL and the other controls are not a display name. A trailing NUL is trimmed.
bool utf8Text(const uint8_t* b,size_t n,std::string& out){
    while(n&&b[n-1]==0)--n;
    if(!n)return false;
    for(size_t i=0;i<n;){
        const unsigned c=b[i];char32_t cp=0;size_t k=0;
        if(c<0x80){cp=c;k=1;}
        else if((c&0xe0)==0xc0){cp=c&0x1f;k=2;}
        else if((c&0xf0)==0xe0){cp=c&0x0f;k=3;}
        else if((c&0xf8)==0xf0){cp=c&0x07;k=4;}
        else return false;
        if(i+k>n)return false;
        for(size_t j=1;j<k;++j){const unsigned d=b[i+j];if((d&0xc0)!=0x80)return false;cp=(cp<<6)|(d&0x3f);}
        if((k==2&&cp<0x80)||(k==3&&cp<0x800)||(k==4&&cp<0x10000)||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))return false;
        if(cp<0x20||cp==0x7f)return false;
        i+=k;
    }
    out.assign(reinterpret_cast<const char*>(b),n);
    return true;
}
// A UTF-16 string as UTF-8. A trailing NUL unit is trimmed; unpaired surrogates and controls are refused.
bool utf16Text(const uint8_t* b,size_t n,bool little,std::string& out){
    while(n>=2&&b[n-1]==0&&b[n-2]==0)n-=2;
    if(!n||n%2)return false;
    out.clear();
    for(size_t i=0;i<n;i+=2){
        uint16_t u=little?uint16_t(b[i]|(uint16_t(b[i+1])<<8)):uint16_t((uint16_t(b[i])<<8)|b[i+1]);
        char32_t cp=u;
        if(u>=0xd800&&u<0xdc00){
            if(i+4>n)return false;
            const uint16_t lo=little?uint16_t(b[i+2]|(uint16_t(b[i+3])<<8)):uint16_t((uint16_t(b[i+2])<<8)|b[i+3]);
            if(lo<0xdc00||lo>=0xe000)return false;
            cp=0x10000|((char32_t(u-0xd800)<<10)|char32_t(lo-0xdc00));i+=2;
        }else if(u>=0xdc00&&u<0xe000)return false;
        if(cp<0x20||cp==0x7f)return false;
        if(cp<0x80)out+=char(cp);
        else if(cp<0x800){out+=char(0xc0|(cp>>6));out+=char(0x80|(cp&0x3f));}
        else if(cp<0x10000){out+=char(0xe0|(cp>>12));out+=char(0x80|((cp>>6)&0x3f));out+=char(0x80|(cp&0x3f));}
        else{out+=char(0xf0|(cp>>18));out+=char(0x80|((cp>>12)&0x3f));out+=char(0x80|((cp>>6)&0x3f));out+=char(0x80|(cp&0x3f));}
    }
    return !out.empty();
}
// The report is unsure whether the localized buffer is UTF-8 or UTF-16. Detect: a string whose odd bytes are all zero is
// UTF-16LE (an ASCII-heavy name); otherwise a valid non-control UTF-8 string is UTF-8; otherwise UTF-16LE, then UTF-16BE.
bool decodeText(const uint8_t* b,size_t n,std::string& out,bool& utf16,std::string& why){
#ifdef MUTANT_ORDERNAMES_UTF16
    utf16=false;if(utf8Text(b,n,out))return true;why="text is not UTF-8";return false;
#else
    if(n>=2&&n%2==0){
        bool alternating=true;for(size_t i=1;i<n;i+=2)if(b[i]){alternating=false;break;}
        if(alternating){std::string t;if(utf16Text(b,n,true,t)){out=std::move(t);utf16=true;return true;}}
    }
    {std::string t;if(utf8Text(b,n,t)){out=std::move(t);utf16=false;return true;}}
    if(n%2==0){
        std::string t;if(utf16Text(b,n,true,t)){out=std::move(t);utf16=true;return true;}
        if(utf16Text(b,n,false,t)){out=std::move(t);utf16=true;return true;}
    }
    why="text is neither UTF-8 nor UTF-16";return false;
#endif
}
// Scan the resource's first ScanBytes as 8-byte pointer members. A pointer whose target's vtable is LocalizedTextResource
// (image+0x3c1e730) is a candidate; its +0x20/+0x28 give the text. readFailed: a read the scan depends on failed (the
// caller then does not cache the negative result, so the next look retries).
std::vector<Candidate> scanResource(const discovery::Sampler& s,mod::ImageBase base,uint64_t resource,bool& readFailed){
    std::vector<Candidate> out;
#ifdef MUTANT_ORDERNAMES_SCAN
    for(uint64_t offset=0;offset<=ScanBytes;offset+=8){
#else
    for(uint64_t offset=0;offset<ScanBytes;offset+=8){
#endif
        uint64_t target=0;
        if(!s.read(resource+offset,&target,8)){readFailed=true;break;}
        if(!target)continue;
        if(!canonical(target,0x30))continue;   // the vtable and the +0x20/+0x28 text header must be addressable
        uint64_t vtable=0;
        if(!s.read(target,&vtable,8)){continue;}
#ifndef MUTANT_ORDERNAMES_VTABLE
        if(vtable!=base+LocalizedTextVtable)continue;
#endif
        Candidate c;c.offset=offset;c.target=target;
        uint64_t text=0;uint16_t length=0;
        if(!s.read(target+LocalizedTextAt,&text,8)||!s.read(target+LocalizedTextLength,&length,2)){
            c.why="text header unreadable";readFailed=true;out.push_back(std::move(c));continue;}
        c.textPointer=text;c.length=length;
#ifdef MUTANT_ORDERNAMES_BOUND
        if(!text||!length){c.why="text pointer or length is zero";out.push_back(std::move(c));continue;}
#else
        if(!text||!length||length>TextMax){c.why="text pointer or length out of bounds";out.push_back(std::move(c));continue;}
#endif
        if(!canonical(text,length)){c.why="text pointer is not canonical";out.push_back(std::move(c));continue;}
        std::vector<uint8_t> bytes(length);
        if(!s.read(text,bytes.data(),bytes.size())){c.why="text unreadable";readFailed=true;out.push_back(std::move(c));continue;}
        std::string why;
#ifndef MUTANT_ORDERNAMES_FAIL_OPEN
        if(decodeText(bytes.data(),bytes.size(),c.text,c.utf16,why))c.valid=true;else c.why=why;
#else
        decodeText(bytes.data(),bytes.size(),c.text,c.utf16,why);c.valid=true;c.why=why;
#endif
        out.push_back(std::move(c));
    }
    return out;
}
uint64_t recordId(const uint8_t* r){uint64_t id=0;std::memcpy(&id,r+0x38,8);return id;}
uint64_t recordResource(const uint8_t* r){uint64_t p=0;std::memcpy(&p,r,8);return p;}
}
std::optional<std::string> textOf(const discovery::Sampler& s,mod::ImageBase base,uint64_t resource){
    uint64_t vtable=0,text=0;uint16_t length=0;std::string out,why;bool wide=false;
    if(!resource||!canonical(resource,0x30)||!s.read(resource,&vtable,8)||!s.read(resource+LocalizedTextAt,&text,8)||!s.read(resource+LocalizedTextLength,&length,2))return {};
#ifndef MUTANT_ITEMNAMES_ANY_TEXT
    if(vtable!=base+LocalizedTextVtable)return {};
#endif
    if(!text||!length||length>TextMax||!canonical(text,length))return {};
    std::vector<uint8_t> bytes(length);if(!s.read(text,bytes.data(),bytes.size())||!decodeText(bytes.data(),bytes.size(),out,wide,why))return {};
    return out;}
const char* categoryName(int category){
    switch(category){
    case Category::Main:return "main";
    case Category::Sub:return "sub";
    case Category::StandardDelivery:return "standard_delivery";
    case Category::StandardCollection:return "standard_collection";
    case Category::Race:return "race";
    case Category::FiringRange:return "firing_range";
    default:return "unknown";
    }
}
uint64_t generation(const discovery::Sampler& s,mod::ImageBase base){
    uint64_t system=0;return s.read(base+game::DSMissionSystem::Slot,&system,8)?system:0;
}
std::vector<Order> Reader::read(const discovery::Sampler& s,mod::ImageBase base,const std::vector<uint64_t>& wanted){return read(s,base,orders::readTable(s,base),wanted);}
std::vector<Order> Reader::read(const discovery::Sampler& s,mod::ImageBase base,const orders::Table& table,const std::vector<uint64_t>& wanted){
    std::vector<Order> out;
    if(!table.ok||table.count<=0)return out;
#ifdef MUTANT_ORDERNAMES_CACHE
    if(!primed_){cache_.clear();generation_=table.system;primed_=true;}
#else
    if(!primed_||generation_!=table.system){cache_.clear();generation_=table.system;primed_=true;}
#endif
    const std::set<uint64_t> want(wanted.begin(),wanted.end());
    for(int32_t i=0;i<table.count;++i){
        const uint8_t* r=table.blob.data()+size_t(i)*OrderRecord;
        const uint64_t id=recordId(r);if(!id)continue;
        if(!want.empty()&&!want.count(id))continue;
        Order o;o.mission=id;o.found=true;
        std::memcpy(&o.state,r+0x2c,2);o.result=r[0x2a];
        const uint64_t resource=recordResource(r);o.address=resource;
        const auto cached=cache_.find(id);
        if(cached!=cache_.end()){
            o.resource=true;o.number=cached->second.number;o.category=cached->second.category;
            o.named=cached->second.named;o.name=cached->second.name;o.nameOffset=cached->second.nameOffset;o.nameUtf16=cached->second.utf16;
            out.push_back(std::move(o));continue;
        }
        bool readFailed=false;uint64_t vtable=0;
        if(!resource||!s.read(resource,&vtable,8)){o.why="order has no readable resource";out.push_back(std::move(o));continue;}
        o.resource=true;
#ifdef MUTANT_ORDERNAMES_NUMBER
        if(!s.read(resource+0x46,&o.number,4)){o.why="order number unreadable";out.push_back(std::move(o));}
#else
        if(!s.read(resource+0x40,&o.number,4)){o.why="order number unreadable";readFailed=true;}
#endif
        if(!s.read(resource+0x46,&o.category,1)){o.why="order category unreadable";readFailed=true;}
        bool scanned=false;
        if(!readFailed){
            scanned=true;
            const auto candidates=scanResource(s,base,resource,readFailed);
            std::string firstWhy;
            for(const auto& c:candidates){
                if(c.valid){
#ifdef MUTANT_ORDERNAMES_FIRST
                    o.named=true;o.name=c.text;o.nameOffset=c.offset;o.nameUtf16=c.utf16;   // the mutant: the last one wins
#else
                    if(NameOffset&&c.offset!=NameOffset)continue;
                    o.named=true;o.name=c.text;o.nameOffset=c.offset;o.nameUtf16=c.utf16;break;
#endif
                }else if(firstWhy.empty()&&!c.why.empty())firstWhy=c.why;
            }
            if(!o.named)o.why=firstWhy.empty()?"no LocalizedTextResource candidate on the resource":firstWhy;
        }
        if(o.resource&&scanned&&!readFailed){
            Cached c;c.number=o.number;c.category=o.category;c.named=o.named;c.name=o.name;c.nameOffset=o.nameOffset;c.utf16=o.nameUtf16;
            cache_[id]=std::move(c);
        }
        out.push_back(std::move(o));
    }
    return out;
}
std::vector<Candidate> Reader::candidates(const discovery::Sampler& s,mod::ImageBase base,uint64_t mission,std::string* why){
    if(why)why->clear();
    orders::Table table;
    if(!loadTable(s,base,table)){if(why)*why="the mission system or its order table is unreadable";return {};}
    for(int32_t i=0;i<table.count;++i){
        const uint8_t* r=table.blob.data()+size_t(i)*OrderRecord;
        if(recordId(r)!=mission)continue;
        const uint64_t resource=recordResource(r);
        if(!resource){if(why)*why="the order has no resource";return {};}
        bool readFailed=false;
        auto out=scanResource(s,base,resource,readFailed);
        if(readFailed&&why)*why="a read of the resource or a text failed; candidates listed are the ones read";
        return out;
    }
    if(why)*why="no such order record";
    return {};
}
}
