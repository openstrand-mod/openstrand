#pragma once
#include "config.h"
namespace mod::reload {
// Native body creation queues engine jobs; native patch owners currently have no
// drain/uninstall contract. Refuse BEFORE init, rather than hope shutdown is enough.
// Keep the whole puppet command surface out of a reloadable native instance.
inline const char* unsupported(const Config& c) {
#ifndef MOD_FAKE_NETWORK
#ifndef MUTANT_RELOAD_PUPPET_ALLOW
    if(c.puppetProbe)return "puppet/body command surface has process-lifetime callbacks";
#endif
#endif
#ifndef MUTANT_RELOAD_ONLINE_ALLOW
    if(!c.onlineServer.empty())return "online gateway and strand patches have process-lifetime callbacks";
#endif
    if(c.spectate||c.travel||c.groupCarry||c.riderPose||c.partnerVehicle||c.partnerCart||c.othersVehicles||c.othersCarts||
       c.hostFights||c.joinFights||c.groupBosses||c.groupReplays||c.groupBossReplays)
        return "vehicle, carried/riding, fight and camera reload profiles are not supported";
    if(c.discovery)return "discovery worker is not a game-thread reload profile";
    if(!c.gameThread)return "hot reload requires guarded game-thread dispatch";
    if(c.autoContinue||c.joinAtHost||c.shareEnvironment!="off"||c.storyResync!="off"||c.testMode.on)
        return "automatic load/move/environment features are not a reload profile";
    return nullptr;
}
}
