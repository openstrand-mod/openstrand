// Scenery that moves (motion.h, docs/design/moving.md): where each piece is in this moment of the run, every frame, and Sam with the one he stands on.
#include "runtime.h"
#include "runtime_headers.h"
#include "decks.h"
#include "gamelayout.h"
#include "motion.h"
#include "scenery.h"
#include "wildpins.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <set>
#include <sstream>
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {
constexpr uint64_t OnGround=0x111;          // of the game's walking mover (HumanoidMover): it has ground under him (the handler of MsgGetFloorInfo, 0x3608420)
constexpr double GoneMetres=40;             // a piece that is so far off in one step did not go there: its run is over, or begins anew
constexpr uint64_t AirMs=4000;              // so long after he left one he has its speed, while he is in the air
bool same(const mod::puppet::Transform& a,const mod::puppet::Transform& b){
    for(size_t i=0;i<3;++i)if(std::fabs(a.position[i]-b.position[i])>1e-4)return false;
    for(size_t i=0;i<9;++i)if(std::fabs(a.rotation[i]-b.rotation[i])>1e-5f)return false;
    return true;}
}
struct Runtime::Movers {
    struct Car { mod::motion::Vec3 floor{};std::string on;std::optional<mod::puppet::Transform> at;unsigned put=0; };   // on, at: one that stands there: on which piece, and where on it; put: how often it had to be put there
    struct One { mod::movekinds::Moves moves;std::string way;mod::motion::Motion motion;mod::motion::Piece piece;mod::motion::Told told;mod::puppet::Transform is,was;bool lab=false,known=false,went=false;uint64_t settled=0;double from=0;uint64_t entity=0;std::vector<uint64_t> bodies;const std::vector<mod::puppet::Transform>* decks=nullptr;size_t decksIn=0;   // decks: hidden floors that go with it, and how many of them stand
        bool has(uint64_t body) const {return std::find(bodies.begin(),bodies.end(),body)!=bodies.end();} };
    std::map<std::string,std::shared_ptr<mod::track::Bed>> beds;   // the land along each route, by the route
    std::map<std::string,One> all;bool carry=true;std::string on;uint64_t tracedAt=0,traceUntil=0;unsigned moved=0;
    std::vector<mod::motion::Vec3> carsAt;std::map<uint64_t,Car> cars;                               // vehicles that stand on one, and how fast it went under them
    double at=0,last=-1;uint64_t thrownAt=0,leftAt=0;mod::motion::Vec3 speed{};      // when the pieces were moved last; the last second of the run that was asked for; when one threw him; when he left the ground of one, and how fast that went
    // How far one is on its way at so many seconds of the run: by the clock, or as far as those who are with it have brought it (escort.h).
    double part(const One& m,double at,const mod::jobs::Runner* r) const {return m.moves.with?r?r->rolled(m.moves.path,double(run)+at*1000):0:mod::motion::along(m.motion,std::max(0.,at),m.told);}
    uint64_t run=0;std::optional<double> clock;std::set<std::string> shown;double shownFrom=0;   // the run these belong to, by when it began; the run's clock against the counter; what a builder has chosen, which moves for him, and since when
};
// Seconds of the run by the fine clock (the run counts in steps of a sixteenth of a second); less than 0: none is under way.
double Runtime::moversTime(){
    auto& v=*movers;const auto* run=jobGlue?jobGlue->runner():nullptr;const uint64_t began=run?run->startedMs():0;const double us=double(mod::nowUs())/1e6;
    if(!began){
        if(run&&run->state()==mod::jobs::State::Finished&&v.last>=0)return v.last;                 // over: each stays where it was then, for as long as it stands
        v.run=0;v.clock.reset();return v.last=-1;}
    const double off=us-double(mod::nowMs())/1e3;                              // never less than the true difference, up to a step more
    if(v.run!=began||!v.clock){v.run=began;v.clock=off;for(auto& [id,m]:v.all)m.told={};}
    else *v.clock=off<*v.clock?off:*v.clock+(off-*v.clock)*.0005;
    return v.last=std::max(0.,us-*v.clock-double(began)/1e3);}
