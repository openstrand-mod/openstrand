#include "gamefile.h"
#include "arenaload.h"
#include <cstring>
#include <map>
#include <memory>
#include <stdexcept>
namespace mod::gamefile {
bool parseUuid(const std::string& s,Uuid& out){
    if(s.size()!=32)return false;
    auto digit=[](char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;};
    for(size_t i=0;i<16;++i){const int a=digit(s[2*i]),b=digit(s[2*i+1]);if(a<0||b<0)return false;out[i]=uint8_t(a*16+b);}
    return true;}
bool goodLocation(const std::string& s){
    return !s.empty()&&s.size()<MaxLocation&&s.find('/')!=std::string::npos&&s.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_/.-")==std::string::npos;}
#ifndef _WIN32
Files native(const discovery::Sampler&){throw std::runtime_error("the game's files need the game (Windows)");}
#else
namespace {
// Mod-owned and never freed: a handle cell and the Location as an engine String per file; the engine keeps a counted
// reference on the text (humanload.cpp does the same), and a file asked for again takes the same block.
struct Block {uint64_t cell;uint64_t handle[2];struct {const char* text;uint32_t hash,pad;} key;struct {uint32_t count,hash,length,capacity;char text[MaxLocation];} string;Uuid uuid;uint64_t manager;bool used,lost;};   // lost: its reference belongs to a manager that is gone, and is left alone for good
struct Ref {bool readable=false;uint64_t entry=0,word=0,object=0;uint8_t flags=0;};
}
Files native(const discovery::Sampler& s){
    namespace al=arenaload;const auto stream=al::native(s.base);const auto* sp=&s;auto blocks=std::make_shared<std::map<std::string,Block*>>();
    auto q=[sp](uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&sp->read(a,&v,8);};
    auto reference=[q](const Block* b){Ref r;uint64_t h=0;
        if(!q(reinterpret_cast<uint64_t>(&b->cell),h)||!h||!q(h,r.entry)||!q(h+8,r.word))return r;
        r.flags=uint8_t(r.word>>52);r.readable=!r.entry||q(r.entry+al::EntryObject,r.object);return r;};
    Files f;
    f.open=[sp,stream,blocks,reference](const std::string& location,const Uuid& uuid,std::string& why)->uint64_t{
        const uint64_t M=al::streamingManager(*sp,why);if(!M)return 0;
        if(!goodLocation(location)){why="not a file's Location";return 0;}
        auto& b=(*blocks)[location+'#'+std::string(reinterpret_cast<const char*>(uuid.data()),uuid.size())];   // several of one file: each its own reference (live pk1: only the first of three sounds came)
        if(!b||b->lost){b=new Block{};b->string.count=0x10000000;b->string.hash=0xffffffff;b->string.length=uint32_t(location.size());b->string.capacity=uint32_t(MaxLocation);
            std::memcpy(b->string.text,location.data(),location.size());b->key.text=b->string.text;b->key.hash=0xffffffff;b->cell=reinterpret_cast<uint64_t>(&b->handle[0]);}
        if(b->used){why="its file is asked for already";return 0;}
        const Ref clean=reference(b);if(!clean.readable||clean.entry){why="the mod's reference is not clean";return 0;}
        b->uuid=uuid;b->manager=M;
        stream.link(reinterpret_cast<uint64_t>(&b->cell),reinterpret_cast<uint64_t>(&b->key),uuid);
        const Ref r=reference(b);Uuid u{};
        if(!r.readable||!r.entry||!sp->read(r.entry+al::EntryUuid,u.data(),16)||u!=uuid||(r.word&0xfffffffffffffull)!=M){
            if(r.readable&&r.entry)stream.unlink(reinterpret_cast<uint64_t>(&b->cell));
            why="the game has no such file";return 0;}
        b->used=true;stream.request(reinterpret_cast<uint64_t>(&b->cell),8);
        return reinterpret_cast<uint64_t>(b);};
    f.object=[sp,reference](uint64_t file,std::string& why)->uint64_t{
        const auto* b=reinterpret_cast<const Block*>(file);const Ref r=reference(b);Uuid u{};
        if(!r.readable||!r.entry||!sp->read(r.entry+al::EntryUuid,u.data(),16)||u!=b->uuid){why="its reference no longer names the file";return 0;}
        return (r.flags&0x80)?r.object:0;};
    f.close=[sp,stream,reference](uint64_t file){
        auto* b=reinterpret_cast<Block*>(file);std::string why;const uint64_t M=al::streamingManager(*sp,why);const Ref r=reference(b);
        if(!M||M!=b->manager||!r.readable||!r.entry){b->lost=true;return;}   // another manager, or shutting down: left alone
        stream.request(reinterpret_cast<uint64_t>(&b->cell),0);stream.unlink(reinterpret_cast<uint64_t>(&b->cell));b->used=false;};
    return f;}
#endif
}
