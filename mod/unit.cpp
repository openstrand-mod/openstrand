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
    std::string good=R"({"role":"host","peer":"127.0.0.1","slot":0,"peer_slot":1,"nickname":"test","provider":"synthetic","session":123})";
    {std::string group=R"({"server":"127.0.0.1","others":8,"discovery_sha256":"9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b","slot":0,"nickname":"test","provider":"game","session":123,"required":true,"game_thread":true,"puppet_probe":true,"server_info":true,"relay":"127.0.0.1:8090","relay_key":"key","relay_mode":"broadcast","player_id":7,"online_server":"http://127.0.0.1:8089/auth/ds","strand_token":"abc","travel":true})";
     auto travel=mod::parseConfig(group);assert(travel.travel&&travel.group);
     for(auto field:{std::string("server_info"),std::string("game_thread"),std::string("puppet_probe")}){auto bad=group;auto at=bad.find("\""+field+"\":true");bad.replace(at,field.size()+7,"\""+field+"\":false");bool refused=false;try{mod::parseConfig(bad);}catch(...){refused=true;}assert(refused);}
     for(auto pair:std::vector<std::pair<std::string,std::string>>{{"\"relay_mode\":\"broadcast\"","\"relay_mode\":\"pairs\""},{"\"strand_token\":\"abc\",",""}}){auto bad=group;auto at=bad.find(pair.first);bad.replace(at,pair.first.size(),pair.second);bool refused=false;try{mod::parseConfig(bad);}catch(...){refused=true;}assert(refused);}}
    auto c=mod::parseConfig(good);assert(!c.travel);assert(c.slot==0&&c.peerSlot==1&&c.logging&&c.peerAddress==0x7f000001&&!c.bindAddress);
    // Bodies: guarded and not joined to this porter's update group by default; joined again without the guard.
    assert(c.bodyRepGuard&&!c.bodyUpdateLink);
    {auto b=good;b.pop_back();b+=",\"body_rep_guard\":false}";auto u=mod::parseConfig(b);assert(!u.bodyRepGuard&&u.bodyUpdateLink);}
    {auto b=good;b.pop_back();b+=",\"body_update_link\":true}";auto u=mod::parseConfig(b);assert(u.bodyRepGuard&&u.bodyUpdateLink);}
    // Peers: loopback or any unicast IPv4 (LAN, VPN, public); never names, 0/8, multicast, reserved or broadcast.
    for(auto a:{"127.0.0.1","192.168.1.20","10.0.0.5","100.101.102.103","8.8.4.4","223.255.255.254"})assert(mod::peerAddress(a));
    assert(*mod::peerAddress("192.168.1.20")==0xc0a80114u);
    for(auto a:{"","localhost","0.0.0.0","0.1.2.3","255.255.255.255","224.0.0.1","239.1.1.1","240.0.0.1","1.2.3","1.2.3.4.5","1.2.3.256","01.2.3.4","1..2.3"," 1.2.3.4","1.2.3.4 ","a.b.c.d"})assert(!mod::peerAddress(a));
    auto lan=good;lan.replace(lan.find("127.0.0.1"),9,"100.64.0.7");
    assert(mod::parseConfig(lan).peerAddress==0x64400007u);
    {auto b=lan;b.pop_back();b+=",\"bind\":\"100.64.0.2\"}";assert(mod::parseConfig(b).bindAddress==0x64400002u);}
    {auto b=good;b.pop_back();b+=",\"bind\":\"192.168.1.2\"}";bool threw=false;try{mod::parseConfig(b);}catch(const std::exception&){threw=true;}assert(threw);}   // loopback peer, LAN bind
    {auto b=lan;b.replace(b.find("100.64.0.7"),10,"224.0.0.9");bool threw=false;try{mod::parseConfig(b);}catch(const std::exception&){threw=true;}assert(threw);}
    for(auto s:{"{}", "[]", "{\"slot\":01}", "{\"slot\":0,\"slot\":1}", "{\"role\":true}", "{\"x\":0}"}) {bool threw=false;try{mod::parseConfig(s);}catch(const std::exception&){threw=true;}assert(threw);}
    for(auto replacement: {std::pair<std::string,std::string>{"\"peer_slot\":1","\"peer_slot\":16"},{"\"peer_slot\":1","\"peer_slot\":0"},{"\"session\":123","\"session\":0"},{"\"synthetic\"","\"unknown\""}}) {auto s=good;s.replace(s.find(replacement.first),replacement.first.size(),replacement.second);bool threw=false;try{mod::parseConfig(s);}catch(const std::exception&){threw=true;}assert(threw);}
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
    {auto u=mod::parseConfig(withKeys(good,"\"body_detail_metres\":0,\"body_hide_metres\":120"));assert(u.bodyDetailMetres==0&&u.bodyHideMetres==120);}
    {auto u=mod::parseConfig(withKeys(good,"\"body_detail_metres\":10000,\"body_hide_metres\":10000"));assert(u.bodyDetailMetres==10000&&u.bodyHideMetres==10000);}
    for(auto bad:{"\"body_detail_metres\":10001","\"body_hide_metres\":10001","\"body_detail_metres\":-1","\"body_hide_metres\":2.5","\"body_detail_metres\":\"30\"","\"body_hide_metres\":true"})assert(refused(withKeys(good,bad)));
    auto gameBase=good;gameBase.replace(gameBase.find("synthetic"),9,"game");
    auto game=withKeys(gameBase,"\"self_tick\":true,"+pin);
    auto parsed=mod::parseConfig(game);assert(parsed.selfTick&&!parsed.discovery&&parsed.presenceLogMaxMiB==8&&parsed.provider=="game");
    assert(!mod::parseConfig(good).playerColours);
    assert(refused(withKeys(good,"\"player_colours\":true")));
    assert(refused(withKeys(good,"\"player_colours\":1")));
    assert(!mod::parseConfig(good).joinAtHost&&mod::parseConfig(good).progressMismatch=="warn");
    assert(mod::parseConfig(withKeys(good,"\"progress_mismatch\":\"refuse\"")).progressMismatch=="refuse");
    assert(refused(withKeys(good,"\"progress_mismatch\":\"ignore\"")));
    assert(refused(withKeys(good,"\"progress_mismatch\":true")));
    assert(refused(withKeys(good,"\"join_at_host\":true")));
    auto noRole=good;noRole.erase(noRole.find("\"role\":\"host\","),14);assert(mod::parseConfig(noRole).role=="none");
    auto guest=good;guest.replace(guest.find("host"),4,"guest");assert(mod::parseConfig(guest).role=="guest");
    auto threaded=withKeys(gameBase,"\"game_thread\":true,"+pin);
    assert(mod::parseConfig(withKeys(threaded,"\"join_at_host\":true")).joinAtHost);
    // join_move: log by default; native only with join_at_host; nothing else accepted.
    assert(mod::parseConfig(withKeys(threaded,"\"join_at_host\":true")).joinMove=="log");
    assert(mod::parseConfig(withKeys(threaded,"\"join_at_host\":true,\"join_move\":\"native\"")).joinMove=="native");
    assert(mod::parseConfig(withKeys(threaded,"\"join_move\":\"log\"")).joinMove=="log");
    assert(refused(withKeys(threaded,"\"join_move\":\"native\"")));
    assert(refused(withKeys(threaded,"\"join_at_host\":true,\"join_move\":\"teleport\"")));
    assert(refused(withKeys(threaded,"\"join_at_host\":true,\"join_move\":true")));
    assert(mod::parseConfig(threaded).gameThread&&!mod::parseConfig(threaded).selfTick);
    assert(refused(withKeys(threaded,"\"self_tick\":true")));
    assert(refused(withKeys(threaded,"\"discovery\":true")));
    assert(refused(withKeys(good,"\"game_thread\":true")));
    assert(refused(withKeys(threaded,"\"puppet_probe\":true")));
    assert(mod::parseConfig(withKeys(threaded,"\"puppet_probe\":true,\"required\":true")).puppetProbe);
    assert(refused(withKeys(game,"\"puppet_probe\":true,\"required\":true")));
    assert(!mod::parseConfig(good).selfTick);
    // Notices in the game's info log: off by default; only where the game thread runs.
    assert(!mod::parseConfig(threaded).notices&&mod::parseConfig(withKeys(threaded,"\"notices\":true")).notices);
    assert(refused(withKeys(good,"\"notices\":true"))&&refused(withKeys(game,"\"notices\":true")));
    // One shared load per order: off by default, and only with shared orders.
    assert(!mod::parseConfig(threaded).shareOrderLoad&&mod::parseConfig(withKeys(threaded,"\"share_orders\":true,\"share_order_load\":true")).shareOrderLoad);
    assert(refused(withKeys(threaded,"\"share_order_load\":true")));
    assert(!mod::parseConfig(threaded).shareRewards&&mod::parseConfig(withKeys(threaded,"\"share_orders\":true,\"share_rewards\":true")).shareRewards);
    assert(refused(withKeys(threaded,"\"share_rewards\":true")));
    // MULE positions: off by default; only with shared enemies and an explicit role (one game has to be the one that says).
    assert(!mod::parseConfig(threaded).shareEnemyPositions&&!mod::parseConfig(threaded).enemyPositionPull);
    assert(mod::parseConfig(withKeys(threaded,"\"share_enemies\":true,\"share_enemy_positions\":true")).shareEnemyPositions);
    assert(mod::parseConfig(withKeys(threaded,"\"share_enemies\":true,\"share_enemy_positions\":true,\"enemy_position_pull\":true")).enemyPositionPull);
    assert(refused(withKeys(threaded,"\"share_enemy_positions\":true")));
    {auto none=threaded;none.erase(none.find("\"role\":\"host\","),14);assert(mod::parseConfig(withKeys(none,"\"share_enemies\":true")).shareEnemies);
        assert(refused(withKeys(none,"\"share_enemies\":true,\"share_enemy_positions\":true")));}
    assert(refused(withKeys(threaded,"\"share_enemies\":true,\"enemy_position_pull\":true")));
    assert(!mod::parseConfig(threaded).enemyPositionGoal);
    assert(mod::parseConfig(withKeys(threaded,"\"share_enemies\":true,\"share_enemy_positions\":true,\"enemy_position_goal\":true")).enemyPositionGoal);
    assert(refused(withKeys(threaded,"\"share_enemies\":true,\"enemy_position_goal\":true")));
    // The delivery-delay impairment works with the real game too (two copies on one PC standing in for an internet
    // link); injected faults stay synthetic-only.
    assert(!mod::parseConfig(threaded).impairment&&mod::parseConfig(withKeys(threaded,"\"impairment\":true")).impairment);
    // The stand-in link takes a known profile only; none by default.
    assert(mod::parseConfig(threaded).link=="none"&&mod::parseConfig(withKeys(threaded,"\"link\":\"internet\"")).link=="internet"&&mod::parseConfig(withKeys(threaded,"\"link\":\"poor\"")).link=="poor");
    assert(refused(withKeys(threaded,"\"link\":\"lan\"")));
    assert(refused(withKeys(threaded,"\"fault\":\"version\"")));assert(mod::parseConfig(withKeys(good,"\"fault\":\"version\"")).fault=="version");
    // Virtual pad: only on a ticking, required mod; off by default; never with discovery.
    assert(!mod::parseConfig(good).virtualPad);
    assert(!mod::parseConfig(good).carryVisual&&!mod::parseConfig(threaded).carryVisual);   // ds3: off by default
    assert(mod::parseConfig(withKeys(threaded,"\"carry_visual\":true")).carryVisual);
    assert(refused(withKeys(good,"\"carry_visual\":true")));                                // needs the game provider
    // Partner presence from the start: off by default; peer/own need puppet_probe and an explicit role.
    auto probe=withKeys(threaded,"\"puppet_probe\":true,\"required\":true");
    assert(!mod::parseConfig(probe).labGodmode);
