#include "scenery.h"
#include "arenaload.h"
#include "codepins.h"
#include "gamelayout.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
namespace mod::scenery {
puppet::Transform placed(const std::array<double,3>& at,float yaw,float tilt,const std::array<double,3>& middle){
    const double a=yaw*3.14159265358979/180,b=tilt*3.14159265358979/180,c=std::cos(a),s=std::sin(a),u=std::cos(b),v=std::sin(b);
    const double r[9]={c,-s,0,s*u,c*u,v,-s*v,-c*v,u};
    puppet::Transform t;for(size_t i=0;i<3;++i)t.position[i]=at[i]-middle[0]*r[i]-middle[1]*r[3+i]-middle[2]*r[6+i];
    for(size_t i=0;i<9;++i)t.rotation[i]=float(r[i]);
    return t;}
puppet::Transform compose(const puppet::Transform& a,const puppet::Transform& b){
    puppet::Transform t=a;for(size_t i=0;i<3;++i){t.position[i]=a.position[i];for(size_t k=0;k<3;++k)t.position[i]+=b.position[k]*double(a.rotation[3*k+i]);}
    for(size_t r=0;r<3;++r)for(size_t i=0;i<3;++i){double v=0;for(size_t k=0;k<3;++k)v+=double(b.rotation[3*r+k])*double(a.rotation[3*k+i]);t.rotation[3*r+i]=float(v);}
    return t;}
puppet::Transform straight(puppet::Transform t){for(size_t n=0;n<3;++n){auto* r=&t.rotation[3*n];const double l=std::sqrt(double(r[0])*r[0]+double(r[1])*r[1]+double(r[2])*r[2]);if(l>1e-6)for(size_t i=0;i<3;++i)r[i]=float(r[i]/l);}return t;}
double scaleOf(const puppet::Transform& t){return std::sqrt(double(t.rotation[6])*t.rotation[6]+double(t.rotation[7])*t.rotation[7]+double(t.rotation[8])*t.rotation[8]);}
bool identity(const puppet::Transform& t){
    for(double v:t.position)if(!(std::fabs(v)<1e-3))return false;
    for(size_t i=0;i<9;++i)if(!(std::fabs(t.rotation[i]-(i%4?0.f:1.f))<1e-4f))return false;
    return true;}
Want want(const std::string& id,const scenerykinds::Kind& k,const std::array<double,3>& at,float yaw,int lift,int tilt,bool soft){
    // A job asks for the same few hundred files again and again: their names are put together once.
    static std::unordered_map<const char*,std::pair<std::string,Uuid>> files;auto& f=files[k.name];if(f.first.empty()){f.first=scenerykinds::location(k);parseUuid(k.uuid,f.second);}
    Want w;w.id=id;w.location=f.first;w.uuid=f.second;w.soft=soft;
    w.at=placed({at[0],at[1],at[2]+lift*.1},yaw,float(tilt),{k.x*.1,k.y*.1,-k.up*.1});if(k.scale!=1)for(auto& v:w.at.rotation)v*=k.scale;
    // Its box in the world: the turned foot, and up and down as far as it is high (some reach into the ground), more when it is tilted.
    const double a=yaw*3.14159265358979/180,b=std::fabs(tilt)*3.14159265358979/180,c=std::fabs(std::cos(a)),s=std::fabs(std::sin(a)),x=k.w*.05,h=k.h*.1,y=k.d*.05+h*std::sin(b),up=h+k.d*.05*std::sin(b),z=at[2]+lift*.1;
    w.box={at[0]-x*c-y*s,at[1]-x*s-y*c,z-up,at[0]+x*c+y*s,at[1]+x*s+y*c,z+up};return w;}
size_t Set::standing() const {size_t n=0;for(auto& [id,p]:pieces_)n+=p.entity!=0;return n;}
std::vector<uint64_t> Set::entities() const {std::vector<uint64_t> v;for(auto& [id,p]:pieces_)if(p.entity)v.push_back(p.entity);return v;}
void Set::size(const Piece& p){
    if(const auto f=files_.find(p.want.location);api_.settle&&f!=files_.end()&&f->second.ready)api_.settle(p.entity,f->second.token,float(scaleOf(p.want.at)));}
void Set::back(Piece& p,uint64_t now){p.token=p.wasToken;p.entity=p.was;p.wasToken=p.was=0;p.sized=now;}
void Set::touched(const Want& w,uint64_t now){
    if(w.box[3]<=w.box[0]||!api_.changed)return;
    auto& g=ground_[w.id];g.due=now+GroundMs;
    if(g.boxes.empty()||g.boxes.back()!=w.box){if(g.boxes.size()>1)g.boxes.pop_back();g.boxes.push_back(w.box);}}   // where it was first, and where it is now
void Set::drop(Piece& p,const char* why,uint64_t now,const Log& log){
    if(p.entity&&!p.want.soft)touched(p.want,now);
    if(p.token)api_.end(p.token,p.entity);
    if(p.wasToken)api_.end(p.wasToken,p.was);
    if(log)log("SCENERY "+p.want.id+(p.entity?" taken away (":" given up on its way (")+why+")\n");
    p.token=p.entity=p.wasToken=p.was=0;}
void Set::fail(const Want& w,const std::string& why,uint64_t now,const Log& log){
    auto& f=failed_[w.id];if(!f.want.kind(w)||!f.want.place(w))f=Failure{};
    f.want=w;++f.tries;f.at=now;f.why=why;
    if(log)log("SCENERY "+w.id+" "+w.location+": "+why+(f.tries>=Tries?"; not tried again":"")+"\n");}
std::vector<std::string> Set::leaving(const std::vector<Want>& wants) const {
    std::vector<std::string> v;std::map<std::string,const Want*> by;for(auto& w:wants)by[w.id]=&w;
    for(auto& [id,p]:pieces_)if(p.entity){const auto w=by.find(id);if(w==by.end()||!w->second->kind(p.want))v.push_back(id);}
    return v;}
void Set::step(const std::vector<Want>& wants,const std::array<double,3>& focus,uint64_t world,uint64_t now,const Log& log){
    if(world!=world_){
        // Another world: what went with the old one is forgotten without a call; the files are the mod's own and stay.
        if(world_)for(auto i=pieces_.begin();i!=pieces_.end();){
            if(i->second.was)back(i->second,now);
            const bool stays=i->second.entity&&api_.alive(i->second.entity);
            if(!stays&&log)log("SCENERY "+i->first+" went with its world\n");
            if(stays)++i;else i=pieces_.erase(i);}
        world_=world;failed_.clear();ground_.clear();}
    std::map<std::string,const Want*> by;for(auto& w:wants)by[w.id]=&w;
    auto away=[&](const Want& w){return std::hypot(w.at.position[0]-focus[0],w.at.position[1]-focus[1]);};
    // One that stands and is wanted no more takes the place of a new one of its kind: what was in the hand is what is placed.
    for(auto& [id,w]:by)if(const auto have=pieces_.find(id);have==pieces_.end()||(!have->second.want.kind(*w)&&!have->second.entity))
        for(auto i=pieces_.begin();i!=pieces_.end();++i){
            const auto still=by.find(i->first);if(!i->second.entity||!i->second.want.kind(*w)||(still!=by.end()&&still->second->kind(i->second.want))||!api_.alive(i->second.entity))continue;
            Piece p=i->second;p.want.id=id;pieces_.erase(i);if(have!=pieces_.end()&&pieces_.count(id)){drop(pieces_[id],"another piece in its place",now,{});pieces_.erase(id);}
            pieces_.emplace(id,p);break;}
    // Whether they are all still there is looked at a few at a time: a look is several reads of the game's memory.
    size_t nth=0;const size_t from=looked_,many=pieces_.size();looked_=many?(looked_+LooksPerStep)%many:0;
    for(auto i=pieces_.begin();i!=pieces_.end();){
        auto& p=i->second;const auto w=by.find(i->first);const bool look=(nth+many-from%std::max<size_t>(1,many))%std::max<size_t>(1,many)<LooksPerStep;++nth;
        const char* why=w==by.end()?"not wanted":!w->second->kind(p.want)?"another piece in its place":away(*w->second)>FarMetres?"far away":nullptr;
        if(!why&&look&&p.entity&&!api_.alive(p.entity)){if(log)log("SCENERY "+i->first+" is gone: built again\n");i=pieces_.erase(i);continue;}
        if(why){drop(p,why,now,log);i=pieces_.erase(i);continue;}
        if(!w->second->place(p.want)){
            if(p.was){if(p.token)api_.end(p.token,0);back(p,now);}                       // it is still being given its size: with the one that stands
            if(p.entity){if(!api_.move(p.entity,w->second->at)){drop(p,"it could not be moved",now,log);i=pieces_.erase(i);continue;}}
            else if(p.token){
                if(w->second->moving){++i;continue;}                                    // one that never rests comes where it was asked for, and is put where it is by then
                drop(p,"moved on its way",now,log);p.at=now;}                            // asked for again at the new place, below
            const bool still=p.entity&&!p.want.soft&&!w->second->moving,grown=std::fabs(scaleOf(p.want.at)-scaleOf(w->second->at))>1e-3;if(still)touched(p.want,now);
            p.want.at=w->second->at;
            // The game moves a part by what its entity did, and an entity has no size of its own: one that is larger now has its parts put there anew.
            if(grown&&p.entity){size(p);p.sized=now;}
            p.want.box=w->second->box;if(still)touched(p.want,now);}
        // From how far it is seen it has from when it was made: one that has another size for good now is made once more, and the old one goes when the new one stands.
        if(p.sized&&p.entity&&now>=p.sized+SizedMs){p.sized=0;const double k=std::max(1.,scaleOf(p.want.at));if(!p.wasToken&&(k>p.made*1.3||k<p.made*.5)){p.wasToken=p.token;p.was=p.entity;p.token=p.entity=0;p.at=now;}}
        if(w->second->soft!=p.want.soft){p.want.soft=w->second->soft;if(p.entity){api_.soft(p.entity,p.want.soft);touched(p.want,now);}}
        ++i;}
    for(auto& [id,w]:by){
        if(pieces_.count(id)||away(*w)>NearMetres)continue;
        if(auto f=failed_.find(id);f!=failed_.end()&&f->second.want.kind(*w)&&f->second.want.place(*w)&&(f->second.tries>=Tries||now<f->second.at+RetryMs))continue;
        Piece p;p.want=*w;p.at=now;pieces_.emplace(id,p);}
    unsigned loading=0,spawned=0;for(auto& [k,f]:files_)loading+=!f.ready;
    std::map<std::string,std::string> broken;   // a file that did not come: why, for every piece of it
    for(auto& [k,f]:files_)if(!f.ready){std::string why;const auto s=api_.file(f.token,why);
        if(s==File::Ready){f.ready=true;if(log)log("SCENERY file "+k+" is here after "+std::to_string(now-f.asked)+" ms\n");}
        else if(s==File::Failed)broken[k]=why.empty()?"its file did not load":why;
        else if(now>=f.asked+FileMs)broken[k]="its file did not come within "+std::to_string(FileMs/1000)+" s";}
    for(auto i=pieces_.begin();i!=pieces_.end();){
        auto& p=i->second;if(p.entity){++i;continue;}
        const std::string key=p.want.location;auto file=files_.find(key);
        auto lost=[&](const std::string& why){
            if(p.wasToken){if(p.token)api_.end(p.token,0);back(p,now);p.sized=0;p.made=std::max(1.,scaleOf(p.want.at));if(log)log("SCENERY "+i->first+" stays as it was made: "+why+"\n");++i;return;}   // another size of it: the one that stands is as good
            const Want w=p.want;if(p.token)api_.end(p.token,0);if(p.wasToken)api_.end(p.wasToken,p.was);fail(w,why,now,log);i=pieces_.erase(i);};
        if(auto b=broken.find(key);b!=broken.end()){lost(b->second);continue;}
        if(file==files_.end()){
            if(loading>=FilesAtOnce){++i;continue;}
            std::string why;const uint64_t t=api_.open(key,p.want.uuid,why);
            if(!t){lost(why.empty()?"its file cannot be asked for":why);continue;}
            files_[key]={t,now,0,false};++loading;++i;continue;}
        if(!file->second.ready){++i;continue;}
        if(!p.token){
            if(spawned>=SpawnsPerStep){++i;continue;}
            p.token=api_.spawn(straight(p.want.at));p.at=now;++spawned;
            if(!p.token){lost("the game took no entity for it");continue;}
            ++i;continue;}
        uint64_t e=0;const auto s=api_.poll(p.token,e);
        if(s==entityspawn::Poll::Failed){lost("its entity did not come");continue;}
        if(s==entityspawn::Poll::Loading){if(now>=p.at+EntityMs){lost("its entity did not come within "+std::to_string(EntityMs/1000)+" s");continue;}++i;continue;}
        Filled f;p.made=std::max(1.,scaleOf(p.want.at));const std::string why=api_.fill(e,file->second.token,float(p.made),f);
        if(!why.empty()&&p.wasToken){api_.end(p.token,e);p.token=0;lost(why);continue;}
        if(!why.empty()){const Want w=p.want;p.entity=e;drop(p,"it could not be filled",now,{});fail(w,why,now,log);i=pieces_.erase(i);continue;}
        p.entity=e;failed_.erase(i->first);if(p.wasToken){api_.end(p.wasToken,p.was);p.wasToken=p.was=0;}
        if(std::fabs(scaleOf(p.want.at)-1)>1e-3)size(p);   // whatever it was asked for, its parts come at their own size (live fg2: figures of a few centimetres)
        if(p.want.hidden&&api_.hide)api_.hide(e);
        if(p.want.soft)api_.soft(e,true);else touched(p.want,now);
        if(log)log("SCENERY "+i->first+" stands: "+key+", "+std::to_string(f.meshes)+" mesh(es), "+std::to_string(f.inWorld)+" of "+std::to_string(f.bodies)+" bodies solid"+(f.shifted?f.shifted<0?", a shifted part of it could not be put right":", "+std::to_string(f.shifted)+" part(s) put right":"")+"\n");
        ++i;}
    size_t places=0;for(auto i=ground_.begin();i!=ground_.end();)if(now>=i->second.due){for(auto& b:i->second.boxes){api_.changed(b);++places;}i=ground_.erase(i);}else ++i;
    if(places&&log)log("SCENERY enemies plan their way anew in "+std::to_string(places)+(places==1?" place\n":" places\n"));
    // A file is let go only a while after its last piece: the pieces draw from it.
    for(auto i=files_.begin();i!=files_.end();){
        bool used=false;for(auto& [id,p]:pieces_)used|=p.want.location==i->first;
        const bool gone=broken.count(i->first)>0;
        if(used&&!gone){i->second.unused=0;++i;continue;}
        if(!i->second.unused)i->second.unused=now;
        if(gone||now>=i->second.unused+KeepFileMs){api_.close(i->second.token);if(log)log("SCENERY file "+i->first+" let go\n");i=files_.erase(i);}
        else ++i;}
}

Api nativeApi(discovery::Sampler& s,std::function<uint64_t()> porter,std::function<void(const std::string&)> log){
#ifndef _WIN32
    (void)s;(void)porter;(void)log;throw std::runtime_error("scenery needs the game (Windows)");
#else
    namespace al=arenaload;
    static const codepins::Table pins={
        {"fill a prefab entity",FillFn,{0x40,0x53,0x55,0x57,0x48,0x81,0xec,0xd0,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x84,0x24,0xa8,0x00,0x00,0x00,0x4c,0x89,0x44,0x24,0x20,0x49,0x8b,0xe8,0x48,0x8b,0xda},{{"xbox",{0x40,0x55,0x53,0x41,0x55,0x41,0x56,0x48,0x8d,0x6c,0x24,0xe8,0x48,0x81,0xec,0x18,0x01,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x45,0xf8,0x4c,0x89,0x44,0x24,0x28,0x4d,0x8b,0xf0,0x48,0x8b,0xda}}}},
        {"mark the ground",MarkGroundFn,{0x4c,0x8b,0xdc,0x55,0x56,0x41,0x57,0x48,0x81,0xec,0x10,0x01,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4},{{"xbox",{0x4c,0x8b,0xdc,0x55,0x57,0x41,0x57,0x48,0x81,0xec,0xf0,0x00,0x00,0x00,0x48,0x8b,0xb9,0x38,0x01,0x00,0x00,0x45,0x8b,0xf8,0x48,0x63,0x81,0x30,0x01,0x00,0x00,0x48,0x8b,0xea}}}},
        {"place a node",SetNodePlace,{0x40,0x53,0x48,0x83,0xec,0x70,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x44,0x24,0x60}},
        {"show the parts, locked",ShowPartsFn,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x74,0x24,0x10,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x88,0x02,0x00,0x00,0x48,0x8b,0xf9,0x48,0x8b,0xcb,0x0f,0xb6,0xf2},{{"xbox",{0x48,0x89,0x5c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x48,0x83,0xec,0x20,0x48,0x8d,0x99,0x88,0x02,0x00,0x00,0x48,0x8b,0xf9,0x48,0x8b,0xcb,0x0f,0xb6,0xf2}}}},
        {"show the parts",ShowParts,{0x48,0x89,0x5c,0x24,0x08,0x48,0x89,0x6c,0x24,0x10,0x48,0x89,0x74,0x24,0x18,0x57,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x83,0xec,0x50,0x8b,0x81,0x38,0x03,0x00,0x00},{{"xbox",{0x48,0x8b,0xc4,0x48,0x89,0x58,0x10,0x48,0x89,0x70,0x18,0x48,0x89,0x78,0x20,0x55,0x41,0x54,0x41,0x55,0x41,0x56,0x41,0x57,0x48,0x8d,0x68,0xa1,0x48,0x81,0xec,0xa0,0x00,0x00,0x00}}}},
        {"teleport entity",TeleportFn,{0x48,0x8b,0xc4,0x48,0x89,0x58,0x18,0x48,0x89,0x70,0x20,0x55,0x57,0x41,0x56,0x48,0x8d,0xa8,0x48,0xff,0xff,0xff,0x48,0x81,0xec,0xa0,0x01,0x00,0x00},{{"xbox",{0x48,0x89,0x5c,0x24,0x18,0x48,0x89,0x74,0x24,0x20,0x55,0x57,0x41,0x56,0x48,0x8d,0x6c,0x24,0xb9,0x48,0x81,0xec,0xd0,0x00,0x00,0x00,0x48,0x8b,0x05,-1,-1,-1,-1,0x48,0x33,0xc4,0x48,0x89,0x45,0x37}}}},
    };
    static codepins::Once checked;checked.require(s,pins,"scenery functions");
    const auto files=gamefile::native(s);
    auto spawn=std::make_shared<entityspawn::Api>(entityspawn::nativeApi(s,std::move(porter),log,"SCENERY"));
    auto* sp=&s;
    auto q=[sp](uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&sp->read(a,&v,8);};
    // A mesh that has no prefab: ours, one for each file, kept for good (whatever stands of it refers to it).
    struct Ours { alignas(16) std::array<unsigned char,MeshSize> mesh{};alignas(16) std::array<unsigned char,CollectionSize> list{};alignas(16) std::array<unsigned char,PrefabSize> prefab{};uint64_t first=0; };
    auto ours=std::make_shared<std::map<uint64_t,std::unique_ptr<Ours>>>();
    auto wrapped=[sp,ours](uint64_t file,uint64_t mesh)->uint64_t{
        auto& o=(*ours)[file];const auto set=[](auto& at,uint64_t where,auto v){std::memcpy(at.data()+where,&v,sizeof v);};
        if(!o){o=std::make_unique<Ours>();
            set(o->mesh,0,uint64_t(sp->base+MeshVtable));set(o->mesh,References,KeptReferences);const float one=1;for(int i=0;i<3;++i)set(o->mesh,NodePlace+24+16*uint64_t(i),one);   // at the piece's own place, as it lies in its file
            o->first=reinterpret_cast<uint64_t>(o->mesh.data());
            set(o->list,0,uint64_t(sp->base+al::CollectionClass));set(o->list,References,KeptReferences);set(o->list,al::CollectionCount,int32_t(1));set(o->list,al::CollectionCount+4,int32_t(1));set(o->list,al::CollectionArray,reinterpret_cast<uint64_t>(&o->first));
            set(o->prefab,0,uint64_t(sp->base+PrefabVtable));set(o->prefab,References,KeptReferences);set(o->prefab,PrefabCollection,reinterpret_cast<uint64_t>(o->list.data()));}
        set(o->mesh,MeshResource,mesh);return reinterpret_cast<uint64_t>(o->prefab.data());};
    // The prefab of a file that is here: its class, and a collection with something in it. 0 with the reason otherwise.
    auto prefab=[sp,q,files,wrapped](uint64_t file,std::string& why)->uint64_t{
        const uint64_t o=files.object(file,why);uint64_t vt=0,c=0,cvt=0;if(!o)return 0;
        if(q(o,vt)&&(vt==sp->base+LodMeshVtable||vt==sp->base+StaticMeshVtable||vt==sp->base+MultiMeshVtable))return wrapped(file,o);
        if(!q(o,vt)||(vt!=sp->base+PrefabVtable&&vt!=sp->base+DsPrefabVtable)){why="the file's object is not a prefab";return 0;}
        std::vector<uint64_t> all;
        if(!q(o+PrefabCollection,c)||!c||!q(c,cvt)||cvt!=sp->base+al::CollectionClass||!al::collectionObjects(*sp,c,all)||all.empty()){why="the prefab has nothing in it";return 0;}
        return o;};
    auto count=[sp](uint64_t at){int32_t n=0;return sp->read(at,&n,4)&&n>=0&&n<65536?int(n):-1;};
    auto stands=[sp,q,spawn](uint64_t e){uint64_t flags=0,p=0;
        return spawn->alive(e)&&q(e+game::Entity::Flags,flags)&&(flags&bosstrap::leave::InWorld)&&q(e+HeldPrefab,p)&&p;};
    // Which mesh or body of the filled entity is which of the prefab's (the game goes through them in this order), and which
    // of them the file has somewhere else than at the piece's own place. How many were put right; -1: the two do not match.
    struct Part {uint64_t from=0;puppet::Transform at;bool shifted=false;};
    using Walk=std::function<bool(uint64_t,const puppet::Transform&,unsigned,std::vector<Part>&,std::vector<Part>&)>;
    auto walk=std::make_shared<Walk>();
    *walk=[sp,q,walk=std::weak_ptr<Walk>(walk)](uint64_t p,const puppet::Transform& at,unsigned depth,std::vector<Part>& meshes,std::vector<Part>& bodies){
        uint64_t c=0;std::vector<uint64_t> all;if(depth>8||!q(p+PrefabCollection,c)||!c||!al::collectionObjects(*sp,c,all))return false;
        for(uint64_t o:all){uint64_t vt=0;puppet::Transform own;if(!q(o,vt))return false;
            const bool mesh=vt==sp->base+MeshVtable||vt==sp->base+DsMeshVtable||vt==sp->base+AnimatedMeshVtable,body=vt==sp->base+BodyVtable||vt==sp->base+TriggerVtable,nested=vt==sp->base+NestedVtable;if(!mesh&&!body&&!nested)continue;
            const uint64_t from=o+(body?BodyPlace:NodePlace);if(!sp->read(from,own.position.data(),24)||!sp->read(from+24,own.rotation.data(),36))return false;
            const auto there=compose(at,own);
            if(nested){uint64_t in=0;const auto again=walk.lock();if(!q(o+NestedPrefab,in)||!again||(in&&!(*again)(in,there,depth+1,meshes,bodies)))return false;}
            else (mesh?meshes:bodies).push_back({o,there,!identity(own)});}
        return meshes.size()<20000&&bodies.size()<20000;};
    auto putRight=[sp,q,count,walk](uint64_t e,uint64_t p,bool all=false,float size=1){
        puppet::Transform at;std::vector<Part> meshes,bodies;uint64_t ms=0,bs=0;
        if(!sp->read(e+game::Entity::Position,at.position.data(),24)||!sp->read(e+game::Entity::Rotation,at.rotation.data(),36))return -1;
        at=straight(at);for(auto& v:at.rotation)v*=size;   // the game's own way to put an entity somewhere takes any size out again, so the parts are told
        if(!(*walk)(p,at,0,meshes,bodies))return -1;
        int n=0;for(auto& x:meshes)n+=all||x.shifted;for(auto& x:bodies)n+=all||x.shifted;if(!n)return 0;
        if(int(meshes.size())!=count(e+Meshes)||int(bodies.size())!=count(e+Bodies)||(!meshes.empty()&&!q(e+MeshArray,ms))||(!bodies.empty()&&!q(e+BodyArray,bs)))return -1;
        auto same=[&](uint64_t list,const std::vector<Part>& parts,uint64_t resource){for(size_t i=0;i<parts.size();++i){uint64_t x=0,a=0,b=0;if(!q(list+8*i,x)||!q(x+resource,a)||!q(parts[i].from+resource,b)||a!=b)return false;}return true;};
        if(!same(ms,meshes,MeshResource)||!same(bs,bodies,BodyResource))return -1;
        for(int kind=0;kind<2;++kind)for(size_t i=0;i<(kind?bodies:meshes).size();++i){const auto& x=(kind?bodies:meshes)[i];if(!all&&!x.shifted)continue;
            uint64_t o=0,vt=0,fn=0;if(!q((kind?bs:ms)+8*i,o)||!q(o,vt)||vt!=sp->base+(kind?BodyVtable:MeshVtable)||!q(vt+(kind?SetBodyPlaceSlot:MeshMovedSlot),fn)||fn!=sp->base+(kind?SetBodyPlace:MeshMoved))return -1;
            alignas(16) puppet::Transform to=x.at;if(kind)for(auto& v:to.rotation)v/=size;   // what one runs into stays straight
            if(kind)reinterpret_cast<void(*)(uint64_t,const void*,uint8_t)>(fn)(o,&to,0);
            else{reinterpret_cast<void(*)(uint64_t,const void*)>(sp->base+SetNodePlace)(o,&to);reinterpret_cast<void(*)(uint64_t)>(fn)(o);}}
        return n;};
    Api a;
    a.open=files.open;
    a.file=[prefab](uint64_t f,std::string& why){return prefab(f,why)?File::Ready:why.empty()?File::Loading:File::Failed;};
    a.close=files.close;
    a.spawn=[spawn](const puppet::Transform& t){Uuid u{};parseUuid(EmptyUuid,u);return spawn->begin(EmptyPath,u.data(),t);};
    a.poll=[spawn](uint64_t t,uint64_t& e){return spawn->poll(t,e);};
    // A mesh takes over from how far it is seen, and in how much detail, from its resource in the moment it is made. For one that is drawn larger the numbers there are larger for as long as that takes; then they are the game's again.
    struct Further {
        discovery::Sampler* sp;std::map<uint64_t,float> had;
        ~Further(){for(auto& [at,v]:had)*reinterpret_cast<float*>(at)=v;}
        void one(uint64_t at,float times){float v=0;MEMORY_BASIC_INFORMATION i;if(had.count(at)||!sp->read(at,&v,4)||!std::isfinite(v)||v<=0||v>1e5f||VirtualQuery(reinterpret_cast<const void*>(at),&i,sizeof i)!=sizeof i||(i.Protect&0xff)!=PAGE_READWRITE)return;
            had[at]=v;*reinterpret_cast<float*>(at)=std::max(v,std::min(v*times,DrawnMost));}
        void mesh(uint64_t m,float times,unsigned depth=0){
            uint64_t vt=0,list=0,x=0;int32_t n=0;const auto q=[this](uint64_t a,uint64_t& v){v=0;return a&&a<0x800000000000ULL&&sp->read(a,&v,8);};if(depth>4||!q(m,vt))return;
            const bool lod=vt==sp->base+LodMeshVtable,multi=vt==sp->base+MultiMeshVtable;if(!lod&&!multi)return;
            if(!sp->read(m+(lod?LodParts:MultiParts),&n,4)||n<0||n>4096||!q(m+(lod?LodList:MultiList),list))return;
            if(lod)one(m+LodFar,times);
            for(int32_t k=0;k<n;++k){const uint64_t at=list+uint64_t(k)*(lod?LodPart:8);if(lod)one(at+LodFrom,times);if(q(at,x)&&x!=m)mesh(x,times,depth+1);}}
    };
    a.fill=[sp,q,prefab,spawn,count,putRight,walk](uint64_t e,uint64_t f,float times,Filled& out)->std::string{
        uint64_t vt=0,held=0,world=0;std::string why;
        if(!spawn->alive(e)||!q(e,vt)||vt!=sp->base+EntityVtable)return "the entity is not the game's empty one";
        if(!q(e+HeldPrefab,held)||held)return "the entity has something in it already";
        if(!q(sp->base+RenderWorld,world)||!q(world,vt)||vt!=sp->base+RenderWorldVtable)return "there is no picture to put it in";
        if(!q(sp->base+PhysicsWorld,world)||!q(world,vt)||vt!=sp->base+PhysicsWorldVtable)return "there is no ground to put it on";
        uint64_t p=prefab(f,why);if(!p)return why.empty()?"its file is no longer here":why;
        {Further further{sp,{}};
         if(times>1.001f){std::vector<Part> meshes,bodies;uint64_t m=0;if((*walk)(p,puppet::Transform{},0,meshes,bodies))for(auto& x:meshes)if(q(x.from+MeshResource,m)&&m)further.mesh(m,times);}
         reinterpret_cast<void(*)(uint64_t,uint64_t*,uint64_t,uint8_t)>(sp->base+FillFn)(e,&p,e+game::Entity::Position,0);}
        if(!q(e+HeldPrefab,held)||held!=p)return "the game did not take it";
        out.shifted=putRight(e,p);out.meshes=count(e+Meshes);out.bodies=count(e+Bodies);uint64_t list=0;
        if(out.bodies>0&&q(e+BodyArray,list))for(int i=0;i<out.bodies;++i){uint64_t b=0;int32_t at=-1;if(q(list+8*uint64_t(i),b)&&sp->read(b+BodyIndex,&at,4)&&at!=-1)++out.inWorld;}
        return out.meshes>0||out.bodies>0?std::string():"nothing of it came out";};
    a.alive=stands;
    a.move=[sp,stands](uint64_t e,const puppet::Transform& t){
        if(!stands(e))return false;
        alignas(16) puppet::Transform at=straight(t);reinterpret_cast<void(*)(uint64_t,const void*,uint8_t,uint8_t)>(sp->base+TeleportFn)(e,&at,0,0);return true;};   // as given: not put on the ground
    a.settle=[stands,prefab,putRight](uint64_t e,uint64_t f,float size){std::string why;if(size>0&&stands(e))if(const uint64_t p=prefab(f,why))putRight(e,p,true,size);};
    // As the game does with an invisible one: its bodies stay where they are, on the layer nothing meets, and get their own back.
    a.soft=[sp,q,stands,count](uint64_t e,bool on){
        const int n=stands(e)?count(e+Bodies):0,m=n?count(e+Layers):0;uint64_t list=0,layers=0;
        if(n<=0||m<n||!q(e+BodyArray,list)||!q(e+LayerArray,layers))return;
        for(int i=0;i<n;++i){uint64_t b=0,vt=0,set=0;uint32_t own=0;
            if(!q(list+8*uint64_t(i),b)||!q(b,vt)||vt!=sp->base+BodyVtable||!q(vt+SetLayerSlot,set)||set!=sp->base+SetLayer||!sp->read(layers+4*uint64_t(i),&own,4))continue;
            reinterpret_cast<void(*)(uint64_t,uint32_t)>(set)(b,on?NoTouch:own);}};
    a.hide=[sp,stands,soft=a.soft](uint64_t e){if(!stands(e))return;reinterpret_cast<void(*)(uint64_t,uint8_t)>(sp->base+ShowPartsFn)(e,0);soft(e,false);};
    a.bodies=[q,stands,count](uint64_t e){
        std::vector<uint64_t> v;const int n=stands(e)?count(e+Bodies):0;uint64_t list=0;if(n<=0||!q(e+BodyArray,list))return v;
        for(int i=0;i<n;++i){uint64_t b=0;if(q(list+8*uint64_t(i),b)&&b)v.push_back(b);}
        return v;};
    a.changed=[sp,q](const Box& b){
        for(size_t i=0;i<3;++i)if(!std::isfinite(b[i])||!std::isfinite(b[3+i])||b[3+i]<b[i]||b[3+i]-b[i]>MarkMost||std::fabs(b[i])>200000)return;
        uint64_t ai=0,vt=0,nav=0;int32_t types=0;   // looked up every time: a load takes both away
        if(!q(sp->base+AiManager,ai)||!ai||!q(ai,vt)||vt!=sp->base+AiManagerVtable||!q(ai+NavBuilder,nav)||!nav||!q(nav,vt)||vt!=sp->base+NavBuilderVtable||!sp->read(nav+NavTypes,&types,4)||types<1||types>64)return;
        for(double x=b[0];x<=b[3];x+=MarkMetres)for(double y=b[1];y<=b[4];y+=MarkMetres){
            alignas(16) const double part[6]={x,y,b[2],std::min(b[3],x+MarkMetres),std::min(b[4],y+MarkMetres),b[5]};
            reinterpret_cast<void(*)(uint64_t,const double*,int32_t)>(sp->base+MarkGroundFn)(nav,part,0);}};
    a.end=[spawn](uint64_t t,uint64_t e){spawn->end(t,e);};
    return a;
#endif
}
}
