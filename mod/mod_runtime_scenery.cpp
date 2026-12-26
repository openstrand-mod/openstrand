// The game's own scenery in a job, and the lab's line for it (scenery.h).
#include "runtime.h"
#include "runtime_headers.h"
#include "creator.h"
#include "decks.h"
#include "lampkinds.h"
#include "rig.h"
#include "scenery.h"
#include <algorithm>
#include <set>
#include <sstream>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
constexpr uint64_t EndMs=2500,EndMostMs=14000;   // so long after its end the scenery of a job stays, and at most while he is seen from before him (film.h)
constexpr double LetDownMetres=2.5;              // from here on a floor that goes is a fall
}
    // Lamps that shine (lamps.h): the pieces of a job that do, and the lab's.
    void Runtime::tickLamps(const std::vector<Shining>& pieces){
        if(!sampler)return;
        std::map<std::string,mod::lamps::Lamp> all=lampsLab;all.insert(pickLamps.begin(),pickLamps.end());all.insert(peopleLamps.begin(),peopleLamps.end());all.insert(partyLamps.begin(),partyLamps.end());const float bright=mod::lampkinds::by(mod::lightkinds::bright(mod::worldlight::now()));
        for(auto& p:pieces){size_t n=0;auto at=p.at;if(p.kind.scale!=1)for(auto& v:at.rotation)v/=p.kind.scale;for(auto& l:mod::lampkinds::lights(p.kind,p.shine)){mod::puppet::Transform in;in.position=l.at;in.rotation={1,0,0,0,1,0,0,0,1};
            all[p.id+"/"+std::to_string(n++)]={mod::scenery::compose(at,in).position,l.rgb,l.strength*bright,l.reach};}}
        if(all.empty()&&(!lampSet||!lampSet->shining()))return;
        if(!lampSet){if(lampsNoted)return;try{lampSet.emplace(mod::lamps::nativeApi(*sampler));}catch(const std::exception& e){lampsNoted=true;note((std::string("LAMP unavailable: ")+e.what()+"\n").c_str());return;}}
        lampSet->step(mod::lamps::nearest(all,flyEditing?flycamView.at:anchorNow().pose.position));
        const auto now=mod::nowMs();if(lampSet->shining()!=lampsSaid&&now>=lampsSaidAt+2000){lampsSaidAt=now;lampsSaid=lampSet->shining();note(("LAMP "+std::to_string(lampsSaid)+" shining\n").c_str());}}
    void Runtime::tickScenery(uint64_t now){
        // What is in the hand or dragged follows the view: more often than what only stands.
        const bool building=flyEditing&&editor&&editor->active()&&flyHand&&flyReturn==FlyReturn::No;
        if(now<sceneryAt+(building?33:100)||!sampler)return;
        sceneryAt=now;flyLand(now);
        std::vector<mod::scenery::Want> wants=sceneryLab;std::vector<Shining> shining;
        const auto shines=[&](const mod::scenerykinds::Kind& k,const std::string& how){shining.push_back({wants.back().id,k,how,wants.back().at});};   // the last one wanted
        const mod::jobs::Job* job=nullptr;
        if(editor&&editor->active())job=&editor->draft();   // while it is tried too: what stands stays
        else if(jobGlue&&jobGlue->runner()){using S=mod::jobs::State;const auto st=jobGlue->runner()->state();
            if(st!=S::Finished)sceneryEndAt=0;else if(!sceneryEndAt)sceneryEndAt=now;
            const bool last=st==S::Finished&&now<sceneryEndAt+(filmOn()?EndMostMs:EndMs);             // finished, it stays for the last look at him
            if(last||(st!=S::Finished&&st!=S::Failed&&st!=S::Abandoned))job=&jobGlue->runner()->job();}
        const auto stands=[&](const mod::jobs::Job& of,const std::vector<std::string>& held){
            for(auto& o:of.objects)if(const auto* kind=mod::scenerykinds::find(o.structure)){const auto& p=o.spawn.at;const auto k=mod::scenerykinds::grown(*kind,o.size);
                const bool lifted=std::find(held.begin(),held.end(),o.id)!=held.end();wants.push_back(mod::scenery::want(o.id,k,{p.x,p.z,p.y},float(o.yaw),o.lift,o.tilt,lifted));shines(k,o.shine);
                if(const auto& decks=mod::decks::on(k);!lifted&&!decks.empty()){const auto under=wants.back().at;const auto* slab=mod::scenerykinds::find(std::string(mod::scenerykinds::Prefix)+mod::decks::Slab);   // what one stands on there
                    for(size_t n=0;n<decks.size();++n){auto w=mod::scenery::want(mod::decks::id(o.id,n),*slab,{0,0,0},0);w.at=mod::motion::from(under,decks[n]);w.box={};w.hidden=true;wants.push_back(std::move(w));}}}};
        if(const auto* stays=homesJob())stands(*stays,{});   // the homes and the hub near him, whatever else goes on
        if(job){
            stands(*job,editor&&editor->dragging()?editor->selected():std::vector<std::string>());
            for(auto& o:job->objects)if(o.force==mod::forcekinds::of(mod::forcekinds::Id::Cannon).name)for(auto& w:cannonWants(o))wants.push_back(std::move(w));
            // The piece in the hand itself, where it would go: seen, but in nobody's way and not in the way of the look at the ground.
            const bool shows=building&&!flyHand->open()&&!flyWriting&&!editor->dragging()&&flyAim.found&&flyAim.thing.empty()&&!sceneryCovers();
            if(shows&&flyHand->item().rfind("kit:",0)==0){size_t n=0;   // a thing of his own: every piece of it
                for(auto& x:editor->kits())if("kit:"+x.id==flyHand->item())for(auto& o:x.things)if(const auto* kind=mod::scenerykinds::find(o.asset)){const auto k=mod::scenerykinds::grown(*kind,mod::scene::sizeOf(o));
                    wants.push_back(mod::scenery::want("in the hand/"+std::to_string(n++),k,{flyAim.at.x+o.at.x,flyAim.at.z+o.at.z,flyAim.at.y+o.at.y},o.yaw,o.lift,o.tilt,true));const auto i=o.options.find("shine");shines(k,i==o.options.end()?std::string():i->second);}}
            if(shows&&(mod::creator::together(flyHand->item())||mod::creator::whole(flyHand->item()))){   // a whole scene or job: the scenery in it
                const auto look=mod::flycam::forward(flycamView);const double looks=std::atan2(double(look[0]),double(look[1]))*180/3.14159265358979;size_t n=0;auto& lies=sceneryLie;
                if(const auto& item=flyHand->item();lies.of!=item||(lies.room.done()&&now>=lies.at+400)){if(lies.of!=item){lies.turn=lies.up=0;lies.apart.reset();}
                    lies.of=item;lies.at=now;lies.looks=looks;lies.on=flyAim.at;lies.room.begin(mod::creator::parts(item),flyAim.at,looks,mod::creator::whole(item));}
                if(const uint64_t from=mod::nowUs();!lies.room.done()&&lies.room.step(flyGround(lies.on.y),[&]{return mod::nowUs()-from<2500;},flyBuilt(lies.on.y))){   // no longer a step than that: he sees every one of them
                    const auto& l=lies.room.found();lies.turn=l.heading-lies.looks;lies.up=std::min(l.up,8.);lies.apart.reset();if(l.apart)lies.apart=*l.apart-lies.on.y;}
                const double h=looks+lies.turn;
                for(auto& part:mod::creator::parts(flyHand->item()))if(const auto* k=mod::scenerykinds::find(part.what)){auto on=mod::creator::spot(part,flyAim.at,h);
                    auto& low=sceneryLows[n];if(now>=low.first+200||!low.first){const bool apart=part.apart&&lies.apart;const auto g=part.level||apart?mod::groundz::Ground{}:floorNear(on.x,on.z,on.y);low={now,g.found?double(g.z)-flyAim.at.y:part.level?lies.up:apart?*lies.apart:0};}
                    wants.push_back(mod::scenery::want("in the hand/"+std::to_string(n++),*k,{on.x,on.z,flyAim.at.y+low.second},float(mod::creator::facing(part,h)),part.lift,0,true));shines(*k,"");}}
            if(shows)if(const auto* k=mod::scenerykinds::find(flyHand->held())){
                const auto& p=flyAim.at;const float yaw=float(mod::flyedit::Hand::facing(flyAim));
                if(now>=sceneryLowAt+100||flyHand->held()!=sceneryLowOf){sceneryLowAt=now;sceneryLowOf=flyHand->held();sceneryLow=editor->sunk(sceneryLowOf,p,yaw);}
                wants.push_back(mod::scenery::want("in the hand",*k,{p.x,p.z,p.y},yaw,sceneryLow,0,true));shines(*k,"");}}
        raidWant(wants,shining);moversWant(wants,job,shining);picksWant(wants,job);
        if(inWorldNow()||flyEditing)tickLamps(shining);
        if(wants.empty()&&(!scenerySet||scenerySet->idle()))return;
        // What is no longer wanted goes also while he sleeps or a page is open, only not during a loading screen (live scn4).
        if(!inWorldNow()&&!flyEditing){if(!wants.empty())return;const auto u=mod::ui::read(*sampler,sampler->base,cache.available);if(!u.flagsKnown||(u.flags&mod::ui::LoadingMask))return;}
        const auto anchor=anchorNow();if(!anchor.entity)return;
        if(!scenerySet){
            if(sceneryNoted)return;
            try{scenerySet.emplace(mod::scenery::nativeApi(*sampler,[this]{return anchorNow().entity;},[this](const std::string& t){note(t.c_str());}));}
            catch(const std::exception& e){sceneryNoted=true;note((std::string("SCENERY unavailable: ")+e.what()+"\n").c_str());return;}}
        if(const auto gone=scenerySet->leaving(wants);!gone.empty())sceneryLetDown(gone);
        scenerySet->step(wants,flyEditing?flycamView.at:anchor.pose.position,anchor.entity,now,[this](const std::string& t){note(t.c_str());});
    }
    // Some of what stands goes (the job is over, it was taken out of the draft). Whoever stands on it, or drives there, comes down unhurt: the land may be far below (live 2026-12-25: a freighter in the sky, and
    // the game sets whoever died of it up there again).
    void Runtime::sceneryLetDown(const std::vector<std::string>& gone){
        const uint64_t now=mod::nowMs();const auto me=anchorNow();if(!me.entity||!me.pose.available||!me.pose.coherent||inEvent||flyEditing||wildHeld()||beastSits()||rider.riding())return;   // (while he builds he is held where he is: flycamPin)
        const auto& p=me.pose.position;const auto ray=rays();const auto h=ray?ray({p[0],p[1],p[2]+.6},{p[0],p[1],p[2]-600},mod::groundz::WalkLayer):std::nullopt;if(!h)return;
        std::set<uint64_t> its;for(auto& id:gone)for(const auto b:scenerySet->bodies(id))its.insert(b);
        const bool drives=localVehicle.riding&&localVehicle.at+1500>now;double floor=-1e9,land=-1e9;
        for(auto& q:*h)if(its.count(q.body))floor=std::max(floor,q.at[2]);else if(!drives||q.at[2]<p[2]-1.5)land=std::max(land,q.at[2]);   // (under a driver his own vehicle is met first)
        if(floor>land+LetDownMetres&&p[2]-land>LetDownMetres)letDown("what he stood on goes");}
    // A cannon of the job: its pieces as it points now (whoever lies in it aims it, mod_runtime_wild.cpp).
    std::vector<mod::scenery::Want> Runtime::cannonWants(const mod::jobs::Object& o){
        std::vector<mod::scenery::Want> v;const auto aim=wildAim(o.id).value_or(std::array<double,2>{double(o.yaw),std::clamp(double(o.tilt),mod::field::BarrelLow,mod::field::BarrelHigh)});
        for(auto& q:mod::rig::cannon({o.spawn.at.x,o.spawn.at.z,o.spawn.at.y},aim[0],aim[1]))if(const auto* k=mod::scenerykinds::find(std::string(mod::scenerykinds::Prefix)+q.kind)){
            auto w=mod::scenery::want(o.id+"/"+q.id,*k,{0,0,0},0,0,0,true);w.at=mod::rig::origin(q.at,k->x,k->y,-double(k->up),k->h,q.scale);w.box={};v.push_back(std::move(w));}
        return v;}
    // Whether the view still rests on what was just placed or is chosen: the next one of it would stand in it.
    bool Runtime::sceneryCovers() const {
        const auto& chosen=editor->selected();if(chosen.empty())return false;
        double x=0,z=0,r=0;size_t n=0;const auto things=editor->things();std::vector<const mod::scene::Object*> v;
        for(auto& o:things)if(std::find(chosen.begin(),chosen.end(),o.id)!=chosen.end()){v.push_back(&o);x+=o.at.x;z+=o.at.z;++n;}
        if(!n)return false;
        x/=double(n);z/=double(n);for(auto* o:v)r=std::max(r,std::hypot(o->at.x-x,o->at.z-z)+(mod::scenerykinds::is(o->asset)?double(o->radius):2.));
        const auto* k=mod::scenerykinds::find(flyHand->held());return std::hypot(flyAim.at.x-x,flyAim.at.z-z)<r+(k?double(k->radius()):flyHand->item().find(':')!=std::string::npos?r:2.)*.8;}
    // The lab's line (puppet.environment): `scenery piece ID NAME X Y Z`, `scenery put ID LOCATION UUID X Y Z [YAW]` (game axes, z up; Z g: the ground here), `scenery move ID X Y Z [YAW [TILT]]`,
    // `scenery drop ID`, `scenery grow ID K`, `scenery clear`, `scenery list`, `scenery show CARD FROM X Y Z`.
    void Runtime::sceneryLine(const std::string& text){
        std::istringstream in(text);std::string verb;in>>verb;mod::scenery::Want w;std::string uuid;
        auto place=[&](mod::scenery::Want& x){std::array<double,3> at{};float yaw=0,tilt=0;std::string z;if(!(in>>at[0]>>at[1]>>z))return false;
            if(z=="g"){const auto g=groundUnder(at[0],at[1],{});if(!g.found)return false;at[2]=g.z;}else at[2]=std::atof(z.c_str());
            if(!(in>>yaw))yaw=0;else in>>tilt;
            x.at=mod::scenery::placed(at,yaw,tilt);return true;};
        auto find=[&](const std::string& id){for(size_t i=0;i<sceneryLab.size();++i)if(sceneryLab[i].id==id)return int(i);return -1;};
        if(verb=="put"&&(in>>w.id>>w.location>>uuid)&&mod::scenery::parseUuid(uuid,w.uuid)&&mod::scenery::goodLocation(w.location)&&place(w)){
            if(const int i=find(w.id);i>=0)sceneryLab[size_t(i)]=w;else sceneryLab.push_back(w);}
        else if(verb=="move"&&(in>>w.id)&&find(w.id)>=0){auto& x=sceneryLab[size_t(find(w.id))];auto t=x;if(!place(t)){note("SCENERY no such place\n");return;}x=t;}
        else if(verb=="drop"&&(in>>w.id)&&find(w.id)>=0)sceneryLab.erase(sceneryLab.begin()+find(w.id));
        else if(verb=="piece"&&(in>>w.id)){std::string name;in>>name;const auto* k=mod::scenerykinds::find(std::string(mod::scenerykinds::Prefix)+name);   // by its name in the catalogue
            if(!k||!place(w)){note("SCENERY no such piece or place\n");return;}
            w=mod::scenery::want(w.id,*k,w.at.position,0);if(const int i=find(w.id);i>=0)sceneryLab[size_t(i)]=w;else sceneryLab.push_back(w);}
        else if(double k=0;verb=="grow"&&(in>>w.id>>k)&&k>0&&k<=100&&find(w.id)>=0){auto& r=sceneryLab[size_t(find(w.id))].at.rotation;   // drawn K times as large: do its meshes and its bodies take that?
            for(size_t n=0;n<3;++n){const double l=std::sqrt(r[3*n]*r[3*n]+r[3*n+1]*r[3*n+1]+r[3*n+2]*r[3*n+2]);for(size_t m=0;m<3&&l>0;++m)r[3*n+m]=float(r[3*n+m]/l*k);}}
        else if(verb=="show"){   // the pieces of a card from the FROMth, smallest first, in rows from X Y at the height Z: a page of a picture book
            std::string card;size_t from=0;double x0=0,y0=0,z=0;const auto* f=in>>card>>from>>x0>>y0>>z?mod::scenerykinds::family(card):nullptr;if(!f||from>=f->count){note("SCENERY no such card\n");return;}
            sceneryLab.clear();size_t last=from;double x=0,y=0,row=0,wide=0,large=0,high=0;
            // A page: pieces of about one size, as many as make about a square of six by six of them.
            for(size_t i=from;i<f->count;++i){const auto& k=mod::scenerykinds::Kinds[f->first+i];const double w=k.w*.1,d=k.d*.1,size=std::max({w,d,k.h*.1});
                if(i==from)large=size;
                if(sceneryLab.size()>=36||size>std::max(large*2.5,large+1.5))break;
                const double gap=std::max(.4,size*.25),across=std::max(4.,large*8);
                if(x>0&&x+w>across){y+=row+gap;x=row=0;if(y>across*.75)break;}
                sceneryLab.push_back(mod::scenery::want("show"+std::to_string(i),k,{x0+x+w/2,y0+y+d/2,z},0));x+=w+gap;row=std::max(row,d);wide=std::max(wide,x);high=std::max(high,k.h*.1);last=i;}
            note(("SCENERY show "+card+" "+std::to_string(from)+" to "+std::to_string(last)+" of "+std::to_string(f->count)+", "+std::to_string(wide)+" by "+std::to_string(y+row)+" m, "+std::to_string(high)+" m high\n").c_str());return;}
        else if(verb=="clear")sceneryLab.clear();
        else if(moversLine(verb,in))return;
        // `scenery lamp ID X Y Z R G B STRENGTH REACH`, `scenery lamp ID out`, `scenery lamp all out`: a light that shines (lamps.h)
        else if(std::string x;verb=="lamp"&&(in>>w.id>>x)){
            if(x=="out"){if(w.id=="all")lampsLab.clear();else lampsLab.erase(w.id);}
            else{mod::lamps::Lamp l;std::string z;l.at[0]=std::atof(x.c_str());if(!(in>>l.at[1]>>z>>l.colour[0]>>l.colour[1]>>l.colour[2]>>l.strength>>l.reach)){note("LAMP X Y Z R G B STRENGTH REACH\n");return;}
                if(z[0]=='g'){const auto g=groundUnder(l.at[0],l.at[1],{});if(!g.found){note("LAMP no ground there\n");return;}l.at[2]=g.z+(z.size()>1?std::atof(z.c_str()+1):0);}else l.at[2]=std::atof(z.c_str());
                lampsLab[w.id]=l;}
            note(("LAMP "+std::to_string(lampsLab.size())+" asked for, "+std::to_string(lampSet?lampSet->shining():0)+" shining\n").c_str());return;}
        else if(verb!="list"){note("SCENERY unknown line\n");return;}
        if(verb=="put"||verb=="move")for(auto& x:sceneryLab)if(x.id==w.id)note(("SCENERY "+x.id+" wanted at "+std::to_string(x.at.position[0])+" "+std::to_string(x.at.position[1])+" "+std::to_string(x.at.position[2])+"\n").c_str());
        note(("SCENERY "+std::to_string(sceneryLab.size())+" asked for, "+std::to_string(scenerySet?scenerySet->standing():0)+" standing\n").c_str());
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
