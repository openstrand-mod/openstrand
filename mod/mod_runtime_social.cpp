#include "join.h"
#include "codepins.h"
#include "labpins.h"
#include "image.h"
#include "runtime.h"
#include "../common/utf8.h"
#include "lostcargo.h"
#include "othervehicles.h"
#include "gamelayout.h"
#include "rideprompt.h"
#include "../core/api.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    std::optional<mod::grouppings::Aim> Runtime::aimNow(const std::array<double,3>& porter,std::string& why){
        mod::hudmarkers::Camera c;
#ifndef MOD_FAKE_NETWORK
        if(!mod::hudmarkers::camera(c)){why="no camera read (HUD markers not on, or its camera call not found)";return std::nullopt;}
#else
        if(!fakeCamera){why="no camera read";return std::nullopt;}
        c=*fakeCamera;
#endif
        auto a=mod::grouppings::aim(c.at,c.rot,porter);
        if(!a){std::ostringstream o;o<<"the camera at "<<c.at[0]<<","<<c.at[1]<<","<<c.at[2]<<" does not look at the porter";why=o.str();}
        return a;
    }
    bool Runtime::groupLikesReady(){
#ifndef MOD_FAKE_NETWORK
        if(!likesTried){
            auto* sp=&*sampler;if(!likesJob.ready([sp]{return mod::likes::nativeApi(*sp);}))return false;
            likesTried=true;
            try{likesApi=likesJob.job.get();note("LIKE on (group play), key L\n");}
            catch(const std::exception& e){note((std::string("LIKE unavailable: ")+e.what()+"\n").c_str());health.refuse("group_pings","cannot give likes here (the game's like function differs); pings still work",mod::nowMs());}}
#else
        if(!likesApi){mod::likes::Api a;a.give=[](uint32_t n){return n==1;};likesApi=a;}   // the fake world: a like is counted
#endif
        return likesApi.has_value();
    }
    void Runtime::tickGroupPings(uint64_t now){
        if(!config.groupPings||!crowd)return;
        auto& client=crowd->client();
        if(!groupPingsNoted){groupPingsNoted=true;groupSerials=mod::grouppings::Serials(uint32_t(nonce()));
            note("PINGS on (group play): B pings where this porter stands, B held (0.5 s) where the player looks, L likes the nearest player within 25 m\n");}
        const bool play=cache.available&&!cache.gated&&!inEvent;
        // The game's likes are found in the background as soon as this porter is in play, not when the first like
        // arrives: that like would be dropped while the search runs, and with no other like nothing collected the result.
        const bool likesReady=play&&groupLikesReady();
        std::optional<std::array<double,3>> here;if(cache.available)here=cache.local.position;   // the core's State axes (y up)
        auto game=[](const std::array<double,3>& a){return std::array<double,3>{a[0],a[2],a[1]};};   // -> game axes (z up)
        auto named=[](const ds::broadcast::SignalNews& n){return n.name.empty()?"player "+std::to_string(n.source):n.name;};
        for(auto& n:takeGroupSignals(SignalQueue::Pings)){
            const std::string name=named(n);
            if(n.kind==ds::broadcast::SignalKind::Ping){
                if(!groupPings.take(n.source,n.serial,game(n.place),now))continue;
                ++groupPingsShown;double d=-1;
                if(here){d=0;for(int i=0;i<3;++i)d+=(n.place[i]-(*here)[i])*(n.place[i]-(*here)[i]);d=std::sqrt(d);}
                std::ostringstream o;o<<"PING from "<<name<<" at "<<n.place[0]<<","<<n.place[1]<<","<<n.place[2]<<" ("<<long(std::lround(d))<<" m)\n";note(o.str().c_str());
                pingLines.emplace_back(mod::grouppings::pingLine(name,d),playerColour(n.source),mod::nametag::fromUtf8(name).size());
                continue;}
            if(!play){note(("LIKE from "+name+" dropped: not in play\n").c_str());continue;}
            if(!likesReady){note(("LIKE from "+name+(likesTried?" dropped: likes unavailable\n":" dropped: likes not found yet\n")).c_str());continue;}
            if(!groupLikeGate.accept(n.source,n.serial,now)){note(("LIKE from "+name+" dropped: too many\n").c_str());continue;}
            if(likesApi->give(1)){++groupLikesGiven;note(("LIKE received from "+name+"\n").c_str());if(notices)notices->event(mod::notice::Kind::Liked,name,now);}
            else note(("LIKE from "+name+" dropped: no likes state\n").c_str());
        }
        const bool keys=play&&here.has_value();
#ifndef MOD_MUTANT_PINGS_GROUP
        // B: a tap pings where this porter stands, a hold (0.5 s) where the player looks (grouppings.h PingPress, aim).
        const auto press=groupPingPress.tick(keys&&((keyFree(mod::grouppings::PingKey)&&modKey(mod::grouppings::PingKey))||modKey(mod::grouppings::PingMouse)),now);
        mod::hudmarkers::wantCamera(groupPingPress.holding()||puppetWantCamera||shotAimWantCamera||selfViewWantCamera);   // the HUD's job reads its camera while the key is held (or world puppets may move)
        if(press!=mod::grouppings::PingPress::Kind::None){
            std::array<double,3> place=*here;std::string how;bool aimed=false;   // the core's State axes (y up)
            if(press==mod::grouppings::PingPress::Kind::Aimed){
                std::string why;
                if(auto a=aimNow(game(*here),why)){place=game(a->at);aimed=true;   // game -> State axes (the same swap)
                    std::ostringstream o;o<<" (aimed: camera row "<<a->axis<<", "<<long(std::lround(a->metres))<<" m from the porter"<<(a->clamped?", at the limit":"")<<")";how=o.str();}
                else how=" (aimed, but "+why+": where the porter stands)";}
            const uint32_t serial=groupSerials.next();
            if(client.signal(ds::broadcast::SignalKind::Ping,serial,0,place,now)){
                ++groupPingsSent;if(aimed)++groupPingsAimed;
                groupPings.take(config.playerId,serial,game(place),now);   // on his own HUD too
                if(welcomeGuide&&!config.jobFinder)welcomeGuide->saw(mod::welcome::Ping,now);
                std::ostringstream o;o<<"PING sent at "<<place[0]<<","<<place[1]<<","<<place[2]<<how<<"\n";note(o.str().c_str());}
            else note(client.online()?"PING not sent: at most one every 500 ms and 20 a minute\n":"PING not sent: offline\n");
        }
#endif
        if(groupLikeEdge.pressed(keys&&keyFree(mod::grouppings::LikeKey)&&modKey(mod::grouppings::LikeKey),now)){
            std::vector<mod::grouppings::Candidate> candidates;
            for(auto& s:othersShown)candidates.push_back({s.id,s.render.state.position,s.visible});
            auto target=mod::grouppings::likeTarget(*here,candidates);
            if(!target){note("LIKE not sent: nobody within 25 m\n");pingLines.emplace_back(u"Nobody is near enough to like.");}
            else if(!groupLikeTx.press(now,true))note("LIKE not sent: at most one every 1.5 s\n");
            else{std::string name;for(auto& s:othersShown)if(s.id==*target)name=s.name;
                if(client.signal(ds::broadcast::SignalKind::Like,groupSerials.next(),*target,*here,now)){++groupLikesSent;note(("LIKE sent to "+(name.empty()?"player "+std::to_string(*target):name)+"\n").c_str());}
                else note(client.online()?"LIKE not sent: at most one signal every 500 ms and 20 a minute\n":"LIKE not sent: offline\n");}
        }
    }
    mod::hudmarkers::Board& Runtime::helpBoard(){static mod::hudmarkers::Board b;return b;}
    void Runtime::groupGaugesInto(ds::State& state,uint64_t now){
        if(!config.groupSignals||!crowd||!sampler)return;
        if(now>=groupGaugesAt){groupGaugesAt=now+500;
            auto anchor=anchorNow();mod::signals::Raw raw;
#ifndef MOD_FAKE_NETWORK
            raw=mod::groupsignals::readGauges(*sampler,anchor.entity?mod::testmode::statusComponent(*sampler,sampler->base,anchor.entity):0);
#else
            raw=mod::groupsignals::readGauges(*sampler,anchor.entity&&fake?fake->base+0xf800:0);   // the fake world's status block (mod_test_set_gauges)
#endif
            if(anchor.entity){
                auto u=mod::puppet::readFloatVariable(*sampler,anchor.entity,animatorVtable,"Unbalance_Rate",unbalanceVar);raw.unsteady=u&&*u>=mod::signals::UnsteadyFrom;
                auto v=mod::puppet::readFloatVariable(*sampler,anchor.entity,animatorVtable,"Is_Loading_Over",overVar);uint32_t bits=0;if(v)std::memcpy(&bits,&*v,4);raw.overloaded=(bits&0xff)!=0;}
            auto g=groupGaugeTx.tick(now,raw);
            if(g!=groupGauges){groupGauges=g;
                note(("SIGNALS gauges published: health byte "+std::to_string(g.first)+" stamina byte "+std::to_string(g.second)+"\n").c_str());}}
        state.health=groupGauges.first;state.stamina=groupGauges.second;
    }
    bool Runtime::groupVoiceReady(){
#ifndef MOD_FAKE_NETWORK
        if(!voiceTried){auto* sp=&*sampler;if(!voiceJob.ready([sp]{return mod::signals::nativeVoiceApi(*sp);}))return false;voiceTried=true;
            try{voiceApi=voiceJob.job.get();note("SHOUT voice on (group play)\n");}catch(const std::exception& e){note((std::string("SHOUT voice unavailable: ")+e.what()+"\n").c_str());health.refuse("group_shout","cannot voice a friend's call here (the game's voice call differs); you still see who is calling",mod::nowMs());}}
#else
        if(!voiceApi){mod::signals::VoiceApi a;a.play=[](uint64_t body,unsigned index){return body!=0&&index<mod::signals::VoiceContainers;};voiceApi=a;}   // the fake world: asked, counted
#endif
        return voiceApi.has_value();
    }
    void Runtime::tickGroupSignals(uint64_t now){
        if(!config.groupSignals||!crowd)return;
        if(!groupSignalsNoted){groupSignalsNoted=true;
            note(config.groupShout?"SIGNALS on (group play): the players near who are down, caught or calling out, their gauges on the tags, their calls voiced\n"
                                  :"SIGNALS on (group play): the players near who are down, caught or calling out, their gauges on the tags\n");}
        const bool play=cache.available&&!cache.gated&&!inEvent;
        std::optional<std::array<double,3>> here;if(cache.available)here=cache.local.position;   // the core's State axes
        std::vector<mod::groupsignals::Seen> seen;seen.reserve(othersShown.size());
        for(auto& o:othersShown){mod::groupsignals::Seen v;v.id=o.id;v.name=o.name.empty()?"player "+std::to_string(o.id):o.name;
            const auto& st=o.render.state;v.flags=st.flags;v.shown=o.visible&&!(st.flags&ds::PrivateRoom);v.at={st.position[0],st.position[2],st.position[1]};   // game axes
            if(here){double d=0;for(int i=0;i<3;++i)d+=(st.position[i]-(*here)[i])*(st.position[i]-(*here)[i]);v.metres=std::sqrt(d);}
            seen.push_back(std::move(v));}
        // The players near who are down or caught: a HUD marker on each while it lasts (tickHudMarkers draws the set).
#ifndef MOD_MUTANT_SIGNALS_GROUP
        {auto marks=mod::groupsignals::helpMarks(config.playerId,seen);
         if(marks.size()!=helpMarksNoted){helpMarksNoted=marks.size();note(("SIGNALS help markers: "+std::to_string(marks.size())+"\n").c_str());}
         helpBoard().publish(marks);}
#endif
#ifndef MOD_MUTANT_SIGNALS_GROUP
        auto step=groupWatch.tick(now,config.playerId,seen);
#else
        mod::groupsignals::Step step;   // the mutant: the others' flags are never looked at
#endif
        for(auto& l:step.lines){++groupSignalsTold;
            {std::string text;for(auto ch:mod::notice::text(l.kind,l.name))text+=ch>=0x20&&ch<0x7f?char(ch):'?';note(("SIGNALS from "+std::to_string(l.id)+": "+text+"\n").c_str());}
            groupSignalLines.push_back(l);}
        if(groupSignalLines.size()>16)groupSignalLines.erase(groupSignalLines.begin(),groupSignalLines.end()-16);   // no info log yet: the newest
        if(!config.groupShout)return;
        if(play)groupVoiceReady();   // look for the voice as soon as the porter is in play, not at the first call (that one was lost; the live signals smoke checks it)
        for(auto id:step.voices){
            if(silenced.has(id))continue;
            uint64_t body=otherBodies?otherBodies->entity(id):0;
            if(!play||!body){note(("SHOUT of "+std::to_string(id)+" not voiced: "+(play?"no body":"not in play")+"\n").c_str());continue;}
            if(!groupVoiceReady()){note(("SHOUT of "+std::to_string(id)+(voiceTried?" not voiced: voice unavailable\n":" not voiced: voice not found yet\n")).c_str());continue;}
            bool ok=voiceApi->play(body,config.partnerShoutVoice);
            note(((ok?"SHOUT voiced on the body of ":"SHOUT refused (not the body class) on the body of ")+std::to_string(id)+", container "+std::to_string(config.partnerShoutVoice)+"\n").c_str());
            if(ok){++groupVoices;groupVoiced.push_back(id);if(groupVoiced.size()>32)groupVoiced.pop_front();}
        }
    }
    std::vector<ds::broadcast::SignalNews> Runtime::takeGroupSignals(SignalQueue which){
        if(crowd)for(auto& n:crowd->client().takeSignals()){
            using K=ds::broadcast::SignalKind;
            if(silenced.has(n.source)&&(n.kind==K::QuickChat||n.kind==K::Ping||n.kind==K::Like))continue;   // quietlist.h; what is needed to play together still comes
            auto keep=[&](std::vector<ds::broadcast::SignalNews>& to){if(to.size()<ds::broadcast::SignalNewsMax)to.push_back(std::move(n));};
            if(n.kind==K::BloodGive||n.kind==K::BloodGiven||n.kind==K::PullFree||n.kind==K::PullHelped||n.kind==K::PullOrBlood){if(config.groupRescue||config.groupPullFree)keep(rescueSignalsIn);}
            else if(mod::carryplayer::isCarryKind(uint8_t(n.kind))){if(config.groupCarry)keep(carrySignalsIn);}
            else if(n.kind==K::QuickChat){if(config.quickChat)keep(quickChatSignalsIn);}
            else if(n.kind==K::CasesChanged){if(config.caseLedger)keep(caseSignalsIn);}   // the case ledger's poke (tickCasePoke)
            else if(n.kind==K::RaceGo){if(config.jobs&&jobSignalsIn.size()<ds::broadcast::SignalNewsMax)jobSignalsIn.push_back(n);if(config.routeTogether)keep(routeSignalsIn);}   // a start together: a challenge's or a job's (by its serial)
            else if(ds::broadcast::jobKind(n.kind)||ds::broadcast::hostileKind(n.kind)){if(config.jobs)keep(jobSignalsIn);}   // hostile mode's shoves go to the job's glue
            else if((n.kind==K::Ping||n.kind==K::Like)&&config.groupPings)keep(pingSignalsIn);}
        auto& in=which==SignalQueue::Rescue?rescueSignalsIn:which==SignalQueue::Carry?carrySignalsIn:which==SignalQueue::QuickChat?quickChatSignalsIn:which==SignalQueue::Route?routeSignalsIn:which==SignalQueue::Jobs?jobSignalsIn:which==SignalQueue::Cases?caseSignalsIn:pingSignalsIn;
        auto out=std::move(in);in.clear();return out;}
    bool Runtime::rescueReady(){
#ifndef MOD_FAKE_NETWORK
        if(!rescueTried){
            auto* sp=&*sampler;if(!rescueJob.ready([sp]{return mod::rescue::nativeApi(*sp);}))return false;   // checked beside the game
            rescueTried=true;
            try{rescueApi=rescueJob.job.get();note("RESCUE blood setter found\n");}
            catch(const std::exception& e){note((std::string("RESCUE unavailable: ")+e.what()+"\n").c_str());health.refuse("group_rescue","cannot give blood to a friend here (the game's blood call differs)",mod::nowMs());}}
#else
        if(!rescueApi&&fake){   // the fake world: the status block at 0xf800 (as test mode's), written as the setter would
            mod::rescue::Api a;const uint64_t block=fake->base+0xf800;
            a.status=[block](uint64_t entity){return entity?block:0;};
            a.read=[this](uint64_t status,float& v,float& m){return status&&sampler->read(status+mod::testmode::BloodValue,&v,4)&&sampler->read(status+mod::testmode::BloodMax,&m,4)&&mod::rescue::rate(v,m).has_value();};
            a.set=[this](uint64_t status,float value){if(!status)return false;fake->mutate([&]{fake->put<float>(status-fake->base+mod::testmode::BloodValue,value);});return true;};
            rescueApi=a;}
#endif
        return rescueApi.has_value();
    }
    bool Runtime::pullReady(){
#ifndef MOD_FAKE_NETWORK
        if(!pullTried){auto* sp=&*sampler;if(!pullJob.ready([sp]{return mod::rescue::nativePullApi(*sp);}))return false;
            pullTried=true;try{pullApi=pullJob.job.get();note("PULL struggle path found\n");}
            catch(const std::exception& e){note((std::string("PULL unavailable: ")+e.what()+"\n").c_str());health.refuse("group_pull_free","cannot help a caught friend struggle free here (the game's call differs); blood still works",mod::nowMs());}}
#else
        if(!pullApi){mod::rescue::PullApi a;
            a.read=[this](uint64_t)->std::optional<mod::rescue::Struggle>{return fakeStruggle;};
            a.apply=[this](const mod::rescue::Struggle& s){
#ifndef MOD_MUTANT_PULL_FREE_GROUP
                if(!fakeStruggle||fakeStruggle->before!=s.before)return false;
                fakeStruggle->before=s.after;
                const auto next=mod::rescue::assisted(s.after,s.threshold,25,1);
                if(next)fakeStruggle->after=*next;else fakeStruggle.reset();
#else
                (void)s;
#endif
                return true;};pullApi=a;}
#endif
        return pullApi.has_value();
    }
    void Runtime::tickGroupRescue(uint64_t now){
        if((!config.groupRescue&&!config.groupPullFree)||!crowd)return;
        auto& client=crowd->client();
        if(!rescueNoted){rescueNoted=true;rescueSerials=mod::grouppings::Serials(uint32_t(nonce()^0x5eedu));
            note("RESCUE on (group play): N helps a downed or caught player within 3 m\n");
            if(config.groupPullFree)note("PULL on (group play): N assists an active BT struggle before blood\n");}
        const bool play=cache.available&&!cache.gated&&!inEvent;
        const auto anchor=anchorNow();
        const bool ready=config.groupRescue&&play&&anchor.entity&&rescueReady();
        const bool pullAvailable=config.groupPullFree&&play&&anchor.entity&&pullReady();
        std::optional<std::array<double,3>> here;if(cache.available)here=cache.local.position;   // the core's State axes (y up)
        auto nameOf=[this](uint64_t id,const std::string& given){if(!given.empty())return given;for(auto& s:othersShown)if(s.id==id&&!s.name.empty())return s.name;return "player "+std::to_string(id);};
        auto blood=[&](float& v,float& m)->uint64_t{uint64_t status=ready?rescueApi->status(anchor.entity):0;return status&&rescueApi->read(status,v,m)?status:0;};
        for(auto& n:takeGroupSignals(SignalQueue::Rescue)){
            const std::string name=nameOf(n.source,n.name);
            using K=ds::broadcast::SignalKind;
            if(n.kind==K::PullHelped){
                if(pullAsker.answered(n.source,mod::rescue::answerSerial(1,n.serial),now)){
                    rescueAsker.answered(n.source,mod::rescue::answerSerial(1,n.serial),now);   // closes blood fallback without charging
                    ++pullHelped;rescueLines.push_back(u"You helped "+mod::nametag::fromUtf8(name)+u" with the struggle.");
                    note(("PULL helped "+name+": struggle progress accepted; release unconfirmed\n").c_str());}
                continue;}
            if(n.kind==K::PullFree||n.kind==K::PullOrBlood){
                auto s=pullAvailable?pullApi->read(anchor.entity):std::nullopt;
                if(s){
                    auto why=rescueGate.accept(n.source,n.serial,now,(vitalsFlags&ds::Caught)!=0);
                    if(!why.empty()){note(("PULL from "+name+" refused: "+why+"\n").c_str());continue;}
                    if(!pullApi->apply(*s)){note(("PULL from "+name+" refused: struggle changed\n").c_str());continue;}
                    ++pullReceived;std::ostringstream o;o<<"PULL progress from "<<name<<": "<<s->before<<" -> "<<s->after<<" of "<<s->threshold<<" (release left to the game)\n";note(o.str().c_str());
                    rescueLines.push_back(mod::nametag::fromUtf8(name)+u" helped your struggle.");
                    client.signal(K::PullHelped,n.serial,n.source,here?*here:std::array<double,3>{},now);continue;}
                if(n.kind==K::PullFree||!config.groupRescue){note(("PULL from "+name+" refused: no active struggle\n").c_str());continue;}
                // PullOrBlood explicitly permits the existing transfusion when no active struggle can be assisted.
            }
            if(n.kind==K::BloodGive||n.kind==K::PullOrBlood){
                if(!ready){note(("RESCUE blood from "+name+" dropped: "+(play?"blood unavailable":"not in play")+"\n").c_str());continue;}
                auto why=rescueGate.accept(n.source,n.serial,now,(vitalsFlags&(ds::Down|ds::Caught))!=0);
                if(!why.empty()){++rescueRefused;note(("RESCUE blood from "+name+" refused: "+why+"\n").c_str());continue;}
                float v=0,m=0;const uint64_t status=blood(v,m);
                if(!status){note(("RESCUE blood from "+name+" dropped: no blood gauge\n").c_str());continue;}
                auto t=mod::rescue::transfused(v,m);
                if(!t){note(("RESCUE blood from "+name+" refused: blood full\n").c_str());continue;}
                if(!rescueApi->set(status,t->value)){note(("RESCUE blood from "+name+" dropped: not set\n").c_str());continue;}
                ++rescueReceived;
                {float r=0,rm=0;const bool back=rescueApi->read(status,r,rm);   // read back from the game
                 std::ostringstream o;o<<"RESCUE blood from "<<name<<": "<<t->percent<<"% ("<<v<<" -> "<<t->value<<" of "<<m<<", read back "<<(back?std::to_string(long(std::lround(r))):"unknown")<<")\n";note(o.str().c_str());}
                rescueLines.push_back(mod::rescue::receivedLine(name,t->percent));
                if(!client.signal(ds::broadcast::SignalKind::BloodGiven,mod::rescue::answerSerial(t->percent,n.serial),n.source,here?*here:std::array<double,3>{},now))
                    note(("RESCUE answer to "+name+" not sent: "+(client.online()?"at most one signal every 500 ms":"offline")+"\n").c_str());
                continue;}
            if(n.kind!=K::BloodGiven||!config.groupRescue)continue;
            // An answer: this porter pays the share his blood was taken for, once per ask; an answer nobody asked for costs nothing.
            auto percent=rescueAsker.answered(n.source,n.serial,now);
            if(!percent){note(("RESCUE answer from "+name+" ignored: nothing asked\n").c_str());continue;}
            pullAsker.answered(n.source,mod::rescue::answerSerial(1,n.serial),now);
            ++rescueGiven;rescueLines.push_back(mod::rescue::givenLine(name,*percent));
            float v=0,m=0;const uint64_t status=blood(v,m);std::optional<float> w;
#ifndef MOD_MUTANT_RESCUE_GROUP
            if(status)w=mod::rescue::donated(v,m,*percent);
            if(w&&!rescueApi->set(status,*w))w.reset();
#endif
            std::ostringstream o;o<<"RESCUE blood given to "<<name<<" ("<<*percent<<"%)";
            if(w){float r=0,rm=0;const bool back=rescueApi->read(status,r,rm);
                o<<", this porter's blood "<<v<<" -> "<<*w<<" of "<<m<<", read back "<<(back?std::to_string(long(std::lround(r))):"unknown");}
            else o<<", nothing taken from this porter";
            note((o.str()+"\n").c_str());
        }
        if(rescueEdge.pressed(play&&here.has_value()&&keyFree(mod::rescue::Key)&&modKey(mod::rescue::Key),now)){
            std::vector<mod::rescue::Candidate> candidates;
            for(auto& s:othersShown)if(config.groupRescue||(s.render.state.flags&ds::Caught))candidates.push_back({s.id,s.render.state.position,s.visible,s.render.state.flags});
            auto target=mod::rescue::target(*here,candidates);
            std::optional<double> rate;{float v=0,m=0;if(blood(v,m))rate=mod::rescue::rate(v,m);}
            const uint32_t serial=rescueSerials.next();bool caught=false;
            for(auto& c:candidates)if(target&&c.id==*target)caught=(c.flags&ds::Caught)!=0;
            if(config.groupPullFree&&target&&caught){
                auto p=pullAsker.press(now,target,1.0,serial);
                if(!p.ask){note(("PULL not offered: "+p.refused+"\n").c_str());return;}
                const bool mayGive=config.groupRescue&&rate&&*rate>=mod::rescue::DonorMinRate
                    &&rescueAsker.press(now,target,rate,serial).ask.has_value();
                const auto kind=mayGive?ds::broadcast::SignalKind::PullOrBlood:ds::broadcast::SignalKind::PullFree;
                if(client.signal(kind,serial,*target,*here,now)){++pullAsked;note(("PULL offered to "+nameOf(*target,"")+"\n").c_str());}
                return;}
            if(!config.groupRescue)return;
            auto p=rescueAsker.press(now,target,rate,serial);
            if(!p.ask){++rescueRefused;note(("RESCUE not offered: "+p.refused+"\n").c_str());rescueLines.push_back(mod::rescue::refusedLine(p.refused));
                if(!target){   // where the nearest player who needs help is (game axes), for a player or a test to walk there
                    auto distant=mod::rescue::target(*here,candidates,1e7);
                    for(auto& c:candidates)if(distant&&c.id==*distant){double d=0;for(int i=0;i<3;++i)d+=(c.at[i]-(*here)[i])*(c.at[i]-(*here)[i]);
                        std::ostringstream o;o<<"RESCUE nearest down or caught: "<<nameOf(c.id,"")<<" "<<long(std::lround(std::sqrt(d)))<<" m away at "<<c.at[0]<<","<<c.at[2]<<","<<c.at[1]<<"\n";note(o.str().c_str());}}}
            else if(client.signal(ds::broadcast::SignalKind::BloodGive,p.ask->serial,p.ask->target,*here,now)){++rescueAsked;note(("RESCUE blood offered to "+nameOf(p.ask->target,"")+"\n").c_str());}
            else note(client.online()?"RESCUE not offered: at most one signal every 500 ms and 20 a minute\n":"RESCUE not offered: offline\n");
        }
    }
    bool Runtime::gestureApiReady(){
#ifndef MOD_FAKE_NETWORK
        if(!gestureTried){auto* sp=&*sampler;if(!gestureJob.ready([sp]{return mod::gestures::nativeApi(*sp);}))return false;
            gestureTried=true;
            try{gestureApi=gestureJob.job.get();note("GESTURES the game's gesture messages found\n");}
            catch(const std::exception& e){note((std::string("GESTURES unavailable: ")+e.what()+"\n").c_str());health.refuse("gestures","your gestures are not shown to the others here (the game's gesture messages differ)",mod::nowMs());}}
#else
        if(!gestureApi){mod::gestures::Api a;
            a.send=[this](uint32_t message,int32_t arg){for(size_t i=0;i<mod::gestures::Count;++i){auto& g=mod::gestures::Table[i];
                if(g.message==message&&g.arg==arg){fakeGesture=int(i);fakeGestureAt=fakeGestureNow;return true;}}return false;};
            gestureApi=a;}
#endif
        return gestureApi.has_value();
    }
    void Runtime::tickGestures(uint64_t now){
        if(!config.gestures||!sampler)return;
        if(!gesturesNoted){gesturesNoted=true;note("GESTURES on: NumPad 1-5 play the game's in-game gestures on this porter\n");}
        auto anchor=anchorNow();
#ifndef MOD_MUTANT_GESTURES_EVENT
        const bool play=cache.available&&!cache.gated&&!inEvent&&anchor.entity&&anchor.pose.available;
#else
        const bool play=cache.available&&!cache.gated&&anchor.entity&&anchor.pose.available;
#endif
        const bool ready=play&&gestureApiReady();
        mod::gestures::Situation s;s.inPlay=play;std::array<float,ds::AnimationFloats> floats{};
#ifndef MOD_FAKE_NETWORK
        if(play)s.controlsRead=mod::controls::readPorter(*sampler,anchor.entity,animatorVtable,gestureBinding,s.held,floats);
#else
        fakeGestureNow=now;s.controlsRead=play;
        if(fakeGesture>=0&&now-fakeGestureAt<1200){
            auto find=[](const char* const* names,unsigned n,const char* name){for(unsigned i=0;i<n;++i)if(names[i]&&!std::strcmp(names[i],name))return i;return n;};
            mod::controls::setBit(s.held,find(mod::controls::BoolNames,mod::controls::BoolCount,"Is_InGameGesture"),true);
            floats[find(mod::controls::FloatNames,mod::controls::FloatCount,"InGameGesture_Type")]=std::max(0.f,mod::gestures::Table[size_t(fakeGesture)].type);}
#endif
        if(s.controlsRead)if(auto o=gestureWatch.sample(s.held,floats,now)){
            if(o->played){++gesturesPlayed;gestureLastType=o->type;}else ++gesturesMissed;
            note((mod::gestures::line(*o)+"\n").c_str());}
        for(size_t i=0;i<mod::gestures::Count;++i){auto& g=mod::gestures::Table[i];
            if(!gestureEdges[i].pressed(keyFree(g.key)&&modKey(g.key),now))continue;
            const std::string name="GESTURE "+std::to_string(i+1);
            if(play&&!ready){++gesturesRefused;note((name+(gestureTried?" refused: the game's gesture messages are unavailable\n":" refused: the game's gesture messages are not found yet\n")).c_str());continue;}
            auto d=mod::gestures::decide(g,s,gesturePacer,now);
            if(!d.request){++gesturesRefused;note((name+" refused: "+d.why+"\n").c_str());continue;}
            if(!gestureApi->send(g.message,g.arg)){++gesturesRefused;note((name+" refused: the game has no player to take it\n").c_str());continue;}
            ++gesturesRequested;gestureWatch.requested(int(i),now);
            std::ostringstream o;o<<name<<" asked (message 0x"<<std::hex<<g.message<<std::dec<<", argument "<<g.arg<<", request "<<unsigned(g.kind)<<")\n";note(o.str().c_str());
        }
        // The other players' gestures, for the log only (their bodies play them through the mirror): who, the type, the body.
        for(auto& o:othersShown){if(!o.animation)continue;
            if(auto type=gestureSeen.feed(o.id,o.animation->animation)){++gesturesSeen;
                std::ostringstream m;m<<"GESTURE seen from "<<(o.name.empty()?"player "+std::to_string(o.id):o.name)<<": InGameGesture_Type "<<*type;
                if(otherBodies)if(auto e=otherBodies->entity(o.id))m<<" (body 0x"<<std::hex<<e<<std::dec<<")";
                m<<"\n";note(m.str().c_str());}}
    }
    void Runtime::tickGroupScan(uint64_t now){
        if(!config.groupScan||!crowd||!sampler)return;
        auto& client=crowd->client();
        if(!groupScanNoted){groupScanNoted=true;groupScanSerials=mod::grouppings::Serials(uint32_t(nonce()));groupScans.emplace(config.playerId);
            note("SCAN on (group play): this porter's Odradek scans go to the players near, theirs are told and shown\n");}
        const bool play=cache.available&&!cache.gated&&!inEvent;
        std::optional<std::array<double,3>> here;if(cache.available)here=cache.local.position;   // the core's State axes (y up)
        auto state=[](const std::array<double,3>& a){return std::array<double,3>{a[0],a[2],a[1]};};   // game axes (z up) <-> State axes
        // The others' scans: told once each, shown for a while.
        auto arrived=client.takeScans();
        if(!arrived.empty()&&now>=groupScanGazersAt){groupScanGazersAt=now+2000;groupScanGazers.clear();   // this game's BTs, for their places here
            for(auto& g:censusNow().scanGazers(*sampler))groupScanGazers[mod::groupscan::uuidKey(g.uuid)]=g.at;}
        for(auto& n:arrived){
            mod::groupscan::Scan s;s.sender=n.source;s.serial=n.serial;s.origin=n.place;s.range=n.range;s.marks=n.marks;
            if(!groupScans->take(s,now))continue;
            ++groupScansTold;const std::string name=n.name.empty()?"player "+std::to_string(n.source):n.name;
            auto tally=mod::groupscan::tally(n.marks,n.place,n.range,here);
            std::ostringstream o;o<<"SCAN from "<<name<<" at "<<n.place[0]<<","<<n.place[1]<<","<<n.place[2]<<": "<<tally.bts<<" BTs, "<<tally.cargo<<" cargo, range "<<n.range
                <<" m ("<<(tally.metres<0?std::string("unknown"):std::to_string(long(std::lround(tally.metres)))+" m")<<" away)\n";note(o.str().c_str());
            scanLines.push_back(mod::groupscan::scanLine(name,tally));}
        if(scanLines.size()>8)scanLines.erase(scanLines.begin(),scanLines.end()-8);   // no info log yet: the newest
        // This porter's scans: the counter read ten times a second; a new pulse read and sent once its wave has spread.
        if(now<groupScanReadAt)return;
        groupScanReadAt=now+100;
        auto anchor=anchorNow();std::optional<uint32_t> pulse;
#ifndef MOD_FAKE_NETWORK
        if(play)pulse=mod::signals::readScanCount(*sampler,anchor.entity);
#else
        if(play)pulse=fakeScanPulse;
#endif
        auto due=groupScanTx.observe(now,pulse,play?here:std::nullopt);
        if(!due)return;
        std::vector<mod::groupscan::Found> found;uint16_t range=mod::groupscan::DefaultRange;
#ifndef MOD_FAKE_NETWORK
        range=mod::groupscan::rangeOf(mod::groupscan::readRange(*sampler,sampler->base));
        auto revealed=mod::groupscan::readRevealed(*sampler,anchor.entity,due->pulse);
        if(!revealed.empty())for(auto& g:censusNow().scanGazers(*sampler))
            if(std::find(revealed.begin(),revealed.end(),g.id)!=revealed.end()){mod::groupscan::Found f;f.kind=ds::broadcast::ScanMarkKind::Bt;f.at=state(g.at);f.id=g.uuid;found.push_back(f);}
        uint64_t manager=0;
        if(cargoManagerSlot&&sampler->read(cargoManagerSlot,&manager,8)&&manager)
            for(auto& r:mod::cargo::readRecords(*sampler,manager,cargoManagerVtable,mod::cargo::MaxRecords)){
                if(mod::cargo::location(r)!=mod::cargo::InWorld)continue;   // lying in the world, not carried or stored
                mod::groupscan::Found f;f.kind=ds::broadcast::ScanMarkKind::Cargo;f.at=state(r.position);std::memcpy(f.id.data(),&r.hash,4);found.push_back(f);}
#else
        found=fakeScanFound;if(fakeScanRange)range=fakeScanRange;(void)state;
#endif
        auto marks=mod::groupscan::compose(due->origin,range,found);
        size_t bts=0;for(auto& k:marks)bts+=k.kind==ds::broadcast::ScanMarkKind::Bt;
        std::ostringstream o;o<<bts<<" BTs, "<<marks.size()-bts<<" cargo, range "<<range<<" m, pulse "<<due->pulse;
#ifndef MOD_MUTANT_SCAN_GROUP
        if(client.scan(groupScanSerials.next(),due->origin,range,marks,now)){++groupScansSent;groupScanLast={bts,marks.size()-bts,range};note(("SCAN sent: "+o.str()+"\n").c_str());}
        else note(client.online()?("SCAN not sent (the signals' rate: one every 500 ms, 20 a minute): "+o.str()+"\n").c_str():"SCAN not sent: offline\n");
#else
        note(("SCAN read, not sent (mutant): "+o.str()+"\n").c_str());
#endif
    }
    std::optional<mod::hudmarkers::Mark> Runtime::rosterMark() const {
        if(!roster||!roster->watched())return std::nullopt;
        auto& w=*roster->watched();
        if(config.spectate&&spectating()&&spectator->target()==w.key)return std::nullopt;   // the free camera shows him
        mod::hudmarkers::Mark m;m.x=float(w.at[0]);m.y=float(w.at[1]);m.z=float(w.at[2]);m.id=mod::roster::markId(w.key);return m;}
    void Runtime::tickGroupRoster(uint64_t now){
        if(!config.groupRoster||!crowd)return;
        if(!rosterNoted){rosterNoted=true;
            note(keyFree(mod::roster::ListKey)?"ROSTER on (group play): hold O for the players, [ and ] watch one\n":"ROSTER off: O is another key of this game's config\n");}
        if(!keyFree(mod::roster::ListKey))return;
        if(!roster&&!rosterTried){
#ifndef MOD_FAKE_NETWORK
            auto* sp=&*sampler;if(!rosterJob.ready([sp]{return mod::help::nativeApi(*sp);}))return;   // checked beside the game
            rosterTried=true;
            try{auto telop=tongued(rosterJob.job.get());mod::roster::Api a;
                a.show=[this,telop](const std::u16string& t,const std::u16string& b){return telop.show(t,b,rosterPlace);};a.hide=telop.hide;
                roster=std::make_unique<mod::roster::List>(std::move(a),[this](const std::string& row){note(row.c_str());});}
            catch(const std::exception& e){note((std::string("ROSTER unavailable: ")+e.what()+"\n").c_str());health.refuse("group_roster","cannot draw the player list here (the game's HUD differs); friends are still marked on the map",mod::nowMs());}
#else
            rosterTried=true;mod::roster::Api a;
            a.show=[this](const std::u16string& t,const std::u16string& b){fakeTelopTitle=t;fakeTelopBody=b;fakeTelopUp=true;return true;};
            a.hide=[this]{fakeTelopUp=false;};
            roster=std::make_unique<mod::roster::List>(std::move(a),[this](const std::string& row){note(row.c_str());});
#endif
        }
        // A separate map read: the list works without player_map and includes other regions (the device map's
        // request filters by this porter's region). The server's map policy and visibility choices still apply.
        if(!rosterMapLink&&!config.strandToken.empty())if(auto at=serverAt()){
            const std::string target=at->base+api::Map,token=config.strandToken;
            const uint32_t address=at->address;const uint16_t port=at->port;
            rosterMapLink=std::make_unique<mod::mapicons::Link>([=]{
                auto r=mod::strand::get(address,port,target,token,mod::strand::ConnectMs);
                return mod::mapicons::Result{r.status,r.body};},rosterMap,std::to_string(config.playerId));}
        if(roster&&commandWaiting(rosterCommand)){
            auto text=takeCommand(rosterCommand);
            std::istringstream in(text);std::string verb,stamp;in>>verb;mod::help::Place p=rosterPlace;
            if(verb=="at")in>>p.pivot>>p.x>>p.y;
            in>>stamp;
            if(stamp!=mod::runStamp())note("ROSTER ignored command for another process\n");
            else if(verb=="at"){roster->close();rosterPlace=p;std::ostringstream o;o<<"ROSTER at "<<p.pivot<<" "<<p.x<<" "<<p.y<<"\n";note(o.str().c_str());}
        }
        // The players: near from the relay, far from the server's map list (its entry of a near player is left out).
        std::vector<mod::roster::Near> nearPlayers;nearPlayers.reserve(othersShown.size());
#ifndef MOD_MUTANT_ROSTER_GROUP
        for(auto& o:othersShown){mod::roster::Near n;n.id=o.id;n.icon=mod::hudmarkers::iconId(o.id);n.name=o.name;n.connected=o.connected;
            n.stale=o.render.stale;n.flags=o.render.state.flags;n.at=o.render.state.position;nearPlayers.push_back(std::move(n));}
#endif
        std::vector<mod::roster::Far> farPlayers;
        if(rosterMapLink){static mod::mapicons::Board::Picture p;rosterMap.read(p);   // static: a large picture, read on the game thread only
            for(uint32_t i=0;i<p.count&&i<mod::mapicons::MaxIcons;++i){const auto& k=p.icons[i];mod::roster::Far f;f.id=k.id;f.at={k.x,k.y,k.z};f.area=k.area;
                for(size_t j=0;j<mod::mapicons::NameChars&&k.name[j];++j){uint32_t cp=k.name[j];
                    if(cp>=0xd800&&cp<0xdc00&&j+1<mod::mapicons::NameChars&&k.name[j+1]>=0xdc00&&k.name[j+1]<0xe000){cp=0x10000+((cp-0xd800)<<10)+(k.name[j+1]-0xdc00);++j;}
                    else if(cp>=0xd800&&cp<0xe000)continue;
                    if(cp<0x80)f.name+=char(cp);
                    else if(cp<0x800){f.name+=char(0xc0|(cp>>6));f.name+=char(0x80|(cp&0x3f));}
                    else if(cp<0x10000){f.name+=char(0xe0|(cp>>12));f.name+=char(0x80|((cp>>6)&0x3f));f.name+=char(0x80|(cp&0x3f));}
                    else{f.name+=char(0xf0|(cp>>18));f.name+=char(0x80|((cp>>12)&0x3f));f.name+=char(0x80|((cp>>6)&0x3f));f.name+=char(0x80|(cp&0x3f));}}
                farPlayers.push_back(std::move(f));}}
        mod::roster::Here here;if(cache.available){here.known=true;here.at=cache.local.position;here.area=gameArea;}
        rosterRows=mod::roster::rows(nearPlayers,farPlayers,here,config.playerId,&rosterLeft);
        statusPlayers=int(rosterRows.size()+rosterLeft);statusNear=0;for(auto& r:rosterRows)if(r.nearby)++statusNear;
        if(!roster)return;
        // The keys: O held; [, ] and Esc on the tick they go down.
        // While the free camera watches (spectate.h) the mod's keys are held back from the other features; the list's own
        // keys are read as they are, so holding O keeps the watch.
        auto key=[this](unsigned vk){return spectating()?ownKey(vk):modKey(vk);};
        const bool prev=key(mod::roster::PrevKey),next=key(mod::roster::NextKey),stop=key(mod::roster::StopKey);
        mod::roster::Keys k;k.held=!groupMenuTakes(mod::groupmenu::Menu::Page::Players)&&key(mod::roster::ListKey);   // the group's menu has a page of them
        k.prev=prev&&!rosterPrevDown;k.next=next&&!rosterNextDown;k.stop=stop&&!rosterStopDown;
        rosterPrevDown=prev;rosterNextDown=next;rosterStopDown=stop;
        const bool pageUp=keyFree(mod::roster::PageUpKey)&&modKey(mod::roster::PageUpKey),pageDown=keyFree(mod::roster::PageDownKey)&&modKey(mod::roster::PageDownKey);
        k.pageUp=pageUp&&!rosterPageUpDown;k.pageDown=pageDown&&!rosterPageDownDown;rosterPageUpDown=pageUp;rosterPageDownDown=pageDown;
        const auto& client=crowd->client();const int ping=client.online()&&client.rttMs()>=0?int(std::lround(client.rttMs())):-1;
        // F1 owns the common caption while held. Close its previous page before the roster takes it back.
        const bool help=helpHeld||modKey(mod::help::Key);
        if(k.held&&!help&&helpPage)helpPage->close();
        roster->tick(k,inWorldNow()&&!help&&(!chatBox||!chatBox->typing())&&(!dialogApi||dialogApi->free()),rosterRows,rosterLeft,ping,now);
        // The watch through the free camera (spectate.h) when `spectate` is on: started for the watched player and stopped
        // with the watch. A player for whom the game kept its own camera over the free one stays on the HUD marker.
        if(config.spectate){
            const uint64_t w=roster->watching();
            if(rosterSpectated&&!spectating()&&spectateCameraOverridden())rosterCameraGaveUp=rosterSpectated;
            if(!w){if(rosterSpectated&&spectating()&&spectator->target()==rosterSpectated)spectateStop("roster watch ended");rosterSpectated=0;rosterCameraGaveUp=0;}
            else if(spectator&&roster->watched()&&roster->watched()->nearby   // the free camera follows a shown body only
                    &&mod::roster::watchView(true,rosterCameraGaveUp==w)==mod::roster::WatchView::Camera&&(!spectating()||spectator->target()!=w)){
                if(spectateWatch(w,roster->watched()->name))rosterSpectated=w;else rosterCameraGaveUp=w;}}
    }
    bool Runtime::carryHoldReady(){
        if(carryHoldTried)return bool(carryHold);
        carryHoldTried=true;
#ifndef MOD_FAKE_NETWORK
        try{auto api=mod::passenger::nativeApi(*sampler);carryHold=api.hold;carryMove=api.move;carryRelease=api.release;note("CARRY hold ready (the passenger code's hold at a place)\n");}
        catch(const std::exception& e){note((std::string("CARRY hold unavailable: ")+e.what()+"\n").c_str());health.refuse("group_carry","cannot carry a friend who is down here (the game's carry call differs)",mod::nowMs());}
#else
        // The fake world: the hold is where the porter would be put (status held_at), as the game's would take it.
        carryHold=[this](uint64_t porter,const mod::puppet::Transform& at){if(!porter)return false;fakeCarryAt=at.position;return true;};
        carryMove=carryHold;carryRelease=[this](uint64_t){fakeCarryAt.reset();};
#endif
        return bool(carryHold);
    }
    std::optional<mod::puppet::Transform> Runtime::carrierTransform(){
        if(carryLink.role()!=mod::carryplayer::Role::Carried)return std::nullopt;
        for(auto& s:othersShown)if(s.id==carryLink.other()&&s.visible){
            try{return mod::puppet::fromState(s.render.state.position,s.render.state.yaw);}catch(const std::exception&){return std::nullopt;}}
        return std::nullopt;
    }
    void Runtime::moveCarried(){
        if(!carryHeld||!carryMove||!carryPorter)return;
        if(auto c=carrierTransform()){carryAt=mod::carryplayer::backPlace(*c);carryMoved=carryMove(carryPorter,*carryAt);if(carryMoved)++carryMoves;}
    }
    void Runtime::carryPlaceBody(){
        if(!config.groupCarry||carryLink.role()!=mod::carryplayer::Role::Carrying||!cache.available)return;
        for(auto& s:othersShown)if(s.id==carryLink.other()){
            auto& st=s.render.state;st.position=mod::carryplayer::backState(cache.local.position,cache.local.yaw);st.yaw=cache.local.yaw;st.velocity=cache.local.velocity;
            carryBodyAt=st.position;++carryBodyPlaced;}
    }
    std::optional<uint64_t> Runtime::carryTargetNow(){
        if(!cache.available)return std::nullopt;
        std::vector<mod::carryplayer::Candidate> cs;
        for(auto& s:othersShown)cs.push_back({s.id,s.render.state.position,s.visible&&!(s.render.state.flags&ds::PrivateRoom),s.render.state.flags});
        return mod::carryplayer::target(cache.local.position,cs);
    }
    bool Runtime::handKeyShared() const {return config.groupCarry&&config.groupHandover&&config.handoverKey==mod::carryplayer::Key;}
    void Runtime::routeHandKey(uint64_t now){
        handKeyNow=mod::carryplayer::KeyOwner::None;
        if(!handKeyShared()||!crowd)return;
        if(!handKeyEdge.pressed(keyFree(mod::carryplayer::Key)&&modKey(mod::carryplayer::Key),now))return;
        handKeyNow=mod::carryplayer::keyOwner(true,true,carryLink.role(),carryTargetNow().has_value());
        if(handKeyNow==mod::carryplayer::KeyOwner::Carry)++handKeyToCarry;else if(handKeyNow==mod::carryplayer::KeyOwner::Handover)++handKeyToHandover;
        note((std::string("KEY H to ")+mod::carryplayer::keyOwnerName(handKeyNow)+"\n").c_str());
    }
    void Runtime::tickGroupCarry(uint64_t now){
        if(!config.groupCarry||!crowd)return;
        auto& client=crowd->client();
        if(!carryNoted){carryNoted=true;carrySerials=mod::grouppings::Serials(uint32_t(nonce()^0xca77u));
            note("CARRY on (group play): H carries a player within 3 m who is down or caught; again, sets them down\n");}
        auto anchor=anchorNow();
        const bool play=cache.available&&!cache.gated&&!inEvent;
        std::optional<std::array<double,3>> here;if(cache.available)here=cache.local.position;   // the core's State axes (y up)
        auto nameOf=[&](uint64_t id){for(auto& s:othersShown)if(s.id==id&&!s.name.empty())return s.name;return std::string();};
        auto shown=[&](uint64_t id){for(auto& s:othersShown)if(s.id==id&&s.visible)return true;return false;};
        if(carryHeld&&anchor.entity!=carryPorter){carryHeld=false;carryAt.reset();note("CARRY the world was replaced: nothing held\n");}
        auto apply=[&](const mod::carryplayer::Step& st){
            for(auto& row:st.log)note(("CARRY "+row+"\n").c_str());
            for(auto& l:st.lines){carryLines.push_back(mod::carryplayer::line(l,l.id?nameOf(l.id):std::string()));++carryTold;
                std::string text;for(auto ch:carryLines.back())text+=ch>=0x20&&ch<0x7f?char(ch):'?';note(("CARRY told: "+text+"\n").c_str());}
            if(st.release&&carryHeld){carryHeld=false;if(carryRelease)carryRelease(carryPorter);
                std::ostringstream o;o<<"CARRY let go";if(carryAt)o<<" at "<<carryAt->position[0]<<","<<carryAt->position[1]<<","<<carryAt->position[2];o<<"\n";note(o.str().c_str());carryAt.reset();}
            if(st.hold){
                auto c=carrierTransform();
                if(c&&anchor.entity&&carryHoldReady()){auto at=mod::carryplayer::backPlace(*c);
                    if(carryHold(anchor.entity,at)){carryHeld=true;carryPorter=anchor.entity;carryAt=at;
                        std::ostringstream o;o<<"CARRY held at the back of "<<carryLink.other()<<" at "<<at.position[0]<<","<<at.position[1]<<","<<at.position[2]<<"\n";note(o.str().c_str());}}
                if(!carryHeld){note(c?"CARRY hold refused by the game: getting down\n":"CARRY the carrier is not drawn here: getting down\n");
                    auto end=carryLink.press(now,std::nullopt,false,0);for(auto& row:end.log)note(("CARRY "+row+"\n").c_str());}}
        };
        // This porter down or caught by its own reading; free to be held or to carry.
        const bool down=(vitalsFlags&(ds::Down|ds::Caught))!=0;
        const bool onFoot=!cache.local.vehicle&&!rider.riding();
        auto in=takeGroupSignals(SignalQueue::Carry);
#ifndef MOD_MUTANT_CARRY_GROUP
        for(auto& n:in)apply(carryLink.receive(now,mod::carryplayer::Msg(uint8_t(n.kind)),n.source,n.serial,down,play&&anchor.entity&&onFoot&&carryHoldReady()));
#else
        (void)in;   // the mutant: no carry message is ever answered
#endif
        const bool carryPressed=handKeyShared()?handKeyNow==mod::carryplayer::KeyOwner::Carry   // routeHandKey: H shared with the hand-over
                                               :carryEdge.pressed(keyFree(mod::carryplayer::Key)&&modKey(mod::carryplayer::Key),now);
        if(carryPressed)apply(carryLink.press(now,carryTargetNow(),play&&here.has_value()&&anchor.entity&&onFoot&&!down,carrySerials.next()));
        apply(carryLink.tick(now,carryLink.role()!=mod::carryplayer::Role::None&&shown(carryLink.other()),inEvent));
        carryMoved=true;moveCarried();
        // The game no longer holds this porter at a place (its own state took the mover): get down rather than pretend.
        carryMoveFails=carryHeld&&!carryMoved?carryMoveFails+1:0;
        if(carryMoveFails>=10){carryMoveFails=0;note("CARRY the game no longer holds this porter: getting down\n");apply(carryLink.press(now,std::nullopt,false,0));}
        // The outbox: as many as the client's rate takes now (one every 500 ms, shared with pings and likes).
        for(int i=0;i<4;++i){auto s=carryLink.next(now);if(!s)break;
            if(!client.signal(ds::broadcast::SignalKind(uint8_t(s->msg)),s->serial,s->to,here?*here:std::array<double,3>{},now)){++carrySendsHeld;break;}
            carryLink.sent();
            if(s->msg!=mod::carryplayer::Msg::Hold){std::ostringstream o;o<<"CARRY sent kind "<<int(s->msg)<<" to "<<s->to<<" serial 0x"<<std::hex<<s->serial<<"\n";note(o.str().c_str());}}
    }
    void Runtime::tickOnline(uint64_t now) {
        // The Steam ticket guard (loginticket.h) is for every game, with or without a group server; a pin that fails loses only the guard.
        if(config.loginTicketGuard&&sampler){
            if(!loginGuardTried){
                loginGuardTried=true;std::string why;
                // Another store's copy (docs/design/epic.md) does not sign in with a Steam ticket: nothing to guard.
                if(const auto* m=sampler->base.map()){note((std::string("LOGIN Steam ticket guard off: the ")+m->name+" copy signs in without a Steam ticket\n").c_str());
                    health.ask("login_ticket_guard",false,now);health.nowText("login_ticket_guard",std::string("not needed: the ")+m->name+" copy signs in without Steam");}
                else if(mod::loginticket::install(*sampler,why)){note("LOGIN Steam ticket guard on: a ticket answer meant for another game on this Steam account no longer moves this game's sign-in\n");health.nowText("login_ticket_guard","on");}
                else{note(("LOGIN Steam ticket guard off: "+why+"\n").c_str());health.unsupported("login_ticket_guard","another game on this Steam account can leave this game's sign-in stuck on connecting ("+why+")",now);}}
            const auto c=mod::loginticket::counts();
            if(c.ignored!=loginGuardIgnored){
                loginGuardIgnored=c.ignored;
                if(c.ignored<=16||c.ignored%100==0)note(("LOGIN "+mod::loginticket::ignoredLine(c.last,c.lastHandle,c.lastOwn,c.lastLogin,c.ignored)+"\n").c_str());
                health.nowText("login_ticket_guard","on, "+std::to_string(c.ignored)+" answers for another game ignored");}}
        if(config.onlineServer.empty())return;
#ifndef MOD_FAKE_NETWORK
        if(!onlineApi&&!onlineTried){
            auto* sp=&*sampler;if(!onlineJob.ready([sp]{return mod::online::nativeApi(*sp);}))return;
            onlineTried=true;
            try{onlineApi=onlineJob.job.get();}
            catch(const std::exception& e){note((std::string("ONLINE unavailable: ")+e.what()+"\n").c_str());health.refuse("online_server","cannot connect the game to the group server (the game's online functions differ); shared structures, signs and the map need it",mod::nowMs());}}
#endif
        if(!onlineApi)return;
        // The game's own online service (game_service): its address, its bodies and its sign-in stay the game's. Nothing is pointed, patched or asked for here; the
        // player signs in, and agrees to that service's terms, in the game's own menu. (The lab's stand-in on this PC takes the service's place below.)
        const bool own=config.gameService&&config.serviceStandIn.empty();
        if(config.gameService&&!onlinePointed){
            std::string off;for(auto& k:config.serviceOff)off+=(off.empty()?"":", ")+k;
            note(("ONLINE the game's own service: left to the game; off here: "+(off.empty()?std::string("nothing"):off)+"\n").c_str());
            if(own)onlinePointed=true;}
        if(!onlinePointed){
            onlinePointed=true;
            if(config.gameService){
                if(!onlineApi->plain()||!onlineApi->point(config.serviceStandIn)){note("ONLINE unavailable: the stand-in's address not set\n");onlineApi.reset();return;}
                note(("ONLINE stand-in for the game's own service "+config.serviceStandIn+"\n").c_str());
            }else{
            if(!onlineApi->plain()||!onlineApi->point(config.onlineServer)){note("ONLINE unavailable: address or body functions not set\n");health.refuse("online_server","cannot connect the game to the group server (the game's online functions differ); shared structures, signs and the map need it",mod::nowMs());onlineApi.reset();return;}
            note(("ONLINE server "+config.onlineServer+"\n").c_str());
            // The group's server needs no Steam ticket (online.h ownTicket): none is asked for, and Steam in offline mode is no obstacle.
            const auto ticket=onlineApi->ticketless?onlineApi->ticketless():std::string();
            note(ticket.empty()?"ONLINE no Steam ticket is asked for: this server needs none\n":("ONLINE a Steam ticket is still asked for: "+ticket+"\n").c_str());
            freeBuildPatch();receivedPatch();serverWorldPatch();jobSavesPatch();structureSocialPatch();}}   // before the game can sign in or load a save: no answer has arrived yet
        auto st=onlineApi->state();
        if(onlineResume.tick(st)){
            bool done=onlineApi->resume&&onlineApi->resume();
            note(done?"ONLINE login task knocked back to step 3 by a Steam ticket answer not its own: signed in again (step 7)\n"
                     :"ONLINE login task knocked back to step 3: not resumed (state changed)\n");
            if(done)st=onlineApi->state();}
        if(!(st==onlineSeen)){
            onlineSeen=st;
            note(("ONLINE login task state "+std::to_string(st.taskState)+" step "+std::to_string(st.step)+" error "+std::to_string(st.error)+(st.signedIn()?" (signed in)":"")+"\n").c_str());}
        if(!own&&onlineAsk.tick(now,st))note(onlineApi->request()?"ONLINE sign-in asked\n":"ONLINE sign-in not asked: no login task\n");
    }
    void Runtime::freeBuildPatch() {
        if(!sampler||!config.freeBuild)return;
        auto* sp=&*sampler;
        freeBuild=mod::freebuild::apply(sampler->base,true,[sp](uint64_t at,uint8_t* out,size_t n){return sp->read(at,out,n);},mod::received::nativeCodeWrite());
        note((std::string("FREEBUILD ")+mod::freebuild::label(freeBuild)+"\n").c_str());
    }
    void Runtime::jobSavesPatch() {
        if(!sampler||!config.jobs||jobSavesTried)return;
        jobSavesTried=true;const auto why=mod::jobsaves::install(*sampler);
        note(why.empty()?"JOBSAVES on: a job's crates stay out of the saves\n":("JOBSAVES off: "+why+"\n").c_str());
    }
    void Runtime::serverWorldPatch() {
        if(config.serverWorld.empty()||!sampler||serverWorld)return;
#ifdef _WIN32
        static mod::serverworld::Filter filter(config.serverWorld);   // the game's code calls it for as long as it runs
        try{mod::serverworld::install(*sampler,filter);serverWorld=&filter;note("SERVERWORLD on: only this server's structures stand in the world\n");}
        catch(const std::exception& e){note((std::string("SERVERWORLD unavailable: ")+e.what()+"\n").c_str());health.refuse("server_world","cannot keep this server's structures apart from your save here; your own save's structures stay",mod::nowMs());config.serverWorld.clear();}
#else
        static mod::serverworld::Filter filter(config.serverWorld);serverWorld=&filter;note("SERVERWORLD on: only this server's structures stand in the world\n");
#endif
    }
    void Runtime::tickServerWorld(uint64_t now) {
        if(!serverWorld)return;
        if(!serverWorldLink){
            auto at=serverAt();if(!at){note("SERVERWORLD: no server address, its older structures stay hidden\n");serverWorld=nullptr;return;}
            const std::string target=at->base+api::WorldIds,token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            serverWorldLink=std::make_unique<mod::serverworld::Link>([=]{auto r=mod::strand::get(address,port,target,token,mod::strand::ConnectMs);return mod::serverworld::Result{r.status,r.body};},*serverWorld,config.serverWorld,[this](const std::string& s){note(s.c_str());});
        }
        const auto seen=mod::serverworld::stats();
        if(seen.saves!=serverWorldSaves){serverWorldSaves=seen.saves;note(("SERVERWORLD save: left out "+std::to_string(seen.leftOut)+" of the server's records\n").c_str());}
        if(now>=serverWorldNotedAt+60000&&seen.refused!=serverWorldRefused){serverWorldNotedAt=now;serverWorldRefused=seen.refused;std::ostringstream o;o<<"SERVERWORLD kept out: asked "<<seen.asked<<" refused "<<seen.refused<<" loads "<<seen.loads<<" saves "<<seen.saves<<" left out of the last "<<seen.leftOut<<" listed "<<serverWorld->listed()<<"\n";note(o.str().c_str());}
    }
    void Runtime::receivedPatch() {
        if(!sampler||config.gameService||!mod::received::early(config.buildReceived,!config.onlineServer.empty()))return;   // what that service hands the game keeps the game's own checks
        receivedEarly=mod::received::patchAnswers(*sampler,sampler->base,mod::received::nativeCodeWrite());
        note(mod::received::line(receivedEarly).c_str());
    }
    void Runtime::tickReceived() {
        bool on=sampler&&!config.gameService&&mod::received::active(config.buildReceived,!config.onlineServer.empty(),onlineSeen.signedIn());
        if(on!=receivedOn){receivedOn=on;if(config.buildReceived)note(on?"RECEIVED on: structures this server hands the game are built at once\n":"RECEIVED off: not signed in to the server\n");}
        if(!on)return;
        if(!receivedWrite)receivedWrite=mod::received::nativeWrite();
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
        auto t0=mod::nowUs();
        for(auto& c:receivedBuilder.step(*sampler,sampler->base,imageSize,receivedWrite))note(mod::received::Builder::line(c).c_str());
        if(!receivedTimed){receivedTimed=true;std::ostringstream o;o<<"RECEIVED first scan: "<<(mod::nowUs()-t0)/1000.<<" ms\n";note(o.str().c_str());}
    }
    void Runtime::structureSocialApply(const mod::own_strand::Structure& s,const mod::structure_social::Metadata& social) {
        auto was=structureSocialMemo.find(s.online);const bool had=was!=structureSocialMemo.end();
        const uint64_t object=had?was->second.object:0;const int64_t likes=had?was->second.social.likes:-1;
        if(!mod::structure_social::apply(*sampler,s,social,*structureSocial,&structureSocialMemo)){
            if(structureSocialRefused.size()<256&&structureSocialRefused.insert(s.online).second)note(("STRUCTURE SOCIAL not applied to "+s.online+" (record changed, or no builder or likes from the server)\n").c_str());
            return;}
        auto now=structureSocialMemo.find(s.online);
        if(now!=structureSocialMemo.end()&&(!had||now->second.object!=object||now->second.social.likes!=likes)){
            std::ostringstream o;o<<"STRUCTURE SOCIAL "<<s.online<<" record "<<s.record.id<<" builder "<<social.creator<<" \""<<social.name<<"\" likes "<<social.likes<<" user "<<now->second.creator<<" key "<<now->second.key<<"\n";note(o.str().c_str());}
    }
    void Runtime::structureSocialPatch() {
        if(!sampler||!config.buildSocial||!config.buildReceived||config.onlineServer.empty())return;
        auto* sp=&*sampler;
        auto byte=mod::received::nativeCodeWrite();   // byte by byte, once, before the game signs in (as the changes beside it)
        const bool on=mod::structure_social::patchHistory(sampler->base,[sp](uint64_t at,uint8_t* out,size_t n){return sp->read(at,out,n);},
            [byte](uint64_t at,const uint8_t* in,size_t n){for(size_t i=0;i<n;++i)if(!byte(at+i,in[i]))return false;return true;});
        note(on?"STRUCTURE SOCIAL native like history every 3 s (awards and notices stay native)\n":"STRUCTURE SOCIAL history pace unavailable: code differs or write refused\n");
    }
    // What this player built, said to the group's server by the mod: his game uploads to its own service only (strandsay.h).
    void Runtime::tickStrandSay(uint64_t now) {
        if(!config.gameService||!config.buildReceived||config.strandToken.empty()||!sampler)return;
        if(strandSaying.valid()&&strandSaying.wait_for(std::chrono::seconds(0))==std::future_status::ready){
            std::pair<int,std::string> got{0,""};try{got=strandSaying.get();}catch(const std::exception&){}
            const auto had=strandSay.added,gone=strandSay.removed,no=strandSay.refused;
            const bool good=strandSay.answered(got.first,got.second,now);
            if(!good&&!strandSayFailed)note(("STRANDSAY no good answer ("+std::to_string(got.first)+"): asked again\n").c_str());
            strandSayFailed=!good;
            if(strandSay.added!=had||strandSay.removed!=gone||strandSay.refused!=no){std::ostringstream o;
                o<<"STRANDSAY "<<strandSay.added-had<<" said, "<<strandSay.removed-gone<<" gone, "<<strandSay.refused-no<<" refused; "<<strandSay.said()<<" of this player's on the server\n";note(o.str().c_str());}}
        if(strandSaying.valid()||now<strandSayAt+mod::strandsay::LookMs||!cache.available||cache.gated||inEvent)return;
        strandSayAt=now;
        auto at=serverAt();if(!at)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
        const auto anchor=anchorNow();
        auto body=strandSay.look(mod::own_strand::readStructures(*sampler,sampler->base,imageSize),anchor.pose.position,anchor.entity&&anchor.pose.available,now);
        if(!body)return;
        const std::string target=at->base+api::Built,token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
        strandSaying=std::async(std::launch::async,[=,text=std::move(*body)]{auto r=mod::strand::post(address,port,target,token,text,mod::strand::ConnectMs);return std::pair<int,std::string>{r.status,r.body};});
    }
    void Runtime::tickLiveBuild(uint64_t now) {
        // The notice token is all the reads need: the game's own sign-in may come and go (one more game on the same
        // Steam account ends it), what others build still arrives.
        if(!config.buildReceived||config.strandToken.empty()||config.onlineServer.empty()||!sampler)return;
        if(!liveReader){
            auto at=serverAt();if(!at)return;
            const std::string target=at->base+api::Built,token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            liveReader=std::make_unique<mod::livebuild::Reader>([=](const std::string& since){
                auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);
                return mod::livebuild::Result{r.status,r.body};},[this](const std::string& s){note(s.c_str());});
            note("LIVEBUILD on: what other players build here is built at once\n");
        }
        for(auto& a:liveReader->take()){
            if(config.gameService)if(const unsigned out=mod::livebuild::onlySaid(a);out&&!liveUnsaid){liveUnsaid=true;note(("LIVEBUILD "+std::to_string(out)+" structures of friends who play without the game's own online service are left out: that service does not know them\n").c_str());}
            livePlan.take(a);
            if(!a.pieces.empty()||!a.removed.empty()||a.skipped){std::ostringstream o;o<<"LIVEBUILD read "<<(a.full?"all":"changes")<<": "<<a.pieces.size()<<" structures, "<<a.removed.size()<<" removed"<<(a.skipped?", "+std::to_string(a.skipped)+" not understood":"")<<(a.more?" (more on the server)":"")<<"\n";note(o.str().c_str());}
        }
        if(now<liveStepAt+mod::activeTimers().liveBuildStepMs||livePlan.idle())return;
        liveStepAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        if(!constructServed&&!liveTried){liveTried=true;
            try{constructServed=mod::puppet::nativeConstructServed(*sampler);}catch(const std::exception& e){note((std::string("LIVEBUILD unavailable: ")+e.what()+"\n").c_str());health.refuse("build_received","other players' new structures do not appear while you play here (the game's build call differs); they appear after a reload",mod::nowMs());}}
        if(!constructServed)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
        std::vector<mod::livebuild::Seen> seen;
        if(config.buildSocial&&!structureSocial&&!structureSocialTried){structureSocialTried=true;
#ifndef MOD_FAKE_NETWORK
            try{structureSocial=mod::structure_social::nativeCalls(*sampler);note("STRUCTURE SOCIAL native builder names and likes on\n");}
            catch(const std::exception& e){note((std::string("STRUCTURE SOCIAL unavailable: ")+e.what()+"\n").c_str());health.refuse("build_social","likes on structures do not reach the others here (the game's like calls differ)",mod::nowMs());}
#endif
        }
        for(auto& s:mod::own_strand::readStructures(*sampler,sampler->base,imageSize)){
            if(structureSocial)if(auto p=livePlan.find(s.online))structureSocialApply(s,p->social);
            mod::livebuild::Seen v;v.online=s.online;v.owner=s.owner;v.state=s.record.state;v.position=s.record.at.position;v.id=s.record.id;v.object=s.record.object;seen.push_back(std::move(v));}
        auto anchor=anchorNow();
        auto step=livePlan.step(seen,anchor.pose.position,anchor.entity&&anchor.pose.available,now);
        for(auto& p:step.build){
            mod::puppet::Transform t;t.position=p.at.position;t.rotation=p.at.rotation;
            uint32_t id=constructServed(p.type,t,p.id,p.data?&*p.data:nullptr);++liveBuilt;livePlan.made(p.id,id);
            std::ostringstream o;o<<"LIVEBUILD built "<<p.id<<" type "<<int(p.type)<<" record "<<id<<" at "<<p.at.position[0]<<","<<p.at.position[1]<<","<<p.at.position[2];
            if(p.data&&mod::livebuild::isRope(p.type))o<<" rope "<<(*p.data)[0]<<" m along "<<(*p.data)[1]<<","<<(*p.data)[2]<<","<<(*p.data)[3];
            else if(p.data)o<<" angle "<<(*p.data)[1]<<" rad";
            o<<"\n";note(o.str().c_str());
        }
        // The game's own find built a structure the mod had built: the mod's copy goes, exactly that object.
        if(!step.extra.empty()&&!liveWrite){
            try{auto writable=mod::mulegoal::nativeWritable();auto poke=mod::mulegoal::nativePoke();
                liveWrite=[writable,poke](uint64_t a,const void* from,size_t n){if(!writable(a,n))return false;poke(a,from,n);return true;};}
            catch(const std::exception& e){note((std::string("LIVEBUILD second copies stay: ")+e.what()+"\n").c_str());}}
        for(auto& x:step.extra){
            auto* sp=&*sampler;
            const bool gone=liveWrite&&mod::livebuild::takeDown([sp](uint64_t a,void* o,size_t n){return sp->read(a,o,n);},liveWrite,sampler->base,x);
            if(gone)++liveRemoved;
            std::ostringstream o;o<<"LIVEBUILD "<<x.online<<" stands twice (the game's find built it again): this mod's record "<<x.id<<(gone?" taken down":" left (not written)")<<"\n";note(o.str().c_str());
        }
        for(auto& r:step.remove){
            if(!unconstruct)break;
            mod::puppet::Transform t;t.position=r.position;t.rotation={1,0,0,0,1,0,0,0,1};
            unconstruct({-1.5f,-1.5f,-3,0},{1.5f,1.5f,3,0},t,false,false,true);++liveRemoved;   // Net only, a 3 m box
            std::ostringstream o;o<<"LIVEBUILD removed "<<r.online<<" at "<<r.position[0]<<","<<r.position[1]<<","<<r.position[2]<<"\n";note(o.str().c_str());
        }
        for(auto& id:step.givenUp)note(("LIVEBUILD given up: "+id+" did not stand after "+std::to_string(mod::livebuild::TriesPerPiece)+" asks\n").c_str());
        if(step.twice!=liveTwice){liveTwice=step.twice;note(("LIVEBUILD records with one online id twice: "+std::to_string(step.twice)+"\n").c_str());}
    }
    void Runtime::tickGroupSigns(uint64_t now) {
        if(!config.groupSigns||config.strandToken.empty()||config.onlineServer.empty()||!sampler)return;
        if(!signReader){
            auto at=serverAt();if(!at)return;
            #ifndef MOD_MUTANT_SIGNS_TOKEN
            const std::string target=at->base+api::Signs,token=config.strandToken;
#else
            const std::string target=at->base+api::Signs,token;
#endif
            const uint32_t address=at->address;const uint16_t port=at->port;
            signReader=std::make_unique<mod::groupsigns::Reader>([=](const std::string& since){
                auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);
                return mod::groupsigns::Result{r.status,r.body};},[this](const std::string& s){note(s.c_str());});
            note("SIGNS on: signs other players put up here stand at once\n");
        }
        for(auto& a:signReader->take()){
            signPlan.take(a);
            if(!a.signs.empty()||!a.removed.empty()||a.skipped){std::ostringstream o;o<<"SIGNS read "<<(a.full?"all":"changes")<<": "<<a.signs.size()<<" signs, "<<a.removed.size()<<" removed"<<(a.skipped?", "+std::to_string(a.skipped)+" not understood":"")<<(a.more?" (more on the server)":"")<<"\n";note(o.str().c_str());}
        }
        if(now<signStepAt+mod::activeTimers().groupSignsStepMs||signPlan.idle())return;
        signStepAt=now;
        if(!cache.available||cache.gated||inEvent)return;
        if(!signGame&&!signTried){signTried=true;
            try{signGame=mod::groupsigns::openGame(*sampler);}catch(const std::exception& e){note((std::string("SIGNS unavailable: ")+e.what()+"\n").c_str());health.refuse("group_signs","other players' signs do not appear at once here (the game's sign calls differ)",mod::nowMs());}}
        if(!signGame)return;
        auto anchor=anchorNow();
        auto step=signPlan.step(signGame->held(),anchor.pose.position,anchor.entity&&anchor.pose.available,now);
        for(auto& s:step.make){
            auto made=signGame->make(s);std::ostringstream o;
            if(made.ok){++signsMade;o<<"SIGNS put up "<<s.id<<" kind "<<s.kind<<" comments "<<s.comments.size()<<" at "<<s.at.position[0]<<","<<s.at.position[1]<<","<<s.at.position[2]<<"\n";}
            else{++signsRefused;if(!made.transient)signPlan.refused(s.id);o<<"SIGNS refused "<<s.id<<": "<<made.why<<"\n";}
            note(o.str().c_str());}
        for(auto& r:step.remove){
            if(signGame->remove(r)){++signsRemoved;note(("SIGNS taken down "+r.id+"\n").c_str());}
            else note(("SIGNS not taken down "+r.id+": it moved in the game's list, tried again with the next read\n").c_str());}
        for(auto& u:step.update)if(signGame->update(u)){std::ostringstream o;o<<"SIGNS likes "<<u.sign.id<<":";for(auto& c:u.sign.comments)o<<" "<<c.likes;o<<"\n";note(o.str().c_str());}
        for(auto& id:step.givenUp)note(("SIGNS given up: "+id+" did not stand after "+std::to_string(mod::groupsigns::TriesPerSign)+" tries\n").c_str());
    }
    void Runtime::tickGroupZiplines(uint64_t now){
        if(!config.groupZiplines||!sampler||now<zipAt+mod::activeTimers().ziplinesStepMs)return;
        zipAt=now;
        auto* courier=groupCourier();if(!courier)return;
        zipLevels.hear(std::exchange(zipReads,{}));   // keep levels through loads and until their ziplines arrive
        if(!cache.available||cache.gated||inEvent)return;
        if(!zipTried){zipTried=true;
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
            try{zipApi=mod::ziplines::nativeApi(*sampler);note("ZIPLINES on: links between players' ziplines are checked and repaired\n");}
            catch(const std::exception& e){note((std::string("ZIPLINES repair unavailable, links only read: ")+e.what()+"\n").c_str());health.refuse("group_ziplines","broken zipline links of other players are not repaired here; their ziplines you can reach still show",mod::nowMs());}
#elif defined(MOD_FAKE_NETWORK)
            zipApi=fakeZips.api();
#else
            note("ZIPLINES on: links only read (no game to call)\n");
#endif
        }
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
#ifdef MOD_FAKE_NETWORK
        auto all=fakeZips.all;
#else
        auto all=mod::ziplines::read(*sampler,sampler->base,imageSize);
#endif
        if(!levelTried){levelTried=true;
#ifdef MOD_FAKE_NETWORK
            levelApi.raise=[this](uint64_t object,uint32_t level){return fakeZips.raise(object,level)?std::string("raised"):std::string("missing");};
#else
            try{levelApi=mod::roads::nativeLevels(*sampler);}catch(const std::exception& e){note((std::string("ZIPLINES upgrades unavailable: ")+e.what()+"\n").c_str());health.refuse("group_ziplines","zipline upgrades of other players do not reach you here (the game's level call differs)",mod::nowMs());}
#endif
        }
        if(levelApi.raise)for(auto& l:zipLevels.step(all)){
            const auto done=levelApi.raise(l.object,l.level);
            note(("ZIPLINES another player raised "+l.online+" to level "+std::to_string(l.level)+": "+done+"\n").c_str());}
        auto c=mod::ziplines::check(all);auto step=zipKeeper.step(all,c);
        unsigned linked=0,unlinked=0;
        if(zipApi){for(auto& p:step.unlink)unlinked+=zipApi->unlink(p.from,p.to);for(auto& p:step.link)linked+=zipApi->link(p.from,p.to);}
        const std::string text=mod::ziplines::line(c);
        if(text!=zipNoted){zipNoted=text;note(text.c_str());}
        if(linked||unlinked){std::ostringstream o;o<<"ZIPLINES repaired: "<<linked<<" linked, "<<unlinked<<" unlinked with the game's routine\n";note(o.str().c_str());}
        if(!step.givenUp.empty())note(("ZIPLINES given up on "+std::to_string(step.givenUp.size())+" links after "+std::to_string(mod::ziplines::TriesPerPair)+" tries\n").c_str());
        if(!step.say.empty()){std::vector<mod::groupevents::Event> out;
            for(auto& l:step.say){out.push_back({"level",mod::groupevents::levelKey(l.online),int64_t(l.level)});note(("ZIPLINES "+l.online+" is level "+std::to_string(l.level)+" here -> server\n").c_str());}
            courier->send(std::move(out));}
        const auto command=modFolder/"puppet.zipline";
        if(!modFolder.empty()&&commandWaiting(command)){
            auto words=takeCommand(command);
            if(words.find("links")==0&&words.find(mod::runStamp())!=std::string::npos)for(auto& row:mod::ziplines::dump(all))note(row.c_str());
            else note("ZIPLINES ignored command for another process\n");}
    }
    std::vector<mod::vehicleload::Target> Runtime::loadTargets(){
        std::vector<mod::vehicleload::Target> out;std::set<uint64_t> riding;
        for(auto& s:othersShown){
            if(!s.visible||!s.render.visible)continue;
            const auto& st=s.render.state;
            if(config.othersVehicles&&st.vehicle){auto v=mod::ride::vehicleTransform(st.position,st.vehicleOffset,st.vehicleAngles);
                out.push_back({s.id,st.vehicle,v.position,v.rotation,s.name});riding.insert(s.id);}
            if(config.othersCarts&&s.animation){auto body=mod::puppet::fromState(st.position,st.yaw).position;
                for(size_t i=0;i<s.animation->animation.cartCount;++i){auto c=mod::carts::place(s.animation->animation.carts[i],body);
                    out.push_back({s.id,mod::vehicleload::CartKind,c.position,c.rotation,s.name});}}}
        if(fleet)for(auto& v:fleet->vehicles())if(!riding.count(v.id)&&v.at.position!=std::array<double,3>{}){
            std::string name;for(auto& s:othersShown)if(s.id==v.id)name=s.name;
            out.push_back({v.id,v.kind,v.at.position,v.at.rotation,name});}
        return out;
    }
    void Runtime::setupLoad(){
#ifndef MOD_FAKE_NETWORK
        std::shared_ptr<mod::vehicleload::Native> native;
#ifdef _WIN32
        try{native=std::make_shared<mod::vehicleload::Native>(mod::vehicleload::nativeLoad(*sampler));}
        catch(const std::exception& e){note((std::string("LOAD the game's load call is not used (")+e.what()+"): cases are set down beside the vehicle\n").c_str());}
#endif
        loadFind=[this](mod::vehicleload::Dest d,const std::array<double,3>& place)->std::optional<mod::vehicleload::Own>{
            auto all=mod::vehicleload::readCarriers(*sampler,sampler->base);
            auto said=[this](const mod::vehicleload::Carrier& c,const char* how){
                std::ostringstream o;o<<"LOAD own carrier "<<c.id<<" type "<<c.type<<" slots";for(auto t:c.slots)o<<" "<<int(t);o<<" -> slot "<<int(c.slot)<<how<<"\n";note(o.str().c_str());};
            // The vehicle he rides, else the one he last rode when it stands near the offer: its own carrier (vehicleload.h).
            const bool riding=localVehicle.riding&&localVehicle.entity;
            const uint64_t vehicle=riding?localVehicle.entity:loadRidden;std::vector<uint64_t> rode;
            if(d==mod::vehicleload::Dest::Vehicle&&vehicle){
                std::array<double,3> at=localVehicle.position;
                const bool near=riding||(sampler->read(vehicle+mod::game::Entity::Position,at.data(),24)&&std::isfinite(at[0])&&std::isfinite(at[1])&&std::isfinite(at[2])
                                          &&std::hypot(at[0]-place[0],at[1]-place[1],at[2]-place[2])<=mod::vehicleload::OwnReachMetres);
                if(near)rode=mod::vehicleload::entityCarriers(*sampler,vehicle);
                if(auto c=mod::vehicleload::ridden(d,rode,all)){said(*c,riding?" (the vehicle they ride)":" (the vehicle they last rode)");return mod::vehicleload::Own{c->placed?c->at:at,c->id,c->slot};}}
            std::set<uint64_t> drawn;if(fleet)for(auto& v:fleet->vehicles())drawn.insert(v.entity);
            if(auto c=mod::vehicleload::own(d,place,all,otherCartIds(),drawn)){said(*c,"");return mod::vehicleload::Own{c->at,c->id,c->slot};}
            note(("LOAD no carrier of theirs found: "+mod::vehicleload::describe(all,rode)+"\n").c_str());
            if(d==mod::vehicleload::Dest::Vehicle&&riding)return mod::vehicleload::Own{localVehicle.position,0,mod::vehicleload::NoSlot};   // under him, its carrier not found
            return std::nullopt;};
        loadedOn=[this](uint32_t index)->std::optional<uint32_t>{uint64_t m=0;if(!sampler->read(cargoManagerSlot,&m,8)||!m)return std::nullopt;return mod::vehicleload::holder(*sampler,m,index);};
        loadAct=[this,native](const mod::vehicleload::Act& a){
            if(!native)return;
            uint64_t m=0;if(!sampler->read(cargoManagerSlot,&m,8)||!m)return;
            uint64_t slot=0;for(auto& c:mod::vehicleload::readCarriers(*sampler,sampler->base))if(c.id==a.carrier)slot=mod::vehicleload::slotOf(*sampler,c,a.slot);
            std::ostringstream o;o<<"LOAD record "<<a.index<<" carrier "<<a.carrier<<" slot "<<int(a.slot);
            if(!slot){note((o.str()+": the carrier or its slot is gone, left beside it\n").c_str());return;}
            if(!native->fits(mod::vehicleload::recordAddress(m,a.index),slot)){note((o.str()+": does not fit (the game's own test), left beside it\n").c_str());return;}
            native->queue(mod::vehicleload::request(a.index,a.carrier,a.slot));note((o.str()+": load asked\n").c_str());};
#else
        loadFind=[this](mod::vehicleload::Dest d,const std::array<double,3>& place)->std::optional<mod::vehicleload::Own>{
            if(auto c=mod::vehicleload::own(d,place,fakeCarriers))return mod::vehicleload::Own{c->at,c->id,c->slot};
            return std::nullopt;};
        loadedOn=[this](uint32_t index)->std::optional<uint32_t>{
#ifdef MOD_MUTANT_VEHICLELOAD_GROUP
            (void)index;if(!fakeCarriers.empty())return fakeCarriers.front().id;   // the mutant: never reads the record
#endif
            auto f=fakeOnto.find(index);if(f==fakeOnto.end())return std::nullopt;return f->second;};
        loadAct=[this](const mod::vehicleload::Act& a){
            if(fakeFull.count(a.carrier))return;
            for(auto& c:fakeCarriers)if(c.id==a.carrier&&c.slot==a.slot){
                for(auto& r:fakeHand)if(r.index==a.index){fakeOnto[a.index]=a.carrier;r.state=8u<<8|mod::cargo::SharedKind;}
                for(auto& r:fakeLedger)if(r.index==a.index){fakeOnto[a.index]=a.carrier;r.state=8u<<8|mod::cargo::SharedKind;}}};
#endif
        loadDesk=std::make_unique<mod::vehicleload::Desk>(config.playerId,mod::handover::hex(nonce()).substr(6)+"v");
        note(("LOAD on: "+keyName(config.handoverKey)+" next to another player's vehicle or floating carrier loads the cargo held onto it\n").c_str());
    }
    void Runtime::stopHandPrompt(const char* why,uint64_t now){
        for(const auto& line:handPrompt.stop(why,now))note((line+"\n").c_str());
    }
    void Runtime::tickGroupHandover(uint64_t now){
        if(!config.groupHandover||!crowd||!sampler){stopHandPrompt("hand-over off",now);return;}
        if(!handDesk){
            auto at=serverAt();if(!at)return;
#ifndef MOD_FAKE_NETWORK
            if(!cargoGive||!cargoDelete||!cargoCreate||!cargoManagerSlot){
                if(!handNoted){handNoted=true;note("HANDOVER unavailable: the game's cargo calls were not found\n");health.refuse("group_handover","cannot hand cargo over here (the game's cargo calls were not found)",mod::nowMs());}
                return;}
            handRecords=[this](bool full){
                uint64_t manager=0;if(!sampler->read(cargoManagerSlot,&manager,8)||!manager)return std::vector<mod::cargo::Record>{};
                (void)full;return cargoSnap.take(*sampler,manager,cargoManagerVtable,mod::nowMs(),mod::activeTimers().cargoFullScanMs);};
            handCarried=[this]()->std::optional<std::vector<mod::carry::Item>>{
                auto anchor=anchorNow();uint64_t manager=0;
                if(!anchor.entity||!sampler->read(cargoManagerSlot,&manager,8)||!manager)return std::nullopt;
                return mod::carry::readCarried(*sampler,anchor.entity,sampler->base+mod::carry::ComponentVtable,manager);};
            handRemove=[this](uint32_t index){cargoDelete(index);};
            handGive=[this](uint32_t hash){cargoGive(hash);};
            handDrop=[this](uint32_t hash,const std::array<double,3>& p){mod::puppet::Transform t;t.position=p;t.rotation={1,0,0,0,1,0,0,0,1};cargoCreate(hash,t);};
#else
            handRecords=[this](bool){auto all=fakeHand;all.insert(all.end(),fakeLedger.begin(),fakeLedger.end());return all;};   // the fake porter's load: what mod_test_hand_set put there (gear, orders: not the ledger's) and the ledger's cases (mod_test_cases)
            // The fake porter's carrier: what mod_test_hand_set put in a slot, in its order (the last on top), else nothing
            // readable (the records alone, as before).
            handCarried=[this]()->std::optional<std::vector<mod::carry::Item>>{
                if(fakeHandSlots.empty())return std::nullopt;
                std::vector<mod::carry::Item> v;uint8_t level=0;
                for(auto& x:fakeHand){if(mod::cargo::location(x)!=mod::cargo::OnPorter)continue;auto s=fakeHandSlots.find(x.index);
                    mod::carry::Item i;i.hash=x.hash;i.index=x.index;i.slot=s==fakeHandSlots.end()?1:s->second;i.level=level++;v.push_back(i);}
                return v;};
            handRemove=[this](uint32_t index){for(auto it=fakeHand.begin();it!=fakeHand.end();++it)if(it->index==index){fakeHand.erase(it);return;}
                for(auto it=fakeLedger.begin();it!=fakeLedger.end();++it)if(it->index==index){fakeLedger.erase(it);return;}};
            handGive=[this](uint32_t hash){mod::cargo::Record r;r.index=fakeHandNext++;r.hash=hash;r.state=uint32_t(mod::cargo::OnPorter)<<8|mod::cargo::SharedKind;fakeHand.push_back(r);};
            handDrop=[this](uint32_t hash,const std::array<double,3>& p){mod::cargo::Record r;r.index=fakeHandNext++;r.hash=hash;r.position=p;r.state=uint32_t(mod::cargo::InWorld)<<8|mod::cargo::SharedKind;fakeHand.push_back(r);};
#endif
            const std::string target=at->base+api::Handover,token=config.strandToken,relay=mod::handover::hex(config.playerId);
            const uint32_t address=at->address;const uint16_t port=at->port;
            handCourier=std::make_unique<mod::handover::Courier>(
                [=]{auto r=mod::strand::get(address,port,target+"?relay="+relay,token,mod::strand::ConnectMs);return mod::handover::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::handover::Result{r.status,r.body};});
            handDesk=std::make_unique<mod::handover::Desk>(config.playerId,mod::handover::hex(nonce()).substr(6)+"n");
            note(("HANDOVER on: "+keyName(config.handoverKey)+" hands the cargo held to the nearest player within 4 m, or takes what one offers\n").c_str());
        }
        if(config.groupLoad&&!loadDesk)setupLoad();
        if(localVehicle.riding&&localVehicle.entity)loadRidden=localVehicle.entity;
        for(auto& r:handCourier->replies()){if(r.say.dest.empty())handDesk->answered(r,now);else if(loadDesk)loadDesk->answered(r,now);}
        for(auto& a:handCourier->reads()){handDesk->read(a,now);if(loadDesk)loadDesk->read(a,now);}
        handCourier->quick(handDesk->busy()||(loadDesk&&loadDesk->busy()));
        // Nothing is done to the game while it is not in play: the answers and reads wait in the Desk.
        if(!cache.available||cache.gated||inEvent){stopHandPrompt("not in play",now);return;}
        auto game=[](const std::array<double,3>& a){return std::array<double,3>{a[0],a[2],a[1]};};   // the core's State axes -> game axes
        const auto here=game(cache.local.position);
        auto handle=[&](mod::handover::Step st){
            for(auto& l:st.log)note((l+"\n").c_str());
            for(auto& l:st.lines)handoverLines.push_back(l);
            for(auto& a:st.act){
#ifndef MOD_MUTANT_HANDOVER_GROUP
                if(a.kind==mod::handover::Act::Remove)handRemove(a.index);
#else
                if(a.kind==mod::handover::Act::Remove){}   // the mutant: the giver's game never takes the item out
#endif
                else if(a.kind==mod::handover::Act::Give)handGive(a.hash);
                else handDrop(a.hash,here);}
            handCourier->send(std::move(st.say));};
        auto handleLoad=[&](mod::vehicleload::Step st){
            for(auto& l:st.log)note((l+"\n").c_str());
            for(auto& l:st.lines)handoverLines.push_back(l);
            for(auto& a:st.act){
                if(a.kind==mod::vehicleload::Act::Remove)handRemove(a.index);
                else if(a.kind==mod::vehicleload::Act::Load)loadAct(a);
                else handDrop(a.hash,a.at);}   // Drop (back at the giver's feet), Make (beside the owner's vehicle)
            handCourier->send(std::move(st.say));};
        // Refresh the Desk first, then use one set of inputs for the display and any press this tick.
        if(now-handReadAt>=250){
            handReadAt=now;const bool full=!handFullAt||now-handFullAt>=mod::activeTimers().cargoFullScanMs;if(full)handFullAt=now;
            handSeen=handRecords(full);
            handle(handDesk->step(handSeen,here,int64_t(gameArea),now));
            if(loadDesk)handleLoad(loadDesk->step(handSeen,here,int64_t(gameArea),loadFind,loadedOn,now));
        }
        std::vector<mod::handover::Near> nearby;
        for(auto& o:othersShown){
            mod::handover::Near n{o.id,game(o.render.state.position),o.visible,o.name};
            // A full wire summary can be truncated at MaxEntries; never present that sum as a total.
            n.cases=mod::handprompt::caseCount(o.carried);
            nearby.push_back(std::move(n));
        }
        auto records=handSeen;
#ifndef MOD_FAKE_NETWORK
        for(auto& r:records)if(mod::cargo::location(r)==mod::cargo::OnPorter&&mod::cargo::gearKind(mod::cargo::kind(r))&&r.def){
            uint8_t c=0;if(sampler->read(r.def+mod::game::DSGameBaggageListItem::TypeOfCase,&c,1))r.caseType=c;}
#endif
        const auto choice=mod::handover::choose(handCarried(),records);
        // Share the exact vehicle priority with the key; carried gear always goes to a player.
        std::optional<mod::vehicleload::Target> aimed;
        const bool loadable=loadDesk&&!handDesk->keyBusy()&&!choice.gear;
        if(loadable)aimed=mod::vehicleload::aim(here,loadTargets());
        const bool loadOwns=loadable&&(aimed||loadDesk->offerOpen());
        const bool handPressed=handKeyShared()?handKeyNow==mod::carryplayer::KeyOwner::Handover   // routeHandKey: H shared with carrying
                                              :handEdge.pressed(keyFree(config.handoverKey)&&modKey(config.handoverKey),now);
        if(handPressed){
            if(choice.gear){uint8_t c=mod::cargo::NoCase;for(auto& r:records)if(r.index==choice.index)c=r.caseType;
                note(("HANDOVER gear chosen: item "+std::to_string(choice.hash)+" record "+std::to_string(choice.index)+" case type "+std::to_string(c)+"\n").c_str());}
            // The key's target: an offer shown or his own hand-over first; else his load offer, or a vehicle he stands next
            // to (cargo only: gear goes to a player); else the nearest player (the hand-over).
            // With the case ledger a ledger case is handed to a player by the ledger's `give` (caseHandOver), never by the Desk; a
            // vehicle aimed at (group_load, which the ledger does not take over) or a load offer open still has the key first.
#ifdef MOD_MUTANT_VEHICLELOAD_PRECEDENCE
            if(config.caseLedger&&caseHandOver(choice,mod::handover::nearest(here,nearby),now)){}   // the mutant: the ledger's give first, a vehicle aimed at is not loaded
            else
#endif
            if(loadOwns)
                handleLoad(loadDesk->press(choice,aimed,here,int64_t(gameArea),now));
#ifndef MOD_MUTANT_VEHICLELOAD_PRECEDENCE
            else if(config.caseLedger&&caseHandOver(choice,mod::handover::nearest(here,nearby),now)){}
#endif
            else handle(handDesk->press(choice,mod::handover::nearest(here,nearby),here,int64_t(gameArea),now));}
        if(promptRow.active()){stopHandPrompt("prompt lab",now);return;}
        if(!handPromptBound){
            mod::hudrow::RowHook h;
            try{h=mod::hudrow::rowHook(*sampler);}catch(const std::exception& e){h.unavailable=e.what();}
            handPrompt.bind(std::move(h));handPromptBound=true;
        }
        const auto anchor=anchorNow();mod::hudrow::RowPicture picture;
        picture.play=inWorldNow()&&anchor.pose.available;picture.world=anchor.pose.available?anchor.entity:0;
        const bool carryOwns=handKeyShared()&&mod::carryplayer::keyOwner(true,true,carryLink.role(),carryTargetNow().has_value())!=mod::carryplayer::KeyOwner::Handover;
        const bool promptLoadOwns=handPressed&&loadDesk?
            !handDesk->keyBusy()&&!choice.gear&&(loadDesk->offerOpen()||mod::vehicleload::aim(here,loadTargets()).has_value()):loadOwns;
        const bool keyOwned=keyFree(config.handoverKey)&&config.handoverKey==mod::handover::Key&&!carryOwns&&!promptLoadOwns;
        auto d=mod::handprompt::decide(*handDesk,choice,nearby,here,mod::hudrow::inputSource(*sampler,sampler->base,anchor.entity),keyOwned);
        d.heading=feedWords(d.heading);d.action=feedWords(d.action);
        for(const auto& line:handPrompt.tick(config.handoverPrompt,d,picture,now))note((line+"\n").c_str());
    }
    bool Runtime::parkedReady(){
        if(!config.parkedVehicles||!sampler)return false;
        if(!parkedTried){parkedTried=true;
#ifdef MOD_FAKE_NETWORK
            parkedApi=fakeParkedApi();
#else
            try{parkedApi=mod::parked::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("PARKED unavailable: ")+e.what()+"\n").c_str());health.refuse("parked_vehicles","a vehicle you leave is not offered to the others here (the game's vehicle calls differ)",mod::nowMs());}
