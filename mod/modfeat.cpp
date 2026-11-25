// The reloadable feature module (lab builds; docs/design/hot-reload.md): the lab-command layer the resident mod loads
// with `reload` and replaces in a running game without a restart. Its verbs all start with `feat` (puppet.cargo):
//   feat ver                         its build and generation, and Greeting (edit it to see a reload take effect)
//   feat after SECONDS VERB ARGS..   posts the lab command VERB ARGS (puppet.cargo) once, SECONDS from now
//   feat every SECONDS COUNT VERB..  posts it COUNT times, one every SECONDS (the first one now)
//   feat timers | feat cancel ID|all the timers waiting; drop one or all
//   feat peek RVA N                  N (1..64) bytes of the game image at RVA (hex), as hex
//   feat patch RVA EXPECT NEW        the bytes NEW (hex) at RVA through the resident's patch table, only where the game
//                                    has EXPECT; put back by the resident when this module goes. feat unpatch ID
// Timers survive a reload: they are parked with the resident (kind "timer", schema 1) and claimed by the next module.
// Rules for code here: modfeat_abi.h (no threads, no game callbacks except through host->patch, nothing parked that
// points into this module).
#include "modfeat_abi.h"
#include <cstdio>
#include <cstring>
#include <exception>
#include <sstream>
#include <string>
#include <vector>
#ifndef MODFEAT_BUILD
#define MODFEAT_BUILD "dev"
#endif
namespace {
// The live reload check edits this line, rebuilds and reloads: `feat ver` must then show the new text.
constexpr const char* Greeting="feature module ready";
constexpr uint32_t TimerSchema=1,StateSchema=1;
constexpr size_t MaxTimers=64,MaxCommand=200;
constexpr unsigned PostsPerTick=2;
struct Timer {uint64_t id=0,due=0,interval=0;uint64_t left=0;std::string command;};
const modfeat_host* host=nullptr;
std::vector<Timer> timers;
uint64_t nextId=1;
void say(const std::string& s){if(host)host->log(host->ctx,("FEAT "+s).c_str());}
uint64_t now(){return host->now_ms(host->ctx);}
bool hexBytes(const std::string& t,std::vector<uint8_t>& out){
    if(t.empty()||t.size()%2||t.size()>128||t.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)return false;
    out.clear();
    for(size_t i=0;i<t.size();i+=2)out.push_back(uint8_t(std::stoul(t.substr(i,2),nullptr,16)));
    return true;
}
std::string hexOf(const uint8_t* b,size_t n){std::string s;char x[3];for(size_t i=0;i<n;++i){std::snprintf(x,sizeof x,"%02x",b[i]);s+=x;}return s;}
bool number(const std::string& t,uint64_t& v,int base=10){
    if(t.empty()||t.size()>16){return false;}
    char* end=nullptr;v=std::strtoull(t.c_str(),&end,base);return end&&*end==0;}
std::string rest(std::istringstream& in){std::string w,out;while(in>>w){if(!out.empty())out+=' ';out+=w;}return out;}
bool printable(const std::string& s){for(char c:s)if(c<0x20||c>0x7e)return false;return true;}
int schedule(uint64_t secs,uint64_t count,const std::string& command){
    if(command.empty()||command.size()>MaxCommand||!printable(command)){say("timer refused: no command, or longer than 200");return -1;}
    if(!count||count>1000||secs>86400){say("timer refused: COUNT 1..1000, SECONDS 0..86400");return -1;}
    if(timers.size()>=MaxTimers){say("timer refused: 64 timers wait already");return -1;}
    Timer t;t.id=nextId++;t.interval=secs*1000;t.due=now()+(count>1?0:t.interval);t.left=count;t.command=command;
    timers.push_back(t);
    say("timer "+std::to_string(t.id)+" set: `"+command+"` x"+std::to_string(count)+" every "+std::to_string(secs)+" s");
    return 1;
}
int run(const std::string& line){
    std::istringstream in(line);std::string verb,sub;in>>verb;
    if(verb!="feat")return 0;
    in>>sub;
    if(sub=="ver"){
        say(std::string("ver build ")+MODFEAT_BUILD+" generation "+std::to_string(host->generation)+": "+Greeting);return 1;}
    if(sub=="after"||sub=="every"){
        std::string s,c;uint64_t secs=0,count=1;in>>s;
        if(!number(s,secs)){say("usage: feat after SECONDS VERB ARGS.. | feat every SECONDS COUNT VERB ARGS..");return -1;}
        if(sub=="every"){in>>c;if(!number(c,count)){say("usage: feat every SECONDS COUNT VERB ARGS..");return -1;}}
        return schedule(secs,count,rest(in));
    }
    if(sub=="timers"){
        say("timers "+std::to_string(timers.size()));
        const uint64_t t=now();
        for(const auto& x:timers)say("timer "+std::to_string(x.id)+" in "+std::to_string(x.due>t?(x.due-t)/1000:0)+" s, "+
                                     std::to_string(x.left)+" left: `"+x.command+"`");
        return 1;
    }
    if(sub=="cancel"){
        std::string w;in>>w;uint64_t id=0;
        if(w=="all"){say("cancelled "+std::to_string(timers.size())+" timer(s)");timers.clear();return 1;}
        if(!number(w,id)){say("usage: feat cancel ID|all");return -1;}
        for(auto it=timers.begin();it!=timers.end();++it)if(it->id==id){timers.erase(it);say("cancelled timer "+w);return 1;}
        say("no timer "+w);return -1;
    }
    if(sub=="peek"){
        std::string r,n;uint64_t rva=0,len=0;in>>r>>n;
        if(!number(r,rva,16)||!number(n,len)||!len||len>64){say("usage: feat peek RVA(hex) N(1..64)");return -1;}
        uint8_t b[64];
        if(!host->read(host->ctx,host->image_base+rva,b,len)){say("peek "+r+" unreadable");return -1;}
        say("peek "+r+" "+hexOf(b,size_t(len)));return 1;
    }
    if(sub=="patch"){
        std::string r,e,n;uint64_t rva=0;std::vector<uint8_t> expect,bytes;in>>r>>e>>n;
        if(!number(r,rva,16)||!hexBytes(e,expect)||!hexBytes(n,bytes)||expect.size()!=bytes.size()){
            say("usage: feat patch RVA(hex) EXPECT(hex) NEW(hex), the same length");return -1;}
        const uint32_t id=host->patch(host->ctx,"feat patch",host->image_base+rva,bytes.data(),uint32_t(bytes.size()),expect.data());
        if(!id)return -1;
        say("patch "+std::to_string(id)+" at "+r+": "+e+" -> "+n);return 1;
    }
    if(sub=="unpatch"){
        std::string w;uint64_t id=0;in>>w;
        if(!number(w,id)||!host->unpatch(host->ctx,uint32_t(id))){say("unpatch "+w+" refused");return -1;}
        say("unpatched "+w);return 1;
    }
#ifdef MODFEAT_TEST
    // The game-free host test (hotload_host_test.cpp): an absolute jump into this module's own code at ADDRESS.
    if(sub=="hook"){
        std::string a;uint64_t at=0;in>>a;if(!number(a,at,16))return -1;
        uint8_t b[14]={0xFF,0x25,0,0,0,0};const uint64_t target=reinterpret_cast<uint64_t>(&run);std::memcpy(b+6,&target,8);
        const uint32_t id=host->patch(host->ctx,"feat hook",at,b,sizeof b,nullptr);
        if(!id)return -1;
        say("hook "+std::to_string(id));return 1;
    }
#endif
    say("unknown: "+line);
    return -1;
}
void claimTimers(){
    host->claim(host->ctx,"state",StateSchema,[](void*,uint64_t,const uint64_t* w,const char*){if(w[0]>nextId)nextId=w[0];},nullptr);
    host->claim(host->ctx,"timer",TimerSchema,[](void*,uint64_t key,const uint64_t* w,const char* text){
        Timer t;t.id=key;t.due=w[0];t.interval=w[1];t.left=w[2];t.command=text?text:"";
        if(t.id>=nextId)nextId=t.id+1;
        if(t.left&&!t.command.empty())timers.push_back(t);},nullptr);
}
}
extern "C" {
MODFEAT_API const modfeat_info* modfeat_describe(void) {
#ifdef MODFEAT_TEST_BAD_ABI   // hotload_host_test.cpp: a build of another ABI
    static const modfeat_info info{sizeof(modfeat_info),MODFEAT_ABI+98,"labfeat",MODFEAT_BUILD};
#else
    static const modfeat_info info{sizeof(modfeat_info),MODFEAT_ABI,"labfeat",MODFEAT_BUILD};
#endif
    return &info;
}
MODFEAT_API int modfeat_attach(const modfeat_host* h) {
    try {
        if(!h||h->size!=sizeof(modfeat_host)||h->abi!=MODFEAT_ABI)return 0;
#ifdef MODFEAT_TEST_NOATTACH   // hotload_host_test.cpp: a module that refuses to attach (and so holds nothing)
        return 0;
#endif
        host=h;timers.clear();nextId=1;
        claimTimers();
        say(std::string("labfeat attached: build ")+MODFEAT_BUILD+", generation "+std::to_string(h->generation)+", "+
            std::to_string(timers.size())+" timer(s) taken over");
        return 1;
    } catch(...) {host=nullptr;timers.clear();return 0;}
}
MODFEAT_API int modfeat_command(const char* line) {
    try {return host&&line?run(line):0;} catch(...) {return -1;}
}
MODFEAT_API void modfeat_tick(uint64_t t) {
    try {
        if(!host)return;
        unsigned posted=0;
        for(auto it=timers.begin();it!=timers.end()&&posted<PostsPerTick;){
            if(it->due>t){++it;continue;}
            if(!host->post(host->ctx,"puppet.cargo",it->command.c_str())){say("timer "+std::to_string(it->id)+" waits: the command queue is full");break;}
            ++posted;--it->left;
            say("timer "+std::to_string(it->id)+" posted `"+it->command+"`, "+std::to_string(it->left)+" left");
            if(!it->left){it=timers.erase(it);continue;}
            it->due=t+it->interval;++it;
        }
    } catch(...) {}
}
MODFEAT_API int modfeat_quiesce(void) {return 1;}   // nothing in flight between two calls
MODFEAT_API int modfeat_detach(void) {
    try {
        if(!host)return 1;
        const uint64_t s[4]={nextId,0,0,0};
        int ok=host->park(host->ctx,"state",StateSchema,0,s,"");
        for(const auto& t:timers){const uint64_t w[4]={t.due,t.interval,t.left,0};ok&=host->park(host->ctx,"timer",TimerSchema,t.id,w,t.command.c_str());}
        if(!ok){   // not all parked: take back what was, and run on (the resident keeps this module)
            auto drop=[](void*,uint64_t,const uint64_t*,const char*){};
            host->claim(host->ctx,"state",StateSchema,drop,nullptr);host->claim(host->ctx,"timer",TimerSchema,drop,nullptr);
            say("labfeat cannot detach: the hand-over refused a timer");return 0;}
        say("labfeat detached: "+std::to_string(timers.size())+" timer(s) parked");
        timers.clear();host=nullptr;
        return 1;
    } catch(...) {return 0;}
}
}
