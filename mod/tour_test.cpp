// The flight along a job (tour.h): past every place in its order, above the ground, never a jerk or a sudden turn, and back where it left.
#include "tour.h"
#include "../common/test_support.h"
#include <cmath>
using namespace mod;
static jobs::Job job(std::vector<std::array<double,2>> cps){jobs::Job j;j.start.at={0,100,0};for(size_t i=0;i<cps.size();++i){jobs::Checkpoint c;c.id="c"+std::to_string(i+1);c.at={cps[i][0],100,cps[i][1]};c.radius=8;j.checkpoints.push_back(c);}return j;}
int main(){
    flycam::View from;from.at={-4,-6,102};from.yaw=1.2;from.pitch=.1;const auto hills=[](double x,double y,double){return 100+18*std::sin(x/70)+11*std::cos(y/55);};
    CHECK(tour::Flight(job({}),from,hills).length()==0&&tour::Flight(job({{9,9}}),from,hills).length()==0);
    {auto far=job({{100,0}});far.checkpoints[0].at.x=5000;CHECK(tour::Flight(far,from,hills).length()==0);}                       // the world is not there to be shown
    for(auto& cps:std::vector<std::vector<std::array<double,2>>>{{{40,8},{38,-30},{-30,-34}},{{0,200}},{{120,90},{260,40},{300,-160},{90,-240},{-60,-80}},{{0,60},{0,-60},{0,60.5},{45,0}}}){
        const auto j=job(cps);const tour::Flight f(j,from,hills);CHECK(f.length()>=tour::LeaveMs+tour::ShortestMs+tour::BackMs&&f.length()<=tour::LeaveMs+tour::LongestMs*1.5+tour::BackMs);
        const auto a=f.at(0),z=f.at(f.length()+500);for(size_t i=0;i<3;++i)CHECK(std::fabs(a.at[i]-from.at[i])<.01&&std::fabs(z.at[i]-from.at[i])<.01);CHECK(std::fabs(std::remainder(z.yaw-from.yaw,2*3.14159265358979))<.01);
        std::vector<double> near(cps.size(),1e9);auto last=f.at(0);double turned=0,moved=0;
        for(double ms=16;ms<=f.length();ms+=16){const auto v=f.at(ms);const double d=std::sqrt(std::pow(v.at[0]-last.at[0],2)+std::pow(v.at[1]-last.at[1],2)+std::pow(v.at[2]-last.at[2],2)),t=std::fabs(std::remainder(v.yaw-last.yaw,2*3.14159265358979));
            CHECK(std::isfinite(d)&&std::isfinite(v.pitch));moved=std::max(moved,d);turned=std::max(turned,t);last=v;
            if(ms>tour::LeaveMs&&ms<f.length()-tour::BackMs){CHECK(v.at[2]>hills(v.at[0],v.at[1],0)+3);const auto w=flycam::forward(v);
                for(size_t i=0;i<cps.size();++i){const double x=cps[i][0]-v.at[0],y=cps[i][1]-v.at[1],h=100-v.at[2],n=std::sqrt(x*x+y*y+h*h);if((x*w[0]+y*w[1]+h*w[2])/n>.62)near[i]=std::min(near[i],n);}}}
        for(double n:near)CHECK(n<95);                                                                                                // each place is in the picture and near once
        if(moved>4||turned>.06)std::printf("%zu places: %.1f m and %.2f rad in a frame\n",cps.size(),moved,turned);CHECK(moved<=4&&turned<=.06);}
    // A tower block in the way is flown over, not through, and without a jump.
    {auto j=job({{120,0},{260,0},{400,0}});jobs::Object o;o.structure="scenery:ruin_buld_p009";o.spawn.at={190,0,4};j.objects.push_back(o);const auto flat=[](double,double,double){return 0.;};const tour::Flight f(j,from,flat);const auto* k=scenerykinds::find(o.structure);
     double last=-1;for(double ms=tour::LeaveMs;ms<f.length()-tour::BackMs;ms+=16){const auto v=f.at(ms);const bool above=std::fabs(v.at[0]-190)<k->w*.05&&std::fabs(v.at[1]-4)<k->d*.05;if(above)CHECK(v.at[2]>k->h*.1+1);if(last>=0)CHECK(std::fabs(v.at[2]-last)<1.2);last=v.at[2];}}
    {auto j=job({{100,0},{200,0},{200,900}});CHECK(tour::facts(j,jobs::Mode::Race)=="Race, 3 checkpoints, 1.1 km");j.start.give={{"metals",3},{"resins",1}};CHECK(tour::facts(j,jobs::Mode::Race)=="Race, 3 checkpoints, 4 crates each, 1.1 km");jobs::Job m;m.start.at={0,0,0};jobs::Area z;z.capture=z.circle=true;z.at={60,0,0};m.areas={z,z};CHECK(tour::facts(m,jobs::Mode::Race).find("2 zones")!=std::string::npos&&tour::places(m).size()==2);}
    if(failures)return 1;
    std::puts("tour: past every place, above the ground, smoothly, and back");
}
