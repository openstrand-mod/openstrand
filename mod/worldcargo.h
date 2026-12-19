#pragma once
// World cargo identity and creation suppression. Bytes of a GUID stay in record order, without UUID byte swapping.
#include "codepins.h"
#include "discovery.h"
#include <array>
#include <cstdint>
#include <set>
#include <string>
#include <vector>
namespace mod::worldcargo {
using Guid=std::array<uint8_t,16>;
inline std::string id(const Guid& g){
    bool any=false;std::string s="w";for(auto b:g){any=any||b;s+="0123456789abcdef"[b>>4];s+="0123456789abcdef"[b&15];}return any?s:std::string();
}
inline bool guid(const std::string& s,Guid& g){
    if(s.size()!=33||s[0]!='w')return false;
    Guid out{};for(size_t i=0;i<32;++i){char c=s[i+1];int n=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;if(n<0)return false;out[i/2]|=uint8_t(n<<((i%2)?0:4));}
    if(id(out).empty())return false;
    g=out;return true;
}
inline std::string generator(uint32_t uid,uint32_t seed){return uid?"g"+std::to_string(uid)+"."+std::to_string(seed):std::string();}
bool veto(bool on,const std::set<std::string>& claimed,const Guid&,uint32_t uid=0,uint32_t seed=0);
bool tag(Guid& record,const Guid& origin); // fake record write: same non-overwrite rule and readback as the native wrapper
struct GeneratorKey {uint32_t uid=0,seed=0;};
GeneratorKey generatorKey(const discovery::Sampler&,uint64_t manager,uint64_t job);
// Cache content is bound to a server endpoint and player credential digest; no credentials are written.
std::string scope(const std::string& endpoint,const std::string& credential);
std::string encode(const std::string& scope,const std::set<std::string>&);
bool decode(const std::string& text,const std::string& scope,std::set<std::string>&);
constexpr uint64_t CreateRva=0x2c470e0,GeneratorRva=0x3443810;
std::string verify(const discovery::Sampler&);
// The two entries' pins and the bytes a hook steals from each in the running build (the pin's own bytes there: whole
// instructions, 13 or more; empty when the pin has a wildcard).
const codepins::Pin& createPin();
const codepins::Pin& generatorPin();
// The game's carrier calls the mod makes itself: remove(carrier, record, slot type, 1, 0) and add(carrier, slot type, record, 1, 1)
// (the same arguments on both builds, the fifth on the stack), and the MULE take-baggage method bool(actor, record). Each is
// bound only when its first bytes are the running build's own (empty when so, else why not).
constexpr uint64_t CarrierRemoveRva=0x2c50150,CarrierAddRva=0x2c7dbd0,MuleTakeRva=0x2acc050;
std::string carrierCallsDiffer(const discovery::Sampler&);
std::string muleTakeDiffers(const discovery::Sampler&);
std::vector<uint8_t> stolen(const discovery::Sampler&,const codepins::Pin&);
void set(bool on,const std::set<std::string>&);
void install(discovery::Sampler&);
void uninstall();
bool installed();
// The address the creator's entry jumps to while the veto is installed (its own create function), else 0.
uint64_t createHook();
uint64_t denied();
}