// The pieces of the job that move. What stands is wanted where it is now, not where it rests.
void Runtime::moversWant(std::vector<mod::scenery::Want>& wants,const mod::jobs::Job* job,std::vector<Shining>& shining){
    const bool some=job&&mod::jobs::moving(*job);if(!some&&!movers)return;
    if(!movers)movers=std::make_shared<Movers>();
    auto& v=*movers;const double t=moversTime();
    if(some)for(auto& o:job->objects)if(o.moves.any())if(const auto* k=mod::scenerykinds::find(o.structure)){auto& m=v.all[o.id];const auto& p=o.spawn.at;if(m.lab)continue;
        const mod::jobs::Path* way=nullptr;if(mod::movekinds::routed(o.moves))for(auto& r:job->paths)if(r.id==o.moves.path)way=&r;
        const std::string is=way?std::string(mod::jobs::pathModeName(way->mode))+" "+way->points:std::string();
        if(m.moves!=o.moves||m.way!=is){m.moves=o.moves;m.way=is;m.motion=mod::movekinds::motionOf(o.moves);m.told={};
            if(way)m.motion.track=std::make_shared<const mod::track::Track>(mod::jobs::trackOf(*way,o.moves.with>0));
            if(way&&!o.moves.level){auto& b=v.beds[way->id+" "+is];if(!b)b=std::make_shared<mod::track::Bed>();m.motion.bed=b;m.motion.wheels=std::max(k->w,k->d)*.1*.36;}}
        m.piece.foot={p.x,p.z,p.y+o.lift*.1};m.piece.yaw=o.yaw;m.piece.size={k->w*.1,k->d*.1,k->h*.1};m.decks=&mod::decks::on(*k);}
    for(auto i=v.all.begin();i!=v.all.end();){bool there=i->second.lab;if(some&&!there)for(auto& o:job->objects)there|=o.id==i->first&&o.moves.any();if(there)++i;else i=v.all.erase(i);}
    // What a builder has chosen shows him what it does; the rest waits for the run.
    std::set<std::string> shown;if(t<0&&editor&&editor->active()&&!editor->dragging())for(auto& id:editor->selected())if(v.all.count(id))shown.insert(id);
    if(shown!=v.shown){v.shown=std::move(shown);v.shownFrom=double(mod::nowUs())/1e6;}
    for(auto& w:wants)if(const auto i=v.all.find(w.id);i!=v.all.end()){auto& m=i->second;
        if(!m.known||!same(m.piece.at,w.at)){m.piece.at=w.at;if(!m.entity||!m.known)m.is=w.at;m.known=true;
            if(m.lab)for(auto& k:mod::scenerykinds::Kinds)if(mod::scenerykinds::location(k)==w.location){m.piece.size={k.w*.1,k.d*.1,k.h*.1};
                m.piece.foot={(w.box[0]+w.box[3])/2,(w.box[1]+w.box[4])/2,w.box[5]-k.h*.1};m.piece.yaw=std::atan2(double(w.at.rotation[3]),double(w.at.rotation[4]))*57.29577951308232;break;}}
        if(!m.entity&&!m.lab)m.is=t>=0?mod::motion::place(m.motion,m.piece,v.part(m,t,jobGlue?jobGlue->runner():nullptr)):m.piece.at;   // it comes into sight where it is by now
        w.at=m.is;w.moving=true;for(auto& s:shining)if(s.id==w.id)s.at=m.is;}
    // Its floors are where it is by now.
    for(auto& w:wants)if(w.hidden)if(const auto cut=w.id.rfind("/deck");cut!=std::string::npos)if(const auto i=v.all.find(w.id.substr(0,cut));i!=v.all.end()&&i->second.decks&&i->second.known){
        const size_t n=size_t(std::atoi(w.id.c_str()+cut+5));if(n<i->second.decks->size()){w.at=mod::motion::from(i->second.is,(*i->second.decks)[n]);w.moving=true;}}}
