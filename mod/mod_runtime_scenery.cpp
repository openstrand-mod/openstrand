// The game's own scenery in a job, and the lab's line for it (scenery.h).
#include "runtime.h"
#include "runtime_headers.h"
#include "scenery.h"
#include <algorithm>
#include <sstream>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    void Runtime::tickScenery(uint64_t now){
        // What is in the hand or dragged follows the view: more often than what only stands.
        const bool building=flyEditing&&editor&&editor->active()&&flyHand&&flyReturn==FlyReturn::No;
        if(now<sceneryAt+(building?33:100)||!sampler)return;
        sceneryAt=now;
        std::vector<mod::scenery::Want> wants=sceneryLab;
        const mod::jobs::Job* job=nullptr;
        if(editor&&editor->active())job=&editor->draft();   // while it is tried too: what stands stays
        else if(jobGlue&&jobGlue->runner()){using S=mod::jobs::State;const auto st=jobGlue->runner()->state();
            if(st!=S::Finished&&st!=S::Failed&&st!=S::Abandoned)job=&jobGlue->runner()->job();}
        if(job){
            const std::vector<std::string> held=editor&&editor->dragging()?editor->selected():std::vector<std::string>();
            for(auto& o:job->objects)if(const auto* k=mod::scenerykinds::find(o.structure)){const auto& p=o.spawn.at;
                wants.push_back(mod::scenery::want(o.id,*k,{p.x,p.z,p.y},float(o.yaw),o.lift,o.tilt,std::find(held.begin(),held.end(),o.id)!=held.end()));}
            // The piece in the hand itself, where it would go: seen, but in nobody's way and not in the way of the look at the ground.
            if(building&&!flyHand->open()&&!flyWriting&&!editor->dragging()&&flyAim.found&&flyAim.thing.empty())if(const auto* k=mod::scenerykinds::find(flyHand->held())){
                const auto& p=flyAim.at;const float yaw=float(mod::flyedit::Hand::facing(flyAim));
                if(now>=sceneryLowAt+100||flyHand->held()!=sceneryLowOf){sceneryLowAt=now;sceneryLowOf=flyHand->held();sceneryLow=editor->sunk(sceneryLowOf,p,yaw);}
                wants.push_back(mod::scenery::want("in the hand",*k,{p.x,p.z,p.y},yaw,sceneryLow,0,true));}}
        if(wants.empty()&&(!scenerySet||scenerySet->idle()))return;
        if(!inWorldNow()&&!flyEditing)return;
        const auto anchor=anchorNow();if(!anchor.entity)return;
        if(!scenerySet){
            if(sceneryNoted)return;
            try{scenerySet.emplace(mod::scenery::nativeApi(*sampler,[this]{return anchorNow().entity;},[this](const std::string& t){note(t.c_str());}));}
            catch(const std::exception& e){sceneryNoted=true;note((std::string("SCENERY unavailable: ")+e.what()+"\n").c_str());return;}}
        scenerySet->step(wants,flyEditing?flycamView.at:anchor.pose.position,anchor.entity,now,[this](const std::string& t){note(t.c_str());});
    }
    // The lab's line (puppet.environment): `scenery put ID LOCATION UUID X Y Z [YAW]` (game axes, z up; Z g: the ground here), `scenery move ID X Y Z [YAW [TILT]]`,
    // `scenery drop ID`, `scenery clear`, `scenery list`.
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
        else if(verb=="clear")sceneryLab.clear();
        else if(verb!="list"){note("SCENERY unknown line\n");return;}
        if(verb=="put"||verb=="move")for(auto& x:sceneryLab)if(x.id==w.id)note(("SCENERY "+x.id+" wanted at "+std::to_string(x.at.position[0])+" "+std::to_string(x.at.position[1])+" "+std::to_string(x.at.position[2])+"\n").c_str());
        note(("SCENERY "+std::to_string(sceneryLab.size())+" asked for, "+std::to_string(scenerySet?scenerySet->standing():0)+" standing\n").c_str());
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
