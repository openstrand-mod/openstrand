#include "runtime.h"
#include "looks.h"
#include "suitcolor.h"
#include "cutstate.h"
#include "codepins.h"
#include "../common/fileio.h"
// The player's own look (ownlook.h): the game's side. The inventory is the porter's own, found through looks.h (vtables and owner links
// checked); the only writes are the six outfit bytes and the worn flag of an accessory entry of that inventory, through ownlook.h's gate.
namespace mod_runtime {
#if !defined(MOD_FAKE_NETWORK)&&defined(_WIN32)
    namespace {
    // "" when this build keeps the accessory list and the outfit bytes where the proven one does.
    std::string outfitLayout(const mod::discovery::Sampler& sampler){
        // The accessory list and the outfit bytes are read by the game's inventory update; the five sites say this build's layout is the one proven.
        // The Xbox build does the list walk in a helper (inventory, kind) the update calls for each kind: the first worn flag, the
        // kind test at -0x1d and the 64 entries of 0x40 bytes are that helper's (the kind is a register there), the glasses A and
        // cap tests are the update's calls of it with kind 0x0d and 0x0f (the call's target spelled out), and the cap colour is
        // read through rdi.
        static const mod::codepins::Table pins={
            {"inventory update: the accessory list's first worn flag",0x27f0fd9,{0x48,0x8d,0xbe,0x16,0x38,0x00,0x00},
                {{"xbox",{0x48,0x81,0xc1,0x16,0x38,0x00,0x00,0xc5,0xf8,0x57,0xc0,0x44,0x38,0x51,0xe3,0x75,0x22,0x4d,0x85,0xc0,0x74,0x03,0x41,0x89,0x00,0x80,0x39,0x00}}}},
            {"inventory update: glasses A worn test",0x27f0fe6,{0x80,0x78,0xe3,0x0d,0x75,0x15,0x44,0x38,0x20},
                {{"xbox",{0xb2,0x0d,0x48,0x8b,0xcf,0xe8,0x79,0x95,0xfd,0xff}}}},
            {"inventory update: 64 accessory entries of 0x40 bytes",0x27f1001,{0x48,0xff,0xc2,0x48,0x83,0xc0,0x40,0x48,0x83,0xfa,0x40,0x7c,0xd8},
                {{"xbox",{0xff,0xc0,0x48,0x83,0xc1,0x40,0x83,0xf8,0x40,0x7c,0xcd}}}},
            {"inventory update: the cap's worn test",0x27f14b6,{0x80,0x78,0xe3,0x0f,0x75,0x19,0x44,0x38,0x20},
                {{"xbox",{0xb2,0x0f,0x48,0x8b,0xcf,0xe8,0x9f,0x91,0xfd,0xff}}}},
            {"inventory update: the cap colour",0x27f18eb,{0x0f,0xb6,0x96,0xe0,0x4b,0x00,0x00},{{"xbox",{0x0f,0xb6,0x97,0xe0,0x4b,0x00,0x00}}}}};
        static mod::codepins::Once checked;
        return checked.verify(sampler,pins);}
    }
#endif
    void Runtime::tickOwnLook(uint64_t now){
        if(!config.keepOwnLook||config.onlineServer.empty()||!sampler||!config.gameThread)return;
#if defined(MOD_FAKE_NETWORK)||!defined(_WIN32)
        health.unsupported("own_look","your own look is not kept here (it needs the game)",mod::nowMs());
        return;
#else
        namespace ol=mod::ownlook;
        if(!ownLook){
            if(ownLookTried||storyFolder.empty())return;   // the folder is known once the lab commands are set up
            ownLookTried=true;
            const auto why=outfitLayout(*sampler);
            if(!why.empty()){
                note(("OWNLOOK unavailable: "+why+"\n").c_str());
                health.refuse("own_look","your own look is not put back after another player's save (the game's inventory code differs)",mod::nowMs());
                return;}
            ownLook=std::make_unique<ol::Keeper>(config.lookFromOther,ol::Store{
                [this]{std::ifstream f(storyFolder/ol::fileName(config.lookPlayer),std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});},
                [this](const std::string& text){std::string why;if(!common::replaceFile(storyFolder/ol::fileName(config.lookPlayer),text,why))note(("OWNLOOK your look could not be remembered: "+why+"\n").c_str());}},
                [this](const std::string& row){note(("OWNLOOK "+row+"\n").c_str());});
            note((std::string("OWNLOOK on: ")+(config.lookFromOther?"this start loads another player's save; your own look is put back once the world has settled":"this start is from your own save; your look is remembered")
                  +(config.lookPlayer?"":" (the launcher did not say who plays: one file for this game)")+"\n").c_str());
            health.available("own_look",mod::nowMs());
        }
        const auto anchor=anchorNow();
        const uint64_t inv=anchor.pose.available?mod::looks::inventoryOf(*sampler,anchor.entity):0;
        // Nothing while a menu, an event, Photo Mode or a loading screen is up: the porter is not readable then, or the game is rewriting it.
        const bool busy=!inWorldNow()||inEvent||photoGuard.paused();
        auto* sp=&*sampler;
        ol::Inventory inventory;inventory.at=inv;inventory.read=[sp](uint64_t a,void* p,size_t n){return sp->read(a,p,n);};
        inventory.write=[](uint64_t a,const void* p,size_t n){SIZE_T got=0;return a&&WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(a),p,n,&got)&&got==n;};
        ownLook->tick(now,inv?anchor.entity:0,inv?&inventory:nullptr,busy);
        const auto& c=ownLook->counters();
        if(c.gaveUp>ownLookTold.gaveUp)health.fail("own_look","a part of your look could not be put back (the game sets it back)",mod::nowMs());
        if(c.failed>ownLookTold.failed&&c.gaveUp==ownLookTold.gaveUp)health.fail("own_look","a write of your look was refused",mod::nowMs());
        ownLookTold=c;
        health.nowText("own_look",ownLook->mine().valid?"remembered; put back "+std::to_string(c.restores)+(c.restores==1?" time":" times")+" this game":"nothing remembered yet");
