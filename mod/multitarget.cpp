#include "multitarget.h"
#include "gamelayout.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <sstream>
namespace mod::multitarget {
namespace {
bool pointerLike(uint64_t p){return p>=0x10000&&p<0x0000800000000000ULL&&!(p&7);}
std::optional<uint64_t> q(const discovery::Sampler& s,uint64_t at){uint64_t v=0;if(!s.read(at,&v,8))return std::nullopt;return v;}
template<class T> std::optional<T> get(const discovery::Sampler& s,uint64_t at){T v{};if(!s.read(at,&v,sizeof v))return std::nullopt;return v;}
bool inImage(uint64_t base,uint64_t at){return at>=base&&at-base<ImageSpan;}
std::string hex(uint64_t v){std::ostringstream o;o<<std::hex<<v;return o.str();}
std::string where(uint64_t v,uint64_t base){return inImage(base,v)?"image+"+hex(v-base):hex(v);}
template<class T> std::string opt(const std::optional<T>& v){if(!v)return "unreadable";std::ostringstream o;o<<std::hex<<*v;return o.str();}
std::string optAt(const std::optional<uint64_t>& v,uint64_t base){return v?where(*v,base):"unreadable";}
std::string bytes(const std::optional<std::array<uint8_t,FactionSlots>>& b){
    if(!b)return "unreadable";
    std::string t;for(auto x:*b)t+=x?'1':'0';
    return t;}
// The components of an entity (+0x90 count, +0x98 array), at most MaxComponents.
std::optional<std::vector<uint64_t>> componentsOf(const discovery::Sampler& s,uint64_t entity){
    uint32_t n=0;auto array=q(s,entity+ComponentArray);
    if(!s.read(entity+ComponentCount,&n,4)||!array||(n&&!pointerLike(*array)))return std::nullopt;
    std::vector<uint64_t> out;
    for(uint32_t i=0;i<n&&i<MaxComponents;++i){auto p=q(s,*array+8*uint64_t(i));if(p&&pointerLike(*p))out.push_back(*p);}
    return out;
}
void faction(const discovery::Sampler& s,uint64_t f,std::optional<int32_t>& index,std::optional<std::array<uint8_t,FactionSlots>>& hostile){
    if(!pointerLike(f))return;
    index=get<int32_t>(s,f+FactionIndex);
    std::array<uint8_t,FactionSlots> b{};if(s.read(f+FactionHostile,b.data(),b.size()))hostile=b;
}
}
std::optional<std::string> className(const discovery::Sampler& s,uint64_t base,uint64_t vtable){
    if(!inImage(base,vtable))return std::nullopt;
    auto f=q(s,vtable);if(!f||!inImage(base,*f))return std::nullopt;
    uint8_t code[8]{};if(!s.read(*f,code,8))return std::nullopt;
#ifndef MUTANT_MULTITARGET_NAME_CODE
    if(code[0]!=0x48||code[1]!=0x8d||code[2]!=0x05||code[7]!=0xc3)return std::nullopt;
#endif
    int32_t rel=0;std::memcpy(&rel,code+3,4);
    const uint64_t desc=*f+7+uint64_t(int64_t(rel));
    if(!inImage(base,desc))return std::nullopt;
    auto p=q(s,desc+0x40);if(!p||!inImage(base,*p))return std::nullopt;
    char text[MaxName+1]{};
    // Read the longest prefix that is readable, then take the text up to its end.
    size_t got=0;for(size_t n=MaxName;n>=8;n/=2)if(s.read(*p,text,n)){got=n;break;}
    if(!got)return std::nullopt;
    std::string name(text,size_t(std::find(text,text+got,'\0')-text));
    if(name.empty())return std::nullopt;
    for(char c:name)if(!(std::isalnum(static_cast<unsigned char>(c))||c=='_'||c==':'))return std::nullopt;
    return name;
}
bool Target::has(const char* cls) const {
    if(!components)return false;
    for(const auto& c:*components)if(c.name==cls)return true;
    return false;
}
Target readTarget(const discovery::Sampler& s,uint64_t base,uint64_t entity,const std::string& label){
    Target t;t.label=label;t.entity=entity;
    if(!pointerLike(entity))return t;
    t.vtable=q(s,entity);if(t.vtable)t.name=className(s,base,*t.vtable);
    t.flags=get<uint8_t>(s,entity+EntityFlags);
    Vec3 p{};if(s.read(entity+EntityPosition,p.data(),24)&&std::isfinite(p[0])&&std::isfinite(p[1])&&std::isfinite(p[2]))t.position=p;
    std::array<uint64_t,6> raw{};if(s.read(entity+0x160,raw.data(),sizeof raw))t.raw=raw;
    t.aiObject=q(s,entity+EntityAiObject);
    if(t.aiObject&&pointerLike(*t.aiObject)){
        t.aiObjectVtable=q(s,*t.aiObject);if(t.aiObjectVtable)t.aiObjectName=className(s,base,*t.aiObjectVtable);
        t.aiObjectBack=q(s,*t.aiObject+AiObjectBack);}
    t.faction=q(s,entity+EntityFaction);if(t.faction)faction(s,*t.faction,t.factionIndex,t.hostile);
    t.controller=q(s,entity+EntityController);
    if(t.controller&&*t.controller>ControllerBias&&pointerLike(*t.controller-ControllerBias)){
        t.controllerVtable=q(s,*t.controller-ControllerBias);if(t.controllerVtable)t.controllerName=className(s,base,*t.controllerVtable);}
    if(auto list=componentsOf(s,entity)){
        std::vector<Component> cs;
        for(auto c:*list){Component k;k.address=c;if(auto v=q(s,c)){k.vtable=*v;if(auto n=className(s,base,*v))k.name=*n;}cs.push_back(k);}
        t.components=cs;}
    return t;
}
std::string describe(const Target& t,uint64_t base,const Vec3& porter){
    std::ostringstream o;
    o<<" "<<t.label<<" entity "<<hex(t.entity)<<" class "<<(t.name?*t.name:"unreadable")<<" vt "<<optAt(t.vtable,base);
    o<<" at ";if(t.position)o<<(*t.position)[0]<<","<<(*t.position)[1]<<","<<(*t.position)[2]<<" dist "<<std::hypot((*t.position)[0]-porter[0],(*t.position)[1]-porter[1],(*t.position)[2]-porter[2]);else o<<"unreadable";
    o<<" flags88 "<<(t.flags?hex(*t.flags):"unreadable")<<" dead "<<(t.flags?((*t.flags&DeadBit)?"yes":"no"):"unreadable");
    o<<" ai170 "<<opt(t.aiObject)<<" ai170class "<<(t.aiObjectName?*t.aiObjectName:t.aiObjectVtable?where(*t.aiObjectVtable,base):"unreadable");
    o<<" ai170back "<<(t.aiObjectBack?(*t.aiObjectBack==t.entity?"entity":hex(*t.aiObjectBack)):"unreadable");
    o<<" faction "<<opt(t.faction)<<" findex "<<(t.factionIndex?std::to_string(*t.factionIndex):"unreadable")<<" hostileto "<<bytes(t.hostile);
    o<<" controller "<<opt(t.controller)<<" controllerclass "<<(t.controllerName?*t.controllerName:"unreadable");
    o<<" visual "<<(t.components?(t.has("AIVisualStimulusComponent")?"yes":"no"):"unreadable")
     <<" aural "<<(t.components?(t.has("AIAuralStimulusComponent")?"yes":"no"):"unreadable")
     <<" aicomp "<<(t.components?((t.has("DSAIIndividualComponent")||t.has("AIIndividualComponent"))?"yes":"no"):"unreadable");
    o<<" raw160";if(t.raw)for(auto v:*t.raw)o<<" "<<hex(v);else o<<" unreadable";
    o<<" components ";
    if(!t.components)o<<"unreadable";
    else{o<<t.components->size()<<":";for(const auto& c:*t.components)o<<" "<<(c.name.empty()?"?":c.name)<<"@"<<where(c.vtable,base);}
    return o.str();
}
uint64_t actorEntity(const discovery::Sampler& s,uint64_t actor){
    auto ref=q(s,actor+game::GameActor::EntityWeak);if(!ref||*ref<game::WeakPtrRTTITarget::Bias||!pointerLike(*ref-game::WeakPtrRTTITarget::Bias))return 0;
    return *ref-game::WeakPtrRTTITarget::Bias;
}
Mind readMind(const discovery::Sampler& s,uint64_t base,uint64_t entity){
    Mind m;m.entity=entity;
    if(!pointerLike(entity))return m;
    m.aiObject=q(s,entity+EntityAiObject);
    m.faction=q(s,entity+EntityFaction);if(m.faction)faction(s,*m.faction,m.factionIndex,m.hostile);
    auto list=componentsOf(s,entity);if(!list)return m;
    m.component=0;
    for(auto c:*list){auto v=q(s,c);if(!v)continue;
#ifndef MUTANT_MULTITARGET_COMPONENT
        if(*v!=base+DsComponentVtable&&*v!=base+BaseComponentVtable)continue;
#endif
        m.component=c;m.componentVtable=*v;break;}
    if(!*m.component)return m;
    m.owner=q(s,*m.component+ComponentOwner);
    if(m.owner&&pointerLike(*m.owner))m.ownerFlags=get<uint8_t>(s,*m.owner+EntityFlags);
    m.ai=q(s,*m.component+ComponentAi);m.aiAgain=q(s,*m.component+ComponentAiAgain);
    if(!m.ai||!pointerLike(*m.ai))return m;
    const uint64_t ai=*m.ai;
    m.aiVtable=q(s,ai);
    m.alert=get<int32_t>(s,ai+AiAlert);m.wanted=get<int32_t>(s,ai+AiWanted);m.alertBy=q(s,ai+AiAlertBy);m.target=q(s,ai+AiTarget);
    std::vector<uint8_t> table(size_t(ThreatCount)*ThreatSize);
    if(s.readOnce(ai+AiThreats,table.data(),table.size())){
        std::vector<Threat> ts;
        for(uint32_t i=0;i<ThreatCount;++i){const uint8_t* r=table.data()+size_t(i)*ThreatSize;
#ifndef MUTANT_MULTITARGET_INUSE
            if(!(r[ThreatFlags]&ThreatInUse))continue;
#endif
            Threat t;t.slot=i;std::memcpy(&t.object,r,8);std::memcpy(&t.state,r+ThreatState,4);t.flags=r[ThreatFlags];t.more=r[ThreatFlags+1];
            std::memcpy(t.position.data(),r+ThreatPosition,24);ts.push_back(t);}
        m.threats=ts;}
    return m;
}
std::string describe(const Mind& m,uint64_t base,const std::vector<Target>& bodies){
    auto who=[&](uint64_t object)->std::string{
        if(!object)return "none";
        for(size_t i=0;i<bodies.size();++i)if(bodies[i].aiObject&&*bodies[i].aiObject==object)return "body"+std::to_string(i);
        return hex(object);};
    std::ostringstream o;
    o<<" entity "<<hex(m.entity)<<" component "<<opt(m.component)<<" componentvt "<<optAt(m.componentVtable,base)
     <<" owner "<<(m.owner?(*m.owner==m.entity?"entity":hex(*m.owner)):"unreadable")<<" dead "<<(m.ownerFlags?((*m.ownerFlags&DeadBit)?"yes":"no"):"unreadable")
     <<" ai50 "<<opt(m.ai)<<" ai80 "<<opt(m.aiAgain)<<" agree "<<(m.ai&&m.aiAgain?(m.agree()?"yes":"no"):"unreadable")<<" aivt "<<optAt(m.aiVtable,base)
     <<" ai170 "<<opt(m.aiObject)<<" faction "<<opt(m.faction)<<" findex "<<(m.factionIndex?std::to_string(*m.factionIndex):"unreadable")<<" hostileto "<<bytes(m.hostile)
     <<" alert "<<(m.alert?std::to_string(*m.alert):"unreadable")<<" wanted "<<(m.wanted?std::to_string(*m.wanted):"unreadable")
     <<" alertby "<<(m.alertBy?who(*m.alertBy):"unreadable")<<" target "<<(m.target?who(*m.target):"unreadable");
    o<<" threats ";
    if(!m.threats)o<<"unreadable";
    else{o<<m.threats->size()<<":";
        for(const auto& t:*m.threats)o<<" ["<<t.slot<<" "<<who(t.object)<<" state "<<t.state<<" f "<<hex(t.flags)<<"/"<<hex(t.more)<<((t.more&ThreatPerfect)?" perfect":"")
            <<" at "<<t.position[0]<<","<<t.position[1]<<","<<t.position[2]<<"]";}
    return o.str();
}
std::string hostile(const Mind& m,const Target& t){
    if(!m.hostile||!t.factionIndex)return "unreadable";
    if(*t.factionIndex<0||uint32_t(*t.factionIndex)>=FactionSlots)return "unreadable";
    return (*m.hostile)[size_t(*t.factionIndex)]?"yes":"no";
}
std::string refusal(const Gate& g){
#ifndef MUTANT_MULTITARGET_LAB
    if(!g.lab)return "lab only (puppet_probe and its command files)";
#endif
#ifndef MUTANT_MULTITARGET_THREAD
    if(!g.thread)return "not on the game thread";
#endif
    return "";
}
std::string refusal(const discovery::Sampler& s,uint64_t base,const Target& t,const std::vector<uint64_t>& current){
    (void)base;
#ifndef MUTANT_MULTITARGET_LISTED
    if(!t.entity||std::find(current.begin(),current.end(),t.entity)==current.end())return "the body is gone (run targetinfo again)";
#else
    (void)current;
#endif
#ifndef MUTANT_MULTITARGET_OBJECT
    if(!t.aiObject||!pointerLike(*t.aiObject))return "the body has no +0x170 object";
    if(!t.aiObjectVtable||!s.region(*t.aiObjectVtable,8,true))return "the body's +0x170 object has no vtable in the image";
#else
    (void)s;
#endif
    return "";
}
std::string refusal(const Mind& m,uint64_t base){
    if(!m.component||!*m.component)return "no AI component (far, or not realized)";
#ifndef MUTANT_MULTITARGET_DSCOMPONENT
    if(!m.componentVtable||(*m.componentVtable!=base+DsComponentVtable&&*m.componentVtable!=base+BaseComponentVtable))return "the component is not an AIIndividualComponent";
#endif
#ifndef MUTANT_MULTITARGET_OWNER
    if(!m.owner||*m.owner!=m.entity)return "the component's owner is not the member";
#endif
#ifndef MUTANT_MULTITARGET_DEAD
    if(!m.ownerFlags||(*m.ownerFlags&DeadBit))return "the member is dead";
#endif
#ifndef MUTANT_MULTITARGET_AGREE
    if(!m.agree())return "the two AI pointers differ";
#endif
#ifndef MUTANT_MULTITARGET_AI_VTABLE
    if(!m.aiVtable||*m.aiVtable!=base+AiVtable)return "the AI is not a DSAIIndividual";
#endif
    return "";
}
Outcome alertAll(const discovery::Sampler& s,uint64_t base,const Gate& g,const std::vector<Mind>& planned,const Target& body,
                 const std::vector<uint64_t>& current,const std::vector<Target>& bodies,const Alert& alert,const std::function<void(const std::string&)>& log){
    Outcome out;auto say=[&](const std::string& t){if(log)log("AITARGET "+t+"\n");};
    std::string why=refusal(g);
    if(why.empty()&&!alert)why="the AI call is unavailable";
    if(why.empty())why=refusal(s,base,body,current);
    if(!why.empty()){say("refused: "+why);out.refused=unsigned(planned.size());return out;}
    for(const auto& was:planned){
        Mind now=readMind(s,base,was.entity);
        std::string w=refusal(now,base);
#ifndef MUTANT_MULTITARGET_SAME
        if(w.empty()&&(now.component!=was.component||now.ai!=was.ai))w="the member's objects changed";
#endif
        if(!w.empty()){++out.refused;say("member "+hex(was.entity)+" refused: "+w);continue;}
        alert(*now.component,body.entity);++out.called;
        say("member "+hex(was.entity)+" called (hostile "+hostile(now,body)+") after:"+describe(readMind(s,base,was.entity),base,bodies));}
    return out;
}
namespace {
std::vector<std::string> words(const std::string& line){std::istringstream in(line);std::vector<std::string> w;for(std::string t;in>>t;)w.push_back(t);return w;}
std::optional<uint32_t> whole(const std::string& t,uint32_t lo,uint32_t hi){
    if(t.empty()||t.size()>9||t.find_first_not_of("0123456789")!=std::string::npos)return std::nullopt;
    const uint64_t v=std::stoull(t);if(v<lo||v>hi)return std::nullopt;return uint32_t(v);}
}
std::optional<uint32_t> parseInfo(const std::string& line,const std::string& stamp){
    auto w=words(line);
    if(stamp.empty()||w.empty()||w.back()!=stamp||w[0]!="targetinfo")return std::nullopt;
    if(w.size()==2)return DefaultBodies;
    if(w.size()!=3)return std::nullopt;
    return whole(w[1],0,MaxBodies);
}
std::optional<Ask> parseTarget(const std::string& line,const std::string& stamp){
    auto w=words(line);
    if(stamp.empty()||w.size()!=4||w[0]!="aitarget"||w[3]!=stamp)return std::nullopt;
    auto b=whole(w[2],0,MaxBodies);if(!b)return std::nullopt;
    if(w[1]=="last")return Ask{0,*b,true};
    auto g=whole(w[1],1,0xfffffff);if(!g)return std::nullopt;
    return Ask{*g,*b,false};
}
}
