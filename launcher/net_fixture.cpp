// Native Windows, game-free: the launcher's group routes on loopback. No process launch or game/save IO.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include "net_win.h"
#include <cstdio>
#include <stdexcept>
static void check(bool ok,const char* message){if(!ok)throw std::runtime_error(message);}
int main(){
    try{
        WSADATA ws;check(WSAStartup(MAKEWORD(2,2),&ws)==0,"Winsock startup");
        {   // This PC's addresses for an invite are real, unicast and never loopback.
            for(auto& a:launcher::adapters())check((a.ip>>24)!=127&&!a.name.empty(),"an adapter is not loopback and has a name");
            for(auto& r:launcher::localRoutes()){auto ip=launcher::ipOf(r.ip);check(mod::peerAddress(launcher::ipText(ip)).has_value()&&(ip>>24)!=127,"an invite route is a unicast address");}
            check(launcher::tailscaleIp(0x64400001u)&&launcher::tailscaleIp(0x647fffffu)&&!launcher::tailscaleIp(0x64800000u)&&!launcher::tailscaleIp(0x0a000001u),"100.64.0.0/10 is Tailscale's");
        }
        {   // Group play: a joiner takes the first route of a group invite whose server answers (a TCP listener stands in
            // for openstrand-server), and its config names that server and nothing else.
            SOCKET listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);auto at=launcher::endpoint(0x7f000001,49112);
            check(listener!=INVALID_SOCKET&&!bind(listener,reinterpret_cast<sockaddr*>(&at),sizeof(at))&&!listen(listener,4),"stand-in group server");
            ci_invite v{};v.secret=77;v.port=49112;v.n=2;v.route[0]={CI_LAN,{127,0,0,9}};v.route[1]={CI_LAN,{127,0,0,1}};   // nobody listens on the first
            auto answered=launcher::probeServers(v);
            check(answered.size()==2&&!answered[0]&&answered[1]&&launcher::groupRoute(v,answered)==1,"the route whose server answers");
            launcher::Session me;me.name="fixture";me.playerId=5;
            auto c=mod::parseConfig(launcher::config(launcher::groupJoin(v,launcher::groupRoute(v,answered),me)));
            check(c.server=="127.0.0.1"&&c.relay=="127.0.0.1:49112"&&c.session==77,"a joiner's config names the answering server");
            closesocket(listener);
            answered=launcher::probeServers(v,300);
            check(launcher::groupRoute(v,answered)==-1,"no route once the server is gone");
        }
        std::puts("PASS: game-free Windows group routes, adapters and matching configuration");return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"group fixture oracle: %s\n",e.what());return 1;}
}
