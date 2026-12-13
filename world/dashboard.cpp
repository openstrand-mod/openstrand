#include "dashboard.h"
#include "world.h"
#include "cutscenevote.h"
#include "storycases.h"
#include "storystate.h"
#include <algorithm>
namespace world {
namespace {
using json::Value;
Reply denied(){return {403,"{\"message\":\"dashboard access refused\"}"};}
bool expired(int64_t issued,int64_t used,int64_t now){return now>(used?used+NoticeTokenIdleSeconds:issued+NoticeTokenUnusedSeconds);}
}
Reply World::dashboardToken(const std::string& signer,int64_t now){
    std::lock_guard<std::mutex> g(lock_);
    const bool owner=!owner_.empty()&&signer==owner_;
    auto me=players_.find(signer);
#ifndef MUTANT_DASH_MINT
    if(signer.empty()||policy_.dashboard=="off"||(!owner&&(policy_.dashboard!="players"||me==players_.end()||me->second.banned)))return denied();
#endif
    for(auto it=dashboardTokens_.begin();it!=dashboardTokens_.end();){
        if(it->second.account==signer||expired(it->second.issued,it->second.used,now))it=dashboardTokens_.erase(it);else ++it;}
    if(dashboardTokens_.size()>=MaxAccounts)return denied();
    std::string token=random_().substr(0,PassBytes);
    if(token.empty()||dashboardTokens_.count(token))return denied();
    dashboardTokens_[token]={signer,0,now,0};Value out=Value::object();out.set("token",token);out.set("idle_seconds",NoticeTokenIdleSeconds);
    return {200,out.dump()};
}
Reply World::dashboardRead(const std::string& token,const std::string& signer,int64_t now,const Value& health){
    std::lock_guard<std::mutex> g(lock_);
    std::string account=signer;
    if(account.empty()){
        auto t=dashboardTokens_.find(token);
        if(t!=dashboardTokens_.end()){
#ifndef MUTANT_DASH_EXPIRED
            if(expired(t->second.issued,t->second.used,now))return denied();
#endif
            account=t->second.account;t->second.used=std::max(now,t->second.used);
        }else if(const auto* p=chatPlayer(token,now))account=p->key;
    }
#ifndef MUTANT_DASH_AUTH
    if(account.empty())return denied();
#else
    if(account.empty())account=owner_;
#endif
    const bool owner=!owner_.empty()&&account==owner_;
#ifdef MUTANT_DASH_SIGNER
    const bool allowedOwner=!owner_.empty();
#else
    const bool allowedOwner=owner;
#endif
    auto me=players_.find(account);
#ifndef MUTANT_DASH_OFF
    if(policy_.dashboard=="off")return denied();
#endif
#ifndef MUTANT_DASH_POLICY
    if(!allowedOwner&&(policy_.dashboard!="players"||me==players_.end()||me->second.banned))return denied();
#endif
    const std::string mine=me==players_.end()?std::string():me->second.id;
    Value out=Value::object(),players=Value::array(),structures=Value::array(),events=Value::array(),chat=Value::array();
    out.set("format",1);out.set("name",name_);out.set("time",now);out.set("wait_ms",timers().dashboardWaitMs);out.set("health",health);
    // Names are the public labels, never account keys, relay ids, session tokens or raw uploaded JSON.
    for(const auto& name:online_) {Value p=Value::object();p.set("name",name);players.push(p);}
    Value positions=Value::array();
#ifndef MUTANT_DASH_MAP
    if(policy_.map=="on")
#endif
    for(const auto& item:spots_){const auto& s=item.second;
#ifndef MUTANT_DASH_STALE
        if(now<s.at||now-s.at>MapFreshSeconds)continue;
#endif
        // The player's choice of who he sees also applies to his browser.
#ifndef MUTANT_DASH_CHOICE
        if(!owner&&policy_.identity=="keys"){
            auto viewer=viewerOf(relayIdOf(account));
            if(viewer.show=="nobody"||(viewer.show=="friends"&&!viewer.friends.count(item.first)&&item.first!=relayIdOf(account)))continue;}
#endif
        Value p=Value::object();p.set("name",s.name);p.set("x",s.x);p.set("y",s.y);p.set("z",s.z);p.set("area",int64_t(s.area));positions.push(p);}
    for(const auto& item:objects_){const auto& o=item.second;
#ifndef MUTANT_DASH_PRIVATE
        if(!owner&&!servedTo(o,mine))continue;
#endif
        if(structures.items().size()>=BuiltFullMax)break;
        auto c=candidateOf(o);Value v=Value::object();v.set("kind",typeName(c.type));v.set("area",c.area);v.set("likes",o.likes);
        const auto* builder=playerById(o.creator);v.set("builder",!o.originServer.empty()?builderLabel(o.originName,homeLocked(o.originServer,o.home)):builder?builder->name:o.name);
        if(c.placed){v.set("x",c.x);v.set("y",c.y);v.set("z",c.z);}
        // Same 52-bit FNV-1a key as mod::groupevents::levelKey, for upgrades reported by the mod.
        auto level=events_.find({"level",common::key52(o.id),0});
        if(level!=events_.end()&&now>=level->second.at&&now-level->second.at<=LevelKeepSeconds)v.set("level",level->second.value);
#ifdef MUTANT_DASH_RAW
        v.set("post",o.post);
#endif
        structures.push(v);}
    std::vector<decltype(events_)::const_iterator> recent;
    for(auto it=events_.begin();it!=events_.end();++it){const auto& kind=std::get<0>(it->first);
#ifndef MUTANT_DASH_EVENT_AGE
        if(now<it->second.at||now-it->second.at>eventKeep(kind))continue;
#endif
#ifndef MUTANT_DASH_EVENT_RULE
        if(orderKind(kind)?policy_.cargo!="on":(policy_.enemies!="on"&&kind!="level"))continue;
#endif
        recent.push_back(it);}
    std::sort(recent.begin(),recent.end(),[](auto a,auto b){return a->second.at>b->second.at;});
    for(auto it:recent){if(events.items().size()>=200)break;Value v=Value::object();const auto* by=playerById(it->second.by);
        v.set("kind",std::get<0>(it->first));v.set("key",std::get<1>(it->first));v.set("value",it->second.value);v.set("at",it->second.at);v.set("by",by?by->name:"Porter");events.push(v);}
#ifndef MUTANT_DASH_CHAT
    if(policy_.chat=="on")
#endif
    for(const auto& l:chat_){Value v=Value::object();v.set("name",l.name);v.set("text",l.text);chat.push(v);}
    out.set("players",players);out.set("positions",positions);out.set("map_on",policy_.map=="on");out.set("structures",structures);
    out.set("structures_more",structures.items().size()>=BuiltFullMax);out.set("events",events);out.set("chat_on",policy_.chat=="on");out.set("chat",chat);
    return {200,out.dump()};
}
Reply World::storyStateRead(const std::string& token,const std::string& signer,int64_t now,const std::string& since){
    namespace ss=storystate;
    std::lock_guard<std::mutex> g(lock_);
    const Reply refused{403,"{\"message\":\"story state refused: the server's rule dashboard decides who may read it\"}"};
    // Who asks: as the dashboard (an owner's signed call, a dashboard token, or a player's notice token).
    std::string account=signer;
    if(account.empty()){
        auto t=dashboardTokens_.find(token);
        if(t!=dashboardTokens_.end()){if(expired(t->second.issued,t->second.used,now))return refused;account=t->second.account;t->second.used=std::max(now,t->second.used);}
        else if(const auto* p=chatPlayer(token,now))account=p->key;
    }
    if(account.empty())return refused;
    const bool owner=!owner_.empty()&&account==owner_;
    auto me=players_.find(account);
    // Group members only: the owner, and under dashboard=players a player of this server who is not banned. A public server
    // keeps the dashboard the owner's unless its host says otherwise.
#ifndef MUTANT_STORYSTATE_VISIBILITY
    if(policy_.dashboard=="off")return refused;
    if(!owner&&(policy_.dashboard!="players"||me==players_.end()||me->second.banned))return refused;
#endif
    ss::Inputs in;in.source="server";in.epoch=epoch_;in.now=uint64_t(std::max<int64_t>(0,now))*1000;in.local=false;
    in.rules.cases=policy_.storyCases;in.rules.finish=policy_.storyFinish;in.rules.early=policy_.storyEarlyFinish;in.rules.save=policy_.storySave;
    in.rules.cutscene=policy_.cutsceneSkip;in.rules.watch=policy_.cutsceneWatch;in.rules.cargo=policy_.cargo=="on";in.rules.known=true;in.rules.readAt=in.now;
    in.health.sharing=policy_.cargo=="on"&&policy_.storyCases!="off";
    // Story rows only while the rule cargo shares orders (as the events read; an entry said before it was switched off stays hidden).
#ifndef MUTANT_STORYSTATE_CARGO_RULE
    const bool orders=policy_.cargo=="on";
#else
    const bool orders=true;
#endif
    struct Cut {std::string rule;unsigned total=0;std::vector<int64_t> voters;bool hostIn=false,decided=false,mineIn=false,mineVoted=false;};
    std::map<int64_t,Cut> cuts;
    const int64_t viewer=me==players_.end()?0:ss::partyOf(me->second.id);
    for(const auto& [k,e]:events_){
        const auto& kind=std::get<0>(k);const int64_t key=std::get<1>(k),party=std::get<2>(k);
        const bool story=kind=="caseready"||storycases::finishKind(kind);
        if(!story&&kind!="cutscene")continue;
        if(story&&!orders)continue;
        if(now<e.at||now-e.at>eventKeep(kind))continue;
        const Player* by=playerById(e.by);if(!by||by->banned)continue;
        in.players.push_back({party,by->name,!owner_.empty()&&by->key==owner_});
        const uint64_t at=uint64_t(e.at)*1000;
        if(kind=="caseready")in.heard.push_back({uint64_t(key),party,int(e.value),at,0,party==viewer,uint32_t(e.number),e.category,e.name});
        else if(kind=="finishask"&&e.value>0){ss::Ask a;a.mission=uint64_t(key);a.party=party;a.nonce=e.value;for(double x:e.data)a.units.push_back(int(x));a.at=at;a.name=by->name;in.asks.push_back(a);}
        else if(kind=="finishvote"&&e.value>0&&(e.data.size()==1||(e.data.size()==2&&e.data[1]==1)))in.votes.push_back({uint64_t(key),party,e.value,int64_t(e.data[0]),e.data.size()==2});
        else if(kind=="cutscene"&&e.data.size()==4&&!cutscene::left(int(e.value))&&now-e.at<=45){   // a player silent 45 s leaves the count (cutscenevote.h)
            auto& c=cuts[key];const int flags=int(e.data[1]);
            if(c.rule.empty())c.rule=cutscene::Rules[(flags>>3)&3];
            ++c.total;const bool voted=e.value==cutscene::Voted||e.value==cutscene::Decided;
            if(voted){c.voters.push_back(party);}
            if(e.value==cutscene::Decided)c.decided=true;
            if(!owner_.empty()&&by->key==owner_)c.hostIn=true;
            if(party==viewer){c.mineIn=true;c.mineVoted=voted;}
        }
    }
    for(auto& [key,c]:cuts){
        ss::Cutscene x;x.key=key;x.rule=c.rule;x.total=c.total;x.voters=c.voters;x.hostIn=c.hostIn;x.decided=c.decided;x.mineIn=c.mineIn;x.mineVoted=c.mineVoted;
        x.required=c.rule=="majority"?c.total/2+1:c.rule=="all"?c.total:c.rule=="host"?(c.hostIn?1:c.total/2+1):0;
        in.cutscenes.push_back(x);
    }
    if(orders)cases_.eachUnit([&](const cases::Case& c){
        ss::Unit u;u.id=c.id;u.mission=uint64_t(c.mission);u.unit=c.unit;u.where=c.where;u.holder=c.holder;u.by=c.by;u.changed=uint64_t(std::max<int64_t>(0,c.changed))*1000;
        if(const auto* p=playerById(c.holder))u.holderName=p->name;
        if(const auto* p=playerById(c.by))u.byName=p->name;
        in.units.push_back(u);});
    // The story fact set the server holds (storyfacts.h): how much of the list is known and set, and a digest for the revision.
    if(orders){
        ss::Facts& f=in.facts;f.of=unsigned(storyfacts::rows().size());uint32_t h=common::Fnv32Basis;
        for(const auto& [k,e]:events_){
            if(std::get<0>(k)!="fact"||now<e.at||now-e.at>eventKeep("fact")||!storyfacts::find(std::get<1>(k)))continue;
            ++f.known;if(e.value>0)++f.set;
            const int64_t x[2]={std::get<1>(k),e.value};h=uint32_t(common::fnv1a32Bytes(x,sizeof x,h));}
        f.digest=h;}
    // The revision counts changes of the group's state (the same for every viewer), not reads and not the clock.
    auto group=in;group.me=0;for(auto& h:group.heard)h.own=false;
    for(auto& c:group.cutscenes)c.mineIn=c.mineVoted=false;
    if(me!=players_.end())in.players.push_back({viewer,me->second.name,owner});
    const auto changed=ss::key(ss::build(group));
#ifndef MUTANT_STORYSTATE_REVISION
    if(changed!=storyKey_){storyKey_=changed;++storyRevision_;}
#else
    ++storyRevision_;
#endif
    const std::string version=epoch_+"-"+std::to_string(storyRevision_);
    Value out=Value::object();
    if(!since.empty()&&since==version){out.set("format",ss::Format);out.set("version",version);out.set("revision",storyRevision_);out.set("changed",false);
        out.set("wait_ms",int64_t(2000));return {200,out.dump()};}
    in.me=viewer;
    out=ss::document(ss::build(in),in.now,now*1000,storyRevision_);
    out.set("version",version);out.set("changed",true);out.set("wait_ms",int64_t(2000));
    return {200,out.dump()};
}
std::string dashboardPage(){return R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>OpenStrand server · live dashboard</title>
<style>
:root{color-scheme:dark;font:16px system-ui;background:#101c25;color:#e6f3f7}body{max-width:1200px;margin:2rem auto;padding:0 1rem}h1{font-weight:500}h2{font-size:1.15rem;color:#8ddae6}input,button,select{font:inherit;padding:.5rem;background:#20333e;color:inherit;border:1px solid #59818d;border-radius:4px}input{max-width:60%;width:28rem}button{cursor:pointer}#status{min-height:1.5em;color:#b4d3dc}section{background:#172833;padding:1rem;margin:1rem 0;border-radius:8px}svg{background:#0e202a;width:100%;height:460px}table{border-collapse:collapse;width:100%;font-size:.9rem}td,th{text-align:left;border-bottom:1px solid #304651;padding:.5rem;overflow-wrap:anywhere}ol{padding-left:1.4rem}li{padding:.25rem}.scroll{max-height:25rem;overflow:auto}.hint{font-size:.9rem;color:#b4c9ce}#health{white-space:pre-wrap}circle{fill:#67edca}rect.marker{fill:#ffd18c}svg text{fill:#e6f3f7;font-size:12px}.storyorder h3{font-size:1rem;color:#8ddae6;margin:.8rem 0 .4rem}
#jemap{height:600px;touch-action:none;cursor:crosshair}#jemap .jegrid{stroke:#223c48;fill:none}#jemap .jelabel{fill:#8aa9b3;font-size:11px;pointer-events:none}#jemap .jeref{fill:#ffd18c;opacity:.5}#jemap .jeplayer{fill:#67edca;opacity:.7}
#jemap .jearea{fill:#6aa5ff33;stroke:#6aa5ff}#jemap .jezone{fill:#67edca14;stroke:#67edca88}#jemap .jeroute{fill:none;stroke:#ffd18c;stroke-width:2}#jemap .jepending{fill:#fff3;stroke:#fff;stroke-dasharray:4}
#jemap .jehandle{fill:#6aa5ff;stroke:#0e202a;cursor:move}#jemap .jecp{fill:#67edca;stroke:#0e202a;cursor:move}#jemap .jestart{fill:#4ade80;stroke:#0e202a;cursor:move}#jemap .jefinish{fill:#f87171;stroke:#0e202a;cursor:move}#jemap .jetrap{fill:#fb923c;stroke:#0e202a;cursor:move}
.jebar{display:flex;flex-wrap:wrap;gap:.4rem;align-items:center;margin:.5rem 0}.jebar button.on{background:#3b6f80}#jestatus{color:#e6f3f7}.jeitem{border:1px solid #304651;border-radius:6px;padding:.4rem;margin:.4rem 0;display:flex;flex-wrap:wrap;gap:.4rem;align-items:center}
.jerow{display:flex;gap:.5rem;align-items:center;margin:.3rem 0}.jerow>span{min-width:9rem}.jeplace{display:inline-flex;gap:.25rem;align-items:center}.jeplace input{width:6rem;padding:.25rem}#jobeditor textarea{width:100%;box-sizing:border-box;font:inherit;background:#20333e;color:inherit;border:1px solid #59818d}
#jobeditor input[type=checkbox]{width:auto;max-width:none}#jobeditor .jechk{margin-right:.8rem}#jobeditor input[type=number]{width:5.5rem;padding:.25rem}#jobeditor details{margin:.5rem 0;border-top:1px solid #304651}#jobeditor summary{cursor:pointer;padding:.4rem 0;color:#8ddae6}.warn{color:#ffd18c}
</style>
<h1 id="title">OpenStrand server · live dashboard</h1>
<p>Read the world your group shares.</p>
<label>Browser token <input id="token" type="password" autocomplete="off" spellcheck="false"></label>
<button id="connect" type="button">Connect</button> <button id="disconnect" type="button">Disconnect</button>
<p id="status" role="status">Paste a browser token from a signed dashboard-token call (openstrand-server call --key owner.key, or a player's player.key, ... POST dashboard-token).</p>
<div id="data" hidden>
<section><h2>Online players</h2><p id="online"></p></section>
<section><h2>World map</h2><label>Game area <select id="area"></select></label>
<p class="hint">Coordinate map in metres: X east, Y north, Z height. Select one game area. Green circles: players; amber squares: structures. Hover for details. No game terrain assets are included.</p>
<svg id="map" viewBox="0 0 1000 460" role="img" aria-label="Players and structures in the selected game area"></svg><p id="mapstatus" class="hint"></p></section>
<section><h2>Structures</h2><p id="more" class="hint"></p><div class="scroll"><table><thead><tr><th>Kind</th><th>Builder</th><th>Area / place (m)</th><th>Level</th><th>Likes</th></tr></thead><tbody id="structures"></tbody></table></div></section>
<section><h2>Jobs</h2><p class="hint">Convoys and races. Pick a job in the launcher or Strandbox to run it.</p><ol id="jobs" class="scroll"></ol></section>
<section><h2>Group story</h2><p id="storystatus" class="hint"></p><div id="story"></div></section>
<section id="jobeditor"><h2>Job editor</h2></section>
<section><h2>Recent world events</h2><ol id="events" class="scroll"></ol></section>
<section><h2>Chat</h2><p id="chatstatus"></p><ol id="chat" class="scroll"></ol></section>
<section><h2>Server health</h2><p id="health"></p></section>
</div><script src="./dashboard.js" defer></script><script src="./dashboard-editor.js" defer></script></html>)HTML";}
std::string dashboardScript(){
    std::string page=R"JS('use strict';
const el=id=>document.getElementById(id);let token='',timer=0,generation=0,snapshot=null,storyDoc=null,storyAt=0,storyBusy=false;const listeners=[];
// What the job editor (dashboard-editor.js) may use of this page: the browser token, the last data, and a call on every update.
globalThis.OpenStrandDashboard={token:()=>token,data:()=>snapshot,onData:fn=>{listeners.push(fn);}};
function clear(){snapshot=null;storyDoc=null;storyAt=0;storyBusy=false;el('data').hidden=true;for(const id of ['online','structures','events','chat','jobs','health','map','mapstatus','story','storystatus'])el(id).replaceChildren();el('storystatus').className='hint';}
function stop(){++generation;clearTimeout(timer);token='';el('token').value='';clear();}
function row(parent,tag,values){const r=document.createElement(tag);for(const value of values){const td=document.createElement('td');td.textContent=String(value);r.append(td);}parent.append(r);}
function list(id,values){el(id).replaceChildren();for(const text of values){const li=document.createElement('li');li.textContent=text;el(id).append(li);}}
const place=o=>Number.isFinite(o.x)&&Number.isFinite(o.y)?`${o.x.toFixed(1)}, ${o.y.toFixed(1)}, ${Number(o.z||0).toFixed(1)}`:'unknown';
function svg(tag,attrs,text){const n=document.createElementNS('http://www.w3.org/2000/svg',tag);for(const [k,v] of Object.entries(attrs))n.setAttribute(k,String(v));if(text!==undefined)n.textContent=text;return n;}
function draw(){if(!snapshot)return;const d=snapshot,area=Number(el('area').value),map=el('map');map.replaceChildren();
 const points=[...d.structures.map(o=>({...o,player:false})),...d.positions.map(o=>({...o,player:true}))].filter(o=>Number(o.area)===area&&Number.isFinite(o.x)&&Number.isFinite(o.y));
 el('mapstatus').textContent=d.map_on?`${d.positions.length} fresh player positions; ${points.length} markers in this area.`:'Player positions are hidden by the server map rule.';
 if(!points.length){map.append(svg('text',{x:40,y:40},'No placed records in this area.'));return;}
 const xs=points.map(o=>o.x),ys=points.map(o=>o.y),minX=Math.min(...xs),maxX=Math.max(...xs),minY=Math.min(...ys),maxY=Math.max(...ys);
 const scale=Math.min(880/Math.max(100,maxX-minX),340/Math.max(100,maxY-minY)),cx=(minX+maxX)/2,cy=(minY+maxY)/2;
 for(let i=0;i<=4;++i){const x=60+i*220,y=50+i*85;map.append(svg('path',{d:`M${x},40V400 M50,${y}H950`,stroke:'#294551'}));
 map.append(svg('text',{x,y:435},(cx+(x-500)/scale).toFixed(0)));map.append(svg('text',{x:5,y},(cy-(y-220)/scale).toFixed(0)));}
 for(const p of points){const x=500+(p.x-cx)*scale,y=220-(p.y-cy)*scale,n=p.player?svg('circle',{cx:x,cy:y,r:5}):svg('rect',{x:x-3,y:y-3,width:6,height:6,class:'marker'});
 const label=p.player?p.name:`${p.kind} · ${p.builder} · level ${p.level??'unknown'} · ${p.likes} likes`;n.append(svg('title',{},`${label} (${place(p)})`));map.append(n);if(p.player)map.append(svg('text',{x:x+8,y:y-8},p.name));}}
function render(d){snapshot=d;el('data').hidden=false;el('title').textContent=(d.name||'OpenStrand server')+' · live dashboard';el('online').textContent=d.players.map(p=>p.name||'Porter').join(', ')||'Nobody on the relay';
 const chosen=el('area').value,areas=[...new Set([...d.positions,...d.structures].map(o=>Number(o.area)||0))].sort((a,b)=>a-b);el('area').replaceChildren();
 for(const area of areas){const o=document.createElement('option');o.value=String(area);o.textContent=area?`Area ${area}`:'Area unknown';el('area').append(o);}if(areas.includes(Number(chosen)))el('area').value=chosen;
 el('structures').replaceChildren();for(const o of d.structures)row(el('structures'),'tr',[o.kind,o.builder,`${o.area||'unknown'} / ${place(o)}`,o.level??'unknown',o.likes]);
 el('more').textContent=d.structures_more?'Showing the first 2000 structures.':'All visible structures shown.';
 list('jobs',(d.jobs||[]).map(j=>`${j.name} · ${j.author} · ${(j.modes||[]).map(m=>m==='coop'?'convoy':m).join(' / ')} · ${Math.round(j.length_m)} m · ${j.tier} · ${j.runs} runs · ${j.likes} likes${(j.best||[]).length?' · best '+j.best.map(b=>b.name+' '+(b.ms/1000).toFixed(1)+' s').join(', '):''}`));
 list('events',d.events.map(e=>`${new Date(e.at*1000).toLocaleTimeString()} · ${e.by}: ${e.kind} ${e.key} → ${e.value}`));
 el('chatstatus').textContent=d.chat_on?'Recent server chat':'Chat is off on this server';list('chat',d.chat.map(l=>`${l.name}: ${l.text}`));
 const h=d.health,r=h.relay||{};el('health').textContent=`TCP connections: ${h.connections??'unknown'}\nRelay: ${r.enabled?'on':'off'} · players: ${r.players??0} · linked: ${r.linked_players??0}\nDatagrams received: ${r.received??0} · frames: ${r.frames??0} · frame bytes: ${r.frame_bytes??0} · rate dropped: ${r.rate_dropped??0}`;draw();for(const f of listeners)f(d);}
// The group story state (GET ./coop/story-state) with the same browser token and interval. Every value from the
// document is player text, so it goes into the DOM with textContent (never HTML).
function note(tag,text,parent){const n=document.createElement(tag);n.textContent=String(text);parent.append(n);return n;}
function partyName(d,party){const p=(d.players||[]).find(x=>x.party===party);return p&&p.name?p.name:'';}
function caseWords(c,holder){
 if(c.where==='porter')return c.mine?'on your back':(holder?'on '+holder+"'s back":'carried by a porter');
 if(c.where==='vehicle')return c.mine?'in your vehicle':(holder?'in '+holder+"'s vehicle":'in a vehicle');
 if(c.where==='cart')return c.mine?'on your cart':(holder?'on '+holder+"'s cart":'on a cart');
 if(c.where==='shelf')return holder?'stored by '+holder:'stored on a shelf';
 if(c.where==='ground')return 'on the ground, free to take';
 if(c.where==='delivered')return 'delivered';
 if(c.where==='gone'||c.where==='lost')return 'lost';
 return c.where||'not taken yet';}
function caseText(c,d){
 const held=c.where==='porter'||c.where==='vehicle'||c.where==='cart'||c.where==='shelf';
 const holder=c.where==='delivered'?c.delivered_by_name:(held?c.holder_name:'');
 const words=caseWords(c,holder||'');
 return holder?words+' ('+holder+')':words;}
function finishWords(v){return v==='each'?'finish alone':v==='together'?'meet at the destinations first':v==='host'?'the host hands in':v||'unknown';}
function missionTitle(d,mission){for(const o of d.orders||[])if(o.mission===mission)return orderTitle(o);return '';}
function decisionText(x,d){
 if(x.type==='early_finish'){
  const asker=x.mine==='asker'?'You':(x.asker_name||'a friend');
  let text=asker+' asked to finish early';
  if(x.missing_units&&x.missing_units.length)text+=' ('+x.missing_units.length+' case'+(x.missing_units.length===1?'':'s')+' missing)';
  text+=': '+x.agreed+' of '+x.of+' agreed';
  const votes=(x.votes||[]).map(v=>(v.name||'a friend')+': '+(v.answer||'pending'));
  if(votes.length)text+=' ('+votes.join(', ')+')';
  if(Number.isFinite(x.deadline_s))text+=', '+x.deadline_s+' s left';
  return text+'.';}
 if(x.type==='early_finish_permit')return 'The group agreed: confirm at the terminal again'+(Number.isFinite(x.deadline_s)?', '+x.deadline_s+' s left.':'.');
 if(x.type==='cutscene_skip')return 'Cutscene skip ('+x.rule+'): '+x.votes+' of '+x.required+' votes needed'+(x.decided?', decided':'')+(Number.isFinite(x.deadline_s)?', '+x.deadline_s+' s left.':'.');
 if(x.type==='host_save')return "The host is saving the group's checkpoint.";
 return x.type||'A decision is open.';}
function blockerText(b,d){
 const title=b.mission?missionTitle(d,b.mission):'',at=title?' ('+title+')':'';
 const detail=b.detail||{},players=(detail.players||[]).map(p=>partyName(d,p)||'a player'),units=(detail.units||[]).length;
 switch(b.code){
  case 'server_unreachable':return 'The server is not reachable.';
  case 'rule_off':return 'Story cases are not shared on this server.';
  case 'loading':return 'The game is loading.';
  case 'older_server':return 'This server is older: some story steps are not shared.';
  case 'host_save_pending':return "The host is saving the group's checkpoint.";
  case 'cutscene':return 'A cutscene is waiting for a skip vote.';
  case 'multiple_destinations':return 'The order has several destinations'+at+'.';
  case 'no_destination':return 'The destination is not known'+at+'.';
  case 'not_shared':return (detail.reason==='single_case'?'This order has a single case, so there is nothing to share':'Sharing is off for this order')+at+'.';
  case 'missing_units':return 'Missing '+units+' case'+(units===1?'':'s')+at+'.';
  case 'other_porter_holds_case':return (players.length?players.join(', '):'Another porter')+' hold'+(players.length===1?'s ':' ')+units+' case'+(units===1?'':'s')+at+'.';
  case 'waiting_for_players':return 'Waiting for '+detail.ready+' of '+detail.of+' players'+(players.length?' ('+players.join(', ')+')':'')+at+'.';
  case 'not_at_destination':return 'You are not at the destination'+at+'.';
  case 'decision_open':return 'An early-finish question is open'+at+'.';
  case 'stale_announcement':return 'No news from '+(players.join(', ')||'a player')+' for 30 s'+at+'.';
  default:return b.code+(at||'');}}
function renderStory(d){
 storyDoc=d;storyAt=Date.now();const box=el('story');el('storystatus').className='hint';el('storystatus').textContent='';box.replaceChildren();
 const orders=(d.orders||[]).filter(o=>o.shared||!o.here);   // a game's own unshared order is not the group's
 if(!orders.length)note('p','No shared story order.',box);
 for(const o of orders){
  const block=document.createElement('div');block.className='storyorder';box.append(block);
  const title=document.createElement('h3');title.textContent=orderTitle(o);block.append(title);
  const table=document.createElement('table'),head=document.createElement('thead'),tr=document.createElement('tr');table.append(head);head.append(tr);
  for(const label of ['Item','Detail']){const th=document.createElement('th');th.textContent=label;tr.append(th);}
  const body=document.createElement('tbody');table.append(body);block.append(table);
  const dest=o.destination||{};
  row(body,'tr',['Destination',dest.multiple?'several destinations':dest.known?'known':'not known']);
  for(const c of o.cases||[])row(body,'tr',['Case '+((c.unit??0)+1)+':',caseText(c,d)]);
  for(const p of o.participants||[])row(body,'tr',[p.name||(p.you?'You':'Porter'),(p.status==='ready'?'at the destination (ready)':'under way')+(p.stale?' (no news)':'')]);
  const ready=o.ready||{};
  row(body,'tr',['Ready',(ready.count??0)+' of '+(ready.of??0)]);
  row(body,'tr',['Finish rule',finishWords(o.finish)]);}
 if((d.decisions||[]).length){note('h3','Open decisions',box);const ul=document.createElement('ul');box.append(ul);for(const x of d.decisions)note('li',decisionText(x,d),ul);}
 if((d.blockers||[]).length){note('h3','Blockers',box);const ul=document.createElement('ul');box.append(ul);for(const b of d.blockers)note('li',blockerText(b,d),ul);}}
async function storyPoll(g){
 if(storyBusy||g!==generation||!token)return;
 storyBusy=true;
 try{const response=await fetch('./coop/story-state',{headers:{'X-Coop-Token':token},cache:'no-store',credentials:'omit',signal:AbortSignal.timeout(10000)});if(g!==generation)return;
  if(response.status===401||response.status===403){storyDoc=null;storyAt=0;el('story').replaceChildren();el('storystatus').className='hint warn';el('storystatus').textContent="The server's rule dashboard=off hides the group story.";return;}
  if(!response.ok)throw Error('Server returned '+response.status);
  renderStory(await response.json());
 }catch(e){if(g!==generation)return;const status=el('storystatus');status.className='hint warn';
  status.textContent=storyDoc?'Group story is stale: last good view '+Math.max(0,Math.round((Date.now()-storyAt)/1000))+' s ago.':'Group story unavailable: '+e.message;
 }finally{storyBusy=false;}}
async function poll(g){if(g!==generation||!token)return;let delay=3000;try{const response=await fetch('./coop/dashboard',{headers:{'X-Coop-Token':token},cache:'no-store',credentials:'omit',signal:AbortSignal.timeout(10000)});if(g!==generation)return;
 if(response.status===401||response.status===403){stop();el('status').textContent='Access refused or token expired. Obtain a new browser token.';return;}
 if(!response.ok)throw Error(`Server returned ${response.status}`);const d=await response.json();if(g!==generation)return;render(d);storyPoll(g);delay=Math.max(3000,Math.min(30000,d.wait_ms||3000));el('status').textContent='Updated '+new Date().toLocaleTimeString();
 }catch(e){if(g!==generation)return;clear();el('status').textContent='Update unavailable: '+e.message;delay=15000;}if(g===generation)timer=setTimeout(()=>poll(g),delay);}
el('connect').addEventListener('click',()=>{const value=el('token').value.trim();stop();if(!value){el('status').textContent='Enter a browser token.';return;}token=value;poll(generation);});
el('disconnect').addEventListener('click',()=>{stop();el('status').textContent='Disconnected';});el('area').addEventListener('change',draw);
)JS";
// The order title is its own block so the mutant can serve a page whose group story never names an order.
#ifdef MUTANT_DASH_STORY_TITLE
    page+=R"JS(function kindWord(k){return k==='main'?'Main order':k==='sub'?'Side order':'Order';}
function orderTitle(o){return kindWord(o.kind);}
)JS";
#else
    page+=R"JS(function kindWord(k){return k==='main'?'Main order':k==='sub'?'Side order':'Order';}
function orderTitle(o){const name=typeof o.name==='string'?o.name:'';return name&&Number.isInteger(o.number)&&o.number>0?'[Order No. '+o.number+'] '+name:kindWord(o.kind);}
)JS";
#endif
    return page;}
}