// Another player is shown some moments late, and what he stands on has gone on since: he would stand beside it. Where he is on it now, if that is what he stood on.
mod::puppet::Transform Runtime::moversOn(const mod::puppet::Transform& at,uint64_t player,double lateMs){
    if(!movers||movers->all.empty()||!scenerySet)return at;
    auto& v=*movers;const double run=moversTime();if(run<0)return at;
    const auto* s=shownOf(player);const double late=(lateMs+(s?double(s->render.delayMs):0))/1e3;const auto ray=rays();if(!ray)return at;
    for(auto& [id,m]:v.all){
        if(!m.entity||m.lab)continue;
        const auto was=mod::motion::place(m.motion,m.piece,v.part(m,run-late,jobGlue?jobGlue->runner():nullptr));if(same(was,m.is))continue;
        const auto on=mod::motion::carried(was,m.is,at);const auto& p=on.position;
        mod::motion::Vec3 mid=m.piece.foot;mid[2]+=m.piece.size[2]*.5;mid=mod::motion::carried(m.piece.at,m.is,mid);
        if(std::hypot(mid[0]-p[0],mid[1]-p[1],mid[2]-p[2])>.5*std::hypot(m.piece.size[0],m.piece.size[1],m.piece.size[2])+2)continue;
        const auto h=ray({p[0],p[1],p[2]+.6},{p[0],p[1],p[2]-.8},mod::groundz::WalkLayer);if(h)for(auto& x:*h)if(m.has(x.body))return on;}
    return at;}
// The moving piece somebody at this place stands on, "" none; and where that piece is now.
std::string Runtime::moversUnder(const std::array<double,3>& p){
    if(!movers||movers->all.empty())return {};
    const auto ray=rays();const auto h=ray?ray({p[0],p[1],p[2]+.5},{p[0],p[1],p[2]-.6},mod::groundz::WalkLayer):std::nullopt;const mod::groundz::Hit* top=nullptr;if(h)for(auto& x:*h)if(!top||x.at[2]>top->at[2])top=&x;
    if(top)for(auto& [id,m]:movers->all)if(m.has(top->body))return id;
    return {};}
// The moving piece that a strand holds on to there, "" none.
std::string Runtime::moversMet(const std::array<double,3>& from,const std::array<double,3>& at){
    if(!movers||movers->all.empty())return {};
    const double x=at[0]-from[0],y=at[1]-from[1],z=at[2]-from[2],l=std::sqrt(x*x+y*y+z*z),k=l>.1?(l+.4)/l:0;const auto ray=rays();const auto h=ray&&k>0?ray(from,{from[0]+x*k,from[1]+y*k,from[2]+z*k},mod::groundz::WalkLayer):std::nullopt;
    const mod::groundz::Hit* best=nullptr;double least=.6;if(h)for(auto& q:*h){const double d=std::sqrt((q.at[0]-at[0])*(q.at[0]-at[0])+(q.at[1]-at[1])*(q.at[1]-at[1])+(q.at[2]-at[2])*(q.at[2]-at[2]));if(d<least){least=d;best=&q;}}
    if(best)for(auto& [id,m]:movers->all)if(m.has(best->body))return id;
    return {};}
