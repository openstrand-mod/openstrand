#include "reach.h"
#include <algorithm>
namespace launcher::reach {
namespace {
uint32_t ipOf(const ci_route& r){return uint32_t(r.ip[0])<<24|uint32_t(r.ip[1])<<16|uint32_t(r.ip[2])<<8|r.ip[3];}
bool in(uint32_t ip,uint32_t net,int bits){return (ip>>(32-bits))==(net>>(32-bits));}
}
Place placeOf(uint32_t ip){
#ifndef MUTANT_REACH_VPN
    if(in(ip,0x64400000,10)||in(ip,0x1a000000,8)||in(ip,0x19000000,8))return Place::Vpn;   // Tailscale; Radmin VPN; Hamachi
#endif
    if(in(ip,0x0a000000,8)||in(ip,0xac100000,12)||in(ip,0xc0a80000,16)||in(ip,0xa9fe0000,16)||in(ip,0x7f000000,8))return Place::Home;
    return Place::Internet;}
Reach of(const std::vector<ci_route>& routes){
    Reach r;for(auto& x:routes)switch(placeOf(ipOf(x))){case Place::Home:r.home=true;break;case Place::Vpn:r.vpn=true;break;case Place::Internet:r.internet=true;break;}
    return r;}
std::string inviteLine(const Reach& r,Router router,bool steam){
    if(r.internet)return "This invite works from anywhere.";
#ifndef MUTANT_REACH_STEAM_UNSAID
    if(steam&&router!=Router::Asking)return "This invite works from anywhere for friends who have the game on Steam. Friends with the Epic or Xbox version who are not at your home need one of the ways under How friends elsewhere can join.";
#endif
    if(router==Router::Asking)return "Asking your router to let your friends in. Wait a moment before you send the invite.";
    const std::string failed=router==Router::Refused?"Your router did not open the way by itself. ":"";
    if(r.vpn)return failed+"This invite works in your home, and for friends who are connected to the same Tailscale (or other VPN) as you.";
    return failed+(router==Router::Refused?"This invite works only inside your home. For friends elsewhere, use Tailscale: see How friends elsewhere can join.":
        "This invite works only inside your home. Friends elsewhere? Tick the box below, or see How friends elsewhere can join.");}
std::string noAnswer(const std::vector<ci_route>& invite,const std::vector<uint32_t>& mine){
    const auto r=of(invite);bool near=false,vpn=false;
    for(auto ip:mine){vpn|=placeOf(ip)==Place::Vpn;for(auto& x:invite)near|=placeOf(ipOf(x))==Place::Home&&in(ip,ipOf(x),24);}
#ifdef MUTANT_REACH_ALWAYS_FIREWALL
    return "The group's server did not answer.";
#endif
    if(r.internet||near)return "The group's server did not answer. Ask the host to start it, check the invite and the host's Windows Firewall, then try again.";
    if(!r.vpn)return "This invite works only inside the host's home. Your PC seems to be on another network, so it cannot get there.\n\n"
        "Are you somewhere else? Then the host has to send you a new invite. When you both have the game on Steam, they only tick \"Friends can join through Steam\" under Host a game and copy the invite again. Other ways are there under \"How friends elsewhere can join\".";
    if(!vpn)return "The host's PC can be reached from outside only through Tailscale (or another VPN), and this PC is not connected to one.\n\nConnect to the same one as the host, then join again.";
    return "The group's server did not answer.\n\nYou are both on a VPN such as Tailscale. Check that it is the same one and that the host shares their PC with you there. Then ask the host to start the game and to check their Windows Firewall.";}
std::string noSteamAnswer(SteamEnd e,const std::string& why){
    switch(e){
    case SteamEnd::NotSteam:return "The host's PC did not answer at the addresses in this invite. The invite also leads through Steam, but that works only with the Steam version of the game, and yours is another one.\n\nAsk the host to open their router's port or to use Tailscale, and to send you a new invite.";
    case SteamEnd::NoSteam:return "The way through Steam did not open on your PC: "+why;
    case SteamEnd::Refused:return "The host's PC answered through Steam, but this invite is not the one of their group now. Ask for a new one.";
    case SteamEnd::Nobody:break;}
    return "Steam did not find the host's game. Ask the host to tick \"Friends can join through Steam\" on the page Host a game and to start the game there, and check that you both are signed in to Steam. Then join again.";}
std::string steps(){
    return "Do you and your friends all have the game on Steam? Then you need nothing: leave \"Friends can join through Steam\" ticked on the page Host a game, and send the invite.\n\n"
        "For a friend with the Epic or Xbox version, or when you do not want to use Steam: an invite holds the addresses of your PC, and your home address works only inside your home. Friends elsewhere then need one of these two ways.\n\n"
        "1. YOUR ROUTER (nothing to install)\n"
        "Tick \"My friends are not at my home\" on the page Host a game. Your router then lets them in while you host. When the line under the invite says that it works from anywhere, copy the invite and send it.\n\n"
        "2. TAILSCALE (free; when the router does not do it)\n"
        "- You and your friends install Tailscale from tailscale.com and sign in.\n"
        "- On Tailscale's website, open Machines, choose Share beside your PC, and send your friends that link. They accept it.\n"
        "- While Tailscale is connected on every PC, open Host a game again, copy the invite and send it.\n"
        "Radmin VPN, ZeroTier and others work the same way.\n\n"
        "In both cases, send a NEW invite: an old one keeps the old addresses. If Windows asks whether openstrand-server may use your network, allow it.";}
bool addTyped(ci_invite& v,const std::string& text){
    const char digits[]="0123456789.";
    for(size_t at=0;at<text.size();){
        const auto from=text.find_first_of("0123456789",at);if(from==std::string::npos)return false;
        const auto to=std::min(text.find_first_not_of(digits,from),text.size());at=to;
        const auto side=[](char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='-'||c=='_';};
        if((from&&side(text[from-1]))||(to<text.size()&&side(text[to])))continue;      // a piece of the code, or of a word
        uint32_t ip=0;int parts=0,value=-1;bool good=true;
        for(size_t i=from;i<=to&&good;++i){
            if(i<to&&text[i]!='.'){value=(value<0?0:value)*10+(text[i]-'0');good=value<=255;continue;}
            if(value<0){good=i==to&&parts==4;continue;}                              // "1.2.3.4." at the end of a sentence
            ip=ip<<8|uint32_t(value);value=-1;good=++parts<=4;}
        if(!good||parts!=4||ip>>28==14||ip>>24==0||ip>>28==15||placeOf(ip)==Place::Home)continue;
        for(int i=0;i<v.n;++i)if(ipOf(v.route[i])==ip)return false;
        const int slot=v.n<CI_MAX_ROUTES?v.n++:v.n-1;v.route[slot].kind=placeOf(ip)==Place::Vpn?CI_VPN:CI_INTERNET;for(int k=0;k<4;++k)v.route[slot].ip[k]=uint8_t(ip>>(24-8*k));
        return true;}
    return false;}
bool own(const ci_invite& invite,uint32_t key){
#ifndef MUTANT_REACH_OWN_ASKED
    return key&&invite.secret==key;
#else
    return false;
#endif
}
}
