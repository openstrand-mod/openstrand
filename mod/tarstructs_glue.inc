    // ---- Structures in a boss trap's tar (tarstructs.h): the spared circles each tick, `structstate X Y R [mark]` ----
    // Included in mod.cpp's runtime class after mstate_glue.inc. The circles come from the registry's groups; the hook is
    // installed the first time a circle is needed (never removed: with no circle it hands the game's value on).
    mod::tarstructs::Tracker tarTracker;std::vector<mod::tarstructs::Circle> tarCircles;std::string tarHook="off";
    std::map<uint32_t,mod::tarstructs::Mark> tarMarks;
    void tarStructsTick(uint64_t now){
        namespace ts=mod::tarstructs;
        const auto c=tarTracker.step(spawnReg.groups(),now);
        if(c==tarCircles)return;
        if(!c.empty()&&tarHook=="off"){
#ifndef MOD_FAKE_NETWORK
            try{if(!sampler)throw std::runtime_error("no sampler");ts::install(*sampler);tarHook="on";note("TARSTRUCTS hook on: the structure tick's tar call (0x2cc4eea) asks the mod\n");}
            catch(const std::exception& e){tarHook="failed";note((std::string("TARSTRUCTS refused: tar.structures=spare not built in this build: ")+e.what()+" (structures sink)\n").c_str());}
#else
            tarHook="failed";note("TARSTRUCTS refused: tar.structures=spare needs the game (structures sink)\n");
#endif
        }
        std::ostringstream o;o<<"TARSTRUCTS spared circles "<<c.size();for(const auto& k:c)o<<" ("<<k.x<<","<<k.y<<" r "<<k.r<<")";o<<" hook "<<tarHook<<"\n";note(o.str().c_str());
        tarCircles=c;ts::publish(c);
    }
    void runStructState(const mod::tarstructs::Ask& a){
        namespace ts=mod::tarstructs;if(!mstateAllowed("STRUCTSTATE"))return;
        std::vector<ts::Row> rows;
#ifndef MOD_FAKE_NETWORK
        uint64_t manager=0;
        if(sampler&&sampler->read(sampler->base+0x7bf4960,&manager,8)&&manager){
            if(!imageSize)for(auto& sec:sampler->sections)imageSize=std::max(imageSize,sec.address+sec.size-sampler->base);
            for(const auto& r:mod::structures::readTable(*sampler,manager,sampler->base,imageSize)){
                ts::Row w;w.id=r.id;w.type=r.type;w.category=r.category;w.state=r.state;w.level=r.level;w.recordAt=r.at.position;w.recordRot=r.at.rotation;
                uint8_t owner=0,flags=0;float durability=0;uint64_t entity=0;
                if(r.object&&sampler->read(r.object+0xb2,&owner,1))w.owner=owner;
                if(r.object&&sampler->read(r.object+0xaa,&flags,1))w.inTar=(flags&4)!=0;
                if(r.object&&sampler->read(r.object+0xd8,&durability,4))w.durability=durability;
                std::array<double,3> at{};ts::Rotation rot{};
                if(r.object&&sampler->read(r.object+0x88,&entity,8)&&entity&&sampler->read(entity+0xc8,at.data(),24)&&sampler->read(entity+0xe0,rot.data(),36)
                   &&std::isfinite(at[0])&&std::isfinite(at[1])&&std::isfinite(at[2])){w.shownAt=at;w.shownRot=rot;}
                rows.push_back(w);}}
#endif
        rows=ts::select(rows,a);
        if(a.mark)for(const auto& r:rows)tarMarks[r.id]=ts::markOf(r);
        note((ts::askLine(a,tarHook,ts::sparedCount(),tarCircles.size(),tarMarks.size())+"\n").c_str());
        for(const auto& r:rows)note((ts::rowLine(r,a,tarMarks)+"\n").c_str());
        note((ts::endLine(rows,tarMarks)+"\n").c_str());
    }
