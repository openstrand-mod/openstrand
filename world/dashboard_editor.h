#pragma once
// The job editor of the server dashboard (../docs/reference/features/jobs.md "The web job editor"): a page script served
// at /dashboard-editor.js. Two parts, both plain JavaScript without libraries and without innerHTML:
//   jobEditorCore  the document: a port of mod/jobs.cpp (parse, canonical form, DSJ1 paste string) and of mod/route.cpp
//                  (the DSR1 string), the editing operations, the polygon checks and the map's view. No DOM; test_job_editor.js
//                  runs it against the vectors the C++ code wrote (job_editor_vectors.json).
//   jobEditorUi    the page: the map, the forms, import, export and the upload.
// A change to a limit of mod/jobs.h must be made in the core as well; job_editor_vectors.json (make job-editor-vectors)
// shows any difference.
#include <string>
namespace world {
inline const char* jobEditorCore(){return R"JS('use strict';
const JobEditorCore=(()=>{
const L=Object.freeze({Format:8,FormatPlain:4,FormatWild:5,FormatStory:6,FormatParty:7,GiveEach:20,ObjectsMax:1000,BytesMax:65536,CheckpointsMax:200,AreasMax:64,StagesMax:32,ObjectivesMax:8,RestrictionsMax:16,TriggersMax:500,SongMax:999,LightOver:4,LightOverMax:120,NearMin:20,NearMax:400,ActionsMax:8,
 PathsMax:16,GiveMax:4,CornersMin:3,CornersMax:32,NameMax:48,TextMax:280,MessageMax:120,IdMax:16,AuthorKeyMax:128,AuthorNameMax:24,VersionMax:1000000,
 TeamMax:32,ZoneMin:2,ZoneMax:50,CircleMax:500,CasesMax:40,SecondsMax:43200,PenaltyMax:3600,EveryMin:10,RainMin:10,RainMax:600,MarkerMin:5,MarkerMax:600,
 MulesEastMax:50,MuleTrapMax:8,ReplayFirst:287,ReplayLast:298,SpreadMax:500,CountMax:8192,Quantum:0.25,WorldMax:200000,
 RoutePointsMax:300,RouteBytesMax:2048,WidthMin:2,WidthMax:100,GraceMax:60,RouteReachMax:100000});
const MODES=['coop','race','hostile'],WHO=['first','each','all','team'],ON=['warn','fail','penalty'],WHERE=['self','team','one'];
const BOSSES=['catcher','octopus','quad','whale','titan','higgs','cliff'],PATH_MODES=['loop','pingpong','once'];
const RULES=['corridor','no_vehicles','time_limit','min_cases','no_death','no_down','no_caught','no_fast_travel'];
const BUILDS=['shelter','generator','postbox','watchtower','zipline','ladder','bridge_30','bridge_45','chiral_bridge','jump_ramp'];   // mod/buildkinds.h
const CARGO=['resins_small','resins','metals','ceramics','chemicals','special_alloys','chiral_crystals'];   // mod/cargokinds.h
const ARMS=['hematic_grenades','grenades','stun_bombs','smoke_grenades','handgun','anti_bt_handgun','rifle','rifle_rubber','shotgun','shotgun_riot','bola_gun','maser_gun','sticky_gun','grenade_launcher','rocket_launcher','quad_launcher','decoy','blood_bag','climbing_anchors','carry_ladder','pcc','floating_carrier','power_skeleton','speed_skeleton','terrain_skeleton','repair_spray'];   // the same table: arms and gear, each player's own
const VEHICLES=['trike','truck'];   // mod/vehiclekinds.h
const WEATHER=['timefall','storm','clear_sky'];   // mod/skykinds.h
// mod/forcekinds.h: radius, strength, its least and most, whether it has a direction and a tilt.
const FORCES={low_gravity:[40,17,0,90,0,0],high_gravity:[40,250,110,600,0,0],well:[35,14,2,60,0,0],repulsor:[25,18,2,60,0,0],updraft:[12,12,2,40,0,0],slipstream:[15,25,2,120,1,0],launch_pad:[4,120,10,1000,1,1],cannon:[3,250,30,1000,1,1],portal:[3,100,25,500,1,0]};
const PHASE2_RULES=['vehicle','cargo_damage','max_weight','min_weight','no_structures','equipment','night','timefall'];
const PHASE2_ACTIONS=['spawn_mules','bt_area','spawn_boss','spawn_vehicle','weather','time'];
// spawnkinds.h: [name, ceiling alive at once, behaviours (1 hold, 2 roam, 4 toward), default spread, boss]
const SPAWN_KINDS=[['titan',64,7,30,1],['whale',64,7,80,1],['octopus',64,3,40,1],['quad',64,3,20,1],['ghost',1,3,20,1],['gazer',256,2,6,0],
 ['jellyfish',400,2,6,0],['btarea',64,2,60,0],['hands',1,2,60,0],['mule',8192,3,6,0],['demens',8192,3,6,0],['mule_friendly',8192,3,6,0],
 ['soldier',8192,3,6,0],['soldier_ww2',8192,3,6,0],['soldier_vn',8192,3,6,0],['soldier_afg',8192,3,6,0],['higgs',64,2,6,1],['cliff',8192,2,6,1],
 ['cliff_ww2',8192,2,6,1],['cliff_vn',8192,2,6,1],['gun_ww1',8192,2,6,0],['gun_demens',48,2,6,0],['gun_rubber',48,2,6,0],['launcher',8192,2,6,0],
 ['launcher_b',8192,2,6,0],['plane_ww1',8192,2,6,0],['tank',8192,2,6,0],['plane_ww2',8192,2,6,0],['plane_vn',8192,2,6,0],['launcher_ww2',8192,2,6,0],
 ['launcher_vn',8192,2,6,0]].map(k=>({name:k[0],limit:k[1],behaviours:k[2],spread:k[3],boss:!!k[4]}));
const BEHAVIOURS=['hold','roam','toward'];
class Bad extends Error{}
const bad=m=>{throw new Bad(m);};
const isObj=v=>v!==null&&typeof v==='object'&&!Array.isArray(v);
const has=(o,k)=>Object.prototype.hasOwnProperty.call(o,k);
const rnd=x=>x<0?-Math.round(-x):Math.round(x);   // half away from zero, as std::round
const clone=v=>JSON.parse(JSON.stringify(v));
const utf8len=s=>unescape(encodeURIComponent(s)).length;

// ---- Reading: mod/jobs.cpp parse ------------------------------------------------------------------------------------
function only(o,where,keys){if(!isObj(o))bad(where+' must be an object');for(const k of Object.keys(o))if(!keys.includes(k))bad(where+': unknown field "'+k+'"');}
function whole(v,what,lo,hi){if(typeof v!=='number'||!Number.isFinite(v)||v!==Math.floor(v))bad(what+' must be a whole number');if(v<lo||v>hi)bad(what+' must be '+lo+' to '+hi);return v;}
function wholeKey(o,k,where,lo,hi,d){return has(o,k)?whole(o[k],where+'.'+k,lo,hi):d;}
function signedKey(o,k,where,lo,hi){if(!has(o,k))return 0;const d=o[k];if(typeof d!=='number'||!Number.isInteger(d)||d<lo||d>hi)bad(where+'.'+k+' must be a whole number from '+lo+' to '+hi);return d===0?0:d;}
function flag(o,k,where,d){if(!has(o,k))return d;if(typeof o[k]!=='boolean')bad(where+'.'+k+' must be true or false');return o[k];}
function coordinate(v,what){if(typeof v!=='number')bad(what+' must be a number');if(!Number.isFinite(v)||Math.abs(v)>L.WorldMax)bad(what+' is outside the world (200 km)');const q=rnd(v/L.Quantum)*L.Quantum;return q===0?0:q;}
function point(v,what){if(!Array.isArray(v)||v.length!==3)bad(what+' must be [x, y, z]');return [coordinate(v[0],what),coordinate(v[1],what),coordinate(v[2],what)];}
// common/utf8.h shows() and playerText(): letters of any language, counted as characters; nothing invisible.
const shows=c=>!((c>=0x2000&&c<=0x200a)||[0xa0,0x1680,0x202f,0x205f,0x2800,0x3164,0xffa0,0x115f,0x1160,0x34f,0x61c].includes(c)||(c>=0x180b&&c<=0x180f)||(c>=0xfe00&&c<=0xfe0f)||c<0x20||(c>=0x7f&&c<0xa0)||c===0xad||(c>=0x200b&&c<=0x200f)||(c>=0x2028&&c<=0x202e)||(c>=0x2060&&c<=0x206f)||(c>=0xd800&&c<=0xdfff)||(c>=0xe000&&c<=0xf8ff)||c===0xfeff||(c>=0xfff0&&c<=0xffff)||c>=0xe0000);
function nameText(s,most,empty){if(s.length===0)return empty;if(' \u3000'.includes(s[0])||' \u3000'.includes(s[s.length-1]))return false;let n=0;for(const x of s){if(++n>most||!shows(x.codePointAt(0)))return false;}return true;}
function text(v,what,most,empty){if(typeof v!=='string')bad(what+' must be text');if(!nameText(v,most,empty))bad(what+' must be '+(empty?'0':'1')+' to '+most+' characters that show, no space at either end');return v;}
function textKey(o,k,where,most,empty,d){return has(o,k)?text(o[k],where+'.'+k,most,empty):d;}
const idText=s=>/^[a-z0-9_-]{1,16}$/.test(s);
function ident(v,what){if(typeof v!=='string'||!idText(v))bad(what+' must be an id: 1 to 16 of a-z, 0-9, _ and -');return v;}
function pick(v,what,names,from=0){if(typeof v==='string')for(let i=from;i<names.length;++i)if(v===names[i])return i;bad(what+' must be one of '+names.slice(from).join(', '));}
const jobId=s=>/^local-[0-9a-f]{8}$/.test(s)||/^[a-z0-9]{12}$/.test(s);
function author(v,where){only(v,where,['key','name']);if(!has(v,'key')||!has(v,'name'))bad(where+' needs key and name');
 return {key:text(v.key,where+'.key',L.AuthorKeyMax,false),name:text(v.name,where+'.name',L.AuthorNameMax,false)};}
function objective(v,w){
 if(!isObj(v)||Object.keys(v).length===0)bad(w+' must be an objective');
 const k=Object.keys(v)[0];for(const p of ['content','custom'])if(has(v,p))bad(w+': "'+p+'" objectives are not in format 1');
 if(has(v,'reach')){only(v,w,['reach','order','by']);const l=v.reach;if(!Array.isArray(l)||l.length===0||l.length>L.CheckpointsMax)bad(w+'.reach must list 1 to 200 checkpoints');
  const o={kind:'reach',checkpoints:l.map(c=>ident(c,w+'.reach')),order:flag(v,'order',w,true),all:false};
  if(has(v,'by')){if(v.by!=='any'&&v.by!=='all')bad(w+'.by must be any or all');o.all=v.by==='all';}return o;}
 if(has(v,'follow')){only(v,w,['follow']);if(v.follow!==true)bad(w+'.follow must be true');return {kind:'follow'};}
 if(has(v,'deliver')){only(v,w,['deliver']);const d=v.deliver;only(d,w+'.deliver',['cases','to','each','condition']);if(!has(d,'cases'))bad(w+'.deliver needs cases');
  const cases=whole(d.cases,w+'.deliver.cases',1,L.CasesMax);return {kind:'deliver',cases,to:has(d,'to')?(d.to==='finish'?'finish':ident(d.to,w+'.deliver.to')):'finish',all:flag(d,'each',w+'.deliver',false),care:wholeKey(d,'condition',w+'.deliver',0,100,0)};}
 if(has(v,'defeat')){only(v,w,['defeat']);return {kind:'defeat',trigger:ident(v.defeat,w+'.defeat')};}
 if(has(v,'survive')){only(v,w,['survive']);const d=v.survive;only(d,w+'.survive',['seconds','in']);if(!has(d,'seconds'))bad(w+'.survive needs seconds');
  const seconds=whole(d.seconds,w+'.survive.seconds',1,L.SecondsMax);return {kind:'survive',seconds,area:has(d,'in')&&d.in!==null?ident(d.in,w+'.survive.in'):''};}
 if(has(v,'story')){only(v,w,['story']);if(v.story!==true)bad(w+'.story must be true');return {kind:'story'};}
 if(has(v,'outlast')){only(v,w,['outlast']);if(v.outlast!==true)bad(w+'.outlast must be true');return {kind:'outlast'};}
 if(has(v,'escort')){only(v,w,['escort']);return {kind:'escort',to:ident(v.escort,w+'.escort')};}
 if(has(v,'bring')){only(v,w,['bring','to']);const to=ident(v.bring,w+'.bring');return {kind:'bring',to,area:!has(v,'to')||v.to==='finish'?'finish':ident(v.to,w+'.to')};}
 if(has(v,'talk')){only(v,w,['talk']);return {kind:'talk',to:ident(v.talk,w+'.talk')};}
 if(has(v,'collect')){only(v,w,['collect','count']);const to=ident(v.collect,w+'.collect');if(!isTint(to))bad(w+'.collect: a colour of crystals, or any');return {kind:'collect',to,count:wholeKey(v,'count',w,0,10000,0)};}
 if(has(v,'hold')){only(v,w,['hold']);const d=v.hold;only(d,w+'.hold',['area','players','seconds']);if(!has(d,'area')||!has(d,'seconds'))bad(w+'.hold needs area and seconds');
  const area=ident(d.area,w+'.hold.area'),players=wholeKey(d,'players',w+'.hold',1,L.TeamMax,1);return {kind:'hold',area,players,seconds:whole(d.seconds,w+'.hold.seconds',1,L.SecondsMax)};}
 if(has(v,'points')){only(v,w,['points']);const d=v.points;only(d,w+'.points',['to','seconds','teams','factions','back','crate','catch','hide','lead']);if(!has(d,'to'))bad(w+'.points needs to');
  const to=whole(d.to,w+'.points.to',10,10000),teams=wholeKey(d,'teams',w+'.points',0,4,0);if(teams===1)bad(w+'.points.teams must be 0 or 2 to 4');const factions=flag(d,'factions',w+'.points',false);if(factions&&teams!==3)bad(w+'.points.factions needs teams 3');
  const o={kind:'points',to,teams,seconds:wholeKey(d,'seconds',w+'.points',0,L.SecondsMax,0),back:wholeKey(d,'back',w+'.points',0,60,8)};if(factions)o.factions=true;
  if(has(d,'crate')&&d.crate!==0)o.crate=whole(d.crate,w+'.points.crate',10,500);if(o.crate&&!teams)bad(w+'.points.crate needs teams');
  if(has(d,'catch')&&d.catch!==null){if(d.catch!=='tag'&&d.catch!=='spread')bad(w+'.points.catch is tag or spread');o.chase=d.catch;if(teams)bad(w+'.points.catch goes without teams');if(o.seconds<30)bad(w+'.points.catch needs seconds, 30 or more');}
  const hide=flag(d,'hide',w+'.points',false);if(!o.chase&&(hide||has(d,'lead')))bad(w+'.points: hide and lead go with catch');if(o.chase){o.hide=hide;o.lead=wholeKey(d,'lead',w+'.points',0,120,hide?30:10);}return o;}
 bad(w+': unknown objective "'+k+'"');}
function when(v,w){
 if(!isObj(v)||Object.keys(v).length===0)bad(w+' must be a condition');const n=Object.keys(v).length;
 if(has(v,'enter')||has(v,'leave')){only(v,w,['enter','leave']);if(n!==1)bad(w+': one condition');return {kind:has(v,'enter')?'enter':'leave',ref:ident(has(v,'enter')?v.enter:v.leave,w)};}
 if(has(v,'checkpoint')){only(v,w,['checkpoint']);return {kind:'checkpoint',ref:ident(v.checkpoint,w+'.checkpoint')};}
 if(has(v,'stage')){only(v,w,['stage','at']);const ref=ident(v.stage,w+'.stage');let kind='stage_start';
  if(has(v,'at')){if(v.at!=='start'&&v.at!=='end')bad(w+'.at must be start or end');if(v.at==='end')kind='stage_end';}return {kind,ref};}
 if(has(v,'after')){only(v,w,['after','since']);const seconds=whole(v.after,w+'.after',0,L.SecondsMax);let sinceStage=false;
  if(has(v,'since')){if(v.since!=='start'&&v.since!=='stage')bad(w+'.since must be start or stage');sinceStage=v.since==='stage';}return {kind:'after',seconds,sinceStage};}
 if(has(v,'down')||has(v,'caught')){only(v,w,['down','caught']);if(n!==1)bad(w+': one condition');if(Object.values(v)[0]!==true)bad(w+': must be true');return {kind:has(v,'down')?'down':'caught'};}
 if(has(v,'cases_below')){only(v,w,['cases_below']);return {kind:'cases_below',cases:whole(v.cases_below,w+'.cases_below',1,L.CasesMax)};}
 if(has(v,'cleared')){only(v,w,['cleared','beaten']);const c={kind:'cleared',ref:ident(v.cleared,w+'.cleared')};if(has(v,'beaten'))c.beaten=whole(v.beaten,w+'.beaten',1,L.CountMax);return c;}
 if(has(v,'near')){only(v,w,['near']);return {kind:'near',metres:whole(v.near,w+'.near',L.NearMin,L.NearMax)};}
 if(has(v,'talk')){only(v,w,['talk','answer']);return {kind:'talk',ref:ident(v.talk,w+'.talk'),answer:has(v,'answer')?whole(v.answer,w+'.answer',1,3):0};}
 if(has(v,'arrived')){only(v,w,['arrived']);return {kind:'arrived',ref:ident(v.arrived,w+'.arrived')};}
 if(has(v,'picked')){only(v,w,['picked']);return {kind:'picked',ref:ident(v.picked,w+'.picked')};}
 if(has(v,'crystals')){only(v,w,['crystals','count']);const ref=ident(v.crystals,w+'.crystals');if(!isTint(ref))bad(w+'.crystals: a colour of crystals, or any');return {kind:'crystals',ref,count:wholeKey(v,'count',w,0,10000,0)};}
 if(has(v,'damage_above'))bad(w+': damage_above is not checkable in this build');
 bad(w+': unknown condition "'+Object.keys(v)[0]+'"');}
const findKind=name=>SPAWN_KINDS.find(k=>k.name===name);
// Who may stand in a job, and how (common/characters.h, mod/personkinds.h).
const PEOPLE='porter fragile diehardman cliff porter_plain deadman heartman mama lockne amelie higgs guard medic sam_mule fragile_suit sam_wear sam_private sam_private_v01 sam_mule_flutter fragile_aged fragile_v01 diehardman_fbk cliff_fbk cliff_vietnam cliff_tar deadman_lab deadman_wet deadman_v01 deadman_v02 mama_v01 lockne_ben amelie_red amelie_wet amelie_v02 amelie_bridget higgs_porter higgs_tar higgs_amelie bridget bridget_young lisa porter_v01 porter_v02 bridges_captain bridges_captain_v01 bridges_member bridges_member_v01 bridges_driver bridges_driver_v01 bridges_driver_ntm guard_fbk medic_v01 doctor doctor_f security security_v01 security_v02 security_v02b security_v03 security_v04 demens demens_v01 prepper prepper_f prepper_f_v01 soldier_ww1 soldier_ww1_v02 soldier_ww1_v03 soldier_ww1_v04 soldier_ww2 soldier_ww2_v01 soldier_ww2_v02 soldier_ww2_v03 soldier_ww2_v04 soldier_vietnam'.split(' ');
const POSES=[['stand','Stands'],['hips','Hands on hips'],['folded','Arms folded'],['ease','At ease'],['wave','Waves a hand'],['point','Points ahead'],['think','Thinks'],['salute','Salutes'],['lean','Leans back'],['sit','Sits'],['ground','Sits on the ground'],['kneel','Kneels'],['lie','Lies there'],['cheer','Cheers'],['dance','Dances']];
// A camera (mod/shotkinds.h).
const GLIDES=[['nearer','Slowly nearer'],['still','Stands still'],['back','Slowly back'],['left','To the left'],['right','To the right'],['up','Up'],['round','Round it']];
const LENSES=[['wide','Wide'],['normal','Normal'],['long','Long']];
// Things to pick up (mod/pickkinds.h): title, and seconds until one is there again (0 never).
const PICKS={'pick:crystal':['Crystal',0],'pick:leap':['Big leaps',20],'pick:speed':['Fast feet',20],'pick:shield':['Shield',30],'pick:blood':['Blood',30],'pick:giant':['Giant',45],'pick:surprise':['Surprise',20]};
const TINTS=[['gold','Gold'],['blue','Blue'],['green','Green'],['red','Red'],['violet','Violet'],['white','White']];
// Signs: words in the world (mod/signkinds.h). The lines are what stands between the bars.
const SIGN_LOOKS=[['light','Letters of light'],['board','A board'],['arrow','An arrow']];
const SIGN_TINTS=[['blue','Blue'],['white','White'],['gold','Gold'],['green','Green'],['red','Red'],['violet','Violet']];
const signLines=t=>{const l=t.split('|');return l.slice(0,2).concat(l.length>2?[l.slice(2).join(' ')]:[]).map(s=>s.replace(/^ +| +$/g,'')).filter(Boolean);};
const isTint=t=>t==='any'||TINTS.some(x=>x[0]===t);
const crystalsOf=(j,tint)=>j.objects.filter(o=>o.pick&&o.tint&&(tint==='any'||o.tint===tint));
function talkOf(v,at){only(v,at,['lines','answers','call']);const list=(k,most,longest)=>{if(!has(v,k))return [];if(!Array.isArray(v[k])||v[k].length>most)bad(at+'.'+k+': at most '+most);return v[k].map(x=>text(x,at+'.'+k,longest,false));};
 const t={lines:list('lines',8,240),answers:list('answers',3,48),call:textKey(v,'call',at,60,true,'')};if(t.answers.length&&!t.lines.length)bad(at+': answers need something to answer');return t;}
// How somebody walks (mod/walkkinds.h, mod/jobs.cpp walksOf), and whether they can ever be where the job wants them (getsThere).
const LIGHTS=[['','no light'],['warm','a warm light'],['white','a white light'],['orange','an orange light'],['red','a red light'],['green','a green light'],['blue','a blue light'],['violet','a violet light']];   // mod/lampkinds.h
const WALKS=[['about','Walks about'],['route','Walks a route'],['along','Comes along']],PACES=[['walk','walks'],['hurry','hurries'],['run','runs']];
function walksOf(v,at){only(v,at,['as','within','path','pace','wait','told','answer','guides']);if(!has(v,'as')||typeof v.as!=='string')bad(at+' needs as');
 if(!WALKS.some(k=>k[0]===v.as))bad(at+'.as: this build knows no "'+v.as+'"');const about=v.as==='about',route=v.as==='route',along=v.as==='along';
 if(has(v,'within')&&!about)bad(at+'.within is for whoever walks about');
 if((has(v,'path')||has(v,'wait'))&&!route)bad(at+': path and wait are for whoever walks a route');
 if((has(v,'pace')||has(v,'told'))&&along)bad(at+': whoever comes along goes as quick as you, once they were heard out');
 const g={as:v.as,within:wholeKey(v,'within',at,2,60,8),path:'',pace:'walk',wait:0,told:false,answer:0};
 if(route){if(!has(v,'path'))bad(at+' needs the path of the route');g.path=ident(v.path,at+'.path');}
 if(has(v,'pace')){if(!PACES.some(p=>p[0]===v.pace))bad(at+'.pace is walk, hurry or run');g.pace=v.pace;}
 g.wait=wholeKey(v,'wait',at,0,600,0);g.told=flag(v,'told',at,false);g.answer=wholeKey(v,'answer',at,1,3,0);
 if(g.answer&&!g.told&&!along)bad(at+'.answer: only for whoever is told to go');
 g.guides=flag(v,'guides',at,false);if(g.guides&&!(route&&g.told))bad(at+'.guides: only for whoever is told to walk a route');return g;}
const bringOf=(j,id)=>{for(const s of j.stages)for(const o of s.objectives)if(o.kind==='bring'&&o.to===id)return o;return null;};
const placeOf=(j,to)=>to==='finish'?j.finish:j.checkpoints.find(c=>c.id===to)||null;
function getsThere(j,o,to){const g=o.walks,p=j.paths.find(x=>x.id===g.path);if(g.as==='along')return !!to;if(!to)return !!p&&p.mode==='once';
 const z=placeOf(j,to);if(!z)return false;if(g.as==='about')return Math.hypot(z.at[0]-o.at[0],z.at[2]-o.at[2])<=z.radius+g.within;
 if(!p||!p.decoded.length)return false;const l=[o.at,...p.decoded];if(p.mode==='loop')l.push(p.decoded[0]);
 for(let i=1;i<l.length;++i){const a=l[i-1],x=l[i][0]-a[0],y=l[i][2]-a[2],n=x*x+y*y,k=n>0?Math.min(1,Math.max(0,((z.at[0]-a[0])*x+(z.at[2]-a[2])*y)/n)):0;if(Math.hypot(a[0]+x*k-z.at[0],a[2]+y*k-z.at[2])<=z.radius)return true;}
 return false;}
// How a piece of scenery moves (mod/movekinds.h, mod/jobs.cpp moves).
const MOVES={slide:{turn:0,shifts:true},door:{turn:90,hinge:true},bridge:{turn:90,hinge:true},round:{turn:360,circle:true},mill:{turn:360},wheel:{turn:360},route:{turn:0,route:true}};
function moves(v,at){if(v===null||typeof v!=='object'||Array.isArray(v)||!has(v,'as')||typeof v.as!=='string')bad(at+' needs as');
 const k=Object.prototype.hasOwnProperty.call(MOVES,v.as)?MOVES[v.as]:null;if(!k)bad(at+'.as: this build knows no "'+v.as+'"');
 if(k.route){only(v,at,['as','path','pace','level','train','with','wait','after']);if(!has(v,'path'))bad(at+' needs a path');if(has(v,'with')&&(wholeKey(v,'wait',at,0,600,0)||wholeKey(v,'after',at,0,600,0)))bad(at+': what goes with somebody has no wait and no after');return {as:v.as,path:ident(v.path,at+'.path'),pace:wholeKey(v,'pace',at,5,600,40),level:flag(v,'level',at,false),train:flag(v,'train',at,false),with:has(v,'with')?wholeKey(v,'with',at,4,60,12):0,wait:wholeKey(v,'wait',at,0,600,0),after:wholeKey(v,'after',at,0,600,0)};}
 only(v,at,['as','on','side','up','turn','far','seconds','wait','after']);if(!has(v,'seconds'))bad(at+' needs seconds');
 const shift=(n,may)=>{if(!has(v,n))return 0;if(!may)bad(at+'.'+n+': not for '+v.as);return signedKey(v,n,at,k.circle?0:-2000,2000);};
 const m={as:v.as,on:shift('on',k.shifts||k.circle),side:shift('side',k.shifts),up:shift('up',k.shifts)};m.turn=has(v,'turn')?signedKey(v,'turn',at,-360,360):k.turn;if(!m.turn&&!k.shifts)bad(at+'.turn must not be 0');
 m.far=flag(v,'far',at,false);if(m.far&&!k.hinge)bad(at+'.far: '+v.as+' has no hinge');
 m.seconds=wholeKey(v,'seconds',at,1,600,4);m.wait=wholeKey(v,'wait',at,0,600,0);m.after=wholeKey(v,'after',at,0,600,0);return m;}
const escorts=j=>j.objects.filter(o=>o.moves&&o.moves.path&&o.moves.with);   // what only goes on while somebody is with it (mod/escort.h)
const movesJson=m=>!m?'':m.path?',"moves":{"as":'+q(m.as)+',"path":'+q(m.path)+',"pace":'+m.pace+(m.level?',"level":true':'')+(m.train?',"train":true':'')+(m.with?',"with":'+m.with:'')+(m.wait?',"wait":'+m.wait:'')+(m.after?',"after":'+m.after:'')+'}':',"moves":{"as":'+q(m.as)+(m.on?',"on":'+m.on:'')+(m.side?',"side":'+m.side:'')+(m.up?',"up":'+m.up:'')+(m.turn!==MOVES[m.as].turn?',"turn":'+m.turn:'')+(m.far?',"far":true':'')+',"seconds":'+m.seconds+(m.wait?',"wait":'+m.wait:'')+(m.after?',"after":'+m.after:'')+'}';
// What an object (or an old spawn action) places; what: the field with its kind ('asset', 'kind').
function spawnOf(p,at,what){
 if(!has(p,what)||!has(p,'count')||!has(p,'at'))bad(at+' needs '+what+', count and at');const a={};
 if(typeof p[what]!=='string')bad(at+'.'+what+' must be text');const info=findKind(p[what]);if(!info)bad(at+'.'+what+' "'+p[what]+'" is not a spawn kind');
 a.spawn=info.name;a.count=whole(p.count,at+'.count',1,Math.min(L.CountMax,info.limit));a.at=point(p.at,at+'.at');a.behaviour='roam';
 if(has(p,'behaviour')){if(typeof p.behaviour!=='string'||!BEHAVIOURS.includes(p.behaviour))bad(at+'.behaviour must be hold, roam or toward');a.behaviour=p.behaviour;}
 if(!(info.behaviours&(1<<BEHAVIOURS.indexOf(a.behaviour))))bad(at+': '+a.spawn+' cannot '+a.behaviour);
 a.spread=wholeKey(p,'spread',at,0,L.SpreadMax,info.spread);
 if(a.spawn==='btarea'&&a.spread<10)bad(at+".spread is a BT area's radius: 10 to 500");
 // Options (trapopts.h) are kept as written; the server checks them.
 if(has(p,'options')){if(!isObj(p.options))bad(at+'.options must be an object');a.options=clone(p.options);}
 return a;}
// mod/jobs.cpp expand and adopt: the objects of a job and the spawn actions that place them say the same thing.
const OBJECT_FIELDS=['spawn','count','at','behaviour','spread','options'];
const placement=a=>{const o={};for(const k of OBJECT_FIELDS)if(a[k]!==undefined)o[k]=clone(a[k]);return o;};
function expand(j){for(const t of j.triggers)t.actions=t.actions.map(a=>{const o=a.kind==='spawn'&&j.objects.find(x=>x.id===a.object);
  return o?Object.assign({kind:'spawn',where:a.where,object:a.object},placement(o)):a;});}
function adopt(j){const ids=new Set();for(const l of [j.paths,j.checkpoints,j.areas,j.stages,j.triggers,j.objects])for(const x of l)ids.add(x.id);let n=0;
 for(const t of j.triggers)for(const a of t.actions){if(a.kind!=='spawn')continue;
  const o=a.object&&j.objects.find(x=>x.id===a.object);
  if(o){if(JSON.stringify(placement(o))!==JSON.stringify(placement(a))){for(const k of OBJECT_FIELDS)delete o[k];Object.assign(o,placement(a));}continue;}
  if(!a.object){do a.object='o'+(++n);while(ids.has(a.object));}
  ids.add(a.object);j.objects.push(Object.assign({id:a.object,name:'',group:''},placement(a)));}
 expand(j);}
function action(v,w){
 if(!isObj(v)||Object.keys(v).length===0)bad(w+' must be an action');
 let kind='';for(const m of Object.keys(v))if(m!=='where'){if(kind)bad(w+': one action kind per entry');kind=m;}
 if(!kind)bad(w+': no action kind');
 for(const p of PHASE2_ACTIONS)if(kind===p)bad(w+': '+kind+' needs the open-world spawner');
 const a={kind,where:'self'};if(has(v,'where'))a.where=WHERE[pick(v.where,w+'.where',WHERE)];
 const p=v[kind],at=w+'.'+kind;
 if(kind==='message'||kind==='succeed'||kind==='fail')a.text=text(p,at,L.MessageMax,false);
 else if(kind==='marker'){only(p,at,['at','seconds']);if(!has(p,'at'))bad(at+' needs at');a.at=point(p.at,at+'.at');a.seconds=wholeKey(p,'seconds',at,L.MarkerMin,L.MarkerMax,30);}
 else if(kind==='rain'){only(p,at,['seconds']);if(!has(p,'seconds'))bad(at+' needs seconds');a.seconds=whole(p.seconds,at+'.seconds',L.RainMin,L.RainMax);}
 else if(kind==='song')a.song=whole(p,at,0,L.SongMax);
 else if(kind==='light'){only(p,at,['to','seconds']);if(!has(p,'to'))bad(at+' needs to');a.light=ident(p.to,at+'.to');a.seconds=wholeKey(p,'seconds',at,0,L.LightOverMax,L.LightOver);}
 else if(kind==='alarm'||kind==='catcher'||kind==='back'){if(p!==true)bad(at+' must be true');}
 else if(kind==='mules_to'){only(p,at,['east']);if(!has(p,'east'))bad(at+' needs east');a.east=whole(p.east,at+'.east',1,L.MulesEastMax);}
 else if(kind==='boss_trap'){only(p,at,['boss','at']);if(!has(p,'boss')||!has(p,'at'))bad(at+' needs boss and at');a.boss=BOSSES[pick(p.boss,at+'.boss',BOSSES)];a.at=point(p.at,at+'.at');}
 else if(kind==='mule_trap'){only(p,at,['count','at']);if(!has(p,'count')||!has(p,'at'))bad(at+' needs count and at');a.count=whole(p.count,at+'.count',1,L.MuleTrapMax);a.at=point(p.at,at+'.at');}
 else if(kind==='spawn'){only(p,at,['kind','count','at','behaviour','spread','options']);Object.assign(a,spawnOf(p,at,'kind'));}
 else if(kind==='arena'){only(p,at,['replay']);if(!has(p,'replay'))bad(at+' needs replay');a.replay=whole(p.replay,at+'.replay',L.ReplayFirst,L.ReplayLast);}
 else if(kind==='stage')a.stage=ident(p,at);
 else bad(w+': unknown action "'+kind+'"');
 return a;}
function parseValue(v){
 only(v,'the job',['format','id','version','author','forked_from','name','text','kind','content','modes','team','start','route','paths','checkpoints','areas','objects','stages','finish','restrictions','triggers','pvp','powers','tar','falls','calm','faction','after']);
 for(const k of ['format','name','stages'])if(!has(v,k))bad('the job needs '+k);
 const j={format:whole(v.format,'format',0,1000),id:'',version:1,author:null,forkedFrom:null,name:'',text:'',modes:['coop','race'],pvp:null,powers:{leap:0,again:0,glide:false,size:100,giant:0,strand:0,shove:0,tied:0,pain:0},tar:null,teamMin:1,teamMax:8,
  start:{at:[0,0,0],radius:10,cases:0,give:[],countdown:true},route:null,paths:[],checkpoints:[],areas:[],objects:[],stages:[],finish:null,restrictions:[],triggers:[]};
 if(j.format<1||j.format>L.Format)bad(j.format>L.Format?'this job needs a newer OpenStrand than yours':'format must be 1 or more');
 j.format=L.Format;
 if(has(v,'id')){if(typeof v.id!=='string'||!jobId(v.id))bad('id must be 12 of a-z and 0-9, or local- and 8 hex digits');j.id=v.id;}
 j.version=wholeKey(v,'version','the job',1,L.VersionMax,1);
 if(has(v,'author')&&v.author!==null)j.author=author(v.author,'author');
 if(has(v,'forked_from')&&v.forked_from!==null){const f=v.forked_from;only(f,'forked_from',['id','version','author']);
  if(!has(f,'id')||!has(f,'version')||!has(f,'author'))bad('forked_from needs id, version and author');
  if(typeof f.id!=='string'||!jobId(f.id))bad('forked_from.id is not a job id');
  j.forkedFrom={id:f.id,version:whole(f.version,'forked_from.version',1,L.VersionMax),author:author(f.author,'forked_from.author')};}
 j.name=text(v.name,'name',L.NameMax,false);j.text=textKey(v,'text','the job',L.TextMax,true,'');
 if(has(v,'kind')){if(v.kind!=='player'&&v.kind!=='story')bad('kind must be player or story');
  if(v.kind==='story')bad('a story job is made in the game, not here');}
 if(has(v,'content')&&v.content!==null)bad('content must be null for a player job');
 if(has(v,'pvp')&&v.pvp!==null){const p=v.pvp;only(p,'pvp',['actions','friendly_fire']);
  if(flag(p,'friendly_fire','pvp',false))bad('pvp.friendly_fire must be false: team members cannot hit each other');
  if(!Array.isArray(p.actions)||p.actions.length>3)bad('pvp.actions lists shove, battery and shoot, each once (or none)');
  const r={shove:false,battery:false,shoot:false},seen=new Set();
  for(const a of p.actions){if(typeof a!=='string'||seen.has(a))bad('pvp.actions: each action once');seen.add(a);
   if(a==='shove')r.shove=true;else if(a==='battery')r.battery=true;else if(a==='shoot')r.shoot=true;else bad('pvp.actions: unknown action');}
  j.pvp=r;}
 if(has(v,'falls')){const n=whole(v.falls,'falls',0,50);if(n&&n<3)bad('falls is 0 or 3 to 50 metres');if(n)j.falls=n;}
 if(flag(v,'calm','the job',false))j.calm=true;
 if(has(v,'faction')){if(!['bridges','mules','drowned'].includes(v.faction))bad('faction is bridges, mules or drowned');j.faction=v.faction;}
 if(has(v,'after')){if(typeof v.after!=='string'||!/^[0-9a-hjkmnp-tv-z]{12}$/.test(v.after))bad('after is the id of a job of the server');j.after=v.after;}
 if(has(v,'tar')&&v.tar!==null){const t=v.tar;only(t,'tar',['from','to','rise','wait','ground','spread']);const at=(k,d)=>has(t,k)?signedKey(t,k,'tar',-1000,3000):d;j.tar={from:at('from',-3),to:at('to',500),rise:0,wait:0,ground:false,spread:0};
  if(j.tar.to<=j.tar.from)bad('tar.to must be over tar.from');j.tar.ground=flag(t,'ground','tar',false);j.tar.spread=wholeKey(t,'spread','tar',0,6000,0);if(j.tar.spread&&j.tar.spread<10)bad('tar.spread is 0 or 10 to 6000 metres a minute');
  j.tar.rise=wholeKey(t,'rise','tar',0,600,j.tar.ground||j.tar.spread?0:10);j.tar.wait=wholeKey(t,'wait','tar',0,3600,20);
  if(j.tar.spread&&(j.tar.rise||j.tar.ground))bad('tar.spread goes alone');if(!j.tar.spread&&!j.tar.rise&&!j.tar.ground)bad('tar: it rises, spreads, or the ground is tar');}
 if(has(v,'powers')&&v.powers!==null){const m=v.powers;only(m,'powers',['leap','again','glide','size','giant','strand','shove','tied','pain']);const w={leap:wholeKey(m,'leap','powers',0,1000,0),again:0,glide:false,size:100,giant:0,strand:0,shove:0,tied:0,pain:0};
  if(w.leap&&w.leap<10)bad('powers.leap is 0 or 10 to 1000');w.again=wholeKey(m,'again','powers',0,5,0);w.glide=flag(m,'glide','powers',false);if(!w.leap)w.again=0;
  w.size=wholeKey(m,'size','powers',25,600,100);w.giant=wholeKey(m,'giant','powers',0,800,0);if(w.giant&&w.giant<150)bad('powers.giant is 0 or 150 to 800');
  w.strand=wholeKey(m,'strand','powers',0,300,0);if(w.strand&&w.strand<20)bad('powers.strand is 0 or 20 to 300');w.shove=wholeKey(m,'shove','powers',0,100,0);if(w.shove&&w.shove<3)bad('powers.shove is 0 or 3 to 100');
  w.tied=wholeKey(m,'tied','powers',0,60,0);if(w.tied&&w.tied<5)bad('powers.tied is 0 or 5 to 60');
  w.pain=wholeKey(m,'pain','powers',0,100,0);if(w.pain&&w.pain<10)bad('powers.pain is 0 or 10 to 100');j.powers=w;}
 if(has(v,'modes')){const m=v.modes;if(!Array.isArray(m)||m.length===0||m.length>3)bad('modes must list coop, race or hostile');
  const seen=[false,false,false,false];for(const x of m){const i=pick(x,'modes',['',...MODES],1);if(seen[i])bad('modes: each once');seen[i]=true;}
  j.modes=MODES.filter((n,i)=>seen[i+1]);}
 if(has(v,'team')){const t=v.team;only(t,'team',['min','max']);j.teamMin=wholeKey(t,'min','team',1,L.TeamMax,1);j.teamMax=wholeKey(t,'max','team',1,L.TeamMax,8);
  if(j.teamMax<j.teamMin)bad('team.max must be at least team.min');}
 if(!has(v,'start'))bad('the job needs start');
 {const t=v.start;only(t,'start',['at','region','radius','cases','give','countdown']);j.start.region=wholeKey(t,'region','start',0,1000,0);if(!has(t,'at'))bad('start needs at');
  j.start.at=point(t.at,'start.at');j.start.radius=wholeKey(t,'radius','start',L.ZoneMin,L.ZoneMax,10);j.start.cases=wholeKey(t,'cases','start',0,L.CasesMax,0);
  j.start.countdown=flag(t,'countdown','start',true);
  if(has(t,'give')){const g=t.give;if(!Array.isArray(g)||g.length>L.GiveMax)bad('start.give lists at most 4 items');
   for(const x of g){only(x,'start.give',['item','count']);if(!has(x,'item'))bad('start.give needs item');
    if(!CARGO.includes(x.item))bad('start.give.item must be a kind of crate');j.start.give.push({item:x.item,count:wholeKey(x,'count','start.give',1,L.GiveEach,1)});}
   if(givenOf(j)>L.CasesMax)bad('start.give: at most 40 crates');}}
 if(has(v,'route')&&v.route!==null){const r=v.route;only(r,'route',['points','width','must_follow','grace']);
  if(!has(r,'points')||typeof r.points!=='string')bad('route needs points (a DSR1 string)');
  const d=dsr1Decode(r.points);if(d.why)bad('route.points: '+d.why);
  j.route={points:dsr1Encode(d.points,'Job'),decoded:d.points,width:wholeKey(r,'width','route',L.WidthMin,L.WidthMax,10),mustFollow:flag(r,'must_follow','route',true),grace:wholeKey(r,'grace','route',0,L.GraceMax,5)};}
 const ids=new Set();
 const fresh=(id,w)=>{if(id==='start'||id==='finish')bad(w+': "'+id+'" is reserved');if(ids.has(id))bad(w+': the id "'+id+'" is used twice');ids.add(id);};
 if(has(v,'paths')){const l=v.paths;if(!Array.isArray(l)||l.length>L.PathsMax)bad('paths: at most 16');
  for(const x of l){only(x,'paths',['id','points','mode']);if(!has(x,'id')||!has(x,'points')||typeof x.points!=='string')bad('a path needs id and points (a DSR1 string)');
   const id=ident(x.id,'paths.id');fresh(id,'paths');const w='path '+id,d=dsr1Decode(x.points);if(d.why)bad(w+'.points: '+d.why);
   const pa={id,points:dsr1Encode(d.points,'Path'),decoded:d.points,mode:'loop'};
   if(has(x,'mode')){if(typeof x.mode!=='string'||!PATH_MODES.includes(x.mode))bad(w+'.mode must be loop, pingpong or once');pa.mode=x.mode;}
   j.paths.push(pa);}}
 if(has(v,'checkpoints')){const l=v.checkpoints;if(!Array.isArray(l)||l.length>L.CheckpointsMax)bad('checkpoints: at most 200');
  for(const x of l){only(x,'checkpoints',['id','at','radius','name','gate']);if(!has(x,'id')||!has(x,'at'))bad('a checkpoint needs id and at');
   const id=ident(x.id,'checkpoints.id');fresh(id,'checkpoints');const at=point(x.at,'checkpoint '+id+'.at');
   j.checkpoints.push({id,at,radius:wholeKey(x,'radius','checkpoint '+id,L.ZoneMin,L.ZoneMax,10),name:textKey(x,'name','checkpoint '+id,L.NameMax,true,'')});
   if(has(x,'gate')){const g=x.gate,w='checkpoint '+id+'.gate';only(g,w,['yaw','tilt','up']);j.checkpoints[j.checkpoints.length-1].gate={yaw:wholeKey(g,'yaw',w,0,359,0),tilt:wholeKey(g,'tilt',w,0,90,0),up:wholeKey(g,'up',w,0,2000,30)};}}}
 if(has(v,'areas')){const l=v.areas;if(!Array.isArray(l)||l.length>L.AreasMax)bad('areas: at most 64');
  for(const x of l){only(x,'areas',['id','circle','polygon','y','capture','side']);if(!has(x,'id'))bad('an area needs id');
   const a={id:ident(x.id,'areas.id'),circle:true,at:[0,0,0],radius:10,corners:[],band:false,low:0,high:0};fresh(a.id,'areas');const w='area '+a.id;
   if(has(x,'circle')===has(x,'polygon'))bad(w+' is a circle or a polygon');
   if(has(x,'circle')){if(has(x,'y'))bad(w+': y is for polygons');const c=x.circle;only(c,w+'.circle',['at','radius']);
    if(!has(c,'at')||!has(c,'radius'))bad(w+'.circle needs at and radius');a.at=point(c.at,w+'.circle.at');a.radius=whole(c.radius,w+'.circle.radius',2,L.CircleMax);}
   else{a.circle=false;const p=x.polygon;if(!Array.isArray(p)||p.length<L.CornersMin||p.length>L.CornersMax)bad(w+'.polygon has 3 to 32 corners');
    for(const k of p){if(!Array.isArray(k)||k.length!==2)bad(w+'.polygon: a corner is [x, z]');a.corners.push([coordinate(k[0],w),coordinate(k[1],w)]);}
    if(has(x,'y')&&x.y!==null){const y=x.y;if(!Array.isArray(y)||y.length!==2)bad(w+'.y is [low, high]');a.band=true;a.low=coordinate(y[0],w+'.y');a.high=coordinate(y[1],w+'.y');
     if(a.high<=a.low)bad(w+'.y: high must be above low');}}
   if(flag(x,'capture',w,false))a.capture=true;
   const side=wholeKey(x,'side',w,1,4,0);if(side){if(a.capture)bad(w+': a base is no capture zone');a.side=side;}
   j.areas.push(a);}}
 if(has(v,'objects')){const l=v.objects;if(!Array.isArray(l)||l.length>L.ObjectsMax)bad('objects: at most 1000');
  for(const x of l){if(!isObj(x)||!has(x,'id'))bad('an object needs id');
   const id=ident(x.id,'objects.id');fresh(id,'objects');const w='object '+id,build=BUILDS.includes(x.asset);let o;
   if(typeof x.asset==='string'&&x.asset.startsWith('person:')){   // somebody who stands there (docs/design/people.md)
    only(x,w,['id','asset','at','yaw','lift','pose','looks','talk','walks','shine','name','group']);if(!has(x,'at'))bad(w+' needs at');if(!PEOPLE.includes(x.asset.slice(7)))bad(w+': this build has nobody called '+x.asset);
    o={id,name:'',group:'',person:x.asset,at:point(x.at,w+'.at'),yaw:wholeKey(x,'yaw',w,0,359,0),lift:signedKey(x,'lift',w,-500,2000),looks:flag(x,'looks',w,true),pose:'',talk:{lines:[],answers:[],call:''}};
    if(has(x,'pose')){if(!POSES.some(p=>p[0]===x.pose))bad(w+'.pose: this build has no such pose');if(x.pose!=='stand')o.pose=x.pose;}
    if(has(x,'shine'))o.shine=ident(x.shine,w+'.shine');
    if(has(x,'talk'))o.talk=talkOf(x.talk,w+'.talk');
    if(has(x,'walks')){const g=o.walks=walksOf(x.walks,w+'.walks');if(g.path&&!j.paths.some(p=>p.id===g.path))bad(w+'.walks.path: '+g.path+' does not exist');
     if((g.told||g.as==='along')&&!o.talk.lines.length)bad(w+'.walks: they have nothing to say yet, so nobody can tell them to go');if(g.answer>o.talk.answers.length)bad(w+'.walks: they take no answer '+g.answer);}}
   else if(x.asset==='camera'){   // for some seconds the picture is what is seen from there (docs/design/film.md)
    only(x,w,['id','asset','at','yaw','tilt','seconds','move','lens','text','name','group']);if(!has(x,'at'))bad(w+' needs at');
    o={id,name:'',group:'',camera:true,at:point(x.at,w+'.at'),yaw:wholeKey(x,'yaw',w,0,359,0),tilt:signedKey(x,'tilt',w,-89,89),seconds:wholeKey(x,'seconds',w,2,20,5),move:'nearer',lens:'normal',text:textKey(x,'text',w,160,true,'')};
    if(has(x,'move')){if(!GLIDES.some(p=>p[0]===x.move))bad(w+'.move: this build knows no such one');o.move=x.move;}
    if(has(x,'lens')){if(!LENSES.some(p=>p[0]===x.lens))bad(w+'.lens is wide, normal or long');o.lens=x.lens;}}
   else if(x.asset==='sign'){   // words in the world: with a yaw it stands that way, without one it turns to whoever reads it (docs/design/signs.md)
    only(x,w,['id','asset','at','text','lift','size','tint','look','yaw','name','group']);if(!has(x,'at'))bad(w+' needs at');
    const g={text:textKey(x,'text',w,80,false,''),size:5,tint:'blue',look:'light',turns:true};if(!signLines(g.text).length)bad(w+'.text: a sign says something');
    o={id,name:'',group:'',sign:g,at:point(x.at,w+'.at'),lift:wholeKey(x,'lift',w,0,2000,25),yaw:0};g.size=wholeKey(x,'size',w,1,100,5);
    if(has(x,'tint')){if(!SIGN_TINTS.some(t=>t[0]===x.tint))bad(w+'.tint: this build knows no such colour');g.tint=x.tint;}
    if(has(x,'look')){if(!SIGN_LOOKS.some(t=>t[0]===x.look))bad(w+'.look is light, board or arrow');g.look=x.look;}
    o.yaw=wholeKey(x,'yaw',w,0,359,0);g.turns=!has(x,'yaw')||g.look==='arrow';}
   else if(typeof x.asset==='string'&&x.asset.startsWith('pick:')){   // something to pick up (docs/design/picks.md)
    if(!Object.prototype.hasOwnProperty.call(PICKS,x.asset))bad(w+': this build has no '+x.asset);const crystal=x.asset==='pick:crystal';
    only(x,w,crystal?['id','asset','at','lift','back','worth','tint','name','group']:['id','asset','at','lift','back','first','name','group']);if(!has(x,'at'))bad(w+' needs at');
    o={id,name:'',group:'',pick:x.asset,at:point(x.at,w+'.at'),lift:wholeKey(x,'lift',w,0,2000,11),back:wholeKey(x,'back',w,0,600,PICKS[x.asset][1])};if(o.back&&o.back<5)bad(w+'.back is 0 or 5 to 600 seconds');
    if(crystal){o.worth=wholeKey(x,'worth',w,1,100,5);o.tint='gold';if(has(x,'tint')){if(!TINTS.some(t=>t[0]===x.tint))bad(w+'.tint: this build knows no such colour');o.tint=x.tint;}}else o.first=flag(x,'first',w,false);}
   else if(typeof x.asset==='string'&&x.asset.startsWith('scenery:')){   // the game's own scenery (mod/scenerykinds.h): the server knows which pieces there are
    only(x,w,['id','asset','at','yaw','lift','tilt','size','shine','moves','name','group']);if(!has(x,'at'))bad(w+' needs at');if(!/^scenery:[a-z0-9_]{3,40}$/.test(x.asset))bad(w+': this build has no '+x.asset);
    o={id,name:'',group:'',structure:x.asset,at:point(x.at,w+'.at'),yaw:wholeKey(x,'yaw',w,0,359,0),lift:signedKey(x,'lift',w,-500,2000),tilt:signedKey(x,'tilt',w,-90,90)};{const size=wholeKey(x,'size',w,5,3000,100);if(size!==100)o.size=size;}if(has(x,'shine'))o.shine=ident(x.shine,w+'.shine');if(has(x,'moves')){o.moves=moves(x.moves,w+'.moves');if(o.moves.path&&!j.paths.some(p=>p.id===o.moves.path))bad(w+'.moves.path: '+o.moves.path+' does not exist');}}
   else   if(build){only(x,w,['id','asset','at','yaw','name','group']);if(!has(x,'at'))bad(w+' needs at');o={id,name:'',group:'',structure:x.asset,at:point(x.at,w+'.at'),yaw:wholeKey(x,'yaw',w,0,359,0)};}
   else if(VEHICLES.includes(x.asset)){only(x,w,['id','asset','at','yaw','machine','name','group']);if(!has(x,'at'))bad(w+' needs at');o={id,name:'',group:'',vehicle:x.asset,at:point(x.at,w+'.at'),yaw:wholeKey(x,'yaw',w,0,359,0)};
    if(has(x,'machine')){const m=x.machine,q=w+'.machine';only(m,q,['jets','wings','hover','wheels','train','changes']);const k={jets:wholeKey(m,'jets',q,0,100,0),wings:flag(m,'wings',q,false),hover:flag(m,'hover',q,false),wheels:wholeKey(m,'wheels',q,5,80,10),train:wholeKey(m,'train',q,0,20,0),changes:flag(m,'changes',q,false)};if(!plainMachine(k))o.machine=k;}}
   else if(typeof x.asset==='string'&&Object.prototype.hasOwnProperty.call(FORCES,x.asset)){const f=FORCES[x.asset],door=x.asset==='portal';only(x,w,door?['id','asset','at','radius','strength','yaw','tilt','lift','to','name','group']:f[4]?['id','asset','at','radius','strength','yaw','tilt','name','group']:['id','asset','at','radius','strength','name','group']);
    if(!has(x,'at'))bad(w+' needs at');o={id,name:'',group:'',force:x.asset,at:point(x.at,w+'.at'),radius:wholeKey(x,'radius',w,2,door?20:500,f[0]),strength:wholeKey(x,'strength',w,f[2],f[3],f[1])};
    if(f[4]){o.yaw=wholeKey(x,'yaw',w,0,359,0);if(f[5])o.tilt=wholeKey(x,'tilt',w,0,85,45);else if(has(x,'tilt')&&!door)bad(w+': only a launch pad or a cannon has a tilt');}
    if(door){o.tilt=has(x,'tilt')?signedKey(x,'tilt',w,-90,90):0;o.lift=wholeKey(x,'lift',w,0,5000,0);o.leads=has(x,'to')?ident(x.to,w+'.to'):'';}}
   else if(WEATHER.includes(x.asset)){only(x,w,['id','asset','at','radius','name','group']);if(!has(x,'at'))bad(w+' needs at');o={id,name:'',group:'',weather:x.asset,at:point(x.at,w+'.at'),radius:wholeKey(x,'radius',w,20,500,100)};}
   else if(CARGO.includes(x.asset)){only(x,w,['id','asset','at','name','group']);if(!has(x,'at'))bad(w+' needs at');o={id,name:'',group:'',cargo:x.asset,at:point(x.at,w+'.at')};}
   else if(ARMS.includes(x.asset)){only(x,w,['id','asset','at','count','back','name','group']);if(!has(x,'at'))bad(w+' needs at');o={id,name:'',group:'',cargo:x.asset,at:point(x.at,w+'.at'),count:wholeKey(x,'count',w,1,8,1),back:has(x,'back')&&wholeKey(x,'back',w,0,600,0)?wholeKey(x,'back',w,10,600,0):0};}
   else{only(x,w,['id','asset','count','at','behaviour','spread','options','name','group']);o=Object.assign({id,name:'',group:''},spawnOf(x,w,'asset'));}
   o.name=textKey(x,'name',w,L.NameMax,true,'');if(has(x,'group'))o.group=ident(x.group,w+'.group');j.objects.push(o);}}
 {const l=v.stages;if(!Array.isArray(l)||l.length===0||l.length>L.StagesMax)bad('stages: 1 to 32');
  for(const x of l){only(x,'stages',['id','any','objectives']);if(!has(x,'id')||!has(x,'objectives'))bad('a stage needs id and objectives');
   const st={id:ident(x.id,'stages.id'),any:false,objectives:[]};fresh(st.id,'stages');st.any=flag(x,'any','stage '+st.id,false);
   const o=x.objectives;if(!Array.isArray(o)||o.length===0||o.length>L.ObjectivesMax)bad('stage '+st.id+': 1 to 8 objectives');
   for(const y of o)st.objectives.push(objective(y,'stage '+st.id));j.stages.push(st);}}
 if(has(v,'finish')&&v.finish!==null){const f=v.finish;only(f,'finish',['at','radius']);if(!has(f,'at'))bad('finish needs at');
  j.finish={at:point(f.at,'finish.at'),radius:wholeKey(f,'radius','finish',L.ZoneMin,L.ZoneMax,10)};}
 if(has(v,'restrictions')){const l=v.restrictions;if(!Array.isArray(l)||l.length>L.RestrictionsMax)bad('restrictions: at most 16');
  for(const x of l){if(!isObj(x)||!has(x,'rule')||typeof x.rule!=='string')bad('a restriction needs a rule');const name=x.rule;
   for(const p of PHASE2_RULES)if(name===p)bad('rule '+name+' is not checkable in this build');
   if(!RULES.includes(name))bad('unknown rule "'+name+'"');
   const r={rule:name,on:'fail',team:false,seconds:0,cases:0,penalty:0},w='rule '+name;
   if(has(x,'on'))r.on=ON[pick(x.on,w+'.on',ON)];
   if(has(x,'who')){if(x.who!=='each'&&x.who!=='team')bad(w+'.who must be each or team');r.team=x.who==='team';}
   if(name==='time_limit'){only(x,w,['rule','on','who','seconds','penalty']);if(!has(x,'seconds'))bad(w+' needs seconds');r.seconds=whole(x.seconds,w+'.seconds',1,L.SecondsMax);}
   else if(name==='min_cases'){only(x,w,['rule','on','who','cases','penalty']);if(!has(x,'cases'))bad(w+' needs cases');r.cases=whole(x.cases,w+'.cases',1,L.CasesMax);}
   else only(x,w,['rule','on','who','penalty']);
   if(r.on==='penalty'){if(!has(x,'penalty'))bad(w+': a penalty needs penalty (seconds)');r.penalty=whole(x.penalty,w+'.penalty',1,L.PenaltyMax);}
   else if(has(x,'penalty'))bad(w+': penalty is only for on: penalty');
   if(name==='corridor'&&!(j.route&&j.route.mustFollow))bad('rule corridor needs a route with must_follow');
   for(const o of j.restrictions)if(o.rule===name)bad(w+' is given twice');
   j.restrictions.push(r);}}
 if(has(v,'triggers')){const l=v.triggers;if(!Array.isArray(l)||l.length>L.TriggersMax)bad('triggers: at most 500');
  for(const x of l){only(x,'triggers',['id','when','also','who','once','every','pick','do']);if(!has(x,'id')||!has(x,'when')||!has(x,'do'))bad('a trigger needs id, when and do');
   const t={id:ident(x.id,'triggers.id'),when:null,who:'first',once:true,every:0,actions:[]};fresh(t.id,'triggers');const w='trigger '+t.id;
   t.when=when(x.when,w+'.when');if(has(x,'who'))t.who=WHO[pick(x.who,w+'.who',WHO)];
   t.once=flag(x,'once',w,true);t.every=has(x,'every')?whole(x.every,w+'.every',0,3600):0;
   if(t.once&&t.every)bad(w+': every is for once: false');
   if(!t.once&&!t.every)bad(w+': once: false needs every (10 to 3600 s)');
   if(has(x,'also')){const a=x.also,can=k=>['enter','checkpoint','stage_start','stage_end','after','cleared','talk','picked','crystals'].includes(k);if(!Array.isArray(a)||!a.length||a.length>7)bad(w+'.also: 1 to 7 conditions');
    t.also=a.map(y=>when(y,w+'.also'));if(!t.once)bad(w+': also is for once: true');
    if(!can(t.when.kind))bad(w+': also goes with enter, checkpoint, stage, after, cleared, talk, picked or crystals');if(!t.also.every(y=>can(y.kind)))bad(w+'.also: enter, checkpoint, stage, after, cleared, talk, picked or crystals');}
   const d=x.do;if(!Array.isArray(d)||d.length===0||d.length>L.ActionsMax)bad(w+'.do: 1 to 8 actions');
   for(const y of d){
    if(isObj(y)&&has(y,'move')){only(y,w+'.do',['move','where']);const l=y.move;if(!Array.isArray(l)||l.length===0)bad(w+'.do.move lists pieces of scenery');if(has(y,'where'))pick(y.where,w+'.do.where',WHERE);const once=new Set();
     for(const i of l){const id=ident(i,w+'.do.move');if(once.has(id))bad(w+'.do.move: '+id+' twice');once.add(id);const o=j.objects.find(k=>k.id===id);if(!o||!o.moves)bad(w+': '+id+' is no piece of scenery that moves');t.actions.push({kind:'move',where:'team',object:id});}
     continue;}
    if(isObj(y)&&has(y,'show')){only(y,w+'.do',['show','where']);const l=y.show;if(!Array.isArray(l)||l.length===0)bad(w+'.do.show lists cameras');const where=has(y,'where')?WHERE[pick(y.where,w+'.do.where',WHERE)]:'self',once=new Set();
     for(const i of l){const id=ident(i,w+'.do.show');if(once.has(id))bad(w+'.do.show: '+id+' twice');once.add(id);const o=j.objects.find(k=>k.id===id);if(!o||!o.camera)bad(w+': '+id+' is no camera');t.actions.push({kind:'show',where,object:id});}
     continue;}
    if(!isObj(y)||!has(y,'place')){t.actions.push(action(y,w+'.do'));continue;}
    only(y,w+'.do',['place','where']);const l=y.place;if(!Array.isArray(l)||l.length===0)bad(w+'.do.place lists objects');
    const where=has(y,'where')?WHERE[pick(y.where,w+'.do.where',WHERE)]:'self',once=new Set();
    for(const i of l){const id=ident(i,w+'.do.place');if(once.has(id))bad(w+'.do.place: '+id+' twice');once.add(id);
     const o=j.objects.find(k=>k.id===id);if(!o)bad(w+': object '+id+' does not exist');
     if(o.structure)bad(w+': '+id+' is a structure: it stands without a trigger');
     if(o.vehicle)bad(w+': '+id+' is a vehicle: it stands there without a trigger');
     if(o.weather)bad(w+': '+id+' is weather: it is there without a trigger');
     if(o.force)bad(w+': '+id+' is a force: it is there without a trigger');
     if(o.person)bad(w+': '+id+' stands there without a trigger');
     if(o.camera)bad(w+': '+id+' is a camera: show it');
     if(o.pick)bad(w+': '+id+' lies there without a trigger');
     if(o.sign)bad(w+': '+id+' is a sign: it stands there without a trigger');
     if(o.cargo)bad(w+': '+id+' is cargo: it lies there without a trigger');
     t.actions.push(Object.assign({kind:'spawn',where,object:id},placement(o)));}}
   if(t.every&&t.every<L.EveryMin&&!t.actions.every(a=>a.kind==='move'||a.kind==='back'))bad(w+'.every must be 0 or 10 to 3600');   // a lift may be called again after a second
   if(flag(x,'pick',w,false)){t.pick=true;if(t.actions.filter(a=>a.kind==='spawn').length<2)bad(w+': pick needs two things it places');if(!t.once)bad(w+': pick is for once: true');}
   j.triggers.push(t);}}
 const has1=(list,id)=>list.some(c=>c.id===id);
 const cp=(id,w)=>{if(!has1(j.checkpoints,id))bad(w+': checkpoint '+id+' does not exist');};
 const area=(id,w)=>{if(!has1(j.areas,id))bad(w+': area '+id+' does not exist');};
 const stage=(id,w)=>{if(!has1(j.stages,id))bad(w+': stage '+id+' does not exist');};
 if(j.objects.filter(o=>o.person).length>40)bad('at most 40 people');
 if(j.objects.filter(o=>o.camera).length>40)bad('objects: at most 40 cameras');
 if(j.objects.filter(o=>o.sign).length>100)bad('objects: at most 100 signs');
 if(j.objects.filter(o=>o.pick).length>300)bad('objects: at most 300 things to pick up');
 const crystals=(tint,count,w)=>{const l=crystalsOf(j,tint);if(!l.length)bad(w+': there are no '+(tint==='any'?'':tint+' ')+'crystals');if(!l.some(o=>o.back)&&count>l.length)bad(w+': there are only '+l.length+' crystals to collect');};
 const person=(id,answer,w)=>{const o=j.objects.find(k=>k.person&&k.id===id);if(!o)bad(w+': there is nobody called '+id);if(!o.talk.lines.length)bad(w+': '+id+' has nothing to say yet');if(answer>o.talk.answers.length)bad(w+': '+id+' takes no answer '+answer);};
 const walker=(id,w)=>{const o=j.objects.find(k=>k.person&&k.id===id);if(!o)bad(w+': there is nobody called '+id);if(!o.walks)bad(w+': '+id+' stays where they are');
  const b=bringOf(j,id),to=b?b.area:'';if(!getsThere(j,o,to))bad(w+': the way of '+id+(to?' never comes to '+to:' has no end'));};
 for(const st of j.stages)for(const o of st.objectives){const w='stage '+st.id;
  if(o.kind==='reach')for(const c of o.checkpoints)cp(c,w);
  if(o.kind==='follow'&&!j.route)bad(w+': follow needs a route');
  if(o.kind==='deliver'){if(o.to==='finish'){if(!j.finish)bad(w+': deliver to the finish needs a finish');}else cp(o.to,w);}
  if(o.kind==='survive'&&o.area)area(o.area,w);
  if(o.chase&&j.modes.includes('coop'))bad(w+': who catch each other play against each other: a race, not a convoy');
  if(o.crate)for(let n=1;n<=o.teams;++n)if(!j.areas.some(a=>a.side===n))bad(w+': crates to steal need a base for every side');
  if(o.kind==='points'&&!o.crate&&!o.chase&&!j.checkpoints.length&&!shoots(j)&&!crystalsOf(j,'any').length&&!j.areas.some(a=>a.capture)&&!j.triggers.some(t=>t.actions.some(a=>a.kind==='spawn'||a.kind==='boss_trap'||a.kind==='arena')))bad(w+': nothing gives points: add a capture zone, a checkpoint, crystals or enemies');
  if(o.kind==='hold'){area(o.area,w);if(o.players>j.teamMax)bad(w+': hold needs more players than the team may have');}
  if(o.kind==='talk')person(o.to,0,w);
  if(o.kind==='escort'&&!escorts(j).some(x=>x.id===o.to))bad(w+': '+o.to+' is nothing that goes along with somebody');
  if(o.kind==='bring'){if(o.area==='finish'){if(!j.finish)bad(w+': bring to the finish needs a finish');}else cp(o.area,w);walker(o.to,w);if(bringOf(j,o.to).area!==o.area)bad(w+': '+o.to+' can only be brought to one place');}
  if(o.kind==='collect')crystals(o.to,o.count,w);
  if(o.kind==='story')bad(w+': the story objective is for a story job');
  if(o.kind==='defeat'){let ok=false,spawn=false;
   for(const t of j.triggers)if(t.id===o.trigger)for(const a of t.actions){if(a.kind==='boss_trap'||a.kind==='arena')ok=true;if(a.kind==='spawn')spawn=true;}
   if(!ok&&!spawn)bad(w+': defeat names '+o.trigger+', which is not a trigger with a boss trap, an arena or a spawn');}}
 for(const t of j.triggers){const w='trigger '+t.id,k=t.when.kind;
  for(const c of [t.when,...(t.also||[])]){if(c.kind==='enter'||c.kind==='leave')area(c.ref,w);
   if(c.kind==='checkpoint')cp(c.ref,w);
   if(c.kind==='talk')person(c.ref,c.answer,w);
   if(c.kind==='arrived')walker(c.ref,w);
   if(c.kind==='picked'&&!j.objects.some(o=>o.pick&&o.id===c.ref))bad(w+': '+c.ref+' is nothing to pick up');
   if(c.kind==='crystals')crystals(c.ref,c.count,w);
   if(c.kind==='stage_start'||c.kind==='stage_end')stage(c.ref,w);}
  if(k==='near'&&!t.actions.some(a=>a.kind==='spawn'))bad(w+': near needs something it places');
  for(const c of [t.when,...(t.also||[])])if(c.kind==='cleared'){let spawn=false;if(c.ref===t.id)bad(w+': cleared names its own trigger');
   for(const x of j.triggers)if(x.id===c.ref)for(const a of x.actions)spawn=spawn||a.kind==='spawn';
   if(!spawn)bad(w+': cleared names '+c.ref+', which is not a trigger with a spawn');}
  for(const a of t.actions)if(a.kind==='stage')stage(a.stage,w);}
 adopt(j);if(j.objects.length>L.ObjectsMax)bad('objects: at most 1000');
 if(j.objects.filter(o=>o.vehicle).length>8)bad('objects: at most 8 vehicles');
 if(j.objects.filter(o=>o.weather).length>6)bad('objects: at most 6 of weather');
 if(j.objects.filter(o=>o.force).length>64)bad('objects: at most 64 forces');
 for(const o of j.objects)if(o.leads&&!j.objects.some(x=>x.id===o.leads&&x!==o&&x.force==='portal'))bad('object '+o.id+': it leads to '+o.leads+', which is no other portal');
 if(hasArms(j)&&j.objects.filter(o=>ARMS.includes(o.cargo)).length>60)bad('objects: at most 60 of arms and gear');
 j.format=formatOf(j);
 if(!j.id)j.id=localId(j);
 return j;}
// The parser's verdict on a document: {job} or {why}.
function parse(source){
 try{
  if(utf8len(source)>L.BytesMax)bad('a job is at most 64 KB');
  let v;try{v=JSON.parse(source);}catch(e){bad('not JSON ('+e.message+')');}
  return {job:parseValue(v)};
 }catch(e){if(e instanceof Bad)return {why:e.message};throw e;}}

// ---- The canonical form: mod/jobs.cpp write ----------------------------------------------------------------------------
function num(d){let s=(rnd(d/L.Quantum)*L.Quantum).toFixed(2);if(s.includes('.')){s=s.replace(/0+$/,'');if(s.endsWith('.'))s=s.slice(0,-1);}return s==='-0'?'0':s;}
const pt=p=>'['+num(p[0])+','+num(p[1])+','+num(p[2])+']';
const q=JSON.stringify;
function objectiveJson(o){
 switch(o.kind){
 case 'reach':return '{"reach":['+o.checkpoints.map(q).join(',')+'],"order":'+o.order+',"by":"'+(o.all?'all':'any')+'"}';
 case 'follow':return '{"follow":true}';
 case 'deliver':return '{"deliver":{"cases":'+o.cases+',"to":'+q(o.to)+(o.all?',"each":true':'')+(o.care?',"condition":'+o.care:'')+'}}';
 case 'defeat':return '{"defeat":'+q(o.trigger)+'}';
 case 'survive':return '{"survive":{"seconds":'+o.seconds+',"in":'+(o.area?q(o.area):'null')+'}}';
 case 'hold':return '{"hold":{"area":'+q(o.area)+',"players":'+o.players+',"seconds":'+o.seconds+'}}';
 case 'points':return '{"points":{"to":'+o.to+',"seconds":'+o.seconds+',"teams":'+o.teams+(o.factions?',"factions":true':'')+',"back":'+o.back+(o.crate?',"crate":'+o.crate:'')+(o.chase?',"catch":'+q(o.chase)+(o.hide?',"hide":true':'')+',"lead":'+o.lead:'')+'}}';
 case 'outlast':return '{"outlast":true}';
 case 'talk':return '{"talk":'+q(o.to)+'}';
 case 'escort':return '{"escort":'+q(o.to)+'}';
 case 'bring':return '{"bring":'+q(o.to)+',"to":'+q(o.area)+'}';
 case 'collect':return '{"collect":'+q(o.to)+',"count":'+o.count+'}';
 case 'story':return '{"story":true}';}
 return '{}';}
function whenJson(w){
 switch(w.kind){
 case 'enter':return '{"enter":'+q(w.ref)+'}';
 case 'leave':return '{"leave":'+q(w.ref)+'}';
 case 'checkpoint':return '{"checkpoint":'+q(w.ref)+'}';
 case 'stage_start':return '{"stage":'+q(w.ref)+',"at":"start"}';
 case 'stage_end':return '{"stage":'+q(w.ref)+',"at":"end"}';
 case 'after':return '{"after":'+w.seconds+',"since":"'+(w.sinceStage?'stage':'start')+'"}';
 case 'down':return '{"down":true}';
 case 'caught':return '{"caught":true}';
 case 'talk':return '{"talk":'+q(w.ref)+(w.answer?',"answer":'+w.answer:'')+'}';
 case 'near':return '{"near":'+w.metres+'}';
 case 'picked':return '{"picked":'+q(w.ref)+'}';
 case 'arrived':return '{"arrived":'+q(w.ref)+'}';
 case 'crystals':return '{"crystals":'+q(w.ref)+',"count":'+w.count+'}';
 case 'cases_below':return '{"cases_below":'+w.cases+'}';
 case 'cleared':return '{"cleared":'+q(w.ref)+(w.beaten?',"beaten":'+w.beaten:'')+'}';}
 return '{}';}
function actionJson(a){
 const k='"'+a.kind+'":';let p;
 switch(a.kind){
 case 'message':case 'succeed':case 'fail':p=q(a.text);break;
 case 'marker':p='{"at":'+pt(a.at)+',"seconds":'+a.seconds+'}';break;
 case 'rain':p='{"seconds":'+a.seconds+'}';break;
 case 'song':p=''+a.song;break;
 case 'light':p='{"to":'+q(a.light)+',"seconds":'+a.seconds+'}';break;
 case 'boss_trap':p='{"boss":'+q(a.boss)+',"at":'+pt(a.at)+'}';break;
 case 'mule_trap':p='{"count":'+a.count+',"at":'+pt(a.at)+'}';break;
 case 'arena':p='{"replay":'+a.replay+'}';break;
 case 'catcher':case 'alarm':case 'back':p='true';break;
 case 'mules_to':p='{"east":'+a.east+'}';break;
 case 'stage':p=q(a.stage);break;}
 return '{'+k+p+',"where":"'+a.where+'"}';}
const authorJson=a=>'{"key":'+q(a.key)+',"name":'+q(a.name)+'}';
const plainMachine=m=>!m||(!m.jets&&!m.wings&&!m.hover&&!m.train&&m.wheels===10);
const powered=j=>!!(j.powers&&(j.powers.leap||j.powers.glide||j.powers.size!==100||j.powers.giant||j.powers.strand||j.powers.shove||j.powers.tied||j.powers.pain));
const party=j=>!!(j.powers&&(j.powers.strand||j.powers.shove||j.powers.tied||j.powers.pain))||j.objects.some(o=>o.force==='portal'||(o.moves&&o.moves.path))||j.stages.some(s=>s.objectives.some(o=>o.chase));   // mod/jobs.cpp party
const hasArms=j=>j.objects.some(o=>ARMS.includes(o.cargo));
const led=o=>!!o&&!!o.options&&(o.options.lead==='ride'||o.options.lead==='boss');
const isWild=j=>powered(j)||!!j.tar||j.objects.some(led)||j.triggers.some(t=>t.actions.some(led))||j.stages.some(s=>s.objectives.some(o=>o.kind==='outlast'))||j.checkpoints.some(c=>c.gate)||j.objects.some(o=>o.force||!plainMachine(o.machine));   // mod/jobs.cpp wild: only such a job is of format 5
const shoots=j=>!!(j.pvp&&j.pvp.shoot);
const lights=j=>j.objects.some(o=>o.shine)||j.triggers.some(t=>t.actions.some(a=>a.kind==='light'));
const givenOf=j=>j.start.give.reduce((n,g)=>n+g.count,0),eachBrings=j=>j.stages.some(s=>s.objectives.some(o=>o.kind==='deliver'&&(o.all||o.care)));   // mod/jobs.cpp givenOf, eachBrings, careOf
const formatOf=j=>j.start.give.some(g=>g.item!=='resins')||eachBrings(j)||j.calm||(j.powers&&(j.powers.tied||j.powers.pain))||j.faction||j.after||j.stages.some(s=>s.objectives.some(o=>o.factions))?L.Format:party(j)?L.FormatParty:shoots(j)||lights(j)||j.objects.some(o=>o.moves||o.size)||j.areas.some(a=>a.side)||j.stages.some(s=>s.objectives.some(o=>o.crate))||j.objects.some(o=>o.person||o.camera||o.pick||o.sign)||j.falls||j.triggers.some(t=>t.actions.some(a=>a.kind==='back'))?L.FormatStory:isWild(j)||hasArms(j)?L.FormatWild:L.FormatPlain;   // mod/jobs.cpp formatOf
const machineJson=m=>plainMachine(m)?'':',"machine":{'+[m.jets?'"jets":'+m.jets:'',m.wings?'"wings":true':'',m.hover?'"hover":true':'',m.wheels!==10?'"wheels":'+m.wheels:'',m.train?'"train":'+m.train:'',m.changes?'"changes":true':''].filter(Boolean).join(',')+'}';
const namesJson=(o,rules)=>rules?'':(o.name?',"name":'+q(o.name):'')+(o.group?',"group":'+q(o.group):'');
const talkJson=t=>!t.lines.length&&!t.call?'':',"talk":{"lines":['+t.lines.map(q).join(',')+'],"answers":['+t.answers.map(q).join(',')+'],"call":'+q(t.call)+'}';
const walksJson=g=>!g?'':',"walks":{"as":'+q(g.as)+(g.as==='about'?',"within":'+g.within:g.as==='route'?',"path":'+q(g.path):'')+(g.pace!=='walk'?',"pace":'+q(g.pace):'')+(g.wait?',"wait":'+g.wait:'')+(g.told?',"told":true':'')+(g.answer?',"answer":'+g.answer:'')+(g.guides?',"guides":true':'')+'}';
const pickJson=(o,rules)=>'{"id":'+q(o.id)+',"asset":'+q(o.pick)+',"at":'+pt(o.at)+(o.lift!==11?',"lift":'+o.lift:'')+(o.back!==PICKS[o.pick][1]?',"back":'+o.back:'')+(o.tint?(o.worth!==5?',"worth":'+o.worth:'')+(o.tint!=='gold'?',"tint":'+q(o.tint):''):o.first?',"first":true':'')+namesJson(o,rules)+'}';
const signJson=(o,rules)=>'{"id":'+q(o.id)+',"asset":"sign","at":'+pt(o.at)+',"text":'+q(o.sign.text)+(o.lift!==25?',"lift":'+o.lift:'')+(o.sign.size!==5?',"size":'+o.sign.size:'')+(o.sign.tint!=='blue'?',"tint":'+q(o.sign.tint):'')+(o.sign.look!=='light'?',"look":'+q(o.sign.look):'')+(!o.sign.turns||o.sign.look==='arrow'?',"yaw":'+o.yaw:'')+namesJson(o,rules)+'}';
const objectJson=(o,rules)=>o.pick?pickJson(o,rules):o.sign?signJson(o,rules):o.camera?'{"id":'+q(o.id)+',"asset":"camera","at":'+pt(o.at)+',"yaw":'+o.yaw+(o.tilt?',"tilt":'+o.tilt:'')+',"seconds":'+o.seconds+(o.move==='nearer'?'':',"move":'+q(o.move))+(o.lens==='normal'?'':',"lens":'+q(o.lens))+(o.text?',"text":'+q(o.text):'')+namesJson(o,rules)+'}':o.person?'{"id":'+q(o.id)+',"asset":'+q(o.person)+',"at":'+pt(o.at)+',"yaw":'+o.yaw+(o.lift?',"lift":'+o.lift:'')+(o.pose?',"pose":'+q(o.pose):'')+(o.looks?'':',"looks":false')+(o.shine?',"shine":'+q(o.shine):'')+talkJson(o.talk)+walksJson(o.walks)+namesJson(o,rules)+'}':o.force?'{"id":'+q(o.id)+',"asset":'+q(o.force)+',"at":'+pt(o.at)+',"radius":'+o.radius+',"strength":'+o.strength+(FORCES[o.force][4]?',"yaw":'+o.yaw:'')+(FORCES[o.force][5]||(o.tilt&&o.force==='portal')?',"tilt":'+o.tilt:'')+(o.lift?',"lift":'+o.lift:'')+(o.leads?',"to":'+q(o.leads):'')+namesJson(o,rules)+'}':o.weather?'{"id":'+q(o.id)+',"asset":'+q(o.weather)+',"at":'+pt(o.at)+',"radius":'+o.radius+(rules?'':(o.name?',"name":'+q(o.name):'')+(o.group?',"group":'+q(o.group):''))+'}':o.cargo?'{"id":'+q(o.id)+',"asset":'+q(o.cargo)+',"at":'+pt(o.at)+(ARMS.includes(o.cargo)?(o.count!==1?',"count":'+o.count:'')+(o.back?',"back":'+o.back:''):'')+(rules?'':(o.name?',"name":'+q(o.name):'')+(o.group?',"group":'+q(o.group):''))+'}':o.structure||o.vehicle?'{"id":'+q(o.id)+',"asset":'+q(o.structure||o.vehicle)+',"at":'+pt(o.at)+',"yaw":'+o.yaw+(o.lift?',"lift":'+o.lift:'')+(o.tilt?',"tilt":'+o.tilt:'')+(o.size?',"size":'+o.size:'')+(o.shine?',"shine":'+q(o.shine):'')+movesJson(o.moves)+machineJson(o.machine)+(rules?'':(o.name?',"name":'+q(o.name):'')+(o.group?',"group":'+q(o.group):''))+'}':'{"id":'+q(o.id)+',"asset":'+q(o.spawn)+',"count":'+o.count+',"at":'+pt(o.at)+',"behaviour":"'+o.behaviour+'","spread":'+o.spread
  +(o.options&&Object.keys(o.options).length?',"options":'+JSON.stringify(o.options):'')
  +(rules?'':(o.name?',"name":'+q(o.name):'')+(o.group?',"group":'+q(o.group):''))+'}';
// Objects placed one after another, by the same games, are one action; an object placed again begins another.
function actionsJson(l){const out=[];
 for(let k=0;k<l.length;++k){const a=l[k];if(a.kind!=='spawn'&&a.kind!=='move'&&a.kind!=='show'){out.push(actionJson(a));continue;}
  const ids=[a.object];while(k+1<l.length&&l[k+1].kind===a.kind&&l[k+1].where===a.where&&!ids.includes(l[k+1].object))ids.push(l[++k].object);
  out.push((a.kind==='move'?'{"move":[':a.kind==='show'?'{"show":[':'{"place":[')+ids.map(q).join(',')+'],"where":"'+a.where+'"}');}
 return out.join(',');}
function write(given,rules,id){const j=clone(given);j.objects=j.objects||[];adopt(j);
 let o='{"format":'+(formatOf(j)>L.FormatPlain?formatOf(j):Math.min(j.format,L.FormatPlain));
 if(id)o+=',"id":'+q(j.id);
 if(!rules){o+=',"version":'+j.version+',"author":'+(j.author?authorJson(j.author):'null');
  o+=',"forked_from":'+(j.forkedFrom?'{"id":'+q(j.forkedFrom.id)+',"version":'+j.forkedFrom.version+',"author":'+authorJson(j.forkedFrom.author)+'}':'null');
  o+=',"name":'+q(j.name)+',"text":'+q(j.text);}
 o+=',"kind":"player","content":null,"modes":['+j.modes.map(q).join(',')+'],"team":{"min":'+j.teamMin+',"max":'+j.teamMax+'}';
 o+=',"start":{"at":'+pt(j.start.at)+(j.start.region?',"region":'+j.start.region:'')+',"radius":'+j.start.radius+',"cases":'+j.start.cases+',"give":['
  +j.start.give.map(g=>'{"item":'+q(g.item)+',"count":'+g.count+'}').join(',')+'],"countdown":'+j.start.countdown+'}';
 o+=',"route":'+(j.route?'{"points":'+q(j.route.points)+',"width":'+j.route.width+',"must_follow":'+j.route.mustFollow+',"grace":'+j.route.grace+'}':'null');
 o+=',"paths":['+j.paths.map(x=>'{"id":'+q(x.id)+',"points":'+q(x.points)+',"mode":"'+x.mode+'"}').join(',')+']';
 o+=',"checkpoints":['+j.checkpoints.map(c=>'{"id":'+q(c.id)+',"at":'+pt(c.at)+',"radius":'+c.radius+',"name":'+q(c.name)+(c.gate?',"gate":{"yaw":'+c.gate.yaw+',"tilt":'+c.gate.tilt+',"up":'+c.gate.up+'}':'')+'}').join(',');
 o+='],"areas":['+j.areas.map(a=>a.circle?'{"id":'+q(a.id)+',"circle":{"at":'+pt(a.at)+',"radius":'+a.radius+'}'+(a.capture?',"capture":true':'')+(a.side?',"side":'+a.side:'')+'}'
  :'{"id":'+q(a.id)+',"polygon":['+a.corners.map(k=>'['+num(k[0])+','+num(k[1])+']').join(',')+'],"y":'+(a.band?'['+num(a.low)+','+num(a.high)+']':'null')+(a.capture?',"capture":true':'')+(a.side?',"side":'+a.side:'')+'}').join(',');
 o+='],"objects":['+j.objects.map(x=>objectJson(x,rules)).join(',');
 o+='],"stages":['+j.stages.map(s=>'{"id":'+q(s.id)+',"any":'+s.any+',"objectives":['+s.objectives.map(objectiveJson).join(',')+']}').join(',');
 o+='],"finish":'+(j.finish?'{"at":'+pt(j.finish.at)+',"radius":'+j.finish.radius+'}':'null');
 o+=',"restrictions":['+j.restrictions.map(r=>'{"rule":"'+r.rule+'","on":"'+r.on+'","who":"'+(r.team?'team':'each')+'"'
  +(r.rule==='time_limit'?',"seconds":'+r.seconds:'')+(r.rule==='min_cases'?',"cases":'+r.cases:'')+(r.on==='penalty'?',"penalty":'+r.penalty:'')+'}').join(',');
 o+='],"triggers":['+j.triggers.map(t=>'{"id":'+q(t.id)+',"when":'+whenJson(t.when)+(t.also&&t.also.length?',"also":['+t.also.map(whenJson).join(',')+']':'')+',"who":"'+t.who+'","once":'+t.once+',"every":'+t.every+(t.pick?',"pick":true':'')+',"do":['
  +actionsJson(t.actions)+']}').join(',');
 o+='],"pvp":';
 if(!j.pvp)o+='null';else{o+='{"actions":[';if(j.pvp.shove)o+='"shove"';if(j.pvp.battery)o+=(j.pvp.shove?',':'')+'"battery"';if(j.pvp.shoot)o+=(j.pvp.shove||j.pvp.battery?',':'')+'"shoot"';o+='],"friendly_fire":false}';}
 if(j.falls)o+=',"falls":'+j.falls;
 if(j.calm)o+=',"calm":true';
 if(j.faction)o+=',"faction":"'+j.faction+'"';
 if(j.after)o+=',"after":"'+j.after+'"';
 if(j.tar)o+=',"tar":{"from":'+j.tar.from+',"to":'+j.tar.to+',"rise":'+j.tar.rise+',"wait":'+j.tar.wait+(j.tar.ground?',"ground":true':'')+(j.tar.spread?',"spread":'+j.tar.spread:'')+'}';
 if(powered(j))o+=',"powers":{"leap":'+j.powers.leap+',"again":'+j.powers.again+',"glide":'+j.powers.glide+(j.powers.size!==100?',"size":'+j.powers.size:'')+(j.powers.giant?',"giant":'+j.powers.giant:'')+(j.powers.strand?',"strand":'+j.powers.strand:'')+(j.powers.shove?',"shove":'+j.powers.shove:'')+(j.powers.tied?',"tied":'+j.powers.tied:'')+(j.powers.pain?',"pain":'+j.powers.pain:'')+'}';
 return o+'}';}
const canonical=j=>write(j,false,true);
const rulesText=j=>write(j,true,true);
function localId(j){return 'local-'+crc32(bytesOf(write(j,true,false))).toString(16).padStart(8,'0');}
const bytesOf=s=>{const b=[];for(const x of s){const c=x.codePointAt(0);if(c<0x80)b.push(c);else if(c<0x800)b.push(0xc0|c>>6,0x80|c&63);else if(c<0x10000)b.push(0xe0|c>>12,0x80|c>>6&63,0x80|c&63);else b.push(0xf0|c>>18,0x80|c>>12&63,0x80|c>>6&63,0x80|c&63);}return b;};   // UTF-8
function textOf(b){   // UTF-8 back to text; null when it is none
 let s='';for(let i=0;i<b.length;){const c=b[i++],more=c<0x80?0:c>=0xc2&&c<0xe0?1:c>=0xe0&&c<0xf0?2:c>=0xf0&&c<0xf5?3:-1;if(more<0||i+more>b.length)return null;
  let v=more?c&(63>>more):c;for(let k=0;k<more;++k){const d=b[i++];if((d&0xc0)!==0x80)return null;v=v<<6|d&63;}
  if((more===2&&v<0x800)||(more===3&&(v<0x10000||v>0x10ffff))||(v>=0xd800&&v<=0xdfff))return null;s+=String.fromCodePoint(v);}
 return s;}

// ---- Strings: mod/route.cpp base32, crc32, DSR1; mod/jobs.cpp DSJ1 -------------------------------------------------------
const ALPHA='0123456789ABCDEFGHJKMNPQRSTVWXYZ';
const CRC=(()=>{const t=[];for(let i=0;i<256;++i){let c=i;for(let k=0;k<8;++k)c=c&1?0xEDB88320^(c>>>1):c>>>1;t.push(c>>>0);}return t;})();
function crc32(b){let c=0xffffffff;for(const x of b)c=CRC[(c^x)&255]^(c>>>8);return (c^0xffffffff)>>>0;}
function base32(bytes){let out='',acc=0,bits=0,n=0;const put=v=>{if(n&&n%5===0)out+='-';out+=ALPHA[v&31];++n;};
 for(const c of bytes){acc=(acc<<8)|c;bits+=8;while(bits>=5){put(acc>>>(bits-5));bits-=5;}acc&=(1<<bits)-1;}
 if(bits)put(acc<<(5-bits));return out;}
function unbase32(s){const out=[];let acc=0,bits=0;
 for(const ch of s){if(ch==='-'||ch===' ')continue;let c=ch>='a'&&ch<='z'?ch.toUpperCase():ch;if(c==='I'||c==='L')c='1';else if(c==='O')c='0';
  const at=c.length===1?ALPHA.indexOf(c):-1;if(at<0)return null;acc=(acc<<5)|at;bits+=5;
  if(bits>=8){out.push((acc>>>(bits-8))&255);bits-=8;acc&=(1<<bits)-1;}}
 if(bits>=5||acc)return null;return out;}
function zig(v,out){let z=v<0?(-(v+1))*2+1:v*2;do{let c=z%128;z=Math.floor(z/128);if(z)c|=128;out.push(c);}while(z);}
const u32=(v,out)=>{for(let i=0;i<4;++i)out.push((v>>>(8*i))&255);};
// A route's points ([x, y, z], ground x and z) as a DSR1 string with the default rules, as the job parser stores a route.
function dsr1Encode(points,name){
 name=name||'Job';
 if(points.length<2||points.length>L.RoutePointsMax)throw new Bad('a route has 2 to 300 points');
 for(const p of points){if(!p.every(Number.isFinite))throw new Bad('a point is not a number');
  if(Math.abs(p[0]-points[0][0])>L.RouteReachMax||Math.abs(p[1]-points[0][1])>L.RouteReachMax||Math.abs(p[2]-points[0][2])>L.RouteReachMax)throw new Bad('a point is more than 100 km from the start');
  if(p.some(c=>Math.abs(c)>2e8))throw new Bad('a point is out of the world');}
 const called=bytesOf(name),w=[1,0,10,10,10,5,0,0,0,called.length,...called,0];
 const sx=rnd(points[0][0]/0.1),sy=rnd(points[0][1]/0.1),sz=rnd(points[0][2]/0.1);
 u32(sx>>>0,w);u32(sy>>>0,w);u32(sz>>>0,w);
 const ox=sx/10,oy=sy/10,oz=sz/10,cells=[[0,0,0]];
 for(let i=1;i<points.length;++i){const c=[rnd((points[i][0]-ox)/0.25),rnd((points[i][2]-oz)/0.25),rnd((points[i][1]-oy)/0.5)],l=cells[cells.length-1];
  if(c[0]!==l[0]||c[1]!==l[1]||c[2]!==l[2])cells.push(c);}
 if(cells.length<2)throw new Bad('a route has 2 to 300 points');
 w.push(cells.length&255,(cells.length>>8)&255);
 for(let i=1;i<cells.length;++i)for(let k=0;k<3;++k)zig(cells[i][k]-cells[i-1][k],w);
 u32(crc32(w),w);
 if(w.length>L.RouteBytesMax)throw new Bad('the route is too long to share: record it in parts');
 return 'DSR1-'+base32(w);}
function dsr1Decode(str){
 const damaged='This challenge is incomplete. Ask for the whole string again.',no=why=>({why});
 const s=str.replace(/^[ \t\r\n]+|[ \t\r\n]+$/g,''),up=s.slice(0,5).toUpperCase();
 if(up==='DST1-')return no('That is the track of a result, not a challenge.');
 if(up!=='DSR1-')return no('That is not a challenge string (it starts with DSR1-).');
 if(s.length>8+L.RouteBytesMax*2)return no('That challenge string is too long.');
 const b=unbase32(s.slice(5));if(!b||b.length<5||b.length>L.RouteBytesMax)return no(damaged);
 const n=b.length,sum=(b[n-4]|b[n-3]<<8|b[n-2]<<16|b[n-1]<<24)>>>0;if(crc32(b.slice(0,n-4))!==sum)return no(damaged);
 let at=0,badRead=false;
 const u8=()=>{if(at>=n){badRead=true;return 0;}return b[at++];};
 const u16=()=>{const lo=u8();return lo|(u8()<<8);};
 const i32=()=>{let v=0;for(let i=0;i<4;++i)v|=u8()<<(8*i);return v;};
 const txt=()=>{const len=u8();if(at+len>n){badRead=true;return '';}const t=textOf(b.slice(at,at+len));at+=len;if(t===null){badRead=true;return '';}return t;};
 const vari=()=>{let z=0;for(let i=0;i<4;++i){const c=u8();if(badRead)return 0;z+=(c&127)*Math.pow(2,7*i);if(!(c&128)){if(i&&!c)badRead=true;return z;}}badRead=true;return 0;};
 const zg=()=>{const z=vari();return z%2?-Math.floor(z/2)-1:Math.floor(z/2);};
 const version=u8(),flags=u8();if(badRead)return no(damaged);
 if(version!==1)return no('That challenge is from a newer version of the mod (format '+version+').');
 if(flags&~1)return no('That challenge asks for a rule this version does not know.');
 const r={width:u8(),startRadius:u8(),finishRadius:u8(),grace:u8(),minCases:u8(),timeLimit:u16()};r.name=txt();r.author=txt();
 const sx=i32(),sy=i32(),sz=i32(),count=u16();if(badRead)return no(damaged);
 if(count<2||count>L.RoutePointsMax)return no('A route has 2 to 300 points.');
 const ox=sx/10,oy=sy/10,oz=sz/10,points=[[ox,oy,oz]];let cx=0,cz=0,cy=0;
 for(let i=1;i<count;++i){const dx=zg(),dz=zg(),dy=zg();if(badRead)return no(damaged);
  if(!dx&&!dz&&!dy)return no('Two points of that route are the same.');cx+=dx;cz+=dz;cy+=dy;points.push([ox+cx*0.25,oy+cy*0.5,oz+cz*0.25]);}
 if(at+4!==n)return no(damaged);
 let why='';
 if(!nameText(r.name,32,false))why='the name is 1 to 32 characters that show, no space at either end';
 else if(!nameText(r.author,24,true))why="the author's name is at most 24 characters that show, no space at either end";
 else if(r.width<L.WidthMin||r.width>L.WidthMax)why='the corridor is 2 to 100 m wide';
 else if(r.startRadius<2||r.startRadius>50||r.finishRadius<2||r.finishRadius>50)why='the start and finish zones have a radius of 2 to 50 m';
 else if(r.grace>L.GraceMax)why='the grace is at most 60 s';
 else if(r.minCases>L.CasesMax)why='at most 40 cases';
 else if(r.timeLimit>L.SecondsMax)why='the time limit is at most 12 hours';
 else for(const p of points){if(Math.abs(p[0]-points[0][0])>L.RouteReachMax||Math.abs(p[1]-points[0][1])>L.RouteReachMax||Math.abs(p[2]-points[0][2])>L.RouteReachMax){why='a point is more than 100 km from the start';break;}
  if(p.some(c=>Math.abs(c)>2e8)){why='a point is out of the world';break;}}
 if(why)return no('That challenge is not valid: '+why+'.');
 return {points,name:r.name};}
// The LZ77 of mod/jobs.cpp compress, token for token.
function compress(bytes){
 const n=bytes.length,out=[],head=new Int32Array(1<<14).fill(-1),prev=new Int32Array(n).fill(-1);let lit=0,i=0;
 const flush=end=>{while(lit<end){const k=Math.min(128,end-lit);out.push(k-1);for(let m=0;m<k;++m)out.push(bytes[lit+m]);lit+=k;}};
 const hash=p=>((bytes[p]<<6)^(bytes[p+1]<<3)^bytes[p+2])&((1<<14)-1);
 const insert=p=>{if(p+2<n){const h=hash(p);prev[p]=head[h];head[h]=p;}};
 while(i<n){let best=0,dist=0;
  if(i+2<n){let c=head[hash(i)],tries=64;
   while(c>=0&&tries-->0&&i-c<=65535){let l=0;while(l<130&&i+l<n&&bytes[c+l]===bytes[i+l])++l;if(l>best){best=l;dist=i-c;}c=prev[c];}}
  if(best>=3){flush(i);out.push(128|(best-3),dist&255,dist>>8);for(let k=0;k<best;++k)insert(i+k);i+=best;lit=i;}
  else{insert(i);++i;}}
 flush(n);return out;}
function decompress(z,most){
 const out=[];let i=0;
 while(i<z.length){const c=z[i++];
  if(c<128){const k=c+1;if(i+k>z.length||out.length+k>most)return null;for(let m=0;m<k;++m)out.push(z[i+m]);i+=k;}
  else{if(i+2>z.length)return null;const l=(c&127)+3,d=z[i]|z[i+1]<<8;i+=2;if(!d||d>out.length||out.length+l>most)return null;for(let k=0;k<l;++k)out.push(out[out.length-d]);}}
 return out;}
function encodePaste(job){const z=compress(bytesOf(canonical(job))),b=[];u32(crc32(z),b);return 'DSJ1-'+base32(b.concat(z));}
function decodePaste(str){
 const damaged='This job string is incomplete. Ask for the whole string again.',t=str.replace(/[ \n\r\t]/g,'');
 if(t.length<5||(t.slice(0,5)!=='DSJ1-'&&t.slice(0,5)!=='dsj1-'))return {why:'not a job string (DSJ1-...)'};
 const b=unbase32(t.slice(5));if(!b||b.length<5)return {why:damaged};
 const c=(b[0]|b[1]<<8|b[2]<<16|b[3]<<24)>>>0,z=b.slice(4);
 if(crc32(z)!==c)return {why:damaged};
 const json=decompress(z,L.BytesMax);if(!json)return {why:damaged};
 const text2=textOf(json);return text2===null?{why:damaged}:parse(text2);}
)JS"
R"JS(
// ---- The draft: the editing operations ----------------------------------------------------------------------------------
// The tier of the highest action (jobs.cpp tier), and what a server's policy says to it (jobs.cpp allowed).
const TIERS=['message','weather','enemies','boss'];
function tierOf(j){let t=0;
 for(const g of j.triggers)for(const a of g.actions){let x=0;
  if(a.kind==='rain')x=1;
  else if(a.kind==='alarm'||a.kind==='mules_to'||a.kind==='mule_trap')x=2;
  else if(a.kind==='boss_trap'||a.kind==='arena'||a.kind==='catcher')x=3;
  else if(a.kind==='spawn')x=findKind(a.spawn).boss?3:2;
  if(x>t)t=x;}
 return TIERS[t];}
const writesSave=j=>j.triggers.some(g=>g.actions.some(a=>a.kind==='catcher'));
const usesFallback=j=>j.triggers.some(g=>g.actions.some(a=>a.kind==='arena'));
// policy: the server's {jobs, job_actions, job_saves, job_fallback}; '' when the server would take the job.
function policyProblem(j,p){
 if(!p)return '';
 if(p.jobs==='nobody')return 'publishing is restricted by jobs policy';
 if(TIERS.indexOf(tierOf(j))>(TIERS.indexOf(p.job_actions)<0?99:TIERS.indexOf(p.job_actions)))return "job exceeds this server's job_actions tier";
 if(writesSave(j)&&p.job_saves!=='on')return 'job writes saves; job_saves is off';
 if(usesFallback(j)&&p.job_fallback!=='on')return 'temporary private-room replay fallback is off (job_fallback)';
 return '';}
function blank(){return {format:L.FormatPlain,id:'',version:1,author:null,forkedFrom:null,name:'New job',text:'',modes:['coop','race'],pvp:null,teamMin:1,teamMax:8,
 start:{at:[0,0,0],radius:10,cases:0,give:[],countdown:true},route:null,paths:[],checkpoints:[],areas:[],objects:[],stages:[],finish:null,restrictions:[],triggers:[]};}
const allIds=j=>[...j.paths,...j.checkpoints,...j.areas,...j.objects,...j.stages,...j.triggers].map(x=>x.id);
function freshId(j,prefix){const used=new Set(allIds(j));for(let n=1;;++n)if(!used.has(prefix+n))return prefix+n;}
// The draft's document as the parser reads it ({job}), or why it does not read ({why}).
function check(j){const f=clone(j);if(!f.id||f.id.startsWith('local-'))f.id='local-00000000';return parse(canonical(f));}
// The document to write, copy or upload: the draft checked, with the local id of its rules when it has no other.
function document(j){const r=check(j);if(r.why)return r;if(!j.id||j.id.startsWith('local-'))r.job.id=localId(r.job);return {job:r.job,text:canonical(r.job)};}
// ---- Polygons ---------------------------------------------------------------------------------------------------------
function polygonArea(c){let s=0;for(let i=0;i<c.length;++i){const a=c[i],b=c[(i+1)%c.length];s+=a[0]*b[1]-b[0]*a[1];}return s/2;}
const orient=(a,b,c)=>Math.sign((b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0]));
const onSeg=(a,b,c)=>Math.min(a[0],b[0])<=c[0]&&c[0]<=Math.max(a[0],b[0])&&Math.min(a[1],b[1])<=c[1]&&c[1]<=Math.max(a[1],b[1]);
function segmentsCross(a,b,c,d){const o1=orient(a,b,c),o2=orient(a,b,d),o3=orient(c,d,a),o4=orient(c,d,b);
 if(o1!==o2&&o3!==o4)return true;
 return (o1===0&&onSeg(a,b,c))||(o2===0&&onSeg(a,b,d))||(o3===0&&onSeg(c,d,a))||(o4===0&&onSeg(c,d,b));}
// errors: the polygon cannot be an area; warnings: it can, but a runner's zone would be odd.
function polygonProblems(c){
 const errors=[],warnings=[];
 if(c.length<L.CornersMin)errors.push('a polygon needs at least 3 corners');
 if(c.length>L.CornersMax)errors.push('a polygon has at most 32 corners');
 for(let i=0;i<c.length;++i){const a=c[i],b=c[(i+1)%c.length];if(c.length>1&&a[0]===b[0]&&a[1]===b[1]){errors.push('two corners in a row are at the same place');break;}}
 if(c.length>=3&&!errors.length&&c.every(k=>Math.abs((c[1][0]-c[0][0])*(k[1]-c[0][1])-(c[1][1]-c[0][1])*(k[0]-c[0][0]))<1))errors.push('the polygon has no area (its corners are in a line)');
 if(!errors.length){const n=c.length;let crossing=false;
  for(let i=0;i<n&&!crossing;++i)for(let k=i+1;k<n&&!crossing;++k){
   if(k===i+1||(i===0&&k===n-1))continue;
   if(segmentsCross(c[i],c[(i+1)%n],c[k],c[(k+1)%n]))crossing=true;}
  if(crossing)warnings.push('the polygon crosses itself: the zone is the even-odd fill');}
 return {errors,warnings};}
function inPolygon(c,x,z){let inside=false;for(let i=0,k=c.length-1;i<c.length;k=i++){const a=c[i],b=c[k];
 if((a[1]>z)!==(b[1]>z)&&x<(b[0]-a[0])*(z-a[1])/(b[1]-a[1])+a[0])inside=!inside;}return inside;}
// Takes out what points at nothing (after an item went): objectives, stages, triggers and actions, the corridor rule without a route.
// Says what it took out.
function prune(j){
 const went=[],say=t=>{if(!went.includes(t))went.push(t);};
 const cp=id=>j.checkpoints.some(c=>c.id===id),ar=id=>j.areas.some(a=>a.id===id),st=id=>j.stages.some(s=>s.id===id),tr=id=>j.triggers.some(t=>t.id===id);
 const says=(id,answer)=>{const o=j.objects.find(k=>k.person&&k.id===id);return !!o&&o.talk.lines.length>0&&answer<=o.talk.answers.length;};
 const walks=id=>j.objects.some(k=>k.person&&k.id===id&&k.walks);
 for(const o of j.objects)if(o.walks){const g=o.walks;if(!o.talk.lines.length){g.told=g.guides=false;g.answer=0;if(g.as==='along')delete o.walks;}else if(g.answer>o.talk.answers.length)g.answer=0;}
 for(let again=true;again;){again=false;
  if(!j.route&&j.restrictions.some(r=>r.rule==='corridor')){j.restrictions=j.restrictions.filter(r=>r.rule!=='corridor');say('the corridor rule');again=true;}
  for(const s of j.stages){const n=s.objectives.length;
   s.objectives=s.objectives.filter(o=>{
    if(o.kind==='reach'){o.checkpoints=o.checkpoints.filter(cp);return o.checkpoints.length>0;}
    if(o.kind==='follow')return !!j.route;
    if(o.kind==='deliver')return o.to==='finish'?!!j.finish:cp(o.to);
    if(o.kind==='survive'){if(o.area&&!ar(o.area))o.area='';return true;}
    if(o.kind==='hold')return ar(o.area);
    if(o.kind==='defeat')return tr(o.trigger);
    if(o.kind==='talk')return says(o.to,0);
    if(o.kind==='escort')return escorts(j).some(x=>x.id===o.to);
    if(o.kind==='bring')return walks(o.to)&&!!placeOf(j,o.area);
    if(o.kind==='collect'){const l=crystalsOf(j,o.to);if(!l.some(k=>k.back)&&o.count>=l.length)o.count=0;return l.length>0;}
    return true;});
   if(s.objectives.length!==n){say('objectives of stage '+s.id);again=true;}}
  const empty=j.stages.filter(s=>!s.objectives.length);
  if(empty.length){j.stages=j.stages.filter(s=>s.objectives.length);empty.forEach(s=>say('stage '+s.id));again=true;}
  for(const t of j.triggers.slice()){const n=t.actions.length;
   t.actions=t.actions.filter(a=>(a.kind!=='stage'||st(a.stage))&&(a.kind!=='move'||j.objects.some(o=>o.id===a.object&&o.moves))&&(a.kind!=='show'||j.objects.some(o=>o.id===a.object&&o.camera)));
   if(t.actions.length!==n)say('actions of trigger '+t.id);
   const lost=w=>((w.kind==='enter'||w.kind==='leave')&&!ar(w.ref))||(w.kind==='checkpoint'&&!cp(w.ref))||((w.kind==='stage_start'||w.kind==='stage_end')&&!st(w.ref))
    ||(w.kind==='talk'&&!says(w.ref,w.answer))||(w.kind==='arrived'&&!walks(w.ref))||(w.kind==='picked'&&!j.objects.some(o=>o.pick&&o.id===w.ref))||(w.kind==='crystals'&&!crystalsOf(j,w.ref).length)||(w.kind==='cleared'&&!j.triggers.some(x=>x.id===w.ref&&x.actions.some(a=>a.kind==='spawn')));
   if(t.also){t.also=t.also.filter(w=>!lost(w));if(lost(t.when)&&t.also.length)t.when=t.also.shift();if(!t.also.length)delete t.also;}
   if(t.pick&&t.actions.filter(a=>a.kind==='spawn').length<2)delete t.pick;
   const dead=!t.actions.length||lost(t.when);
   if(dead){j.triggers.splice(j.triggers.indexOf(t),1);say('trigger '+t.id);again=true;}}}
 return went;}
// ---- Draft -------------------------------------------------------------------------------------------------------------
// One job being edited. Every operation is atomic: an error leaves the job as it was; a change can be undone.
class Draft{
 constructor(job){this.job=job||blank();this.history=[];this.polygon=null;this.routePending=[];}
 edit(fn){const copy=clone(this.job),r=fn(copy)||{};if(r.error)return r;
  // An object goes with the last action that placed it; one that nothing placed before stays.
  const placed=j=>new Set(j.triggers.flatMap(t=>t.actions.map(x=>x.kind==='spawn'&&x.object||''))),before=placed(this.job),now=placed(copy);
  copy.objects=copy.objects.filter(o=>!(before.has(o.id)&&!now.has(o.id)));adopt(copy);
  this.history.push(JSON.stringify(this.job));if(this.history.length>64)this.history.shift();this.job=copy;return r;}
 undo(){if(!this.history.length)return false;this.job=JSON.parse(this.history.pop());return true;}
 addCheckpoint(x,y,z,radius,name){return this.edit(j=>{if(j.checkpoints.length>=L.CheckpointsMax)return {error:'at most 200 checkpoints'};
  const id=freshId(j,'c');j.checkpoints.push({id,at:[x,y,z],radius:radius||10,name:name||('CP '+(j.checkpoints.length+1))});return {id};});}
 setStart(x,y,z){return this.edit(j=>{j.start.at=[x,y,z];});}
 setFinish(x,y,z){return this.edit(j=>{j.finish={at:[x,y,z],radius:j.finish?j.finish.radius:10};});}
 // A route needs two points: the first waits in routePending.
 addRoutePoint(x,y,z){
  if(!this.job.route){const pts=(this.routePending||[]).concat([[x,y,z]]);
   if(pts.length<2){this.routePending=pts;return {};}
   const r=this.edit(j=>setRoute(j,pts));if(!r.error)this.routePending=[];return r;}
  return this.edit(j=>{const pts=j.route.decoded.slice();if(pts.length>=L.RoutePointsMax)return {error:'a route has at most 300 points'};pts.push([x,y,z]);return setRoute(j,pts);});}
 removeRoutePoint(){
  if(!this.job.route){if(this.routePending&&this.routePending.length){this.routePending.pop();return {};}return {error:'the route has no points'};}
  return this.edit(j=>{const pts=j.route.decoded.slice(0,-1);if(pts.length<2){j.route=null;return {removed:prune(j)};}return setRoute(j,pts);});}
 clearRoute(){this.routePending=[];return this.edit(j=>{j.route=null;return {removed:prune(j)};});}
 addCircle(x,y,z,radius){return this.edit(j=>{if(j.areas.length>=L.AreasMax)return {error:'at most 64 areas'};
  const id=freshId(j,'a');j.areas.push({id,circle:true,at:[x,y,z],radius:radius||40,corners:[],band:false,low:0,high:0});return {id};});}
 startPolygon(){this.polygon=[];}
 addCorner(x,z){if(!this.polygon)this.polygon=[];if(this.polygon.length>=L.CornersMax)return {error:'a polygon has at most 32 corners'};this.polygon.push([x,z]);return {};}
 removeCorner(){if(this.polygon&&this.polygon.length)this.polygon.pop();}
 cancelPolygon(){this.polygon=null;}
 finishPolygon(low,high){
  const c=this.polygon||[],p=polygonProblems(c);if(p.errors.length)return {error:p.errors[0]};
  const band=low!==null&&low!==undefined&&high!==null&&high!==undefined&&!(Number.isNaN(low)||Number.isNaN(high));
  if(band&&!(high>low))return {error:'the height band: high must be above low'};
  const r=this.edit(j=>{if(j.areas.length>=L.AreasMax)return {error:'at most 64 areas'};
   const id=freshId(j,'a');j.areas.push({id,circle:false,at:[0,0,0],radius:10,corners:c.map(k=>k.slice()),band,low:band?low:0,high:band?high:0});return {id,warnings:p.warnings};});
  if(!r.error)this.polygon=null;return r;}
 // What mentions an id: the places an item cannot be deleted from without breaking a reference.
 references(id){const j=this.job,out=[];
  for(const s of j.stages)for(const o of s.objectives){
   if(o.kind==='reach'&&o.checkpoints.includes(id))out.push('stage '+s.id+' reaches it');
   if(o.kind==='deliver'&&o.to===id)out.push('stage '+s.id+' delivers to it');
   if((o.kind==='survive'||o.kind==='hold')&&o.area===id)out.push('stage '+s.id+' uses it');
   if(o.kind==='defeat'&&o.trigger===id)out.push('stage '+s.id+' defeats it');}
  for(const t of j.triggers){if(t.when.ref===id)out.push('trigger '+t.id+' fires on it');
   for(const a of t.actions)if(a.kind==='stage'&&a.stage===id)out.push('trigger '+t.id+' jumps to it');}
  return out;}
 // Deletes a checkpoint, area, stage or trigger and what cannot stand without it; says what went.
 remove(kind,id){return this.edit(j=>{
  const list={checkpoint:j.checkpoints,area:j.areas,stage:j.stages,trigger:j.triggers,person:j.objects,camera:j.objects,pick:j.objects,sign:j.objects}[kind];if(!list)return {error:'unknown item'};
  const at=list.findIndex(x=>x.id===id);if(at<0)return {error:'no such item'};list.splice(at,1);return {removed:prune(j)};});}
 clearFinish(){return this.edit(j=>{j.finish=null;return {removed:prune(j)};});}
 move(kind,id,x,z,index){return this.edit(j=>{
  if(kind==='start'){j.start.at=[x,j.start.at[1],z];return {};}
  if(kind==='finish'&&j.finish){j.finish.at=[x,j.finish.at[1],z];return {};}
  if(kind==='checkpoint'){const c=j.checkpoints.find(k=>k.id===id);if(!c)return {error:'no such checkpoint'};c.at=[x,c.at[1],z];return {};}
  if(kind==='circle'){const a=j.areas.find(k=>k.id===id);if(!a||!a.circle)return {error:'no such circle'};a.at=[x,a.at[1],z];return {};}
  if(kind==='corner'){const a=j.areas.find(k=>k.id===id);if(!a||a.circle||!a.corners[index])return {error:'no such corner'};a.corners[index]=[x,z];return {};}
  if(kind==='route'){if(!j.route||!j.route.decoded[index])return {error:'no such route point'};const pts=j.route.decoded.map(p=>p.slice());pts[index]=[x,pts[index][1],z];return setRoute(j,pts);}
  if(kind==='person'||kind==='camera'||kind==='pick'||kind==='sign'){const o=j.objects.find(k=>k[kind]&&k.id===id);if(!o)return {error:kind==='person'?'nobody of that name':kind==='camera'?'no such camera':kind==='sign'?'no such sign':'nothing like that to pick up'};o.at=[x,o.at[1],z];return {};}
  if(kind==='trap'){const t=j.triggers.find(k=>k.id===id);const a=t&&t.actions[index];if(!a||!a.at)return {error:'no such place'};a.at=[x,a.at[1],z];return {};}
  return {error:'unknown item'};});}
 // The stage Strandbox derives: reach every checkpoint in order, then follow the route.
 deriveStage(){return this.edit(j=>{const o=[];
  if(j.checkpoints.length)o.push({kind:'reach',checkpoints:j.checkpoints.map(c=>c.id),order:true,all:false});
  if(j.route)o.push({kind:'follow'});
  if(!o.length)return {error:'nothing to reach: place a checkpoint or draw a route'};
  const at=j.stages.findIndex(s=>s.id==='s1');
  if(at>=0)j.stages[at]={id:'s1',any:false,objectives:o};
  else if(!j.stages.length)j.stages.push({id:freshId(j,'s'),any:false,objectives:o});
  else return {error:'the job has stages of its own: edit them'};
  return {};});}
 removeObjective(stageId,i){return this.edit(j=>{const s=j.stages.find(x=>x.id===stageId);if(!s||!s.objectives[i])return {error:'no such objective'};s.objectives.splice(i,1);return {removed:prune(j)};});}
 removeAction(triggerId,i){return this.edit(j=>{const t=j.triggers.find(x=>x.id===triggerId);if(!t||!t.actions[i])return {error:'no such action'};t.actions.splice(i,1);return {removed:prune(j)};});}
 setRoutePoints(points){return this.edit(j=>setRoute(j,points));}
 // A copy that is the player's own: no id, the original named as its source.
 fork(){return this.edit(j=>{if(!j.author||!j.id||j.id.startsWith('local-'))return {error:'only a published job can be forked'};
  j.forkedFrom={id:j.id,version:j.version,author:j.author};j.id='';j.version=1;j.author=null;return {};});}
}
function setRoute(j,pts){try{const text=dsr1Encode(pts,'Job'),d=dsr1Decode(text);
 j.route={points:text,decoded:d.points,width:j.route?j.route.width:10,mustFollow:j.route?j.route.mustFollow:true,grace:j.route?j.route.grace:5};return {};}
 catch(e){if(e instanceof Bad)return {error:e.message};throw e;}}
// ---- The map's view: world metres (x east, z north) and screen pixels ------------------------------------------------------
class View{
 constructor(width,height){this.width=width;this.height=height;this.cx=0;this.cz=0;this.scale=1;}   // scale: pixels a metre
 toScreen(x,z){return [this.width/2+(x-this.cx)*this.scale,this.height/2-(z-this.cz)*this.scale];}
 toWorld(px,py){return [this.cx+(px-this.width/2)/this.scale,this.cz-(py-this.height/2)/this.scale];}
 pan(dx,dy){this.cx-=dx/this.scale;this.cz+=dy/this.scale;}
 zoomAt(px,py,factor){const [x,z]=this.toWorld(px,py);this.scale=Math.min(40,Math.max(0.01,this.scale*factor));
  this.cx=x-(px-this.width/2)/this.scale;this.cz=z+(py-this.height/2)/this.scale;}
 fit(points,margin){if(!points.length)return;const xs=points.map(p=>p[0]),zs=points.map(p=>p[1]);
  const x0=Math.min(...xs),x1=Math.max(...xs),z0=Math.min(...zs),z1=Math.max(...zs),m=margin||40;
  this.cx=(x0+x1)/2;this.cz=(z0+z1)/2;this.scale=Math.min(40,Math.max(0.01,Math.min((this.width-2*m)/Math.max(50,x1-x0),(this.height-2*m)/Math.max(50,z1-z0))));}
}
// The points of a draft the map should show when it fits itself.
function placesOf(j){const out=[[j.start.at[0],j.start.at[2]]];
 for(const c of j.checkpoints)out.push([c.at[0],c.at[2]]);
 for(const a of j.areas){if(a.circle)out.push([a.at[0],a.at[2]]);else for(const k of a.corners)out.push([k[0],k[1]]);}
 if(j.finish)out.push([j.finish.at[0],j.finish.at[2]]);
 if(j.route)for(const p of j.route.decoded)out.push([p[0],p[2]]);
 return out;}
return {tierOf,writesSave,usesFallback,policyProblem,TIERS,L,MODES,WHO,ON,WHERE,BOSSES,CARGO,givenOf,PATH_MODES,RULES,SPAWN_KINDS,BEHAVIOURS,PEOPLE,POSES,GLIDES,LENSES,PICKS,TINTS,SIGN_LOOKS,SIGN_TINTS,signLines,WALKS,PACES,LIGHTS,bringOf,crystalsOf,escorts,parse,parseValue,canonical,rulesText,localId,crc32,base32,unbase32,dsr1Encode,dsr1Decode,
 compress,decompress,encodePaste,decodePaste,blank,check,document,freshId,polygonArea,polygonProblems,segmentsCross,inPolygon,Draft,View,placesOf,clone};
})();
)JS";}
inline const char* jobEditorUi(){return R"JS('use strict';
const JobEditorPage=(()=>{
const E=JobEditorCore,L=E.L,host=globalThis.OpenStrandDashboard||null;
const root=document.getElementById('jobeditor');
const NS='http://www.w3.org/2000/svg';
function h(tag,attrs,...kids){
 const n=document.createElement(tag);
 for(const [k,v] of Object.entries(attrs||{})){
  if(v===undefined)continue;
  if(k==='on'){for(const [ev,fn] of Object.entries(v))n.addEventListener(ev,fn);}
  else if(k==='value'){n.value=String(v);n.setAttribute('value',String(v));}
  else if(k==='checked')n.checked=!!v;
  else if(k==='selected')n.selected=!!v;
  else if(k==='disabled')n.disabled=!!v;
  else n.setAttribute(k,String(v));}
 for(const c of kids){if(c===null||c===undefined||c===false)continue;if(typeof c==='string'||typeof c==='number')n.append(String(c));else n.append(c);}
 return n;}
function s(tag,attrs,...kids){const n=document.createElementNS(NS,tag);for(const [k,v] of Object.entries(attrs||{}))if(v!==undefined)n.setAttribute(k,String(v));for(const c of kids)n.append(c);return n;}
const state={tool:'select',picking:null,height:0,message:'',open:new Set(['job','places']),policy:null,policyAsked:false,down:null,drag:null,band:{on:false,low:0,high:50},coord:'',newAction:'message',newObjective:'reach'};
let draft=new E.Draft(),view=new E.View(1000,600);view.scale=1;
const round=v=>Math.round(v*100)/100;
const some=list=>list.filter(c=>c!==null&&c!==undefined&&c!==false);
// ---- Form parts ---------------------------------------------------------------------------------------------------------
const num=(value,min,max,on,step)=>h('input',{type:'number',value,min,max,step:step||1,on:{change:ev=>{const v=Number(ev.target.value);if(ev.target.value!==''&&Number.isFinite(v))on(v);else render();}}});
const txt=(value,on,max)=>h('input',{type:'text',value,maxlength:max,on:{change:ev=>on(ev.target.value)}});
function sel(options,value,on){const n=h('select',{on:{change:ev=>on(ev.target.value)}},...options.map(o=>{const [v,label]=Array.isArray(o)?o:[o,o];return h('option',{value:v,selected:v===value},label);}));n.value=value;return n;}
const chk=(value,on,label)=>h('label',{class:'jechk'},h('input',{type:'checkbox',checked:value,on:{change:ev=>on(ev.target.checked)}}),' '+label);
const row=(label,...c)=>h('label',{class:'jerow'},h('span',{},label),...c);
const btn=(label,on,extra)=>h('button',Object.assign({type:'button',on:{click:on}},extra||{}),label);
function done(r){state.message=r.error||((r.removed&&r.removed.length?'Also removed: '+r.removed.join(', ')+'. ':'')+(r.warnings||[]).join(' '));render();return r;}
const edit=fn=>done(draft.edit(fn));
function pick(fn){state.picking=fn;state.message='Click the map to choose the place.';render();}
function place(at,on){return h('span',{class:'jeplace'},h('span',{title:'metres east'},'E'),num(round(at[0]),-L.WorldMax,L.WorldMax,v=>on([v,at[1],at[2]]),0.25),
 h('span',{title:'height in metres'},'H'),num(round(at[1]),-L.WorldMax,L.WorldMax,v=>on([at[0],v,at[2]]),0.25),
 h('span',{title:'metres north'},'N'),num(round(at[2]),-L.WorldMax,L.WorldMax,v=>on([at[0],at[1],v]),0.25),
 btn('Pick',()=>pick((x,z)=>on([x,at[1],z]))));}
const mid=()=>[view.cx,state.height,view.cz];
const ids=(list,none)=>(none?[['',none]]:[]).concat(list.map(x=>[x.id,x.id+(x.name?' · '+x.name:'')]));
// ---- Actions, conditions and objectives: what the forms offer ---------------------------------------------------------------
const ACTIONS={
 message:{label:'Message',make:()=>({text:'Something is coming.'}),fields:[['text','text',L.MessageMax]]},
 marker:{label:'Marker on the HUD',make:c=>({at:c,seconds:30}),fields:[['at','place'],['seconds','int',L.MarkerMin,L.MarkerMax]]},
 rain:{label:'Timefall (weather)',make:()=>({seconds:60}),fields:[['seconds','int',L.RainMin,L.RainMax]]},
 song:{label:'Song (its number in the game\'s music player, 0 stops)',make:()=>({song:21}),fields:[['song','int',0,L.SongMax]]},
 move:{label:'Tell a piece of scenery to move (how it moves is set in the game)',make:()=>({where:'team',object:(draft.job.objects.find(o=>o.moves)||{id:''}).id}),fields:[['object','piece']]},
 show:{label:'Show what a camera sees',make:()=>({where:'self',object:(draft.job.objects.find(o=>o.camera)||{id:''}).id}),fields:[['object','camera']]},
 light:{label:'Another light (night, evening, alarm, frost, gloom; own: the game\'s own)',make:()=>({light:'night',seconds:L.LightOver}),fields:[['light','text',16],['seconds','int',0,L.LightOverMax]]},
 alarm:{label:'Alarm the MULE camps (enemies)',make:()=>({}),fields:[]},
 back:{label:'Back to their last checkpoint (whoever set it off)',make:()=>({}),fields:[]},
 mules_to:{label:'MULEs go east (enemies)',make:()=>({east:20}),fields:[['east','int',1,L.MulesEastMax]]},
 mule_trap:{label:'MULE trap (enemies)',make:c=>({count:3,at:c}),fields:[['count','int',1,L.MuleTrapMax],['at','place']]},
 boss_trap:{label:'Boss trap (boss)',make:c=>({boss:'catcher',at:c}),fields:[['boss','select',E.BOSSES],['at','place']]},
 spawn:{label:'Spawn (enemies or boss)',make:c=>({spawn:'mule',count:4,at:c,behaviour:'roam',spread:6}),fields:[['spawn','kind'],['count','count'],['at','place'],['behaviour','behaviour'],['spread','int',0,L.SpreadMax]]},
 arena:{label:'Boss Battle replay in the private room (boss, fallback)',make:()=>({replay:L.ReplayFirst}),fields:[['replay','int',L.ReplayFirst,L.ReplayLast]]},
 catcher:{label:'Bring a catcher (boss, writes the save)',make:()=>({}),fields:[]},
 succeed:{label:'End the run: success',make:()=>({text:'Done.'}),fields:[['text','text',L.MessageMax]]},
 fail:{label:'End the run: failure',make:()=>({text:'Lost.'}),fields:[['text','text',L.MessageMax]]},
 stage:{label:'Jump to a stage',make:j=>({stage:j.stages.length?j.stages[0].id:''}),fields:[['stage','stage']]}};
const WHENS={
 enter:{label:'a runner enters an area',make:j=>({ref:j.areas.length?j.areas[0].id:''}),ref:'area'},
 leave:{label:'a runner leaves an area',make:j=>({ref:j.areas.length?j.areas[0].id:''}),ref:'area'},
 checkpoint:{label:'a checkpoint is reached',make:j=>({ref:j.checkpoints.length?j.checkpoints[0].id:''}),ref:'checkpoint'},
 stage_start:{label:'a stage starts',make:j=>({ref:j.stages.length?j.stages[0].id:''}),ref:'stage'},
 stage_end:{label:'a stage ends',make:j=>({ref:j.stages.length?j.stages[0].id:''}),ref:'stage'},
 after:{label:'seconds have passed',make:()=>({seconds:30,sinceStage:false})},
 down:{label:'a runner is down',make:()=>({})},caught:{label:'a runner is caught by BTs',make:()=>({})},
 cases_below:{label:'the cases carried fall below',make:()=>({cases:1})},near:{label:'a runner is near what it places',make:()=>({metres:200})},
 talk:{label:'somebody was heard out',make:j=>({ref:(j.objects.find(o=>o.person&&o.talk.lines.length)||{id:''}).id,answer:0}),ref:'person'},
 crystals:{label:'crystals are collected',make:()=>({ref:'any',count:0}),ref:'tint'},
 arrived:{label:'somebody who walks is there',make:j=>({ref:(j.objects.find(o=>o.walks)||{id:''}).id}),ref:'walker'},
 picked:{label:'somebody picks a thing up',make:j=>({ref:(j.objects.find(o=>o.pick)||{id:''}).id}),ref:'pick'},
 cleared:{label:'a spawn trap is cleared',make:j=>({ref:(j.triggers.find(t=>t.actions.some(a=>a.kind==='spawn'))||{id:''}).id}),ref:'spawn'}};
const OBJECTIVES={
 reach:{label:'Reach checkpoints',make:j=>({checkpoints:j.checkpoints.slice(0,1).map(c=>c.id),order:true,all:false})},
 follow:{label:'Follow the route',make:()=>({})},
 deliver:{label:'Deliver cases',make:j=>({cases:Math.max(1,E.givenOf(j)),to:'finish',all:E.givenOf(j)>0})},
 defeat:{label:'Defeat a trap',make:j=>({trigger:(j.triggers.find(t=>t.actions.some(a=>a.kind==='boss_trap'||a.kind==='arena'||a.kind==='spawn'))||{id:''}).id})},
 survive:{label:'Survive',make:()=>({seconds:60,area:''})},
 outlast:{label:'Be the last one standing',make:()=>({})},
 talk:{label:'Talk to somebody',make:j=>({to:(j.objects.find(o=>o.person&&o.talk.lines.length)||{id:''}).id})},
 escort:{label:'Bring something to the end of its route (how it goes is set in the game)',make:j=>({to:(E.escorts(j)[0]||{id:''}).id})},
 bring:{label:'Bring somebody to a place',make:j=>({to:(j.objects.find(o=>o.walks)||{id:''}).id,area:j.finish?'finish':(j.checkpoints[0]||{id:''}).id})},
 collect:{label:'Collect crystals',make:()=>({to:'any',count:0})},
 points:{label:'Score points',make:()=>({to:100,seconds:600,teams:0,back:8})},
 hold:{label:'Hold an area',make:j=>({area:j.areas.length?j.areas[0].id:'',players:1,seconds:30})}};
function actionForm(j,t,a,i){
 const spec=ACTIONS[a.kind];
 const edit2=fn=>edit(jj=>{fn(jj.triggers.find(x=>x.id===t.id).actions[i]);});
 const parts=[h('strong',{},spec?spec.label:a.kind)];
 for(const f of spec?spec.fields:[]){const key=f[0],type=f[1];
  if(type==='text')parts.push(txt(a[key],v=>edit2(x=>{x[key]=v;}),f[2]));
  else if(type==='int')parts.push(h('span',{},key+' '),num(a[key],f[2],f[3],v=>edit2(x=>{x[key]=v;})));
  else if(type==='count'){const k=E.SPAWN_KINDS.find(x=>x.name===a.spawn);parts.push(h('span',{},'count '),num(a.count,1,Math.min(L.CountMax,k?k.limit:1),v=>edit2(x=>{x.count=v;})));}
  else if(type==='select')parts.push(sel(f[2],a[key],v=>edit2(x=>{x[key]=v;})));
  else if(type==='kind')parts.push(sel(E.SPAWN_KINDS.map(k=>[k.name,k.name+(k.boss?' (boss)':'')]),a.spawn,v=>edit2(x=>{x.spawn=v;const k=E.SPAWN_KINDS.find(y=>y.name===v);
    x.count=Math.min(x.count,k.limit);if(!(k.behaviours&(1<<E.BEHAVIOURS.indexOf(x.behaviour))))x.behaviour='roam';x.spread=k.spread;})));
  else if(type==='behaviour'){const k=E.SPAWN_KINDS.find(x=>x.name===a.spawn);
   parts.push(sel(E.BEHAVIOURS.filter((b,n)=>k&&(k.behaviours&(1<<n))),a.behaviour,v=>edit2(x=>{x.behaviour=v;})));}
  else if(type==='piece')parts.push(sel(ids(j.objects.filter(o=>o.moves)),a.object,v=>edit2(x=>{x.object=v;})));
  else if(type==='camera')parts.push(sel(ids(j.objects.filter(o=>o.camera)),a.object,v=>edit2(x=>{x.object=v;})));
  else if(type==='stage')parts.push(sel(ids(j.stages),a.stage,v=>edit2(x=>{x.stage=v;})));
  else if(type==='place')parts.push(place(a.at,v=>edit2(x=>{x.at=v;})));}
 if(a.options&&Object.keys(a.options).length)parts.push(h('span',{class:'hint'},' ('+Object.keys(a.options).length+' trap options kept; edit them in Strandbox)'));
 parts.push(sel([['self','for the porter'],['team','for the team'],['one','one game for everyone']],a.where,v=>edit2(x=>{x.where=v;})));
 parts.push(btn('Remove',()=>done(draft.removeAction(t.id,i))));
 return h('div',{class:'jeitem'},...parts);}
const whoTalks=j=>j.objects.filter(o=>o.person&&o.talk.lines.length).map(o=>[o.id,o.name||o.person.slice(7)]);
const whoWalks=j=>j.objects.filter(o=>o.walks).map(o=>[o.id,o.name||o.person.slice(7)]);
const tintsOf=j=>[['any','of any colour ('+E.crystalsOf(j,'any').length+')']].concat(E.TINTS.filter(t=>E.crystalsOf(j,t[0]).length).map(t=>[t[0],t[1]+' ('+E.crystalsOf(j,t[0]).length+')']));
function whenForm(j,t){
 const w=t.when,spec=WHENS[w.kind],set=fn=>edit(jj=>{fn(jj.triggers.find(x=>x.id===t.id).when);});
 const parts=[sel(Object.keys(WHENS).map(k=>[k,WHENS[k].label]),w.kind,v=>edit(jj=>{jj.triggers.find(x=>x.id===t.id).when=Object.assign({kind:v},WHENS[v].make(jj));}))];
 if(spec.ref==='area')parts.push(sel(ids(j.areas),w.ref,v=>set(x=>{x.ref=v;})));
 if(spec.ref==='checkpoint')parts.push(sel(ids(j.checkpoints),w.ref,v=>set(x=>{x.ref=v;})));
 if(spec.ref==='stage')parts.push(sel(ids(j.stages),w.ref,v=>set(x=>{x.ref=v;})));
 if(spec.ref==='person'){const p=j.objects.find(o=>o.id===w.ref);parts.push(sel(whoTalks(j),w.ref,v=>set(x=>{x.ref=v;x.answer=0;})),h('span',{},' and answered '),sel([['0','anything'],...(p&&p.talk?p.talk.answers.map((a,i)=>[String(i+1),a]):[])],String(w.answer),v=>set(x=>{x.answer=Number(v);})));}
 if(spec.ref==='walker')parts.push(sel(whoWalks(j),w.ref,v=>set(x=>{x.ref=v;})));
 if(spec.ref==='pick')parts.push(sel(j.objects.filter(o=>o.pick).map(o=>[o.id,o.id+' '+(o.name||E.PICKS[o.pick][0])]),w.ref,v=>set(x=>{x.ref=v;})));
 if(spec.ref==='tint')parts.push(sel(tintsOf(j),w.ref,v=>set(x=>{x.ref=v;})),h('span',{},' so many (0: all of them) '),num(w.count,0,10000,v=>set(x=>{x.count=v;})));
 if(spec.ref==='spawn')parts.push(sel(ids(j.triggers.filter(x=>x.id!==t.id&&x.actions.some(a=>a.kind==='spawn'))),w.ref,v=>set(x=>{x.ref=v;})));
 if(w.kind==='after'){parts.push(num(w.seconds,0,L.SecondsMax,v=>set(x=>{x.seconds=v;})),sel([['start','s since the start'],['stage','s since the stage began']],w.sinceStage?'stage':'start',v=>set(x=>{x.sinceStage=v==='stage';})));}
 if(w.kind==='near')parts.push(num(w.metres,L.NearMin,L.NearMax,v=>set(x=>{x.metres=v;})),h('span',{},' m'));
 if(w.kind==='cases_below')parts.push(num(w.cases,1,L.CasesMax,v=>set(x=>{x.cases=v;})));
 return h('div',{},...parts);}
function objectiveForm(j,st,o,i){
 const set=fn=>edit(jj=>{fn(jj.stages.find(x=>x.id===st.id).objectives[i]);});
 const parts=[h('strong',{},OBJECTIVES[o.kind].label)];
 if(o.kind==='reach'){for(const c of j.checkpoints)parts.push(chk(o.checkpoints.includes(c.id),on=>set(x=>{x.checkpoints=on?j.checkpoints.map(k=>k.id).filter(k=>k===c.id||x.checkpoints.includes(k)):x.checkpoints.filter(k=>k!==c.id);}),c.id+' '+c.name));
  parts.push(chk(o.order,on=>set(x=>{x.order=on;}),'in order'),sel([['any','any runner'],['all','every runner']],o.all?'all':'any',v=>set(x=>{x.all=v==='all';})));}
 if(o.kind==='deliver')parts.push(num(o.cases,1,L.CasesMax,v=>set(x=>{x.cases=v;})),h('span',{},' cases to '),sel([['finish','the finish']].concat(ids(j.checkpoints)),o.to,v=>set(x=>{x.to=v;})),chk(!!o.all,on=>set(x=>{x.all=on;}),E.givenOf(j)?'everyone brings what they began with':'everyone brings so many'),h('span',{},' at least '),num(o.care||0,0,100,v=>set(x=>{x.care=v;})),h('span',{},' % of it unharmed (0: in any condition)'));
 if(o.kind==='talk')parts.push(sel(whoTalks(j),o.to,v=>set(x=>{x.to=v;})));
 if(o.kind==='escort')parts.push(sel(ids(E.escorts(j)),o.to,v=>set(x=>{x.to=v;})));
 if(o.kind==='bring')parts.push(sel(whoWalks(j),o.to,v=>set(x=>{x.to=v;})),h('span',{},' to '),sel((j.finish?[['finish','the finish']]:[]).concat(ids(j.checkpoints)),o.area,v=>set(x=>{x.area=v;})));
 if(o.kind==='collect')parts.push(num(o.count,0,10000,v=>set(x=>{x.count=v;})),h('span',{},' of them (0: all) '),sel(tintsOf(j),o.to,v=>set(x=>{x.to=v;})));
 if(o.kind==='defeat')parts.push(sel(ids(j.triggers.filter(t=>t.actions.some(a=>a.kind==='boss_trap'||a.kind==='arena'||a.kind==='spawn'))),o.trigger,v=>set(x=>{x.trigger=v;})));
 if(o.kind==='survive')parts.push(num(o.seconds,1,L.SecondsMax,v=>set(x=>{x.seconds=v;})),h('span',{},' s in '),sel(ids(j.areas,'anywhere'),o.area,v=>set(x=>{x.area=v;})));
 if(o.kind==='hold')parts.push(sel(ids(j.areas),o.area,v=>set(x=>{x.area=v;})),h('span',{},' players '),num(o.players,1,L.TeamMax,v=>set(x=>{x.players=v;})),h('span',{},' for s '),num(o.seconds,1,L.SecondsMax,v=>set(x=>{x.seconds=v;})));
 parts.push(btn('Remove',()=>done(draft.removeObjective(st.id,i))));
 return h('div',{class:'jeitem'},...parts);}
// ---- The map --------------------------------------------------------------------------------------------------------------
const map=s('svg',{id:'jemap',viewBox:'0 0 1000 600',role:'img','aria-label':'Map of the job: click to place, drag to pan, wheel to zoom'});
const coordText=h('span',{id:'jecoord',class:'hint'},'');
const previewJob=()=>{if(!state.drag)return draft.job;const t=new E.Draft(E.clone(draft.job));t.move(state.drag.kind,state.drag.id,state.drag.x,state.drag.z,state.drag.index);return t.job;};
function renderMap(){
 const j=previewJob(),v=view,at=(x,z)=>v.toScreen(x,z);
 map.replaceChildren();
 const raw=70/v.scale,p=Math.pow(10,Math.floor(Math.log10(raw))),step=[1,2,5,10].map(m=>m*p).find(m=>m>=raw);
 const [x0,z1]=v.toWorld(0,0),[x1,z0]=v.toWorld(1000,600);
 for(let x=Math.ceil(x0/step)*step;x<=x1;x+=step){const px=at(x,0)[0];map.append(s('path',{d:'M'+px+',0V600',class:'jegrid'}),s('text',{x:px+2,y:12,class:'jelabel'},String(Math.round(x))));}
 for(let z=Math.ceil(z0/step)*step;z<=z1;z+=step){const py=at(0,z)[1];map.append(s('path',{d:'M0,'+py+'H1000',class:'jegrid'}),s('text',{x:2,y:py-2,class:'jelabel'},String(Math.round(z))));}
 const data=host&&host.data?host.data():null,area=Number(document.getElementById('area').value);
 if(data){for(const o of data.structures||[])if(Number(o.area)===area&&Number.isFinite(o.x)&&Number.isFinite(o.y)){const [px,py]=at(o.x,o.y);map.append(s('rect',{x:px-2,y:py-2,width:4,height:4,class:'jeref'}));}
  for(const o of data.positions||[])if(Number(o.area)===area){const [px,py]=at(o.x,o.y);map.append(s('circle',{cx:px,cy:py,r:4,class:'jeplayer'},s('title',{},o.name)),s('text',{x:px+6,y:py-6,class:'jelabel'},o.name));}}
 const handle=(kind,id,index,x,z,r,cls,title)=>{const [px,py]=at(x,z);return s('circle',{cx:px,cy:py,r,class:cls,'data-kind':kind,'data-id':id,'data-index':index},s('title',{},title));};
 for(const a of j.areas){
  if(a.circle){const [px,py]=at(a.at[0],a.at[2]);map.append(s('circle',{cx:px,cy:py,r:a.radius*v.scale,class:'jearea'}),s('text',{x:px,y:py-a.radius*v.scale-3,class:'jelabel'},a.id+' · circle '+a.radius+' m'),
   handle('circle',a.id,0,a.at[0],a.at[2],5,'jehandle',a.id+' (drag to move)'));}
  else{const d=a.corners.map((k,i)=>(i?'L':'M')+at(k[0],k[1]).join(',')).join('')+'Z';map.append(s('path',{d,class:'jearea'}));
   const [px,py]=at(a.corners[0][0],a.corners[0][1]);map.append(s('text',{x:px+6,y:py-6,class:'jelabel'},a.id+(a.band?' · y '+a.low+' to '+a.high:'')));
   a.corners.forEach((k,i)=>map.append(handle('corner',a.id,i,k[0],k[1],4,'jehandle',a.id+' corner '+(i+1))));}}
 if(draft.polygon&&draft.polygon.length){const d=draft.polygon.map((k,i)=>(i?'L':'M')+at(k[0],k[1]).join(',')).join('');map.append(s('path',{d,class:'jepending'}));
  for(const k of draft.polygon){const [px,py]=at(k[0],k[1]);map.append(s('circle',{cx:px,cy:py,r:4,class:'jepending'}));}}
 if(j.route){map.append(s('path',{d:j.route.decoded.map((k,i)=>(i?'L':'M')+at(k[0],k[2]).join(',')).join(''),class:'jeroute'}));
  j.route.decoded.forEach((k,i)=>map.append(handle('route','',i,k[0],k[2],3,'jehandle','route point '+(i+1))));}
 for(const k of draft.routePending||[]){const [px,py]=at(k[0],k[2]);map.append(s('circle',{cx:px,cy:py,r:4,class:'jepending'}));}
 j.checkpoints.forEach((c,i)=>{const [px,py]=at(c.at[0],c.at[2]);map.append(s('circle',{cx:px,cy:py,r:c.radius*v.scale,class:'jezone'}),s('text',{x:px+6,y:py-6,class:'jelabel'},c.id+' '+c.name),handle('checkpoint',c.id,i,c.at[0],c.at[2],5,'jecp',c.id+' '+c.name));});
 {const [px,py]=at(j.start.at[0],j.start.at[2]);map.append(s('circle',{cx:px,cy:py,r:j.start.radius*v.scale,class:'jezone'}),handle('start','',0,j.start.at[0],j.start.at[2],7,'jestart','Start'),s('text',{x:px+9,y:py+4,class:'jelabel'},'Start'));}
 if(j.finish){const [px,py]=at(j.finish.at[0],j.finish.at[2]);map.append(s('circle',{cx:px,cy:py,r:j.finish.radius*v.scale,class:'jezone'}),handle('finish','',0,j.finish.at[0],j.finish.at[2],7,'jefinish','Finish'),s('text',{x:px+9,y:py+4,class:'jelabel'},'Finish'));}
 for(const o of j.objects)if(o.person)map.append(handle('person',o.id,0,o.at[0],o.at[2],5,'jestart',o.name||o.id));else if(o.sign)map.append(handle('sign',o.id,0,o.at[0],o.at[2],4,'jefinish',E.signLines(o.sign.text).join(' ')));else if(o.camera)map.append(handle('camera',o.id,0,o.at[0],o.at[2],5,'jefinish',o.name||'Camera '+o.id));else if(o.pick)map.append(handle('pick',o.id,0,o.at[0],o.at[2],4,o.tint?'jecp':'jehandle',o.name||E.PICKS[o.pick][0]+(o.tint?' '+o.tint:'')));
 for(const t of j.triggers)t.actions.forEach((a,i)=>{if(a.at)map.append(handle('trap',t.id,i,a.at[0],a.at[2],5,'jetrap',t.id+': '+a.kind+(a.spawn?' '+a.spawn:'')+(a.boss?' '+a.boss:'')),
  s('text',{x:at(a.at[0],a.at[2])[0]+7,y:at(a.at[0],a.at[2])[1]+3,class:'jelabel'},t.id+' '+a.kind));});
 map.append(s('text',{x:990,y:592,class:'jelabel','text-anchor':'end'},'scale bar: '+step+' m grid'));}
const fromEvent=ev=>{const r=map.getBoundingClientRect();return [(ev.clientX-r.left)*1000/r.width,(ev.clientY-r.top)*600/r.height];};
function click(px,py){
 const [x,z]=view.toWorld(px,py),y=state.height;
 if(state.picking){const f=state.picking;state.picking=null;state.message='';f(x,z);return;}
 if(state.tool==='start')edit(j=>{j.start.at=[x,y,z];});
 else if(state.tool==='finish')edit(j=>{j.finish={at:[x,y,z],radius:j.finish?j.finish.radius:10};});
 else if(state.tool==='checkpoint'){const r=draft.addCheckpoint(x,y,z);state.message=r.error||'';render();}
 else if(state.tool==='circle'){const r=draft.addCircle(x,y,z,40);state.message=r.error||'';render();}
 else if(state.tool==='polygon'){const r=draft.addCorner(x,z);state.message=r.error||'';render();}
 else if(state.tool==='route'){const r=draft.addRoutePoint(x,y,z);state.message=r.error||'';render();}}
map.addEventListener('pointerdown',ev=>{if(ev.button!==undefined&&ev.button!==0)return;
 const [px,py]=fromEvent(ev),t=ev.target,kind=t&&t.getAttribute&&state.tool==='select'?t.getAttribute('data-kind'):null;
 state.down={px,py,lastX:px,lastY:py,moved:false,kind:kind||null,id:kind?t.getAttribute('data-id'):null,index:kind?Number(t.getAttribute('data-index')):0};
 if(map.setPointerCapture&&ev.pointerId!==undefined)map.setPointerCapture(ev.pointerId);});
map.addEventListener('pointermove',ev=>{const [px,py]=fromEvent(ev),d=state.down;
 const [x,z]=view.toWorld(px,py);coordText.textContent='east '+round(x)+' m, north '+round(z)+' m';
 if(!d)return;
 if(!d.moved&&Math.hypot(px-d.px,py-d.py)>4)d.moved=true;
 if(!d.moved)return;
 if(d.kind){state.drag={kind:d.kind,id:d.id,index:d.index,x,z};renderMap();}
 else{view.pan(px-d.lastX,py-d.lastY);d.lastX=px;d.lastY=py;renderMap();}});
map.addEventListener('pointerup',ev=>{const d=state.down;state.down=null;if(!d)return;
 const [px,py]=fromEvent(ev);
 if(!d.moved){click(px,py);return;}
 if(d.kind&&state.drag){const g=state.drag;state.drag=null;const r=draft.move(g.kind,g.id,g.x,g.z,g.index);state.message=r.error||'';render();}});
map.addEventListener('wheel',ev=>{if(ev.preventDefault)ev.preventDefault();const [px,py]=fromEvent(ev);view.zoomAt(px,py,ev.deltaY<0?1.25:0.8);renderMap();});
function setTool(tool){if(state.tool==='polygon'&&tool!=='polygon')draft.cancelPolygon();state.tool=tool;state.picking=null;render();}
function fit(){const pts=E.placesOf(draft.job).slice(draft.job.checkpoints.length||draft.job.areas.length||draft.job.route||draft.job.finish?0:1);
 const data=host&&host.data?host.data():null;
 if(!pts.length&&data)for(const o of [...(data.positions||[]),...(data.structures||[])])if(Number.isFinite(o.x)&&Number.isFinite(o.y))pts.push([o.x,o.y]);
 if(pts.length)view.fit(pts,60);renderMap();}
// ---- The panels -------------------------------------------------------------------------------------------------------------
const policyIssue=()=>E.policyProblem(draft.job,state.policy);
const problem=()=>E.check(draft.job).why||'';
function section(key,title,...body){const d=h('details',{open:state.open.has(key)?'open':undefined,on:{toggle:ev=>{if(ev.target.open)state.open.add(key);else state.open.delete(key);}}},h('summary',{},title),...body);if(state.open.has(key))d.open=true;return d;}
const importBox=h('textarea',{id:'jeimport',rows:4,spellcheck:'false',placeholder:'Paste a DSJ1- string, a .dsjob.json document or a DSR1- route string'});
const importStatus=h('p',{id:'jeimportstatus',class:'hint',role:'status'},'');
const pasteBox=h('textarea',{id:'jepaste',rows:3,readonly:'readonly',spellcheck:'false'});
const uploadStatus=h('p',{id:'jeuploadstatus',class:'hint',role:'status'},'');
const publishedList=h('select',{id:'jepublished'});
function fileName(){return (draft.job.name.toLowerCase().replace(/[^a-z0-9]+/g,'-').replace(/^-|-$/g,'')||'job')+'.dsjob.json';}
function importText(text){
 const status=importStatus,t=text.trim();let r;
 if(/^dsj1-/i.test(t))r=E.decodePaste(t);
 else if(/^dsr1-/i.test(t)){const d=E.dsr1Decode(t);if(d.why)r={why:d.why};else{const x=draft.setRoutePoints(d.points);if(x.error){status.textContent=x.error;return;}status.textContent='The route of the draft is now this challenge route ('+d.points.length+' points). Add a stage that follows it.';render();return;}}
 else r=E.parse(t);
 if(r.why){status.textContent=r.why;return;}
 draft=new E.Draft(r.job);if(draft.job.id.startsWith('local-'))draft.job.id='';
 state.message='';status.textContent='Imported "'+r.job.name+'".';fit();render();}
function download(){const d=E.document(draft.job);if(d.why)return;const url=URL.createObjectURL(new Blob([d.text],{type:'application/json'}));
 const a=document.createElement('a');a.setAttribute('href',url);a.setAttribute('download',fileName());a.click();setTimeout(()=>URL.revokeObjectURL(url),1000);}
async function copyPaste(){const d=E.document(draft.job);if(d.why)return;const text=E.encodePaste(d.job);
 try{await navigator.clipboard.writeText(text);uploadStatus.textContent='The DSJ1 string is on the clipboard.';}
 catch(e){pasteBox.value=text;uploadStatus.textContent='Copy it from the box below.';}}
async function upload(){
 const token=host&&host.token?host.token():'';
 if(!token){uploadStatus.textContent='Connect to the server with a browser token first (top of the page).';return;}
 const d=E.document(draft.job);if(d.why){uploadStatus.textContent=d.why;return;}
 if(policyIssue()){uploadStatus.textContent='This server would refuse it: '+policyIssue();return;}
 uploadStatus.textContent='Uploading...';
 try{
  const response=await fetch('./coop/job-publish',{method:'POST',headers:{'X-Coop-Token':token,'Content-Type':'application/json'},body:JSON.stringify({job:JSON.parse(d.text)}),credentials:'omit',cache:'no-store',signal:AbortSignal.timeout(15000)});
  let body={};try{body=await response.json();}catch(e){body={};}
  if(!response.ok){uploadStatus.textContent='The server refused it ('+response.status+'): '+(body.message||'no reason given');return;}
  draft.edit(j=>{j.id=body.id;j.version=body.version;});
  uploadStatus.textContent='Published as '+body.id+' version '+body.version+'. Players find it in the launcher and in Strandbox. The next upload is a new version of it.';render();
 }catch(e){uploadStatus.textContent='The upload failed: '+e.message;}}
async function openPublished(){
 const id=publishedList.value;if(!id)return;
 try{const response=await fetch('./coop/job?id='+encodeURIComponent(id),{headers:host&&host.token&&host.token()?{'X-Coop-Token':host.token()}:{},credentials:'omit',cache:'no-store',signal:AbortSignal.timeout(10000)});
  const body=await response.json();if(!response.ok){importStatus.textContent=body.message||'The server refused it.';return;}
  importText(JSON.stringify(body.job));}catch(e){importStatus.textContent='Could not read the job: '+e.message;}}
function refreshPublished(){const data=host&&host.data?host.data():null,jobs=data&&data.jobs?data.jobs:[];
 const keep=publishedList.value;publishedList.replaceChildren(h('option',{value:''},'a published job...'),...jobs.map(x=>h('option',{value:x.id,selected:x.id===keep},x.name+' · '+x.author)));publishedList.value=keep;}
async function loadPolicy(){if(state.policyAsked)return;state.policyAsked=true;
 try{const response=await fetch('./coop/jobs',{credentials:'omit',cache:'no-store',signal:AbortSignal.timeout(10000)});if(response.ok){state.policy=(await response.json()).policy||null;render();}}catch(e){state.policyAsked=false;}}
function jobPanel(j){
 const p=[row('Name',txt(j.name,v=>edit(x=>{x.name=v;}),L.NameMax)),
  row('Description',h('textarea',{rows:3,maxlength:L.TextMax,value:j.text,on:{change:ev=>edit(x=>{x.text=ev.target.value;})}})),
  h('div',{},h('span',{},'Modes '),...E.MODES.map(m=>chk(j.modes.includes(m),on=>edit(x=>{const set=new Set(x.modes);if(on)set.add(m);else set.delete(m);x.modes=E.MODES.filter(k=>set.has(k));}),{coop:'Convoy',race:'Race',hostile:'Hostile'}[m]))),
  row('Team size',num(j.teamMin,1,L.TeamMax,v=>edit(x=>{x.teamMin=v;})),h('span',{},' to '),num(j.teamMax,1,L.TeamMax,v=>edit(x=>{x.teamMax=v;})))];
 if(j.modes.includes('hostile')){const r=j.pvp||{shove:true,battery:false,shoot:false};
  p.push(h('div',{},h('span',{},'Hostile contact '),chk(r.shove,on=>edit(x=>{x.pvp={...(x.pvp||r),shove:on};}),'shove'),chk(r.battery,on=>edit(x=>{x.pvp={...(x.pvp||r),battery:on};}),'drain the battery'),chk(!!r.shoot,on=>edit(x=>{x.pvp={...(x.pvp||r),shoot:on};}),'shoot each other')));}
 p.push(h('p',{class:'hint'},'Id '+(j.id||'local (made from the rules when saved)')+' · version '+j.version+(j.author?' · by '+j.author.name:'')+(j.forkedFrom?' · forked from '+j.forkedFrom.id:'')));
 p.push(h('div',{},btn('New job',()=>{draft=new E.Draft();state.message='';fit();render();}),btn('Undo',()=>{if(!draft.undo())state.message='Nothing to undo.';render();}),
  btn('Fork (make it mine)',()=>{const r=done(draft.fork());if(!r.error){state.message='Forked: an upload makes a new job that names the original.';render();}}),
  publishedList,btn('Open',openPublished)));
 return section('job','Job · '+j.name,...p);}
function placesPanel(j){
 const p=[h('h4',{},'Start'),row('Where',place(j.start.at,v=>edit(x=>{x.start.at=v;}))),
  row('Radius (m)',num(j.start.radius,L.ZoneMin,L.ZoneMax,v=>edit(x=>{x.start.radius=v;}))),row('Cases to carry',num(j.start.cases,0,L.CasesMax,v=>edit(x=>{x.start.cases=v;}))),
  row('Everyone begins with',num(j.start.give.length?j.start.give[0].count:0,0,L.GiveEach,v=>edit(x=>{const g=x.start.give;x.start.give=v?[{item:g.length?g[0].item:'resins_small',count:v},...g.slice(1)]:g.slice(1);})),h('span',{},' of '),
   sel(E.CARGO.map(k=>[k,k.replace(/_/g,' ')]),j.start.give.length?j.start.give[0].item:'resins_small',v=>edit(x=>{if(x.start.give.length)x.start.give[0].item=v;}))),
  chk(j.start.countdown,on=>edit(x=>{x.start.countdown=on;}),'start together with a countdown'),h('h4',{},'Finish')];
 if(j.finish)p.push(row('Where',place(j.finish.at,v=>edit(x=>{x.finish.at=v;}))),row('Radius (m)',num(j.finish.radius,L.ZoneMin,L.ZoneMax,v=>edit(x=>{x.finish.radius=v;}))),btn('Remove the finish',()=>done(draft.clearFinish())));
 else p.push(btn('Finish at the start',()=>edit(x=>{x.finish={at:x.start.at.slice(),radius:10};})),h('span',{class:'hint'},' or use the Finish tool'));
 p.push(h('h4',{},'Checkpoints ('+j.checkpoints.length+' of '+L.CheckpointsMax+')'));
 j.checkpoints.forEach((c,i)=>p.push(h('div',{class:'jeitem'},h('strong',{},c.id+' '),txt(c.name,v=>edit(x=>{x.checkpoints[i].name=v;}),L.NameMax),h('span',{},' radius '),num(c.radius,L.ZoneMin,L.ZoneMax,v=>edit(x=>{x.checkpoints[i].radius=v;})),
  chk(!!c.gate,on=>edit(x=>{if(on)x.checkpoints[i].gate={yaw:0,tilt:0,up:30};else delete x.checkpoints[i].gate;}),'in the air '),
  ...(c.gate?[num(c.gate.up,0,2000,v=>edit(x=>{x.checkpoints[i].gate.up=v;})),h('span',{},' m up, through it at '),num(c.gate.yaw,0,359,v=>edit(x=>{x.checkpoints[i].gate.yaw=v;})),h('span',{},'°, tilted '),num(c.gate.tilt,0,90,v=>edit(x=>{x.checkpoints[i].gate.tilt=v;})),h('span',{},'° ')]:[]),
  place(c.at,v=>edit(x=>{x.checkpoints[i].at=v;})),btn('Earlier',()=>edit(x=>{if(i>0)x.checkpoints.splice(i-1,0,x.checkpoints.splice(i,1)[0]);})),btn('Later',()=>edit(x=>{if(i<x.checkpoints.length-1)x.checkpoints.splice(i+1,0,x.checkpoints.splice(i,1)[0]);})),
  btn('Delete',()=>done(draft.remove('checkpoint',c.id))))));
 p.push(h('h4',{},'Route'));
 if(j.route){let len=0;for(let i=1;i<j.route.decoded.length;++i)len+=Math.hypot(j.route.decoded[i][0]-j.route.decoded[i-1][0],j.route.decoded[i][2]-j.route.decoded[i-1][2]);
  p.push(h('p',{class:'hint'},j.route.decoded.length+' points, '+Math.round(len)+' m long (at most '+L.RoutePointsMax+' points).'),row('Corridor width (m)',num(j.route.width,L.WidthMin,L.WidthMax,v=>edit(x=>{x.route.width=v;}))),
   chk(j.route.mustFollow,on=>edit(x=>{x.route.mustFollow=on;}),'runners must stay on the route'),row('Grace (s)',num(j.route.grace,0,L.GraceMax,v=>edit(x=>{x.route.grace=v;}))),
   btn('Remove the last point',()=>done(draft.removeRoutePoint())),btn('Clear the route',()=>done(draft.clearRoute())));}
 else p.push(h('p',{class:'hint'},'No route. Use the Route tool and click points along the way.'));
 return section('places','Start, finish, checkpoints and route',...p);}
function areasPanel(j){
 const p=[h('p',{class:'hint'},'Circles: radius 2 to '+L.CircleMax+' m. Polygons: '+L.CornersMin+' to '+L.CornersMax+' corners on the ground, with an optional height band. Drag corners on the map.')];
 j.areas.forEach((a,i)=>{const parts=[h('strong',{},a.id+(a.circle?' circle ':' polygon, '+a.corners.length+' corners '))];
  if(a.circle)parts.push(place(a.at,v=>edit(x=>{x.areas[i].at=v;})),h('span',{},' radius '),num(a.radius,2,L.CircleMax,v=>edit(x=>{x.areas[i].radius=v;})));
  else parts.push(chk(a.band,on=>edit(x=>{x.areas[i].band=on;if(on&&x.areas[i].high<=x.areas[i].low){x.areas[i].low=0;x.areas[i].high=50;}}),'height band'),
   a.band?h('span',{},num(a.low,-L.WorldMax,L.WorldMax,v=>edit(x=>{x.areas[i].low=v;}),0.25),' to ',num(a.high,-L.WorldMax,L.WorldMax,v=>edit(x=>{x.areas[i].high=v;}),0.25),' m'):null);
  parts.push(btn('Delete',()=>done(draft.remove('area',a.id))));p.push(h('div',{class:'jeitem'},...parts));});
 return section('areas','Areas ('+j.areas.length+' of '+L.AreasMax+')',...p);}
function walksForm(j,o,set){   // whether they walk, how, and from when on; where they have to get is an objective
 const g=o.walks,p=[h('br',{}),sel([['','stays there']].concat(E.WALKS.filter(k=>k[0]!=='route'||j.paths.length).filter(k=>k[0]!=='along'||o.talk.lines.length).map(k=>[k[0],k[1].toLowerCase()])),g?g.as:'',v=>set(x=>{
  const was=x.walks;if(!v){delete x.walks;return;}x.walks={as:v,within:8,path:v==='route'?j.paths[0].id:'',pace:was&&v!=='along'?was.pace:'walk',wait:0,told:!!was&&v!=='along'&&(was.told||was.as==='along'),answer:was?was.answer:0,guides:false};x.walks.guides=v==='route'&&x.walks.told;x.lift=0;}))];
 if(!g)return p;
 if(g.as==='about')p.push(h('span',{},' no further than '),num(g.within,2,60,v=>set(x=>{x.walks.within=v;})),h('span',{},' m '));
 if(g.as==='route')p.push(h('span',{},' '),sel(j.paths.map(x=>[x.id,x.id+' ('+x.mode+')']),g.path,v=>set(x=>{x.walks.path=v;})),h('span',{},' rests at its ends '),num(g.wait,0,600,v=>set(x=>{x.walks.wait=v;})),h('span',{},' s '));
 if(g.as!=='along')p.push(sel(E.PACES,g.pace,v=>set(x=>{x.walks.pace=v;})));
 if(o.talk.lines.length)p.push(h('span',{},' sets out '),sel((g.as==='along'?[]:[['-1','at the start']]).concat([['0','once they were heard out']],o.talk.answers.map((a,i)=>[String(i+1),'with "'+a+'"'])),g.told||g.as==='along'?String(g.answer):'-1',v=>set(x=>{const n=Number(v),was=x.walks.told;x.walks.told=n>=0&&x.walks.as!=='along';x.walks.answer=Math.max(0,n);x.walks.guides=x.walks.told&&x.walks.as==='route'&&(x.walks.guides||!was);})));
 if(g.as==='route'&&g.told)p.push(chk(g.guides,on=>set(x=>{x.walks.guides=on;}),'waits for whoever sent them'));
 return p;}
function peoplePanel(j){   // whom one can talk to: words are written more easily here than in the game
 const p=[h('p',{class:'hint'},'They stand there while the job is played. Whoever walks up to them can talk to them; the last line is the question when there are answers. Drag them on the map.')];
 j.objects.forEach((o,i)=>{if(!o.person)return;const set=fn=>edit(x=>{fn(x.objects[i]);return {removed:E.prune(x)};}),t=o.talk;
  const parts=[h('strong',{},o.id+' '),sel(E.PEOPLE,o.person.slice(7),v=>set(x=>{x.person='person:'+v;})),h('span',{},' called '),txt(o.name,v=>set(x=>{x.name=v;}),L.NameMax),h('span',{},' '),sel(E.POSES,o.pose||'stand',v=>set(x=>{x.pose=v==='stand'?'':v;})),chk(o.looks,on=>set(x=>{x.looks=on;}),'turns to whoever comes near'),h('span',{},' and carries '),sel(E.LIGHTS,E.LIGHTS.some(l=>l[0]===(o.shine||''))?o.shine||'':'',v=>set(x=>{if(v)x.shine=v;else delete x.shine;})),
   place(o.at,v=>set(x=>{x.at=v;})),h('span',{},' facing '),num(o.yaw,0,359,v=>set(x=>{x.yaw=v;})),h('span',{},'°'),...walksForm(j,o,set)];
  const words=(label,list,most,longest)=>{list.concat(list.length<most?['']:[]).forEach((w,k)=>parts.push(row(label+' '+(k+1),h('textarea',{rows:longest>100?2:1,maxlength:longest,value:w,on:{change:ev=>set(x=>{const l=label==='Says'?x.talk.lines:x.talk.answers,v=ev.target.value.replace(/\s+/g,' ').trim();if(v)l[k]=v;else l.splice(k,1);if(!x.talk.lines.length)x.talk.answers=[];})}}))));};
  words('Says',t.lines,8,240);if(t.lines.length)words('Answer',t.answers,3,48);
  parts.push(row('Calls out',txt(t.call,v=>set(x=>{x.talk.call=v.trim();}),60)),btn('Delete',()=>done(draft.remove('person',o.id))));p.push(h('div',{class:'jeitem'},...parts));});
 p.push(btn('Somebody at the start',()=>edit(x=>{if(x.objects.filter(o=>o.person).length>=40)return {error:'at most 40 people'};x.objects.push({id:E.freshId(x,'p'),name:'',group:'',person:'person:prepper',at:[x.start.at[0]+3,x.start.at[1],x.start.at[2]],yaw:270,lift:0,looks:true,pose:'',talk:{lines:[],answers:[],call:''}});})));
 return section('people','People ('+j.objects.filter(o=>o.person).length+')',...p);}
function camerasPanel(j){   // placed best in the game, where one sees what they show; what is said under them is written more easily here
 const p=[h('p',{class:'hint'},'For some seconds the picture is what a camera sees. One that nothing shows is part of the opening: whoever comes to the start sees it. Place them in the game, from the air.')];
 j.objects.forEach((o,i)=>{if(!o.camera)return;const set=fn=>edit(x=>{fn(x.objects[i]);return {};}),by=j.triggers.filter(t=>t.actions.some(a=>a.kind==='show'&&a.object===o.id)).map(t=>t.id);
  p.push(h('div',{class:'jeitem'},h('strong',{},o.id+' '),h('span',{},by.length?'shown by '+by.join(', '):'part of the opening'),place(o.at,v=>set(x=>{x.at=v;})),h('span',{},' looks to '),num(o.yaw,0,359,v=>set(x=>{x.yaw=v;})),h('span',{},'°, up '),num(o.tilt,-89,89,v=>set(x=>{x.tilt=v;})),h('span',{},'°'),
   row('Words',h('textarea',{rows:2,maxlength:160,value:o.text,on:{change:ev=>set(x=>{x.text=ev.target.value.replace(/\s+/g,' ').trim();})}})),num(o.seconds,2,20,v=>set(x=>{x.seconds=v;})),h('span',{},' s '),sel(E.GLIDES,o.move,v=>set(x=>{x.move=v;})),h('span',{},' lens '),sel(E.LENSES,o.lens,v=>set(x=>{x.lens=v;})),btn('Delete',()=>done(draft.remove('camera',o.id)))));});
 return section('cameras','Cameras ('+j.objects.filter(o=>o.camera).length+')',...p);}
function signsPanel(j){   // words are written more easily here than in the game
 const p=[h('p',{class:'hint'},'Words that stand in the world. A | begins a new line, up to three. One that does not stand still turns to whoever reads it. Drag them on the map.')];
 j.objects.forEach((o,i)=>{if(!o.sign)return;const set=fn=>edit(x=>{fn(x.objects[i]);return {};}),arrow=o.sign.look==='arrow';
  p.push(h('div',{class:'jeitem'},h('strong',{},o.id+' '),h('input',{type:'text',maxlength:80,size:40,value:o.sign.text,on:{change:ev=>{const t=ev.target.value.replace(/\s+/g,' ').trim();if(E.signLines(t).length)set(x=>{x.sign.text=t;});else render();}}}),
   sel(E.SIGN_LOOKS,o.sign.look,v=>set(x=>{x.sign.look=v;if(v==='arrow')x.sign.turns=true;})),sel(E.SIGN_TINTS,o.sign.tint,v=>set(x=>{x.sign.tint=v;})),
   h('span',{},' letters of '),num(o.sign.size/10,0.1,10,v=>set(x=>{x.sign.size=Math.min(100,Math.max(1,Math.round(v*10)));}),0.1),h('span',{},' m, '),num(o.lift/10,0,200,v=>set(x=>{x.lift=Math.round(v*10);}),0.1),h('span',{},' m over the ground '),
   arrow?h('span',{},'points to '):chk(!o.sign.turns,on=>set(x=>{x.sign.turns=!on;}),'stands still, its front to '),num(o.yaw,0,359,v=>set(x=>{x.yaw=v;if(x.sign.look!=='arrow')x.sign.turns=false;})),h('span',{},' degrees '),
   place(o.at,v=>set(x=>{x.at=v;})),btn('Delete',()=>done(draft.remove('sign',o.id)))));});
 p.push(btn('A sign at the start',()=>edit(x=>{if(x.objects.filter(o=>o.sign).length>=100)return {error:'at most 100 signs'};x.objects.push({id:E.freshId(x,'w'),name:'',group:'',sign:{text:x.name||'This way',size:5,tint:'blue',look:'light',turns:true},at:[x.start.at[0],x.start.at[1],x.start.at[2]+5],lift:25,yaw:0});})));
 return section('signs','Signs ('+j.objects.filter(o=>o.sign).length+')',...p);}
function picksPanel(j){   // placed best in the game, where one flies along them
 const p=[h('p',{class:'hint'},'Whoever goes, drives or flies through one has it. Crystals of one colour belong together: an objective or a trigger can ask for them. Drag them on the map.')];
 j.objects.forEach((o,i)=>{if(!o.pick)return;const set=fn=>edit(x=>{fn(x.objects[i]);return {removed:E.prune(x)};});
  p.push(h('div',{class:'jeitem'},h('strong',{},o.id+' '),sel(Object.keys(E.PICKS).map(k=>[k,E.PICKS[k][0]]),o.pick,v=>set(x=>{x.pick=v;x.back=E.PICKS[v][1];if(v==='pick:crystal'){x.tint=x.tint||'gold';x.worth=x.worth||5;delete x.first;}else{delete x.tint;delete x.worth;x.first=false;}})),
   o.tint?h('span',{},sel(E.TINTS,o.tint,v=>set(x=>{x.tint=v;})),' worth ',num(o.worth,1,100,v=>set(x=>{x.worth=v;})),' points'):chk(!!o.first,on=>set(x=>{x.first=on;}),'in a race only for whoever is first'),
   place(o.at,v=>set(x=>{x.at=v;})),h('span',{},' floats '),num(o.lift/10,0,200,v=>set(x=>{x.lift=Math.round(v*10);}),0.1),h('span',{},' m over it, there again after '),num(o.back,0,600,v=>set(x=>{x.back=v?Math.max(5,v):0;})),h('span',{},' s (0: never) '),btn('Delete',()=>done(draft.remove('pick',o.id)))));});
 p.push(btn('A crystal at the start',()=>edit(x=>{if(x.objects.filter(o=>o.pick).length>=300)return {error:'at most 300 things to pick up'};x.objects.push({id:E.freshId(x,'x'),name:'',group:'',pick:'pick:crystal',at:[x.start.at[0]+5,x.start.at[1],x.start.at[2]],lift:11,back:0,worth:5,tint:'gold'});})));
 return section('picks','Things to pick up ('+j.objects.filter(o=>o.pick).length+')',...p);}
function stagesPanel(j){
 const p=[btn('One stage: reach the checkpoints',()=>{const r=draft.deriveStage();state.message=r.error||'';render();}),h('span',{class:'hint'},' reach every checkpoint in order, then follow the route (replaces stage s1)')];
 for(const st of j.stages){const parts=[h('strong',{},'Stage '+st.id+' '),chk(st.any,on=>edit(x=>{x.stages.find(k=>k.id===st.id).any=on;}),'done when any one objective is done')];
  st.objectives.forEach((o,i)=>parts.push(objectiveForm(j,st,o,i)));
  parts.push(sel(Object.keys(OBJECTIVES).map(k=>[k,OBJECTIVES[k].label]),state.newObjective,v=>{state.newObjective=v;}),btn('Add objective',()=>edit(x=>{const s2=x.stages.find(k=>k.id===st.id);
   if(s2.objectives.length>=L.ObjectivesMax)return {error:'at most 8 objectives in a stage'};s2.objectives.push(Object.assign({kind:state.newObjective},OBJECTIVES[state.newObjective].make(x)));})),
   btn('Delete stage',()=>done(draft.remove('stage',st.id))));
  p.push(h('div',{class:'jeitem'},...parts));}
 p.push(btn('Add a stage',()=>edit(x=>{if(x.stages.length>=L.StagesMax)return {error:'at most 32 stages'};x.stages.push({id:E.freshId(x,'s'),any:false,objectives:[Object.assign({kind:x.checkpoints.length?'reach':'survive'},OBJECTIVES[x.checkpoints.length?'reach':'survive'].make(x))]});})));
 return section('stages','Stages ('+j.stages.length+' of '+L.StagesMax+')',...p);}
function triggersPanel(j){
 const p=[h('p',{class:'hint'},'A trigger runs its actions when its condition happens. Actions above "message" need the server to allow them (job_actions).')];
 for(const t of j.triggers){const parts=[h('strong',{},'Trigger '+t.id+' when '),whenForm(j,t),
  row('Who',sel([['first','the first runner'],['each','each runner'],['all','all runners'],['team','the team']],t.who,v=>edit(x=>{x.triggers.find(k=>k.id===t.id).who=v;}))),
  chk(t.once,on=>edit(x=>{const k=x.triggers.find(y=>y.id===t.id);k.once=on;k.every=on?0:30;}),'only once'),t.once?null:h('span',{},' every s ',num(t.every,L.EveryMin,3600,v=>edit(x=>{x.triggers.find(k=>k.id===t.id).every=v;})))];
  t.actions.forEach((a,i)=>parts.push(actionForm(j,t,a,i)));
  parts.push(sel(Object.keys(ACTIONS).map(k=>[k,ACTIONS[k].label]),state.newAction,v=>{state.newAction=v;}),btn('Add action',()=>edit(x=>{const k=x.triggers.find(y=>y.id===t.id);
   if(k.actions.length>=L.ActionsMax)return {error:'at most 8 actions in a trigger'};if(state.newAction==='move'&&!x.objects.some(o=>o.moves))return {error:'no piece of scenery moves in this job'};if(state.newAction==='show'&&!x.objects.some(o=>o.camera))return {error:'there is no camera in this job'};k.actions.push(Object.assign({kind:state.newAction,where:'self'},ACTIONS[state.newAction].make(state.newAction==='stage'?x:mid())));})),
   btn('Delete trigger',()=>done(draft.remove('trigger',t.id))));
  p.push(h('div',{class:'jeitem'},...parts));}
 p.push(btn('Add a trigger',()=>edit(x=>{if(x.triggers.length>=L.TriggersMax)return {error:'at most 500 triggers'};
  x.triggers.push({id:E.freshId(x,'t'),when:{kind:'after',seconds:30,sinceStage:false},who:'first',once:true,every:0,actions:[{kind:'message',where:'self',text:'Something is coming.'}]});})));
 return section('triggers','Triggers ('+j.triggers.length+' of '+L.TriggersMax+')',...p);}
function rulesPanel(j){
 const p=[h('p',{class:'hint'},'Off, a warning, a failure, or seconds added to the time. The corridor rule needs a route that must be followed.')];
 for(const name of E.RULES){const r=j.restrictions.find(x=>x.rule===name),mode=r?r.on:'off';
  const set=fn=>edit(x=>{let k=x.restrictions.find(y=>y.rule===name);fn(k);});
  const parts=[h('strong',{},name.replace(/_/g,' ')+' '),sel([['off','off'],['warn','warning'],['fail','fail the run'],['penalty','add seconds']],mode,v=>edit(x=>{
   x.restrictions=x.restrictions.filter(y=>y.rule!==name);
   if(v!=='off'){if(x.restrictions.length>=L.RestrictionsMax)return {error:'at most 16 rules'};x.restrictions.push({rule:name,on:v,team:false,seconds:name==='time_limit'?1200:0,cases:name==='min_cases'?1:0,penalty:v==='penalty'?30:0});}}))];
  if(r){if(name==='time_limit')parts.push(h('span',{},' seconds '),num(r.seconds,1,L.SecondsMax,v=>set(k=>{k.seconds=v;})));
   if(name==='min_cases')parts.push(h('span',{},' cases '),num(r.cases,1,L.CasesMax,v=>set(k=>{k.cases=v;})));
   if(r.on==='penalty')parts.push(h('span',{},' penalty s '),num(r.penalty,1,L.PenaltyMax,v=>set(k=>{k.penalty=v;})));
   parts.push(sel([['each','each runner'],['team','the team']],r.team?'team':'each',v=>set(k=>{k.team=v==='team';})));}
  p.push(h('div',{class:'jeitem'},...parts));}
 p.push(h('div',{class:'jeitem'},h('strong',{},'undisturbed '),chk(!!j.calm,on=>edit(x=>{if(on)x.calm=true;else delete x.calm;}),'enemies who live out there take no notice of whoever plays')));
 p.push(h('div',{class:'jeitem'},h('strong',{},'who it is for '),sel([['','everyone'],['bridges','Bridges'],['mules','MULEs'],['drowned','The Drowned']],j.faction||'',v=>edit(x=>{if(v)x.faction=v;else delete x.faction;}))));
 p.push(h('div',{class:'jeitem'},h('strong',{},'comes after '),sel([['','nothing'],...[...publishedList.children].filter(o=>o.value&&o.value!==j.id).map(o=>[o.value,o.textContent]),...(j.after&&![...publishedList.children].some(o=>o.value===j.after)?[[j.after,'another job']]:[])],j.after||'',v=>edit(x=>{if(v)x.after=v;else delete x.after;}))));
 p.push(h('div',{class:'jeitem'},h('strong',{},'falls '),h('span',{},'back at the last checkpoint after a fall of '),num(j.falls||0,0,50,v=>edit(x=>{if(v)x.falls=Math.max(3,v);else delete x.falls;})),h('span',{},' m (0: never)')));
 return section('rules','Rules ('+j.restrictions.length+')',...p);}
function sharePanel(j){
 const doc=E.document(j),issue=policyIssue();
 pasteBox.value=doc.job?E.encodePaste(doc.job):'';
 const p=[h('p',{},doc.job?'The job reads correctly: format '+doc.job.format+', tier '+E.tierOf(doc.job)+(E.writesSave(doc.job)?', writes saves':'')+', '+doc.text.length+' of '+L.BytesMax+' bytes.':'Not ready: '+doc.why),
  issue?h('p',{class:'warn'},'This server would refuse it: '+issue+'.'):null,
  h('div',{},btn('Download .dsjob.json',download),btn('Copy DSJ1 string',copyPaste)),pasteBox,
  h('div',{},btn('Upload to this server',upload,{disabled:!!problem()||!!issue})),uploadStatus,
  h('h4',{},'Import'),importBox,h('div',{},btn('Import',()=>importText(importBox.value)),h('input',{type:'file',accept:'.json,.txt,application/json,text/plain',on:{change:async ev=>{const f=ev.target.files&&ev.target.files[0];if(f)importText(await f.text());}}})),importStatus];
 return section('share','Share, upload and import',...p);}
// ---- The page -----------------------------------------------------------------------------------------------------------------
const toolbar=h('div',{class:'jebar'}),statusLine=h('p',{id:'jestatus',role:'status'}),polygonBar=h('div',{class:'jebar'}),panels=h('div',{id:'jepanels'});
function render(){
 const j=draft.job;
 toolbar.replaceChildren(...[['select','Select'],['start','Start'],['finish','Finish'],['checkpoint','Checkpoint'],['circle','Circle'],['polygon','Polygon'],['route','Route']].map(t=>btn(t[1],()=>setTool(t[0]),{class:state.tool===t[0]?'on':'off'})),
  h('label',{},' Height of new places (m) ',num(state.height,-L.WorldMax,L.WorldMax,v=>{state.height=v;render();},0.25)),btn('Fit',fit),btn('Zoom in',()=>{view.zoomAt(500,300,1.5);renderMap();}),btn('Zoom out',()=>{view.zoomAt(500,300,1/1.5);renderMap();}),coordText);
 polygonBar.replaceChildren();
 if(state.tool==='polygon'&&draft.polygon){const n=draft.polygon.length,pp=E.polygonProblems(draft.polygon);
  polygonBar.append(...some([h('span',{},n+' corners '),chk(state.band.on,on=>{state.band.on=on;render();},'height band'),
   state.band.on?h('span',{},num(state.band.low,-L.WorldMax,L.WorldMax,v=>{state.band.low=v;render();},0.25),' to ',num(state.band.high,-L.WorldMax,L.WorldMax,v=>{state.band.high=v;render();},0.25),' m'):null,
   btn('Close polygon',()=>{const r=draft.finishPolygon(state.band.on?state.band.low:null,state.band.on?state.band.high:null);state.message=r.error?r.error:(r.warnings||[]).join(' ');render();}),
   btn('Remove the last corner',()=>{draft.removeCorner();render();}),btn('Cancel polygon',()=>{draft.cancelPolygon();render();}),
   h('span',{class:'hint'},(pp.errors.concat(pp.warnings))[0]||'')]));}
 const problemText=problem(),issue=policyIssue();
 statusLine.replaceChildren(...some([h('span',{},problemText?'! '+problemText:('"'+j.name+'" reads correctly.')+(issue?' This server would refuse it: '+issue+'.':'')),state.message?h('span',{class:'hint'},' '+state.message):null]));
 panels.replaceChildren(jobPanel(j),placesPanel(j),areasPanel(j),peoplePanel(j),camerasPanel(j),signsPanel(j),picksPanel(j),stagesPanel(j),triggersPanel(j),rulesPanel(j),sharePanel(j));
 renderMap();}
root.append(h('p',{class:'hint'},'Draw a job on the map and publish it to this server. Click to place with the chosen tool, drag to pan, scroll to zoom; with Select, drag a place or corner to move it. X is east and N north, as on the world map; the job is checked with the same rules the server applies.'),
 toolbar,polygonBar,map,statusLine,panels);
if(host&&host.onData)host.onData(()=>{refreshPublished();loadPolicy();renderMap();});
refreshPublished();render();fit();
return {get draft(){return draft;},set draft(v){draft=v;},get view(){return view;},state,render,setTool,problem,importText,fit};
})();
)JS";}
inline std::string dashboardEditorScript(){return std::string(jobEditorCore())+jobEditorUi();}
}
