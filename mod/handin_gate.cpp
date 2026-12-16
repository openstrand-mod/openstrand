#include "handin_gate.h"
#include "image.h"
#include <cstring>
#include <set>
#include <sstream>
#include <limits>
namespace mod::handin {
namespace {
bool bytes(const Read& read,uint64_t at,void* out,size_t n){return at&&n<=std::numeric_limits<uint64_t>::max()-at&&read(at,out,n);}
template<class T> bool get(const Read& read,uint64_t at,T& out){return bytes(read,at,&out,sizeof out);}
template<class T> T field(const uint8_t* p){T v;std::memcpy(&v,p,sizeof v);return v;}
bool array(uint64_t at,size_t n,size_t stride){return (!n||at)&&n<=std::numeric_limits<uint64_t>::max()/stride&&n*stride<=std::numeric_limits<uint64_t>::max()-at;}
}
Page readPage(const Read& read,mod::ImageBase base){
    Page p;uint64_t u=0,vt=0,owner=0;uint8_t mode=255;
    if(!get(read,base+game::UIHub::Slot,u)||!u||!get(read,u,vt)||vt!=base+game::UIHub::Vtable||!get(read,u+0x1c8,p.owner)||!p.owner||
       !get(read,p.owner+0x20,mode))return {};
    if(mode)return {true,0,0}; // another hand-over mode; never install its differently defined table
    if(!get(read,p.owner+0x178,p.object))return {};
    if(!p.object)return {true,p.owner,0};
#ifndef MUTANT_HANDIN_OWNER
    if(!get(read,p.object+0x30,owner)||owner!=p.owner)return {};
#endif
    p.known=true;return p;
}
Batch readBatch(const Read& read,uint64_t at){
    Batch out;uint8_t head[0x18];if(!bytes(read,at,head,sizeof head))return out;
    auto n=field<uint32_t>(head+8);auto groups=field<uint64_t>(head+0x10);
#ifndef MUTANT_HANDIN_BOUNDS
    if(!n||n>MaxGroups||!array(groups,n,0x50))return out;
#else
    if(n>MaxGroups*2)return out;
#endif
    out.terminal=field<uint32_t>(head);std::set<uint64_t> ids;
    for(size_t i=0;i<n;++i){uint8_t row[0x50];if(!bytes(read,groups+i*0x50,row,sizeof row))return {};
        Group g;g.order=field<uint64_t>(row);g.record=field<uint64_t>(row+8);g.choice=Choice(row[0x4a]);
        auto count=field<uint32_t>(row+0x10);auto units=field<uint64_t>(row+0x18);
        if(!g.order||!g.record||!ids.insert(g.order).second||row[0x4a]>2||count>MaxUnits||!array(units,count,0x18))return {};
        std::set<uint8_t> indexes;
        for(size_t j=0;j<count;++j){uint8_t u[0x18];if(!bytes(read,units+j*0x18,u,sizeof u))return {};
            Unit v;v.cargo=field<uint64_t>(u+8);v.index=u[0x14];v.flags=u[0x17];
            // Negative/special indexes and additional flag bits are unknown. They never acquire a verdict.
#ifndef MUTANT_HANDIN_UNIT_LAYOUT
            if(v.index>=MaxUnits||(v.flags&~7u)||((v.flags&1)&&!v.cargo)||!indexes.insert(v.index).second)return {};
#endif
            g.units.push_back(v);
        }
        out.groups.push_back(std::move(g));
    }
    out.known=true;return out;
}
bool complete(const Batch& b){
#ifndef MUTANT_HANDIN_UNKNOWN
    if(!b.known)return false;
#else
    if(!b.known)return true;
#endif
    for(auto& g:b.groups)if(g.choice==Choice::Complete
#ifdef MUTANT_HANDIN_PARTIAL
        ||g.choice==Choice::Partial
#endif
    )return true;
    return false;
}
std::string summary(const Batch& b){
    if(!b.known)return "batch=unknown";
    std::ostringstream s;s<<"terminal="<<b.terminal<<" groups="<<b.groups.size();
    for(auto& g:b.groups){s<<" [order="<<std::hex<<g.order<<std::dec<<" choice="<<unsigned(g.choice)<<" units=";
        for(auto& u:g.units)s<<unsigned(u.index)<<":"<<unsigned(u.flags)<<",";
        s<<"]";}
    return s.str();
}
Early early(const Group& g,const std::vector<uint8_t>& required,const std::vector<orders::Unit>& rows,bool known){
    if(!known||!g.order||required.empty()||required.size()>MaxUnits)return Early::Unknown;
    std::set<uint8_t> need,included;bool missing=false;
    for(auto u:required)if(u>=MaxUnits||!need.insert(u).second)return Early::Unknown;
    for(auto& u:g.units){if(u.index>=MaxUnits||(u.flags&~7u))return Early::Unknown;
        if(u.flags&1)included.insert(u.index);}
    for(auto u:required){unsigned count=0;uint16_t state=0;
        for(auto& r:rows)if(r.mission==g.order&&r.unit==u){++count;state=r.state;}
#ifndef MUTANT_HANDIN_EARLY_ROWS
        if(count!=1||(state!=orders::NotDelivered&&state!=orders::Delivered))return Early::Unknown;
#endif
#ifndef MUTANT_HANDIN_EARLY
        if(state==orders::NotDelivered&&!included.count(u))missing=true;
#endif
    }
    return missing?Early::Yes:Early::No;
}
Queue readQueue(const Read& read,uint64_t object){
    Queue q;uint8_t b[0x30];if(!bytes(read,object,b,sizeof b))return q;
    q.state=field<uint32_t>(b+8);q.previous=field<uint32_t>(b+0x10);
    auto n=field<uint32_t>(b+0x20);q.data=field<uint64_t>(b+0x28);
#ifndef MUTANT_HANDIN_QUEUE_BOUNDS
    if(q.state>2||q.previous>2||n>MaxCommands||!array(q.data,n,4))return q;
#else
    if(n>MaxCommands*2)return q;
#endif
    q.commands.resize(n);if(n&&!bytes(read,q.data,q.commands.data(),n*4))return {};
    for(auto command:q.commands)if(!command||command>0x10)return {};
    q.known=true;return q;
}
bool confirm(const Queue& q,uint32_t c){return q.known&&((q.state==1&&c==1)||(q.state==2&&c==2));}
Filter Gate::filter(const Memory& m,const Queue& q,const Batch& batch,const Decide& decide){
    Filter out;if(!q.known)return out;
    bool has=false;for(auto c:q.commands)has=has||confirm(q,c);
    if(!has){reset();return out;}
    if(!complete(batch))return out;
#ifndef MUTANT_HANDIN_ONCE
    if(!seen_)
#endif
    {seen_=true;out.asked=bool(decide);blocked_=decide&&decide(batch)==Verdict::Back;}
    if(!blocked_)return out;
    auto commands=q.commands;
    // Replace the whole queue in one checked write: no earlier confirm survives a later Back.
    for(auto& c:commands)if(confirm(q,c))c=Back;
#ifdef MUTANT_HANDIN_BACK
    commands=q.commands;
#endif
    out.ok=m.write(q.data,commands.data(),commands.size()*4);out.back=out.ok;return out;
}
bool Hook::valid(const Memory& m) const {uint64_t vt=0;return object_&&get(m.read,object_,vt)&&vt==copy();}
bool Hook::install(const Memory& m,uint64_t obj,uint64_t vt,uint64_t update,uint64_t destroy,uint64_t thunk,uint64_t dying){
    if(object_){if(obj==object_)return valid(m);if(!restore(m))return false;}
    uint64_t seen=0;if(!get(m.read,obj,seen))return false;
#ifndef MUTANT_HANDIN_VTABLE
    if(seen!=vt)return false;
#endif
    if(!bytes(m.read,vt,table_.data(),sizeof table_)||table_[Tick]!=update||table_[Delete]!=destroy)return false;
    for(auto entry:table_)if(!m.executable(entry,1))return false;
    vtable_=vt;update_=update;destroy_=destroy;table_[Tick]=thunk;table_[Delete]=dying;
    auto address=copy();if(!m.write(obj,&address,8))return false;object_=obj;return true;
}
bool Hook::restore(const Memory& m){
    if(!object_)return true;
    uint64_t seen=0;if(!get(m.read,object_,seen))return false;
    if(seen==copy()
#ifdef MUTANT_HANDIN_RESTORE_OWNER
       ||true
#endif
    ){
#ifndef MUTANT_HANDIN_RESTORE
        if(!m.write(object_,&vtable_,8))return false;
#endif
    }
    object_=0;return true;
}
void Hook::died(const Memory& m){
#ifndef MUTANT_HANDIN_DESTRUCTOR
    restore(m);object_=0;
#else
    (void)m;
#endif
}
bool Hook::dispatch(float dt,bool onThread,const std::function<bool()>& filter,const std::function<void(float)>& original){
    bool ok=true,nested=inside_;
#ifdef MUTANT_HANDIN_REENTRANT
    nested=false;
#endif
    struct Leave{bool& inside;bool nested;~Leave(){inside=nested;}} leave{inside_,nested};inside_=true;
#ifdef MUTANT_HANDIN_THREAD
    onThread=true;
#endif
    if(!nested&&onThread){try{ok=filter();}catch(...){ok=false;}}
#ifdef MUTANT_HANDIN_FLOAT
    dt=0;
#endif
#ifndef MUTANT_HANDIN_ORIGINAL
    original(dt);
#endif
    return ok;
}
bool Lab::command(const std::string& text,const std::string& stamp){
    if(stamp.empty())return false;
    std::istringstream in(text);std::string verb,arg,tag,extra;in>>verb;
    if(verb=="state"){return bool(in>>tag)&&tag==stamp&&!(in>>extra);}
    if(!(in>>arg>>tag)||tag!=stamp||(in>>extra))return false;
    if(verb=="trace"&&(arg=="on"||arg=="off")){trace=arg=="on";
#ifndef MUTANT_HANDIN_TRACE_PASS
        if(trace)blocks=0;
#endif
        return true;}
    if(verb!="block"||arg.empty()||arg.size()>4)return false;
    unsigned n=0;for(char c:arg){if(c<'0'||c>'9')return false;n=n*10+unsigned(c-'0');}if(n>1000)return false;
    blocks=n;return true;
}
Verdict Lab::decide(const Batch& b){if(!complete(b)||!blocks)return Verdict::Pass;--blocks;return Verdict::Back;}
}