#ifndef COOP_RELEASE
    assert(mod::parseConfig(withKeys(probe,"\"lab_godmode\":true")).labGodmode);   // lab only
#endif
    assert(refused(withKeys(threaded,"\"lab_godmode\":true"))&&refused(withKeys(probe,"\"lab_godmode\":1")));
#ifdef COOP_RELEASE
    assert(refused(withKeys(probe,"\"lab_godmode\":true")));   // the launcher sets puppet_probe in every config
#endif
    // The partner link's UDP ports: slot-derived unless named; both or neither, 1024..65535, with a partner.
    {auto base=std::string(good);auto named=mod::parseConfig(withKeys(base,"\"udp_port\":50000,\"peer_udp_port\":50001"));
     assert(named.udpPort==50000&&named.peerUdpPort==50001&&mod::parseConfig(base).udpPort==0);
     assert(mod::parseConfig(withKeys(base,"\"udp_port\":1024,\"peer_udp_port\":65535")).peerUdpPort==65535);
     assert(refused(withKeys(base,"\"udp_port\":50000"))&&refused(withKeys(base,"\"peer_udp_port\":50001")));
     assert(refused(withKeys(base,"\"udp_port\":1023,\"peer_udp_port\":50001"))&&refused(withKeys(base,"\"udp_port\":50000,\"peer_udp_port\":65536"))&&refused(withKeys(base,"\"udp_port\":\"50000\",\"peer_udp_port\":50001")));}
    assert(mod::parseConfig(probe).partner=="off");
    assert(mod::parseConfig(withKeys(probe,"\"partner\":\"own\"")).partner=="own");
    assert(mod::parseConfig(withKeys(probe,"\"partner\":\"peer\"")).partner=="peer");
    assert(refused(withKeys(probe,"\"partner\":\"mirror\"")));
    assert(refused(withKeys(threaded,"\"partner\":\"own\"")));                             // no puppet_probe
    {auto none=probe;none.erase(none.find("\"role\":\"host\","),14);assert(refused(withKeys(none,"\"partner\":\"own\"")));}
    assert(mod::parseConfig(withKeys(threaded,"\"partner\":\"off\"")).partner=="off");
    assert(!mod::parseConfig(probe).partnerMarker&&mod::parseConfig(withKeys(probe,"\"partner_marker\":true")).partnerMarker);
    assert(refused(withKeys(threaded,"\"partner_marker\":true")));                          // no puppet_probe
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
     assert(refused(withKeys(o,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"group_pings\":true")));   // pairs
     assert(refused(withKeys(o,"\"group_pings\":true"))&&refused(withKeys(relayed,"\"group_pings\":1")));                          // no relay; not a bool
     assert(refused(withKeys(porter,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"group_pings\":true")));   // no others
     // Signals of the players near (groupsignals.h): off by default; the same group play; the voice only with them.
     {auto on=mod::parseConfig(withKeys(relayed,"\"group_signals\":true"));assert(on.groupSignals&&!on.groupShout&&!mod::parseConfig(relayed).groupSignals);
      assert(mod::parseConfig(withKeys(relayed,"\"group_signals\":true,\"group_shout\":true")).groupShout);
      assert(refused(withKeys(relayed,"\"group_shout\":true"))&&refused(withKeys(relayed,"\"group_signals\":1")));
      assert(refused(withKeys(o,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"group_signals\":true")));   // pairs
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
     assert(refused(withKeys(o,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"group_rescue\":true")));   // pairs
     assert(refused(withKeys(o,"\"group_rescue\":true"))&&refused(withKeys(relayed,"\"group_rescue\":1")));                          // no relay; not a bool
     assert(refused(withKeys(porter,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"group_rescue\":true")));   // no others
     assert(!mod::parseConfig(relayed).groupPullFree&&mod::parseConfig(withKeys(relayed,"\"group_pull_free\":true")).groupPullFree);
     assert(refused(withKeys(relayed,"\"group_pull_free\":1")));
     assert(refused(withKeys(o,"\"group_pull_free\":true")));
     assert(refused(withKeys(o,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"group_pull_free\":true")));
     // Odradek scans for the players near (groupscan.h): off by default; the same group play.
     {assert(mod::parseConfig(withKeys(relayed,"\"group_scan\":true")).groupScan&&!mod::parseConfig(relayed).groupScan);
      assert(refused(withKeys(relayed,"\"group_scan\":1")));
      assert(refused(withKeys(o,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"group_scan\":true")));   // pairs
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
      assert(refused(withKeys(o,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"group_roster\":true")));   // pairs
      assert(refused(withKeys(o,"\"group_roster\":true")));}                                                                   // no relay
     // Carrying another player (carryplayer.h): off by default; the same group play.
     {assert(!mod::parseConfig(relayed).groupCarry&&mod::parseConfig(withKeys(relayed,"\"group_carry\":true")).groupCarry);
      assert(refused(withKeys(relayed,"\"group_carry\":1")));
      assert(refused(withKeys(o,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"group_carry\":true")));   // pairs
      assert(refused(withKeys(o,"\"group_carry\":true")));}                                                                     // no relay
     // Story bosses together (storyboss.h): opt-in, group play over broadcast relay with others, game_thread and puppet_probe.
     assert(!mod::parseConfig(relayed).groupBosses&&mod::parseConfig(withKeys(relayed,"\"group_bosses\":true")).groupBosses);
     assert(!mod::parseConfig(withKeys(relayed,"\"group_bosses\":false")).groupBosses);
     assert(refused(withKeys(o,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"group_bosses\":true")));   // pairs
     assert(refused(withKeys(o,"\"group_bosses\":true"))&&refused(withKeys(relayed,"\"group_bosses\":1")));                   // no relay; not a bool
     assert(refused(withKeys(porter,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"group_bosses\":true")));   // no others
     // Boss Battle replays shared as story bosses (group_boss_replays): off by default, only with group_bosses.
     assert(!mod::parseConfig(withKeys(relayed,"\"group_bosses\":true")).groupBossReplays);
     assert(mod::parseConfig(withKeys(relayed,"\"group_bosses\":true,\"group_boss_replays\":true")).groupBossReplays);
     assert(refused(withKeys(relayed,"\"group_boss_replays\":true"))&&refused(withKeys(relayed,"\"group_bosses\":true,\"group_boss_replays\":1")));
     // A route challenge started together (docs/ROUTES.md "Starting together"): off by default; group play with K.
     assert(!mod::parseConfig(relayed).routeTogether&&mod::parseConfig(withKeys(relayed,"\"route_together\":true")).routeTogether);
     assert(refused(withKeys(o,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"route_together\":true")));   // pairs
     assert(refused(withKeys(o,"\"route_together\":true"))&&refused(withKeys(relayed,"\"route_together\":1")));                         // no relay; not a bool
     assert(refused(withKeys(relayed,"\"route_together\":true,\"route_record_key\":0")));                                             // no K
     assert(refused(withKeys(porter,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"route_together\":true")));}   // no others
    // Gestures (gestures.h): off by default; the game thread, puppet_probe and the mirrored animation controls.
    {assert(!mod::parseConfig(probe).gestures&&mod::parseConfig(withKeys(probe,"\"gestures\":true")).gestures);
     assert(refused(withKeys(threaded,"\"gestures\":true"))&&refused(withKeys(probe,"\"gestures\":true,\"partner_animation\":false")));
     assert(refused(withKeys(probe,"\"gestures\":1")));}
    // The relay for other players: numeric address on loopback (or the partner's), a key, an id, and others on.
    {auto o=withKeys(probe,"\"others\":4");auto r=[&](const char* more){return withKeys(o,more);};
     auto c=mod::parseConfig(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"group-1\",\"player_id\":77"));
     assert(c.relayAddress==0x7f000001&&c.relayPort==8090&&c.relayKey=="group-1"&&c.playerId==77);
     assert(refused(r("\"relay\":\"10.1.2.3:8090\",\"relay_key\":\"k\",\"player_id\":77")));      // neither loopback nor the partner
     assert(refused(r("\"relay\":\"localhost:8090\",\"relay_key\":\"k\",\"player_id\":77")));
     assert(refused(r("\"relay\":\"127.0.0.1:0\",\"relay_key\":\"k\",\"player_id\":77")));
     assert(refused(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\"")));                         // no id
     assert(refused(r("\"relay\":\"127.0.0.1:8090\",\"player_id\":77")));                            // no key
     assert(refused(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"a b\",\"player_id\":77")));
     assert(refused(r("\"relay_key\":\"k\"")));
     // How other players travel: pairs by default, or broadcast; nothing else, and only with a relay.
     assert(c.relayMode=="pairs"&&mod::parseConfig(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"pairs\"")).relayMode=="pairs");
     assert(mod::parseConfig(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\"")).relayMode=="broadcast");
     for(auto bad:{"\"fanout\"","\"Broadcast\"","\"\"","true","2"})assert(refused(r((std::string("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":")+bad).c_str())));
     assert(refused(r("\"relay_mode\":\"broadcast\"")));                                         // no relay
     // Who he sees: everyone by default, friends or nobody, only in broadcast and only with a relay.
     assert(c.showOthers=="everyone");
     for(auto show:{"everyone","friends","nobody"})assert(mod::parseConfig(r((std::string("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"show_others\":\"")+show+"\"").c_str())).showOthers==show);
     for(auto bad:{"\"all\"","\"Friends\"","\"\"","1"})assert(refused(r((std::string("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"show_others\":")+bad).c_str())));
     assert(refused(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"show_others\":\"friends\"")));   // pairs
     assert(refused(r("\"show_others\":\"nobody\"")));                                         // no relay
     // Fights with visitors: off by default; only in broadcast, with a relay, the game provider and the game thread.
     assert(!c.hostFights&&!c.joinFights&&!c.fightHandoff);
     assert(refused(r("\"fight_handoff\":true")));
     {auto f=mod::parseConfig(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"join_fights\":true,\"fight_handoff\":true"));assert(f.fightHandoff);}
     {auto b=r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"host_fights\":true,\"join_fights\":true");
      auto f=mod::parseConfig(b);assert(f.hostFights&&f.joinFights);
      assert(!mod::parseConfig(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"join_fights\":true")).hostFights);}
     for(auto key:{"host_fights","join_fights"}){
         assert(refused(r((std::string("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"")+key+"\":true").c_str())));   // pairs
         assert(refused(r((std::string("\"")+key+"\":true").c_str())));                                                                        // no relay
         assert(refused(r((std::string("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"")+key+"\":1").c_str())));}
     assert(refused(withKeys(probe,"\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":77")));   // others off
     assert(refused(r("\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7,\"relay_mode\":\"broadcast\",\"group_bosses\":true")));}   // group_bosses refused with peer
    // Group play: a config without `peer` has no partner; the players' own server is listed as `server`, and only a
    // listed address (or loopback, or the partner's) may be the relay or the online server.
    {std::string synthetic=R"({"server":"10.1.2.3","slot":0,"nickname":"test","provider":"synthetic","session":123})";
     auto c=mod::parseConfig(synthetic);assert(c.group&&c.peer.empty()&&c.role=="none"&&c.server=="10.1.2.3"&&c.serverAddress==0x0a010203u&&c.slot==0&&c.peerSlot==1);
     {auto five=synthetic;five.replace(five.find("\"slot\":0"),8,"\"slot\":5");assert(mod::parseConfig(five).slot==5&&mod::parseConfig(five).peerSlot==0);}
     assert(!mod::parseConfig(good).group&&!mod::parseConfig(good).serverAddress);
     assert(refused(R"({"slot":0,"nickname":"test","provider":"synthetic","session":123})"));                  // neither a partner nor a server
     for(auto bad:{"\"localhost\"","\"224.0.0.1\"","\"0.0.0.0\"","\"10.1.2.3:80\"","true","\"\""}){auto b=synthetic;b.replace(b.find("\"10.1.2.3\""),10,bad);assert(refused(b));}
     for(auto more:{"\"role\":\"host\"","\"role\":\"guest\"","\"peer_slot\":1","\"bind\":\"10.1.2.9\"","\"share_orders\":true","\"share_roads\":true","\"share_enemies\":true","\"share_saved_structures\":true"})assert(refused(withKeys(synthetic,more)));
     assert(mod::parseConfig(withKeys(synthetic,"\"role\":\"none\",\"share_orders\":false,\"share_environment\":\"off\",\"partner\":\"off\"")).group);
     std::string game=R"({"server":"10.1.2.3","slot":0,"nickname":"test","provider":"game","session":123,"game_thread":true,"puppet_probe":true,"required":true,)"+pin+"}";
     assert(mod::parseConfig(game).group&&mod::parseConfig(game).puppetProbe);
     for(auto more:{"\"partner\":\"own\"","\"partner\":\"peer\"","\"join_at_host\":true","\"share_environment\":\"rain\"","\"share_orders\":true,\"share_rewards\":true"})assert(refused(withKeys(game,more)));
     auto full=mod::parseConfig(withKeys(game,"\"partner_tag\":true,\"help_page\":true,\"server_info\":true,\"others\":15,\"relay\":\"10.1.2.3:49100\",\"relay_key\":\"w77\",\"player_id\":999999999999999,\"online_server\":\"http://10.1.2.3:49100/w77/auth/ds\""));
     assert(full.group&&full.others==15&&full.relayAddress==0x0a010203u&&full.relayPort==49100&&full.playerId==999999999999999ull&&full.onlineServer=="http://10.1.2.3:49100/w77/auth/ds"&&full.partnerTag&&full.helpPage&&full.serverInfo);
     assert(refused(withKeys(game,"\"others\":15,\"relay\":\"10.1.2.3:49100\",\"relay_key\":\"w77\",\"player_id\":1000000000000000")));   // an id is at most 15 digits
     auto o=withKeys(game,"\"others\":4");
     assert(refused(withKeys(o,"\"relay\":\"10.9.9.9:49100\",\"relay_key\":\"k\",\"player_id\":7")));           // not the listed server
     assert(mod::parseConfig(withKeys(o,"\"relay\":\"127.0.0.1:49100\",\"relay_key\":\"k\",\"player_id\":7")).relayAddress==0x7f000001u);   // the server's own PC
     assert(refused(withKeys(game,"\"online_server\":\"http://10.9.9.9:49100/w77/auth/ds\"")));
     assert(mod::parseConfig(withKeys(game,"\"online_server\":\"http://127.0.0.1:49100/w77/auth/ds\"")).group);
     // What the game is told (strand_notices.h): with online_server and the notice token the launcher took; nothing alone.
     {auto online=withKeys(game,"\"online_server\":\"http://10.1.2.3:49100/w77/t/T1/auth/ds\"");
      assert(mod::parseConfig(withKeys(game,"\"free_build\":true")).freeBuild);
      {auto seen=mod::parseConfig(withKeys(online,"\"player_map\":true,\"strand_token\":\"abcDEF123\""));assert(seen.playerMap&&!seen.chat);
       assert(refused(withKeys(online,"\"player_map\":true"))&&refused(withKeys(game,"\"player_map\":true,\"strand_token\":\"abc\"")));}
      // Map markers shared (groupmarkers.h): the same server and token, group play only.
      {auto pins=mod::parseConfig(withKeys(online,"\"group_markers\":true,\"strand_token\":\"abcDEF123\""));assert(pins.groupMarkers&&!pins.playerMap&&!mod::parseConfig(withKeys(online,"\"player_map\":true,\"strand_token\":\"abcDEF123\"")).groupMarkers);
       assert(refused(withKeys(online,"\"group_markers\":true"))&&refused(withKeys(game,"\"group_markers\":true,\"strand_token\":\"abc\""))&&refused(withKeys(online,"\"group_markers\":1,\"strand_token\":\"abc\"")));
       std::string pairs=R"({"role":"host","peer":"127.0.0.1","slot":0,"peer_slot":1,"nickname":"test","provider":"game","session":123,"game_thread":true,"puppet_probe":true,"required":true,"online_server":"http://127.0.0.1:8089/auth/ds","strand_token":"abc",)"+pin+"}";
       assert(mod::parseConfig(withKeys(pairs,"\"player_map\":true")).playerMap&&refused(withKeys(pairs,"\"group_markers\":true")));}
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
      auto told=mod::parseConfig(withKeys(online,"\"strand_notices\":true,\"strand_token\":\"abcDEF123\""));
      assert(told.strandNotices&&told.strandToken=="abcDEF123"&&!mod::parseConfig(online).strandNotices&&!told.notices);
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
      // Cargo through the server: the case ledger (caseledger.h), on by default in group play; group_cargo is accepted and ignored.
      auto token=withKeys(online,"\"strand_notices\":true,\"strand_token\":\"abcDEF123\"");
      // Signs at once (groupsigns.h): with the server, its notice token and the game thread; off by default.
      assert(!mod::parseConfig(token).groupSigns&&mod::parseConfig(withKeys(token,"\"group_signs\":true")).groupSigns);
      assert(refused(withKeys(online,"\"group_signs\":true"))&&refused(withKeys(game,"\"group_signs\":true")));
      assert(refused(withKeys(token,"\"group_signs\":1"))&&!mod::parseConfig(withKeys(token,"\"group_signs\":false")).groupSigns);
      // group_cargo (the old crate sharing) is accepted and does nothing: the case ledger replaced it.
      assert(!mod::parseConfig(token).groupCargo&&mod::parseConfig(withKeys(token,"\"group_cargo\":true")).groupCargo&&!refused(withKeys(online,"\"group_cargo\":true"))&&!refused(withKeys(game,"\"group_cargo\":true")));
      assert(refused(withKeys(token,"\"group_cargo\":1"))&&!mod::parseConfig(withKeys(online,"\"group_cargo\":true")).caseLedger);
      // The case ledger (caseledger.h): on by default in group play, false switches it off, an explicit true needs group play, none runs without it.
      assert(mod::parseConfig(token).caseLedger&&mod::parseConfig(withKeys(token,"\"case_ledger\":true")).caseLedger&&!mod::parseConfig(withKeys(token,"\"case_ledger\":false")).caseLedger);
      assert(mod::parseConfig(withKeys(token,"\"group_cargo\":true")).caseLedger&&!mod::parseConfig(withKeys(token,"\"group_cargo\":true,\"case_ledger\":false")).caseLedger);
      assert(!mod::parseConfig(online).caseLedger&&!mod::parseConfig(game).caseLedger&&!mod::parseConfig(withKeys(online,"\"case_ledger\":false")).caseLedger);
      assert(refused(withKeys(online,"\"case_ledger\":true"))&&refused(withKeys(game,"\"case_ledger\":true"))&&refused(withKeys(token,"\"case_ledger\":1")));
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
      // MULEs in the same place (groupmules.h): with the world's enemies and the relay's broadcast mode, others drawn.
      {auto relayed=withKeys(token,"\"others\":8,\"relay\":\"127.0.0.1:8090\",\"relay_key\":\"k\",\"player_id\":7");
       auto enemies=withKeys(relayed,"\"relay_mode\":\"broadcast\",\"group_enemies\":true");
       assert(!mod::parseConfig(enemies).groupEnemyPositions&&mod::parseConfig(withKeys(enemies,"\"group_enemy_positions\":true")).groupEnemyPositions);
       assert(refused(withKeys(relayed,"\"relay_mode\":\"broadcast\",\"group_enemy_positions\":true")));              // no group_enemies
       assert(refused(withKeys(relayed,"\"group_enemies\":true,\"group_enemy_positions\":true")));                      // pairs
       assert(refused(withKeys(token,"\"group_enemies\":true,\"group_enemy_positions\":true")));                        // no relay
       assert(refused(withKeys(enemies,"\"group_enemy_positions\":1"))&&!mod::parseConfig(withKeys(enemies,"\"group_enemy_positions\":false")).groupEnemyPositions);
       // The world's MULEs run by the game of the Sam each engages (worldmules.h): the same needs, off by default.
       assert(!mod::parseConfig(enemies).groupEnemyAuthority&&mod::parseConfig(withKeys(enemies,"\"group_enemy_authority\":true")).groupEnemyAuthority);
       assert(refused(withKeys(relayed,"\"relay_mode\":\"broadcast\",\"group_enemy_authority\":true")));              // no group_enemies
       assert(refused(withKeys(relayed,"\"group_enemies\":true,\"group_enemy_authority\":true")));                      // pairs
       assert(refused(withKeys(token,"\"group_enemies\":true,\"group_enemy_authority\":true")));                        // no relay
       assert(refused(withKeys(enemies,"\"group_enemy_authority\":1"))&&!mod::parseConfig(withKeys(enemies,"\"group_enemy_authority\":false")).groupEnemyAuthority);
       // The gazers have their own key, off with the MULEs' on, and refused without it.
       auto camps=withKeys(enemies,"\"group_enemy_authority\":true");
       assert(!mod::parseConfig(camps).groupGazerAuthority&&mod::parseConfig(withKeys(camps,"\"group_gazer_authority\":true")).groupGazerAuthority);
       assert(refused(withKeys(enemies,"\"group_gazer_authority\":true"))&&refused(withKeys(camps,"\"group_gazer_authority\":1")));}
      // Orders taken together (grouporders.h): group play with the notice token only, never beside a partner.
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
       auto defaults=mod::parseConfig(cases);assert(defaults.storyFinish=="each"&&defaults.storyTakeCases=="keep"&&defaults.storyLastCase=="delivered"&&defaults.storyDeliveredCargo=="remove"&&defaults.storyEarlyFinish=="allow");
       assert(mod::parseConfig(withKeys(cases,"\"story_last_case\":\"always\",\"story_delivered_cargo\":\"keep\"")).storyLastCase=="always");
       assert(mod::parseConfig(withKeys(cases,"\"story_last_case\":\"always\",\"story_delivered_cargo\":\"keep\"")).storyDeliveredCargo=="keep");
       for(auto mode:{"each","together","host"})assert(mod::parseConfig(withKeys(cases,std::string("\"story_finish\":\"")+mode+"\"")).storyFinish==mode);
       assert(refused(withKeys(cases,"\"story_finish\":\"unknown\"")));
       for(auto mode:{"keep","share"})assert(mod::parseConfig(withKeys(cases,std::string("\"story_take_cases\":\"")+mode+"\"")).storyTakeCases==mode);
       for(auto mode:{"allow","ask","all"})assert(mod::parseConfig(withKeys(cases,std::string("\"story_early_finish\":\"")+mode+"\"")).storyEarlyFinish==mode);
       for(auto mode:{"delivered","always"})assert(!refused(withKeys(cases,std::string("\"story_last_case\":\"")+mode+"\"")));
       for(auto mode:{"remove","keep"})assert(!refused(withKeys(cases,std::string("\"story_delivered_cargo\":\"")+mode+"\"")));
       for(auto key:{"story_finish","story_take_cases","story_last_case","story_delivered_cargo","story_early_finish"}){
         for(auto value:{"true","1","\"\"","\"bogus\""})assert(refused(withKeys(cases,std::string("\"")+key+"\":"+value)));
         assert(refused(withKeys(token,std::string("\"")+key+"\":\""+(std::string(key)=="story_early_finish"?"allow":std::string(key)=="story_finish"?"each":std::string(key)=="story_last_case"?"delivered":std::string(key)=="story_take_cases"?"keep":"remove")+"\"")));
       }}
      // Shared cutscenes (cutscenevote.h): the player's rule, the waiting limit, the window and the ready phase; group play with the notice token only.
      {auto d=mod::parseConfig(token);assert(d.cutsceneSkip=="each"&&d.cutsceneVoteSeconds==60&&d.cutsceneWindowSeconds==120&&!d.cutsceneTogether);
       for(auto rule:{"each","majority","all","host"})assert(mod::parseConfig(withKeys(token,std::string("\"cutscene_skip\":\"")+rule+"\"")).cutsceneSkip==rule);
       for(auto bad:{"\"cutscene_skip\":\"players\"","\"cutscene_skip\":\"\"","\"cutscene_skip\":true","\"cutscene_skip\":1","\"cutscene_skip\":\"Majority\""})assert(refused(withKeys(token,bad)));
       assert(mod::parseConfig(withKeys(token,"\"cutscene_vote_seconds\":10")).cutsceneVoteSeconds==10&&mod::parseConfig(withKeys(token,"\"cutscene_vote_seconds\":120")).cutsceneVoteSeconds==120);
       for(auto bad:{"\"cutscene_vote_seconds\":9","\"cutscene_vote_seconds\":121","\"cutscene_vote_seconds\":0","\"cutscene_vote_seconds\":\"60\"","\"cutscene_vote_seconds\":-1"})assert(refused(withKeys(token,bad)));
       assert(mod::parseConfig(withKeys(token,"\"cutscene_window_seconds\":10")).cutsceneWindowSeconds==10&&mod::parseConfig(withKeys(token,"\"cutscene_window_seconds\":600")).cutsceneWindowSeconds==600);
       for(auto bad:{"\"cutscene_window_seconds\":9","\"cutscene_window_seconds\":601"})assert(refused(withKeys(token,bad)));
       assert(mod::parseConfig(withKeys(token,"\"cutscene_together\":true")).cutsceneTogether&&refused(withKeys(token,"\"cutscene_together\":1")));
       for(auto key:{"\"cutscene_skip\":\"all\"","\"cutscene_vote_seconds\":30","\"cutscene_window_seconds\":30","\"cutscene_together\":true"})assert(refused(withKeys(online,key))&&refused(withKeys(game,key)));}
      assert(refused(withKeys(online,"\"group_orders\":true"))&&refused(withKeys(game,"\"group_orders\":true")));
      assert(mod::parseConfig(withKeys(online,"\"group_roads\":true")).groupRoads&&refused(withKeys(game,"\"group_roads\":true")));
      // Materials and repairs on shared structures (groupsupply.h): group play with the notice token only.
      assert(!mod::parseConfig(token).groupMaterials&&mod::parseConfig(withKeys(token,"\"group_materials\":true")).groupMaterials);
      assert(refused(withKeys(online,"\"group_materials\":true"))&&refused(withKeys(game,"\"group_materials\":true")));
      // Timefall wear kept in step (groupwear.h): the same, a key of its own, off by default.
      assert(!mod::parseConfig(token).groupWear&&mod::parseConfig(withKeys(token,"\"group_wear\":true")).groupWear&&!mod::parseConfig(withKeys(token,"\"group_materials\":true")).groupWear);
      assert(refused(withKeys(online,"\"group_wear\":true"))&&refused(withKeys(game,"\"group_wear\":true"))&&refused(withKeys(token,"\"group_wear\":1")));
      // Footpaths walked together (groupfootpaths.h): group play with the notice token, never beside a partner.
      assert(!mod::parseConfig(token).groupFootpaths&&mod::parseConfig(withKeys(token,"\"group_footpaths\":true")).groupFootpaths);
      assert(mod::parseConfig(withKeys(online,"\"group_footpaths\":true,\"strand_token\":\"abcDEF123\"")).groupFootpaths);
      assert(refused(withKeys(online,"\"group_footpaths\":true,\"strand_token\":\"a-b\"")));
      assert(refused(withKeys(online,"\"group_footpaths\":true"))&&refused(withKeys(game,"\"group_footpaths\":true")));
      // A zipline network (ziplines.h): the others' structures built here and the notice token, never beside a partner.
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
       assert(refused(withKeys(game,"\"others\":8,\"rider_pose\":true"))&&refused(withKeys(drawn,"\"rider_pose\":true,\"passenger_key\":0")));
       assert(refused(withKeys(game,"\"others\":8,\"vehicle_push\":true"))&&refused(withKeys(drawn,"\"vehicle_push\":1")));}
      assert(mod::parseConfig(withKeys(game,"\"others\":8,\"others_carts\":true")).othersCarts&&refused(withKeys(game,"\"others_carts\":true")));
      // Spectating another player (spectate.h): opt-in, group play with others on a relay, game_thread and puppet_probe.
      {auto rel=withKeys(game,"\"others\":8,\"relay\":\"10.1.2.3:49100\",\"relay_key\":\"w77\",\"player_id\":7,\"relay_mode\":\"broadcast\"");
       assert(!mod::parseConfig(rel).spectate&&mod::parseConfig(withKeys(rel,"\"spectate\":true")).spectate);
       assert(!mod::parseConfig(withKeys(rel,"\"spectate\":false")).spectate);
       assert(refused(withKeys(rel,"\"spectate\":1"))&&refused(withKeys(rel,"\"spectate\":\"true\"")));
       assert(refused(withKeys(game,"\"others\":8,\"spectate\":true")));                  // no relay
       assert(refused(withKeys(game,"\"spectate\":true")));                               // no others or relay
       auto noProbe=rel;auto at=noProbe.find("\"puppet_probe\":true");assert(at!=std::string::npos);
       noProbe.replace(at,19,"\"puppet_probe\":false");assert(refused(withKeys(noProbe,"\"spectate\":true")));
       std::string pairs=R"({"role":"host","peer":"127.0.0.1","slot":0,"peer_slot":1,"nickname":"test","provider":"game","session":123,"game_thread":true,"puppet_probe":true,"required":true,"others":4,"relay":"127.0.0.1:49100","relay_key":"k","player_id":7,)"+pin+"}";
       assert(refused(withKeys(pairs,"\"spectate\":true")));}
      // Death animation for other players (death_pose.h): opt-in, group play with others drawn.
      assert(!mod::parseConfig(withKeys(game,"\"others\":8")).othersDeathPose&&mod::parseConfig(withKeys(game,"\"others\":8,\"others_death_pose\":true")).othersDeathPose);
      assert(refused(withKeys(game,"\"others_death_pose\":true"))&&refused(withKeys(game,"\"others\":8,\"others_death_pose\":1")));
      assert(refused(withKeys(probe,"\"others\":4,\"others_death_pose\":true")));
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
     assert(mod::onlineAddress("http://10.1.2.3:80/a",0x7f000001,0x0a010203)&&!mod::onlineAddress("http://10.1.2.4:80/a",0x7f000001,0x0a010203)&&!mod::onlineAddress("http://10.1.2.3:80/a",0x7f000001));
     // A partner and a server on a third PC: both addresses are listed, nothing else.
     auto both=withKeys(probe,"\"others\":4,\"server\":\"10.1.2.3\"");
     assert(!mod::parseConfig(both).group&&mod::parseConfig(withKeys(both,"\"relay\":\"10.1.2.3:8090\",\"relay_key\":\"k\",\"player_id\":7")).relayAddress==0x0a010203u);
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
    // the game provider; the recording key K by default, 0 off, never F2 or another co-op key.
    {   auto c=mod::parseConfig(withKeys(game,"\"route\":\"DSR1-ABCDE-12345\""));assert(c.route=="DSR1-ABCDE-12345"&&c.routeRecordKey==0x4b);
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
        assert(refused(withKeys(game,"\"story_key\":75")));                     // K is taken by the recording key
        assert(mod::parseConfig(withKeys(game,"\"story_key\":75,\"route_record_key\":0")).storyKey==75);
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
        // The mod's own keys, mouse buttons and modifiers are refused, and the partner's passenger and catch-up keys.
        for(auto key:{"88","89","114","80","113","112","9","66","76","78","1","2","16","17","18","27","13","74","120"})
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
    assert(ds::portForSlot(0)==49000&&ds::portForSlot(1)==49001);
    std::cout<<"signature/config/provider tests passed\n";
}
