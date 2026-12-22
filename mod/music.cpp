#include "music.h"
#include <stdexcept>
namespace mod::music {
std::string Reader::text(uint64_t r) const {
    uint64_t at=0;uint16_t n=0;if(!r||!s_.read(r+TextBytes,&at,8)||!s_.read(r+TextLength,&n,2)||!at||!n||n>400)return {};
    std::string t(n,'\0');if(!s_.read(at,t.data(),n))return {};
    while(!t.empty()&&!t.back())t.pop_back();
    return t;}
std::vector<Track> Reader::tracks() const {
    std::vector<Track> out;uint64_t system=0,list=0;int32_t n=0;
    if(!s_.read(s_.base+SystemSlot,&system,8)||!system||!s_.read(system+SysTracks,&n,4)||!s_.read(system+SysTracks+8,&list,8)||n<=0||size_t(n)>TracksMost||!list)return out;
    // The races' songs, by their id.
    struct Song { uint64_t guid[2]{},sound=0; };std::vector<Song> songs;
    {uint64_t race=0,shared=0,all=0,at=0;int32_t m=0;if(s_.read(s_.base+RaceSlot,&race,8)&&race&&s_.read(race+RaceShared,&shared,8)&&shared&&s_.read(shared+RaceSongs,&all,8)&&all&&s_.read(all+SongCount,&m,4)&&s_.read(all+SongList,&at,8)&&at&&m>0&&size_t(m)<=TracksMost)
        for(int32_t i=0;i<m;++i){uint64_t r=0;Song x;if(s_.read(at+uint64_t(i)*8,&r,8)&&r&&s_.read(r+ResourceGuid,x.guid,16)&&s_.read(r+SongSound,&x.sound,8)&&x.sound)songs.push_back(x);}}
    for(int32_t i=0;i<n;++i){uint64_t r=0;if(!s_.read(list+uint64_t(i)*8,&r,8)||!r)continue;
        Track t;uint16_t seconds=0;uint64_t title=0,album=0,artist=0,race[2]{};if(!s_.read(r+TrackId,&t.id,4)||!s_.read(r+TrackSeconds,&seconds,2))continue;
        s_.read(r+TrackTitle,&title,8);s_.read(r+TrackAlbum,&album,8);if(album)s_.read(album+AlbumArtist,&artist,8);
        t.title=text(title);t.artist=text(artist);t.seconds=seconds;
        if(t.title.size()>1&&t.title.front()=='"'&&t.title.back()=='"')t.title=t.title.substr(1,t.title.size()-2);
        if(s_.read(r+TrackRace,race,16)&&(race[0]||race[1]))for(auto& s:songs)if(s.guid[0]==race[0]&&s.guid[1]==race[1])t.sound=s.sound;
        out.push_back(std::move(t));}
    return out;}
bool Deck::play(const Track& t,uint64_t now){
    if(!t.sound||!api_.play)return false;
    const uint64_t i=api_.play(t.sound,at_);if(!i)return false;
    stop(now);instance_=i;song_=t.id;since_=now;return true;}
void Deck::stop(uint64_t now,unsigned ms){
    if(instance_){api_.stop(instance_,ms);old_.push_back({instance_,now});}
    instance_=0;song_=0;}
void Deck::step(uint64_t now){
    if(instance_&&now>=since_+BeginMs&&!api_.playing(instance_)){old_.push_back({instance_,now});instance_=0;song_=0;}   // it is over
    for(auto i=old_.begin();i!=old_.end();)if(!api_.playing(i->instance)||now>=i->since+GiveUpMs){api_.destroy(i->instance);i=old_.erase(i);}else ++i;}
void Deck::hear(const std::array<double,3>& at){at_=at;if(instance_)api_.place(instance_,at);for(auto& o:old_)api_.place(o.instance,at);}
const codepins::Table& pins(){
    static const codepins::Table t={
        {"SoundManager create",Create,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x80,0x79,0x20,0x00,0x41,0x8b,0xd9}},
        {"SoundManager place",Place,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x60,0x80,0x79,0x20,0x00,0x49,0x8b,0xf9,0x48,0x8b,0xda,0x74,0x29}},
        {"SoundManager play",Play,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x80,0x79,0x20,0x00,0x48,0x8b,0xda,0x48,0x8b,0xf9,0x75,0x11}},
        {"SoundManager is playing",Playing,{0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x80,0x79,0x20,0x00,0x48,0x8b,0xfa,0x48,0x8b,0xf1,0x0f,0x84}},
        {"SoundManager destroy",Destroy,{0x40,0x53,0x48,0x83,0xec,0x20,0x48,0x8b,0xda,0x48,0x8b,0x12,0x48,0x85,0xd2,0x74,0x0c,0xe8,-1,-1,-1,-1}},
        {"SoundManager stop over",StopOver,{0x48,0x89,0x5c,0x24,0x08,0x57,0x48,0x83,0xec,0x20,0x80,0x79,0x20,0x00,0x48,0x8b,0xda,0x48,0x8b,0xf9,0x74,0x1f}},
    };
    return t;}
Api nativeApi(const discovery::Sampler& s){
#ifndef _WIN32
    (void)s;throw std::runtime_error("music needs the game (Windows)");
#else
    static codepins::Once once;if(auto why=once.verify(s,pins());!why.empty())throw std::runtime_error(why);
    const mod::ImageBase B=s.base;Api a;auto manager=[B]()->uint64_t{return *reinterpret_cast<uint64_t*>(B+ManagerSlot);};
    a.place=[B,manager](uint64_t i,const std::array<double,3>& at){const uint64_t m=manager();if(!m||!i)return;
        alignas(16) const float to[16]={1,0,0,0,0,1,0,0,0,0,1,0,float(at[0]),float(at[1]),float(at[2]),1};alignas(16) const float still[4]={0,0,0,0};
        reinterpret_cast<void(*)(uint64_t,uint64_t,const float*,const float*)>(B+Place)(m,i,to,still);};
    a.play=[B,manager,place=a.place](uint64_t sound,const std::array<double,3>& at)->uint64_t{const uint64_t m=manager();if(!m||!sound)return 0;
        const uint64_t i=reinterpret_cast<uint64_t(*)(uint64_t,uint64_t,uint64_t,uint32_t)>(B+Create)(m,0,sound,0);
        if(i){place(i,at);reinterpret_cast<void(*)(uint64_t,uint64_t)>(B+Play)(m,i);}
        return i;};
    a.playing=[B,manager](uint64_t i){const uint64_t m=manager();return m&&i&&(reinterpret_cast<uint64_t(*)(uint64_t,uint64_t)>(B+Playing)(m,i)&0xff)!=0;};
    a.stop=[B,manager](uint64_t i,unsigned ms){if(const uint64_t m=manager();m&&i)reinterpret_cast<void(*)(uint64_t,uint64_t,int)>(B+StopOver)(m,i,int(ms));};
    a.destroy=[B,manager](uint64_t i){if(const uint64_t m=manager();m&&i)reinterpret_cast<void(*)(uint64_t,uint64_t*)>(B+Destroy)(m,&i);};
    return a;
#endif
}
}
