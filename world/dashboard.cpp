#include "dashboard.h"
#include "world.h"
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
        uint64_t hash=1469598103934665603ull;for(unsigned char ch:o.id){hash^=ch;hash*=1099511628211ull;}
        auto level=events_.find({"level",int64_t(hash&((uint64_t(1)<<52)-1)),0});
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
std::string dashboardPage(){return R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>OpenStrand server · live dashboard</title>
<style>
:root{color-scheme:dark;font:16px system-ui;background:#101c25;color:#e6f3f7}body{max-width:1200px;margin:2rem auto;padding:0 1rem}h1{font-weight:500}h2{font-size:1.15rem;color:#8ddae6}input,button,select{font:inherit;padding:.5rem;background:#20333e;color:inherit;border:1px solid #59818d;border-radius:4px}input{max-width:60%;width:28rem}button{cursor:pointer}#status{min-height:1.5em;color:#b4d3dc}section{background:#172833;padding:1rem;margin:1rem 0;border-radius:8px}svg{background:#0e202a;width:100%;height:460px}table{border-collapse:collapse;width:100%;font-size:.9rem}td,th{text-align:left;border-bottom:1px solid #304651;padding:.5rem;overflow-wrap:anywhere}ol{padding-left:1.4rem}li{padding:.25rem}.scroll{max-height:25rem;overflow:auto}.hint{font-size:.9rem;color:#b4c9ce}#health{white-space:pre-wrap}circle{fill:#67edca}rect.marker{fill:#ffd18c}svg text{fill:#e6f3f7;font-size:12px}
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
<section id="jobeditor"><h2>Job editor</h2></section>
<section><h2>Recent world events</h2><ol id="events" class="scroll"></ol></section>
<section><h2>Chat</h2><p id="chatstatus"></p><ol id="chat" class="scroll"></ol></section>
<section><h2>Server health</h2><p id="health"></p></section>
</div><script src="./dashboard.js" defer></script><script src="./dashboard-editor.js" defer></script></html>)HTML";}
std::string dashboardScript(){return R"JS('use strict';
const el=id=>document.getElementById(id);let token='',timer=0,generation=0,snapshot=null;const listeners=[];
// What the job editor (dashboard-editor.js) may use of this page: the browser token, the last data, and a call on every update.
globalThis.OpenStrandDashboard={token:()=>token,data:()=>snapshot,onData:fn=>{listeners.push(fn);}};
function clear(){snapshot=null;el('data').hidden=true;for(const id of ['online','structures','events','chat','jobs','health','map','mapstatus'])el(id).replaceChildren();}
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
 const h=d.health,r=h.relay||{};el('health').textContent=`TCP connections: ${h.connections??'unknown'}\nRelay: ${r.enabled?'on':'off'} · players: ${r.players??0} · linked: ${r.linked_players??0}\nDatagrams received: ${r.received??0} · forwarded: ${r.forwarded??0} · frames: ${r.frames??0} · frame bytes: ${r.frame_bytes??0} · rate dropped: ${r.rate_dropped??0}`;draw();for(const f of listeners)f(d);}
async function poll(g){if(g!==generation||!token)return;let delay=3000;try{const response=await fetch('./coop/dashboard',{headers:{'X-Coop-Token':token},cache:'no-store',credentials:'omit',signal:AbortSignal.timeout(10000)});if(g!==generation)return;
 if(response.status===401||response.status===403){stop();el('status').textContent='Access refused or token expired. Obtain a new browser token.';return;}
 if(!response.ok)throw Error(`Server returned ${response.status}`);const d=await response.json();if(g!==generation)return;render(d);delay=Math.max(3000,Math.min(30000,d.wait_ms||3000));el('status').textContent='Updated '+new Date().toLocaleTimeString();
 }catch(e){if(g!==generation)return;clear();el('status').textContent='Update unavailable: '+e.message;delay=15000;}if(g===generation)timer=setTimeout(()=>poll(g),delay);}
el('connect').addEventListener('click',()=>{const value=el('token').value.trim();stop();if(!value){el('status').textContent='Enter a browser token.';return;}token=value;poll(generation);});
el('disconnect').addEventListener('click',()=>{stop();el('status').textContent='Disconnected';});el('area').addEventListener('change',draw);
)JS";}
}
