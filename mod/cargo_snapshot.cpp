#include "cargo_snapshot.h"
#include "gamelayout.h"
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>
namespace mod::cargosnapshot {
namespace {
template<class T> std::optional<T> field(const discovery::Sampler& s,uint64_t m,unsigned i,unsigned off){
    T v{};if(!cargo::readRecordField(s,m,i,off,&v,sizeof v))return {};return v;
}
template<class T> std::string hex(const std::optional<T>& v){if(!v)return "?";std::ostringstream o;o<<"0x"<<std::hex<<uint64_t(*v);return o.str();}
std::string life(const std::optional<float>& v){if(!v||!std::isfinite(*v))return "?";std::ostringstream o;o.imbue(std::locale::classic());o<<std::fixed<<std::setprecision(1)<<*v;return o.str();}
const char* carrier(uint8_t type){switch(type){
    case 1:return "porter index=?";case 2:return "vehicle/cart";case 3:return "vehicle/truck";case 4:return "vehicle/bike";
    case 6:return "storage/post";case 7:return "storage/terminal";case 14:return "storage/shelf";
    case 17:return "storage/private-room";case 20:return "storage/player-backup";default:return "?";}}
}
std::optional<Ask> parse(const std::string& line,const std::string& stamp){
    std::istringstream in(line);std::vector<std::string> w;for(std::string s;in>>s;)w.push_back(s);
    if(stamp.empty()||w.size()<2||w.size()>3||w.front()!="snapshot"
#ifndef MUTANT_CARGOSNAPSHOT_STAMP
       ||w.back()!=stamp
#endif
    )return {};
    Ask a;if(w.size()==2)return a;
    if(w[1].empty()||w[1].find_first_not_of("0123456789.")!=std::string::npos)return {};
    std::istringstream number(w[1]);number.imbue(std::locale::classic());double n=0;char extra=0;
    if(!(number>>n)||(number>>extra)||!std::isfinite(n)||n<0)return {};
    a.area=n;return a;
}
void scan(const discovery::Sampler& s,uint64_t manager,uint64_t vtable,const Ask& ask,const Context& context,
          const std::function<void(const std::string&)>& log){
    uint64_t vt=0;
    if(!manager||!s.read(manager,&vt,8)||vt!=vtable||manager>UINT64_MAX-game::DSBaggage2Manager::Records-game::DSBaggage2Manager::RecordStride*cargo::MaxRecords){
        log("CARGO snapshot unavailable: cargo manager unreadable or different\n");
        log("CARGO snapshot summary total=? no_id=? distinct_ids=? duplicates=?\n");return;
    }
    if(ask.area&&!context.porter){log("CARGO snapshot unavailable: porter position unreadable\n");
        log("CARGO snapshot summary total=? no_id=? distinct_ids=? duplicates=?\n");return;}
    unsigned limit=cargo::MaxRecords;
#ifdef MUTANT_CARGOSNAPSHOT_FIRST511
    limit=cargo::FirstRecords;
#endif
    std::vector<unsigned> unreadable;auto records=cargo::readRecords(s,manager,vtable,limit,&unreadable);
    for(unsigned i:unreadable)log("CARGO snapshot index="+std::to_string(i)+" unreadable skipped\n");
    size_t total=0,noId=0,unknown=0;std::map<uint32_t,size_t> ids;
    for(const auto& r:records){
        if(ask.area){double d=0;for(size_t i=0;i<3;++i)d+=std::pow(r.position[i]-(*context.porter)[i],2);
#ifndef MUTANT_CARGOSNAPSHOT_AREA
            if(!std::isfinite(d)||d>(*ask.area)*(*ask.area))continue;
#endif
        }
        auto id=field<uint32_t>(s,manager,r.index,0x84),copy=field<uint32_t>(s,manager,r.index,0xf8);
#ifdef MUTANT_CARGOSNAPSHOT_SECOND
        copy=id;
#endif
        ++total;if(id){++ids[*id];if(*id==0x1fffff)++noId;}else ++unknown;
        auto type=field<uint8_t>(s,manager,r.index,0x80);auto holder=field<uint64_t>(s,manager,r.index,0x90);
        std::string held=type?carrier(*type):"?";auto porter=context.porters.find(r.index);
        if(porter!=context.porters.end())held="porter index="+std::to_string(porter->second);
        const bool made=context.made&&context.made(r);
        // The item definition is outside the record table; its id uses the same guarded sampler as readRecords.
        uint32_t item=0;const bool itemRead=r.def&&r.def<=UINT64_MAX-game::DSGameBaggageListItem::NameCode-4&&s.read(r.def+game::DSGameBaggageListItem::NameCode,&item,4);
        std::ostringstream o;o.imbue(std::locale::classic());
        o<<"CARGO snapshot index="<<r.index<<" slot/handle=0x"<<std::hex<<r.slot<<" persistent="<<hex(id)<<" copy="<<hex(copy)
         <<" item_hash=0x"<<r.hash<<" item_id="<<hex(itemRead?std::optional<uint32_t>(item):std::nullopt)
         <<std::dec<<" category="<<unsigned(cargo::kind(r))<<" location="<<unsigned(cargo::location(r))<<std::hex<<" mission=0x"<<r.mission
         <<std::dec<<" unit="<<unsigned(r.unit)<<" type="<<unsigned(r.type)<<std::hex<<" flags=0x"<<r.flags<<std::dec
         <<" point="<<r.point<<" kind="<<unsigned(cargo::kind(r))<<std::hex<<" live=0x"<<r.state<<std::dec
         <<" position="<<std::fixed<<std::setprecision(1)<<r.position[0]<<","<<r.position[1]<<","<<r.position[2]
         <<" life="<<life(field<float>(s,manager,r.index,0x30))<<","<<life(field<float>(s,manager,r.index,0x34))
         <<" carrier="<<held<<" carrier_type="<<(type?std::to_string(*type):"?")<<" holder="<<hex(holder)<<" mod="
#ifdef MUTANT_CARGOSNAPSHOT_MOD
         <<(made?"?":"yes")
#else
         <<(made?"yes":"?")
#endif
         <<"\n";log(o.str());
    }
    size_t duplicateIds=0;std::ostringstream duplicates;
    for(const auto& [id,n]:ids)if(n>1){if(duplicateIds++)duplicates<<",";duplicates<<"0x"<<std::hex<<id<<std::dec<<":"<<n;}
#ifdef MUTANT_CARGOSNAPSHOT_SUMMARY
    duplicateIds=0;noId=0;
#endif
    log("CARGO snapshot summary total="+std::to_string(total)+" no_id="+std::to_string(noId)+" distinct_ids="+std::to_string(ids.size())+
        " duplicate_ids="+std::to_string(duplicateIds)+" duplicates=["+duplicates.str()+"] unknown_ids="+std::to_string(unknown)+
        " unreadable="+std::to_string(unreadable.size())+"\n");
}
}
