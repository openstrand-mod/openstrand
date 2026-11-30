#include "debugmenu.h"
#include "commands.h"
#include "spawnkinds.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#endif
namespace mod::debugmenu {
std::u16string body(const std::vector<Item>& items,size_t selected){
    std::u16string out=u"Test mode";
    for(size_t i=0;i<items.size();++i){
        out+=i==selected?u"\n> ":u"\n   ";out+=items[i].name;out+=*items[i].on?u": ON":u": OFF";}
    return out;
}
bool Menu::show(unsigned row){
    dialog::Request r;r.body=body(items_,selected_);r.rows={u"Switch",u"Next",u"Close"};r.start=row;
    if(!api_.open(r))return false;
    open_=true;seen_=false;row_=row;++opens_;return true;
}
void Menu::tick(bool pressed,bool allowed,uint64_t now){
    if(open_){
        const unsigned row=api_.take();
        if(row==dialog::NoAnswer){
            const bool up=api_.showing();
            if(up)seen_=true;
#ifndef MUTANT_DEBUGMENU_STUCK
            else if(seen_){open_=false;log_("DEBUGMENU closed by the game\n");}
#endif
            return;
        }
        open_=false;
        if(row==RowSwitch&&!items_.empty()){
            bool& on=*items_[selected_].on;
#ifndef MUTANT_DEBUGMENU_NO_SWITCH
            on=!on;
#endif
            ++switches_;log_("DEBUGMENU switched "+std::to_string(selected_)+(on?" on\n":" off\n"));
            again_=true;row_=RowSwitch;until_=now+ReopenMs;
        }else if(row==RowNext&&!items_.empty()){
#ifndef MUTANT_DEBUGMENU_NEXT
            selected_=(selected_+1)%items_.size();
#else
            selected_=0;
#endif
            again_=true;row_=RowNext;until_=now+ReopenMs;
        }else log_("DEBUGMENU closed\n");
        return;
    }
    if(again_){
#ifndef MUTANT_DEBUGMENU_FOREVER
        if(now>=until_){again_=false;log_("DEBUGMENU not reopened: the game stayed busy\n");return;}
#endif
        if(allowed&&api_.free()&&show(row_))again_=false;
        return;
    }
#ifndef MUTANT_DEBUGMENU_EVENT
    const bool ok=allowed;
#else
    const bool ok=true;
#endif
    if(!pressed)return;
    if(!ok||!api_.free()){log_(ok?"DEBUGMENU not now: a menu or dialogue of the game is up\n":"DEBUGMENU not now: not in the world, or a game event runs\n");return;}
    if(show(RowSwitch))log_("DEBUGMENU opened\n");else log_("DEBUGMENU could not open\n");
}

// ---- F7: the debug menu ----
bool enabled(const Config& c){
    return c.debugMenu||c.testMode.on;
}
std::vector<Nav> padKeys(uint16_t before,uint16_t now){
    const uint16_t down=uint16_t(now&~before);std::vector<Nav> out;
    if(down&PadUp)out.push_back(Nav::Up);
    if(down&PadDown)out.push_back(Nav::Down);
    if(down&PadLeft)out.push_back(Nav::Left);
    if(down&PadRight)out.push_back(Nav::Right);
    if(down&PadA)out.push_back(Nav::Enter);
    if(down&PadB)out.push_back(Nav::Back);
    if(down&PadLB)out.push_back(Nav::PageUp);
    if(down&PadRB)out.push_back(Nav::PageDown);
    return out;
}
bool padChord(uint16_t before,uint16_t now){return (now&PadOpen)==PadOpen&&(before&PadOpen)!=PadOpen;}
namespace {
using Args=std::function<std::string(const std::vector<int64_t>&,const Context&)>;
Param num(std::string name,int64_t min,int64_t max,int64_t value,int64_t step=1){Param p;p.name=std::move(name);p.min=min;p.max=max;p.value=value;p.step=step;return p;}
Param at(std::string name,int axis){Param p=num(std::move(name),-200000,200000,0,1);p.here=axis;return p;}
Action cmd(std::string id,std::string name,std::string file,std::string verb,std::vector<Param> params={},Args args={}){
    Action a;a.id=std::move(id);a.name=std::move(name);a.kind=Kind::Command;a.file=std::move(file);a.verb=std::move(verb);a.params=std::move(params);a.args=std::move(args);return a;}
Args words(std::string w){return [w](const std::vector<int64_t>&,const Context&){return w;};}
// One value v becomes base + v * scale (the command files' packed numbers, "catcher 100+N", "order N+1000000000").
Args packed(int64_t base,int64_t scale=1){return [base,scale](const std::vector<int64_t>& v,const Context&){return v.empty()?std::string():std::to_string(base+v[0]*scale);};}
Action press(std::string id,std::string name,unsigned vk,uint64_t hold=PressHoldMs){Action a;a.id=std::move(id);a.name=std::move(name);a.kind=Kind::Press;a.vk=vk;a.holdMs=hold;return a;}
Action toggle(std::string id,std::string name,bool* on){Action a;a.id=std::move(id);a.name=std::move(name);a.kind=Kind::Toggle;a.on=on;
    if(!on)a.notYet="only in test mode (test_mode)";
    return a;}
Action later(std::string id,std::string name,std::string why){Action a;a.id=std::move(id);a.name=std::move(name);a.notYet=std::move(why);return a;}
std::string metres(double v){std::ostringstream o;o.setf(std::ios::fixed);o.precision(1);o<<v;return o.str();}
std::string joined(const std::vector<int64_t>& v){std::string out;for(auto x:v){if(!out.empty())out+=' ';out+=std::to_string(x);}return out;}
}
std::vector<Category> catalogue(const Facts& f){
    const std::string cargo="puppet.cargo",ride="puppet.ride",twin="puppet.double",debug="puppet.debug";
    // Metres ahead of my facing, to my right and up, as game X Y Z (z up); facing unknown: ahead is north, right east.
    const Args ahead=[](const std::vector<int64_t>& v,const Context& k)->std::string{
        if(!k.hereKnown||v.size()<3)return {};
        double fx=0,fy=1;
#ifndef MUTANT_DEBUGMENU_NORTH_ONLY
        if(k.facingKnown){fx=k.forward[0];fy=k.forward[1];}
#endif
        const double rx=fy,ry=-fx;   // his right in the ground plane (testmode::places)
        return metres(k.here[0]+double(v[0])*fx+double(v[1])*rx)+" "+metres(k.here[1]+double(v[0])*fy+double(v[1])*ry)+" "+metres(k.here[2]+double(v[2]));};
    std::vector<Category> c;
    c.push_back({"Players and stand-ins",{
        cmd("players.peer","Stand-in: the partner, or the nearest player in group play",twin,"peer"),
        cmd("players.echo","Stand-in partner: echoes my moves",twin,"echo"),
        cmd("players.echoown","Stand-in partner: my own body echoes me",twin,"echoown"),
        cmd("players.lead","Stand-in partner: walks ahead of me",twin,"lead"),
        cmd("players.off","Stand-in partner off",twin,"off"),
        cmd("players.crowd","Crowd of stand-in bodies",twin,"crowd",{num("bodies",0,200,8)}),
        cmd("players.tagon","Name tag over the partner: on",ride,"tag",{},words("on")),
        cmd("players.tagoff","Name tag over the partner: off",ride,"tag",{},words("off")),
        cmd("players.tagall","Name tags: every body",ride,"tag",{},words("all")),
        cmd("players.tagnear","Name tags: nearest only",ride,"tag",{},words("near")),
        cmd("players.gearon","Partner's gear copies: on","puppet.gear","on"),
        cmd("players.gearoff","Partner's gear copies: off","puppet.gear","off"),
        cmd("players.stack","Cases drawn on the partner's back",ride,"stack",{num("cases",0,12,4)}),
        cmd("players.stackauto","Cases on the partner: what he carries",ride,"stack",{},words("auto")),
        cmd("players.stackoff","Cases on the partner: none",ride,"stack",{},words("off")),
        cmd("players.vitals","Log my scan counter and status pairs",ride,"vitals"),
        cmd("players.spectatestop","Stop watching another player","puppet.spectate","spectate",{},words("stop")),
        later("players.spectate","Watch a chosen player","needs a player picker (watch with the player list: hold O, then [ or ])"),
        later("players.spawnbot","Spawn a stand-in player that walks on its own","no bot body yet: the stand-ins only copy this porter or a real partner"),
    }});
    c.push_back({"Movement and teleport",{
        cmd("move.goto","Teleport to X Y Z (the game's player teleport)",ride,"goto",{at("x",0),at("y",1),at("z",2)}),
        cmd("move.by","Teleport by metres east, north, up",ride,"goto",{num("east",-5000,5000,0,5),num("north",-5000,5000,0,5),num("up",-500,500,0,1)},
            [](const std::vector<int64_t>& v,const Context& k)->std::string{
                if(!k.hereKnown||v.size()<3)return {};
                return metres(k.here[0]+double(v[0]))+" "+metres(k.here[1]+double(v[1]))+" "+metres(k.here[2]+double(v[2]));}),
        cmd("move.place","Put me exactly at X Y Z facing H (no ground)",ride,"place",{at("x",0),at("y",1),at("z",2),num("heading",0,359,0,15)}),
        cmd("move.continue","Load the last save again (from the title screen)",ride,"continue"),
        later("move.toplayer","Teleport to another player","needs a player picker over the relay's positions"),
        later("move.tomark","Teleport to the map marker","the map marker's position is not read yet"),
    }});
    {Category k{"Cargo",{}};
     k.actions.push_back(cmd("cargo.list","List cargo within N metres (0: all)",cargo,"list",{num("metres",0,1000,30,10)}));
     if(!f.materials.empty()){auto hashes=f.materials;
         k.actions.push_back(cmd("cargo.material","Make a material crate behind me",debug,"cargo.bytype",{num("material",0,int64_t(hashes.size())-1,0)},
             [hashes](const std::vector<int64_t>& v,const Context&)->std::string{
                 if(v.empty()||v[0]<0||size_t(v[0])>=hashes.size())return {};
                 return std::to_string(hashes[size_t(v[0])]);}));}
     else k.actions.push_back(later("cargo.material","Make a material crate behind me","no material's item hash is known for this build"));
     if(f.materialsKey)k.actions.push_back(press("cargo.materials","Test mode: drop a set of material crates",f.materialsKey));
     k.actions.push_back(cmd("cargo.handleft","Top case of my back into the left hand",cargo,"hand",{},words("6")));
     k.actions.push_back(cmd("cargo.handright","Top case of my back into the right hand",cargo,"hand",{},words("7")));
     k.actions.push_back(cmd("cargo.orderstart","Start order N",cargo,"order",{num("order",0,9999,0)},packed(0)));
     k.actions.push_back(cmd("cargo.ordercomplete","Complete order N",cargo,"order",{num("order",0,9999,0)},packed(1000000000)));
     k.actions.push_back(cmd("cargo.ordergiveup","Give up order N",cargo,"order",{num("order",0,9999,0)},packed(2000000000)));
     k.actions.push_back(cmd("cargo.unit","Mark unit n of order N delivered here",cargo,"unit",{num("order",0,9999,0),num("unit",0,9,0)},
         [](const std::vector<int64_t>& v,const Context&){return v.size()<2?std::string():std::to_string(v[0]*10+v[1]);}));
     k.actions.push_back(cmd("cargo.unitlose","Lose unit n of order N (partial hand-in)",cargo,"unitlose",{num("order",0,9999,0),num("unit",0,9,0)},
         [](const std::vector<int64_t>& v,const Context&){return v.size()<2?std::string():std::to_string(v[0]*10+v[1]);}));
     k.actions.push_back(cmd("cargo.loadinfo","Log the cargo records of order N",cargo,"loadinfo",{num("order",0,9999,0)}));
     k.actions.push_back(cmd("cargo.rewards","Log every facility's connection points",cargo,"rewards",{},words("0")));
     k.actions.push_back(cmd("cargo.likes","Log my likes and grades",cargo,"rewards",{},words("1")));
     k.actions.push_back(cmd("cargo.rewardadd","Add connection points to facility row",cargo,"reward_add",{num("row",0,99,0),num("points",1,9999,100,100)},
         [](const std::vector<int64_t>& v,const Context&){return v.size()<2?std::string():std::to_string(v[0]*10000+v[1]);}));
     k.actions.push_back(cmd("cargo.bytype","Make cargo by catalogue key (not row or case type)",debug,"cargo.bytype",{num("catalogue key",1,4294967295LL,0x0782598d)}));
     k.actions.push_back(later("cargo.weapons","Give a weapon or equipment","use cargo.bytype with a loaded equipment key; default ammo and usability remain unverified"));
     c.push_back(std::move(k));}
    c.push_back({"Vehicles",{
        cmd("vehicles.lead","A vehicle of kind K drives ahead of me (as a partner's)",ride,"lead",{num("kind",1,3,1)}),
        cmd("vehicles.park","That vehicle stops where it is",ride,"park"),
        cmd("vehicles.rider","Hide or show the body on it",ride,"rider"),
        cmd("vehicles.on","Partner vehicle drawing: on",ride,"on"),
        cmd("vehicles.off","Partner vehicle drawing: off",ride,"off"),
        cmd("vehicles.cart","A floating carrier N metres east of me",cargo,"cart",{num("metres",1,30,3)}),
        cmd("vehicles.cartmove","Every floating carrier N metres east of me",cargo,"cartmove",{num("metres",1,30,3)}),
        cmd("vehicles.cartfree","Nearest floating carrier: let go",cargo,"cartlink",{},words("0")),
        cmd("vehicles.cartme","Nearest floating carrier: tied to me",cargo,"cartlink",{},words("1")),
        cmd("vehicles.cartride","Nearest floating carrier: tied to my vehicle",cargo,"cartlink",{},words("2")),
        cmd("vehicles.read","Log the vehicle I ride once","puppet.vehicle","read"),
        cmd("vehicles.watch","Log the vehicle I ride for a while","puppet.vehicle","watch"),
        cmd("vehicles.truck","Truck N metres ahead of me, right, up (UNVERIFIED; may save)",debug,"vehicles.truck",{num("ahead",-100,100,8),num("right",-100,100,0),num("up",-20,20,1)},ahead),
        cmd("vehicles.bike","Reverse trike N metres ahead of me, right, up (UNVERIFIED; may save)",debug,"vehicles.bike",{num("ahead",-100,100,8),num("right",-100,100,0),num("up",-20,20,1)},ahead),
        later("vehicles.charge","Charge my vehicle's battery","the riding vehicle's charge field is not known"),
    }});
    c.push_back({"Enemies (MULEs, BTs, terrorists)",{
        cmd("enemies.muleknock","Nearest MULE: knocked out",cargo,"mule",{},words("0")),
        cmd("enemies.mulefaint","Nearest MULE: fainted",cargo,"mule",{},words("1")),
        cmd("enemies.mulesleep","Nearest MULE: asleep",cargo,"mule",{},words("2")),
        cmd("enemies.muledead","Nearest MULE: dead",cargo,"mule",{},words("3")),
        cmd("enemies.muleat","Log the N MULEs nearest to me",cargo,"muleat",{num("MULEs",1,12,4)}),
        cmd("enemies.mulemove","Move the nearest MULE N cm east",cargo,"mulemove",{num("cm",10,2000,50,10)}),
        cmd("enemies.mulegoal","Log the walk goals of the N nearest MULEs",cargo,"mulegoal",{num("MULEs",1,12,4)}),
        cmd("enemies.mulegoto","Send the nearest walking MULE N cm east",cargo,"mulegoto",{num("cm",100,5000,500,100)}),
        cmd("enemies.gazer","Kill the nearest gazer",cargo,"gazer",{},words("1")),
        cmd("enemies.gazerbody","Kill the nearest gazer with a body",cargo,"gazer",{},words("2")),
        cmd("enemies.voidouts","Log the voidout craters",cargo,"voidout",{},words("0")),
        cmd("enemies.voidout","A voidout crater 70 m ahead (N metres)",cargo,"voidout",{num("metres",10,300,60,10)}),
        cmd("enemies.humaninv","Log loaded human bosses, warriors and mission gates",cargo,"humaninv"),
        cmd("enemies.higgsinv","Log Higgs resource, config, actor and mission gates",cargo,"higgsinv"),
        cmd("enemies.higgskeep","Keep Higgs resources (inside replay 34; lab)",cargo,"higgskeep"),
        cmd("enemies.higgskept","Log retained Higgs references and stream",cargo,"higgskept"),
        cmd("enemies.higgsrestore","Restore Higgs unit (settled open world; lab)",cargo,"higgsrestore"),
        cmd("enemies.higgsat","Higgs at X Y Z, phase 0 or 1 (lab; unverified)",cargo,"higgsat",{at("x",0),at("y",1),at("z",2),num("phase",0,1,0)}),
        cmd("enemies.higgsrelease","Release only Higgs made here",cargo,"higgsrelease"),
        cmd("enemies.higgsdrop","Return retained Higgs references (release first)",cargo,"higgsdrop"),
        cmd("enemies.warriorat","Battle warriors at X Y Z (loaded resource required; UNVERIFIED)",cargo,"warriorat",{num("warriors",1,64,1),at("x",0),at("y",1),at("z",2)}),
        cmd("enemies.warriorrelease","Remove warriors made here",cargo,"warriorrelease"),
        cmd("enemies.warriorbody","Warriors made here: body check, promotion when the game left one out",cargo,"warriorbody"),
        cmd("enemies.warriorkeep","Keep the battle warrior resource (inside the Cliff replay; lab)",cargo,"warriorkeep"),
        cmd("enemies.warriorkept","Log the kept warrior resource",cargo,"warriorkept"),
        cmd("enemies.warriorrestore","Make the kept warrior unit again (settled open world; lab)",cargo,"warriorrestore"),
        cmd("enemies.warriordrop","Give the kept warrior resource back",cargo,"warriordrop"),
        cmd("enemies.humanscenehiggs","Higgs: where his unit, config and weapons came from (read only; inside replay 34)",cargo,"humanscene",{},words("higgs")),
        cmd("enemies.humanscenesoldier","Soldiers: where their unit, config and rifle came from (read only; inside replay 36)",cargo,"humanscene",{},words("soldier")),
        cmd("enemies.humanloadhiggs","Higgs: stream his files here, pool N (lab; untested)",cargo,"humanload",{num("pool",1,64,1)},
            [](const std::vector<int64_t>& v,const Context&){return v.empty()?std::string():"higgs pool "+std::to_string(v[0]);}),
        cmd("enemies.humanloadsoldier","Soldiers: stream their files here, pool N (lab; untested)",cargo,"humanload",{num("pool",1,64,8)},
            [](const std::vector<int64_t>& v,const Context&){return v.empty()?std::string():"soldier pool "+std::to_string(v[0]);}),
        cmd("enemies.humanloadcliff","Cliff: stream the WW1 area file here, pool N (lab; untested)",cargo,"humanload",{num("pool",1,64,1)},
            [](const std::vector<int64_t>& v,const Context&){return v.empty()?std::string():"cliff pool "+std::to_string(v[0]);}),
        cmd("enemies.cliffat","Cliff at X Y Z (after humanload cliff; lab; untested)",cargo,"cliffat",{at("x",0),at("y",1),at("z",2)}),
        cmd("enemies.cliffrelease","Release the Cliffs made here",cargo,"cliffrelease"),
        cmd("enemies.humanloadgun","WW1 fixed guns: stream the WW1 area file here, pool N (lab; untested)",cargo,"humanload",{num("pool",1,64,8)},
            [](const std::vector<int64_t>& v,const Context&){return v.empty()?std::string():"gun_ww1 pool "+std::to_string(v[0]);}),
        cmd("enemies.humanatgun","WW1 fixed guns at X Y Z (after humanload gun; lab; untested)",cargo,"humanat",{num("guns",1,64,1),at("x",0),at("y",1),at("z",2)},
            [](const std::vector<int64_t>& v,const Context& c){(void)c;return v.size()<4?std::string():"gun_ww1 "+std::to_string(v[0])+" "+std::to_string(v[1])+" "+std::to_string(v[2])+" "+std::to_string(v[3]);}),
        cmd("enemies.humanrelease","Release the guns, launchers and planes made here",cargo,"humanrelease"),
        cmd("enemies.humanloaded","Streamed Higgs / soldiers: progress, then hand them to higgsat / warriorat (lab)",cargo,"humanloaded"),
        cmd("enemies.humanunload","Streamed Higgs / soldiers: give them back (release first; lab)",cargo,"humanunload"),
        cmd("enemies.mulereinforce","MULE reinforcements: N new MULEs (the game's call)",cargo,"mulereinforce",{num("MULEs",1,8,2)}),
        cmd("enemies.mulereinforcehere","MULE reinforcements: N new MULEs, M m east of me",cargo,"mulereinforce",{num("MULEs",1,8,2),num("east",0,500,40,10)},
            [](const std::vector<int64_t>& v,const Context& k)->std::string{
                if(!k.hereKnown||v.size()<2)return {};
                return std::to_string(v[0])+" "+metres(k.here[0]+double(v[1]))+" "+metres(k.here[1])+" "+metres(k.here[2]);}),
        cmd("enemies.mulerelease","MULE reinforcements made here: remove",cargo,"mulerelease",{},words("0")),
        cmd("enemies.muleexpire","MULE reinforcements made here: let the game expire them",cargo,"mulerelease",{},words("1")),
        // The spawn registry (spawnreg.h): any boss or enemy by its kind's number (spawnkinds.h order), N of it 20 m ahead.
        cmd("enemies.spawn","Spawn any boss or enemy: kind N (0 titan ... see `spawned`), count, behaviour 0 hold 1 roam 2 toward (lab)",cargo,"spawn",
            {num("kind",0,int64_t(spawnkinds::count())-1,0),num("count",1,int64_t(spawnkinds::CountMax),1),num("behaviour",0,2,1)},
            [](const std::vector<int64_t>& v,const Context& k)->std::string{
                if(!k.hereKnown||v.size()<3)return {};
                const auto* kind=spawnkinds::at(size_t(v[0]));if(!kind)return {};
                double fx=1,fy=0;if(k.facingKnown){fx=k.forward[0];fy=k.forward[1];}
                return std::string(kind->name)+" "+std::to_string(v[1])+" "+metres(k.here[0]+20*fx)+" "+metres(k.here[1]+20*fy)+" "+metres(k.here[2])+" "
                    +spawnkinds::behaviourName(spawnkinds::Behaviour(std::clamp<int64_t>(v[2],0,2)));}),
        cmd("enemies.spawned","The spawn registry: each group placed, its state (spawned)",cargo,"spawned"),
        cmd("enemies.despawnall","The spawn registry: give every group back (despawn all)",cargo,"despawn",{},words("all")),
        later("enemies.alarm","Alarm the nearest camp","only every calm camp at once (the `mule` test does it); the nearest camp is not known"),
    }});
    c.push_back({"Bosses",{
        cmd("bosses.catcher","Catcher: bring it at me",cargo,"catcher",{},words("0")),
        cmd("bosses.catcherback","Catcher: send it back",cargo,"catcher",{},words("1")),
        cmd("bosses.catcheroff","Catcher: force it off",cargo,"catcher",{},words("4")),
        cmd("bosses.catcherhit","Catcher: take N percent off",cargo,"catcher",{num("percent",1,100,10,5)},packed(100)),
        cmd("bosses.end","End every catcher fight (reason)",cargo,"catcherend",{num("reason",0,8,0)}),
        cmd("bosses.catcherat","Catcher fight at X Y Z (inside a BT area)",cargo,"catcherat",{at("x",0),at("y",1),at("z",2),num("type (8 any)",0,8,8)}),
        cmd("bosses.catcherahead","Catcher fight N m east of me (inside a BT area)",cargo,"catcherat",{num("east",0,500,60,10),num("type (8 any)",0,8,8)},
            [](const std::vector<int64_t>& v,const Context& k)->std::string{
                if(!k.hereKnown||v.size()<2)return {};
                return metres(k.here[0]+double(v[0]))+" "+metres(k.here[1])+" "+metres(k.here[2])+" "+std::to_string(v[1]);}),
        cmd("bosses.catchermove","Catcher fight N m east of me, anywhere (moves a BT area for the call)",cargo,"catcherat_move",{num("east",0,500,60,10),num("type (8 any)",0,8,8)},
            [](const std::vector<int64_t>& v,const Context& k)->std::string{
                if(!k.hereKnown||v.size()<2)return {};
                return metres(k.here[0]+double(v[0]))+" "+metres(k.here[1])+" "+metres(k.here[2])+" "+std::to_string(v[1]);}),
        cmd("bosses.catcheratback","Catcher fight (catcherat): send it back",cargo,"catcherat_end",{},words("1")),
        cmd("bosses.catcheratoff","Catcher fight (catcherat): force it off (untested)",cargo,"catcherat_end",{},words("4")),
        cmd("bosses.catcheratbackclean","Catcher fight (catcherat): send it back, no cleared sphere left",cargo,"catcherat_end",{},words("101")),
        cmd("bosses.catcheratoffclean","Catcher fight (catcherat): force it off, no cleared sphere left",cargo,"catcherat_end",{},words("104")),
        cmd("bosses.catcheratread","Catcher fight (catcherat): log records and cleared spheres",cargo,"catcherat_end",{},words("0")),
        cmd("bosses.arenaplantitan","Titan arena: log mission scene references (read only; lab)",cargo,"arenaplan",{},words("titan")),
        cmd("bosses.arenaplanwhale","Whale arena: log mission scene references (read only; lab)",cargo,"arenaplan",{},words("whale")),
        cmd("bosses.arenascenetitan","Titan arena: log its scene, ancestors and streaming links (read only; lab)",cargo,"arenascene",{},words("titan")),
        cmd("bosses.arenascenewhale","Whale arena: log its scene, ancestors and streaming links (read only; lab)",cargo,"arenascene",{},words("whale")),
        cmd("bosses.arenaloadtitan","Titan arena: stream its objects here by Location (lab, untested)",cargo,"arenaload",{},words("titan")),
        cmd("bosses.arenaloadwhale","Whale arena: stream its objects here by Location (lab, untested)",cargo,"arenaload",{},words("whale")),
        cmd("bosses.arenaloadtitantemplate","Titan arena: stream its objects and take the file's own territory (lab, untested)",cargo,"arenaload",{},words("titan template")),
        cmd("bosses.arenaloadwhaletemplate","Whale arena: stream its objects and take the file's own territory (lab, untested)",cargo,"arenaload",{},words("whale template")),
        cmd("bosses.arenaloadtitanscene","Titan arena: load its registered scene (lab; a world that has it)",cargo,"arenaload",{num("0 fact+forced, 1 fact, 2 forced",0,2,0)},
            [](const std::vector<int64_t>& v,const Context&){return v.empty()?std::string():"titan scene "+std::to_string(v[0]);}),
        cmd("bosses.arenaloadwhalescene","Whale arena: load its registered scene (lab; a world that has it)",cargo,"arenaload",{num("0 fact+forced, 1 fact, 2 forced",0,2,0)},
            [](const std::vector<int64_t>& v,const Context&){return v.empty()?std::string():"whale scene "+std::to_string(v[0]);}),
        cmd("bosses.arenaloaded","Arena load: progress, then the keeps (lab)",cargo,"arenaloaded"),
        cmd("bosses.arenaunload","Arena load: give it back (lab)",cargo,"arenaunload"),
        cmd("bosses.arenaloadtitanpool","Titan arena: load with a pool of 2 titans (a second titan; lab, untested)",cargo,"arenaload",{},words("titan template pool 2")),
        cmd("bosses.arenaunloadtitan","Titan arena: give it back (lab)",cargo,"arenaunload",{},words("titan")),
        cmd("bosses.arenaunloadwhale","Whale arena: give it back (lab)",cargo,"arenaunload",{},words("whale")),
        cmd("bosses.multiboss","Several bosses: fight records, units, what the mod holds (read only; lab)",cargo,"multiboss"),
        cmd("bosses.room","Private room: go in",cargo,"privateroom",{},words("1")),
        cmd("bosses.roomleave","Private room: leave",cargo,"privateroom",{},words("0")),
        cmd("bosses.replaycode","Boss Battle replay: menu code (private room)",cargo,"replaycode",{num("code",31,43,31),num("flag call first",0,1,1)},
            [](const std::vector<int64_t>& v,const Context&){return v.size()<2?std::string():std::to_string(v[0]+(v[1]?256:0));}),
        cmd("bosses.mission","Boss replay: old mission probe (0 watches)",cargo,"replay",{num("mission",0,9999,0)}),
        cmd("bosses.replay","Boss Battle replay (in the private room only; elsewhere refused)",debug,"bosses.replay",{num("code (31 octopus .. 36 Cliff)",31,42,31)}),
        cmd("bosses.replay_here","Boss Battle replay here: private room, then 4 Examine Figures",debug,"bosses.replay_here",{num("code (31 octopus .. 36 Cliff)",31,42,31)}),
        cmd("bosses.replaylog","Boss replay: hooks log on",cargo,"replaylog",{},words("1")),
        cmd("bosses.replaylogoff","Boss replay: hooks log off",cargo,"replaylog",{},words("0")),
        cmd("bosses.life","Boss life survey on",cargo,"bosslife",{},words("1")),
        cmd("bosses.lifeoff","Boss life survey off",cargo,"bosslife",{},words("0")),
        later("bosses.start","Start a chosen BT boss from anywhere","entering the private room from anywhere is not verified: enter it at a terminal, then Boss Battle replay here"),
        later("bosses.human","Start a human boss fight (Higgs, Cliff)","human-boss readers are being researched"),
    }});
    c.push_back({"Structures",{
        cmd("structures.construct","Build structure type T 4 m ahead",cargo,"construct",{num("type",0,45,0),num("flag",0,1,0)},
            [](const std::vector<int64_t>& v,const Context&){return v.size()<2?std::string():std::to_string(v[0]+(v[1]?100:0));}),
        cmd("structures.request","Construction request (type + 1000 x variant)",cargo,"request",{num("code",0,99999,6031,1)}),
        cmd("structures.unbuild","Remove structures 4 m ahead (owner mask)",cargo,"unbuild",{num("mask",1,7,7)}),
        cmd("structures.upgrades","Log structures and their levels",cargo,"upgrade",{},words("0")),
        cmd("structures.upgrade","Take structure ID one level up",cargo,"upgrade",{num("id",1,999999,1)}),
        cmd("structures.supply","Log structures with an online id",cargo,"supply",{},words("0")),
        cmd("structures.repair","Repair structure ID with material M",cargo,"supply",{num("id",1,999999,1),num("material",0,5,0)},
            [](const std::vector<int64_t>& v,const Context&){return v.size()<2?std::string():std::to_string((v[0]>=100000?10000000:2000000)+v[0]*10+v[1]);}),
        cmd("structures.wear","Wear structure ID to half",cargo,"supply",{num("id",1,999999,1)},packed(3000000)),
        cmd("structures.pavers","Log the auto-pavers",cargo,"paver",{},words("0")),
        cmd("structures.paver","Finish auto-paver ID",cargo,"paver",{num("id",1,999999,1)},packed(1000000)),
        cmd("structures.ziplines","Log the zipline links","puppet.zipline","links"),
        later("structures.any","Place any structure kind from a list","the construct test takes the game's type numbers; no names yet"),
    }});
    c.push_back({"World, time and weather",{
        cmd("world.rain","Timefall around me for N seconds",cargo,"rain",{num("seconds",10,600,60,10)}),
        cmd("world.read","Log the time and the weather here","puppet.environment","read"),
        cmd("world.save","Story: ask the game for a checkpoint","puppet.story","save",{},words("1")),
        cmd("world.state","Story: log the save state","puppet.story","state",{},words("0")),
        cmd("world.watch","Story: log the save state for N seconds","puppet.story","watch",{num("seconds",5,600,30,5)}),
        cmd("world.load","Story: load save type/slot (100: manualsave0)","puppet.story","load",{num("type x 100 + slot",0,9999,100)}),
        later("world.time","Set the time of day","the setter is known (environment.h) but has no command of its own yet"),
        later("world.weather","Set the weather (clear, rain, snow)","only a timed rain is known (`rain`)"),
        later("world.cycle","Stop or start the day and night cycle","the cycle's switch is known, never called"),
    }});
    {Category k{"Group features",{}};
     k.actions.push_back(press("group.ping","Ping where I stand (B)",0x42));
     k.actions.push_back(press("group.like","Like the nearest player (L)",0x4c));
     k.actions.push_back(press("group.handover","Hand over, carry or load (H)",f.handoverKey?f.handoverKey:0x48));
     k.actions.push_back(press("group.rescue","Give blood, pull free (N)",0x4e));
     k.actions.push_back(press("group.quickchat","Quick chat wheel (hold X)",0x58,2000));
     k.actions.push_back(cmd("group.chat","Open text chat (Y)","puppet.chat","open"));
     k.actions.push_back(press("group.roster","Player list (hold O)",0x4f,3000));
     k.actions.push_back(press("group.route","Route challenge: start or stop (K)",f.routeKey?f.routeKey:0x4b));
     if(f.passengerKey)k.actions.push_back(press("group.passenger","Ride along (J)",f.passengerKey));
     for(unsigned g=1;g<=5;++g)k.actions.push_back(press("group.gesture"+std::to_string(g),"Gesture "+std::to_string(g)+" (NumPad "+std::to_string(g)+")",0x60+g));
     k.actions.push_back(cmd("group.ring","Map: a ring of test icons around me","puppet.map","ring",{num("metres",5,500,12,5),num("icons",1,16,8)}));
     k.actions.push_back(cmd("group.clear","Map: test icons off","puppet.map","clear"));
     k.actions.push_back(cmd("group.markeron","Partner map marker and pings: on","puppet.marker","on"));
     k.actions.push_back(cmd("group.markeroff","Partner map marker and pings: off","puppet.marker","off"));
     k.actions.push_back(cmd("group.markerping","Ping the partner","puppet.marker","ping"));
     k.actions.push_back(toggle("group.stamina","Test mode: unlimited stamina",f.stamina));
     k.actions.push_back(toggle("group.blood","Test mode: unlimited blood",f.blood));
     k.actions.push_back(toggle("group.battery","Test mode: unlimited battery (not vehicles)",f.battery));
     k.actions.push_back(later("group.switch","Switch a group feature on or off","the group_* settings are read once at start; change the config and restart"));
     c.push_back(std::move(k));}
    c.push_back({"Porter",{
        cmd("porter.heal","Heal blood once (verified gauge route)",debug,"porter.heal"),
        cmd("porter.health","Set blood (positive, at most maximum)",debug,"porter.health",{num("blood",1,10000,500,50)}),
        cmd("porter.stamina","Refill stamina once",debug,"porter.stamina"),
        cmd("porter.battery","Refill porter battery once",debug,"porter.battery"),
        cmd("porter.material","Material crate: crystals/metals/ceramics/chemicals/alloys/resins",debug,"porter.material",{num("material (0..5)",0,5,0)}),
    }});
    c.push_back({"Server",{
        press("server.page","Server page: who is on, the rules (P)",0x50),
        cmd("server.notice","A test line in the info log",ride,"notice"),
        later("server.say","Send a chat line","typing is chat's (Y): the menu has no text field"),
        later("server.admin","Kick, mute or set a rule","server administration is the server's (openstrand-server), not the game's"),
    }});
    if(f.strandbox)c.push_back({"Strandbox (job editor)",{
        cmd("strandbox.new","New job here (opens Strandbox)","puppet.job","edit",{},words("new")),
        cmd("strandbox.open","Open the last draft","puppet.job","edit",{},words("open last")),
        cmd("strandbox.paste","Open a DSJ1 string from the clipboard","puppet.job","edit",{},words("open paste")),
    }});
    if(f.jobBoard)c.push_back({"Job board",{
        cmd("jobs.board","Open the job board (community and story jobs)","puppet.job","page",{},words("open")),
        cmd("jobs.list","Ask the server for its jobs again","puppet.job","list"),
        cmd("jobs.go","Start the loaded job (the countdown)","puppet.job","go"),
        cmd("jobs.abandon","Abandon the job under way","puppet.job","abandon"),
    }});
    {Category k{"Diagnostics",{}};
     k.actions.push_back(press("diag.help","Co-op keys page (hold F1)",0x70,5000));
     k.actions.push_back(press("diag.bug","Mark a bug in the log (F2)",0x71));
     k.actions.push_back(cmd("diag.ui","Log the screen state now","puppet.ui","state"));
     k.actions.push_back(cmd("diag.uion","Log every screen change: on","puppet.ui","on"));
     k.actions.push_back(cmd("diag.uioff","Log every screen change: off","puppet.ui","off"));
#ifndef MUTANT_HANDIN_MENU
     k.actions.push_back(cmd("diag.handin","Hand-in: state (lab)","puppet.handin","state"));
     k.actions.push_back(cmd("diag.handinon","Hand-in: trace on (lab, always passes)","puppet.handin","trace on"));
     k.actions.push_back(cmd("diag.handinoff","Hand-in: trace off (lab)","puppet.handin","trace off"));
     k.actions.push_back(cmd("diag.handinblock","Hand-in: Back for next N complete confirms (lab)","puppet.handin","block",{num("confirms",0,1000,1)}));
#endif
     k.actions.push_back(cmd("diag.reptrace","Body render trace on",cargo,"reptrace",{},words("1")));
     k.actions.push_back(cmd("diag.reptraceoff","Body render trace off",cargo,"reptrace",{},words("0")));
     k.actions.push_back(cmd("diag.perfrate","Bodies: update rate (0..6, 9 policy)",cargo,"perfrate",{num("rate",0,9,9)}));
     k.actions.push_back(cmd("diag.perfhide","Bodies: hide beyond N metres",cargo,"perfhide",{num("metres",0,2000,0,10)}));
     k.actions.push_back(cmd("diag.perffar","Bodies: far beyond N metres",cargo,"perffar",{num("metres",0,2000,0,10)}));
     k.actions.push_back(cmd("diag.hudicons","Log the game's HUD icon items","puppet.map","hudicons"));
     k.actions.push_back(cmd("diag.hudnames","Names over the N nearest far players","puppet.map","hudnames",{num("players",0,8,0)}));
     if(f.storyKey)k.actions.push_back(press("diag.story","Story catch-up key",f.storyKey));
     c.push_back(std::move(k));}
    return c;
}
Panel::Panel(std::vector<Category> categories,Hooks hooks,Hud hud,std::function<void(const std::string&)> log)
    :cats_(std::move(categories)),hooks_(std::move(hooks)),hud_(std::move(hud)),out_(std::move(log)){}
const Action* Panel::selected() const {
    if(cat_>=cats_.size()||level_==0||act_>=cats_[cat_].actions.size())return nullptr;
    return &cats_[cat_].actions[act_];
}
void Panel::add(const std::string& line){
    log_.push_back(line);while(log_.size()>LogKept)log_.pop_front();dirty_=true;
}
void Panel::note(const std::string& line){add(line);}
void Panel::open(uint64_t now){
    if(open_)return;
    open_=true;dirty_=true;shown_.clear();if(level_>1)level_=1;
    status_=hooks_.status?hooks_.status():std::string();drawnAt_=now;
    out_("DEBUGMENU panel opened\n");
}
void Panel::close(){
    if(!open_)return;
    open_=false;shown_.clear();if(hud_.hide)hud_.hide();
    out_("DEBUGMENU panel closed\n");
}
void Panel::key(Nav k,uint64_t now){
    if(!open_||cats_.empty())return;
    dirty_=true;
    auto& actions=cats_[cat_].actions;
    auto wrap=[](size_t& at,size_t n,long d){if(!n)return;at=size_t((long(at)+d%long(n)+long(n))%long(n));};
    if(level_==0){
        if(k==Nav::Up)wrap(cat_,cats_.size(),-1);
        else if(k==Nav::Down)wrap(cat_,cats_.size(),1);
        else if(k==Nav::Right||k==Nav::Enter){level_=1;act_=0;}
        else if(k==Nav::Back||k==Nav::Left)close();
        return;
    }
    if(level_==1){
        if(k==Nav::Up)wrap(act_,actions.size(),-1);
        else if(k==Nav::Down)wrap(act_,actions.size(),1);
        else if(k==Nav::PageUp)act_=act_>=PageRows?act_-PageRows:0;
        else if(k==Nav::PageDown)act_=actions.empty()?0:std::min(actions.size()-1,act_+PageRows);
        else if(k==Nav::Back||k==Nav::Left)level_=0;
        else if(k==Nav::Enter||k==Nav::Right){
            if(act_>=actions.size())return;
            auto& a=actions[act_];
            if(!a.params.empty()&&a.notYet.empty()&&k==Nav::Enter){
                const Context c=hooks_.context?hooks_.context():Context{};
                for(auto& p:a.params)if(p.here>=0&&p.here<3&&c.hereKnown)p.value=std::clamp<int64_t>(std::llround(c.here[size_t(p.here)]),p.min,p.max);
                level_=2;par_=0;}
            else if(k==Nav::Enter)execute(a,now);
        }
        return;
    }
    if(act_>=actions.size()){level_=1;return;}
    auto& a=actions[act_];
    if(par_>=a.params.size())par_=0;
    if(a.params.empty()){level_=1;return;}
    auto& p=a.params[par_];
    if(k==Nav::Up)wrap(par_,a.params.size(),-1);
    else if(k==Nav::Down)wrap(par_,a.params.size(),1);
    else if(k==Nav::Left||k==Nav::Right||k==Nav::PageUp||k==Nav::PageDown){
        const int64_t step=(k==Nav::PageUp||k==Nav::PageDown?10:1)*p.step,sign=(k==Nav::Left||k==Nav::PageUp)?-1:1;
        p.value=std::clamp<int64_t>(p.value+sign*step,p.min,p.max);}
    else if(k==Nav::Back)level_=1;
    else if(k==Nav::Enter){execute(a,now);if(open_)level_=1;}
}
std::string Panel::execute(Action& a,uint64_t now){
    std::string line;bool ok=false;
#ifndef MUTANT_DEBUGMENU_NOT_YET_RUNS
    if(!a.notYet.empty())line="refused "+a.id+": not yet ("+a.notYet+")";
    else
#endif
    if(a.kind==Kind::Toggle){
        if(!a.on)line="refused "+a.id+": nothing to switch";
        else{*a.on=!*a.on;ok=true;line=a.name+": "+(*a.on?"ON":"OFF");}
    }else if(a.kind==Kind::Press){
        if(!hooks_.press||!a.vk)line="refused "+a.id+": no key";
        else{close();hooks_.press(a.vk,a.holdMs);ok=true;std::ostringstream o;o<<"pressed key 0x"<<std::hex<<a.vk<<std::dec<<" ("<<a.name<<")";line=o.str();}
    }else{
        const std::string why=hooks_.ready?hooks_.ready(a.file):std::string("no command path");
        std::vector<int64_t> values;for(auto& p:a.params)values.push_back(std::clamp(p.value,p.min,p.max));
        std::string w=a.verb;
        if(a.args){auto rest=a.args(values,hooks_.context?hooks_.context():Context{});
            if(rest.empty())w.clear();else w+=" "+rest;}
        else if(!values.empty())w+=" "+joined(values);
        const std::string text=w.empty()?std::string():commands::line(w,hooks_.stamp);
#ifndef MUTANT_DEBUGMENU_OFF_RUNS
        if(!why.empty())line="refused "+a.id+": off here ("+why+")";
        else
#endif
        if(text.empty())line="refused "+a.id+": these values make no command (or your place is not known)";
        else if(!hooks_.post||!hooks_.post(a.file,text))line="refused "+a.id+": the command queue is full";
        else{ok=true;line="-> "+a.file+" "+w;}
    }
    if(ok){++runs_;lastRun_=now;}else ++refused_;
    add(line);out_("DEBUGMENU "+line+"\n");
    return line;
}
std::string Panel::run(const std::string& id,const std::vector<int64_t>& values,uint64_t now){
    for(size_t ci=0;ci<cats_.size();++ci)for(size_t ai=0;ai<cats_[ci].actions.size();++ai){
        auto& a=cats_[ci].actions[ai];if(a.id!=id)continue;
        cat_=ci;act_=ai;if(level_==0)level_=1;dirty_=true;
        const Context c=hooks_.context?hooks_.context():Context{};
        for(size_t i=0;i<a.params.size();++i){auto& p=a.params[i];
            if(i<values.size())p.value=std::clamp(values[i],p.min,p.max);
            else if(p.here>=0&&p.here<3&&c.hereKnown)p.value=std::clamp<int64_t>(std::llround(c.here[size_t(p.here)]),p.min,p.max);}
        return execute(a,now);}
    ++refused_;std::string line="refused "+id+": no such action";add(line);out_("DEBUGMENU "+line+"\n");return line;
}
void Panel::heard(const std::string& line,uint64_t now){
    if(!lastRun_||now>=lastRun_+EchoMs||line.compare(0,9,"DEBUGMENU")==0)return;
    std::string t=line;while(!t.empty()&&(t.back()=='\n'||t.back()=='\r'))t.pop_back();
    if(t.size()>90)t=t.substr(0,87)+"...";
    if(!t.empty())add("  "+t);
}
std::u16string Panel::title() const {
    std::u16string t=u"Debug menu";
    if(level_>0&&cat_<cats_.size())t+=u": "+wide(cats_[cat_].name);
    return t;
}
std::u16string Panel::body() const {
    std::string b;
    auto offHere=[&](const Action& a)->std::string{return a.kind==Kind::Command&&a.notYet.empty()&&hooks_.ready?hooks_.ready(a.file):std::string();};
    if(level_==0){
        for(size_t i=0;i<cats_.size();++i){b+=i==cat_?"> ":"   ";b+=cats_[i].name+" ("+std::to_string(cats_[i].actions.size())+")\n";}
        b+="Enter: open   Esc: close\n";
    }else if(cat_<cats_.size()){
        auto& actions=cats_[cat_].actions;
        const size_t first=act_>=PageRows?act_-act_%PageRows:0;
        for(size_t i=first;i<actions.size()&&i<first+PageRows;++i){
            auto& a=actions[i];b+=i==act_?"> ":"   ";b+=a.name;
            if(!a.notYet.empty())b+="  (not yet)";
            else if(a.kind==Kind::Toggle&&a.on)b+=*a.on?": ON":": OFF";
            else if(!offHere(a).empty())b+="  (off here)";
            b+="\n";
            if(i==act_&&level_==2)for(size_t k=0;k<a.params.size();++k){auto& p=a.params[k];
                b+=k==par_?"      > ":"        ";b+=p.name+": < "+std::to_string(p.value)+" >\n";}
        }
        b+="("+std::to_string(act_+1)+"/"+std::to_string(actions.size())+")  ";
        if(act_<actions.size()){auto& a=actions[act_];
            if(!a.notYet.empty())b+="Not yet: "+a.notYet;
            else if(auto why=offHere(a);!why.empty())b+="Off here: "+why;
            else if(level_==2)b+="Left/Right change, Enter runs, Esc back";
            else if(a.kind==Kind::Command)b+="Runs "+a.file+" "+a.verb+(a.params.empty()?"":" ...");
            else if(a.kind==Kind::Press)b+="Closes the menu and presses the key";
            else b+="Enter switches it";}
        b+="\n";
    }
    if(!status_.empty())b+=status_+"\n";
    const size_t n=std::min(LogRows,log_.size());
    for(size_t i=log_.size()-n;i<log_.size();++i)b+=log_[i]+"\n";
    while(!b.empty()&&b.back()=='\n')b.pop_back();
    return wide(b);
}
void Panel::draw(uint64_t now){
    if(!hud_.show)return;
    auto t=body();
    if(t==shown_){dirty_=false;return;}
    // As chat does: hidden at once first, or the game fades the old caption out before the new one comes.
    if(!shown_.empty()&&hud_.hide)hud_.hide();
    if(hud_.show(title(),t)){shown_=t;dirty_=false;drawnAt_=now;++draws_;}
}
void Panel::tick(bool allowed,uint64_t now){
    if(!open_)return;
#ifndef MUTANT_DEBUGMENU_EVENT_OPEN
    if(!allowed){close();add("closed: a game event or menu");return;}
#endif
    if(hooks_.status&&now>=drawnAt_+StatusMs){auto s=hooks_.status();if(s!=status_){status_=s;dirty_=true;}}
    if(dirty_)draw(now);
}
Scripted parseScripted(const std::string& text,const std::string& stamp){
    std::istringstream in(text);std::vector<std::string> w;for(std::string one;in>>one;)w.push_back(one);
    Scripted s;
    if(w.size()<2||stamp.empty()||w.back()!=stamp)return s;
    w.pop_back();
    if(w.size()==1&&w[0]=="open")s.kind=Scripted::Kind::Open;
    else if(w.size()==1&&w[0]=="close")s.kind=Scripted::Kind::Close;
    else if(w.size()==2&&w[0]=="key"){
        static const std::pair<const char*,Nav> names[]={{"up",Nav::Up},{"down",Nav::Down},{"left",Nav::Left},{"right",Nav::Right},
            {"enter",Nav::Enter},{"back",Nav::Back},{"esc",Nav::Back},{"pgup",Nav::PageUp},{"pgdn",Nav::PageDown}};
        for(auto& n:names)if(w[1]==n.first){s.kind=Scripted::Kind::Key;s.key=n.second;}
    }else if(w.size()>=2&&w.size()<=8&&w[0]=="run"){
        for(char c:w[1])if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='.'||c=='_'))return s;
        s.id=w[1];
        for(size_t i=2;i<w.size();++i){auto& v=w[i];size_t at=v[0]=='-'?1:0;
            if(v.size()<=at||v.size()>12||v.find_first_not_of("0123456789",at)!=std::string::npos)return Scripted{};
            s.values.push_back(std::stoll(v));}
        s.kind=Scripted::Kind::Run;
    }
    return s;
}
std::u16string wide(const std::string& s){
    std::u16string out;
    for(size_t i=0;i<s.size();){
        unsigned char c=static_cast<unsigned char>(s[i]);uint32_t cp=0;size_t n=0;
        if(c<0x80){cp=c;n=1;}
        else if((c&0xe0)==0xc0&&i+1<s.size()){cp=((c&0x1fu)<<6)|(static_cast<unsigned char>(s[i+1])&0x3fu);n=2;}
        else if((c&0xf0)==0xe0&&i+2<s.size()){cp=((c&0x0fu)<<12)|((static_cast<unsigned char>(s[i+1])&0x3fu)<<6)|(static_cast<unsigned char>(s[i+2])&0x3fu);n=3;}
        else{++i;continue;}
        i+=n;
        if((cp<0x20&&cp!='\n')||cp==0x7f||(cp>=0xd800&&cp<0xe000))continue;
        out+=char16_t(cp);
    }
    return out;
}
uint16_t nativePad(){
#ifdef _WIN32
    HWND front=GetForegroundWindow();DWORD pid=0;if(!front)return 0;
    GetWindowThreadProcessId(front,&pid);if(pid!=GetCurrentProcessId())return 0;
    // Through the xinput1_4.dll the game already loaded (never LoadLibrary), as the quick-chat wheel reads the stick.
    HMODULE x=GetModuleHandleW(L"xinput1_4.dll");if(!x)return 0;
    struct Pad {uint16_t buttons;uint8_t lt,rt;int16_t lx,ly,rx,ry;};struct State {uint32_t packet;Pad pad;};
    using Fn=DWORD(WINAPI*)(DWORD,State*);
    auto fn=reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(x,"XInputGetState")));if(!fn)return 0;
    State st{};if(fn(0,&st)!=0)return 0;
    return st.pad.buttons;
#else
    return 0;
#endif
}
}