#endif
        }
        return bool(parkedApi);
    }
    void Runtime::tickParked(uint64_t now){
        if(!config.parkedVehicles||config.strandToken.empty()||config.onlineServer.empty()||!sampler)return;
        if(!parkedReady())return;
        if(!parkedCourier){
            auto at=serverAt();if(!at)return;
            const std::string target=at->base+api::Vehicles,token=config.strandToken;const uint32_t address=at->address;const uint16_t port=at->port;
            parkedPlan=std::make_unique<mod::parked::Plan>();
            parkedCourier=std::make_unique<mod::parked::Courier>(
                [=](const std::string& since){auto r=mod::strand::get(address,port,target+(since.empty()?std::string():"?since="+since),token,mod::strand::ConnectMs);return mod::parked::Result{r.status,r.body};},
                [=](const std::string& body){auto r=mod::strand::post(address,port,target,token,body,mod::strand::ConnectMs);return mod::parked::Result{r.status,r.body};},
                [this](const std::string& s){note(s.c_str());});
            note("PARKED on: vehicles this porter leaves are shared through the server, the others' stand here\n");
        }
        for(auto& a:parkedCourier->answered()){
            auto backs=parkedPlan->answered(a.local,a.id);parkedBacks+=backs.size();parkedCourier->send(std::move(backs));
            note(("PARKED left vehicle "+std::to_string(a.local)+(a.id.empty()?" refused by the server: it stays in this world only":" is "+a.id+" on the server")+"\n").c_str());}
        for(auto& r:parkedCourier->reads()){parkedPlan->take(r);++parkedReads;}
        if(now-parkedAt<250)return;
        parkedAt=now;
        auto anchor=anchorNow();
        if(anchor.entity!=parkedPorter){if(parkedPorter)parkedPlan->forget();parkedPorter=anchor.entity;}
        if(!anchor.entity||cache.gated||inEvent)return;   // a game event or no porter: nothing made, removed or concluded
        mod::parked::Seen seen;seen.porterKnown=anchor.pose.available;seen.porter=anchor.pose.position;seen.area=gameArea;seen.me=config.playerId;
#ifdef MOD_FAKE_NETWORK
        seen.rideKnown=true;seen.riding=fakeRiding;
#else
        seen.rideKnown=localVehicle.at+1500>now;seen.riding=localVehicle.riding?localVehicle.entity:0;   // a stale read concludes nothing
#endif
        if(seen.riding)if(auto w=parkedApi->where(seen.riding)){seen.kind=w->kind;seen.look=w->look;}
        for(auto e:parkedPlan->wanted())if(auto w=parkedApi->where(e))seen.own[e]=w->at;
        seen.copies=parkedApi->copies();
        mod::parked::onlyShared(seen);   // a job's vehicles, the followers and what was asked for by hand live by their own rules
        auto step=parkedPlan->step(seen,now);
        for(auto& n:step.notes)note((n+"\n").c_str());
        for(auto& say:step.say){if(say.op==mod::parked::Op::Park)++parkedParks;else if(say.op==mod::parked::Op::Take)++parkedTakes;else ++parkedBacks;}
        parkedCourier->send(std::move(step.say));
        for(auto& v:step.make){
            std::set<uint64_t> before;if(config.puppetProbe&&parkedApi->unitActors)for(auto& a:parkedApi->unitActors(v.kind))before.insert(a.actor);
            const bool asked=parkedApi->spawn(v);if(asked)++parkedMade;
            if(asked&&config.puppetProbe){
                if(vehicleBodyPorter!=anchor.entity)vehicleBodyRequests.clear();
                vehicleBodyPorter=anchor.entity;vehicleBodyRequests.push_back({mod::vehiclebody::Probe(v,std::move(before),now),false});}
            std::ostringstream o;o<<"PARKED "<<(asked?"asked the game for":"could not ask for")<<" another player's "<<(v.kind==1?"bike ":"truck ")<<v.id<<" at "<<v.at.position[0]<<","<<v.at.position[1]<<","<<v.at.position[2]<<"\n";note(o.str().c_str());}
        for(auto& id:step.remove)if(parkedApi->remove(id))++parkedRemoved;
        if(fleet)for(auto id:step.hide)fleet->hide(id,now);
    }
    void Runtime::tickOtherVehicles(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
        if(!config.othersVehicles||!sampler)return;
        if(!fleet){
            fleet=std::make_unique<mod::othervehicles::Fleet>([this]()->std::optional<mod::ride::Api>{
#ifdef MOD_FAKE_NETWORK
                return fakeVehicleApi();
#else
                try{return mod::ride::nativeApi(*sampler);}catch(const std::exception& e){note((std::string("VEHICLES pool unavailable: ")+e.what()+"\n").c_str());health.refuse("others_vehicles","other players' vehicles are not shown here (the game's vehicle code differs)",mod::nowMs());return std::nullopt;}
#endif
            },[this](const std::string& row){note(row.c_str());});
            note("VEHICLES on: other players' trucks and bikes are shown here\n");}
        if(anchor.entity!=fleetPorter){if(fleetPorter)fleet->forget("world changed");fleetPorter=anchor.entity;if(rider.riding())rider.forget();groupRideId=0;riderSeated=false;riderCapsule.forget();riderPack.forget();riderStill.forget();riderHeight.reset();heldSeat.reset();ridden.clear();}
        std::vector<mod::othervehicles::Seen> seen;
        for(auto& s:othersShown){
            mod::othervehicles::Seen v;v.id=s.id;v.visible=s.visible&&s.render.visible;const auto& st=s.render.state;v.kind=st.vehicle;
            if(v.kind){v.at=mod::ride::vehicleTransform(st.position,st.vehicleOffset,st.vehicleAngles);v.look={st.vehicleVariant,st.vehicleLook};}
            seen.push_back(v);}
        fleet->tick(now,!event&&anchor.entity,seen);
        tickGroupPassenger(anchor,event,now);
        tickVehicleDrive(anchor,event,now);
        tickSolidVehicles(anchor,event,now);
    }
    void Runtime::tickSolidVehicles(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
        if(!fleet||!anchor.entity||event||!sampler)return;
        // Read now, not the tick's start: a set-down or a move back to the seat may have moved him this tick.
        const auto pose=mod::puppet::readEntityPose(*sampler,anchor.entity);if(!pose.available)return;
        const auto here=mod::puppet::transform(pose);riderHere=here.position;
        const auto vs=fleet->vehicles();if(vs.empty())return;
#ifndef MOD_MUTANT_OTHERS_VEHICLES_GHOSTS
        if(!rider.riding()&&!localVehicle.riding&&!cache.local.vehicle)
            if(auto out=mod::othervehicles::keepOut(vs,here.position)){
                auto t=here;t.position=*out;
                if(movePorter(t,false)){++rideCount.keptOut;if(now>=keptOutOthersAt+10000){keptOutOthersAt=now;note("PASSENGER kept out of another player's vehicle\n");}}}
#endif
        if(!config.vehiclePush||!localVehicle.riding||!localVehicle.entity||localVehicle.at+1500<=now)return;
        mod::ride::Transform own;own.position=localVehicle.position;own.rotation=localVehicle.rotation;
        auto m=mod::othervehicles::push(vs,own,localVehicle.kind);if(!m)return;
        if(!placeVehicleTried){placeVehicleTried=true;placeVehicle=vehiclePlacer();if(!placeVehicle){note("VEHICLES push unavailable: the game's entity placement differs\n");health.refuse("vehicle_push","other players' vehicles are not solid here (the game's entity placement differs)",mod::nowMs());}}
        if(!placeVehicle)return;
        auto t=own;t.position[0]+=(*m)[0];t.position[1]+=(*m)[1];
        if(placeVehicle(localVehicle.entity,t)){++rideCount.pushes;localVehicle.position=t.position;
            if(now>=pushedAt+2000){pushedAt=now;std::ostringstream o;o<<std::fixed<<std::setprecision(2)<<"VEHICLES this porter's vehicle pushed out of another player's by "<<std::hypot((*m)[0],(*m)[1])<<" m\n";note(o.str().c_str());}}
        else ++rideCount.pushRefused;
    }
    std::function<bool(uint64_t,const mod::puppet::Transform&)> Runtime::vehiclePlacer(){
#ifdef MOD_FAKE_NETWORK
        return [this](uint64_t,const mod::puppet::Transform& t){fakePlace(t,false);return true;};
#elif defined(_WIN32)
        if(!mod::join::vehiclePlaceWhy(*sampler).empty())return {};
        return [this](uint64_t vehicle,const mod::puppet::Transform& t){
            uint64_t vt=0;if(!sampler->read(vehicle,&vt,8))return false;
            const mod::ImageBase b=sampler->base;if(vt!=b+mod::game::DSVehicleMotorbike::Vtable&&vt!=b+mod::game::DSVehicleTruck::Vtable&&vt!=b+mod::game::DSVehicleSpeedCar::Vtable)return false;   // motorbike, truck, speed car
            for(double x:t.position)if(!std::isfinite(x))return false;
            alignas(16) mod::puppet::Transform copy=t;
            reinterpret_cast<void(*)(uint64_t,const mod::puppet::Transform*,bool)>(b+0x2361c00)(vehicle,&copy,false);
            return true;};
#else
        return {};
#endif
    }
    void Runtime::tickTow(uint64_t now){
        if(!config.passengerKey||!localVehicle.riding)return;   // only while this porter drives: on foot the key is the passenger's
        if(towEdge.pressed(modKey(config.passengerKey),now))towWhileDriving();
    }
    bool Runtime::towWhileDriving(){
        if(!localVehicle.riding||!localVehicle.entity||!sampler)return false;
#ifdef _WIN32
        if(!mod::labpins::cartLinkDiffers(*sampler).empty()){note("TOW unavailable: the link routine differs\n");health.refuse("others_carts","other players' carriers are not towed here (the game's link routine differs)",mod::nowMs());return true;}
        auto shown=otherCartIds();
        const mod::carts::Cart* best=nullptr;double bestD=TowReach;auto all=censusNow().carts(*sampler);const auto& v=localVehicle.position;
        for(auto& c:all){if(!c.entity||shown.count(c.id))continue;double d=std::hypot(c.position[0]-v[0],c.position[1]-v[1],c.position[2]-v[2]);if(d<=bestD){bestD=d;best=&c;}}
        if(!best){note("TOW no floating carrier of yours within 8 m of the vehicle\n");return true;}
        uint32_t mode=0;sampler->read(best->entity+0x698,&mode,4);
        const bool letGo=mode==2;
        reinterpret_cast<void(*)(uint64_t,uint64_t,bool)>(sampler->base+mod::labpins::CartLink)(best->entity,letGo?0:localVehicle.entity,false);censusNow().invalidateCarts();
        uint32_t after=0,puller=0;sampler->read(best->entity+0x698,&after,4);sampler->read(best->entity+0x77c,&puller,4);
        std::ostringstream o;o<<"TOW "<<(letGo?"let go":"hooked")<<" floating carrier "<<best->id<<" at "<<std::fixed<<std::setprecision(1)<<bestD<<" m: mode "<<mode<<" -> "<<after<<" puller 0x"<<std::hex<<puller<<"\n";note(o.str().c_str());
        return true;
#else
        return false;
#endif
    }
    // A load, a Game Over or another porter/actor manager: every cart id remembered here was the old world's, and the
    // new world may reuse it for an unrelated cart, so a move or a removal must not name it. Forgotten, never removed.
    void Runtime::forgetCartsAtWorldChange(){
        if(!sampler||!config.othersCarts)return;
        uint64_t manager=0;sampler->read(sampler->base+mod::spawners::ActorManagerSlot,&manager,8);
        const auto u=mod::ui::read(*sampler,sampler->base,cache.available);
        if(!u.flagsKnown)return;   // a torn read is not a load
        const bool loaded=!((u.flags|u.next)&(mod::ui::LoadingMask|mod::ui::bit(13)));
        if(loaded&&(!anchorNow().entity||!manager))return;   // nor is one unreadable porter
        if(!cartWorld.step(anchorNow().entity,manager,loaded))return;
        bool had=false;for(auto& d:otherCarts)had=had||d.second.count()!=0;
        for(auto& d:otherCarts)d.second.forget();
        if(had)note("CART another world (a load or a Game Over): the carts drawn here forgotten, not removed in the new one\n");
    }
    std::set<uint32_t> Runtime::otherCartIds() const {std::set<uint32_t> ids;for(auto& d:otherCarts)for(auto id:d.second.ids())ids.insert(id);return ids;}
    void Runtime::tickOtherCarts(bool event,uint64_t now){
        if(!config.othersCarts||!sampler)return;
#ifdef _WIN32
        if(!cartTried){cartTried=true;try{if(!cargoCreate||!cargoDelete)throw std::runtime_error("cargo create/delete unavailable");cartApi=mod::carts::nativeApi(*sampler,[this](uint32_t hash,const mod::carts::Place& p){mod::puppet::Transform t;t.position=p.position;t.rotation=p.rotation;cargoCreate(hash,t);},[this](uint32_t index){cargoDelete(index);});}catch(const std::exception& e){note((std::string("CART unavailable: ")+e.what()+"\n").c_str());}}
#endif
        if(!cartApi)return;
        {const auto u=mod::ui::read(*sampler,sampler->base,cache.available);if(cartsHold.held(u.flagsKnown,u.flags|u.next,now))return;}   // carts.h Hold
        // A copy this porter attached is the other player's, not his: it goes (made again at its owner).
        {auto shown=otherCartIds();if(!shown.empty())for(auto& c:std::vector<mod::carts::Cart>(censusNow().carts(*sampler)))if(c.attached&&shown.count(c.id)){cartApi->remove(c.id);censusNow().invalidateCarts();note("CART this porter took another player's cart: removed, made again at them\n");}}
        std::set<uint64_t> here;size_t withAnimation=0,cartsSent=0;
        for(auto& s:othersShown){
            std::vector<mod::carts::Place> places;
            if(s.animation){++withAnimation;cartsSent+=s.animation->animation.cartCount;}
            const bool drawn=!event&&s.visible&&s.render.visible&&s.animation;
            if(drawn){
                auto body=mod::puppet::fromState(s.render.state.position,s.render.state.yaw).position;
                for(size_t i=0;i<s.animation->animation.cartCount;++i)places.push_back(mod::carts::place(s.animation->animation.carts[i],body));}
            if(places.empty()&&!otherCarts.count(s.id))continue;
            here.insert(s.id);
            if(otherCartsAbsent[s.id].keep(drawn,now))continue;   // his body hidden for a moment: his carts stay as they are
            otherCarts[s.id].show(places,*cartApi,now);}
        for(auto it=otherCarts.begin();it!=otherCarts.end();){
            if(!here.count(it->first)||!it->second.count()){it->second.clear(*cartApi);otherCartsAbsent.erase(it->first);it=otherCarts.erase(it);}else ++it;}
        if(now>=otherCartsSummaryAt+60000){otherCartsSummaryAt=now;std::ostringstream o;o<<"CART others: "<<othersShown.size()<<" drawn, "<<withAnimation<<" with animation, "<<cartsSent<<" carts in their samples\n";note(o.str().c_str());}
        size_t n=0;for(auto& d:otherCarts)n+=d.second.count();
        if(n!=otherCartsNoted){otherCartsNoted=n;note(("CART other players' floating carriers here: "+std::to_string(n)+"\n").c_str());}
        censusNow().invalidateCarts();   // the carts shown for the others were made, moved or removed: read again after this
    }
    // The game's way to hold somebody at a place, set up once, by whoever needs it first: riding along, a leap, a cannon.
    bool Runtime::passengerReady(){
        if(passengerTried||!sampler)return bool(passengerApi.hold);
        passengerTried=true;
#ifndef MOD_FAKE_NETWORK
            try{passengerApi=mod::passenger::nativeApi(*sampler);
                passengerApi.solid.pieces=[this](uint64_t body){std::vector<uint64_t> out;for(const auto& n:mod::gear::snapshot(*sampler,body))out.push_back(n.entity);return out;};   // worn on that body
                note("PASSENGER ready: the passenger key gets on and off another player's truck or bike\n");}catch(const std::exception& e){note((std::string("PASSENGER unavailable: ")+e.what()+"\n").c_str());}
#ifdef _WIN32
            try{rideTeleport=mod::join::nativeTeleport(*sampler);}catch(const std::exception& e){noteLimited("ride-teleport",60000,std::string("RIDE teleport call unavailable: ")+e.what());}
#endif
#else
            passengerApi=fakePassengerApi();rideTeleport=[](uint64_t,const mod::puppet::Transform&){};   // the fake world's (movePorter)
#endif
            if(config.riderPose&&!passengerApi.seated){note("PASSENGER rider pose unavailable: the game's riding setters differ\n");health.refuse("rider_pose","riders are not shown seated here (the game's riding setters differ); they still ride along",mod::nowMs());}
        return bool(passengerApi.hold);
    }
    void Runtime::tickGroupPassenger(const mod::puppet::Anchor& anchor,bool event,uint64_t now){
        heldPorter=anchor.entity;
        auto& nativePrompt=mod::rideprompt::offer();
        if(!config.passengerKey||!fleet||!anchor.entity){
            nativePrompt.publish(0,now);
            return;
        }
        passengerReady();
#ifdef MOD_FAKE_NETWORK
        fakeMoverStep();
#endif
        if(!passengerApi.attach){
            nativePrompt.publish(0,now);
            return;
        }
#if defined(_WIN32) && !defined(MOD_FAKE_NETWORK)
        if(config.riderPose&&!ridePromptTried){
            ridePromptTried=true;
            try {
                mod::rideprompt::install(*sampler);
                ridePromptReady=true;
                note("PASSENGER native Use Vehicle prompt ready\n");
            } catch(const std::exception& error){
                note((std::string("PASSENGER native prompt unavailable: ")+error.what()+"\n").c_str());
            }
        }
#endif
        // The ride camera and the save guard (ridecam.h, saveguard.h): each one's game calls and sites checked once.
        if(config.rideCamera&&!rideCamApi&&!rideCamFailed){
#ifdef MOD_FAKE_NETWORK
            rideCamApi=fakeRideCamApi();
#else
            try{rideCamApi=mod::ridecam::nativeApi(*sampler,rideCamPub);note("RIDECAM ready: a passenger gets the ride camera of the vehicle they ride\n");}
            catch(const std::exception& e){rideCamFailed=true;note((std::string("RIDECAM unavailable: ")+e.what()+"\n").c_str());
                health.unavailable("ride_camera","a passenger keeps the on-foot camera (the game's camera code differs)",mod::nowMs());}
#endif
        }
        if(config.saveGuard&&!saveGuardApi&&!saveGuardFailed){
#ifdef MOD_FAKE_NETWORK
            saveGuardApi=fakeSaveGuardApi();
#else
            try{saveGuardApi=mod::saveguard::nativeApi(*sampler,saveGuardPub);note("SAVEGUARD ready: a save ends a passenger's ride first\n");}
            catch(const std::exception& e){saveGuardFailed=true;note((std::string("SAVEGUARD unavailable: ")+e.what()+"\n").c_str());
                health.unavailable("save_guard","a save while you ride along records you at the seat (the game's save code differs); boarding is refused while saving",mod::nowMs());}
#endif
        }
        mod::saveguard::Phase savePhase;if(config.saveGuard&&saveGuardApi&&saveGuardApi->phase)savePhase=saveGuardApi->phase();
        auto here=anchor.pose.available?std::optional<mod::puppet::Transform>(mod::puppet::transform(anchor.pose)):std::nullopt;
        mod::passenger::Look l;
        l.permitted=!event&&(rider.riding()||!cache.local.vehicle);
        if(config.saveGuard&&saveGuardApi){
            // No boarding while a save is pending or running; a riding porter is put down when a capture is about to read him.
            l.saveBusy=mod::saveguard::busy(savePhase);
            l.saveOff=rider.riding()&&(saveGuardPub.wantOff.load()||mod::saveguard::covers(savePhase,saveGuardPub.doneTask.load()));
#ifdef MOD_MUTANT_SAVE_OFF_IGNORED
            l.saveOff=false;
#endif
            if(l.saveOff)++saveGuardOffs;
        }
        // The fixed part of the Use Vehicle prompt's eligibility; the selected vehicle's seat, distance and height are
        // added below. A rider already held to the exact follower retains its seat without offering a new board.
        const bool promptBase=ridePromptReady&&config.riderPose&&!rider.riding()&&!localVehicle.riding&&l.permitted&&!l.saveBusy;
        std::vector<mod::othervehicles::Candidate> cs;
        // The local actor-backed follower for a displayed player, when every check passes (rideprompt.h localFollower):
        // its id is the only local actor this game can publish as the Use Vehicle prompt target. The follower then
        // takes the display's candidate place (same player/key id), so the existing J path boards the real vehicle.
        std::map<uint64_t,mod::rideprompt::LocalFollower> followerByPlayer;
        std::map<uint64_t,mod::rideprompt::LocalBlocker> followerRefused;
        std::map<std::string,mod::parked::Copy> gameCopies;
        const bool followerLookup=config.vehicleDriveApply&&(promptBase||rider.riding())&&!driveSlots.empty()&&here&&bool(parkedReady());
        if(followerLookup&&parkedApi)gameCopies=parkedApi->copies();
        // Where each one is: where it was last put (the mover's playback target; the entity's own pose lags it by tens of
        // metres while it is driven: live), else its entity's pose.
        std::map<uint64_t,mod::puppet::Transform> placed;
        for(auto& v:fleet->vehicles()){
            mod::puppet::Transform t;t.position=v.at.position;t.rotation=v.at.rotation;
            if(t.position==std::array<double,3>{}){auto p=mod::puppet::readEntityPose(*sampler,v.entity);if(!p.available)continue;t=mod::puppet::transform(p);}
            placed[v.entity]=t;cs.push_back({v.id*16+v.kind,v.entity,v.kind,v.driven,t.position});
            const bool keepingSeat=rider.riding()&&groupRideId==cs.back().id&&rider.truck()!=v.entity;
            if(!followerLookup||(!promptBase&&!keepingSeat)||v.kind==mod::passenger::CartKind)continue;
            // The exact current same-owner DriveSlot and the game's own ydrive copy: no other player's slot, no stale one.
            mod::rideprompt::LocalRequest q;
            q.applied=config.vehicleDriveApply;
            q.nativeEligible=promptBase&&bool(mod::passenger::seat(v.kind,config.riderPose));
            q.saveBusy=l.saveBusy;
            q.heldEntity=keepingSeat?rider.truck():0;
            q.porterRead=bool(here);if(here)q.porter=here->position;
            q.canMove=bool(rideTeleport);
            q.player=v.id;q.displayKind=v.kind;
            if(auto slot=driveSlots.find(v.id);slot!=driveSlots.end()){
                const auto stage=slot->second.f.stage();
                q.slotPresent=true;q.slotPlayer=slot->first;q.slotKind=slot->second.kind;
                q.slotActive=stage==mod::drivefollow::Stage::Attaching||stage==mod::drivefollow::Stage::Following;
            }
            if(auto f=mod::parked::followerCopy(gameCopies,v.id)){
                q.copyPresent=true;q.copyActor=f->actor;q.copyEntity=f->entity;q.copyUsed=f->used;
            }
            auto local=mod::rideprompt::localFollower(*sampler,q);
            if(local.ok){
                followerByPlayer[v.id]=local;
                cs.back().entity=local.entity;cs.back().kind=local.kind;cs.back().at=local.at;
            }else followerRefused[v.id]=local.blocker;
        }
        // The floating carriers other players tow, shown here: each one a place to stand on while he pulls it.
        if(!otherCarts.empty())for(auto& c:censusNow().carts(*sampler))for(auto& d:otherCarts)if(d.second.ids().count(c.id)&&c.entity)
            {if(c.entity==rider.truck()){riddenCartEntity=c.entity;riddenCartId=c.id;}
             auto p=d.second.placed(c.id);mod::puppet::Transform t;t.position=p?p->position:c.position;t.rotation=p?p->rotation:c.rotation;placed[c.entity]=t;
             cs.push_back({d.first*16+mod::passenger::CartKind,c.entity,mod::passenger::CartKind,true,t.position});}
        auto chosen=here?mod::othervehicles::choose(cs,here->position,rider.riding()?1e9:mod::passenger::Reach,rider.riding()?groupRideId:0):std::nullopt;
        auto seat=chosen?mod::passenger::seat(chosen->kind,config.riderPose):std::nullopt;
        l.partnerInTruck=chosen&&seat;l.truck=l.partnerInTruck?chosen->entity:0;
        std::optional<mod::puppet::Transform> at;
        if(chosen){if(placed.count(chosen->entity))at=placed[chosen->entity];else{auto p=mod::puppet::readEntityPose(*sampler,chosen->entity);if(p.available)at=mod::puppet::transform(p);}}
        if(here&&at){double dx=here->position[0]-at->position[0],dy=here->position[1]-at->position[1];l.distance=std::sqrt(dx*dx+dy*dy);}   // across the ground, as the choice is; the height is board's (below)
        l.key=passengerEdge.pressed(modKey(config.passengerKey),now);
        if(l.key&&localVehicle.riding)l.key=false;   // driving: the key tows (tickTow)
        if(l.key&&l.saveBusy&&!rider.riding())++saveGuardRefusals;
        l.mover=passengerApi.state(anchor.entity);
        uint32_t targetActor=0,entityActor=0;
        const bool promptEligible=ridePromptReady&&config.riderPose&&!rider.riding()&&l.permitted&&!l.saveBusy&&
           !localVehicle.riding&&here&&at&&chosen&&seat&&chosen->kind!=mod::passenger::CartKind&&
           l.distance<=mod::passenger::Reach&&l.mover==mod::passenger::Free&&
           mod::passenger::board(here->position[2],at->position[2],bool(rideTeleport))!=mod::passenger::Board::Refuse;
        // The game's prompt is actor-backed: its icon and start read the body's GameActor (entity+0x8a8) and its id
        // (entity+0x314). A pooled display vehicle has neither, and a stale id with no link is not a target this game
        // owns. Read only: no id is written or invented.
        const bool actorRead=chosen&&sampler->readOnce(chosen->entity+mod::game::Entity::ActorId,&entityActor,sizeof entityActor);
        const auto backing=mod::rideprompt::backing(entityActor,actorRead);
        const bool vehicleKind=chosen&&chosen->kind!=mod::passenger::CartKind;
        uint64_t actorRef=0;uint32_t actorId=0;bool actorLinked=false;
        if(vehicleKind&&backing==mod::rideprompt::Backing::Native&&
           sampler->readOnce(chosen->entity+mod::game::VehicleEntity::Actor,&actorRef,sizeof actorRef)&&actorRef&&
           sampler->readOnce(actorRef+mod::game::GameActor::Id,&actorId,sizeof actorId))
            actorLinked=actorId==entityActor;
        // A follower-backed candidate publishes only the local id localFollower validated, and only if the second read
        // still agrees with it (a reused actor or entity this tick fails closed). The display's own actor path is kept
        // unchanged. Nothing else can be the target.
        auto fit=chosen?followerByPlayer.find(chosen->id/16):followerByPlayer.end();
        const bool followerChosen=chosen&&fit!=followerByPlayer.end()&&chosen->entity==fit->second.entity;
        if(promptEligible){
            if(followerChosen){
                if(backing==mod::rideprompt::Backing::Native&&actorLinked&&actorRef==fit->second.actorPtr&&
                   entityActor==fit->second.actor&&actorId==fit->second.actor)
                    targetActor=fit->second.actor;
            }else if(backing==mod::rideprompt::Backing::Native&&actorLinked)targetActor=entityActor;
        }
        if(!nativePrompt.take(targetActor,now))nativePrompt.publish(targetActor,now);
        else {
            nativePrompt.publish(0,now);
            l.key=true;
            note("PASSENGER board pressed through Use Vehicle\n");
        }
        // Bounded diagnostics: candidate eligibility, the actors both sides see, the actor-backed vehicle the mod already
        // holds for this player (read-only) and the game's icon/start calls. One line per two seconds while a vehicle is
        // in reach, so a live repeat says whether the game offered the prompt at all.
        if(chosen&&now>=ridePromptAt+2000){
            ridePromptAt=now;
            const auto& d=nativePrompt.diagnostics();
            std::ostringstream o;
            o<<"RIDEPROMPT candidate entity 0x"<<std::hex<<chosen->entity<<" entity actor 0x"<<entityActor<<std::dec
             <<" ("<<mod::rideprompt::backingName(backing)<<") link 0x"<<std::hex<<actorRef<<std::dec
             <<(backing==mod::rideprompt::Backing::Native?(actorLinked?" linked":" no link"):"")
             <<" kind "<<int(chosen->kind)<<" distance "<<std::fixed<<std::setprecision(2)<<l.distance
             <<" eligible "<<(promptEligible?"yes":"no");
            if(!promptEligible){
                const char* why="eligible";
                if(!ridePromptReady)why="prompt not installed";
                else if(!config.riderPose)why="rider pose off";
                else if(rider.riding())why="already riding";
                else if(!l.permitted)why="not permitted";
                else if(l.saveBusy)why="save busy";
                else if(localVehicle.riding)why="driving";
                else if(!here)why="porter not read";
                else if(!at)why="vehicle not read";
                else if(!seat)why="no seat";
                else if(chosen->kind==mod::passenger::CartKind)why="floating carrier";
                else if(l.distance>mod::passenger::Reach)why="too far";
                else if(l.mover!=mod::passenger::Free)why="mover not free";
                else why="board refused";
                o<<" ("<<why<<")";
            }
            // The comparison this diagnostic exists for: the display candidate above against the actor-backed vehicles the
            // mod already holds for the same player. The parked plan's copy (parked_vehicles, owner = the relay id) and the
            // follower the drive glue made ("ydrive-<player>", vehicle_drive_apply) are read only: nothing is spawned,
            // moved, registered or removed here, and neither replaces the game's own prompt target.
            o<<" | local actor-backed:";
            bool anyBacked=false;
            const uint64_t player=chosen->id/16;
            if(!parkedApi)o<<" none (parked_vehicles off)";
            else{
                const auto held=parkedApi->copies();
                // Copy.actor is the game's GameActor pointer, not a 21-bit id: read the id the game itself keeps, and
                // never treat the pointer as one.
                auto actorBacking=[&](uint64_t ref,uint32_t& id)->bool{
                    id=0;return ref&&sampler->readOnce(ref+mod::game::GameActor::Id,&id,sizeof id);};
                if(parkedPlan)for(auto& c:parkedPlan->copiesOf(player)){
                    auto h=held.find(c.id);
                    if(h==held.end()||!h->second.actor){o<<" parked "<<c.id<<" not made;";continue;}
                    uint32_t id=0;const bool read=actorBacking(h->second.actor,id);
                    anyBacked=true;
                    o<<" parked "<<c.id<<" actor 0x"<<std::hex<<h->second.actor<<" id 0x"<<id<<std::dec
                     <<" ("<<(read?mod::rideprompt::backingName(mod::rideprompt::backing(id,true)):"unreadable")
                     <<") entity 0x"<<std::hex<<h->second.entity<<std::dec<<";";}
                if(auto f=mod::parked::followerCopy(held,player)){
                    uint32_t id=0;const bool read=actorBacking(f->actor,id);
                    anyBacked=true;
                    o<<" follower ydrive-"<<player<<" actor 0x"<<std::hex<<f->actor<<" id 0x"<<id<<std::dec
                     <<" ("<<(read?mod::rideprompt::backingName(mod::rideprompt::backing(id,true)):"unreadable")
                     <<") entity 0x"<<std::hex<<f->entity<<std::dec<<";";}
                if(!anyBacked)o<<" none"<<(config.vehicleDriveApply?"":" (vehicle_drive_apply off)");}
            // What the actor-backed candidate did this tick: published as the prompt target, or refused with the first
            // exact blocker (fail closed; the display stays the J path's vehicle in that case).
            if(auto f=followerByPlayer.find(player);f!=followerByPlayer.end())
                o<<" follower target 0x"<<std::hex<<f->second.actor<<std::dec<<" entity 0x"<<std::hex<<f->second.entity<<std::dec
                 <<" kind "<<int(f->second.kind)<<" distance "<<std::fixed<<std::setprecision(2)<<f->second.distance<<";";
            else if(auto b=followerRefused.find(player);b!=followerRefused.end())
                o<<" follower target refused: "<<mod::rideprompt::localBlockerName(b->second)<<";";
            o<<" | icons "<<d.icons.load()<<"/"<<d.iconMatches.load()<<" ride "<<d.rideIcons.load()
             <<" offer 0x"<<std::hex<<d.published.load()<<std::dec
             <<" last slot "<<d.iconSlot.load()<<" icon "<<d.iconId.load()<<" actor 0x"<<std::hex<<d.iconActor.load()
             <<std::dec<<" ("<<mod::rideprompt::mismatchName(mod::rideprompt::Mismatch(d.iconMismatch.load()))<<")"
             <<" | starts "<<d.starts.load()<<"/"<<d.startsAccepted.load()<<"/"<<d.startsPressed.load()
             <<" actor 0x"<<std::hex<<d.startActor.load()<<std::dec
             <<" ("<<mod::rideprompt::mismatchName(mod::rideprompt::Mismatch(d.startMismatch.load()))<<")"
             <<" | takes "<<d.takes.load()<<"/"<<d.takeHits.load();
            note((o.str()+"\n").c_str());
        }
        if(rider.riding())rise.forget();
        else{   // he rests: up first, then the key counts (passenger.h Rise)
            const bool reach=l.permitted&&!l.saveBusy&&l.partnerInTruck&&l.distance<=mod::passenger::Reach&&l.mover==mod::passenger::Free;
            using Say=mod::passenger::Rise::Say;auto say=Say::Nothing;
            if(rise.rising()||(l.key&&reach)){l.key=rise.tick(l.key,anchor.entity,passengerApi.still,now);say=rise.say();}
            if(say!=Say::Nothing)note(say==Say::Started?"PASSENGER key: resting, getting up first\n":say==Say::Up?"PASSENGER up from the rest\n":"PASSENGER did not get up: not now\n");}
        // From above or below the seat (a roof, a ledge): moved to the vehicle first, or refused (passenger.h board).
        auto boarding=mod::passenger::Board::Hold;std::optional<mod::puppet::Transform> boardTo;
        if(l.key&&!rider.riding()&&seat&&at&&here){
            // Measured from the vehicle's own height (its wheels' ground), not the seat's: the cab seat is 1.94 m up.
            const auto s=*at;
            boarding=mod::passenger::board(here->position[2],s.position[2],bool(rideTeleport));
            if(boarding==mod::passenger::Board::Refuse&&l.permitted&&l.distance<=mod::passenger::Reach&&l.mover==mod::passenger::Free){l.key=false;
                std::ostringstream o;o<<"PASSENGER key: not now ("<<std::fixed<<std::setprecision(1)<<here->position[2]-s.position[2]<<" m above the vehicle: "
                    <<(rideTeleport?"further than "+std::to_string(int(mod::passenger::SeatClimb))+" m":std::string("the move to it is unavailable"))<<")\n";note(o.str().c_str());}
            if(boarding==mod::passenger::Board::MoveFirst)boardTo=mod::passenger::boardPlace(*at,chosen->kind,*seat,here);}
        if(l.key&&!rider.riding()&&!(l.permitted&&l.partnerInTruck&&l.distance<=mod::passenger::Reach&&l.mover==mod::passenger::Free)){
            std::ostringstream o;o<<"PASSENGER key: not now (permitted "<<l.permitted<<", a driven truck or bike near "<<l.partnerInTruck<<", distance "<<l.distance<<" m, mover "<<int(l.mover)<<"; "<<cs.size()<<" candidates";
            for(auto& c:cs)o<<" | "<<c.id<<" kind "<<int(c.kind)<<" driven "<<c.driven<<" at "<<int(c.at[0])<<","<<int(c.at[1])<<","<<int(c.at[2]);
            if(here)o<<"; porter at "<<int(here->position[0])<<","<<int(here->position[1])<<","<<int(here->position[2]);else o<<"; porter not read";
            o<<")\n";note(o.str().c_str());}
        switch(rider.tick(l)){
            case mod::passenger::Do::GetOn:{
                if(chosen&&seat&&at){   // a place nobody sits or stands on yet
                    const auto places=mod::passenger::seats(chosen->kind,config.riderPose);
                    std::vector<std::array<double,3>> others;
                    for(const auto& s:othersShown)if(s.render.state.flags&ds::Passenger)others.push_back(mod::puppet::fromState(s.render.state.position,s.render.state.yaw).position);
                    riderPlace=mod::passenger::freeSeat(*at,places,others);if(riderPlace<places.size())seat=places[riderPlace];
                    if(riderPlace)note(("PASSENGER place "+std::to_string(riderPlace+1)+" of "+std::to_string(places.size())+": the ones before it are taken\n").c_str());
                }else riderPlace=0;
                const uint8_t riderKind=chosen&&mod::passenger::standing(chosen->kind,riderPlace)?mod::passenger::CartKind:chosen?chosen->kind:uint8_t(0);
                if(boardTo&&rideTeleport){   // the game's teleport with its ground placement (a dismount first), then the hold
                    auto porter=mod::join::readPorter(*sampler,localNow());
                    try{if(porter.readable){rideTeleport(porter.player,*boardTo);std::ostringstream o;o<<"PASSENGER moved to the vehicle first ("<<std::fixed<<std::setprecision(1)
                        <<here->position[2]-at->position[2]<<" m above the vehicle) to "<<boardTo->position[0]<<","<<boardTo->position[1]<<","<<boardTo->position[2]<<"\n";note(o.str().c_str());}}
                    catch(const std::exception& e){note((std::string("PASSENGER move to the vehicle failed: ")+e.what()+"\n").c_str());}}
                if(seat&&(seat->place?(at&&passengerApi.hold(anchor.entity,mod::passenger::seatPlace(*at,*seat))):passengerApi.attach(anchor.entity,rider.truck(),*seat))){if(seat->place)heldSeat=*seat;}
                if(seat&&passengerApi.state(anchor.entity)!=mod::passenger::Free){groupRideId=chosen->id;riderOnAt=now;if(at)ridden.see(*at,chosen->kind);riderHeight.reset();note(("PASSENGER on player "+std::to_string(chosen->id/16)+(chosen->kind==ds::Truck?"'s truck\n":chosen->kind==mod::passenger::CartKind?"'s floating carrier\n":"'s bike\n")).c_str());seatRider(anchor.entity,riderKind);}
                else{rider.forget();ridden.clear();note("PASSENGER refused by the game\n");}
                break;}
            case mod::passenger::Do::GetOff:{
                heldSeat.reset();passengerApi.release(anchor.entity);groupRideId=0;
                // Set down beside the vehicle (where it is now, else where it last was: a game event or the fleet may
                // have taken it this tick) on the ground, never where he hung: held up high he would fall from there.
                if(!at&&ridden.vehicle(at))note("PASSENGER set down beside the vehicle's last place\n");
                if(rideTeleport)setDownBeside(ridden.vehicle(at),ridden.kind(),here,anchor.entity,now);
                else note("PASSENGER set-down unavailable: no teleport\n");
                standRider(anchor.entity);
                ridden.clear();
                note(("PASSENGER off: "+rider.why()+"\n").c_str());break;}
            default:break;
        }
        if(rider.riding()&&at)ridden.see(*at,chosen->kind);
#ifndef MOD_MUTANT_SEAT_STAYS_SHARED
        if(rider.riding()&&at&&chosen&&heldSeat&&now<riderOnAt+mod::passenger::SeatSettleMs){   // someone got on at the same moment
            const auto places=mod::passenger::seats(chosen->kind,config.riderPose);std::vector<mod::passenger::Other> others;
            for(const auto& s:othersShown)if(s.render.state.flags&ds::Passenger)others.push_back({s.id,mod::puppet::fromState(s.render.state.position,s.render.state.yaw).position});
            if(const auto next=mod::passenger::settle(*at,places,riderPlace,config.playerId,others)){
                note(("PASSENGER two got on at once: to place "+std::to_string(*next+1)+" of "+std::to_string(places.size())+"\n").c_str());
                standRider(anchor.entity);riderPlace=*next;heldSeat=places[*next];riderHeight.reset();
                seatRider(anchor.entity,mod::passenger::standing(chosen->kind,riderPlace)?mod::passenger::CartKind:chosen->kind);}}
#endif
        if(!rider.riding()&&!beastSits()){heldSeat.reset();ridden.clear();standRider(anchor.entity);}   // (on a monster's back he sits as well)
        const uint8_t rideKind=mod::passenger::standing(ridden.kind(),riderPlace)?mod::passenger::CartKind:ridden.kind();
        if(rider.riding()&&mod::passenger::packHidden(rideKind,riderSeated)&&riderPack.hold(anchor.entity,passengerApi.pack))
            note("PASSENGER pack hidden in the cab\n");
        if(rider.riding()&&riderSeated)keepSeated(anchor.entity,rideKind);
        if(rider.riding()&&here&&now>=riderNotedAt+2000){riderNotedAt=now;std::ostringstream o;o<<"PASSENGER riding at "<<here->position[0]<<","<<here->position[1]<<","<<here->position[2];
            if(heldSeat)o<<" seat at "<<seatTarget[0]<<","<<seatTarget[1]<<","<<seatTarget[2]<<(seatMoved?" (held there)":" (not held: the game's hold is off)");o<<"\n";note(o.str().c_str());}
        if(config.saveGuard&&saveGuardApi){
            saveGuardPub.riding.store(rider.riding());saveGuardPub.placing.store(false);
#ifdef MOD_FAKE_NETWORK
            // The fake world's save: its capture job is kicked each tick through the guard's rule.
            if(fakeSaveJob.load()){++fakeKicks;if(!fakeGuard.kick(savePhase,saveGuardPub,now)){++fakeKickHolds;}else fakeSaveJob.store(0);}
#endif
        }
        if(config.rideCamera&&rideCamApi){
            if(rider.riding()&&at&&chosen){
#ifdef MOD_MUTANT_RIDECAM_NEVER
                return;
#endif
                std::string why;
                if(!rideCam.feed(anchor.entity,rider.truck(),chosen->kind,*at,*rideCamApi,rideCamPub,now,why)&&!why.empty())noteLimited("ridecam",10000,"RIDECAM "+why+"\n");
            }
            else rideCam.stop(rideCamPub);
        }
        movePassenger();
        keepSeatHeight(anchor,here,at,chosen?chosen->kind:ridden.kind(),l.mover,now);
    }
    void Runtime::tickOffer(uint64_t now) {
        if(!config.offerStrand)return;
        // Without strand_notices the token's reads are for the server's word only: their lines are not told.
        if(strandPoller&&!config.strandNotices){for(auto& row:strandPoller->logs())note(row.c_str());
#ifndef MOD_MUTANT_OFFER_LINES
            strandPoller->lines();
#endif
        }
        const std::string old=strandPoller?strandPoller->offerOld():std::string();
        bool on=sampler&&mod::offer_strand::active(config.offerStrand,!config.onlineServer.empty(),onlineSeen.signedIn(),old);
        if(on&&!offerTried){
            offerTried=true;
#ifdef _WIN32
            try{offerAsk=mod::offer_strand::nativeAsk(*sampler);note("OFFER the game's upload call and re-create queue are this build's\n");}
            catch(const std::exception& e){note((std::string("OFFER unavailable: ")+e.what()+"\n").c_str());health.refuse("offer_strand","your save cannot be offered to the group here (the game's upload call differs)",mod::nowMs());}
#else
            note("OFFER unavailable: the game's upload call is Windows only\n");
#endif
        }
        if(!offerAsk)return;
        if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sampler->base.offset(sec.address+sec.size));
        mod::offer_strand::Offerer::Calls calls;
        calls.scan=[this]{return mod::own_strand::readStructures(*sampler,sampler->base,imageSize,mod::offer_strand::select());};
        calls.ask=offerAsk;
        calls.queued=[this](uint64_t object,bool again){return mod::offer_strand::queued(*sampler,mod::offer_strand::uploader(*sampler),object,again);};
        for(auto& line:offerer.step(on,poseAvailable&&!inEvent,now,calls))note(line.c_str());
    }
    void Runtime::strandStart() {
#ifndef MOD_MUTANT_STRAND_OFF
        if(!config.strandNotices&&!config.offerStrand)return;
#else
        if(config.onlineServer.empty())return;   // the mutant: every game with a server reads, whatever its config says
#endif
        const std::string& url=config.onlineServer;const size_t colon=url.find(':',7),slash=url.find('/',7);
        auto address=mod::peerAddress(url.substr(7,colon-7));if(!address||colon==std::string::npos||slash==std::string::npos)return;   // checked by the config
        const uint16_t port=uint16_t(std::stoul(url.substr(colon+1,slash-colon-1)));const std::string token=config.strandToken;
        const std::string base=mod::serverApiBase(url).value_or(std::string());
        strandPoller=std::make_unique<mod::strand::Poller>(base,[a=*address,port,token](const std::string& target){return mod::strand::get(a,port,target,token,mod::strand::ConnectMs);});
        note(config.strandNotices?"STRAND notices on: this player's builds on the server are read every 5 s\n":"STRAND read on: the server's word on this player's older strand is read every 5 s (offer_strand)\n");
    }
    void Runtime::lostStart() {
        if(!config.lostCargoNotices)return;
        const std::string& url=config.onlineServer;const size_t colon=url.find(':',7),slash=url.find('/',7);
        auto address=mod::peerAddress(url.substr(7,colon-7));if(!address||colon==std::string::npos||slash==std::string::npos)return;   // checked by the config
        const uint16_t port=uint16_t(std::stoul(url.substr(colon+1,slash-colon-1)));const std::string token=config.strandToken;
        lostReader=std::make_unique<mod::lostcargo::Reader>(mod::serverApiBase(url).value_or(std::string()),[a=*address,port,token](const std::string& target){
            auto r=mod::strand::get(a,port,target,token,mod::strand::ConnectMs);return mod::lostcargo::Fetched{r.status,r.body};});
        note("LOST notices on: this player's lost cargo delivered by others is read every 10 s\n");
    }
    std::string Runtime::routeJson(const std::string& s){std::string o;for(unsigned char c:s)o+=char(c>=0x20&&c<0x7f&&c!='"'&&c!='\\'?c:'?');return o;}
    std::u16string Runtime::routeWide(const std::string& s){return unicode::units(s);}
    std::string Runtime::routeStamp(){
        std::time_t t=std::time(nullptr);std::tm utc{};
#ifdef _WIN32
        gmtime_s(&utc,&t);
#else
        gmtime_r(&t,&utc);
#endif
        char b[32];std::strftime(b,sizeof b,"%Y%m%d-%H%M%S",&utc);return b;}
    std::filesystem::path Runtime::routesDir() const {return modFolder.empty()?modFolder:modFolder/"routes";}
    bool Runtime::routeWrite(const std::string& name,const std::string& text){
        auto dir=routesDir();if(dir.empty())return false;
        std::error_code ec;std::filesystem::create_directories(dir,ec);
        auto file=dir/name;
#ifdef _WIN32
        HANDLE h=CreateFileW(file.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE)return false;
        DWORD n=0;bool ok=WriteFile(h,text.data(),DWORD(text.size()),&n,nullptr)&&n==text.size();CloseHandle(h);return ok;
#else
        int fd=::open(file.c_str(),O_CREAT|O_EXCL|O_WRONLY,0600);if(fd<0)return false;
        bool ok=::write(fd,text.data(),text.size())==ssize_t(text.size());::close(fd);return ok;
#endif
    }
    void Runtime::routeSay(const std::string& line){routeTold=true;routeLines.push_back(routeWide(line));if(routeLines.size()>8)routeLines.erase(routeLines.begin());}

#ifndef _WIN32
#pragma GCC visibility pop
#endif
} // namespace mod_runtime
