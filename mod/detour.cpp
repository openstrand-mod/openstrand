#include "detour.h"
#include "image.h"
#include <cstring>
namespace mod::detour {
std::vector<uint8_t> trampoline(const Spec& s,uint64_t site){
    using codepatch::Jump;
    if(s.form==Jump::Rel5||s.form==Jump::Call5||s.expect.size()<codepatch::size(s.form))return {};
    auto back=codepatch::jump(Jump::Ind14,0,site+s.expect.size());
    if(back.empty())return {};
    std::vector<uint8_t> out(s.expect);out.insert(out.end(),back.begin(),back.end());return out;}
Spec forBuild(const Spec& s,const mod::image::Map* m){
    Spec out=s;
#ifndef MUTANT_DETOUR_IGNORE_BUILD
    if(m&&m->name)for(const auto& b:s.builds)if(b.build&&std::strcmp(b.build,m->name)==0){out.expect=b.expect;break;}
#endif
    return out;}
bool install(codepatch::Group& group,codepatch::Memory& memory,codepatch::Arena& arena,mod::ImageBase base,const Spec& pinned,uint64_t hook,uint64_t& entry,std::string& why){
    const Spec s=forBuild(pinned,base.map());
    const uint64_t site=base+s.rva;entry=0;
    auto tramp=trampoline(s,site);
    if(tramp.empty()){why=std::string(s.name)+": no detour form fits its bytes";return false;}
    std::vector<uint8_t> got(s.expect.size());
    if(!memory.read(site,got.data(),got.size())){why=std::string(s.name)+": the game's code is unreadable";return false;}
    if(got!=s.expect){why=std::string(s.name)+": differs from the pinned build";return false;}
    auto jump=codepatch::jump(s.form,site,hook,s.expect.size());
    if(jump.empty()){why=std::string(s.name)+": the jump does not fit";return false;}
    uint8_t* piece=arena.put(tramp);
    if(!piece){why=std::string(s.name)+": no executable piece near the game";return false;}
    if(!group.apply({codepatch::code(s.name,site,jump,s.expect)},why))return false;
    entry=reinterpret_cast<uint64_t>(piece);return true;}
}
