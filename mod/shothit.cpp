#include "shothit.h"
#include <algorithm>
#include <cmath>
namespace mod::shothit {
namespace {
double dot(const Vec3& a,const Vec3& b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
Vec3 less(const Vec3& a,const Vec3& b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
bool finite(const Vec3& a){for(double v:a)if(!std::isfinite(v)||std::fabs(v)>1e7)return false;return true;}
}
void Trail::put(double ms,const Vec3& at,bool crouched){
    if(!finite(at))return;
    if(!been_.empty()&&ms<been_.back().ms)been_.clear();                        // another clock
    been_.push_back({ms,at,crouched});
    while(been_.size()>64||(been_.size()>1&&been_[1].ms<ms-KeptMs))been_.pop_front();}   // one older than that stays: he moved on from it
std::optional<Trail::Pass> Trail::pass(double now,const Vec3& from,const Vec3& way) const {
    std::optional<Pass> best;
    const auto look=[&](const Vec3& feet,bool crouched,double ago){
        // The nearest of the round's way (from its start on) to his axis, which stands upright.
        const double low=feet[2]+LowMetres,high=feet[2]+(crouched?CrouchedMetres:HighMetres);const Vec3 w{from[0]-feet[0],from[1]-feet[1],0};
        const double flat=way[0]*way[0]+way[1]*way[1];double s=flat>1e-9?-(w[0]*way[0]+w[1]*way[1])/flat:0;s=std::max(0.,s);
        double z=std::clamp(from[2]+way[2]*s,low,high);
        for(int i=0;i<4;++i){const Vec3 at{feet[0],feet[1],z};s=std::max(0.,dot(less(at,from),way));z=std::clamp(from[2]+way[2]*s,low,high);}   // steep: over his head or at his feet
        const Vec3 on{from[0]+way[0]*s,from[1]+way[1]*s,from[2]+way[2]*s},at{feet[0],feet[1],z};const double metres=std::sqrt(dot(less(on,at),less(on,at)));
        if(!best||metres<best->metres)best=Pass{metres,s,ago,at};};
    for(size_t i=0;i<been_.size();++i){const auto& b=been_[i];if(b.ms>now+1)continue;if(b.ms>=now-KeptMs)look(b.at,b.crouched,now-b.ms);
        if(i+1<been_.size()){const auto& c=been_[i+1];const double metres=std::sqrt(dot(less(c.at,b.at),less(c.at,b.at)));if(metres>8||c.ms-b.ms>500)continue;   // put somewhere else: he was not in between
            const int n=std::min(8,int(metres/.25));for(int k=1;k<=n;++k){const double f=double(k)/(n+1),ms=b.ms+(c.ms-b.ms)*f;if(ms<now-KeptMs)continue;look({b.at[0]+(c.at[0]-b.at[0])*f,b.at[1]+(c.at[1]-b.at[1])*f,b.at[2]+(c.at[2]-b.at[2])*f},b.crouched&&c.crouched,now-ms);}}}
    return best;}
float blood(uint8_t w){
    // The game's weapon ids (EDSWeaponId): rifles, handguns, shotguns and the wars' guns; what throws, ties, glues or shocks takes nothing.
    if(w>=1&&w<=4)return 50;                           // assault rifle
    if(w>=24&&w<=26)return 28;                         // shotgun, each pellet
    if(w>=27&&w<=29)return 90;                         // handgun
    if(w==30||w==31)return 25;                         // blood rounds are made for BTs
    if(w==32||w==90)return 100;                        // a heavy handgun
    if(w>=42&&w<=45)return 40;                         // rubber bullets
    if(w>=46&&w<=48)return 22;                         // rubber pellets
    if(w==59||w==60||w==76||w==77||w==79||w==72||w==73)return 50;
    if(w==63)return 40;
    if(w==64||w==69)return 100;                        // bolt action
    if(w==65||w==80)return 28;
    if(w==67||w==68||w==74||w==86||w==87)return 45;    // machine guns
    return 0;}
const char* name(Why w){static constexpr const char* k[]={"hit","nobody can be shot here","in a base","of his own side","no weapon that hurts","he was not there","beside him","behind something","enough for this second"};return size_t(w)<sizeof k/sizeof k[0]?k[size_t(w)]:"?";}
Verdict judge(const Round& r,const Trail& t,const Facts& f,hostiledmg::Budget& budget,double now,const std::function<bool(const Vec3&,const Vec3&)>& clear){
    Verdict v;const double long_=std::sqrt(dot(r.way,r.way));
    if(!f.on)return v;
    if(!f.foe){v.why=Why::Mate;return v;}
#ifndef MUTANT_SHOTHIT_BASE
    if(f.safe||f.shooterSafe){v.why=Why::Safe;return v;}
#endif
    const float own=blood(r.weapon),takes=own>0&&f.each>0?f.each:own;if(!(takes>0)){v.why=Why::Harmless;return v;}
    v.why=Why::NotThere;if(!finite(r.from)||!finite(r.way)||std::fabs(long_-1)>.02)return v;
#ifndef MUTANT_SHOTHIT_MUZZLE
    if(!r.shooter||std::sqrt(dot(less(r.from,*r.shooter),less(r.from,*r.shooter)))>MuzzleMetres+HighMetres)return v;   // it does not begin at the shooter
#endif
    const auto p=t.pass(now,r.from,r.way);if(!p)return v;
    v.metres=p->metres;v.along=p->along;
#ifndef MUTANT_SHOTHIT_BESIDE
    if(p->metres>NearMetres||p->along>ReachMetres){v.why=Why::Beside;return v;}
#endif
#ifndef MUTANT_SHOTHIT_WALL
    if(clear&&!clear(r.from,p->at)){v.why=Why::Wall;return v;}
#endif
    const float got=budget.take(now,hostiledmg::capAmount(takes,f.hitCap),f.budget);
    if(!(got>0)){v.why=Why::Spent;return v;}
    v.why=Why::Hit;v.blood=got;return v;}
}