const mod::puppet::Transform* Runtime::moversIs(const std::string& id) const {if(!movers)return nullptr;const auto i=movers->all.find(id);return i==movers->all.end()||!i->second.entity?nullptr:&i->second.is;}
void Runtime::moversFrame(){
    if(!movers||movers->all.empty()||!scenerySet||!sampler)return;
    using mod::motion::Vec3;auto& v=*movers;const uint64_t now=mod::nowMs(),me=anchorNow().entity;const double fine=double(mod::nowUs())/1e6,dt=v.at>0?std::clamp(fine-v.at,.002,.2):0;v.at=fine;
    const double run=moversTime();
    if(jobGlue)for(auto& id:jobGlue->takeTold())if(const auto i=v.all.find(id);i!=v.all.end()&&run>=0&&i->second.motion.told){auto& m=i->second;m.told=mod::motion::tell(m.motion,run,m.told);note(("MOVES "+id+(m.told.there?" is told to go\n":" is told to come back\n")).c_str());}
    // How far each is on its way in this moment.
    const auto part=[&](const std::string& id,const Movers::One& m){
        if(m.lab)return mod::motion::along(m.motion,fine-m.from,m.told);
        if(run>=0)return v.part(m,run,jobGlue?jobGlue->runner():nullptr);
        if(!v.shown.count(id))return 0.;
        auto x=m.motion;x.told=false;if(x.how==mod::motion::How::Route&&x.track&&x.track->ends()==mod::track::Ends::Once&&x.pace>0)return mod::motion::along(x,std::fmod(std::max(0.,fine-v.shownFrom-.6),x.track->length()/x.pace+4),{});   // one that goes there once: shown again and againif(v.shown.size()==1)x.after=0;if(m.motion.told&&x.how==mod::motion::How::Slide)x.wait=std::clamp(x.wait,1u,3u);
        return mod::motion::along(x,fine-v.shownFrom-.6);};
    for(auto& [id,m]:v.all){const uint64_t e=m.known?scenerySet->entity(id):0;size_t in=0;if(e&&m.decks)for(size_t n=0;n<m.decks->size();++n)in+=scenerySet->entity(mod::decks::id(id,n))!=0;
        if(e!=m.entity||in!=m.decksIn){m.entity=e;m.decksIn=in;m.bodies=e?scenerySet->bodies(id):std::vector<uint64_t>();if(in)for(size_t n=0;n<m.decks->size();++n){const auto more=scenerySet->bodies(mod::decks::id(id,n));m.bodies.insert(m.bodies.end(),more.begin(),more.end());}}}
    const auto pose=me?mod::puppet::readEntityPose(*sampler,me):mod::Pose{};   // where he is in this frame, not when he was last looked at
    const auto ray=rays();const bool his=ray&&pose.available&&pose.coherent&&!inEvent&&!rider.riding()&&!wildHeld()&&!beastSits()&&!(localVehicle.riding&&localVehicle.at+1500>now)&&passengerReady()&&passengerApi.exactSeat;
    // The land along their routes, a little before they are there: some places in every frame.
    if(ray){unsigned looks=6;for(auto& [id,m]:v.all){if(!looks||!m.motion.bed||!m.motion.track||!m.entity)continue;
        const double at=part(id,m),reach=m.motion.wheels+9;double off=0;if(m.motion.train){const auto a=m.motion.track->at(0);for(size_t i=0;i<2;++i)off+=(m.piece.foot[i]-a.at[i])*a.ahead[i];}
        looks-=std::min(looks,m.motion.bed->look(*m.motion.track,at+off-reach,at+off+reach,[&](const Vec3& q)->std::optional<double>{const auto h=ray({q[0],q[1],q[2]+5},{q[0],q[1],q[2]-6},mod::groundz::MuleLayer);std::optional<double> z;if(h)for(auto& x:*h){bool its=false;for(auto& [n,o]:v.all)its|=o.has(x.body);if(!its&&(!z||x.at[2]>*z))z=x.at[2];}return z;},looks));}}
    auto who=mod::puppet::transform(pose);const auto first=who;auto& p=who.position;
    // What he stands on. The game's own mover knows where his floor is, but not whose it is (HumanoidMover +0xb8 is nothing on these: live lb1).
    std::string on;uint64_t under=0;
    if(his){const auto h=ray({p[0],p[1],p[2]+.5},{p[0],p[1],p[2]-.6},mod::groundz::WalkLayer);
        const mod::groundz::Hit* top=nullptr;if(h)for(auto& x:*h)if(!top||x.at[2]>top->at[2])top=&x;
        if(top){under=top->body;for(auto& [id,m]:v.all)if(m.has(under))on=id;}}
    std::optional<mod::motion::Bump> hit;std::string by;
    for(auto& [id,m]:v.all){
        m.went=false;if(!m.entity)continue;
        const auto to=mod::motion::place(m.motion,m.piece,part(id,m));if(same(to,m.is)){if(id==on)v.speed={};continue;}
        const auto was=m.is;if(!scenerySet->carry(id,to))continue;
        if(m.decksIn)for(size_t n=0;n<m.decks->size();++n)scenerySet->carry(mod::decks::id(id,n),mod::motion::from(to,(*m.decks)[n]));
        if(now>=m.settled+20000){if(m.settled){scenerySet->settle(id);if(m.decksIn)for(size_t n=0;n<m.decks->size();++n)scenerySet->settle(mod::decks::id(id,n));}m.settled=now;}
        m.is=to;m.was=was;m.went=true;++v.moved;if(!his||!v.carry)continue;
        if(id==on&&std::hypot(to.position[0]-was.position[0],to.position[1]-was.position[1],to.position[2]-was.position[2])>GoneMetres){v.speed={};v.leftAt=0;if(!flyEditing)letDown("what he stood on is somewhere else at once");continue;}
        if(id==on){const auto before=p;who=mod::motion::carried(was,to,who);if(dt>0)for(size_t i=0;i<3;++i)v.speed[i]=(p[i]-before[i])/dt;v.leftAt=now;continue;}
        // Does it come at him? Only one that is near enough is asked.
        Vec3 mid=m.piece.foot;mid[2]+=m.piece.size[2]*.5;mid=mod::motion::carried(m.piece.at,to,mid);
        if(std::hypot(mid[0]-p[0],mid[1]-p[1],mid[2]-p[2])>.5*std::hypot(m.piece.size[0],m.piece.size[1],m.piece.size[2])+4)continue;
        const auto b=mod::motion::bump(was,to,p,dt,[&](const Vec3& a,const Vec3& z)->std::optional<double>{const auto h=ray(a,z,mod::groundz::WalkLayer);double least=1e9;if(h)for(auto& x:*h)if(m.has(x.body))least=std::min(least,std::hypot(x.at[0]-a[0],x.at[1]-a[1],x.at[2]-a[2]));return least<1e8?std::optional<double>(least):std::nullopt;});
        if(b&&(!hit||b->thrown)){hit=b;by=id;}}
    if(his&&v.carry){
        // He jumped off one, or walked over its edge: in the air he keeps the speed it had.
        uint8_t ground=1;uint64_t mover=0;if(on.empty()&&v.leftAt&&now<v.leftAt+AirMs&&dt>0&&sampler->read(me+mod::game::Entity::Mover,&mover,8)&&mover&&sampler->read(mover+OnGround,&ground,1)&&!ground)for(size_t i=0;i<2;++i)p[i]+=v.speed[i]*dt;
        else if(on.empty())v.leftAt=0;
        if(hit&&hit->thrown){if(now>=v.thrownAt+900){v.thrownAt=now;wildToss(p,hit->speed);char b[160];std::snprintf(b,sizeof b,"MOVES %s throws him, %.0f km/h\n",by.c_str(),std::hypot(hit->speed[0],hit->speed[1])*3.6);note(b);}}
        else{
            if(hit){const Vec3 a{p[0],p[1],p[2]+.9},z{p[0]+hit->by[0]*1.5,p[1]+hit->by[1]*1.5,p[2]+.9};const auto h=ray(a,z,mod::groundz::WalkLayer);bool free=true;if(h)for(auto& x:*h){bool its=false;for(auto& [id,m]:v.all)its|=id==by&&m.has(x.body);free&=its;}
                if(free)for(size_t i=0;i<2;++i)p[i]+=hit->by[i];}
            // Nothing takes him into the land or through a wall that does not move itself (live 2026-12-25: a wagon that ran into a slope left him in it to the hips): he stays where he was, and it goes on without him.
            if(!same(who,first)){const auto solid=[&](const Vec3& a,const Vec3& z){const auto h=ray(a,z,mod::groundz::WalkLayer);if(h)for(auto& x:*h){bool its=false;for(auto& [id,m]:v.all)its|=m.has(x.body);if(!its)return true;}return false;};
                const auto& f=first.position;const double x=p[0]-f[0],y=p[1]-f[1],far=std::hypot(x,y);
                if((far>1e-4&&solid({f[0],f[1],f[2]+1.1},{p[0]+x/far*.35,p[1]+y/far*.35,p[2]+1.1}))||solid({p[0],p[1],p[2]+2.1},{p[0],p[1],p[2]+.5})){who=first;v.speed={};}
                else if(!(passengerApi.along&&passengerApi.along(me,who)))passengerApi.exactSeat(me,who);}}}   // (a teleport ends his jump in every frame: only where the game's setters are not known)
    if(v.carry)moversVehicles(dt);
    if(on!=v.on){v.on=on;note(("MOVES he stands on "+(on.empty()?std::string("nothing that moves"):on)+"\n").c_str());}
    if(now<v.traceUntil&&now>=v.tracedAt+100){v.tracedAt=now;std::ostringstream s;s<<std::fixed<<std::setprecision(3)<<"MOVES at "<<fine<<" run "<<run<<" sam "<<p[0]<<" "<<p[1]<<" "<<p[2]<<" on "<<(on.empty()?"-":on)<<(hit?hit->thrown?" thrown":" pushed":"");
        {uint64_t mover=0;uint8_t ground=9;float rise=0;if(me&&sampler->read(me+mod::game::Entity::Mover,&mover,8)&&mover){sampler->read(mover+OnGround,&ground,1);sampler->read(mover+mod::wildpins::MoverRise,&rise,4);}s<<" ground "<<int(ground)<<" rise "<<rise;}
        for(auto& [id,m]:v.all)s<<" "<<id<<" "<<m.is.position[0]<<" "<<m.is.position[1]<<" "<<m.is.position[2];
        for(auto& c:v.carsAt)s<<" car "<<c[0]<<" "<<c[1]<<" "<<c[2];
        s<<" moved "<<v.moved<<"\n";note(s.str().c_str());}
}
// The vehicle he drives and those of the job: what stands on a piece gets its speed, in every frame. To the physics the floor stands still, so left to itself a truck stays behind.
void Runtime::moversVehicles(double dt){
    auto& v=*movers;bool any=!v.cars.empty();for(auto& [id,m]:v.all)any|=m.went;
    if(!any||!(dt>0))return;
    std::map<uint64_t,std::pair<uint8_t,bool>> cars;const uint64_t now=mod::nowMs();                                            // kind, driven
    for(auto& [id,j]:jobVehicles)if(j.entity&&j.there){const mod::vehiclekinds::Kind* k=nullptr;if(jobGlue&&jobGlue->runner())for(auto& o:jobGlue->runner()->job().objects)if(o.id==id)k=mod::vehiclekinds::find(o.vehicle);if(k)cars[j.entity]={k->kind,false};}
    if(localVehicle.riding&&localVehicle.entity&&localVehicle.at+1500>now)cars[localVehicle.entity]={localVehicle.kind,true};
    for(auto i=v.cars.begin();i!=v.cars.end();)if(cars.count(i->first))++i;else i=v.cars.erase(i);
    if(cars.empty()||!driveReady()||!driveApi->bodyOf||!driveApi->setOwn||!driveApi->pose||!liveWriteReady())return;
    const auto ray=rays();if(!ray)return;
    v.carsAt.clear();
    for(auto& [e,what]:cars){
        const auto pose=driveApi->pose(e);if(!pose)continue;
        const auto& p=pose->position;const Movers::One* on=nullptr;
        const auto h=ray({p[0],p[1],p[2]+.6},{p[0],p[1],p[2]-1.2},mod::groundz::WalkLayer);const mod::groundz::Hit* top=nullptr;if(h)for(auto& x:*h){bool its=false;for(auto& [id,m]:v.all)its|=m.has(x.body);if(its&&(!top||x.at[2]>top->at[2]))top=&x;}   // (its own body is met as well)
        if(top)for(auto& [id,m]:v.all)if(m.has(top->body))on=&m;
        if(on)v.carsAt.push_back(p);
        const auto had=v.cars.find(e);if(!on){if(had!=v.cars.end())v.cars.erase(had);continue;}
        mod::motion::Vec3 floor{};double turning=0;
        if(on->went){const auto to=mod::motion::carried(on->was,on->is,p);for(size_t i=0;i<3;++i)floor[i]=(to[i]-p[i])/dt;
            mod::puppet::Transform t;t.position=p;t.rotation=pose->rotation;const auto n=mod::motion::carried(on->was,on->is,t);double a=std::atan2(n.rotation[3],n.rotation[4])-std::atan2(pose->rotation[3],pose->rotation[4]);a=std::remainder(a,6.283185307179586);turning=-a/dt;}
        const auto body=driveApi->bodyOf(e,what.first);const bool parked=!what.second;const mod::motion::Vec3 last=had==v.cars.end()?mod::motion::Vec3{}:had->second.floor;
        if(had==v.cars.end())note("MOVES a vehicle stands on it\n");
        mod::motion::Vec3 have{};std::array<float,3> w{};if(body){for(size_t i=0;i<3;++i)have[i]=double(body->vel[i]);w=body->ang;}
        // Nobody drives it, or its driver gives no gas and it does not roll: it keeps its place on the piece (motion.h held).
        bool still=parked;if(!parked&&driveApi->own&&std::hypot(have[0]-last[0],have[1]-last[1])<.8)if(const auto own=driveApi->own(e,what.first);own&&own->inputs.valid){float gas=1;std::memcpy(&gas,own->inputs.bytes.data(),4);still=std::fabs(gas)<.02f;}
        if(still){
            std::string id;for(auto& [n,m]:v.all)if(&m==on)id=n;
            mod::puppet::Transform t;t.position=p;t.rotation=pose->rotation;auto& c=v.cars[e];
            if(c.on!=id||!c.at||!on->went){c.on=id;c.at=mod::motion::on(on->went?on->was:on->is,t);}     // while the piece rests, wherever it is by then: somebody may have pushed it
            if(on->went){
                const auto to=mod::motion::from(on->is,*c.at);const double low=top->at[2];const auto h=mod::motion::held(t,to,have,last,floor,turning,low,body.has_value());
                if(h.put){std::remove_cv_t<std::remove_reference_t<decltype(*pose)>> q{};q.position={to.position[0],to.position[1],std::max(p[2]+floor[2]*dt,low)};q.rotation=to.rotation;driveApi->teleport(e,q);++c.put;}
                else{driveApi->setOwn(e,what.first,{float(h.v[0]),float(h.v[1]),float(h.v[2])},{w[0],w[1],float(h.turn)});}}
            c.floor=floor;continue;}
        if(!on->went&&last==mod::motion::Vec3{}){v.cars[e]={floor,{},{}};continue;}
        const auto to=mod::motion::ferried(have,last,floor,{double(pose->rotation[3]),double(pose->rotation[4]),double(pose->rotation[5])});
        w[2]+=float(turning);
        driveApi->setOwn(e,what.first,{float(to[0]),float(to[1]),float(to[2])},w);v.cars[e]={floor,{},{}};}
}
// The lab: `scenery moves ID slide|round AHEAD SIDE UP TURN up|ahead|side middle|left|right|front|back SECONDS WAIT AFTER [told]` (decimetres), `scenery moves ID off`,
// `scenery tell ID`, `scenery ride on|off` (whether who stands on one is taken along), `scenery watch MS`.
bool Runtime::moversLine(const std::string& verb,std::istream& in){
    if(verb!="moves"&&verb!="tell"&&verb!="ride"&&verb!="watch")return false;
    if(!movers)movers=std::make_shared<Movers>();
    auto& v=*movers;std::string id,what;in>>id;
    if(verb=="ride"){v.carry=id!="off";note(v.carry?"MOVES takes along who stands on it\n":"MOVES leaves who stands on it\n");return true;}
    if(verb=="watch"){v.traceUntil=mod::nowMs()+uint64_t(std::max(0,std::atoi(id.c_str())));return true;}
    const double t=double(mod::nowUs())/1e6;
    if(verb=="tell"){in>>what;const auto i=v.all.find(id);if(i==v.all.end()){note("MOVES no such piece\n");return true;}auto& m=i->second;m.told=mod::motion::tell(m.motion,t-m.from,m.told);note(("MOVES "+id+(m.told.there?" goes there\n":" comes back\n")).c_str());return true;}
    in>>what;if(what=="off"){v.all.erase(id);note(("MOVES "+id+" no more\n").c_str());return true;}
    mod::motion::Motion m;m.how=what=="round"?mod::motion::How::Round:mod::motion::How::Slide;std::string axis,hinge,told;
    if(!(in>>m.ahead>>m.side>>m.up>>m.turn>>axis>>hinge>>m.seconds>>m.wait>>m.after)){note("MOVES ID slide|round AHEAD SIDE UP TURN AXIS HINGE SECONDS WAIT AFTER [told]\n");return true;}
    using mod::motion::Axis;using mod::motion::Hinge;m.axis=axis=="ahead"?Axis::Ahead:axis=="side"?Axis::Side:Axis::Up;
    m.hinge=hinge=="left"?Hinge::Left:hinge=="right"?Hinge::Right:hinge=="front"?Hinge::Front:hinge=="back"?Hinge::Back:Hinge::Middle;m.told=bool(in>>told)&&told=="told";
    auto& o=v.all[id];o=Movers::One{};o.motion=m;o.lab=true;o.from=t;note(("MOVES "+id+" from now on\n").c_str());return true;}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