#endif
    }
    // The suit colour the player chose (suitcolor.h): the one byte of the inventory, written through the same gate as the own look.
    struct Runtime::SuitColorState {bool tried=false;std::unique_ptr<mod::suitcolor::Keeper> keeper;mod::suitcolor::Memory saved;std::filesystem::path file;};
    void Runtime::tickSuitColor(uint64_t now){
#if !defined(MOD_FAKE_NETWORK)&&defined(_WIN32)
        namespace sc=mod::suitcolor;auto& st=*suitColorState;
        if(!sampler||!config.gameThread||storyFolder.empty())return;
        if(!st.tried){st.tried=true;
            st.file=storyFolder/("suit-color-"+std::to_string(config.lookPlayer)+".txt");
            std::ifstream f(st.file,std::ios::binary);st.saved=sc::decode(std::string((std::istreambuf_iterator<char>(f)),{}));
            const auto why=outfitLayout(*sampler);
            if(!why.empty()){note(("SUITCOLOR unavailable: "+why+"\n").c_str());health.unavailable("suit_color","the suit keeps the save's colour: this game's inventory differs",mod::nowMs());}
            else{st.keeper=std::make_unique<sc::Keeper>(st.saved);if(config.suitColor!=sc::AsInGame)health.available("suit_color",mod::nowMs());}}
        if(!st.keeper||(config.suitColor==sc::AsInGame&&st.saved==sc::Memory{}))return;
        const auto anchor=anchorNow();
        const uint64_t inv=anchor.pose.available?mod::looks::inventoryOf(*sampler,anchor.entity):0;uint8_t byte=0xff;
        const uint64_t at=inv+mod::looks::InventoryOutfit+mod::ownlook::SuitByte;
        const bool known=inv&&sampler->read(at,&byte,1),busy=!inWorldNow()||inEvent||photoGuard.paused();
        const bool room=(gameStateNow&(mod::cutstate::GsPrivateRoom|mod::cutstate::GsStayRoom))!=0;
        const auto put=st.keeper->step(now,known?anchor.entity:0,busy,room,config.suitColor,byte);
        if(!(st.keeper->memory()==st.saved)){st.saved=st.keeper->memory();std::string why;   // before the byte: what was there must not be lost
            if(!common::replaceFile(st.file,sc::encode(st.saved),why))note(("SUITCOLOR the save's own colour could not be remembered: "+why+"\n").c_str());
            if(st.saved.yielded!=sc::AsInGame)note(("SUITCOLOR the colour picked in the private room stays: "+std::to_string(byte)+"\n").c_str());}
        if(!put)return;
        SIZE_T got=0;const bool ok=mod::ownlook::writable(inv,at,1)&&WriteProcessMemory(GetCurrentProcess(),reinterpret_cast<void*>(at),&*put,1,&got)&&got==1;
        note(("SUITCOLOR "+std::to_string(byte)+" -> "+std::to_string(*put)+(ok?"":", refused")+"\n").c_str());
#else
        (void)now;
#endif
    }
    // The porter's own variant and worn gear, written to the log at transitions (ownwear.h). Reads only; nothing is sent or written.
    void Runtime::tickOwnWear(uint64_t now){
        if(!sampler||!config.gameThread||now-ownWearAt<1000)return;
        ownWearAt=now;
        const auto anchor=anchorNow();
        mod::ownwear::Sample s;
        uint64_t manager=0;
        if(anchor.pose.available&&sampler->read(sampler->base+mod::game::DSCatcherManager::Slot,&manager,8)&&manager)s.world=anchor.entity^manager;
        s.inEvent=inEvent;s.loading=!inWorldNow();
        s.settled=!inEvent&&!s.loading&&now-eventOverAt>=mod::activeTimers().gearSettleMs&&anchor.pose.available;
        if(s.world){
            if(auto v=mod::puppet::readBodyVariant(*sampler,anchor.entity)){
                s.variantRead=true;s.worn=v->worn;s.wanted=v->wanted;s.state=v->state;s.suspect=mod::puppet::bodyVariantSuspect(*v);
                s.variantName=mod::puppet::bodyVariantName(v->worn);}
            if(s.settled){
                if(now-ownWearGearAt>=4000||!ownWearGear.gearRead){
                    ownWearGearAt=now;ownWearGear=mod::ownwear::Sample();
                    auto nodes=gearNodes(anchor.entity);
                    ownWearGear.gearRead=true;ownWearGear.pieces=unsigned(mod::gear::worn(nodes,sampler->base).size());
                    for(auto& n:nodes)if(n.parent<0&&n.vtable==sampler->base+mod::gear::BackpackVtable){ownWearGear.backpack=true;break;}}
                s.gearRead=ownWearGear.gearRead;s.pieces=ownWearGear.pieces;s.backpack=ownWearGear.backpack;
            }else ownWearGear=mod::ownwear::Sample();
        }
        for(auto& line:ownWear.step(s,now))note((line+"\n").c_str());
    }
}
