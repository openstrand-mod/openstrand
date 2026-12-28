#define TEST_LABEL "reach_test.cpp"
#include "reach.h"
#include "../common/test_support.h"
#include <cstdio>
using namespace launcher::reach;
static ci_route route(int a,int b,int c,int d){ci_route r{};r.kind=CI_LAN;r.ip[0]=uint8_t(a);r.ip[1]=uint8_t(b);r.ip[2]=uint8_t(c);r.ip[3]=uint8_t(d);return r;}
static uint32_t ip(int a,int b,int c,int d){return uint32_t(a)<<24|uint32_t(b)<<16|uint32_t(c)<<8|uint32_t(d);}
static bool has(const std::string& s,const char* part){return s.find(part)!=std::string::npos;}
int main(){
    for(auto a:{ip(192,168,1,2),ip(10,0,0,3),ip(172,16,0,1),ip(172,31,255,1),ip(169,254,3,4)})CHECK(placeOf(a)==Place::Home);
    for(auto a:{ip(100,64,0,1),ip(100,127,9,9),ip(26,1,2,3),ip(25,1,2,3)})CHECK(placeOf(a)==Place::Vpn);
    for(auto a:{ip(172,32,0,1),ip(192,167,1,1),ip(100,63,0,1),ip(100,128,0,1),ip(203,0,113,5)})CHECK(placeOf(a)==Place::Internet);
    const auto home=route(192,168,0,20),tail=route(100,70,1,2),net=route(203,0,113,5);
    // The Host page: only an invite with an internet address is said to work from anywhere.
    CHECK(homeOnly(of({home}))&&!homeOnly(of({home,tail}))&&!homeOnly(of({home,net})));
    CHECK(has(inviteLine(of({home}),Router::Off),"only inside your home")&&has(inviteLine(of({home}),Router::Off),"Tick the box"));
    CHECK(has(inviteLine(of({home}),Router::Refused),"did not open")&&!has(inviteLine(of({home}),Router::Refused),"Tick the box"));
    CHECK(has(inviteLine(of({home}),Router::Asking),"Wait a moment")&&has(inviteLine(of({home,tail}),Router::Off),"Tailscale")&&!has(inviteLine(of({home,tail}),Router::Off),"only inside"));
    CHECK(inviteLine(of({home,tail,net}),Router::Open)=="This invite works from anywhere.");
    // The join. The tester's case: one home address, and a PC on another network.
    CHECK(has(noAnswer({home},{ip(192,168,1,7)}),"only inside the host's home")&&has(noAnswer({home},{ip(10,0,0,5),ip(100,70,1,9)}),"new invite")&&!has(noAnswer({home},{ip(192,168,1,7)}),"Firewall"));
    CHECK(has(noAnswer({home},{ip(192,168,0,7)}),"Firewall")&&has(noAnswer({home,net},{ip(10,0,0,5)}),"Firewall"));
    CHECK(has(noAnswer({home,tail},{ip(192,168,1,7)}),"not connected to one")&&has(noAnswer({home,tail},{ip(192,168,1,7),ip(100,70,1,9)}),"shares their PC"));
    CHECK(has(steps(),"NEW invite")&&has(steps(),"through Steam"));
    // Through Steam.
    CHECK(has(inviteLine(of({home}),Router::Off,true),"game on Steam")&&!has(inviteLine(of({home}),Router::Off,false),"Steam")&&!has(inviteLine(of({home,net}),Router::Open,true),"Steam")&&has(inviteLine(of({home}),Router::Asking,true),"Wait a moment"));
    CHECK(has(noSteamAnswer(SteamEnd::NoSteam,"Start Steam."),"Start Steam.")&&has(noSteamAnswer(SteamEnd::NotSteam,""),"Epic")==false&&has(noSteamAnswer(SteamEnd::Refused,""),"new one")&&has(noSteamAnswer(SteamEnd::Nobody,""),"Host a game"));
    // The address of a host who forwards the port by hand, behind the invite.
    ci_invite v{};v.secret=1;v.port=49100;v.n=1;v.route[0]=home;
    for(auto text:{"DSG-21CSA-4KGSJ","DSG-1 192.168.0.4","DSG-1 1.2.3","DSG-1 1.2.3.4.5","DSG-1 1.2.3.400","DSG-1 0.1.2.3","DSG-1 224.0.0.1","DSG-1 v1.2.3.4","DSG-1 1.2.3.4a",""}){auto w=v;CHECK(!addTyped(w,text)&&w.n==1);}
    for(auto text:{"DSG-21CSA-4KGSJ 203.0.113.5","203.0.113.5 DSG-1","DSG-1 address: 203.0.113.5.","DSG-1\n(203.0.113.5)"}){auto w=v;CHECK(addTyped(w,text)&&w.n==2&&w.route[1].kind==CI_INTERNET&&w.route[1].ip[0]==203&&w.route[1].ip[3]==5&&!addTyped(w,text)&&w.n==2);}
    {auto w=v;w.n=CI_MAX_ROUTES;for(int i=0;i<w.n;++i)w.route[i]=route(192,168,0,i+1);CHECK(addTyped(w,"DSG-1 203.0.113.5")&&w.n==CI_MAX_ROUTES&&w.route[CI_MAX_ROUTES-1].ip[0]==203&&w.route[0].ip[3]==1);}
    // His own invite, copied for a friend, is not offered to himself.
    CHECK(own(v,1)&&!own(v,2)&&!own(v,0));{auto w=v;w.secret=0;CHECK(!own(w,0));}
    if(failures)return 1;
    std::puts("reach: how far an invite goes, what is said about it, and an address typed behind it");return 0;
}
