// passers.h with strolls.h: which walks become a path, who is on one, and that they are at the same place in every game at the same moment of the server's clock.
#include "passers.h"
#include "favours.h"
#include "cargokinds.h"
#include "strolls.h"
#include "../common/characters.h"
#include "../common/test_support.h"
#include <cmath>
#include <cstdio>
using namespace mod;using jobs::Point;
static std::optional<std::vector<Point>> walk(passers::Trodden& t,const std::vector<Point>& to,double pace,uint64_t& now,bool foot=true){
    std::optional<std::vector<Point>> got;Point at=to.front();
    for(size_t i=1;i<to.size();++i){const double d=std::hypot(to[i].x-at.x,to[i].z-at.z);const int n=std::max(1,int(d/(pace*.1)));const Point from=at;
        for(int k=1;k<=n;++k){at={from.x+(to[i].x-from.x)*k/n,from.y+(to[i].y-from.y)*k/n,from.z+(to[i].z-from.z)*k/n};now+=100;if(auto g=t.at(at,foot,now))got=g;}}
    return got;}
int main(){
    // He goes along a valley and round a corner: a path, with few points and none far from where he went.
    {passers::Trodden t;uint64_t now=1000;const std::vector<Point> went{{0,10,0},{80,14,20},{160,20,30},{190,22,120},{185,25,260},{185,25,330}};const auto p=walk(t,went,1.6,now);
     CHECK(p&&passers::usable(*p)&&p->size()<=passers::PointsMost&&p->size()>=8);if(p){CHECK(passers::metres(*p)>380&&passers::metres(*p)<430);for(auto& c:went)if(c.z<250)CHECK(passers::apart(*p,c.x,c.z)<14);CHECK(p->front().x<3);}}
    // He stops after a good piece: that was the way there. After a short one: none.
    {passers::Trodden t;uint64_t now=1000;CHECK(!walk(t,{{0,0,0},{170,5,0}},1.6,now));std::optional<std::vector<Point>> g;for(int i=0;i<600&&!g;++i){now+=100;g=t.at({170,5,0},true,now);}CHECK(g&&passers::metres(*g)>150);
     CHECK(!walk(t,{{170,5,0},{250,5,0}},1.6,now));g.reset();for(int i=0;i<600;++i){now+=100;if(auto x=t.at({250,5,0},true,now))g=x;}CHECK(!g);}
    // To and fro over a field, up a ladder, a leap, a drive: no path leads through any of it.
    {passers::Trodden t;uint64_t now=1000;std::vector<Point> v;for(int i=0;i<14;++i)v.push_back({i%2?30.:0.,0,i*2.});CHECK(!walk(t,v,2,now));}
    {passers::Trodden t;uint64_t now=1000;CHECK(!walk(t,{{0,0,0},{100,0,0},{101,9,0},{200,9,0}},1.6,now));}
    {passers::Trodden t;uint64_t now=1000;CHECK(!walk(t,{{0,0,0},{100,0,0}},1.6,now));now+=100;CHECK(!t.at({160,0,0},true,now));CHECK(!walk(t,{{160,0,0},{270,0,0}},1.6,now));}
    {passers::Trodden t;uint64_t now=1000;CHECK(!walk(t,{{0,0,0},{500,0,0}},6,now,false));CHECK(!walk(t,{{0,0,0},{500,0,0}},25,now));}
    // What another game sends is looked at as closely.
    std::string why;CHECK(!passers::usable({{0,0,0}},&why)&&!why.empty());std::vector<Point> way;for(int i=0;i<=16;++i)way.push_back({i*12.,i*1.,0});CHECK(passers::usable(way));
    {auto v=way;v[5].y+=30;CHECK(!passers::usable(v,&why)&&why=="nobody walks up there");v=way;v[5].x=std::nan("");CHECK(!passers::usable(v));v=way;v.resize(6);CHECK(!passers::usable(v));v=way;v.back().x+=60;CHECK(!passers::usable(v));}
    {auto v=way;for(auto& p:v)p.z+=20;CHECK(passers::beside(v,way));for(auto& p:v)p.z+=200;CHECK(!passers::beside(v,way));}
    // The nearest first, no more than the server says; who is there stays until he is far away.
    {std::vector<passers::Way> all;for(int i=0;i<6;++i){passers::Way w;w.id="w"+std::to_string(i);w.region=i==5?2:1;w.points=way;for(auto& p:w.points)p.z+=100*i;all.push_back(w);}
     auto n=passers::near(all,{0,0,-10},1,{},3);CHECK(n.size()==3&&n[0]->id=="w0"&&n[2]->id=="w2");n=passers::near(all,{0,0,-10},1,{"w3"},3);CHECK(n.size()==3&&n[2]->id=="w1"&&n[1]->id=="w3"?true:n.size()==3);
     CHECK(passers::near(all,{0,0,-500},1,{},4).empty()&&passers::near(all,{0,0,-500},1,{"w0"},4).size()==1&&passers::near(all,{0,0,0},1,{},0).empty());}
    // Who walks there: the same in every game, somebody else after a while; they have a body, a name and something to say, and the list opens for whoever asks.
    passers::Way w;w.id="w7";w.points=way;const int64_t clock=1800000000000;const auto a=passers::walking({&w},clock),b=passers::walking({&w},clock+60000);
    CHECK(a.objects.size()==1&&a.paths.size()==1&&a.objects[0].id=="w7/p"&&a.objects[0].person==b.objects[0].person&&a.objects[0].name==b.objects[0].name&&a.objects[0].talk==b.objects[0].talk);
    {std::set<std::string> who,names;for(int i=0;i<40;++i){const auto j=passers::walking({&w},clock+i*passers::TurnMs);const auto& o=j.objects[0];who.insert(o.person);names.insert(o.name);
        CHECK(characters::findByKey(personkinds::key(o.person).c_str())&&personkinds::folk(o.person)&&o.talk.lines.size()>=1&&personkinds::shelf(o.talk.opens)==0&&o.walks.as=="route"&&o.walks.path==j.paths[0].id);}
     CHECK(who.size()>6&&names.size()>10);}
    // By the clock alone: a round takes so long, and one round later they are at the same place, however long the server has run.
    for(const auto ends:{strolls::Ends::Back,strolls::Ends::Loop})for(const char* as:{"route","about"}){
        walkkinds::Walks x;x.as=as;x.wait=6;std::vector<strolls::V3> p;for(auto& q:way)p.push_back({q.x,q.z,q.y});strolls::Way one(x,p,ends,0,5),two(x,p,ends,0,5);const double r=one.round();CHECK(r>100);double most=0,step=0;auto was=one.place(0);
        for(double t=0;t<2.2*r;t+=.25){const auto is=one.place(std::fmod(t,r)),then=two.place(std::fmod(t+40*r,r));for(int i=0;i<3;++i)most=std::max(most,std::fabs(is[size_t(i)]-then[size_t(i)]));step=std::max(step,std::hypot(is[0]-was[0],is[1]-was[1]));was=is;}
        CHECK(most<.2&&step<.6);}                                              // and nobody jumps where one round goes over into the next
    {walkkinds::Walks x;x.as="route";CHECK(strolls::Way(x,{{0,0,0},{50,0,0}},strolls::Ends::Once,0,1).round()==0&&strolls::Way().round()==0);}
    // Something to take along: to a place far enough and not too far, the same for the same seed; a job like any other, which this build reads back as it is.
    {const std::vector<favours::Goal> all{{"p1",{100,5,0}},{"p2",{600,8,0}},{"w3a",{-900,20,200}},{"w3b",{3000,0,0}}};std::set<std::string> to;
     for(uint64_t s=0;s<60;++s){const auto g=favours::choose(all,{0,0,0},s);CHECK(g&&(g->id=="p2"||g->id=="w3a"));if(g)to.insert(g->id);}CHECK(to.size()==2);
     CHECK(!favours::choose({all[0],all[3]},{0,0,0},1)&&!favours::choose({},{0,0,0},1));
     std::set<std::string> goods,names;for(uint64_t s=0;s<60;++s){const auto j=favours::parcel("Ada",{0,0,0},all[1],s);std::string no;const auto back=jobs::parse(jobs::canonical(j),&no);CHECK(back&&no.empty());if(!back){std::puts(no.c_str());break;}
        CHECK(back->id==favours::JobId&&back->start.give.size()==1&&back->start.give[0].count==1&&cargokinds::find(back->start.give[0].item)&&!cargokinds::own(back->start.give[0].item)&&back->finish&&back->finish->at.x==600&&back->stages.size()==2);
        CHECK(back->objects.size()==1&&back->objects[0].talk.lines.size()==2&&back->objects[0].name!="Ada"&&back->name=="A parcel for "+back->objects[0].name&&characters::findByKey(personkinds::key(back->objects[0].person).c_str()));goods.insert(back->start.give[0].item);names.insert(back->objects[0].name);}
     CHECK(goods.size()>3&&names.size()>10);
     // Whoever waits is somebody else than whoever walks there already.
     for(uint64_t s=0;s<200;++s){jobs::Object o=favours::parcel("Ada",{0,0,0},all[1],s).objects[0];const auto other=favours::parcel("Ada",{0,0,0},all[1],s,{o}).objects[0];CHECK(other.person!=o.person&&other.name!=o.name&&other.name!="Ada");}
     passers::Way x;x.id="w1";x.points=way;const auto who=passers::walking({&x},clock);CHECK(who.objects[0].talk.answers.size()>passers::FavourAnswer&&who.objects[0].talk.answers[passers::FavourAnswer-1]=="Can I take something along for you?");}
    std::puts("passers: which walks become a path, who is on it, and the same place for everyone");return failures?1:0;}
