#pragma once
// Trap options (docs/design/boss-trap-options.md): every option a placement may carry beyond its asset (a spawn kind
// today, assets.h), count, place, behaviour and spread, as data. Options of the "enemy" family (movement, targeting,
// awareness, difficulty, kind options) apply to bosses and enemies only; the others (formation, facing, ground,
// lifetime, respawn, games, style, preload) to any asset, structures and props later included. Header-only and pure: the job format (jobs.cpp, format 3 `options`, shared with the
// server and the launcher), the spawn registry's lab line (spawnreg.cpp `key=value`), Strandbox (`spawnopt`) and the
// registry's place() read the same table, so an option means the same everywhere.
//
// An Options holds only the options that differ from their defaults, in the table's order (the canonical form writes
// them so). Every option parses and is stored; one whose effect is not built for the kind is refused when the trap would
// spawn, with "not built yet: NAME=VALUE" (unbuilt below), never ignored.
#include "assets.h"
#include "spawnkinds.h"
#include "../world/json.h"
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>
namespace mod::trapopts {
enum class Type : uint8_t { Enum, Int, Bool, Id, Name };   // Name: printable UTF-8, 1..24 bytes, no edge spaces
struct Def {
    const char* name;       // "formation", or "group.member" (written as {"group": {"member": ...}} in a job)
    Type type;
    const char* values;     // Enum: "a|b|c"
    int lo,hi;              // Int: the range
    const char* def;        // the default value's text; nullptr: none (absent unless set)
    const char* kinds;      // "" any kind, else the kinds that take it ("titan,whale")
    const char* what;       // one line for Strandbox
    const char* family;     // "" any asset (placement, lifetime, games, style), "enemy" bosses and enemies only (assets.h)
};
constexpr const char* Walking="mule,demens,mule_friendly,soldier,soldier_ww2,soldier_vn,soldier_afg";
constexpr const char* Fixed="gun_ww1,gun_demens,gun_rubber,launcher,launcher_b,launcher_ww2,launcher_vn,tank,plane_ww1,plane_ww2,plane_vn";
inline const Def* table(size_t& n){
    static const Def d[]={
        {"formation",Type::Enum,"ring|line|grid|scatter",0,0,"ring","","how the members stand around the point",""},
        {"yaw",Type::Int,"",0,359,nullptr,"","facing, degrees",""},
        {"ground",Type::Enum,"snap|keep",0,0,"snap","","snap: on the ground under the point; keep: the given height",""},
        {"near",Type::Int,"",0,300,nullptr,"","comes this far ahead of whoever set it off, wherever that is (m; 0: around him)","enemy"},
        {"move.mode",Type::Enum,"route|follow",0,0,nullptr,"","walk a drawn route, or follow the porter","enemy"},
        {"move.radius",Type::Int,"",1,500,nullptr,"","hold: how far a member may stray from its home (m)","enemy"},
        {"move.route",Type::Id,"",0,0,nullptr,"","the patrol route (a job path's id)","enemy"},
        {"move.engage",Type::Int,"",1,1000,nullptr,"","turns on the porter inside this distance (m)","enemy"},
        {"target",Type::Enum,"porter|point|none",0,0,"porter","","whom it hunts","enemy"},
        {"aware",Type::Enum,"calm|normal|alert",0,0,"normal","","how alert it starts","enemy"},
        {"detect",Type::Int,"",25,400,"100","","detection distance (% of the kind's)","enemy"},
        {"life",Type::Int,"",10,1000,"100","","life (% of the kind's)","enemy"},
        {"crowd",Type::Int,"",0,400,"0","","so many % more of it for each player after the first: a group its number, a boss its life","enemy"},
        {"damage",Type::Int,"",10,1000,"100","","damage to the porter (% of the kind's)","enemy"},
        {"mercy",Type::Bool,"",0,0,"false","","a catch never kills","enemy"},
        {"lead",Type::Enum,"no|ride|boss",0,0,"no","titan,whale,octopus,quad","who leads it: its own mind, whoever climbs on its back (ride), or the player who is it (boss)","enemy"},
        {"weather",Type::Enum,"on|off",0,0,"on","","off: a catcher fight's own rain and fog kept off","enemy"},
        {"tar.encounter",Type::Int,"",10,2000,nullptr,"","the fight's tar radius (m)","enemy"},
        {"tar.annihilation",Type::Int,"",10,2000,nullptr,"","the fight's annihilation radius (m)","enemy"},
        {"tar.structures",Type::Enum,"sink|spare",0,0,"spare","titan,whale,octopus,quad,ghost","structures in the fight's tar: sink (the game's way) or spare (they stay up; tarstructs.h)","enemy"},
        {"weapon",Type::Int,"",1,255,nullptr,Walking,"the weapon id every member carries","enemy"},
        {"speed",Type::Int,"",25,400,"100",Walking,"walking speed (% of the kind's)","enemy"},
        {"steal",Type::Bool,"",0,0,"true","mule","cargo theft (false: they fight as Demens do, no theft)","enemy"},
        {"beaten",Type::Enum,"down|dead",0,0,"down",Walking,"when a member counts beaten: down (knocked out, fainted, asleep) or dead only","enemy"},
        {"kind.parts",Type::Int,"",10,1000,nullptr,"titan","the titan's body parts' life (%)","enemy"},
        {"kind.rooted",Type::Bool,"",0,0,nullptr,"titan","the titan does not walk","enemy"},
        {"kind.dive",Type::Bool,"",0,0,nullptr,"whale","the whale dives","enemy"},
        {"kind.fly",Type::Bool,"",0,0,nullptr,"whale","the whale flies","enemy"},
        {"kind.reinforce",Type::Bool,"",0,0,nullptr,"quad","the quad calls more catchers","enemy"},
        {"kind.phase",Type::Int,"",0,1,nullptr,"higgs","Higgs's phase","enemy"},
        {"kind.ring",Type::Int,"",2,100,nullptr,"higgs","Higgs's battle ring radius (m)","enemy"},
        {"kind.radius",Type::Int,"",10,200,nullptr,"hands","the hands' radius (m)","enemy"},
        {"wait",Type::Int,"",1,600,nullptr,"","comes so many seconds after it is called",""},
        {"until.after",Type::Enum,"stage|run",0,0,"stage","","given back when the stage ends, or the run",""},
        {"until.seconds",Type::Int,"",1,43200,nullptr,"","given back after this many seconds",""},
        {"until.far",Type::Int,"",10,5000,nullptr,"","given back once every porter is this far (m)",""},
        {"respawn.seconds",Type::Int,"",1,3600,nullptr,"","comes back this long after it is gone (s)",""},
        {"respawn.times",Type::Int,"",1,1000,nullptr,"","at most so many times (1 when only respawn.seconds is given)",""},
        {"wave.count",Type::Int,"",2,100,nullptr,"","so many waves of the group, one after the other",""},
        {"wave.every",Type::Int,"",1,3600,nullptr,"","seconds between waves (30 when only wave.count is given)",""},
        {"games",Type::Enum,"all|trigger|player|host|nearest|rival",0,0,nullptr,"","which players' games make it (all: every member near; trigger: the one who set it off; player: the one named; host: the convoy's starter; rival: in a race or a match, every other runner's and not his who set it off)",""},
        {"player",Type::Name,"",0,0,nullptr,"","games=player: the player's name",""},
        {"owner",Type::Enum,"trigger|host",0,0,"trigger","","games=all: whose game says where the members are (the others' copies follow: trapsteer.h)",""},
        {"sync",Type::Enum,"owner|authority",0,0,nullptr,"","games=all: owner: the owner's game says every member's place; authority: the game of the Sam a member engages owns it, the other copies are puppets (authority.h); absent: authority for the walking kinds, else owner",""},
        {"range",Type::Int,"",10,5000,"300","","games=all: a member's game makes it within this distance (m)",""},
        {"style",Type::Enum,"instant|native",0,0,nullptr,"","appears at once, or the game's own way",""},
        {"preload",Type::Enum,"job|trigger|off",0,0,nullptr,"","when its files load",""},
    };
    n=sizeof d/sizeof d[0];return d;
}
inline size_t count(){size_t n=0;table(n);return n;}
inline const Def* at(size_t i){size_t n=0;const Def* d=table(n);return i<n?&d[i]:nullptr;}
inline size_t indexOf(const std::string& name){size_t n=0;const Def* d=table(n);for(size_t i=0;i<n;++i)if(name==d[i].name)return i;return n;}
inline const Def* find(const std::string& name){return at(indexOf(name));}
// A group ("move", "tar", "kind", "until", "respawn"): some option is named "group.member".
inline bool group(const std::string& g){size_t n=0;const Def* d=table(n);for(size_t i=0;i<n;++i)if(std::string(d[i].name).rfind(g+".",0)==0)return true;return false;}
inline std::vector<std::string> values(const Def& d){
    std::vector<std::string> v;std::string s=d.values;size_t from=0;
    while(from<=s.size()&&!s.empty()){const size_t bar=s.find('|',from);v.push_back(s.substr(from,bar==std::string::npos?std::string::npos:bar-from));if(bar==std::string::npos)break;from=bar+1;}
    return v;
}
inline bool listed(const char* list,const std::string& name){
    std::string s=list;size_t from=0;
    while(from<=s.size()){const size_t c=s.find(',',from);if(s.substr(from,c==std::string::npos?std::string::npos:c-from)==name)return true;if(c==std::string::npos)break;from=c+1;}
    return false;
}
// Whether an asset (a spawn kind today; a structure or prop later, assets.h) takes the option: its family, then its list.
inline bool takes(const Def& d,const std::string& asset){
#ifndef MUTANT_TRAPOPT_FAMILY_ANY
    if(*d.family&&(!assets::known(asset)||std::string(assets::familyName(assets::familyOf(asset)))!=d.family))return false;
#endif
    return !*d.kinds||listed(d.kinds,asset);}
inline bool idText(const std::string& s){
    if(s.empty()||s.size()>16)return false;
    for(char c:s)if(!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'||c=='-'))return false;
    return true;
}
// The value's canonical text for the option (Int plain, Bool true/false, Enum one of its values, Id an id): "" with
// `norm` set, else why not.
inline std::string normal(const Def& d,const std::string& v,std::string& norm){
    const std::string name=d.name;
    switch(d.type){
    case Type::Enum:{for(auto& x:values(d))if(x==v){norm=v;return {};}
        std::string l;for(auto& x:values(d))l+=(l.empty()?"":", ")+x;return name+" must be one of "+l;}
    case Type::Int:{
        if(v.empty()||v.size()>7||v.find_first_not_of("-0123456789")!=std::string::npos||v.find('-',1)!=std::string::npos)return name+" must be a whole number";
        const long x=std::strtol(v.c_str(),nullptr,10);
        if(x<d.lo||x>d.hi)return name+" must be "+std::to_string(d.lo)+" to "+std::to_string(d.hi);
        norm=std::to_string(x);return {};}
    case Type::Bool:
        if(v=="true"||v=="1"){norm="true";return {};}
        if(v=="false"||v=="0"){norm="false";return {};}
        return name+" must be true or false";
    case Type::Id:
        if(!idText(v))return name+" must be an id: 1 to 16 of a-z, 0-9, _ and -";
        norm=v;return {};
    case Type::Name:{
        bool ok=!v.empty()&&v.size()<=24&&v.front()!=' '&&v.back()!=' ';
        // Validate UTF-8, excluding control characters, overlong sequences and surrogate halves.
        for(size_t i=0;ok&&i<v.size();){
            const unsigned char c=static_cast<unsigned char>(v[i++]);uint32_t cp=c;unsigned more=0;
            if(c>=0xc2&&c<=0xdf){cp=c&0x1f;more=1;}
            else if(c>=0xe0&&c<=0xef){cp=c&0x0f;more=2;}
            else if(c>=0xf0&&c<=0xf4){cp=c&7;more=3;}
            else if(c>=0x80){ok=false;break;}
            if(i+more>v.size()){ok=false;break;}
            for(unsigned n=0;n<more;++n){const unsigned char t=static_cast<unsigned char>(v[i++]);if((t&0xc0)!=0x80)ok=false;cp=(cp<<6)|(t&0x3f);}
            if(cp<0x20||(cp>=0x7f&&cp<=0x9f)||(more==1&&cp<0x80)||(more==2&&cp<0x800)||
               (more==3&&cp<0x10000)||(cp>=0xd800&&cp<=0xdfff)||cp>0x10ffff)ok=false;
        }
        if(!ok)return name+" must be a player's name: 1 to 24 bytes of printable UTF-8, without leading or trailing spaces";
        norm=v;return {};}}
    return name+": unknown type";
}
struct Options {
    std::vector<std::pair<std::string,std::string>> set;   // name, value; only those not at their default, in table order
    bool empty() const {return set.empty();}
    std::string get(const std::string& name) const {for(auto& p:set)if(p.first==name)return p.second;const Def* d=find(name);return d&&d->def?d->def:"";}
    bool has(const std::string& name) const {for(auto& p:set)if(p.first==name)return true;return false;}
    int number(const std::string& name,int def) const {for(auto& p:set)if(p.first==name)return std::atoi(p.second.c_str());return def;}
    bool operator==(const Options& o) const {return set==o.set;}
    bool operator!=(const Options& o) const {return !(*this==o);}
};
// The sync option's effective value for an asset. An explicit `sync` wins; without one, a games=all walking kind
// (soldiers, MULEs, Demens) is `authority`, every other asset is `owner` (the old behaviour). The job format is
// unchanged: the default is not written into jobs, but an explicit `sync=owner` is kept so it still means owner.
inline std::string syncOf(const Options& o,const std::string& kind){
    if(o.has("sync"))return o.get("sync");
#ifndef MUTANT_TRAPOPT_SYNC_OWNER_DEFAULT
    if(o.get("games")=="all"&&listed(Walking,kind))return "authority";
#endif
    return "owner";
}
// Sets NAME to VALUE ("" with it set, else why): unknown names and bad values are refused; a default value takes the
// option out (the canonical form writes none).
inline std::string put(Options& o,const std::string& name,const std::string& value){
    const size_t i=indexOf(name);const Def* d=at(i);
    if(!d)return "unknown option \""+name+"\"";
    std::string norm;if(auto why=normal(*d,value,norm);!why.empty())return why;
    for(size_t k=0;k<o.set.size();++k)if(o.set[k].first==name){o.set.erase(o.set.begin()+long(k));break;}
    if(d->def&&norm==d->def)return {};
    size_t at=0;while(at<o.set.size()&&indexOf(o.set[at].first)<i)++at;
    o.set.insert(o.set.begin()+long(at),{name,norm});
    return {};
}
// The options against the kind and behaviour they are given with: "" when they fit, else why (an option of another
// kind, a hold radius without hold, a route without its mode). `paths`: the job's path ids when known (a route must
// name one); null: not checked (the lab line, the registry).
inline std::string check(const Options& o,const std::string& kind,spawnkinds::Behaviour b,const std::vector<std::string>* paths=nullptr){
    for(auto& [name,value]:o.set){const Def* d=find(name);if(!d)return "unknown option \""+name+"\"";
        if(!takes(*d,kind))return name+" is not an option of "+kind+" (only "+(*d->kinds?d->kinds:d->family)+")";}
    if(o.has("move.radius")&&b!=spawnkinds::Behaviour::Hold)return "move.radius is for hold";
    if(o.has("move.route")!=(o.get("move.mode")=="route"))return "move.mode route and move.route go together";
    if(o.has("wave.every")&&!o.has("wave.count"))return "wave.every needs wave.count";
    if(o.has("player")!=(o.get("games")=="player"))return "games player and player (the name) go together";
    if(o.has("owner")&&o.get("games")!="all")return "owner is for games all";
    if(o.has("sync")&&o.get("games")!="all")return "sync is for games all";
    if(paths&&o.has("move.route")){bool found=false;for(auto& p:*paths)found|=p==o.get("move.route");
        if(!found)return "move.route: path "+o.get("move.route")+" does not exist";}
    return {};
}
// What of the options is not built for the kind in this build: "" when every one is, else "not built yet: NAME=VALUE"
// (for the first, with the kind when another kind has it). The built ones and their effect:
//   move.radius  hold radius: octopus, quad, ghost, whale (bossapi radius, the clamps) and the walking kinds (spawnreg leash)
//   move.mode    route (its points posted as route.points / route.mode, as for the walking kinds) and follow: the titan
//                (its own path, spawners.h path=route|follow)
//   ground=keep  the given height kept: the group's point, BTs and Cliff (their members' own ground cast left out)
//   weather=off  a catcher fight's own rain and fog kept off while the group lives (bossapi SceneFog); on/off per trap
//                through the fight's private parameter (whale, octopus, quad, ghost)
//   life         the boss's life: its private parameter's MaxLife, the titan's damage scale (bossapi TrapOptions)
//   tar.encounter  the catcher's abandon distance (its private parameter's ActiveAreaDistance)
//   tar.structures  spare (the default): structures near the trap's point stay up in its tar (tarstructs.h, the
//                structure tick's tar test answered 0 there); sink: the game's way (they sink, and rise when it ends)
//   aware=calm, move.engage (bosses)  its AI asleep (MsgSleepAIIndividual) until hurt or the porter within engage
//   lead         its AI asleep from the start and never woken: a player leads it (docs/design/wild.md, beast.h)
//   kind.dive=false, kind.fly=false  the whale kept surfaced (EnableAutoSinking 0, SetRising 1) / out of flight (SetFlyMode 0)
//   crowd        any enemy: the runner makes it of the count or the boss's life as the trigger goes off (jobs.h crowded)
//   near         any enemy: the job glue puts its place that far ahead of whoever set it off, as it is brought
//   yaw          guns, launchers, tanks and planes (humanat's facing); MULEs, Demens and soldiers: the way they stand when they are made
//   aware, move.mode (route, follow), move.route, move.engage: the walking kinds (soldiers, MULEs, Demens): their AI
//                put to sleep (calm, woken inside engage) or alerted for the porter (alert), their walk given forced
//                destinations along the route, after the porter, or round a small hold loop
//   until.*, respawn.*, wave.*   any asset: the registry's lifetime, respawn and waves; until.after=run the job glue's
// What stands between an option and its effect (research/enemy-options-research.md), said with its refusal; "" none named.
inline std::string unknownOf(const std::string& name){
    if(name=="damage")return " (unknown: whether DamageInfo+0x68 names the attacker for projectiles at the porter's intake 0x271c150; a hook there)";
    if(name=="kind.radius")return " (unknown: DSHunterAreaComponentResource+0x30's default, the tar puddle, and the chase radius +0x1d0)";
    if(name=="detect")return " (not researched: the walking kinds' perception range)";
    if(name=="target")return " (unknown: point needs the AI's ranged attacks held back from its home; another target: AlertForEntity on a stand-in body)";
    return {};
}
// The kinds whose members stand as `formation` says (formation.h): those placed one by one at a point of their own.
inline bool turns(const std::string& kind){return listed(Walking,kind)||listed(Fixed,kind);}   // `yaw` with any formation
inline bool forms(const std::string& kind){return listed(Walking,kind)||listed("gun_ww1,gun_demens,gun_rubber,launcher,launcher_b,launcher_ww2,launcher_vn,gazer,cliff,cliff_ww2,cliff_vn",kind);}
inline std::string unbuilt(const Options& o,const std::string& kind,spawnkinds::Behaviour b){
#ifdef MUTANT_TRAPOPT_UNBUILT_RUNS
    (void)o;(void)kind;(void)b;return {};   // the mutant: an option that is not built is ignored
#else
    for(auto& [name,value]:o.set){
        bool built=false;
        if(name=="move.radius")built=b==spawnkinds::Behaviour::Hold&&(listed("octopus,quad,ghost,whale",kind)||listed(Walking,kind));
#ifndef MUTANT_TRAPOPT_ROUTE_KIND
        else if((name=="move.mode"||name=="move.route")&&kind=="titan")built=true;
#endif
        else if(name=="ground")built=value=="keep"&&listed("gazer,jellyfish,btarea,cliff,cliff_ww2,cliff_vn",kind);
        else if(name=="weather")built=listed("titan,whale,octopus,quad,ghost",kind)&&(value=="off"||kind!="titan");   // on: a private parameter's
        else if(name=="tar.encounter")built=listed("whale,octopus,quad,ghost",kind);
        else if(name=="tar.structures")built=listed("titan,whale,octopus,quad,ghost",kind);   // sink: the game's own; spare (the default): tarstructs.h's hook
        else if(((name=="aware"&&value=="calm")||name=="move.engage")&&listed("titan,whale,octopus,quad,ghost",kind))built=true;
        else if(name=="lead")built=listed("titan,whale,octopus,quad",kind);   // the ghost ends its fight when somebody comes near
        else if(name=="kind.dive"||name=="kind.fly")built=kind=="whale"&&value=="false";
        else if(name=="aware"||name=="move.mode"||name=="move.route"||name=="move.engage")built=listed(Walking,kind);   // the walking kinds' AI (spawnreg.h patrols, mod.cpp)
        else if(name.rfind("until.",0)==0||name.rfind("respawn.",0)==0||name.rfind("wave.",0)==0||name=="wait")built=true;
        else if(name=="games")built=value!="nearest";   // the job glue's (jobrunner.h Glue: which games make it)
        else if(name=="player"||name=="range"||name=="owner"||name=="near"||name=="crowd")built=true;   // near: the glue's too (toRunner); crowd: the runner's
        else if(name=="sync")built=value=="owner"||listed(Walking,kind);   // authority: the walking kinds; syncOf resolves the absent default
        else if(name=="weapon"||name=="speed")built=listed(Walking,kind);
        else if(name=="steal")built=kind=="mule";   // muleat: the group's private unit resource takes MuleType 2
        else if(name=="beaten")built=listed(Walking,kind);   // spawnreg.h life::: the members' life state, read by the registry
        else if(name=="kind.reinforce")built=kind=="quad";   // bossapi ParamPatch: AppeaingCount 1, QuadAdditionalAppearingCount 0
        else if(name=="mercy")built=listed("titan,whale,octopus,quad,ghost",kind);   // the catcher's eat event to its holds-nobody branch (godmode.h)
        else if(name=="target")built=value=="none"&&listed(Walking,kind);   // none: asleep as aware=calm, never woken by distance   // speed: DSGroundMovementComponent's velocity multiplier +0x28c (research 2a)   // warriorat / muleat weapon=: the id registered and complete, else refused there
        else if(name=="kind.ring"||name=="kind.phase")built=kind=="higgs";   // higgsat: the ring's radius, phase 0 or 1
        else if(name=="life")built=listed("titan,whale,octopus,quad,ghost",kind)||kind=="higgs"||kind=="gazer"||listed(Walking,kind);   // bosses: bossapi TrapOptions; Higgs's phase lives, a gazer's lives, a MULE-class unit config copy
        else if(name=="formation")built=value=="ring"||forms(kind);
        else if(name=="yaw")built=(forms(kind)&&!o.get("formation").empty()&&o.get("formation")!="ring")||turns(kind);
        if(!built){const Def* d=find(name);
            const bool other=name=="move.radius"||name=="ground"||name=="weather"||name=="yaw";
            return "not built yet: "+name+"="+value+(other||(d&&*d->kinds)?" for "+kind:"")+unknownOf(name);}}
    return {};
#endif
}
// Command words keep a JSON-quoted string together (a whole word, or after '='); the spelling is kept until
// valueText decodes it. Unquoted single-word values retain their old meaning. Malformed quoting is refused.
inline bool splitWords(const std::string& line,std::vector<std::string>& out){
    out.clear();size_t i=0;
    while(i<line.size()){
        if(line[i]==' '||line[i]=='\t'||line[i]=='\r'||line[i]=='\n'){++i;continue;}
        const size_t start=i;
        while(i<line.size()&&line[i]!=' '&&line[i]!='\t'&&line[i]!='\r'&&line[i]!='\n'){
            if(line[i]=='"'&&(i==start||line[i-1]=='=')){
                const size_t quote=i++;bool closed=false;
                while(i<line.size()){
                    const char c=line[i++];
                    if(c=='\\'){if(i==line.size())return false;++i;}
                    else if(c=='"'){closed=true;break;}}
                if(!closed)return false;
                try{::json::parse(line.substr(quote,i-quote));}catch(const std::exception&){return false;}
                if(i<line.size()&&line[i]!=' '&&line[i]!='\t'&&line[i]!='\r'&&line[i]!='\n')return false;
                break;
            }
            ++i;
        }
        out.push_back(line.substr(start,i-start));
    }
    return true;
}
inline std::string valueText(const std::string& word,std::string& value){
    if(word.empty()||word.front()!='"'){value=word;return {};}
    try{value=::json::parse(word).string();return {};}catch(const std::exception&){return "invalid quoted option value";}
}
// The lab line's words: " name=value" each; quote names with the same JSON helper used by job text.
inline std::string words(const Options& o){
    std::string s;
    for(auto& [n,v]:o.set){
#ifdef MUTANT_TRAPOPT_NAME_WORDS
        s+=" "+n+"="+v;
#else
        const Def* d=find(n);s+=" "+n+"="+(d&&d->type==Type::Name?::json::Value(v).dump():v);
#endif
    }
    return s;
}
// One `name=value` word into the options: `was` false when the word has no '=' (not an option); else "" or why.
inline std::string word(Options& o,const std::string& w,bool& was){
    const size_t eq=w.find('=');was=eq!=std::string::npos&&eq>0;
    if(!was)return {};
    std::string value;if(auto why=valueText(w.substr(eq+1),value);!why.empty())return why;
    return put(o,w.substr(0,eq),value);
}
// The job's `options` object, canonical: only the set options, in the table's order, a group's members in one object;
// "" when none is set.
inline std::string json(const Options& o){
    if(o.empty())return {};
    std::string s="{",open;
    auto value=[](const Def& d,const std::string& v){
#ifdef MUTANT_TRAPOPT_NAME_JSON
        return d.type==Type::Int||d.type==Type::Bool?v:"\""+v+"\"";
#else
        return d.type==Type::Int||d.type==Type::Bool?v: ::json::Value(v).dump();
#endif
    };
    for(size_t i=0;i<o.set.size();++i){
        const auto& [name,v]=o.set[i];const Def* d=find(name);if(!d)continue;
        const size_t dot=name.find('.');const std::string g=dot==std::string::npos?"":name.substr(0,dot);
        if(g!=open){if(!open.empty())s+="}";if(s.size()>1)s+=",";if(!g.empty())s+="\""+g+"\":{";open=g;}
        else if(s.back()!='{')s+=",";
        s+="\""+(g.empty()?name:name.substr(dot+1))+"\":"+value(*d,v);}
    if(!open.empty())s+="}";
    return s+"}";
}
}
