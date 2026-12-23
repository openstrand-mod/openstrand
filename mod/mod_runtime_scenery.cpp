// The game's own scenery in a job, and the lab's line for it (scenery.h).
#include "runtime.h"
#include "runtime_headers.h"
#include "scenery.h"
#include <sstream>

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
    void Runtime::tickScenery(uint64_t now){
        if(now<sceneryAt+100||!sampler)return;
        sceneryAt=now;
        std::vector<mod::scenery::Want> wants=sceneryLab;
        if(wants.empty()&&(!scenerySet||scenerySet->idle()))return;
        if(!inWorldNow()&&!flyEditing)return;
        const auto anchor=anchorNow();if(!anchor.entity)return;
        if(!scenerySet){
            if(sceneryNoted)return;
            try{scenerySet.emplace(mod::scenery::nativeApi(*sampler,[this]{return anchorNow().entity;},[this](const std::string& t){note(t.c_str());}));}
            catch(const std::exception& e){sceneryNoted=true;note((std::string("SCENERY unavailable: ")+e.what()+"\n").c_str());return;}}
        scenerySet->step(wants,flyEditing?flycamView.at:anchor.pose.position,anchor.entity,now,[this](const std::string& t){note(t.c_str());});
    }
    // The lab's line (puppet.environment): `scenery put ID LOCATION UUID X Y Z [YAW]` (game axes, z up; Z g: the ground here), `scenery move ID X Y Z [YAW]`,
    // `scenery drop ID`, `scenery clear`, `scenery list`.
    void Runtime::sceneryLine(const std::string& text){
        std::istringstream in(text);std::string verb;in>>verb;mod::scenery::Want w;std::string uuid;
        auto place=[&](mod::scenery::Want& x){std::string z;if(!(in>>x.at[0]>>x.at[1]>>z))return false;
            if(z=="g"){const auto g=groundUnder(x.at[0],x.at[1],{});if(!g.found)return false;x.at[2]=g.z;}else x.at[2]=std::atof(z.c_str());
            if(!(in>>x.yaw))x.yaw=0;return true;};
        auto find=[&](const std::string& id){for(size_t i=0;i<sceneryLab.size();++i)if(sceneryLab[i].id==id)return int(i);return -1;};
        if(verb=="put"&&(in>>w.id>>w.location>>uuid)&&mod::scenery::parseUuid(uuid,w.uuid)&&mod::scenery::goodLocation(w.location)&&place(w)){
            if(const int i=find(w.id);i>=0)sceneryLab[size_t(i)]=w;else sceneryLab.push_back(w);}
        else if(verb=="move"&&(in>>w.id)&&find(w.id)>=0){auto& x=sceneryLab[size_t(find(w.id))];auto t=x;if(!place(t)){note("SCENERY no such place\n");return;}x=t;}
        else if(verb=="drop"&&(in>>w.id)&&find(w.id)>=0)sceneryLab.erase(sceneryLab.begin()+find(w.id));
        else if(verb=="clear")sceneryLab.clear();
        else if(verb!="list"){note("SCENERY unknown line\n");return;}
        if(verb=="put"||verb=="move")for(auto& x:sceneryLab)if(x.id==w.id)note(("SCENERY "+x.id+" wanted at "+std::to_string(x.at[0])+" "+std::to_string(x.at[1])+" "+std::to_string(x.at[2])+"\n").c_str());
        note(("SCENERY "+std::to_string(sceneryLab.size())+" asked for, "+std::to_string(scenerySet?scenerySet->standing():0)+" standing\n").c_str());
    }
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
