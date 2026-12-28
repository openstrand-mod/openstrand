#include "config.h"
#include "providers.h"
#include "signature.h"
#include <cassert>
#include <cmath>
#include <iostream>
int main() {
    using mod::uniqueSignature;
    assert(uniqueSignature({0,0x48,0x89,1,0xc3},{0x48,0x89,-1,0xc3})==1);
    assert(!uniqueSignature({1,2,1,2},{1,2}));
    assert(uniqueSignature({1,2},{1,2})==0);
    assert(!uniqueSignature({1},{1,2}));assert(!uniqueSignature({}, {1}));
    assert(!uniqueSignature({1,2,3},{2,4}));
    for(auto p:std::vector<std::vector<int>>{{},{-1,-1},{256},{-2}}) {bool threw=false;try{uniqueSignature({},p);}catch(const std::invalid_argument&){threw=true;}assert(threw);}
    std::string good=R"({"slot":0,"nickname":"test","provider":"synthetic","session":123})";
    {std::string group=R"({"server":"127.0.0.1","others":8,"discovery_sha256":"9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b","slot":0,"nickname":"test","provider":"game","session":123,"required":true,"game_thread":true,"puppet_probe":true,"server_info":true,"relay":"127.0.0.1:8090","relay_key":"key","relay_mode":"broadcast","player_id":7,"online_server":"http://127.0.0.1:8089/auth/ds","strand_token":"abc","travel":true})";
     auto travel=mod::parseConfig(group);assert(travel.travel&&!travel.playerStats&&!travel.playerMap&&mod::soloPresence(travel));   // travel goes to where a lone player is
     for(auto field:{std::string("server_info"),std::string("game_thread"),std::string("puppet_probe")}){auto bad=group;auto at=bad.find("\""+field+"\":true");bad.replace(at,field.size()+7,"\""+field+"\":false");bool refused=false;try{mod::parseConfig(bad);}catch(...){refused=true;}assert(refused);}
     for(auto pair:std::vector<std::pair<std::string,std::string>>{{"\"relay_mode\":\"broadcast\"","\"relay_mode\":\"pairs\""},{"\"strand_token\":\"abc\",",""}}){auto bad=group;auto at=bad.find(pair.first);bad.replace(at,pair.first.size(),pair.second);bool refused=false;try{mod::parseConfig(bad);}catch(...){refused=true;}assert(refused);}}
    auto c=mod::parseConfig(good);assert(!c.travel);assert(c.slot==0&&c.logging&&!c.serverAddress);
    // Bodies: guarded by default; body_rep_guard false runs them unguarded.
    assert(c.bodyRepGuard);
    {auto b=good;b.pop_back();b+=",\"body_rep_guard\":false}";auto u=mod::parseConfig(b);assert(!u.bodyRepGuard);}
    assert(c.answerGuard&&c.routeGuard);
    {auto b=good;b.pop_back();b+=",\"answer_guard\":false}";assert(!mod::parseConfig(b).answerGuard);}
    {auto b=good;b.pop_back();b+=",\"body_update_link\":true}";auto u=mod::parseConfig(b);assert(u.bodyRepGuard);}   // a key of a removed feature (0.3.5): loads, does nothing
    // Addresses (the server): loopback or any unicast IPv4 (LAN, VPN, public); never names, 0/8, multicast, reserved or broadcast.
    for(auto a:{"127.0.0.1","192.168.1.20","10.0.0.5","100.101.102.103","8.8.4.4","223.255.255.254"})assert(mod::peerAddress(a));
    assert(*mod::peerAddress("192.168.1.20")==0xc0a80114u);
    for(auto a:{"","localhost","0.0.0.0","0.1.2.3","255.255.255.255","224.0.0.1","239.1.1.1","240.0.0.1","1.2.3","1.2.3.4.5","1.2.3.256","01.2.3.4","1..2.3"," 1.2.3.4","1.2.3.4 ","a.b.c.d"})assert(!mod::peerAddress(a));
    {auto s=good;s.pop_back();s+=",\"server\":\"100.64.0.7\"}";assert(mod::parseConfig(s).serverAddress==0x64400007u);}
    {auto s=good;s.pop_back();s+=",\"server\":\"224.0.0.9\"}";bool threw=false;try{mod::parseConfig(s);}catch(const std::exception&){threw=true;}assert(threw);}
    for(auto s:{"{}", "[]", "{\"slot\":01}", "{\"slot\":0,\"slot\":1}", "{\"role\":true}", "{\"x\":0}"}) {bool threw=false;try{mod::parseConfig(s);}catch(const std::exception&){threw=true;}assert(threw);}
    for(auto replacement: {std::pair<std::string,std::string>{"\"session\":123","\"session\":0"},{"\"synthetic\"","\"unknown\""}}) {auto s=good;s.replace(s.find(replacement.first),replacement.first.size(),replacement.second);bool threw=false;try{mod::parseConfig(s);}catch(const std::exception&){threw=true;}assert(threw);}
    auto discovery=good;discovery.replace(discovery.find("synthetic"),9,"game");discovery.pop_back();
    discovery+=",\"discovery\":true,\"discovery_sha256\":\""+std::string(mod::discovery::PinnedHash)+"\"}";
    assert(mod::parseConfig(discovery).discovery);
    assert(mod::parseConfig(discovery).discoveryOptions.hz==10);
    for(auto option:{"\"discovery_hz\":0","\"discovery_hz\":21","\"discovery_max_mib\":0","\"discovery_max_mib\":65","\"discovery_animation_slots\":33"}) {
        auto bad=discovery;bad.pop_back();bad+=std::string(",")+option+"}";bool threw=false;try{mod::parseConfig(bad);}catch(const std::exception&){threw=true;}assert(threw);
    }
    // Pose exchange keys: provider game needs self_tick and the executable pin; presence_log_max_mib is 1..32.
    auto refused=[&](const std::string& config){bool threw=false;try{mod::parseConfig(config);}catch(const std::exception&){threw=true;}return threw;};
    auto withKeys=[&](std::string base,const std::string& extra){base.pop_back();return base+","+extra+"}";};
    std::string pin="\"discovery_sha256\":\""+std::string(mod::discovery::PinnedHash)+"\"";
    // Cheaper bodies far away (bodylod.h): shadow and cloth off beyond 30 m and nothing hidden by default; 0..10000 m,
    // 0 turns either off; integers only.
    assert(c.bodyDetailMetres==30&&c.bodyHideMetres==0);
    // Character choice (docs/design/character-choice.md 3.9): the defaults are the recommendations, every number is validated, 0 means no limit where said.
    {auto d=mod::parseConfig(good);
     assert(d.myCharacter=="sam"&&d.showCharacters&&d.selfCharacter&&d.characters=="all"&&d.characterBodies==8&&d.characterKinds==4&&d.characterMetres==80);
     assert(d.characterHoldS==10&&d.characterStableMs==1000&&d.characterLoadMs==20000&&d.characterRetries==5&&d.characterRetryS==std::vector<unsigned>({60,120,300}));
     assert(d.characterPoseWaitMs==3000&&d.characterForceMs==100&&d.characterLatchFrames==10&&d.characterHideS==30&&d.skeletonBackend=="auto");
     assert(d.characterGear&&d.characterLooks);
     {auto g=mod::parseConfig(withKeys(good,"\"character_gear\":false,\"character_looks\":false"));assert(!g.characterGear&&!g.characterLooks);}
     assert(refused(withKeys(good,"\"character_gear\":1"))&&refused(withKeys(good,"\"character_looks\":\"on\"")));
     auto u=mod::parseConfig(withKeys(good,"\"my_character\":\"fragile_suit\",\"show_characters\":false,\"self_character\":false,\"characters\":\"sam, porter,fragile\",\"character_bodies\":0,\"character_kinds\":86,\"character_metres\":0,\"character_hold_s\":3600,\"character_stable_ms\":0,\"character_load_ms\":1000,\"character_retries\":0,\"character_retry_s\":\"5, 30\",\"character_pose_wait_ms\":60000,\"character_force_ms\":0,\"character_latch_frames\":30,\"character_hide_s\":0,\"skeleton_backend\":\"animate\""));
     assert(u.myCharacter=="fragile_suit"&&!u.showCharacters&&!u.selfCharacter&&u.characters=="sam, porter,fragile"&&u.characterBodies==0&&u.characterKinds==86&&u.characterMetres==0&&u.characterHoldS==3600);
     assert(u.characterStableMs==0&&u.characterLoadMs==1000&&u.characterRetries==0&&u.characterRetryS==std::vector<unsigned>({5,30})&&u.characterPoseWaitMs==60000&&u.characterForceMs==0&&u.characterLatchFrames==30&&u.characterHideS==0&&u.skeletonBackend=="animate");
     assert(mod::parseConfig(withKeys(good,"\"skeleton_backend\":\"handlers\"")).skeletonBackend=="handlers");
     for(auto bad:{"\"character_bodies\":65","\"character_kinds\":87","\"character_metres\":10001","\"character_hold_s\":3601","\"character_stable_ms\":60001","\"character_load_ms\":999","\"character_load_ms\":600001",
                   "\"character_retries\":101","\"character_pose_wait_ms\":60001","\"character_force_ms\":10001","\"character_latch_frames\":0","\"character_latch_frames\":31","\"character_hide_s\":3601",
                   "\"character_bodies\":-1","\"character_bodies\":2.5","\"character_bodies\":\"8\"","\"show_characters\":\"yes\"","\"self_character\":1","\"my_character\":8","\"my_character\":\"a,b\"","\"my_character\":\"s/m\"","\"characters\":\"sam;porter\"","\"characters\":7",
                   "\"character_retry_s\":\"\"","\"character_retry_s\":\"60,\"","\"character_retry_s\":\"0\"","\"character_retry_s\":\"86401\"","\"character_retry_s\":\"a\"","\"character_retry_s\":\"060\"","\"character_retry_s\":60",
                   "\"character_retry_s\":\"1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17\"","\"skeleton_backend\":\"auto2\"","\"skeleton_backend\":true"})assert(refused(withKeys(good,bad)));
     assert(!refused(withKeys(good,"\"character_retry_s\":\"1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16\"")));}
    {auto u=mod::parseConfig(withKeys(good,"\"body_detail_metres\":0,\"body_hide_metres\":120"));assert(u.bodyDetailMetres==0&&u.bodyHideMetres==120);}
    {auto u=mod::parseConfig(withKeys(good,"\"body_detail_metres\":10000,\"body_hide_metres\":10000"));assert(u.bodyDetailMetres==10000&&u.bodyHideMetres==10000);}
    for(auto bad:{"\"body_detail_metres\":10001","\"body_hide_metres\":10001","\"body_detail_metres\":-1","\"body_hide_metres\":2.5","\"body_detail_metres\":\"30\"","\"body_hide_metres\":true"})assert(refused(withKeys(good,bad)));
    auto gameBase=good;gameBase.replace(gameBase.find("synthetic"),9,"game");
    auto game=withKeys(gameBase,"\"self_tick\":true,"+pin);
    auto parsed=mod::parseConfig(game);assert(parsed.selfTick&&!parsed.discovery&&parsed.presenceLogMaxMiB==8&&parsed.provider=="game");
    assert(!mod::parseConfig(good).playerColours);
    assert(refused(withKeys(good,"\"player_colours\":true")));
    assert(refused(withKeys(good,"\"player_colours\":1")));
    // Keys of removed features (0.3.5) load and do nothing.
    for(auto key:{"\"progress_mismatch\":\"refuse\"","\"progress_mismatch\":\"bogus\"","\"join_at_host\":true","\"join_move\":\"native\""})assert(!refused(withKeys(good,key)));
    auto threaded=withKeys(gameBase,"\"game_thread\":true,"+pin);
    assert(mod::parseConfig(threaded).gameThread&&!mod::parseConfig(threaded).selfTick);
    assert(refused(withKeys(threaded,"\"self_tick\":true")));
    assert(refused(withKeys(threaded,"\"discovery\":true")));
    assert(refused(withKeys(good,"\"game_thread\":true")));
    // The catcher notify feed (catchfeed.h): capture only, so on by default wherever the game thread runs; off elsewhere (and a
    // config that asks for it without the game thread is refused); "catch_feed":false is the kill switch.
    assert(mod::parseConfig(threaded).catchFeed&&!mod::parseConfig(withKeys(threaded,"\"catch_feed\":false")).catchFeed);
    assert(!mod::parseConfig(good).catchFeed&&!mod::parseConfig(game).catchFeed&&!mod::parseConfig(withKeys(good,"\"catch_feed\":false")).catchFeed);
    assert(refused(withKeys(good,"\"catch_feed\":true"))&&refused(withKeys(game,"\"catch_feed\":true"))&&refused(withKeys(threaded,"\"catch_feed\":1")));
    assert(refused(withKeys(threaded,"\"puppet_probe\":true")));
    assert(mod::parseConfig(withKeys(threaded,"\"puppet_probe\":true,\"required\":true")).puppetProbe);
    assert(refused(withKeys(game,"\"puppet_probe\":true,\"required\":true")));
    assert(!mod::parseConfig(good).selfTick);
    // The retired two-player link's keys (an old config's) load and do nothing, whatever their value.
    for(auto key:{"\"notices\":true","\"impairment\":true","\"link\":\"internet\"","\"fault\":\"version\"","\"carry_visual\":true","\"partner\":\"own\"","\"partner_marker\":true","\"udp_port\":50000,\"peer_udp_port\":50001","\"peer\":\"127.0.0.1\",\"peer_slot\":1,\"role\":\"host\""})assert(!refused(withKeys(threaded,key)));
    // Keys of removed features (0.3.5) load and do nothing.
    for(auto key:{"\"share_order_load\":true","\"share_rewards\":true"})assert(!refused(withKeys(threaded,key)));
    // Keys of removed features (0.3.5) load and do nothing.
    for(auto key:{"\"share_enemy_positions\":true","\"enemy_position_pull\":true","\"enemy_position_goal\":true"})assert(!refused(withKeys(threaded,std::string("\"share_enemies\":true,")+key)));
    // Virtual pad: only on a ticking, required mod; off by default; never with discovery.
    assert(!mod::parseConfig(good).virtualPad);
    // The lab's puppet_probe (bodies and the game's own calls): with the game thread and required.
    auto probe=withKeys(threaded,"\"puppet_probe\":true,\"required\":true");
    assert(!mod::parseConfig(probe).labGodmode);
    // partner_tag (the other players' names over their bodies; the key keeps its old name) reads bodies: puppet_probe.
    assert(refused(withKeys(threaded,"\"partner_tag\":true")));
    assert(mod::parseConfig(withKeys(probe,"\"partner_tag\":true")).partnerTag);
#ifndef COOP_RELEASE
    assert(mod::parseConfig(withKeys(probe,"\"lab_godmode\":true")).labGodmode);   // lab only
#endif
    assert(refused(withKeys(threaded,"\"lab_godmode\":true"))&&refused(withKeys(probe,"\"lab_godmode\":1")));
#ifdef COOP_RELEASE
    assert(refused(withKeys(probe,"\"lab_godmode\":true")));   // the launcher sets puppet_probe in every config
#endif
    // The achievements guard (achievements.h): on by default, a boolean, off with false.
    assert(mod::parseConfig(good).achievementGuard&&mod::parseConfig(probe).achievementGuard);
    assert(!mod::parseConfig(withKeys(probe,"\"achievement_guard\":false")).achievementGuard&&mod::parseConfig(withKeys(probe,"\"achievement_guard\":true")).achievementGuard);
    assert(refused(withKeys(probe,"\"achievement_guard\":1"))&&refused(withKeys(probe,"\"achievement_guard\":\"no\"")));
    // Other players (others.h): off by default, at most 32, and only where bodies can be made.
    assert(mod::parseConfig(probe).others==0&&mod::parseConfig(withKeys(probe,"\"others\":32")).others==32&&mod::parseConfig(withKeys(probe,"\"others\":0")).others==0);
    assert(refused(withKeys(probe,"\"others\":33")));assert(refused(withKeys(probe,"\"others\":true")));assert(refused(withKeys(probe,"\"others\":\"4\"")));
    assert(refused(withKeys(threaded,"\"others\":4")));                                    // no puppet_probe
    assert(mod::parseConfig(withKeys(threaded,"\"others\":0")).others==0);
    // What other players wear and carry: off by default; gear needs other players and the game provider; carried cases
    // need the gear (they hang on the backpack's copy) and are for at most 32 players at once.
    {std::string porter=R"({"server":"10.1.2.3","slot":0,"nickname":"test","provider":"game","session":123,"game_thread":true,"puppet_probe":true,"required":true,)"+pin+"}";
     auto o=withKeys(porter,"\"others\":4");
     assert(!mod::parseConfig(o).othersGear&&mod::parseConfig(o).othersCarry==0);
     auto g=mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_carry\":4"));assert(g.othersGear&&g.othersCarry==4);
     assert(mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_looks\":true")).othersLooks&&!mod::parseConfig(withKeys(o,"\"others_gear\":true")).othersLooks);
     assert(mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_held\":true")).othersHeld&&!mod::parseConfig(withKeys(o,"\"others_gear\":true")).othersHeld);
     assert(refused(withKeys(o,"\"others_held\":true"))&&refused(withKeys(o,"\"others_gear\":true,\"others_held_apply\":true")));   // held items go with the gear set; the writes need the setting
     assert(mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_held\":true,\"others_held_apply\":true")).othersHeldApply&&!mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_held\":true")).othersHeldApply);
     // Opt-in receiver-only visual throw props (throwprops.h): off by default. War shell observation (warshell.h): on by default where it
     // can run (shot_sync, game provider, game_thread), off without them, and refused when asked for without them.
     assert(!mod::parseConfig(porter).throwPropsApply&&!mod::parseConfig(good).throwPropsApply&&mod::parseConfig(porter).warShells);
     assert(!mod::parseConfig(good).warShells&&!mod::parseConfig(withKeys(porter,"\"shot_sync\":false")).warShells);
     assert(!mod::parseConfig(withKeys(porter,"\"war_shells\":false")).warShells);
     // Drawing the other players' war shells: on with war_shells, off without it, switchable, refused without its channel.
     assert(mod::parseConfig(porter).warShellsDraw&&!mod::parseConfig(good).warShellsDraw&&!mod::parseConfig(withKeys(porter,"\"war_shells\":false")).warShellsDraw);
     assert(!mod::parseConfig(withKeys(porter,"\"war_shells_draw\":false")).warShellsDraw&&mod::parseConfig(withKeys(porter,"\"war_shells\":false,\"war_shells_draw\":true")).warShellsDraw);
     assert(refused(withKeys(porter,"\"shot_sync\":false,\"war_shells_draw\":true"))&&refused(withKeys(good,"\"war_shells_draw\":true")));
     // The freeze follows the drawing; asked for alone it is taken (it acts only with the drawing).
     assert(mod::parseConfig(porter).warShellsFreeze&&!mod::parseConfig(withKeys(porter,"\"war_shells_draw\":false")).warShellsFreeze);
     assert(!mod::parseConfig(withKeys(porter,"\"war_shells_freeze\":false")).warShellsFreeze&&mod::parseConfig(withKeys(porter,"\"war_shells_draw\":false,\"war_shells_freeze\":true")).warShellsFreeze);
     assert(!mod::parseConfig(porter).throwSend&&!mod::parseConfig(good).throwSend);
     assert(mod::parseConfig(withKeys(porter,"\"throw_props_apply\":true")).throwPropsApply);
     assert(mod::parseConfig(withKeys(porter,"\"war_shells\":true")).warShells);
     assert(mod::parseConfig(withKeys(porter,"\"throw_send\":true")).throwSend);
     assert(refused(withKeys(porter,"\"shot_sync\":false,\"throw_props_apply\":true"))&&refused(withKeys(good,"\"throw_props_apply\":true"))&&refused(withKeys(porter,"\"throw_props_apply\":1")));
     assert(refused(withKeys(porter,"\"shot_sync\":false,\"war_shells\":true"))&&refused(withKeys(good,"\"war_shells\":true")));
     assert(refused(withKeys(porter,"\"shot_sync\":false,\"throw_send\":true"))&&refused(withKeys(good,"\"throw_send\":true"))&&refused(withKeys(porter,"\"throw_send\":1")));
     assert(refused(withKeys(o,"\"others_looks\":true"))&&refused(withKeys(o,"\"others_gear\":true,\"others_looks\":1")));   // looks go with the gear set
     // The gear looks (gearlook.h) go with the gear set, and their native writes with them.
     assert(mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_gearlooks\":true")).othersGearLooks&&!mod::parseConfig(withKeys(o,"\"others_gear\":true")).othersGearLooks);
     assert(refused(withKeys(o,"\"others_gearlooks\":true"))&&refused(withKeys(o,"\"others_gear\":true,\"others_gearlooks\":1")));
     {auto a=mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_gearlooks\":true,\"others_gearlooks_apply\":true"));assert(a.othersGearLooks&&a.othersGearLooksApply);}
     assert(!mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_gearlooks\":true")).othersGearLooksApply);
     assert(refused(withKeys(o,"\"others_gear\":true,\"others_gearlooks_apply\":true")));   // the apply key needs the feature
     assert(mod::parseConfig(withKeys(o,"\"others_gear\":true")).othersCarry==0&&mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_carry\":8")).othersCarry==8);
     assert(mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_carry\":32")).othersCarry==32);   // a crowd of stand-ins
     assert(refused(withKeys(o,"\"others_gear\":true,\"others_carry\":33")));assert(refused(withKeys(o,"\"others_carry\":4")));
     // A weapon on other players' bodies: with others_gear; "hand" is HLP_R_Hand, "holster", or a helper name.
     assert(mod::parseConfig(withKeys(o,"\"others_gear\":true")).othersWeapon.empty());
     assert(refused(withKeys(o,"\"others_weapon\":\"hand\"")));                          // no others_gear
     assert(refused(withKeys(o,"\"others_gear\":true,\"others_weapon\":\"HLP_\"")));
     assert(refused(withKeys(o,"\"others_gear\":true,\"others_weapon\":\"R_Hand\"")));
     assert(refused(withKeys(o,"\"others_gear\":true,\"others_weapon\":true")));
     assert(mod::parseConfig(withKeys(o,"\"others_weapon\":\"\"")).othersWeapon.empty());
     assert(mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_weapon\":\"hand\"")).othersWeapon=="HLP_R_Hand");
     assert(mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_weapon\":\"holster\"")).othersWeapon=="holster");
     assert(mod::parseConfig(withKeys(o,"\"others_gear\":true,\"others_weapon\":\"HLP_Weapon\"")).othersWeapon=="HLP_Weapon");
     assert(refused(withKeys(o,"\"others_gear\":true,\"others_carry\":true")));assert(refused(withKeys(o,"\"others_gear\":1")));
     assert(refused(withKeys(porter,"\"others_gear\":true")));                            // no other players
     assert(mod::parseConfig(withKeys(o,"\"others_gear\":false,\"others_carry\":0")).othersCarry==0);
     // Pings and likes (grouppings.h): off by default; group play over the broadcast relay with others shown.
     auto relayed=withKeys(o,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\"");
     auto coloured=withKeys(relayed,"\"online_server\":\"http://10.1.2.3:8090/auth/ds\",\"strand_token\":\"pass123\",\"player_colours\":true");
     assert(mod::parseConfig(coloured).playerColours);
     assert(refused(withKeys(relayed,"\"player_colours\":true")));
     assert(!mod::parseConfig(relayed).groupPings&&mod::parseConfig(withKeys(relayed,"\"group_pings\":true")).groupPings);
     assert(refused(withKeys(o,"\"group_pings\":true"))&&refused(withKeys(relayed,"\"group_pings\":1")));                          // no relay; not a bool
     assert(refused(withKeys(porter,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"group_pings\":true")));   // no others
     // Signals of the players near (groupsignals.h): off by default; the same group play; the voice only with them.
     {auto on=mod::parseConfig(withKeys(relayed,"\"group_signals\":true"));assert(on.groupSignals&&!on.groupShout&&!mod::parseConfig(relayed).groupSignals);
      assert(mod::parseConfig(withKeys(relayed,"\"group_signals\":true,\"group_shout\":true")).groupShout);
      assert(refused(withKeys(relayed,"\"group_shout\":true"))&&refused(withKeys(relayed,"\"group_signals\":1")));
      assert(refused(withKeys(o,"\"group_signals\":true")));}                                                                   // no relay
     // Cargo handed over (handover.h): off by default; group play over the broadcast relay with others shown, and the
     // server with the notice token; H unless handover_key says another key, never another co-op key.
     {auto served=withKeys(relayed,"\"online_server\":\"http://10.1.2.3:49100/w77/auth/ds\",\"strand_notices\":true,\"strand_token\":\"abcDEF123\"");
      assert(!mod::parseConfig(served).groupHandover);
      auto h=mod::parseConfig(withKeys(served,"\"group_handover\":true"));assert(h.groupHandover&&h.handoverKey==0x48&&h.handoverPrompt);
      assert(!mod::parseConfig(served).handoverPrompt);
      assert(!mod::parseConfig(withKeys(served,"\"group_handover\":true,\"handover_prompt\":false")).handoverPrompt);
      assert(refused(withKeys(served,"\"handover_prompt\":1")));
      assert(mod::parseConfig(withKeys(served,"\"group_handover\":true,\"handover_key\":71")).handoverKey==71);
      assert(refused(withKeys(served,"\"group_handover\":true,\"handover_key\":78")));   // N: blood for a downed player
      assert(refused(withKeys(relayed,"\"group_handover\":true")));                                                   // no server
      assert(refused(withKeys(withKeys(o,"\"online_server\":\"http://10.1.2.3:49100/w77/auth/ds\",\"strand_notices\":true,\"strand_token\":\"abcDEF123\""),"\"group_handover\":true")));   // no relay
      assert(refused(withKeys(served,"\"handover_key\":71"))&&refused(withKeys(served,"\"group_handover\":true,\"handover_key\":0")));
      assert(refused(withKeys(served,"\"group_handover\":true,\"handover_key\":74"))&&refused(withKeys(served,"\"group_handover\":1")));   // J: the passenger key
      // Loading onto another player's vehicle (vehicleload.h): off by default; with the hand-over and his vehicles or carts shown.
      assert(!mod::parseConfig(withKeys(served,"\"group_handover\":true,\"others_vehicles\":true")).groupLoad);
      assert(mod::parseConfig(withKeys(served,"\"group_handover\":true,\"others_vehicles\":true,\"group_load\":true")).groupLoad);
      assert(mod::parseConfig(withKeys(served,"\"group_handover\":true,\"others_carts\":true,\"group_load\":true")).groupLoad);
      assert(refused(withKeys(served,"\"group_handover\":true,\"group_load\":true")));                          // nothing of theirs shown
      assert(refused(withKeys(served,"\"others_vehicles\":true,\"group_load\":true")));                         // no hand-over
      assert(refused(withKeys(served,"\"group_handover\":true,\"others_vehicles\":true,\"group_load\":1")));}
     // Blood for a downed or caught player (rescue.h): the same conditions as pings.
     assert(!mod::parseConfig(relayed).groupRescue&&mod::parseConfig(withKeys(relayed,"\"group_rescue\":true")).groupRescue);
     assert(refused(withKeys(o,"\"group_rescue\":true"))&&refused(withKeys(relayed,"\"group_rescue\":1")));                          // no relay; not a bool
     assert(refused(withKeys(porter,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"group_rescue\":true")));   // no others
     assert(!mod::parseConfig(relayed).groupPullFree&&mod::parseConfig(withKeys(relayed,"\"group_pull_free\":true")).groupPullFree);
     assert(refused(withKeys(relayed,"\"group_pull_free\":1")));
     assert(refused(withKeys(o,"\"group_pull_free\":true")));
     // Odradek scans for the players near (groupscan.h): off by default; the same group play.
     {assert(mod::parseConfig(withKeys(relayed,"\"group_scan\":true")).groupScan&&!mod::parseConfig(relayed).groupScan);
      assert(refused(withKeys(relayed,"\"group_scan\":1")));
      assert(refused(withKeys(o,"\"group_scan\":true")));}                                                                    // no relay
     // Deliveries made together (together.h): off by default; the same group play, with the server and its notice token.
     {auto served=withKeys(relayed,"\"online_server\":\"http://10.1.2.3:49100/w1/auth/ds\",\"strand_token\":\"t0ken\",\"strand_notices\":true");
      assert(!mod::parseConfig(served).groupTogether&&mod::parseConfig(withKeys(served,"\"group_together\":true")).groupTogether);
      assert(refused(withKeys(relayed,"\"group_together\":true")));                                                  // no server or token
      assert(refused(withKeys(served,"\"group_together\":1")));                                                       // not a bool
      assert(refused(withKeys(o,"\"online_server\":\"http://10.1.2.3:49100/w1/auth/ds\",\"strand_token\":\"t0ken\",\"strand_notices\":true,\"group_together\":true")));}   // no relay
     // The player list (roster.h): off by default; the same group play.
     {assert(!mod::parseConfig(relayed).groupRoster&&mod::parseConfig(withKeys(relayed,"\"group_roster\":true")).groupRoster);
      assert(refused(withKeys(relayed,"\"group_roster\":1")));
      assert(mod::parseConfig(withKeys(relayed,"\"group_roster\":true,\"online_server\":\"http://10.1.2.3:49100/w1/auth/ds\",\"strand_token\":\"t0ken\"")).groupRoster);   // its far players: the server's map list with the token
      assert(refused(withKeys(o,"\"group_roster\":true")));}                                                                   // no relay
     // The mod status screen (modstatus.h): on in every mode, F5 unless another key is chosen, 0 for no key, never a key co-op or the game uses.
     {assert(mod::parseConfig(o).statusScreen&&mod::parseConfig(o).statusKey==0x74);                                             // on by default, solo too
      assert(!mod::parseConfig(withKeys(o,"\"status_screen\":false")).statusScreen);
      assert(mod::parseConfig(withKeys(o,"\"status_key\":119")).statusKey==119);
      assert(mod::parseConfig(withKeys(o,"\"status_key\":0")).statusKey==0);                                                     // no key
      assert(refused(withKeys(o,"\"status_screen\":1")));assert(refused(withKeys(o,"\"status_key\":255")));
      assert(refused(withKeys(o,"\"status_screen\":false,\"status_key\":119")));                                               // a key without the screen
      for(unsigned key:{0x70u,0x72u,0x76u,0x1bu,0x48u,0x4au,0x4bu,0x79u})assert(refused(withKeys(o,"\"status_key\":"+std::to_string(key))));
      assert(refused(withKeys(relayed,"\"story_panel\":true,\"status_key\":115")));}                                           // the group panel's key
     // The player's own look (ownlook.h): on in every mode; the launcher names the player and says when this start loads another player's save.
     {const auto k=mod::parseConfig(o);assert(k.keepOwnLook&&k.lookPlayer==0&&!k.lookFromOther);
      assert(!mod::parseConfig(withKeys(o,"\"keep_own_look\":false")).keepOwnLook);
      const auto k2=mod::parseConfig(withKeys(o,"\"look_player\":76561,\"look_from_other\":true"));assert(k2.keepOwnLook&&k2.lookPlayer==76561&&k2.lookFromOther);
      assert(refused(withKeys(o,"\"keep_own_look\":1")));assert(refused(withKeys(o,"\"look_player\":\"7\"")));assert(refused(withKeys(o,"\"look_player\":4294967296")));
      assert(refused(withKeys(o,"\"keep_own_look\":false,\"look_from_other\":true")));assert(refused(withKeys(o,"\"keep_own_look\":false,\"look_player\":5")));   // facts without the feature
      assert(!mod::parseConfig(withKeys(o,"\"keep_own_look\":false,\"look_from_other\":false")).lookFromOther);}
     // Joiner cargo: the launcher's origin and generation (both or neither) and the player's standing answer.
     {const auto k=mod::parseConfig(o);assert(k.joinerOrigin.empty()&&k.joinerGeneration.empty()&&k.joinerCargo=="ask");
      const auto j=mod::parseConfig(withKeys(o,"\"joiner_origin\":\"host-save\",\"joiner_generation\":\"1a2b3c4d-244349\",\"joiner_cargo\":\"order\""));assert(j.joinerOrigin=="host-save"&&j.joinerGeneration=="1a2b3c4d-244349"&&j.joinerCargo=="order");
      assert(refused(withKeys(o,"\"joiner_origin\":\"host-save\"")));assert(refused(withKeys(o,"\"joiner_generation\":\"g1\"")));assert(refused(withKeys(o,"\"joiner_origin\":\"mine\",\"joiner_generation\":\"g1\"")));
      assert(refused(withKeys(o,"\"joiner_origin\":\"host-save\",\"joiner_generation\":\"a b\"")));assert(refused(withKeys(o,"\"joiner_cargo\":\"all\"")));}
     // The group story display (storypanel.h): off by default; group play; F4 held unless another key is chosen, never one this game or co-op uses.
     {assert(!mod::parseConfig(relayed).storyPanel&&mod::parseConfig(withKeys(relayed,"\"story_panel\":true")).storyPanel);
      assert(mod::parseConfig(withKeys(relayed,"\"story_panel\":true")).storyPanelKey==0x73);
      assert(mod::parseConfig(withKeys(relayed,"\"story_panel\":true,\"story_panel_key\":120")).storyPanelKey==120);
      assert(refused(withKeys(relayed,"\"story_panel\":1")));                                                       // not a bool
      assert(refused(withKeys(o,"\"story_panel\":true")));                                                          // no relay
      assert(refused(withKeys(relayed,"\"story_panel_key\":120")));                                                 // a key without the display
      for(int key:{0,255,121,122,72,74,75,66,112})                                                                  // F10 and F11 (agree, skip), H, J, K, B, F1
          assert(refused(withKeys(relayed,"\"story_panel\":true,\"story_panel_key\":"+std::to_string(key))));
      // The group menu's own key: none unless chosen, only with the menu, and none another thing has.
      {const std::string m="\"overlay\":true,\"group_menu\":true,\"group_menu_key\":";
       assert(mod::parseConfig(withKeys(relayed,m+"120")).groupMenuKey==120&&refused(withKeys(relayed,m+"255")));
       assert(refused(withKeys(relayed,"\"group_menu\":false,\"group_menu_key\":120")));
       assert(mod::parseConfig(withKeys(relayed,m+"79")).groupMenuKey==79&&refused(withKeys(relayed,"\"group_roster\":true,"+m+"79")));
       assert(refused(withKeys(relayed,"\"status_screen\":true,\"status_key\":120,"+m+"120")));}
      assert(mod::parseConfig(withKeys(relayed,"\"story_panel\":true,\"story_panel_key\":79")).storyPanelKey==79);   // O is free without the player list
      assert(refused(withKeys(relayed,"\"story_panel\":true,\"group_roster\":true,\"story_panel_key\":79")));    // and the player list's with it
      // The group's menu: on, with the panel's key; a key of its own is one nothing else uses.
      {const auto on=mod::parseConfig(relayed);assert(on.groupMenu&&on.groupMenuNews&&on.groupMenuKey==0);
       assert(mod::parseConfig(relayed).suitColor==-1&&mod::parseConfig(withKeys(relayed,"\"suit_color\":\"16\"")).suitColor==16&&mod::parseConfig(withKeys(relayed,"\"suit_color\":\"game\"")).suitColor==-1);
       for(auto bad:{"\"suit_color\":\"17\"","\"suit_color\":3","\"suit_color\":\"red\""}){bool refused=false;try{mod::parseConfig(withKeys(relayed,bad));}catch(const std::exception&){refused=true;}assert(refused);}
       assert(mod::parseConfig(relayed).replaceRuinedCargo&&!mod::parseConfig(withKeys(relayed,"\"replace_ruined_cargo\":false")).replaceRuinedCargo);
       const auto own=mod::parseConfig(withKeys(relayed,"\"group_menu_key\":120,\"group_menu_news\":false"));assert(own.groupMenuKey==120&&!own.groupMenuNews);assert(!mod::parseConfig(withKeys(relayed,"\"group_menu\":false")).groupMenu);
       for(int key:{255,112,27,66,116})assert(refused(withKeys(relayed,"\"group_menu_key\":"+std::to_string(key))));   // F1, Escape, B, F5
       assert(refused(withKeys(relayed,"\"group_menu\":false,\"group_menu_key\":120")));assert(refused(withKeys(relayed,"\"group_menu\":1")));}
      // The two cards: on with the display, switched off one by one, never without the display.
      {auto on=mod::parseConfig(withKeys(relayed,"\"story_panel\":true"));assert(on.storyCardTerminal&&on.storyCardCutscene);
       auto off=mod::parseConfig(withKeys(relayed,"\"story_panel\":true,\"story_card_terminal\":false,\"story_card_cutscene\":false"));assert(!off.storyCardTerminal&&!off.storyCardCutscene);
       assert(refused(withKeys(relayed,"\"story_card_terminal\":false")));assert(refused(withKeys(relayed,"\"story_panel\":true,\"story_card_cutscene\":1")));}}
     // Carrying another player (carryplayer.h): off by default; the same group play.
     {assert(!mod::parseConfig(relayed).groupCarry&&mod::parseConfig(withKeys(relayed,"\"group_carry\":true")).groupCarry);
      assert(refused(withKeys(relayed,"\"group_carry\":1")));
      assert(refused(withKeys(o,"\"group_carry\":true")));}                                                                     // no relay
     // Story bosses together (storyboss.h): on by default in group play over the broadcast relay with others, game_thread and
     // puppet_probe (owner 2026-12-16), the human bosses with it; each switchable, and off without its needs (never refused).
     {auto on=mod::parseConfig(relayed);assert(on.groupBosses&&on.groupBossHiggs&&on.groupBossCliff);
      assert(mod::parseConfig(withKeys(relayed,"\"group_bosses\":true")).groupBosses);
      auto off=mod::parseConfig(withKeys(relayed,"\"group_bosses\":false"));assert(!off.groupBosses&&!off.groupBossHiggs&&!off.groupBossCliff);
      auto higgs=mod::parseConfig(withKeys(relayed,"\"group_boss_higgs\":false"));assert(higgs.groupBosses&&!higgs.groupBossHiggs&&higgs.groupBossCliff);
      auto cliff=mod::parseConfig(withKeys(relayed,"\"group_boss_cliff\":false"));assert(cliff.groupBosses&&cliff.groupBossHiggs&&!cliff.groupBossCliff);
      assert(!mod::parseConfig(o).groupBosses&&!mod::parseConfig(o).groupBossHiggs);                                         // no relay: off by itself
      assert(refused(withKeys(relayed,"\"group_bosses\":false,\"group_boss_higgs\":true")));}                            // a human boss still needs the story bosses
     assert(refused(withKeys(o,"\"group_bosses\":true"))&&refused(withKeys(relayed,"\"group_bosses\":1")));                   // no relay; not a bool
     assert(refused(withKeys(porter,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"group_bosses\":true")));   // no others
     // Boss Battle replays shared as story bosses (group_boss_replays): off by default, only with group_bosses.
     assert(!mod::parseConfig(withKeys(relayed,"\"group_bosses\":true")).groupBossReplays);
     assert(mod::parseConfig(withKeys(relayed,"\"group_bosses\":true,\"group_boss_replays\":true")).groupBossReplays);
     assert(mod::parseConfig(withKeys(relayed,"\"group_boss_replays\":true")).groupBossReplays);                            // the story bosses are on by default
     assert(refused(withKeys(relayed,"\"group_bosses\":false,\"group_boss_replays\":true"))&&refused(withKeys(relayed,"\"group_bosses\":true,\"group_boss_replays\":1")));
     // A route challenge started together (docs/ROUTES.md "Starting together"): off by default; group play with K.
     assert(!mod::parseConfig(relayed).routeTogether&&mod::parseConfig(withKeys(relayed,"\"route_together\":true,\"route_record_key\":75")).routeTogether);
     assert(refused(withKeys(o,"\"route_together\":true"))&&refused(withKeys(relayed,"\"route_together\":1")));                         // no relay; not a bool
     assert(refused(withKeys(relayed,"\"route_together\":true,\"route_record_key\":0")));                                             // no K
     assert(refused(withKeys(porter,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"route_together\":true")));}   // no others
    // Gestures (gestures.h): off by default; the game thread, puppet_probe and the mirrored animation controls.
    {assert(!mod::parseConfig(probe).gestures&&mod::parseConfig(withKeys(probe,"\"gestures\":true")).gestures);
     assert(refused(withKeys(threaded,"\"gestures\":true"))&&refused(withKeys(probe,"\"gestures\":true,\"partner_animation\":false")));
     assert(refused(withKeys(probe,"\"gestures\":1")));}
    // Other players' skeletons (skeleton.h): on by default with the mirrored animation controls, off without them; the lab
    // log off by default.
    {assert(mod::parseConfig(probe).partnerSkeleton&&!mod::parseConfig(probe).skeletonLog);
     assert(!mod::parseConfig(withKeys(probe,"\"partner_animation\":false")).partnerSkeleton);
     assert(!mod::parseConfig(withKeys(probe,"\"partner_skeleton\":false")).partnerSkeleton);
     assert(refused(withKeys(probe,"\"partner_skeleton\":true,\"partner_animation\":false"))&&refused(withKeys(probe,"\"partner_skeleton\":1")));
     assert(mod::parseConfig(withKeys(probe,"\"skeleton_log\":true")).skeletonLog);}
    // The relay for other players: numeric address on loopback (or the listed server's), a key, an id, and others on.
    {auto o=withKeys(probe,"\"others\":4");auto r=[&](const char* more){return withKeys(o,more);};
     auto c=mod::parseConfig(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"group-1\",\"player_id\":77"));
     assert(c.relayAddress==0x7f000001&&c.relayPort==8090&&c.relayKey=="group-1"&&c.playerId==77);
     assert(refused(r("\"relay\":\"10.1.2.3:8090\",\"relay_key\":\"k\",\"player_id\":77")));      // neither loopback nor the listed server
     assert(refused(r("\"relay\":\"localhost:8090\",\"relay_key\":\"k\",\"player_id\":77")));
     assert(refused(r("\"relay\":\"127.0.0.1:0\",\"relay_key\":\"k\",\"player_id\":77")));
     assert(refused(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\"")));                         // no id
     assert(refused(r("\"relay\":\"127.0.0.1:8090\",\"player_id\":77")));                            // no key
     assert(refused(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"a b\",\"player_id\":77")));
     assert(refused(r("\"relay_key\":\"k\"")));
     // How other players travel: broadcast, the only mode; an old config that says so loads, "pairs" (removed in 0.3.5) and anything else is refused, and only with a relay.
     assert(mod::parseConfig(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\"")).others>0);
     for(auto bad:{"\"pairs\"","\"fanout\"","\"Broadcast\"","\"\"","true","2"})assert(refused(r((std::string("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":")+bad).c_str())));
     assert(refused(r("\"relay_mode\":\"broadcast\"")));                                         // no relay
     // Who he sees: everyone by default, friends or nobody, only in broadcast and only with a relay.
     assert(c.showOthers=="everyone");
     for(auto show:{"everyone","friends","nobody"})assert(mod::parseConfig(r((std::string("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"show_others\":\"")+show+"\"").c_str())).showOthers==show);
     for(auto bad:{"\"all\"","\"Friends\"","\"\"","1"})assert(refused(r((std::string("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"show_others\":")+bad).c_str())));
     assert(refused(r("\"show_others\":\"nobody\"")));                                         // no relay
     // Fights with visitors: on by default in group play (owner 2026-12-16: the shared catchers ship on), each switchable;
     // only in broadcast, with a relay, the game provider and the game thread; off without them (never refused).
     assert(c.hostFights&&c.joinFights&&!c.fightHandoff);
     assert(!mod::parseConfig(o).hostFights&&!mod::parseConfig(o).joinFights);                                         // no relay: off by itself
     assert(refused(r("\"fight_handoff\":true")));
     {auto f=mod::parseConfig(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"join_fights\":true,\"fight_handoff\":true"));assert(f.fightHandoff);}
     {auto f=mod::parseConfig(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"fight_handoff\":true"));assert(f.fightHandoff&&f.hostFights);}   // the defaults count
     assert(refused(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"host_fights\":false,\"join_fights\":false,\"fight_handoff\":true")));
     {auto b=r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"host_fights\":true,\"join_fights\":true");
      auto f=mod::parseConfig(b);assert(f.hostFights&&f.joinFights);
      auto j=mod::parseConfig(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"host_fights\":false"));assert(!j.hostFights&&j.joinFights);
      auto h=mod::parseConfig(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"join_fights\":false"));assert(h.hostFights&&!h.joinFights);}
     for(auto key:{"host_fights","join_fights"}){
         assert(refused(r((std::string("\"")+key+"\":true").c_str())));                                                                        // no relay
         assert(refused(r((std::string("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"")+key+"\":1").c_str())));}
     assert(refused(withKeys(probe,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":77")));}   // others off
    // Group play: the players' own server is listed as `server`, and only a listed address (or loopback) may be the
    // relay or the online server. A config with no server runs the game alone (the launcher's Play solo).
    {std::string synthetic=R"({"server":"10.1.2.3","slot":0,"nickname":"test","provider":"synthetic","session":123})";
     auto c=mod::parseConfig(synthetic);assert(c.server=="10.1.2.3"&&c.serverAddress==0x0a010203u&&c.slot==0);
     {auto five=synthetic;five.replace(five.find("\"slot\":0"),8,"\"slot\":5");assert(mod::parseConfig(five).slot==5);}
     assert(!mod::parseConfig(good).serverAddress&&!refused(R"({"slot":0,"nickname":"test","provider":"synthetic","session":123})"));
     for(auto bad:{"\"localhost\"","\"224.0.0.1\"","\"0.0.0.0\"","\"10.1.2.3:80\"","true","\"\""}){auto b=synthetic;b.replace(b.find("\"10.1.2.3\""),10,bad);assert(refused(b));}
     // The retired two-player link's keys (an old config's) load and do nothing.
     for(auto more:{"\"role\":\"host\"","\"role\":\"guest\"","\"peer_slot\":1","\"bind\":\"10.1.2.9\"","\"share_orders\":true","\"share_roads\":true","\"share_enemies\":true","\"share_saved_structures\":true","\"peer\":\"10.9.9.9\"","\"udp_port\":50000"})assert(!refused(withKeys(synthetic,more)));
     assert(!refused(withKeys(synthetic,"\"role\":\"none\",\"share_orders\":false,\"share_environment\":\"off\",\"partner\":\"off\"")));
     std::string game=R"({"server":"10.1.2.3","slot":0,"nickname":"test","provider":"game","session":123,"game_thread":true,"puppet_probe":true,"required":true,)"+pin+"}";
     assert(mod::parseConfig(game).puppetProbe);
     for(auto more:{"\"partner\":\"own\"","\"partner\":\"peer\"","\"share_environment\":\"rain\"","\"carry_visual\":true","\"notices\":true"})assert(!refused(withKeys(game,more)));
     auto full=mod::parseConfig(withKeys(game,"\"partner_tag\":true,\"help_page\":true,\"server_info\":true,\"others\":15,\"relay\":\"10.1.2.3:49100\",\"relay_key\":\"w77\",\"player_id\":999999999999999,\"online_server\":\"http://10.1.2.3:49100/w77/auth/ds\""));
     assert(full.others==15&&full.relayAddress==0x0a010203u&&full.relayPort==49100&&full.playerId==999999999999999ull&&full.onlineServer=="http://10.1.2.3:49100/w77/auth/ds"&&full.partnerTag&&full.helpPage&&full.serverInfo);
     assert(refused(withKeys(game,"\"others\":15,\"relay\":\"10.1.2.3:49100\",\"relay_key\":\"w77\",\"player_id\":1000000000000000")));   // an id is at most 15 digits
     auto o=withKeys(game,"\"others\":4");
     assert(refused(withKeys(o,"\"relay\":\"10.9.9.9:49100\",\"relay_key\":\"k\",\"player_id\":7")));           // not the listed server
     assert(mod::parseConfig(withKeys(o,"\"relay\":\"127.0.0.1:49100\",\"relay_key\":\"k\",\"player_id\":7")).relayAddress==0x7f000001u);   // the server's own PC
     assert(refused(withKeys(game,"\"online_server\":\"http://10.9.9.9:49100/w77/auth/ds\"")));
     assert(mod::parseConfig(withKeys(game,"\"online_server\":\"http://127.0.0.1:49100/w77/auth/ds\"")).onlineServer=="http://127.0.0.1:49100/w77/auth/ds");
     // Co-op with the game's own online service (game_service): group play only, no test tools, and what would reach that service or a stranger's world through it is
     // off whatever the config says, by name; the rest stays as it was.
     {auto all=withKeys(game,"\"others\":4,\"relay\":\"10.1.2.3:49100\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"online_server\":\"http://10.1.2.3:49100/w77/t/T1/auth/ds\",\"strand_token\":\"abcDEF123\",\"build_received\":true,\"build_social\":true,\"others_vehicles\":true,\"parked_vehicles\":true,\"vehicle_drive_apply\":true,\"group_enemies\":true,\"group_orders\":true,\"group_roads\":true,\"group_materials\":true,\"group_wear\":true,\"group_signs\":true,\"group_footpaths\":true,\"group_ziplines\":true,\"group_voidouts\":true,\"group_handover\":true,\"group_load\":true,\"offer_strand\":true,\"strand_notices\":true,\"lost_cargo_notices\":true,\"server_world\":\"a1b2c3d4\",\"free_build\":true,\"jobs\":true,\"strandbox\":true,\"job_token\":\"abc\",\"job_finder\":true,\"chat\":true,\"group_pings\":true");
      auto before=mod::parseConfig(all);assert(!before.gameService&&before.serviceOff.empty()&&before.jobs&&before.caseLedger&&before.shareWorldCargo&&before.parkedVehicles&&before.vehicleDriveApply);
      auto c=mod::parseConfig(withKeys(all,"\"game_service\":true"));
      assert(c.gameService&&!c.jobs&&!c.strandbox&&!c.strandboxKey&&!c.jobFinder&&c.jobToken.empty()&&!c.freeBuild&&!c.caseLedger&&!c.caseMarkers&&!c.shareWorldCargo&&!c.shareStoryCases&&!c.joinerRestoreKey);
      assert(!c.groupRoads&&!c.groupMaterials&&!c.groupWear&&!c.groupVoidouts&&!c.groupHandover&&!c.groupLoad&&!c.buildSocial&&!c.groupFootpaths&&!c.offerStrand&&!c.strandNotices&&!c.lostCargoNotices&&!c.groupSigns&&!c.groupZiplines&&!c.parkedVehicles&&!c.vehicleDriveApply&&c.serverWorld.empty());
      assert(c.chat&&c.groupPings&&c.groupEnemies&&c.groupOrders&&c.othersVehicles&&c.buildReceived&&c.others==4&&!c.onlineServer.empty());
      assert(c.serviceOff.size()==22&&std::count(c.serviceOff.begin(),c.serviceOff.end(),"case_ledger")==1&&std::count(c.serviceOff.begin(),c.serviceOff.end(),"server_world")==1);
      assert(refused(withKeys(game,"\"game_service\":true")));   // alone there is comfort.dll for that, not this
      for(auto tool:{"\"debug_menu\":true","\"test_mode\":{}","\"lab_godmode\":true"})assert(refused(withKeys(withKeys(all,"\"game_service\":true"),tool)));
      {auto h=mod::parseConfig(withKeys(all,"\"game_service\":true,\"hostile\":true,\"hostile_key\":71"));assert(!h.hostile&&!h.hostileKey&&h.serviceOff.size()==23);}
      {auto w=mod::parseConfig(withKeys(all,"\"game_service\":true,\"powers\":true"));assert(!w.powers&&w.serviceOff.size()==23);}
      // The lab's stand-in for that service: this PC only, and only in this mode.
#ifndef COOP_RELEASE
      assert(mod::parseConfig(withKeys(all,"\"game_service\":true,\"game_service_stand_in\":\"http://127.0.0.1:49300/s/auth/ds\"")).serviceStandIn=="http://127.0.0.1:49300/s/auth/ds");
#else
      assert(refused(withKeys(all,"\"game_service\":true,\"game_service_stand_in\":\"http://127.0.0.1:49300/s/auth/ds\"")));   // a lab key: never in a release build
#endif
      assert(refused(withKeys(all,"\"game_service_stand_in\":\"http://127.0.0.1:49300/s/auth/ds\""))&&refused(withKeys(all,"\"game_service\":true,\"game_service_stand_in\":\"http://10.1.2.3:49300/s/auth/ds\"")));}
     // What the game is told (strand_notices.h): with online_server and the notice token the launcher took; nothing alone.
     {auto online=withKeys(game,"\"online_server\":\"http://10.1.2.3:49100/w77/t/T1/auth/ds\"");
      assert(mod::parseConfig(withKeys(game,"\"free_build\":true")).freeBuild);
      assert(mod::parseConfig(withKeys(game,"\"powers\":true")).powers&&!mod::parseConfig(game).powers);
      {auto seen=mod::parseConfig(withKeys(online,"\"player_map\":true,\"strand_token\":\"abcDEF123\""));assert(seen.playerMap&&!seen.chat);
       assert(refused(withKeys(online,"\"player_map\":true"))&&refused(withKeys(game,"\"player_map\":true,\"strand_token\":\"abc\"")));}
      // Map markers shared (groupmarkers.h): the same server and token, group play only.
      {auto pins=mod::parseConfig(withKeys(online,"\"group_markers\":true,\"strand_token\":\"abcDEF123\""));assert(pins.groupMarkers&&!pins.playerMap&&!mod::parseConfig(withKeys(online,"\"player_map\":true,\"strand_token\":\"abcDEF123\"")).groupMarkers);
       assert(refused(withKeys(online,"\"group_markers\":true"))&&refused(withKeys(game,"\"group_markers\":true,\"strand_token\":\"abc\""))&&refused(withKeys(online,"\"group_markers\":1,\"strand_token\":\"abc\"")));}
      {auto kept=mod::parseConfig(withKeys(online,"\"server_world\":\"a1b2c3d4\",\"strand_token\":\"abcDEF123\""));assert(kept.serverWorld=="a1b2c3d4");
       assert(refused(withKeys(online,"\"server_world\":\"a1b2c3d4\""))&&refused(withKeys(game,"\"server_world\":\"a1b2c3d4\",\"strand_token\":\"abc\""))&&refused(withKeys(online,"\"server_world\":\"a1\",\"strand_token\":\"abc\""))&&refused(withKeys(online,"\"server_world\":\"a b c d\",\"strand_token\":\"abc\"")));}
      {auto said=mod::parseConfig(withKeys(online,"\"chat\":true,\"strand_token\":\"abcDEF123\""));assert(said.chat&&!said.quickChat&&!said.strandNotices);
       assert(mod::parseConfig(withKeys(online,"\"chat\":true,\"quick_chat\":true,\"strand_token\":\"abcDEF123\"")).quickChat);
       assert(refused(withKeys(online,"\"quick_chat\":true"))&&refused(withKeys(online,"\"quick_chat\":true,\"strand_token\":\"abcDEF123\""))&&refused(withKeys(online,"\"chat\":true,\"quick_chat\":1,\"strand_token\":\"abcDEF123\"")));
       assert(refused(withKeys(online,"\"chat\":true"))&&refused(withKeys(game,"\"chat\":true,\"strand_token\":\"abc\"")));}
      // Lost cargo notices (lostcargo.h): the same server and token; off by default, nothing alone.
      {auto lost=mod::parseConfig(withKeys(online,"\"lost_cargo_notices\":true,\"strand_token\":\"abcDEF123\""));assert(lost.lostCargoNotices&&!lost.strandNotices);
       assert(!mod::parseConfig(withKeys(online,"\"strand_notices\":true,\"strand_token\":\"abc\"")).lostCargoNotices);
       assert(refused(withKeys(online,"\"lost_cargo_notices\":true"))&&refused(withKeys(game,"\"lost_cargo_notices\":true,\"strand_token\":\"abc\""))
              &&refused(withKeys(withKeys(game,"\"online_server\":\"http://10.1.2.3:49100/w77/gate\""),"\"lost_cargo_notices\":true,\"strand_token\":\"abc\"")));}
      // Player statistics (playerstats.h): off by default; the server and its token, nothing else.
      {auto counted=mod::parseConfig(withKeys(online,"\"player_stats\":true,\"strand_token\":\"abcDEF123\""));assert(counted.playerStats&&!counted.chat&&!mod::parseConfig(online).playerStats);
       assert(refused(withKeys(online,"\"player_stats\":true"))&&refused(withKeys(game,"\"player_stats\":true,\"strand_token\":\"abc\""))&&refused(withKeys(online,"\"player_stats\":1,\"strand_token\":\"abc\"")));}
      // Presence while nobody is near: the leaderboards count it, and the map (with its HUD markers) and travel place a lone
      // player from it; without it the server keeps him where he last had someone near (live: playerhud, the map's place of a
      // player 370 m from the other stayed at his teleport for 60 s while he walked 60 m on).
      {auto map=mod::parseConfig(withKeys(online,"\"player_map\":true,\"strand_token\":\"abcDEF123\""));
       assert(mod::soloPresence(map)&&!map.playerStats);
       assert(mod::soloPresence(mod::parseConfig(withKeys(online,"\"player_map\":true,\"player_hud\":true,\"strand_token\":\"abcDEF123\""))));
       assert(mod::soloPresence(mod::parseConfig(withKeys(online,"\"player_stats\":true,\"strand_token\":\"abcDEF123\""))));
       assert(!mod::soloPresence(mod::parseConfig(withKeys(online,"\"chat\":true,\"strand_token\":\"abcDEF123\""))));
       assert(!mod::soloPresence(mod::parseConfig(online)));}
      auto told=mod::parseConfig(withKeys(online,"\"strand_notices\":true,\"strand_token\":\"abcDEF123\""));
      assert(told.strandNotices&&told.strandToken=="abcDEF123"&&!mod::parseConfig(online).strandNotices);
      assert(refused(withKeys(game,"\"strand_notices\":true,\"strand_token\":\"abc\"")));                  // no online server
      for(auto bad:{"\"strand_notices\":true","\"strand_notices\":true,\"strand_token\":\"\"","\"strand_notices\":true,\"strand_token\":\"a-b\"",
                    "\"strand_notices\":true,\"strand_token\":\"abcdefghijklmnopqrstuvwxyz0123456\"","\"strand_token\":\"abc\"","\"strand_notices\":1,\"strand_token\":\"abc\""})
          assert(refused(withKeys(online,bad)));
      assert(refused(withKeys(withKeys(game,"\"online_server\":\"http://10.1.2.3:49100/w77/gate\""),"\"strand_notices\":true,\"strand_token\":\"abc\"")));
      assert(mod::serverApiBase("http://10.1.2.3:49100/w77/auth/ds")==std::string("/w77")&&mod::serverApiBase("http://10.1.2.3:49100/w77/k/ann/auth/ds")==std::string("/w77"));
      assert(mod::serverApiBase("http://10.1.2.3:49100/w77/t/T1/auth/ds")==std::string("/w77")&&mod::serverApiBase("http://1.2.3.4:80/auth/ds")==std::string()&&mod::serverApiBase("http://1.2.3.4:80/k/ann/auth/ds")==std::string());
      for(auto bad:{"http://1.2.3.4:80/a/b/auth/ds","http://1.2.3.4:80/w77/x/y/auth/ds","http://1.2.3.4:80/w77//auth/ds","http://1.2.3.4:80/w77/auth/dsx","http://1.2.3.4:80","ftp://1.2.3.4:80/auth/ds"})assert(!mod::serverApiBase(bad));}
     // Received structures built (received.h): off by default, only with the server the game signs in to.
     {auto online=withKeys(game,"\"online_server\":\"http://10.1.2.3:49100/w77/auth/ds\"");
      assert(!mod::parseConfig(online).buildReceived&&mod::parseConfig(withKeys(online,"\"build_received\":true")).buildReceived);
      assert(!mod::parseConfig(withKeys(online,"\"build_received\":false")).buildReceived);
      assert(refused(withKeys(game,"\"build_received\":true")));                                       // no online server
      assert(!mod::parseConfig(withKeys(game,"\"build_received\":false")).buildReceived);
      // Cargo through the server: the case ledger (caseledger.h), on by default in group play; the retired group_cargo is accepted and ignored.
      auto token=withKeys(online,"\"strand_notices\":true,\"strand_token\":\"abcDEF123\"");
      // Signs at once (groupsigns.h): with the server, its notice token and the game thread; off by default.
      assert(!mod::parseConfig(token).groupSigns&&mod::parseConfig(withKeys(token,"\"group_signs\":true")).groupSigns);
      assert(refused(withKeys(online,"\"group_signs\":true"))&&refused(withKeys(game,"\"group_signs\":true")));
      assert(refused(withKeys(token,"\"group_signs\":1"))&&!mod::parseConfig(withKeys(token,"\"group_signs\":false")).groupSigns);
      // group_cargo (the old crate sharing, retired in 0.3.5) is accepted and does nothing: the case ledger replaced it.
      assert(!refused(withKeys(token,"\"group_cargo\":true"))&&!refused(withKeys(online,"\"group_cargo\":true"))&&!refused(withKeys(game,"\"group_cargo\":true")));
      assert(refused(withKeys(token,"\"group_cargo\":1"))&&!mod::parseConfig(withKeys(online,"\"group_cargo\":true")).caseLedger);
      // The case ledger (caseledger.h): on by default in group play, false switches it off, an explicit true needs group play, none runs without it.
      assert(mod::parseConfig(token).caseLedger&&mod::parseConfig(withKeys(token,"\"case_ledger\":true")).caseLedger&&!mod::parseConfig(withKeys(token,"\"case_ledger\":false")).caseLedger);
      assert(mod::parseConfig(withKeys(token,"\"group_cargo\":true")).caseLedger&&!mod::parseConfig(withKeys(token,"\"group_cargo\":true,\"case_ledger\":false")).caseLedger);
      assert(!mod::parseConfig(online).caseLedger&&!mod::parseConfig(game).caseLedger&&!mod::parseConfig(withKeys(online,"\"case_ledger\":false")).caseLedger);
      assert(refused(withKeys(online,"\"case_ledger\":true"))&&refused(withKeys(game,"\"case_ledger\":true"))&&refused(withKeys(token,"\"case_ledger\":1")));
      assert(mod::parseConfig(token).joinerRestoreKey==0x78&&mod::parseConfig(withKeys(token,"\"joiner_restore_key\":0")).joinerRestoreKey==0&&mod::parseConfig(withKeys(token,"\"joiner_restore_key\":121")).joinerRestoreKey==121);
      assert(mod::parseConfig(online).joinerRestoreKey==0&&refused(withKeys(online,"\"joiner_restore_key\":121")));assert(refused(withKeys(token,"\"joiner_restore_key\":255")));assert(refused(withKeys(token,"\"joiner_restore_key\":118")));   // no ledger, out of range, the debug menu's key
      // Generated lost cargo through the ledger: on with it, its own switch, true needs the ledger.
      assert(mod::parseConfig(token).shareWorldCargo&&!mod::parseConfig(withKeys(token,"\"share_world_cargo\":false")).shareWorldCargo&&mod::parseConfig(withKeys(token,"\"share_world_cargo\":true")).shareWorldCargo);
      assert(!mod::parseConfig(withKeys(token,"\"case_ledger\":false")).shareWorldCargo&&!mod::parseConfig(online).shareWorldCargo&&!mod::parseConfig(game).shareWorldCargo);
      assert(refused(withKeys(token,"\"case_ledger\":false,\"share_world_cargo\":true"))&&refused(withKeys(online,"\"share_world_cargo\":true"))&&refused(withKeys(token,"\"share_world_cargo\":1")));
      assert(!mod::parseConfig(token).groupVoidouts&&mod::parseConfig(withKeys(token,"\"group_voidouts\":true")).groupVoidouts);
      assert(!mod::parseConfig(withKeys(token,"\"group_voidouts\":false")).groupVoidouts);
      assert(refused(withKeys(online,"\"group_voidouts\":true"))&&refused(withKeys(game,"\"group_voidouts\":true")));
      assert(refused(withKeys(token,"\"group_voidouts\":1")));
      auto voidOnly=withKeys(online,"\"strand_token\":\"abcDEF123\",\"group_voidouts\":true");
      assert(mod::parseConfig(voidOnly).groupVoidouts&&!mod::parseConfig(voidOnly).strandNotices);
      for(auto bad:{"", "bad-token", "abcdefghijklmnopqrstuvwxyz0123456"}){
          auto config=voidOnly;auto at=config.find("abcDEF123");config.replace(at,9,bad);assert(refused(config));}
      auto noProbe=voidOnly;auto at=noProbe.find("\"puppet_probe\":true");assert(at!=std::string::npos);
      noProbe.replace(at,19,"\"puppet_probe\":false");assert(refused(noProbe));
      assert(mod::parseConfig(withKeys(token,"\"group_enemies\":true")).groupEnemies&&refused(withKeys(online,"\"group_enemies\":true")));
      assert(mod::parseConfig(withKeys(token,"\"group_enemies\":true,\"group_replays\":true")).groupReplays&&!mod::parseConfig(withKeys(token,"\"group_enemies\":true")).groupReplays);
      assert(refused(withKeys(token,"\"group_replays\":true")));   // without the world events
      // Vehicles left for the others (parked.h): group play with the notice token only.
      assert(!mod::parseConfig(token).parkedVehicles&&mod::parseConfig(withKeys(token,"\"parked_vehicles\":true")).parkedVehicles);
      assert(refused(withKeys(online,"\"parked_vehicles\":true"))&&refused(withKeys(game,"\"parked_vehicles\":true")));
      assert(!mod::parseConfig(withKeys(online,"\"parked_vehicles\":false")).parkedVehicles);
      // MULEs in the same place by enemy group (group_enemy_positions) is retired: an old config that has it loads, whatever
      // else it has, and the key is named as retired (the mod log says so).
      {auto relayed=withKeys(token,"\"others\":8,\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7");
       auto enemies=withKeys(relayed,"\"relay_mode\":\"broadcast\",\"group_enemies\":true");
       assert(mod::parseConfig(enemies).retiredKeys.empty());
       for(auto old:{withKeys(enemies,"\"group_enemy_positions\":true"),withKeys(enemies,"\"group_enemy_positions\":false"),withKeys(token,"\"group_enemy_positions\":true"),withKeys(enemies,"\"group_enemy_positions\":1")})
           assert(!refused(old)&&mod::parseConfig(old).retiredKeys==std::vector<std::string>{"group_enemy_positions"});
       // The world's MULEs run by the game of the Sam each engages (worldmules.h): the same needs, off by default.
       assert(!mod::parseConfig(enemies).groupEnemyAuthority&&mod::parseConfig(withKeys(enemies,"\"group_enemy_authority\":true")).groupEnemyAuthority);
       assert(refused(withKeys(relayed,"\"relay_mode\":\"broadcast\",\"group_enemy_authority\":true")));              // no group_enemies
       assert(refused(withKeys(token,"\"group_enemies\":true,\"group_enemy_authority\":true")));                        // no relay
       assert(refused(withKeys(enemies,"\"group_enemy_authority\":1"))&&!mod::parseConfig(withKeys(enemies,"\"group_enemy_authority\":false")).groupEnemyAuthority);
       // The puppets and the camp gate default on (they act only with the MULEs' scheme); the restrain fill is off (its offsets are static only).
       assert(mod::parseConfig(enemies).groupEnemyPuppets&&mod::parseConfig(enemies).groupEnemyCampGate&&!mod::parseConfig(enemies).groupEnemyRestrain);
       assert(!mod::parseConfig(withKeys(enemies,"\"group_enemy_puppets\":false")).groupEnemyPuppets&&mod::parseConfig(withKeys(enemies,"\"group_enemy_restrain\":true")).groupEnemyRestrain);
       assert(refused(withKeys(enemies,"\"group_enemy_camp_gate\":1")));
       // The corpse sharing and the baggage gate are on by default, and so are their native writes once proven live (corpse.h, baggagegate.h).
       assert(mod::parseConfig(enemies).groupCorpses&&mod::parseConfig(enemies).groupCorpseApply==true&&mod::parseConfig(enemies).groupBaggageGate&&mod::parseConfig(enemies).groupBaggageGateApply==true);
       assert(!mod::parseConfig(withKeys(enemies,"\"group_corpses\":false")).groupCorpses&&mod::parseConfig(withKeys(enemies,"\"group_corpse_apply\":true")).groupCorpseApply);
       assert(!mod::parseConfig(withKeys(enemies,"\"group_corpse_apply\":false")).groupCorpseApply&&!mod::parseConfig(withKeys(enemies,"\"group_baggage_gate_apply\":false")).groupBaggageGateApply);
       assert(!mod::parseConfig(withKeys(enemies,"\"group_baggage_gate\":false")).groupBaggageGate&&mod::parseConfig(withKeys(enemies,"\"group_baggage_gate_apply\":true")).groupBaggageGateApply);
       assert(refused(withKeys(enemies,"\"group_corpses\":1"))&&refused(withKeys(enemies,"\"group_baggage_gate_apply\":\"yes\"")));
       // The gazers have their own key, off with the MULEs' on, and refused without it.
       auto camps=withKeys(enemies,"\"group_enemy_authority\":true");
       // The native DamageInfo fallback: on by default where it can run (the MULEs' authority and the game thread), off without them
       // (no refusal for a default), and refused when asked for without the authority.
       assert(!mod::parseConfig(enemies).groupEnemyNativeDamage&&mod::parseConfig(camps).groupEnemyNativeDamage);
       // The separation of a copy from the local Sam: off by default, needs the camps' authority.
       assert(!mod::parseConfig(camps).enemySeparate&&mod::parseConfig(withKeys(camps,"\"enemy_separate\":true")).enemySeparate&&refused(withKeys(camps,"\"enemy_separate\":1"))&&refused(withKeys(enemies,"\"enemy_separate\":true")));
       assert(mod::parseConfig(withKeys(camps,"\"group_enemy_native_damage\":true")).groupEnemyNativeDamage);
       assert(!mod::parseConfig(withKeys(camps,"\"group_enemy_native_damage\":false")).groupEnemyNativeDamage);
       assert(refused(withKeys(enemies,"\"group_enemy_native_damage\":true")));     // no group_enemy_authority
       assert(refused(withKeys(camps,"\"group_enemy_native_damage\":1")));
       assert(!mod::parseConfig(camps).groupGazerAuthority&&mod::parseConfig(withKeys(camps,"\"group_gazer_authority\":true")).groupGazerAuthority);
       assert(!mod::parseConfig(camps).groupBtHunts&&mod::parseConfig(withKeys(camps,"\"group_bt_hunts\":true")).groupBtHunts&&refused(withKeys(enemies,"\"group_bt_hunts\":true")));
       assert(refused(withKeys(enemies,"\"group_gazer_authority\":true"))&&refused(withKeys(camps,"\"group_gazer_authority\":1")));
       // Enemies perceive every Sam's body (perceive.h): the feature is on by default and inert without the camps' authority; each write to the
       // game has a key of its own, off by default, and refused without what it stands on.
       assert(mod::parseConfig(enemies).groupEnemyPerceive&&!mod::parseConfig(enemies).groupEnemyPerceiveApply&&!mod::parseConfig(enemies).groupEnemyPerceivePickApply);
       assert(!mod::parseConfig(withKeys(enemies,"\"group_enemy_perceive\":false")).groupEnemyPerceive&&refused(withKeys(enemies,"\"group_enemy_perceive\":1")));
       assert(mod::parseConfig(enemies).groupGazerHealth&&!mod::parseConfig(withKeys(enemies,"\"group_gazer_health\":false")).groupGazerHealth&&refused(withKeys(enemies,"\"group_gazer_health\":1")));   // gazer life shared: on, no authority needed
       assert(mod::parseConfig(enemies).groupEnemyVitals&&!mod::parseConfig(withKeys(enemies,"\"group_enemy_vitals\":false")).groupEnemyVitals&&refused(withKeys(enemies,"\"group_enemy_vitals\":1")));   // a followed MULE shows its authority's health: on, inert without the authority
       assert(mod::parseConfig(withKeys(camps,"\"group_enemy_perceive_apply\":true")).groupEnemyPerceiveApply);
       assert(mod::parseConfig(withKeys(camps,"\"group_enemy_perceive_apply\":true,\"group_enemy_perceive_pick_apply\":true")).groupEnemyPerceivePickApply);
       assert(refused(withKeys(enemies,"\"group_enemy_perceive_apply\":true"))&&refused(withKeys(camps,"\"group_enemy_perceive\":false,\"group_enemy_perceive_apply\":true")));   // no authority, or the feature off
       assert(refused(withKeys(camps,"\"group_enemy_perceive_pick_apply\":true")));                                                                                              // no apply
       assert(refused(withKeys(camps,"\"group_enemy_perceive_apply\":1")));}
      // Orders taken together (grouporders.h): group play with the notice token only.
      assert(!mod::parseConfig(token).groupBoard&&mod::parseConfig(withKeys(token,"\"group_board\":true")).groupBoard);
      assert(refused(withKeys(online,"\"group_board\":true"))&&refused(withKeys(game,"\"group_board\":true")));
      assert(!mod::parseConfig(token).groupOrders&&mod::parseConfig(withKeys(token,"\"group_orders\":true")).groupOrders);
      assert(!mod::parseConfig(token).shareStoryCases&&refused(withKeys(token,"\"share_story_cases\":true")));
      assert(mod::parseConfig(withKeys(token,"\"group_orders\":true,\"share_story_cases\":true")).shareStoryCases);
      assert(refused(withKeys(token,"\"group_orders\":true,\"share_story_cases\":1")));
      // Split story cargo follows the orders and the case ledger by default; "share_story_cases":false opts out; the ledger's kill switch leaves it opt-in.
      assert(mod::parseConfig(withKeys(token,"\"group_orders\":true")).shareStoryCases&&!mod::parseConfig(withKeys(token,"\"group_orders\":true,\"share_story_cases\":false")).shareStoryCases);
      assert(!mod::parseConfig(withKeys(token,"\"group_orders\":true,\"case_ledger\":false")).shareStoryCases&&mod::parseConfig(withKeys(token,"\"group_orders\":true,\"case_ledger\":false,\"share_story_cases\":true")).shareStoryCases);
      assert(refused(withKeys(token,"\"group_orders\":true,\"share_story_cases\":false,\"story_finish\":\"host\"")));
      {auto cases=withKeys(token,"\"group_orders\":true,\"share_story_cases\":true");
       auto defaults=mod::parseConfig(cases);assert(defaults.storyFinish=="each"&&defaults.storyEarlyFinish=="allow");
       // Dialogs for the questions to the group: on with the split story cargo, off by "story_dialogs":false, never alone.
       assert(defaults.storyDialogs&&!mod::parseConfig(withKeys(cases,"\"story_dialogs\":false")).storyDialogs&&mod::parseConfig(withKeys(cases,"\"story_dialogs\":true")).storyDialogs);
       assert(refused(withKeys(cases,"\"story_dialogs\":\"true\""))&&refused(withKeys(token,"\"story_dialogs\":true"))&&!mod::parseConfig(token).storyDialogs);
       for(auto mode:{"each","together","host","one"})assert(mod::parseConfig(withKeys(cases,std::string("\"story_finish\":\"")+mode+"\"")).storyFinish==mode);
       assert(refused(withKeys(cases,"\"story_finish\":\"unknown\"")));
       // login_ticket_guard: on by default (a game alone on its Steam account is never affected), a switch only.
       assert(defaults.loginTicketGuard&&!mod::parseConfig(withKeys(cases,"\"login_ticket_guard\":false")).loginTicketGuard&&mod::parseConfig(withKeys(cases,"\"login_ticket_guard\":true")).loginTicketGuard);
       assert(refused(withKeys(cases,"\"login_ticket_guard\":\"yes\""))&&refused(withKeys(cases,"\"login_ticket_guard\":0")));
       // story_shared (the launcher's word that the group plays one shared story): off unless it is said, a switch only.
       assert(defaults.peopleOnWay&&!mod::parseConfig(withKeys(cases,"\"people_on_way\":false")).peopleOnWay);
       assert(defaults.overlay&&!mod::parseConfig(withKeys(cases,"\"overlay\":false")).overlay);   // the title card, the scoreboard and the editor's screens
       assert(!defaults.storyShared&&mod::parseConfig(withKeys(cases,"\"story_shared\":true")).storyShared&&!mod::parseConfig(withKeys(cases,"\"story_shared\":false")).storyShared);
       assert(refused(withKeys(cases,"\"story_shared\":\"yes\""))&&refused(withKeys(cases,"\"story_shared\":1")));
       // Who leads a story order: nobody is refused (each) unless chosen; the server's rule may override it.
       assert(defaults.storyLead=="each"&&mod::parseConfig(token).storyLead=="each");
       for(auto mode:{"each","one"})assert(mod::parseConfig(withKeys(cases,std::string("\"story_lead\":\"")+mode+"\"")).storyLead==mode);
       for(auto bad:{"\"story_lead\":\"host\"","\"story_lead\":\"\"","\"story_lead\":\"players\"","\"story_lead\":true","\"story_lead\":1"})assert(refused(withKeys(cases,bad)));
       for(auto mode:{"allow","ask","all"})assert(mod::parseConfig(withKeys(cases,std::string("\"story_early_finish\":\"")+mode+"\"")).storyEarlyFinish==mode);
       for(auto key:{"story_finish","story_early_finish"}){
         for(auto value:{"true","1","\"\"","\"bogus\""})assert(refused(withKeys(cases,std::string("\"")+key+"\":"+value)));
         assert(refused(withKeys(token,std::string("\"")+key+"\":\""+(std::string(key)=="story_early_finish"?"allow":"each")+"\"")));
       }
       // story_take_cases, story_last_case and story_delivered_cargo (retired in 0.3.5) are accepted with any text, with or without share_story_cases.
       for(auto key:{"story_take_cases","story_last_case","story_delivered_cargo"}){
         for(auto value:{"\"keep\"","\"share\"","\"always\"","\"remove\"","\"bogus\"","\"\""})assert(!refused(withKeys(cases,std::string("\"")+key+"\":"+value))&&!refused(withKeys(token,std::string("\"")+key+"\":"+value)));
         for(auto value:{"true","1"})assert(refused(withKeys(cases,std::string("\"")+key+"\":"+value)));
       }}
      // Shared cutscenes (cutscenevote.h): the player's rule, the waiting limit, the window and the ready phase; group play with the notice token only.
      {auto d=mod::parseConfig(token);assert(d.cutsceneSkip=="each"&&d.cutsceneFollow&&d.cutsceneState&&d.cutsceneVoteSeconds==60&&d.cutsceneWindowSeconds==120&&!d.cutsceneTogether);
       for(auto rule:{"each","majority","all","host"})assert(mod::parseConfig(withKeys(token,std::string("\"cutscene_skip\":\"")+rule+"\"")).cutsceneSkip==rule);
       for(auto bad:{"\"cutscene_skip\":\"players\"","\"cutscene_skip\":\"\"","\"cutscene_skip\":true","\"cutscene_skip\":1","\"cutscene_skip\":\"Majority\""})assert(refused(withKeys(token,bad)));
       assert(mod::parseConfig(withKeys(token,"\"cutscene_vote_seconds\":10")).cutsceneVoteSeconds==10&&mod::parseConfig(withKeys(token,"\"cutscene_vote_seconds\":120")).cutsceneVoteSeconds==120);
       for(auto bad:{"\"cutscene_vote_seconds\":9","\"cutscene_vote_seconds\":121","\"cutscene_vote_seconds\":0","\"cutscene_vote_seconds\":\"60\"","\"cutscene_vote_seconds\":-1"})assert(refused(withKeys(token,bad)));
       assert(mod::parseConfig(withKeys(token,"\"cutscene_window_seconds\":10")).cutsceneWindowSeconds==10&&mod::parseConfig(withKeys(token,"\"cutscene_window_seconds\":600")).cutsceneWindowSeconds==600);
       for(auto bad:{"\"cutscene_window_seconds\":9","\"cutscene_window_seconds\":601"})assert(refused(withKeys(token,bad)));
       assert(mod::parseConfig(withKeys(token,"\"cutscene_together\":true")).cutsceneTogether&&refused(withKeys(token,"\"cutscene_together\":1")));
       // How the others' cutscenes are watched (cutwatch.h): near within 120 m by default, a cutscene under 15 s moves nobody; cutscene_follow stays the master switch.
       {auto w=mod::parseConfig(token);assert(w.cutsceneWatch=="near"&&w.cutsceneWatchMetres==120&&w.cutsceneShortSeconds==15&&w.cutsceneFollow);
        for(auto mode:{"off","near","anywhere"})assert(mod::parseConfig(withKeys(token,std::string("\"cutscene_watch\":\"")+mode+"\"")).cutsceneWatch==mode);
        for(auto bad:{"\"cutscene_watch\":\"players\"","\"cutscene_watch\":\"\"","\"cutscene_watch\":true","\"cutscene_watch\":1","\"cutscene_watch\":\"Near\"","\"cutscene_watch\":\"auto\""})assert(refused(withKeys(token,bad)));
        assert(mod::parseConfig(withKeys(token,"\"cutscene_watch_metres\":0")).cutsceneWatchMetres==0&&mod::parseConfig(withKeys(token,"\"cutscene_watch_metres\":100000")).cutsceneWatchMetres==100000);
        for(auto bad:{"\"cutscene_watch_metres\":100001","\"cutscene_watch_metres\":-1","\"cutscene_watch_metres\":\"120\"","\"cutscene_watch_metres\":1.5"})assert(refused(withKeys(token,bad)));
        assert(mod::parseConfig(withKeys(token,"\"cutscene_short_seconds\":0")).cutsceneShortSeconds==0&&mod::parseConfig(withKeys(token,"\"cutscene_short_seconds\":600")).cutsceneShortSeconds==600);
        for(auto bad:{"\"cutscene_short_seconds\":601","\"cutscene_short_seconds\":-5","\"cutscene_short_seconds\":true"})assert(refused(withKeys(token,bad)));
        assert(!mod::parseConfig(withKeys(token,"\"cutscene_follow\":false,\"cutscene_watch\":\"anywhere\"")).cutsceneFollow);}   // the master switch stays off whatever the choice
       {auto m=mod::parseConfig(token);assert(m.cutsceneMoveGround&&m.cutsceneMoveUndo);   // the move's safety net: on by default, each a setting
        assert(!mod::parseConfig(withKeys(token,"\"cutscene_move_ground\":false")).cutsceneMoveGround&&!mod::parseConfig(withKeys(token,"\"cutscene_move_undo\":false")).cutsceneMoveUndo);
        assert(refused(withKeys(token,"\"cutscene_move_ground\":1")));}
       {auto d3=mod::parseConfig(token);assert(d3.cutsceneFollow&&d3.storySteps);   // on by default
        assert(!mod::parseConfig(withKeys(token,"\"cutscene_follow\":false")).cutsceneFollow&&!mod::parseConfig(withKeys(token,"\"story_steps\":false")).storySteps);
        assert(refused(withKeys(online,"\"cutscene_follow\":true"))&&refused(withKeys(online,"\"story_steps\":true"))&&refused(withKeys(token,"\"story_steps\":1")));}
       {auto d4=mod::parseConfig(token);assert(d4.storyFacts&&d4.storyFactsApply);   // the mirror and its writes are on by default (proven live 2026-12-16)
        assert(!mod::parseConfig(withKeys(token,"\"story_facts_apply\":false")).storyFactsApply&&mod::parseConfig(withKeys(token,"\"story_facts_apply\":false")).storyFacts);   // the writes alone switch off
        {auto off=mod::parseConfig(withKeys(token,"\"story_facts\":false"));assert(!off.storyFacts&&!off.storyFactsApply);}   // the writes follow the mirror: no refusal
        assert(!mod::parseConfig(withKeys(token,"\"story_facts\":false")).storyFacts&&mod::parseConfig(withKeys(token,"\"story_facts_apply\":true")).storyFactsApply);
        assert(refused(withKeys(online,"\"story_facts\":true"))&&refused(withKeys(token,"\"story_facts\":1"))&&refused(withKeys(token,"\"story_facts\":false,\"story_facts_apply\":true")));}
       {auto g=mod::parseConfig(token);assert(g.orderGate&&!g.orderGateApply&&g.orderHide&&!g.orderHideApply&&g.settingMatch&&g.subtitleRelay&&g.orderGateWideSeconds==30&&g.autoLoad.empty()&&!g.skipLogos);   // player features on, the unproven native writes off
        assert(g.subtitleRelayApply&&!mod::parseConfig(withKeys(token,"\"subtitle_relay_apply\":false")).subtitleRelayApply);   // the group's subtitles shown by default (proven live 2026-12-16), switchable
        {auto off=mod::parseConfig(withKeys(token,"\"subtitle_relay\":false"));assert(!off.subtitleRelay&&!off.subtitleRelayApply);}   // showing follows the relay: no refusal
        assert(mod::parseConfig(withKeys(token,"\"order_gate_apply\":true")).orderGateApply&&mod::parseConfig(withKeys(token,"\"order_gate_wide_s\":0")).orderGateWideSeconds==0&&mod::parseConfig(withKeys(token,"\"order_gate_wide_s\":300")).orderGateWideSeconds==300);
        assert(refused(withKeys(token,"\"order_gate_wide_s\":301"))&&refused(withKeys(token,"\"order_gate\":false,\"order_gate_apply\":true"))&&refused(withKeys(token,"\"order_hide\":false,\"order_hide_apply\":true"))&&refused(withKeys(token,"\"subtitle_relay\":false,\"subtitle_relay_apply\":true")));
        assert(refused(withKeys(online,"\"order_gate\":true"))&&refused(withKeys(online,"\"order_hide\":true"))&&refused(withKeys(online,"\"subtitle_relay\":true"))&&refused(withKeys(online,"\"setting_match\":true")));
        assert(mod::parseConfig(withKeys(token,"\"auto_load\":\"3 12\"")).autoLoad=="3 12"&&refused(withKeys(token,"\"auto_load\":3"))&&mod::parseConfig(withKeys(token,"\"skip_logos\":true")).skipLogos);
        // B9 title flow (title_flow, title_flow_apply, title_flow_newgame_lab, title_flow_session): off outside a shared story,
        // so a solo game and a group of own stories keep their title as it was.
        assert(!g.titleFlow&&!g.titleFlowApply&&!g.titleFlowNewGameLab&&g.titleFlowSession.empty());
        // On by default in a shared story (the launcher's story_shared) with its needs (owner 2026-12-16), the gate with it; switchable.
        {auto shared=mod::parseConfig(withKeys(token,"\"story_shared\":true"));assert(shared.titleFlow&&shared.titleFlowApply&&!shared.titleFlowNewGameLab);
         auto off=mod::parseConfig(withKeys(token,"\"story_shared\":true,\"title_flow\":false"));assert(!off.titleFlow&&!off.titleFlowApply);
         assert(!mod::parseConfig(withKeys(token,"\"story_shared\":true,\"title_flow_apply\":false")).titleFlowApply);
         assert(!mod::parseConfig(withKeys(online,"\"story_shared\":true")).titleFlow);                                  // no notice token: off, not refused
         assert(!mod::parseConfig(withKeys(token,"\"story_shared\":false")).titleFlow);}
        assert(mod::parseConfig(withKeys(token,"\"title_flow\":true")).titleFlow&&mod::parseConfig(withKeys(token,"\"title_flow\":true")).titleFlowApply);   // the gate is on with title_flow (proven live 2026-12-11, 2026-12-16)
        assert(!mod::parseConfig(withKeys(token,"\"title_flow\":true,\"title_flow_apply\":false")).titleFlowApply);   // and switchable
        assert(mod::parseConfig(withKeys(token,"\"title_flow\":true,\"title_flow_apply\":true,\"title_flow_session\":\"camp-a\"")).titleFlowApply&&mod::parseConfig(withKeys(token,"\"title_flow\":true,\"title_flow_session\":\"camp-a\"")).titleFlowSession=="camp-a");
        assert(refused(withKeys(online,"\"title_flow\":true"))&&refused(withKeys(game,"\"title_flow\":true"))&&refused(withKeys(token,"\"title_flow\":1")));
        // title_flow itself is a consumer of the notice token (its group events courier), but only a token the server accepts.
        assert(mod::parseConfig(withKeys(online,"\"strand_token\":\"abcDEF123\",\"title_flow\":true")).titleFlow);
        assert(refused(withKeys(online,"\"strand_token\":\"a-b\",\"title_flow\":true")));
        assert(refused(withKeys(withKeys(game,"\"online_server\":\"http://10.1.2.3:49100/w77\""),"\"strand_token\":\"abcDEF123\",\"title_flow\":true")));
        assert(refused(withKeys(token,"\"title_flow_apply\":true"))&&refused(withKeys(token,"\"title_flow\":false,\"title_flow_apply\":true")));
        assert(refused(withKeys(token,"\"title_flow_newgame_lab\":true"))&&refused(withKeys(token,"\"title_flow\":true,\"title_flow_apply\":false,\"title_flow_newgame_lab\":true"))&&refused(withKeys(token,"\"title_flow\":true,\"title_flow_apply\":true,\"title_flow_newgame_lab\":1")));
#ifdef COOP_RELEASE
        assert(refused(withKeys(token,"\"title_flow\":true,\"title_flow_apply\":true,\"title_flow_newgame_lab\":true")));
#else
        assert(mod::parseConfig(withKeys(token,"\"title_flow\":true,\"title_flow_apply\":true,\"title_flow_newgame_lab\":true")).titleFlowNewGameLab);
#endif
        assert(refused(withKeys(token,"\"title_flow_session\":1"))&&refused(withKeys(token,"\"title_flow_session\":\"bad\\nname\""))&&refused(withKeys(token,"\"title_flow_session\":\""+std::string(65,'a')+"\"")));}
       {auto d2=mod::parseConfig(token);assert(d2.cutsceneState&&d2.storyTimers);   // on by default
        assert(!mod::parseConfig(withKeys(token,"\"cutscene_state\":false")).cutsceneState&&!mod::parseConfig(withKeys(token,"\"story_timers\":false")).storyTimers);
        assert(mod::parseConfig(withKeys(token,"\"cutscene_state\":true")).cutsceneState&&refused(withKeys(online,"\"story_timers\":true"))&&refused(withKeys(game,"\"cutscene_state\":true"))&&refused(withKeys(token,"\"cutscene_state\":1")));
        assert(!refused(withKeys(online,"\"cutscene_state\":false")));}
       for(auto key:{"\"cutscene_skip\":\"all\"","\"cutscene_vote_seconds\":30","\"cutscene_window_seconds\":30","\"cutscene_together\":true","\"cutscene_watch\":\"near\"","\"cutscene_watch_metres\":50","\"cutscene_short_seconds\":20"})assert(refused(withKeys(online,key))&&refused(withKeys(game,key)));}
      assert(refused(withKeys(online,"\"group_orders\":true"))&&refused(withKeys(game,"\"group_orders\":true")));
      assert(mod::parseConfig(withKeys(online,"\"group_roads\":true")).groupRoads&&refused(withKeys(game,"\"group_roads\":true")));
      // Materials and repairs on shared structures (groupsupply.h): group play with the notice token only.
      assert(!mod::parseConfig(token).groupMaterials&&mod::parseConfig(withKeys(token,"\"group_materials\":true")).groupMaterials);
      assert(refused(withKeys(online,"\"group_materials\":true"))&&refused(withKeys(game,"\"group_materials\":true")));
      // Timefall wear kept in step (groupwear.h): the same, a key of its own, off by default.
      assert(!mod::parseConfig(token).groupWear&&mod::parseConfig(withKeys(token,"\"group_wear\":true")).groupWear&&!mod::parseConfig(withKeys(token,"\"group_materials\":true")).groupWear);
      assert(refused(withKeys(online,"\"group_wear\":true"))&&refused(withKeys(game,"\"group_wear\":true"))&&refused(withKeys(token,"\"group_wear\":1")));
      // Footpaths walked together (groupfootpaths.h): group play with the notice token.
      assert(!mod::parseConfig(token).groupFootpaths&&mod::parseConfig(withKeys(token,"\"group_footpaths\":true")).groupFootpaths);
      assert(mod::parseConfig(withKeys(online,"\"group_footpaths\":true,\"strand_token\":\"abcDEF123\"")).groupFootpaths);
      assert(refused(withKeys(online,"\"group_footpaths\":true,\"strand_token\":\"a-b\"")));
      assert(refused(withKeys(online,"\"group_footpaths\":true"))&&refused(withKeys(game,"\"group_footpaths\":true")));
      // A zipline network (ziplines.h): the others' structures built here and the notice token.
      {auto zip=withKeys(token,"\"build_received\":true");
       assert(!mod::parseConfig(zip).groupZiplines&&mod::parseConfig(withKeys(zip,"\"group_ziplines\":true")).groupZiplines);
       assert(refused(withKeys(token,"\"group_ziplines\":true"))&&refused(withKeys(withKeys(online,"\"build_received\":true"),"\"group_ziplines\":true")));   // no build_received; no token
       assert(refused(withKeys(zip,"\"group_ziplines\":1")));}
      // Other players' vehicles (othervehicles.h): group play with others drawn.
      assert(!mod::parseConfig(withKeys(game,"\"others\":8")).othersVehicles&&mod::parseConfig(withKeys(game,"\"others\":8,\"others_vehicles\":true")).othersVehicles);
      assert(refused(withKeys(game,"\"others_vehicles\":true")));   // no others drawn
      // A seated rider and solid vehicles (passenger.h, othervehicles.h): opt-in, only where vehicles are drawn.
      {auto drawn=withKeys(game,"\"others\":8,\"others_vehicles\":true");
       assert(!mod::parseConfig(drawn).riderPose&&!mod::parseConfig(drawn).vehiclePush);
       auto both=mod::parseConfig(withKeys(drawn,"\"rider_pose\":true,\"vehicle_push\":true"));assert(both.riderPose&&both.vehiclePush);
       assert(mod::parseConfig(drawn).vehicleDrive&&!mod::parseConfig(drawn).vehicleDriveApply);   // on, and inert until apply
       { bool refused=false;try{mod::parseConfig(withKeys(drawn,"\"vehicle_drive_apply\":true"));}catch(const std::exception&){refused=true;} assert(refused); }   // needs others_vehicles and parked_vehicles
       assert(refused(withKeys(game,"\"others\":8,\"rider_pose\":true"))&&refused(withKeys(drawn,"\"rider_pose\":true,\"passenger_key\":0")));
       assert(refused(withKeys(game,"\"others\":8,\"vehicle_push\":true"))&&refused(withKeys(drawn,"\"vehicle_push\":1")));}
      assert(mod::parseConfig(withKeys(game,"\"others\":8,\"others_carts\":true")).othersCarts&&refused(withKeys(game,"\"others_carts\":true")));
      // Solid other bodies, the passenger's camera and the save guard (collide.h, ridecam.h, saveguard.h).
      assert(!mod::parseConfig(withKeys(game,"\"others\":8")).othersCollision&&mod::parseConfig(withKeys(game,"\"others\":8,\"others_collision\":true")).othersCollision);
      assert(refused(withKeys(game,"\"others_collision\":true"))&&refused(withKeys(game,"\"others\":8,\"others_collision\":1")));   // no others drawn; not a boolean
      {auto drawn=withKeys(game,"\"others\":8,\"others_vehicles\":true");
       assert(!mod::parseConfig(drawn).rideCamera&&!mod::parseConfig(drawn).saveGuard);
       auto both=mod::parseConfig(withKeys(drawn,"\"ride_camera\":true,\"save_guard\":true"));assert(both.rideCamera&&both.saveGuard);
       assert(refused(withKeys(game,"\"others\":8,\"ride_camera\":true"))&&refused(withKeys(drawn,"\"ride_camera\":true,\"passenger_key\":0")));
       assert(refused(withKeys(game,"\"others\":8,\"save_guard\":true"))&&refused(withKeys(drawn,"\"save_guard\":true,\"passenger_key\":0")));}
      // Spectating another player (spectate.h): opt-in, group play with others on a relay, game_thread and puppet_probe.
      {auto rel=withKeys(game,"\"others\":8,\"relay\":\"10.1.2.3:49100\",\"relay_key\":\"w77\",\"player_id\":7,\"relay_mode\":\"broadcast\"");
       assert(!mod::parseConfig(rel).spectate&&mod::parseConfig(withKeys(rel,"\"spectate\":true")).spectate);
       assert(!mod::parseConfig(withKeys(rel,"\"spectate\":false")).spectate);
       assert(refused(withKeys(rel,"\"spectate\":1"))&&refused(withKeys(rel,"\"spectate\":\"true\"")));
       assert(refused(withKeys(game,"\"others\":8,\"spectate\":true")));                  // no relay
       assert(refused(withKeys(game,"\"spectate\":true")));                               // no others or relay
       auto noProbe=rel;auto at=noProbe.find("\"puppet_probe\":true");assert(at!=std::string::npos);
       noProbe.replace(at,19,"\"puppet_probe\":false");assert(refused(withKeys(noProbe,"\"spectate\":true")));
       }
      // Death animation for other players (death_pose.h): opt-in, group play with others drawn.
      assert(!mod::parseConfig(withKeys(game,"\"others\":8")).othersDeathPose&&mod::parseConfig(withKeys(game,"\"others\":8,\"others_death_pose\":true")).othersDeathPose);
      assert(refused(withKeys(game,"\"others_death_pose\":true"))&&refused(withKeys(game,"\"others\":8,\"others_death_pose\":1")));
      {const auto d=mod::parseConfig(withKeys(game,"\"others\":8"));   // sound and voice from other bodies: sending and receiving on, the native writes off
       assert(d.othersSound&&d.othersVoice&&!d.othersSoundApply&&!d.othersVoiceApply);
       const auto a=mod::parseConfig(withKeys(game,"\"others_sound_apply\":true,\"others_voice\":false"));
       assert(a.othersSoundApply&&!a.othersVoice&&a.othersSound&&!a.othersVoiceApply);
       assert(refused(withKeys(game,"\"others_sound\":1")));}
      assert(refused(withKeys(online,"\"build_received\":1"))&&refused(withKeys(online,"\"build_received\":\"true\"")));
      // Builder names and likes on received structures (structure_social.h): off by default, only with build_received.
      assert(!mod::parseConfig(withKeys(online,"\"build_received\":true")).buildSocial&&mod::parseConfig(withKeys(online,"\"build_received\":true,\"build_social\":true")).buildSocial);
      assert(refused(withKeys(online,"\"build_social\":true"))&&refused(withKeys(game,"\"build_social\":true")));   // nothing built at once
      assert(refused(withKeys(online,"\"build_received\":true,\"build_social\":1")));}
     // Offering the existing strand (offer_strand.h): off by default; with online_server and the notice token only.
     {auto online=withKeys(game,"\"online_server\":\"http://10.1.2.3:49100/w77/auth/ds\"");
      auto offer=mod::parseConfig(withKeys(online,"\"offer_strand\":true,\"strand_token\":\"abcDEF123\""));
      assert(offer.offerStrand&&offer.strandToken=="abcDEF123"&&!offer.strandNotices&&!mod::parseConfig(online).offerStrand);
      auto both=mod::parseConfig(withKeys(online,"\"offer_strand\":true,\"strand_notices\":true,\"strand_token\":\"abc\""));assert(both.offerStrand&&both.strandNotices);
      assert(!mod::parseConfig(withKeys(online,"\"offer_strand\":false")).offerStrand);
      for(auto bad:{"\"offer_strand\":true","\"offer_strand\":true,\"strand_token\":\"\"","\"offer_strand\":true,\"strand_token\":\"a-b\"",
                    "\"offer_strand\":true,\"strand_token\":\"abcdefghijklmnopqrstuvwxyz0123456\"","\"offer_strand\":1,\"strand_token\":\"abc\"","\"offer_strand\":false,\"strand_token\":\"abc\""})
          assert(refused(withKeys(online,bad)));
      assert(refused(withKeys(game,"\"offer_strand\":true,\"strand_token\":\"abc\"")));                                   // no online server
      assert(refused(withKeys(withKeys(game,"\"online_server\":\"http://10.1.2.3:49100/w77/gate\""),"\"offer_strand\":true,\"strand_token\":\"abc\"")));}
     assert(mod::onlineAddress("http://10.1.2.3:80/a",0x0a010203)&&!mod::onlineAddress("http://10.1.2.4:80/a",0x0a010203)&&!mod::onlineAddress("http://10.1.2.3:80/a")&&mod::onlineAddress("http://127.0.0.1:80/a"));
     // A server on a third PC: listed; only its address (or loopback) may be the relay.
     auto both=withKeys(probe,"\"others\":4,\"server\":\"10.1.2.3\"");
     assert(mod::parseConfig(withKeys(both,"\"relay\":\"10.1.2.3:8090\",\"relay_key\":\"k\",\"player_id\":7")).relayAddress==0x0a010203u);
     assert(refused(withKeys(both,"\"relay\":\"10.9.9.9:8090\",\"relay_key\":\"k\",\"player_id\":7")));}
    assert(mod::parseConfig(withKeys(threaded,"\"virtual_pad\":true,\"required\":true")).virtualPad);
    assert(mod::parseConfig(withKeys(good,"\"virtual_pad\":true,\"required\":true,\"self_tick\":true")).virtualPad);
    assert(refused(withKeys(threaded,"\"virtual_pad\":true")));
    assert(refused(withKeys(good,"\"virtual_pad\":true,\"required\":true")));
    assert(refused(withKeys(discovery,"\"virtual_pad\":true,\"required\":true")));
    assert(refused(withKeys(threaded,"\"virtual_pad\":1,\"required\":true")));
    assert(refused(gameBase));                                                   // game without self_tick or pin
    assert(refused(withKeys(gameBase,pin)));                                     // game without self_tick
    assert(refused(withKeys(gameBase,"\"self_tick\":false,"+pin)));
    assert(refused(withKeys(gameBase,"\"self_tick\":true")));                    // no executable pin
    assert(refused(withKeys(gameBase,"\"self_tick\":true,\"discovery_sha256\":\"00\"")));
    assert(mod::parseConfig(withKeys(good,"\"self_tick\":true")).selfTick);       // synthetic may self-tick (probe tests)
    for(auto bad:{"\"self_tick\":\"true\"","\"self_tick\":1","\"self_tick\":yes","\"self_tick\":true,\"self_tick\":true","\"self_tick\":TRUE"}) assert(refused(withKeys(game.substr(0,game.find(",\"self_tick\""))+"}",bad+std::string(",")+pin)));
    for(auto value:{"1","8","32"}) assert(mod::parseConfig(withKeys(game,std::string("\"presence_log_max_mib\":")+value)).presenceLogMaxMiB==unsigned(std::stoi(value)));
    for(auto bad:{"0","33","100","01","-1","8.5","\"8\"","true","1000000000000000"}) assert(refused(withKeys(game,std::string("\"presence_log_max_mib\":")+bad)));
    assert(refused(withKeys(game,"\"presence_log_max_mib\":8,\"presence_log_max_mib\":8")));
    assert(refused(withKeys(good,"\"presence_log_max_mib\":8")));                // presence log is a game-provider feature
    assert(refused(withKeys(game,"\"discovery\":true")));                        // discovery is exclusive with self_tick
    assert(refused(withKeys(discovery,"\"self_tick\":true")));
    assert(refused(withKeys(discovery,"\"presence_log_max_mib\":8")));
    assert(!mod::parseConfig(discovery).selfTick);
    assert(refused(withKeys(game,"\"nickname2\":1")));                           // unknown key
    assert(refused(withKeys(good,"\"pad\":\""+std::string(8200,'a')+"\"")));      // 8192-byte cap
    {   auto big=withKeys(game,"\"pad\":\"");big.pop_back();big+=std::string(mod::ConfigMax-big.size()-2,'a')+"\"}";   // exactly at the cap still parses structurally
        assert(big.size()==mod::ConfigMax);assert(refused(big));                 // ...but "pad" is an unknown key
    }
    // Route challenges (docs/ROUTES.md): "route" in the string's own form (the mod decodes it whole when it starts) with
    // the game provider; the recording key off unless given (the launcher has no page for routes any more), never F2 or another co-op key.
    {   auto c=mod::parseConfig(withKeys(game,"\"route\":\"DSR1-ABCDE-12345\""));assert(c.route=="DSR1-ABCDE-12345"&&c.routeRecordKey==0);
        assert(mod::parseConfig(game).route.empty());
        for(auto bad:{"\"dsr1-abcde\"","\"DSG-ABCDE-12345\"","\"DSR1-ABCDU-12345\"","\"DSR1-ABCDE 12345\"","\"DSR1-\"","\"DSR1-ABCD\"","1","true"})
            assert(refused(withKeys(game,std::string("\"route\":")+bad)));
        std::string longest="DSR1-";while(longest.size()<mod::RouteMax)longest+=longest.size()%6==4?'-':'Z';
        auto full=withKeys(game,"\"route\":\""+longest+"\"");
        assert(full.size()<mod::ConfigMax&&mod::parseConfig(full).route==longest);
        assert(refused(withKeys(game,"\"route\":\""+longest+"Z\"")));
        assert(refused(withKeys(good,"\"route\":\"DSR1-ABCDE-12345\"")));       // synthetic positions are no run
        assert(mod::parseConfig(withKeys(game,"\"route_record_key\":0")).routeRecordKey==0);
        assert(mod::parseConfig(withKeys(game,"\"route_record_key\":85")).routeRecordKey==85);
        for(auto bad:{"113","255","74","\"75\""})assert(refused(withKeys(game,std::string("\"route_record_key\":")+bad)));
        // Keys of removed features (0.3.5) still load, and do nothing.
        for(auto key:{"\"story_key\":75","\"story_resync\":\"key\"","\"story_resync\":\"bogus\""})assert(!refused(withKeys(game,key)));
    }
    {   // Jobs (jobrunner.h): off by default, on in test mode (and off again if asked); the game thread; job and job_mode
        // only with it; job_actions one of the four tiers (boss by default in test mode, enemies otherwise).
        auto probe=withKeys(threaded,"\"puppet_probe\":true,\"required\":true");
        assert(!mod::parseConfig(probe).jobs&&mod::parseConfig(withKeys(probe,"\"jobs\":true")).jobs);
        auto t=mod::parseConfig(withKeys(probe,"\"test_mode\":{}"));assert(t.jobs&&t.jobActions=="boss"&&!t.jobSaves&&!t.jobArenaFallback);
        assert(!mod::parseConfig(withKeys(probe,"\"test_mode\":{},\"jobs\":false")).jobs);
        assert(mod::parseConfig(withKeys(probe,"\"jobs\":true")).jobActions=="enemies");
        assert(refused(withKeys(probe,"\"job\":\"run1\""))&&mod::parseConfig(withKeys(probe,"\"jobs\":true,\"job\":\"run1\",\"job_mode\":\"race\"")).job=="run1");
        assert(refused(withKeys(probe,"\"jobs\":true,\"job\":\"../x\""))&&refused(withKeys(probe,"\"jobs\":true,\"job_mode\":\"pvp\""))&&refused(withKeys(probe,"\"jobs\":true,\"job_actions\":\"all\"")));
        assert(refused(withKeys(game,"\"jobs\":true")));   // no game thread
        assert(refused(withKeys(probe,"\"jobs\":true,\"job_token\":\"abc\"")));   // no online_server
        {auto s=withKeys(probe,"\"jobs\":true,\"online_server\":\"http://127.0.0.1:8090/group/auth/ds\",\"job_token\":\"abc123\"");assert(mod::parseConfig(s).jobToken=="abc123");}
        assert(refused(withKeys(probe,"\"jobs\":true,\"online_server\":\"http://127.0.0.1:8090/group/auth/ds\",\"job_token\":\"a b\"")));
        // Strandbox (jobeditor.h): off by default, on in test mode (off again if asked); it needs jobs; its key needs it.
        // Its own key: F6 by default whenever Strandbox is on (no debug menu needed), 0 turns it off.
        assert(!mod::parseConfig(probe).strandbox&&!mod::parseConfig(withKeys(probe,"\"jobs\":true")).strandbox&&!mod::parseConfig(withKeys(probe,"\"jobs\":true")).strandboxKey);
        {auto k=mod::parseConfig(withKeys(probe,"\"jobs\":true,\"strandbox\":true"));assert(k.strandbox&&k.strandboxKey==mod::StrandboxKey&&!k.debugMenu);}
        assert(!mod::parseConfig(withKeys(probe,"\"jobs\":true,\"strandbox\":true,\"strandbox_key\":0")).strandboxKey);
        assert(t.strandbox&&t.strandboxKey==mod::StrandboxKey&&!mod::parseConfig(withKeys(probe,"\"test_mode\":{},\"strandbox\":false")).strandbox&&!mod::parseConfig(withKeys(probe,"\"test_mode\":{},\"jobs\":false")).strandbox);
        // Hostile mode: off by default, also with jobs and in test mode; it needs jobs, its key needs it.
        assert(!mod::parseConfig(withKeys(probe,"\"jobs\":true")).hostile&&!t.hostile&&mod::parseConfig(withKeys(probe,"\"jobs\":true,\"hostile\":true")).hostile);
        assert(mod::parseConfig(withKeys(probe,"\"jobs\":true,\"hostile\":true,\"hostile_key\":71")).hostileKey==71);
        assert(refused(withKeys(probe,"\"hostile\":true"))&&refused(withKeys(probe,"\"jobs\":true,\"hostile_key\":71"))&&refused(withKeys(probe,"\"jobs\":true,\"job_mode\":\"hostile\"")));
        // hostile_damage: the level of hurt this player opted in to; stamina by default, it needs hostile, anything else is refused.
        assert(mod::parseConfig(withKeys(probe,"\"jobs\":true,\"hostile\":true")).hostileDamage=="stamina"&&!mod::parseConfig(probe).hostile);
        assert(mod::parseConfig(withKeys(probe,"\"jobs\":true,\"hostile\":true,\"hostile_damage\":\"full\"")).hostileDamage=="full");
        assert(mod::parseConfig(withKeys(probe,"\"jobs\":true,\"hostile\":true")).hostileAimDegrees==45);   // hostile_aim_degrees: 45 by default, 1..90
        assert(mod::parseConfig(withKeys(probe,"\"hostile_aim_degrees\":20")).hostileAimDegrees==20);
        assert(refused(withKeys(probe,"\"hostile_aim_degrees\":0"))&&refused(withKeys(probe,"\"hostile_aim_degrees\":91"))&&refused(withKeys(probe,"\"hostile_aim_degrees\":\"x\"")));
        assert(refused(withKeys(probe,"\"jobs\":true,\"hostile\":true,\"hostile_damage\":\"lethal\""))&&refused(withKeys(probe,"\"jobs\":true,\"hostile_damage\":\"full\"")));
        assert(mod::parseConfig(withKeys(probe,"\"jobs\":true,\"strandbox\":true,\"strandbox_key\":117")).strandboxKey==117);
        assert(refused(withKeys(probe,"\"strandbox\":true"))&&refused(withKeys(probe,"\"jobs\":true,\"strandbox_key\":117"))&&refused(withKeys(probe,"\"jobs\":true,\"strandbox\":true,\"strandbox_key\":300")));
        // The job board's own key (jobboard.h): 0 by default (F7 only); it needs jobs.
        assert(!mod::parseConfig(withKeys(probe,"\"jobs\":true")).jobBoardKey&&mod::parseConfig(withKeys(probe,"\"jobs\":true,\"job_board_key\":76")).jobBoardKey==76);
        assert(refused(withKeys(probe,"\"job_board_key\":76"))&&refused(withKeys(probe,"\"jobs\":true,\"job_board_key\":300")));
    }
    {   // Test mode (testmode.h): off without the object; the object (even empty) turns every switch on, U drops crates.
        auto probe=withKeys(threaded,"\"puppet_probe\":true,\"required\":true");
        auto off=mod::parseConfig(probe).testMode;assert(!off.on&&!off.materialsKey&&!off.stamina&&!off.blood&&!off.battery);
        auto on=mod::parseConfig(withKeys(probe,"\"test_mode\":{}")).testMode;
        assert(on.on&&on.materialsKey==0x55&&on.stamina&&on.blood&&on.battery);
        auto some=mod::parseConfig(withKeys(probe,"\"test_mode\":{\"materials\":72,\"stamina\":false,\"battery\":false}")).testMode;
        assert(some.on&&some.materialsKey==72&&!some.stamina&&some.blood&&!some.battery);
        auto none=mod::parseConfig(withKeys(probe,"\"test_mode\":{ \"materials\" : 0 }")).testMode;assert(none.on&&!none.materialsKey);
        // The mod's own keys, mouse buttons and modifiers are refused, and the passenger key.
        for(auto key:{"88","89","114","80","113","112","9","66","76","78","1","2","16","17","18","27","13","74"})
            assert(refused(withKeys(probe,std::string("\"test_mode\":{\"materials\":")+key+"}")));
        assert(refused(withKeys(probe,"\"passenger_key\":72,\"test_mode\":{\"materials\":72}")));
        assert(mod::parseConfig(withKeys(probe,"\"passenger_key\":72,\"test_mode\":{\"materials\":74}")).testMode.materialsKey==74);   // J once the passenger key moved
        for(int vk=0;vk<=0xfe;++vk)assert(mod::testKeyRefused(unsigned(vk))==(vk==1||vk==2||vk==4||vk==5||vk==6||vk==9||vk==13||vk==27||(vk>=16&&vk<=18)||(vk>=0xa0&&vk<=0xa5)||vk==0x70||vk==0x71||vk==0x72||vk==0x76||vk==0x50||vk==0x58||vk==0x59||vk==0x42||vk==0x4c||vk==0x4e));
        // Malformed: not an object, unknown or repeated switches, strings, nesting, out-of-range keys, other objects.
        for(auto bad:{"\"test_mode\":true","\"test_mode\":\"on\"","\"test_mode\":{\"sprint\":true}","\"test_mode\":{\"stamina\":1}",
                      "\"test_mode\":{\"stamina\":true,\"stamina\":true}","\"test_mode\":{\"materials\":\"U\"}","\"test_mode\":{\"blood\":{}}",
                      "\"test_mode\":{\"materials\":255}","\"test_mode\":{\"materials\":085}","\"test_mode\":{\"materials\":-1}","\"test_mode\":{},\"test_mode\":{}",
                      "\"notices\":{}","\"test_mode\":{\"stamina\":true"})
            assert(refused(withKeys(probe,bad)));
        // Only where the game thread runs; the crates only with the game's cargo calls (puppet_probe).
        assert(refused(withKeys(good,"\"test_mode\":{\"materials\":0}"))&&refused(withKeys(game,"\"test_mode\":{\"materials\":0}")));
        assert(refused(withKeys(threaded,"\"test_mode\":{}"))&&mod::parseConfig(withKeys(threaded,"\"test_mode\":{\"materials\":0}")).testMode.stamina);
    }
    // TEST-ONLY fast-timers config key (docs/FAST-TIMERS.md): default false, boolean only, refused in COOP_RELEASE.
    {
        assert(!mod::parseConfig(good).testFastTimers);
        assert(!mod::parseConfig(good).entityListener&&mod::parseConfig(withKeys(good,"\"entity_listener\":true")).entityListener&&refused(withKeys(good,"\"entity_listener\":1")));
        assert(!mod::parseConfig(withKeys(good,"\"test_fast_timers\":false")).testFastTimers);
        assert(refused(withKeys(good,"\"test_fast_timers\":\"true\""))&&refused(withKeys(good,"\"test_fast_timers\":1")));
#ifdef COOP_RELEASE
        assert(refused(withKeys(good,"\"test_fast_timers\":true")));
#else
        assert(mod::parseConfig(withKeys(good,"\"test_fast_timers\":true")).testFastTimers);
#endif
    }
    // Synthetic provider behaviour is unchanged, including its explicit stub-free trajectory.
    auto a=mod::trajectory(1000,0),b=mod::trajectory(1001,0);assert(ds::sanitise(a));assert(std::abs((b.position[0]-a.position[0])*1000-a.velocity[0])<.02);
    std::cout<<"signature/config/provider tests passed\n";
}
