// The game's songs, for a job and for the lab (music.h).
#include "runtime.h"
#include "../common/utf8.h"
#include "runtime_headers.h"
#include "creator.h"
#include "music.h"
#include "mule_goal.h"
#include <algorithm>
#include <sstream>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    bool Runtime::musicReady(){
        if(!musicApi&&!musicNoted&&sampler)try{musicApi=mod::music::nativeApi(*sampler);}catch(const std::exception& e){musicNoted=true;note((std::string("MUSIC unavailable: ")+e.what()+"\n").c_str());}
        if(musicApi&&!musicDeck)musicDeck.emplace(*musicApi);
        return musicApi.has_value();}
    bool Runtime::liveWriteReady(){
        if(!liveWrite)try{auto writable=mod::mulegoal::nativeWritable();auto poke=mod::mulegoal::nativePoke();
            liveWrite=[writable,poke](uint64_t a,const void* from,size_t n){if(!writable(a,n))return false;poke(a,from,n);return true;};}catch(const std::exception& e){noteLimited("live-write",60000,std::string("WRITE unavailable: ")+e.what());}
        return bool(liveWrite);}
    // The songs this game has, for Strandbox (creator.h). true: other ones than before, so the hand has to be made again.
    bool Runtime::flySongs(){
        if(!sampler||!musicReady())return false;
        musicTracks=mod::music::Reader(*sampler).tracks();std::vector<mod::creator::Song> v;
        for(auto& t:musicTracks)if(t.sound&&t.id&&t.id<=mod::jobs::SongMax)v.push_back({t.id,t.title,t.artist,t.seconds});
        std::stable_sort(v.begin(),v.end(),[](auto& a,auto& b){return a.artist!=b.artist?a.artist<b.artist:a.title<b.title;});
        return mod::creator::songs(std::move(v));}
    // One of them, by its number, with its name on the screen; 0 silence. why: whose it is, for the log.
    void Runtime::playSong(unsigned id,const char* why,uint64_t now){
        if(!musicReady())return;
        if(!id){if(musicDeck->song())note((std::string("MUSIC silence (")+why+")\n").c_str());musicDeck->stop(now);songTold=0;return;}
        musicTracks=mod::music::Reader(*sampler).tracks();
        for(auto& t:musicTracks)if(t.id==id){const bool ok=musicDeck->play(t,now);note(("MUSIC "+std::to_string(id)+" "+t.title+", "+t.artist+" ("+why+")"+(ok?"\n":": it cannot be played here\n")).c_str());if(ok){songNow={true,t.title,t.artist};songTold=now;}return;}
        note(("MUSIC "+std::to_string(id)+" is not a song of this game ("+why+")\n").c_str());}
    void Runtime::tickSky(uint64_t now){
        if(daylight.held()&&sampler&&liveWriteReady())daylight.step(*sampler,liveWrite);
        // What the job plays; it ends with the run, and with a finished one a little later.
        if(jobGlue){if(const auto s=jobGlue->takeSong()){playSong(*s,"the job",now);songOfJob=*s!=0;songEnds=0;}
            using S=mod::jobs::State;const auto st=jobGlue->runner()?jobGlue->runner()->state():S::Abandoned;const bool on=st==S::Running||st==S::Suspended||st==S::Held;
            if(songOfJob&&!on&&!songEnds)songEnds=now+(st==S::Finished?15000:1);
            if(songOfJob&&songEnds&&now>=songEnds){songOfJob=false;songEnds=0;playSong(0,"the run is over",now);}}
        // Heard while he looks through them, and for a moment after he gave one a place.
        const bool looks=flyEditing&&flyHand&&flyHand->open();unsigned card=0;if(looks){const auto l=flyHand->cards();if(flyHand->card()<l.size()&&l[flyHand->card()]->id.rfind("song:",0)==0)card=unsigned(std::atoi(l[flyHand->card()]->id.c_str()+5));}
        if(card!=songCard){songCard=card;songCardAt=now;}
        if(card&&now>=songCardAt+450&&(!musicDeck||musicDeck->song()!=card||!songTried)){songTried=now;playSong(card,"to listen to it",now);songCardAt=now+3600000;}
        else if(songTried&&!songOfJob&&(!flyEditing||(!card&&now>=songTried+12000)||(looks&&!card&&now>=songCardAt+450))){songTried=0;playSong(0,"listened to",now);}
        if(!musicDeck)return;
        if(musicDeck->song()){const auto a=anchorNow();if(flyEditing||a.entity)musicDeck->hear(flyEditing?flycamView.at:a.pose.position);}
        if(now>=musicAt+250){musicAt=now;const auto was=musicDeck->song();musicDeck->step(now);if(was&&!musicDeck->song())note(("MUSIC "+std::to_string(was)+" is over\n").c_str());}
    }
    // The time of day held at an hour, or given back (daylight.h). why: whose wish it is, for the log.
    bool Runtime::holdDaylight(std::optional<float> hour,const char* why){
        if(!sampler||!liveWriteReady())return false;
        bool ok=false;if(hour)ok=daylight.at(*sampler,liveWrite,*hour);else ok=daylight.back(*sampler,liveWrite);
        const auto now=mod::daylight::read(*sampler);std::ostringstream o;
        o<<"DAYLIGHT "<<(hour?"held at "+std::to_string(*hour):std::string("given back"))<<" ("<<why<<")"<<(ok?"":": not done");
        if(now)o<<", now "<<now->clock.hour<<" day "<<now->clock.day<<" runs "<<int(now->clock.runs)<<" paused "<<int(now->clock.paused);o<<"\n";note(o.str().c_str());return ok;}
    // The lab's line (puppet.environment): `sky music list`, `sky music play ID`, `sky music stop`, `sky time HOUR`, `sky time back`, `sky time`.
    void Runtime::environmentLine(const std::string& text){
        std::istringstream in(text);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
        if(!w.empty()&&w[0]=="time"){
            if(w.size()>1)holdDaylight(w[1]=="back"?std::nullopt:std::optional<float>(float(std::atof(w[1].c_str()))),"the lab");
            else if(const auto c=sampler?mod::daylight::read(*sampler):std::nullopt){std::ostringstream o;o<<"DAYLIGHT hour "<<c->clock.hour<<" day "<<c->clock.day<<" runs "<<int(c->clock.runs)<<" paused "<<int(c->clock.paused)<<" left "<<c->clock.left<<"\n";note(o.str().c_str());}
            else note("DAYLIGHT not readable\n");
            return;}
        if(w.size()>1&&w[0]=="say"){   // `sky say WORD`: a line in the game's message feed and its caption, `_` for a space: which letters its fonts have
            std::string t=w[1];std::replace(t.begin(),t.end(),'_',' ');noticeTest=true;testLines.push_back(unicode::units(t));jobTelop(mod::nowMs(),unicode::units(t));
            note(("SAY "+t+"\n").c_str());return;}
        if(w.size()<2||w[0]!="music"||!musicReady()){note("MUSIC unknown line, or no music here\n");return;}
        if(w[1]=="play"&&w.size()>2)playSong(unsigned(std::atoi(w[2].c_str())),"asked for",mod::nowMs());
        else if(w[1]=="stop")playSong(0,"asked for",mod::nowMs());
        else{flySongs();for(auto& t:musicTracks)note(("MUSIC track "+std::to_string(t.id)+(t.sound?"":" no sound")+" "+std::to_string(t.seconds)+" s: "+t.title+" / "+t.artist+"\n").c_str());}
        note(("MUSIC "+std::to_string(mod::creator::songs().size())+" song(s), playing "+std::to_string(musicDeck->song())+"\n").c_str());
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
