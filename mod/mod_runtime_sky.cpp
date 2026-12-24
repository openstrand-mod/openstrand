// The game's songs, for a job and for the lab (music.h).
#include "runtime.h"
#include "../common/utf8.h"
#include "runtime_headers.h"
#include "creator.h"
#include "scenejob.h"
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
        // The light the job plays in, until it is over; and the one he looks at while he builds.
        if(jobGlue){if(const auto l=jobGlue->takeLight()){const auto* k=mod::lightkinds::find(l->to);holdLight(k?k->light:mod::lightkinds::Light{},l->seconds,("the job: "+l->to).c_str());lightOfJob=k!=nullptr;}
            using S=mod::jobs::State;const auto st=jobGlue->runner()?jobGlue->runner()->state():S::Abandoned;
            if(lightOfJob&&st!=S::Running&&st!=S::Suspended&&st!=S::Held){lightOfJob=false;holdLight({},mod::jobs::LightOver,"the run is over");}}
        // While he builds, the light the job begins in; while he looks through the lights, the one he looks at.
        {std::string want;if(flyEditing&&flyHand&&editor&&!lightOfJob){if(editor->showsAll()||!editor->shownNow().empty())want=mod::scenejob::lightAt(editor->draft(),"");   // "Show it as it will be" off: he builds by daylight
            if(flyHand->open()){const auto l=flyHand->cards();if(flyHand->card()<l.size()&&l[flyHand->card()]->id.rfind("do:light ",0)==0)want=l[flyHand->card()]->id.substr(9);}}
         const auto* k=mod::lightkinds::find(want);if(!k)want.clear();
         if(want!=lightCard){lightCard=want;if(!lightOfJob)holdLight(k?k->light:mod::lightkinds::Light{},.7,"building");}}
        if(worldLight&&(lightOfJob||!lightCard.empty()))worldLight->keep(mod::nowUs());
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
    // The light of the world from now on, over so many seconds; Light{} is the game's own again.
    bool Runtime::holdLight(const mod::worldlight::Light& l,double seconds,const char* why){
        if(!worldLight&&!worldLightNoted&&sampler)try{worldLight.emplace(*sampler,mod::worldlight::nativeApi(*sampler));}catch(const std::exception& e){worldLightNoted=true;note((std::string("LIGHT unavailable: ")+e.what()+"\n").c_str());}
        if(!worldLight)return false;
        if((l.day!=1||l.ground!=1||l.there>0||l.tint!=mod::worldlight::Light{}.tint)&&!mod::ambience::installed()){std::string no;if(!mod::ambience::install(*sampler,[]{const auto n=mod::worldlight::now();return mod::ambience::Share{n.day,n.ground,{n.tint[0],n.tint[1],n.tint[2]},n.height,n.side,n.there};},no))noteLimited("ambience",600000,"LIGHT the sun and the sky stay as they are: "+no);else note("LIGHT the day's light can be taken\n");}
        const bool ok=worldLight->show(l,seconds,mod::nowUs());std::ostringstream o;
        o<<"LIGHT stops "<<l.stops<<" day "<<l.day<<" ground "<<l.ground<<" of "<<l.tint[0]<<" "<<l.tint[1]<<" "<<l.tint[2]<<" film "<<l.film[0]<<" "<<l.film[1]<<" "<<l.film[2]<<" over "<<l.over<<" sun "<<l.height<<" "<<l.side<<" by "<<l.there<<" in "<<seconds<<" s ("<<why<<")"<<(ok?"":": the game has no list yet")<<", put in "<<worldLight->added<<" time(s)\n";
        note(o.str().c_str());return ok;}
    // The lab's line (puppet.environment): `sky music list`, `sky music play ID`, `sky music stop`, `sky time HOUR`, `sky time back`, `sky time`.
    void Runtime::environmentLine(const std::string& text){
        std::istringstream in(text);std::vector<std::string> w;for(std::string x;in>>x;)w.push_back(x);
        if(!w.empty()&&w[0]=="time"){
            if(w.size()>1)holdDaylight(w[1]=="back"?std::nullopt:std::optional<float>(float(std::atof(w[1].c_str()))),"the lab");
            else if(const auto c=sampler?mod::daylight::read(*sampler):std::nullopt){std::ostringstream o;o<<"DAYLIGHT hour "<<c->clock.hour<<" day "<<c->clock.day<<" runs "<<int(c->clock.runs)<<" paused "<<int(c->clock.paused)<<" left "<<c->clock.left<<"\n";note(o.str().c_str());}
            else note("DAYLIGHT not readable\n");
            return;}
        // `sky light NAME [SECONDS]`, `sky light own [SECONDS]`, `sky light raw STOPS DAY GROUND R G B [FILM-R G B OVER [SECONDS [SUN-HEIGHT SIDE]]]`, `sky light parts MASK`
        // (ambience.h Part: only these of the world's own lights; 0 all)
        if(w.size()>1&&w[0]=="light"){
            const auto num=[&](size_t i,double d){return i<w.size()?std::atof(w[i].c_str()):d;};mod::worldlight::Light l;
            if(w[1]=="raw"){l.stops=float(num(2,0));l.day=float(num(3,1));l.ground=float(num(4,1));for(size_t i=0;i<3;++i){l.tint[i]=float(num(5+i,1));l.film[i]=float(num(8+i,1));}l.over=float(num(11,0));if(w.size()>13){l.height=float(num(13,30));l.side=float(num(14,-160));l.there=1;}holdLight(l,num(12,0),"the lab");return;}
            if(w[1]=="parts"){mod::ambience::parts(uint16_t(num(2,0)));note(("LIGHT parts "+std::to_string(int(num(2,0)))+"\n").c_str());return;}
            if(const auto* k=mod::lightkinds::find(w[1]))l=k->light;else if(w[1]!="own"){note("LIGHT unknown name\n");return;}
            holdLight(l,num(2,2),"the lab");return;}
        if(w.size()>1&&w[0]=="say"){   // `sky say WORD`: a line in the game's message feed and its caption, `_` for a space: which letters its fonts have
            std::string t=w[1];std::replace(t.begin(),t.end(),'_',' ');jobSay(t);sayCaption=unicode::units(t);sayUntil=mod::nowMs()+5000;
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
