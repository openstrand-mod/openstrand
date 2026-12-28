#include <algorithm>
#include "config.h"
#include "suitcolor.h"
#include "../common/utf8.h"
#include <map>
#include <stdexcept>
#include <cctype>
#include <set>
#include <vector>
namespace mod {
Config parseConfig(const std::string& s) {
    if(s.size()>ConfigMax) throw std::runtime_error("config exceeds 8192 bytes");
    size_t at=0;
    auto ws=[&]{while(at<s.size() && std::isspace(static_cast<unsigned char>(s[at]))) ++at;};
    auto take=[&](char c){ws(); if(at==s.size() || s[at++]!=c) throw std::runtime_error("malformed config JSON");};
    auto str=[&](){take('"');std::string v;while(at<s.size() && s[at]!='"') {char c=s[at++];if((c>=0&&c<' ') || c=='\\' || c==127) throw std::runtime_error("config strings require unescaped printable text");v+=c;}take('"');if(!unicode::valid(v)) throw std::runtime_error("config strings require UTF-8");return v;};
    std::map<std::string,std::string> values; std::set<std::string> strings;
    // The one nested object, test_mode: a flat object of booleans and numbers, no strings, no deeper nesting.
    std::map<std::string,std::string> test;bool testGiven=false;
    auto scalar=[&]{size_t b=at;while(at<s.size() && (std::isalnum(static_cast<unsigned char>(s[at])))) ++at;return s.substr(b,at-b);};
    take('{');ws();
    if(at<s.size() && s[at]!='}') for(;;) {
        auto k=str();take(':');ws();std::string v;
        if(at<s.size() && s[at]=='"') {v=str();strings.insert(k);}
        else if(at<s.size() && s[at]=='{') {
            if(k!="test_mode") throw std::runtime_error("only test_mode may be an object");
            take('{');ws();testGiven=true;v="{}";
            if(at<s.size() && s[at]!='}') for(;;) {
                auto tk=str();take(':');ws();
                if(at<s.size() && (s[at]=='"'||s[at]=='{')) throw std::runtime_error("test_mode takes booleans and numbers");
                if(!test.emplace(tk,scalar()).second) throw std::runtime_error("duplicate test_mode key");
                ws();if(at==s.size() || s[at]!=',') break;++at;
            }
            take('}');
        }
        else v=scalar();
        if(!values.emplace(k,v).second) throw std::runtime_error("duplicate config key");
        ws();if(at==s.size() || s[at]!=',') break;++at;
    }
    take('}');ws();if(at!=s.size()) throw std::runtime_error("trailing JSON");
    if(values.count("test_mode")&&!testGiven) throw std::runtime_error("test_mode must be an object");
    // Keys of features removed in 0.3.5: an old config that still has one loads, and the key does nothing (the mod log names it).
    static const std::set<std::string> retired{"share_story_orders","story_resync","story_key","share_rewards","share_order_load","share_enemy_positions","enemy_position_pull","enemy_position_goal","join_at_host","join_move","progress_mismatch","body_update_link",
        // The two-player link's keys (the partner over a direct connection, retired after 0.3.7; group play replaces it).
        "peer","peer_slot","udp_port","peer_udp_port","role","bind","partner","partner_gear","partner_marker","partner_vehicle","partner_cart","partner_likes","partner_shout","partner_scan","partner_vitals","carry_visual","notices","share_environment","share_enemies","share_orders","share_order_units","share_roads","share_saved_structures","link","impairment","fault",
        // MULEs in the same place by enemy group (retired after 0.3.7: group_enemy_authority runs the same camp MULEs).
        "group_enemy_positions"};
    for(auto& kv:values) if(!retired.count(kv.first)&&!std::set<std::string>{"own_keys","powers","replace_ruined_cargo","suit_color","group_menu","group_menu_key","group_menu_news","language","cargo_labels","route_guard","game_service","game_service_stand_in","slot","animpose_slots","others_sound","others_sound_apply","others_voice","others_voice_apply","others_gearlooks","others_gearlooks_apply","others_held","others_held_apply","group_corpses","group_corpse_apply","group_baggage_gate","group_baggage_gate_apply","catch_feed","vehicle_drive","vehicle_drive_apply","debug_menu","quick_chat","group_board","group_materials","group_wear","group_orders","share_story_cases","share_world_cargo","story_take_cases","story_finish","story_finish_myself","story_last_case","story_delivered_cargo","story_early_finish","skip_bt_camera","hide_tips","skip_results","skip_loading_wait","skip_scenes","cutscene_skip","cutscene_vote_seconds","cutscene_window_seconds","cutscene_together","cutscene_watch","cutscene_watch_metres","cutscene_short_seconds","cutscene_move_ground","cutscene_move_undo","cutscene_state","story_timers","cutscene_follow","story_steps","story_facts","story_facts_apply","order_gate","order_gate_apply","order_gate_wide_s","order_hide","order_hide_apply","setting_match","subtitle_relay","subtitle_relay_apply","auto_load","skip_logos","title_flow","title_flow_apply","title_flow_newgame_lab","title_flow_session","server","relay","relay_key","relay_mode","show_others","host_fights","join_fights","fight_handoff","group_bosses","group_boss_replays","group_boss_higgs","group_boss_cliff","group_boss_mirror","group_boss_hits","group_boss_hits_lethal","group_boss_finish","group_boss_scale","group_boss_higgs_unit_rva","group_boss_cliff_unit_rva","player_id","group_footpaths","body_rep_guard","answer_guard","passenger_key","partner_poses","partner_animation","partner_skeleton","skeleton_log","record_animation","others_gear","others_looks","others_carry","others_weapon","partner_tag","partner_shout_voice","help_page","server_info","chat","server_world","player_hud","player_map","group_markers","free_build","online_server","strand_notices","strand_token","lost_cargo_notices","build_received","build_social","group_signs","group_cargo","case_ledger","case_markers","handover_prompt","others_vehicles","rider_pose","vehicle_push","others_collision","ride_camera","save_guard","others_carts","others_death_pose","group_enemies","group_enemy_authority","group_enemy_puppets","group_enemy_camp_gate","group_enemy_native_damage","group_enemy_restrain","group_gazer_authority","group_bt_hunts","group_enemy_perceive","group_enemy_perceive_apply","group_enemy_perceive_pick_apply","group_replays","group_roads","group_pings","group_ziplines","group_signals","group_shout","group_rescue","group_pull_free","offer_strand","nickname","provider","session","logging","required","discovery","discovery_sha256","discovery_hz","discovery_max_mib","discovery_animation_slots","discovery_player_rva","discovery_worldnode_rva","discovery_controller_rva","discovery_animation_rva","discovery_vehicle_rva","discovery_bb_rva","discovery_velocity_rva","discovery_angular_velocity_rva","self_tick","game_thread","puppet_probe","virtual_pad","auto_continue","presence_log_max_mib","max_log_mb","others","route","route_record_key","route_together","test_mode","test_fast_timers","entity_listener","body_detail_metres","body_hide_metres","group_handover","handover_key","group_load","player_stats","travel","spectate","group_voidouts","group_cleared","group_carry","player_colours","gestures","group_scan","parked_vehicles","group_together","group_roster","jobs","job","job_mode","job_actions","job_saves","job_arena_fallback","job_arena_bosses","job_arena_preload_metres","job_token","strandbox","strandbox_key","job_board_key","hostile","hostile_key","shot_sync","war_shells","war_shells_draw","war_shells_freeze","throw_props_apply","throw_send","lab_godmode","lab_mission_start_probe","achievement_guard","mule_actor_pool","spawn_preload","spawn_pool","spawn_boss_pool","story_panel","story_panel_key","status_screen","status_key","story_card_terminal","story_card_cutscene","story_dialogs","group_enemy_vitals","group_gazer_health","hostile_damage","hostile_aim_degrees","enemy_separate","keep_own_look","look_player","look_from_other","joiner_origin","joiner_generation","joiner_cargo","joiner_restore_key","story_lead","story_shared","login_ticket_guard","my_character","show_characters","self_character","character_gear","character_looks","characters","character_bodies","character_kinds","character_metres","character_hold_s","character_stable_ms","character_load_ms","character_retries","character_retry_s","character_pose_wait_ms","character_force_ms","character_latch_frames","character_hide_s","skeleton_backend","overlay","people_on_way","job_finder","play_key","job_open","play_as","job_links","job_tour"}.count(kv.first)) throw std::runtime_error("unknown config key: "+kv.first);
    auto text=[&](const char* k){if(!strings.count(k)) throw std::runtime_error(std::string("missing/string expected: ")+k);return values.at(k);};
    auto number=[&](const char* k){auto v=values[k];if(strings.count(k)||v.empty()||v.size()>15||v.find_first_not_of("0123456789")!=std::string::npos||(v.size()>1&&v[0]=='0')) throw std::runtime_error(std::string("invalid integer: ")+k);return std::stoull(v);};
    auto boolean=[&](const char* k,bool d){if(!values.count(k)) return d;auto v=values[k];if(strings.count(k)||(v!="true"&&v!="false")) throw std::runtime_error("boolean expected");return v=="true";};
    // No partner: the players meet through their own server (`server`, `relay`, `others`), or the config names no server
    // and the game runs alone (the launcher's Play solo). The two-player link's keys are retired above.
    Config c;
    for(const auto& kv:values)if(retired.count(kv.first))c.retiredKeys.push_back(kv.first);
    {auto slot=number("slot");if(slot>=16) throw std::runtime_error("slot must be 0..15");c.slot=unsigned(slot);}
    c.session=number("session");if(!c.session) throw std::runtime_error("nonzero session required");
    c.nickname=text("nickname");c.provider=text("provider");
    if(values.count("server")){c.server=text("server");auto a=peerAddress(c.server);if(!a)throw std::runtime_error("server must be a numeric unicast IPv4 address");c.serverAddress=*a;}
    if((c.provider!="synthetic"&&c.provider!="game")||c.nickname.empty()||c.nickname.size()>32) throw std::runtime_error("invalid provider/nickname");
    if(values.count("max_log_mb")){auto n=number("max_log_mb");
#ifndef MUTANT_DIAG_CONFIG
        if(n<5||n>2000)throw std::runtime_error("max_log_mb must be 5..2000");
#endif
        c.maxLogMb=unsigned(n);}
    c.logging=boolean("logging",true);c.required=boolean("required",false);
    c.discovery=boolean("discovery",false);
    if(c.discovery) {
        if(c.provider!="game") throw std::runtime_error("discovery requires game provider");
        c.discoveryOptions.sha256=text("discovery_sha256");
        if(c.discoveryOptions.sha256!=discovery::PinnedHash) throw std::runtime_error("discovery pinned SHA-256 required");
    }
    c.selfTick=boolean("self_tick",false);
    c.gameThread=boolean("game_thread",false);c.puppetProbe=boolean("puppet_probe",false);
    if(c.gameThread&&(c.provider!="game"||c.discovery||c.selfTick))throw std::runtime_error("game_thread requires game provider, no discovery or self_tick");
    if(c.puppetProbe&&(!c.gameThread||!c.required))throw std::runtime_error("puppet_probe requires game_thread and required true");
    c.virtualPad=boolean("virtual_pad",false);
    c.autoContinue=boolean("auto_continue",false);
    if(c.autoContinue&&!c.gameThread)throw std::runtime_error("auto_continue requires game_thread");
    c.bodyRepGuard=boolean("body_rep_guard",true);
    c.answerGuard=boolean("answer_guard",true);c.routeGuard=boolean("route_guard",true);
    // Cheaper bodies far away (bodylod.h): shadow and cloth simulation off beyond body_detail_metres, hidden beyond
    // body_hide_metres; 0 turns either off.
    auto metres=[&](const char* key,unsigned fallback){if(!values.count(key))return fallback;auto n=number(key);
#ifndef MUTANT_CONFIG_BODY_METRES
        if(n>BodyMetresMax)throw std::runtime_error(std::string(key)+" must be 0..10000");
#endif
        return unsigned(n);};
    c.bodyDetailMetres=metres("body_detail_metres",c.bodyDetailMetres);c.bodyHideMetres=metres("body_hide_metres",c.bodyHideMetres);
    // Character choice (character_rules.h): every number validated; none is a refusal of a pick, so a value out of range is an error at start.
    {
        auto key=[&](const char* k,const char* what){auto v=text(k);
            if(v.size()>1024||v.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_, ")!=std::string::npos)throw std::runtime_error(std::string(k)+" must be "+what);
            return v;};
        if(values.count("my_character")){c.myCharacter=key("my_character","a character key (letters, digits and _)");
            if(c.myCharacter.size()>64||c.myCharacter.find_first_of(", ")!=std::string::npos)throw std::runtime_error("my_character must be one character key");}
        if(values.count("suit_color")){const auto v=suitcolor::choice(text("suit_color"));if(!v)throw std::runtime_error("suit_color must be \"game\" or a number from \"0\" to \"16\"");c.suitColor=*v;}
        if(values.count("characters"))c.characters=key("characters","all, recommended, sam or a comma list of character keys");
        c.showCharacters=boolean("show_characters",true);
#ifndef MUTANT_CONFIG_CHARACTER_DEFAULT
        c.characterGear=boolean("character_gear",true);c.characterLooks=boolean("character_looks",true);
#else
        c.characterGear=boolean("character_gear",false);c.characterLooks=boolean("character_looks",false);
#endif
#ifndef MUTANT_CONFIG_SELF_CHARACTER_OFF
        c.selfCharacter=boolean("self_character",true);
#else
        c.selfCharacter=boolean("self_character",false);
#endif
        auto ranged=[&](const char* k,unsigned fallback,unsigned lo,unsigned hi){if(!values.count(k))return fallback;auto n=number(k);
#ifndef MUTANT_CONFIG_CHARACTER_RANGE
            if(n<lo||n>hi)throw std::runtime_error(std::string(k)+" must be "+std::to_string(lo)+".."+std::to_string(hi));
#endif
            return unsigned(n);};
#ifndef MUTANT_CONFIG_CHARACTER_DEFAULT
        const unsigned bodies=8,kinds=4,metres=80,holdS=10,stableMs=1000,loadMs=20000,retries=5,poseWaitMs=3000,forceMs=100,latch=10,hideS=30;
#else
        const unsigned bodies=0,kinds=0,metres=0,holdS=0,stableMs=0,loadMs=0,retries=0,poseWaitMs=0,forceMs=0,latch=1,hideS=0;
#endif
        c.characterBodies=ranged("character_bodies",bodies,0,64);c.characterKinds=ranged("character_kinds",kinds,0,86);
        c.characterMetres=ranged("character_metres",metres,0,BodyMetresMax);
        c.characterHoldS=ranged("character_hold_s",holdS,0,3600);c.characterStableMs=ranged("character_stable_ms",stableMs,0,60000);
        c.characterLoadMs=ranged("character_load_ms",loadMs,1000,600000);c.characterRetries=ranged("character_retries",retries,0,100);
        c.characterPoseWaitMs=ranged("character_pose_wait_ms",poseWaitMs,0,60000);c.characterForceMs=ranged("character_force_ms",forceMs,0,10000);
        c.characterLatchFrames=ranged("character_latch_frames",latch,1,30);c.characterHideS=ranged("character_hide_s",hideS,0,3600);
#ifndef MUTANT_CONFIG_CHARACTER_DEFAULT
        c.characterGear=boolean("character_gear",true);
#else
        c.characterGear=boolean("character_gear",false);
#endif
        if(values.count("character_retry_s")){
            // "60,120,300": seconds, at most 16, each 1..86400
            std::vector<unsigned> waits;auto list=text("character_retry_s");size_t at=0;
            while(true){auto comma=list.find(',',at);auto part=list.substr(at,comma==std::string::npos?std::string::npos:comma-at);
                while(!part.empty()&&part.front()==' ')part.erase(part.begin());
                while(!part.empty()&&part.back()==' ')part.pop_back();
                if(part.empty()||part.size()>5||part.find_first_not_of("0123456789")!=std::string::npos||(part.size()>1&&part[0]=='0'))throw std::runtime_error("character_retry_s must be seconds separated by commas, like 60,120,300");
                auto n=std::stoul(part);
#ifndef MUTANT_CONFIG_CHARACTER_RANGE
                if(n<1||n>86400||waits.size()>=16)throw std::runtime_error("character_retry_s must be 1 to 16 waits of 1..86400 seconds");
#endif
                waits.push_back(unsigned(n));
                if(comma==std::string::npos)break;
                at=comma+1;}
            c.characterRetryS=waits;}
        if(values.count("skeleton_backend")){c.skeletonBackend=text("skeleton_backend");
#ifndef MUTANT_CONFIG_CHARACTER_RANGE
            if(c.skeletonBackend!="auto"&&c.skeletonBackend!="handlers"&&c.skeletonBackend!="animate")throw std::runtime_error("skeleton_backend must be auto, handlers or animate");
#endif
        }
    }
    c.partnerPoses=boolean("partner_poses",true);
    c.partnerAnimation=boolean("partner_animation",true);
    c.partnerSkeleton=boolean("partner_skeleton",true);
    c.skeletonLog=boolean("skeleton_log",false);
    if(values.count("animpose_slots")){auto n=number("animpose_slots");if(n<1||n>512)throw std::runtime_error("animpose_slots must be 1..512");c.animposeSlots=unsigned(n);}
    if(values.count("partner_skeleton")&&c.partnerSkeleton&&!c.partnerAnimation)throw std::runtime_error("partner_skeleton requires partner_animation (the pose goes in the animation sample)");
#ifndef MUTANT_CONFIG_PARTNER_SKELETON
    if(!c.partnerAnimation)c.partnerSkeleton=false;   // the default follows partner_animation
#endif
    c.recordAnimation=boolean("record_animation",false);
    if(values.count("own_keys"))c.ownKeys=text("own_keys");
    if(values.count("passenger_key")){auto k=number("passenger_key");if(k>0xfe)throw std::runtime_error("passenger_key must be a virtual-key code 0..254 (0: off)");c.passengerKey=unsigned(k);}
    if(values.count("route_record_key")){auto k=number("route_record_key");if(k>0xfe)throw std::runtime_error("route_record_key must be a virtual-key code 0..254 (0: off)");c.routeRecordKey=unsigned(k);}
#ifndef MUTANT_DIAG_KEY
    if(c.passengerKey==0x71||c.routeRecordKey==0x71)throw std::runtime_error("F2 is reserved for the bug marker");
#endif
    if(c.routeRecordKey&&c.routeRecordKey==c.passengerKey)throw std::runtime_error("route_record_key is another co-op key (passenger_key)");
    // A route challenge (docs/ROUTES.md): a string the launcher wrote, in its own form here ("DSR1-" and the base32
    // alphabet in groups); the mod decodes it whole when it starts (route.h) and refuses to start with the reason.
    if(values.count("route")){
        c.route=text("route");
#ifndef MUTANT_CONFIG_ROUTE
        if(c.route.size()<10||c.route.size()>RouteMax||c.route.compare(0,5,"DSR1-")!=0||c.route.find_first_not_of("0123456789ABCDEFGHJKMNPQRSTVWXYZ-",5)!=std::string::npos)
            throw std::runtime_error("route must be a challenge string (DSR1-...)");
#endif
        if(c.provider!="game")throw std::runtime_error("route requires the game provider");
    }
    c.partnerTag=boolean("partner_tag",false);
    if(values.count("partner_shout_voice")){auto k=number("partner_shout_voice");if(k>15)throw std::runtime_error("partner_shout_voice must be 0..15");c.partnerShoutVoice=unsigned(k);}   // the group shout's container; the key keeps its old name
    c.helpPage=boolean("help_page",false);
    if(c.helpPage&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("help_page requires the game provider and game_thread");
    // The debug menu (debugmenu.h, F7): off unless asked for (test mode opens it too); where the game thread runs.
#ifndef MUTANT_DEBUGMENU_DEFAULT_ON
    c.debugMenu=boolean("debug_menu",false);
#else
    c.debugMenu=boolean("debug_menu",true);
#endif
    if(c.debugMenu&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("debug_menu requires the game provider and game_thread");
    c.serverInfo=boolean("server_info",false);
    if(c.serverInfo&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("server_info requires the game provider and game_thread");
    // The spawn mode (the Strandbox, a job): every spawnable kind's files loaded at its start and held until it ends;
    // spawn_pool / spawn_boss_pool: the pools they are made with (a human kind's unit; a catcher arena).
    c.spawnPreload=boolean("spawn_preload",true);
    if(values.count("spawn_pool")){auto k=number("spawn_pool");if(k<1||k>512)throw std::runtime_error("spawn_pool must be 1..512");c.spawnPool=unsigned(k);}
    if(values.count("spawn_boss_pool")){auto k=number("spawn_boss_pool");if(k<1||k>64)throw std::runtime_error("spawn_boss_pool must be 1..64");c.spawnBossPool=unsigned(k);}
    if(values.count("mule_actor_pool")){auto k=number("mule_actor_pool");if(k<256||k>8192)throw std::runtime_error("mule_actor_pool must be 256..8192");c.muleActorPool=unsigned(k);}
#ifndef MUTANT_CONFIG_MARKER
    if(c.partnerTag&&!c.puppetProbe)throw std::runtime_error("partner_tag requires puppet_probe");
#endif
    if(values.count("online_server")){
        c.onlineServer=text("online_server");
        if(c.provider!="game"||!c.gameThread)throw std::runtime_error("online_server requires the game provider and game_thread");
        if(!onlineAddress(c.onlineServer,c.serverAddress))throw std::runtime_error("online_server must be http://ADDRESS:PORT/path on loopback or at the listed server");
    }
    // What the game is told about this player's builds on that server: read with the notice token the launcher took.
    c.travel=boolean("travel",false);
    c.strandNotices=boolean("strand_notices",false);
    // Offering the existing strand (offer_strand.h): the server's word for his older strand is read with the same token.
    c.offerStrand=boolean("offer_strand",false);
    if(values.count("strand_token"))c.strandToken=text("strand_token");
    const bool tokenText=!c.strandToken.empty()&&c.strandToken.size()<=32&&c.strandToken.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==std::string::npos;
#ifndef MUTANT_CONFIG_STRAND
    if(c.strandNotices&&(c.onlineServer.empty()||!serverApiBase(c.onlineServer)))throw std::runtime_error("strand_notices requires online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds)");
    if(c.strandNotices&&!tokenText)throw std::runtime_error("strand_notices requires strand_token (letters and digits, at most 32)");
    if(c.travel&&!tokenText)throw std::runtime_error("travel requires strand_token");
    if(!c.travel&&!c.strandNotices&&!c.offerStrand&&!boolean("chat",false)&&!boolean("player_map",false)&&!values.count("server_world")&&!boolean("lost_cargo_notices",false)&&!boolean("group_footpaths",false)&&!boolean("group_markers",false)&&!boolean("player_stats",false)&&!boolean("group_voidouts",false)&&!boolean("group_ziplines",false)&&!boolean("group_roster",false)&&!boolean("player_colours",false)&&!boolean("title_flow",false)&&values.count("strand_token"))throw std::runtime_error("strand_token requires strand_notices, offer_strand, chat, player_map, server_world, lost_cargo_notices, group_footpaths, group_markers, player_stats, travel, group_voidouts, group_ziplines, group_roster, player_colours or title_flow");
#endif
    // Lost cargo notices (lostcargo.h): his lost cargo other players delivered, read with the same token.
    c.lostCargoNotices=boolean("lost_cargo_notices",false);
#ifndef MUTANT_CONFIG_LOST_CARGO
    if(c.lostCargoNotices&&(c.onlineServer.empty()||!serverApiBase(c.onlineServer)||!tokenText))throw std::runtime_error("lost_cargo_notices requires online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds) and strand_token");
#endif
    c.powers=boolean("powers",false);
    if(c.powers&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("powers requires the game provider and game_thread");
    c.freeBuild=boolean("free_build",false);
    if(c.freeBuild&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("free_build requires the game provider and game_thread");
    // The other players on the map: the same server and the same token.
    c.playerMap=boolean("player_map",false);
    c.playerHud=boolean("player_hud",false);
    if(c.playerHud&&!c.playerMap)throw std::runtime_error("player_hud requires player_map");
#ifndef MUTANT_CONFIG_MAP
    if(c.playerMap&&(c.onlineServer.empty()||!serverApiBase(c.onlineServer)||!tokenText))throw std::runtime_error("player_map requires online_server and strand_token");
    if(c.playerMap&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("player_map requires the game provider and game_thread");
#endif
    // Map markers shared (groupmarkers.h): the same server and token, in group play only.
    c.groupMarkers=boolean("group_markers",false);
#ifndef MUTANT_CONFIG_GROUP_MARKERS
    if(c.groupMarkers&&(c.onlineServer.empty()||!serverApiBase(c.onlineServer)||!tokenText||c.provider!="game"||!c.gameThread))
        throw std::runtime_error("group_markers requires online_server, strand_token, the game provider and game_thread");
#endif
    // Text chat: the same server and the same token.
    // A world that is the server's: its id, which is the key of the object ids it gives (serverworld.h).
    if(values.count("server_world")){
        c.serverWorld=text("server_world");
#ifndef MUTANT_CONFIG_SERVER_WORLD
        if(c.serverWorld.size()<4||c.serverWorld.size()>32||c.serverWorld.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=std::string::npos)throw std::runtime_error("server_world is the server's id: 4 to 32 letters and digits");
        if(c.onlineServer.empty()||!serverApiBase(c.onlineServer)||!tokenText)throw std::runtime_error("server_world requires online_server and strand_token");
        if(c.provider!="game"||!c.gameThread)throw std::runtime_error("server_world requires the game provider and game_thread");
#endif
    }
    c.chat=boolean("chat",false);
#ifndef MUTANT_CONFIG_CHAT
    if(c.chat&&(c.onlineServer.empty()||!serverApiBase(c.onlineServer)||!tokenText))throw std::runtime_error("chat requires online_server and strand_token");
    if(c.chat&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("chat requires the game provider and game_thread");
#endif
    // Player statistics (playerstats.h, ../world/README.md "Player statistics"): P reads the server's leaderboards with the
    // same token, and the broadcast relay gets this porter's place twice a second while nobody is near (distance, time).
    c.playerStats=boolean("player_stats",false);
#ifndef MUTANT_CONFIG_PLAYER_STATS
    if(c.playerStats&&(c.onlineServer.empty()||!serverApiBase(c.onlineServer)||!tokenText))throw std::runtime_error("player_stats requires online_server and strand_token");
#endif
    c.quickChat=boolean("quick_chat",false);
#ifndef MUTANT_CONFIG_QUICK_CHAT
    if(c.quickChat&&!c.chat)throw std::runtime_error("quick_chat requires chat");
#endif
#ifndef MUTANT_CONFIG_OFFER
    if(c.offerStrand&&(c.onlineServer.empty()||!serverApiBase(c.onlineServer)))throw std::runtime_error("offer_strand requires online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds)");
    if(c.offerStrand&&!tokenText)throw std::runtime_error("offer_strand requires strand_token (letters and digits, at most 32)");
#endif
    // Received structures built (received.h): only what the game is handed by the server it signs in to here.
    c.buildReceived=boolean("build_received",false);
#ifndef MUTANT_CONFIG_RECEIVED
    if(c.buildReceived&&c.onlineServer.empty())throw std::runtime_error("build_received requires online_server");
    c.groupEnemies=boolean("group_enemies",false);
#ifndef MUTANT_CONFIG_GROUP_ENEMIES
    if(c.groupEnemies&&(c.onlineServer.empty()||c.strandToken.empty()||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_enemies requires online_server, strand_token, game_thread and puppet_probe");
#endif
    c.groupVoidouts=boolean("group_voidouts",false);
#ifndef MUTANT_CONFIG_GROUP_VOIDOUTS
    if(c.groupVoidouts&&(c.onlineServer.empty()||!serverApiBase(c.onlineServer)||!tokenText||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_voidouts requires online_server, strand_token, game_thread and puppet_probe");
#endif
    c.groupReplays=boolean("group_replays",false);
#ifndef MUTANT_CONFIG_GROUP_REPLAYS
    if(c.groupReplays&&!c.groupEnemies)throw std::runtime_error("group_replays requires group_enemies (the server's world events)");
#endif
    c.groupFootpaths=boolean("group_footpaths",false);
#ifndef MUTANT_CONFIG_GROUP_FOOTPATHS
    if(c.groupFootpaths&&(c.onlineServer.empty()||!serverApiBase(c.onlineServer)||!tokenText||!c.gameThread))
        throw std::runtime_error("group_footpaths requires online_server, strand_token and game_thread");
#endif
    c.groupRoads=boolean("group_roads",false);
#ifndef MUTANT_CONFIG_GROUP_ROADS
    if(c.groupRoads&&(c.onlineServer.empty()||!c.gameThread))throw std::runtime_error("group_roads requires online_server and game_thread");
#endif
    // Materials and repairs on shared structures (groupsupply.h): group play with the notice token (the world events).
    c.groupMaterials=boolean("group_materials",false);
#ifndef MUTANT_CONFIG_GROUP_MATERIALS
    if(c.groupMaterials&&(c.onlineServer.empty()||c.strandToken.empty()||!c.gameThread))
        throw std::runtime_error("group_materials requires online_server, strand_token and game_thread");
#endif
    // Timefall wear kept in step on shared structures (groupwear.h): the same world events, one write on the game thread.
    c.groupWear=boolean("group_wear",false);
#ifndef MUTANT_CONFIG_GROUP_WEAR
    if(c.groupWear&&(c.onlineServer.empty()||c.strandToken.empty()||!c.gameThread))
        throw std::runtime_error("group_wear requires online_server, strand_token and game_thread");
#endif
    // Signs other players put up, at once (groupsigns.h): the server's reads need the notice token, the game's sign
    // routines the game thread.
    c.groupSigns=boolean("group_signs",false);
#ifndef MUTANT_CONFIG_SIGNS
    if(c.groupSigns&&(c.onlineServer.empty()||c.strandToken.empty()||!c.gameThread))
        throw std::runtime_error("group_signs requires online_server, strand_token and game_thread");
#endif
    // A zipline network across players (ziplines.h): the others' ziplines are built here (build_received), the links
    // are checked and repaired on the game thread, and this player's zipline levels are said with the notice token.
    c.groupZiplines=boolean("group_ziplines",false);
#ifndef MUTANT_CONFIG_GROUP_ZIPLINES
    if(c.groupZiplines&&(!c.buildReceived||c.strandToken.empty()||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_ziplines requires build_received, strand_token, game_thread and puppet_probe");
#endif
    // Retired in 0.3.5, accepted and ignored so that an older config still loads: group_cargo (the crate sharing through the removed
    // `/coop/cargo`) and story_take_cases, story_last_case, story_delivered_cargo (the story cargo choices of the old transport). The case
    // ledger keeps each case as one object; the values are only checked for their type.
    (void)boolean("group_cargo",false);
    for(auto key:{"story_take_cases","story_last_case","story_delivered_cargo"})if(values.count(key))(void)text(key);
    // The case ledger (caseledger.h): cargo and story cargo set down, picked up and delivered through `/coop/cases`. On by default
    // in group play (an online server, the notice token, the game thread and the puppet probe); `"case_ledger":false` is
    // the kill switch. An explicit true without those is refused; a config that lacks them just runs without the ledger.
    {const bool group=!c.onlineServer.empty()&&!c.strandToken.empty()&&c.gameThread&&c.puppetProbe;
#ifdef MUTANT_CONFIG_CASE_LEDGER_OFF
     c.caseLedger=group&&boolean("case_ledger",false);   // mutant: not on by default
#elif defined(MUTANT_CONFIG_CASE_LEDGER_KILL)
     c.caseLedger=group&&(boolean("case_ledger",true),true);   // mutant: "case_ledger":false does not switch it off
#elif defined(MUTANT_CONFIG_CASE_LEDGER_ANYWHERE)
     c.caseLedger=boolean("case_ledger",true);   // mutant: on without group play
#else
     c.caseLedger=group&&boolean("case_ledger",true);
#endif
#ifndef MUTANT_CONFIG_CASE_LEDGER_REFUSE
     if(!group&&boolean("case_ledger",false))
         throw std::runtime_error("case_ledger requires online_server, strand_token, game_thread and puppet_probe");
#endif
    }
    // Story case markers (casemarkers.h): on with the ledger (group play) unless `"case_markers":false`; needs the ledger.
    c.caseMarkers=boolean("case_markers",c.caseLedger);
    if(c.caseMarkers&&!c.caseLedger)throw std::runtime_error("case_markers requires case_ledger");
    // Generated lost cargo shared through the ledger (worldgen.h, caseledger.h `g` cases): on with the ledger, `"share_world_cargo":false` keeps
    // each game's own; an explicit true without the ledger is refused.
#ifdef MUTANT_CONFIG_WORLD_CARGO_OFF
    c.shareWorldCargo=boolean("share_world_cargo",false);   // mutant: not on by default
#else
    c.shareWorldCargo=boolean("share_world_cargo",c.caseLedger);
#endif
#ifndef MUTANT_CONFIG_WORLD_CARGO_ANYWHERE
    if(c.shareWorldCargo&&!c.caseLedger)throw std::runtime_error("share_world_cargo requires case_ledger");
#endif
    // Vehicles left for the others (parked.h): group play with the notice token only.
    c.parkedVehicles=boolean("parked_vehicles",false);
#ifndef MUTANT_CONFIG_PARKED_VEHICLES
    if(c.parkedVehicles&&(c.onlineServer.empty()||c.strandToken.empty()||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("parked_vehicles requires online_server, strand_token, game_thread and puppet_probe");
#endif
    // Orders taken together (grouporders.h): group play with the notice token only.
    c.groupBoard=boolean("group_board",false);
#ifndef MUTANT_CONFIG_GROUP_BOARD
    if(c.groupBoard&&(c.onlineServer.empty()||c.strandToken.empty()||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_board requires online_server, strand_token, game_thread and puppet_probe");
#endif
    c.groupOrders=boolean("group_orders",false);
    // Split story cargo follows the orders taken together: with the case ledger on (its story units need it) and group_orders on it is
    // on unless "share_story_cases":false; without them it stays an opt-in.
    
#ifdef MUTANT_CONFIG_STORY_CASES_DEFAULT
    c.shareStoryCases=boolean("share_story_cases",false);
#else
    c.shareStoryCases=boolean("share_story_cases",c.caseLedger&&c.groupOrders);
#endif
    if(values.count("story_finish"))c.storyFinish=text("story_finish");
#ifdef MUTANT_CONFIG_STORY_HOST
    if(c.storyFinish=="host")throw std::runtime_error("unsupported finish style");
#endif
#ifndef MUTANT_CONFIG_STORY_FINISH
    if(c.storyFinish!="each"&&c.storyFinish!="together"&&c.storyFinish!="host"&&c.storyFinish!="one")throw std::runtime_error("story_finish must be each, together, host or one");
    c.storyFinishMyself=boolean("story_finish_myself",false);
#endif
    if(values.count("story_lead"))c.storyLead=text("story_lead");
#ifndef MUTANT_CONFIG_STORY_LEAD
    if(c.storyLead!="each"&&c.storyLead!="one")throw std::runtime_error("story_lead must be each or one");
#endif
    // The questions to the group (early finish) as dialogs of the game's own (storydialog.h): on with the split story cargo, off with "story_dialogs":false.
#ifdef MUTANT_CONFIG_STORY_DIALOGS
    c.storyDialogs=boolean("story_dialogs",false);
#else
    c.storyDialogs=boolean("story_dialogs",c.shareStoryCases);
#endif
    if(c.storyDialogs&&values.count("story_dialogs")&&!c.shareStoryCases)throw std::runtime_error("story_dialogs requires share_story_cases");
    if(values.count("story_early_finish"))c.storyEarlyFinish=text("story_early_finish");
#ifndef MUTANT_CONFIG_STORY_EARLY
    if(c.storyEarlyFinish!="allow"&&c.storyEarlyFinish!="ask"&&c.storyEarlyFinish!="all")throw std::runtime_error("story_early_finish must be allow, ask or all");
#endif
#ifndef MUTANT_CONFIG_STORY_CASE_OPTIONS
    for(auto key:{"story_finish","story_early_finish"})if(values.count(key)&&!c.shareStoryCases)
        throw std::runtime_error(std::string(key)+" requires share_story_cases");
#endif
#ifndef MUTANT_CONFIG_STORY_CASES
    if(c.shareStoryCases&&!c.groupOrders)throw std::runtime_error("share_story_cases requires group_orders");
#endif
    // What a player who knows the game goes through again and again (flow.h): his own, alone or with others.
    c.skipBtCamera=boolean("skip_bt_camera",false);c.hideTips=boolean("hide_tips",false);c.skipResults=boolean("skip_results",false);c.skipLoadingWait=boolean("skip_loading_wait",false);
    if(values.count("skip_scenes"))c.skipScenes=text("skip_scenes");
    if(values.count("cargo_labels"))c.cargoLabels=text("cargo_labels");
    if(c.cargoLabels!="all"&&c.cargoLabels!="few"&&c.cargoLabels!="none")throw std::runtime_error("cargo_labels must be all, few or none");
    if(c.skipScenes!="off"&&c.skipScenes!="repeated"&&c.skipScenes!="all")throw std::runtime_error("skip_scenes must be off, repeated or all");
    // Shared cutscenes with a vote to skip (cutscenevote.h): group play with the notice token only.
    if(values.count("cutscene_skip"))c.cutsceneSkip=text("cutscene_skip");
#ifndef MUTANT_CONFIG_CUTSCENE_SKIP
    if(c.cutsceneSkip!="each"&&c.cutsceneSkip!="majority"&&c.cutsceneSkip!="all"&&c.cutsceneSkip!="host")throw std::runtime_error("cutscene_skip must be each, majority, all or host");
#endif
    if(values.count("cutscene_vote_seconds")){auto n=number("cutscene_vote_seconds");
#ifndef MUTANT_CONFIG_CUTSCENE_SECONDS
        if(n<10||n>120)throw std::runtime_error("cutscene_vote_seconds must be 10 to 120");
#endif
        c.cutsceneVoteSeconds=unsigned(n);}
    if(values.count("cutscene_window_seconds")){auto n=number("cutscene_window_seconds");
#ifndef MUTANT_CONFIG_CUTSCENE_WINDOW
        if(n<10||n>600)throw std::runtime_error("cutscene_window_seconds must be 10 to 600");
#endif
        c.cutsceneWindowSeconds=unsigned(n);}
    c.cutsceneTogether=boolean("cutscene_together",false);
    c.cutsceneState=boolean("cutscene_state",true);   // on: read-only (cutstate.h), used with the server
    c.cutsceneMoveGround=boolean("cutscene_move_ground",true);c.cutsceneMoveUndo=boolean("cutscene_move_undo",true);   // the move of a cutscene follow: the game's ground placement; the retry and the undo (cutmove.h)
#ifdef MUTANT_CONFIG_CUTSCENE_MOVE
    c.cutsceneMoveUndo=false;c.cutsceneMoveGround=false;   // MUTANT: the safety net off by default
#endif
    c.cutsceneFollow=boolean("cutscene_follow",true); // on: story cutscenes started together (cutfollow.h), used with the server and cutscene_state
    // How the others' cutscenes are watched (cutwatch.h): off, near (within cutscene_watch_metres) or anywhere; the least length (seconds) of
    // a cutscene that moves anyone. cutscene_follow stays the master switch.
    if(values.count("cutscene_watch"))c.cutsceneWatch=text("cutscene_watch");
#ifndef MUTANT_CONFIG_CUTSCENE_WATCH
    if(c.cutsceneWatch!="off"&&c.cutsceneWatch!="near"&&c.cutsceneWatch!="anywhere")throw std::runtime_error("cutscene_watch must be off, near or anywhere");
#endif
    if(values.count("cutscene_watch_metres")){auto n=number("cutscene_watch_metres");
#ifndef MUTANT_CONFIG_CUTSCENE_WATCH_RANGE
        if(n>100000)throw std::runtime_error("cutscene_watch_metres must be 0 to 100000 (0: no limit)");
#endif
        c.cutsceneWatchMetres=unsigned(n);}
    if(values.count("cutscene_short_seconds")){auto n=number("cutscene_short_seconds");
#ifndef MUTANT_CONFIG_CUTSCENE_WATCH_RANGE
        if(n>600)throw std::runtime_error("cutscene_short_seconds must be 0 to 600 (0: off)");
#endif
        c.cutsceneShortSeconds=unsigned(n);}
    c.storySteps=boolean("story_steps",true);         // on: the mission steps said to the server, record only (missionsteps.h)
    c.storyFacts=boolean("story_facts",true);          // on: the story facts kept in step through the server (storyfacts.h): this game's changes said, the group's read and counted
#ifdef MUTANT_CONFIG_STORY_FACTS_APPLY
    c.storyFactsApply=boolean("story_facts_apply",false);   // mutant: the writes stay off by default
#else
    c.storyFactsApply=boolean("story_facts_apply",c.storyFacts);   // the writes of that: on with the mirror, proven live 2026-12-16 (docs/reference/features/story-facts.md)
#endif
    if(c.storyFactsApply&&!c.storyFacts)throw std::runtime_error("story_facts_apply requires story_facts");
    c.orderGate=boolean("order_gate",true);                // on: the server decides who leads a main or sub order in a shared story (ordergate.h): claims said, the group's read
    c.orderGateApply=boolean("order_gate_apply",false);    // the detours of the order start and success that hold the others back; off until a live run proves them
    if(c.orderGateApply&&!c.orderGate)throw std::runtime_error("order_gate_apply requires order_gate");
    if(values.count("order_gate_wide_s")){auto n=number("order_gate_wide_s");if(n>300)throw std::runtime_error("order_gate_wide_s must be 0 to 300");c.orderGateWideSeconds=unsigned(n);}
#ifndef MUTANT_CONFIG_LOGIN_TICKET_OFF
    c.loginTicketGuard=boolean("login_ticket_guard",true);   // on by default: a game alone on its Steam account is never affected (loginticket.h)
#else
    c.loginTicketGuard=boolean("login_ticket_guard",false);
#endif
    c.storyShared=boolean("story_shared",false);          // the launcher says it in a group whose players play one shared story (storymode.h)
    c.orderHide=boolean("order_hide",true);                // on: the cuff's order list follows the group (orderhide.h)
    c.orderHideApply=boolean("order_hide_apply",false);    // the game's own setter calls of that; off until a live run proves them
    if(c.orderHideApply&&!c.orderHide)throw std::runtime_error("order_hide_apply requires order_hide");
    c.settingMatch=boolean("setting_match",true);          // on: the difficulty said to the group and a warning when it differs, never a refusal (settingsmatch.h)
    c.subtitleRelay=boolean("subtitle_relay",true);        // on: the subtitles this game shows are said to the group (subrelay.h)
#ifdef MUTANT_CONFIG_SUBTITLE_RELAY_APPLY
    c.subtitleRelayApply=boolean("subtitle_relay_apply",false);   // mutant: the others' lines stay unshown by default
#else
    c.subtitleRelayApply=boolean("subtitle_relay_apply",c.subtitleRelay);   // the others' lines shown through the game's own request; on with the relay, proven live 2026-12-16
#endif
    if(c.subtitleRelayApply&&!c.subtitleRelay)throw std::runtime_error("subtitle_relay_apply requires subtitle_relay");
    if(values.count("auto_load"))c.autoLoad=text("auto_load");   // "TYPE INDEX": the title load of that save slot at the title (titleflow.h); empty: off
    c.skipLogos=boolean("skip_logos",false);               // the boot logos skipped (titleflow.h); for test copies
    if(c.skipLogos&&!c.gameThread)throw std::runtime_error("skip_logos requires game_thread");
    // B9 shared-story title flow (synchronized New Game & Continue/Load gating; titleflow.h): on by default in a group that
    // plays one shared story (the launcher's story_shared) where its needs hold (owner 2026-12-16); "title_flow":false keeps it out.
    // A solo game or a group of own stories has no story_shared, so its title is untouched.
#ifndef MUTANT_CONFIG_TITLE_FLOW_DEFAULT
    c.titleFlow=boolean("title_flow",c.storyShared&&c.gameThread&&!c.onlineServer.empty()&&serverApiBase(c.onlineServer)&&tokenText);
#else
    c.titleFlow=boolean("title_flow",false);
#endif
#ifndef MUTANT_CONFIG_TITLE_FLOW
    // The group events courier needs the server's API base and a well-formed notice token, not just a non-empty string.
    if(c.titleFlow&&(!c.gameThread||c.onlineServer.empty()||!serverApiBase(c.onlineServer)||!tokenText))
        throw std::runtime_error("title_flow requires game_thread, online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds) and strand_token (letters and digits, at most 32)");
#endif
#ifdef MUTANT_CONFIG_TITLE_FLOW_APPLY_DEFAULT
    c.titleFlowApply=boolean("title_flow_apply",false);    // mutant: the gate stays off with title_flow
#else
    c.titleFlowApply=boolean("title_flow_apply",c.titleFlow);   // native title-load Continue/Load gate detour and synchronized apply; on with title_flow (proven live 2026-12-11, 2026-12-16)
#endif
#ifndef MUTANT_CONFIG_TITLE_FLOW_APPLY
    if(c.titleFlowApply&&!c.titleFlow)throw std::runtime_error("title_flow_apply requires title_flow");
#endif
    c.titleFlowNewGameLab=boolean("title_flow_newgame_lab",false);   // explicit disposable lab opt-in for the synchronized New Game launch adapter; automatic invocation stays off
#ifndef MUTANT_CONFIG_TITLE_FLOW_NEWGAME_LAB
    if(c.titleFlowNewGameLab&&(!c.titleFlow||!c.titleFlowApply))throw std::runtime_error("title_flow_newgame_lab requires title_flow and title_flow_apply");
#endif
#if defined(COOP_RELEASE) && !defined(MUTANT_CONFIG_TITLE_FLOW_NEWGAME_RELEASE)
    if(c.titleFlowNewGameLab)throw std::runtime_error("title_flow_newgame_lab is refused in release builds (disposable lab only)");
#endif
    if(values.count("title_flow_session")){
        c.titleFlowSession=text("title_flow_session");
#ifndef MUTANT_CONFIG_TITLE_FLOW_SESSION
        if(c.titleFlowSession.size()>64)throw std::runtime_error("title_flow_session must be at most 64 bytes");
        for(unsigned char ch:c.titleFlowSession)if(ch<0x20||ch>=0x7f)throw std::runtime_error("title_flow_session must be printable ASCII");
#endif
    }
    c.storyTimers=boolean("story_timers",true);       // on: the mission event timers kept in step (ordertimers.h), used with the server and the group orders
#ifndef MUTANT_CONFIG_STORY_TIMERS
    for(auto key:{"cutscene_state","story_timers","cutscene_follow","story_steps","story_facts","order_gate","order_hide","setting_match","subtitle_relay"})
        if(values.count(key)&&boolean(key,true)&&(c.onlineServer.empty()||c.strandToken.empty()))
            throw std::runtime_error(std::string(key)+" requires online_server and strand_token");
#endif
#ifndef MUTANT_CONFIG_CUTSCENE_GROUP
    for(auto key:{"cutscene_skip","cutscene_vote_seconds","cutscene_window_seconds","cutscene_together","cutscene_watch","cutscene_watch_metres","cutscene_short_seconds"})
        if(values.count(key)&&(c.onlineServer.empty()||c.strandToken.empty()))
            throw std::runtime_error(std::string(key)+" requires online_server and strand_token");
#endif
#ifndef MUTANT_CONFIG_GROUP_ORDERS
    if(c.groupOrders&&(c.onlineServer.empty()||c.strandToken.empty()||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_orders requires online_server, strand_token, game_thread and puppet_probe");
#endif
#endif
    // Builder names and likes on received structures (structure_social.h): only where they are built at once.
    c.buildSocial=boolean("build_social",false);
#ifndef MUTANT_CONFIG_BUILD_SOCIAL
    if(c.buildSocial&&(!c.buildReceived||!c.gameThread))throw std::runtime_error("build_social requires build_received and game_thread");
#endif
    if(values.count("others")){
        auto n=number("others");
#ifndef MUTANT_CONFIG_OTHERS
        if(n>OthersMax)throw std::runtime_error("others must be 0..32");
        if(n&&!c.puppetProbe)throw std::runtime_error("others requires puppet_probe");
#endif
        c.others=unsigned(n);
    }
    c.othersVehicles=boolean("others_vehicles",false);
    c.othersCarts=boolean("others_carts",false);
    c.othersDeathPose=boolean("others_death_pose",false);
    c.othersSound=boolean("others_sound",true);
    c.othersSoundApply=boolean("others_sound_apply",false);
    c.othersVoice=boolean("others_voice",true);
    c.othersVoiceApply=boolean("others_voice_apply",false);
#ifndef MUTANT_CONFIG_OTHERS_CARTS
    if(c.othersCarts&&(!c.puppetProbe||c.others==0))throw std::runtime_error("others_carts requires puppet_probe, others");
#endif
#ifndef MUTANT_CONFIG_OTHERS_VEHICLES
    if(c.othersVehicles&&(!c.puppetProbe||c.others==0))throw std::runtime_error("others_vehicles requires puppet_probe, others");
#endif
    c.riderPose=boolean("rider_pose",false);
    c.vehiclePush=boolean("vehicle_push",false);
    c.othersCollision=boolean("others_collision",false);
    c.rideCamera=boolean("ride_camera",false);
    c.saveGuard=boolean("save_guard",false);
#ifndef MUTANT_CONFIG_OTHERS_COLLISION
    if(c.othersCollision&&(!c.puppetProbe||c.others==0))throw std::runtime_error("others_collision requires puppet_probe, others");
#endif
#ifndef MUTANT_CONFIG_RIDE_CAMERA
    if(c.rideCamera&&(!c.passengerKey||!c.othersVehicles))throw std::runtime_error("ride_camera requires passenger_key and others_vehicles");
#endif
#ifndef MUTANT_CONFIG_SAVE_GUARD
    if(c.saveGuard&&(!c.passengerKey||!c.othersVehicles))throw std::runtime_error("save_guard requires passenger_key and others_vehicles");
#endif
    c.vehicleDrive=boolean("vehicle_drive",true);          // on by default; inert without vehicle_drive_apply (a dry run that counts what a follower would do)
    c.vehicleDriveApply=boolean("vehicle_drive_apply",false);
#ifndef MUTANT_CONFIG_VEHICLE_DRIVE_APPLY
    if(c.vehicleDriveApply&&(!c.vehicleDrive||!c.othersVehicles||!c.parkedVehicles))throw std::runtime_error("vehicle_drive_apply requires vehicle_drive, others_vehicles and parked_vehicles");
#endif
#ifndef MUTANT_CONFIG_RIDER_POSE
    if(c.riderPose&&(!c.passengerKey||!c.othersVehicles))throw std::runtime_error("rider_pose requires passenger_key and others_vehicles");
#endif
#ifndef MUTANT_CONFIG_VEHICLE_PUSH
    if(c.vehiclePush&&!c.othersVehicles)throw std::runtime_error("vehicle_push requires others_vehicles");
#endif
#ifndef MUTANT_CONFIG_OTHERS_DEATH_POSE
    if(c.othersDeathPose&&(!c.puppetProbe||c.others==0))throw std::runtime_error("others_death_pose requires puppet_probe, others");
#endif
    // The relay other players are reached through (core/relay.h, the players' own server): numeric IPv4 and port, on
    // loopback or at the listed `server`, like online_server; with it go the group's key and
    // this player's id there.
    if(values.count("relay")){
        c.relay=text("relay");auto colon=c.relay.rfind(':');uint32_t address=0;unsigned long port=0;
        bool ok=colon!=std::string::npos&&colon+1<c.relay.size()&&c.relay.size()-colon-1<=5&&c.relay.find_first_not_of("0123456789",colon+1)==std::string::npos;
        if(ok){port=std::stoul(c.relay.substr(colon+1));unsigned parts=0,value=0,digits=0;
            for(size_t k=0;k<=colon&&ok;++k){char ch=k<colon?c.relay[k]:'.';
                if(ch>='0'&&ch<='9'){value=value*10+unsigned(ch-'0');if(++digits>3||value>255)ok=false;}
                else if(ch=='.'&&digits){address=(address<<8)|value;++parts;value=digits=0;}else ok=false;}
            ok=ok&&parts==4&&port>=1&&port<=65535;}
#ifndef MUTANT_CONFIG_RELAY_ADDRESS
        bool listed=(address>>24)==127;
#ifndef MUTANT_CONFIG_SERVER_ANY
        listed=listed||(c.serverAddress&&address==c.serverAddress);
#else
        listed=listed||c.serverAddress;
#endif
        if(!ok||!listed)throw std::runtime_error("relay must be ADDRESS:PORT (numeric IPv4) on loopback or at the listed server");
#endif
        c.relayAddress=address;c.relayPort=uint16_t(port);
        c.relayKey=values.count("relay_key")?text("relay_key"):std::string();c.playerId=values.count("player_id")?number("player_id"):0;
#ifndef MUTANT_CONFIG_RELAY_NEEDS
        if(!c.others)throw std::runtime_error("relay requires others");
        if(!c.playerId)throw std::runtime_error("relay requires a nonzero player_id");
        if(c.relayKey.empty()||c.relayKey.size()>32||c.relayKey.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")!=std::string::npos)
            throw std::runtime_error("relay requires relay_key (letters, digits, - and _, at most 32)");
#endif
        // Every player publishes one update and the server copies it to those near: the only mode. "pairs" (one presence-core
        // session per pair of players) was removed in 0.3.5; an old config that says "broadcast" still loads.
        if(values.count("relay_mode")){
            auto mode=text("relay_mode");
#ifndef MUTANT_CONFIG_RELAY_MODE
            if(mode!="broadcast")throw std::runtime_error(mode=="pairs"?"relay_mode pairs was removed in 0.3.5: use broadcast (or leave relay_mode out)":"relay_mode must be broadcast");
#endif
        }
        // Who this player sees of the players near (the broadcast HELLO carries it; the server's record of his choice,
        // set through the launcher, comes first): everyone (the default), friends, nobody.
        if(values.count("show_others")){
            c.showOthers=text("show_others");
#ifndef MUTANT_CONFIG_SHOW_OTHERS
            if(c.showOthers!="everyone"&&c.showOthers!="friends"&&c.showOthers!="nobody")throw std::runtime_error("show_others must be everyone, friends or nobody");
#endif
            }
    } else if(values.count("relay_key")||values.count("player_id")||values.count("relay_mode")||values.count("show_others"))throw std::runtime_error("relay_key, relay_mode, show_others and player_id require relay");
    // Fights with visitors (fights.h): over the broadcast relay's fight channel, in the game thread, with the game's
    // own BT reads and catcher calls. On by default in group play where the mod can run them (the shared catchers of the
    // story and the BT areas ship on, owner 2026-12-16); "host_fights"/"join_fights": false keeps each out.
    {
#ifndef MUTANT_CONFIG_FIGHTS_DEFAULT
        const bool fightsCan=!c.relay.empty()&&c.provider=="game"&&c.gameThread;
#else
        const bool fightsCan=false;
#endif
        c.hostFights=boolean("host_fights",fightsCan);c.joinFights=boolean("join_fights",fightsCan);
    }
    c.fightHandoff=boolean("fight_handoff",false);
#ifndef MUTANT_CONFIG_FIGHT_HANDOFF
    if(c.fightHandoff&&!c.hostFights&&!c.joinFights)throw std::runtime_error("fight_handoff requires host_fights or join_fights");
#endif
// Pings and likes between players (grouppings.h): through the broadcast relay, on the game thread (a like is given
    // the game's way, the pings drawn on the HUD), only in group play with others shown.
#ifndef MUTANT_CONFIG_TRAVEL
    if(c.travel&&(!c.serverInfo||!c.puppetProbe||c.relay.empty()||!c.gameThread||c.provider!="game"||c.onlineServer.empty()||!serverApiBase(c.onlineServer)))throw std::runtime_error("travel requires group play, game_thread, game provider and online_server");
#endif
    // The world's MULEs under the authority and puppets scheme (worldmules.h): the world's enemies shared, and the relay's
    // broadcast mode with the others drawn (the poses go through the relay to the players near).
    c.groupEnemyAuthority=boolean("group_enemy_authority",false);
#ifndef MUTANT_CONFIG_GROUP_ENEMY_AUTHORITY
    if(c.groupEnemyAuthority&&(!c.groupEnemies||c.relay.empty()||c.others==0))
        throw std::runtime_error("group_enemy_authority requires group_enemies and others (group play)");
#endif
    c.groupEnemyPuppets=boolean("group_enemy_puppets",true);
    c.groupEnemyCampGate=boolean("group_enemy_camp_gate",true);
    c.groupEnemyRestrain=boolean("group_enemy_restrain",false);
    // A followed MULE shows its authority's life and stamina (enemyhit.h follow): on by default; it acts on the members the authority scheme runs (job traps with sync=authority, the world's camps with group_enemy_authority).
    c.groupEnemyVitals=boolean("group_enemy_vitals",true);
    // A gazer another player hurt loses the same share of life here (bts.h GazerHp): on by default, acts with group_enemies, needs no authority.
    c.groupGazerHealth=boolean("group_gazer_health",true);
    // A cleared area (the sphere a catcher fight leaves when it ends cleared) is shared through the server's world events
    // (groupcleared.h): on by default, acts only with group_enemies (the server channel) and in the group's one shared story (story_shared).
    c.groupCleared=boolean("group_cleared",true);
    // A followed copy kept 0.6 m off the local Sam (enemysep.h; Stranded Together's issue #30 rule). Off until a live measurement shows copies inside the player's body.
    c.enemySeparate=boolean("enemy_separate",false);
    if(c.enemySeparate&&!c.groupEnemyAuthority)throw std::runtime_error("enemy_separate requires group_enemy_authority");
    // The MULE DamageInfo -> OnHit apply (enemyhit_apply.h): on by default where it can run (proven live 2026-12-16: a relayed hit the
    // record queue left landed once through the game's own path). It runs on the game thread and only where this game holds the MULE,
    // so it follows the camps' authority and game_thread; asked for without them it is refused.
#ifndef MUTANT_CONFIG_NATIVE_DAMAGE_DEFAULT
    c.groupEnemyNativeDamage=boolean("group_enemy_native_damage",c.groupEnemyAuthority&&c.gameThread);
#else
    c.groupEnemyNativeDamage=boolean("group_enemy_native_damage",false);
#endif
#ifndef MUTANT_CONFIG_GROUP_ENEMY_NATIVE_DAMAGE
    if(c.groupEnemyNativeDamage&&(!c.groupEnemyAuthority||!c.gameThread))
        throw std::runtime_error("group_enemy_native_damage requires group_enemy_authority and game_thread");
#endif
    // A dead MULE's corpse (corpse.h): lying, carried or gone is shared through the `mule` world events (on by default; it acts only with
    // group_enemies). The hide of the copy another game has carried off or disposed of is a native call: group_corpse_apply, on by default (proven live 2026-12-16).
    c.groupCorpses=boolean("group_corpses",true);
#ifndef MUTANT_CONFIG_CORPSE_APPLY_DEFAULT
    c.groupCorpseApply=boolean("group_corpse_apply",true);
#else
    c.groupCorpseApply=boolean("group_corpse_apply",false);
#endif
    // A move of cargo into a MULE or a MULE post is refused while this game holds a MULE for another game (baggagegate.h). The game's
    // own check is detoured with group_baggage_gate_apply, on by default (proven live 2026-12-16).
    c.groupBaggageGate=boolean("group_baggage_gate",true);
#ifndef MUTANT_CONFIG_BAGGAGE_GATE_APPLY_DEFAULT
    c.groupBaggageGateApply=boolean("group_baggage_gate_apply",true);
#else
    c.groupBaggageGateApply=boolean("group_baggage_gate_apply",false);
#endif
    // Another player's BT hunt in this game (hunts.h). It travels with the enemies' message, which group_enemy_authority sends.
    c.groupBtHunts=boolean("group_bt_hunts",false);
    if(c.groupBtHunts&&!c.groupEnemyAuthority)throw std::runtime_error("group_bt_hunts requires group_enemy_authority");
    // The world's gazers under the same scheme (btworld.h): its own key, off by default (a hunt or grab with two Sams has not been run).
    c.groupGazerAuthority=boolean("group_gazer_authority",false);
#ifndef MUTANT_CONFIG_GROUP_GAZER_AUTHORITY
    if(c.groupGazerAuthority&&!c.groupEnemyAuthority)
        throw std::runtime_error("group_gazer_authority requires group_enemy_authority");
#endif
    // Enemies that perceive every Sam (perceive.h; D3 stage 1). group_enemy_perceive is the feature, on by default and inert without
    // group_enemy_authority; every write to the game (the stimuli, the two detours, the pick) waits behind its own key, off until
    // a live run proves it.
    c.groupEnemyPerceive=boolean("group_enemy_perceive",true);
    c.groupEnemyPerceiveApply=boolean("group_enemy_perceive_apply",false);
    c.groupEnemyPerceivePickApply=boolean("group_enemy_perceive_pick_apply",false);
#ifndef MUTANT_CONFIG_GROUP_ENEMY_PERCEIVE
    if(c.groupEnemyPerceiveApply&&(!c.groupEnemyPerceive||!c.groupEnemyAuthority))
        throw std::runtime_error("group_enemy_perceive_apply requires group_enemy_perceive and group_enemy_authority");
    if(c.groupEnemyPerceivePickApply&&!c.groupEnemyPerceiveApply)
        throw std::runtime_error("group_enemy_perceive_pick_apply requires group_enemy_perceive_apply");
#endif
    c.spectate=boolean("spectate",false);
#ifndef MUTANT_CONFIG_SPECTATE
    if(c.spectate&&(c.others==0||c.relay.empty()||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("spectate requires others, relay, game_thread and puppet_probe");
#endif
    c.groupPings=boolean("group_pings",false);
#ifndef MUTANT_CONFIG_GROUP_PINGS
    if(c.groupPings&&(c.relay.empty()||c.others==0||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_pings requires others, game_thread and puppet_probe");
#endif
    // Signals of the players near (groupsignals.h): read from the presence the broadcast relay already carries, told in
    // the game's info log, shown on the name tags, a voice line from a body with group_shout; only in group play.
    c.groupSignals=boolean("group_signals",false);c.groupShout=boolean("group_shout",false);
#ifndef MUTANT_CONFIG_GROUP_SIGNALS
    if(c.groupSignals&&(c.relay.empty()||c.others==0||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_signals requires others, game_thread and puppet_probe");
    if(c.groupShout&&!c.groupSignals)throw std::runtime_error("group_shout requires group_signals");
#endif
    // Cargo handed to another player (handover.h): the others shown over the broadcast relay say whom, the server
    // (with the notice token) decides each step, the game's own cargo calls run on the game thread.
    c.groupHandover=boolean("group_handover",false);
#ifndef MUTANT_HANDPROMPT_CONFIG
    c.handoverPrompt=boolean("handover_prompt",c.groupHandover);
#else
    c.handoverPrompt=false;
#endif
#ifndef MUTANT_CONFIG_GROUP_HANDOVER
    if(c.groupHandover&&(c.relay.empty()||c.others==0||c.onlineServer.empty()||c.strandToken.empty()||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_handover requires others, online_server, strand_token, game_thread and puppet_probe");
#endif
    if(values.count("handover_key")){
        auto k=number("handover_key");
        if(!c.groupHandover)throw std::runtime_error("handover_key requires group_handover");
        if(k==0||k>0xfe)throw std::runtime_error("handover_key must be a virtual-key code 1..254");
        c.handoverKey=unsigned(k);}
    if(c.groupHandover&&(c.handoverKey==c.passengerKey||c.handoverKey==c.routeRecordKey))
        throw std::runtime_error("handover_key is another co-op key (passenger_key or route_record_key)");
#ifndef MUTANT_CONFIG_HANDOVER_KEY_SHARED
    if(c.groupHandover&&testKeyRefused(c.handoverKey))   // N (blood for a downed player), the guide, the list, the game's keys
        throw std::runtime_error("handover_key is a key co-op or the game already uses");
#endif
    // Cargo loaded onto another player's vehicle (vehicleload.h): a hand-over with a destination, onto a vehicle or cart
    // this game shows for him.
    c.groupLoad=boolean("group_load",false);
#ifndef MUTANT_CONFIG_GROUP_LOAD
    if(c.groupLoad&&(!c.groupHandover||(!c.othersVehicles&&!c.othersCarts)))
        throw std::runtime_error("group_load requires group_handover and others_vehicles or others_carts");
#endif
    // A route challenge started together (docs/ROUTES.md, "Starting together"): K at the start asks the relay for a start,
    // RaceGo from it starts the countdown; only in group play (the relay's broadcast mode, others shown), with K.
    c.routeTogether=boolean("route_together",false);
#ifndef MUTANT_CONFIG_ROUTE_TOGETHER
    if(c.routeTogether&&(c.relay.empty()||c.others==0||!c.routeRecordKey))
        throw std::runtime_error("route_together requires others and route_record_key");
#endif
    // Blood for a downed or caught player (rescue.h): through the broadcast relay to one named player, his blood set with
    // the game's own setter on the game thread; only in group play with others shown.
    c.groupPullFree=boolean("group_pull_free",false);
#ifndef MUTANT_CONFIG_GROUP_PULL_FREE
    if(c.groupPullFree&&(c.relay.empty()||c.others==0||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_pull_free requires others, game_thread and puppet_probe");
#endif
    // Lab invulnerability (godmode.h): the porter's no-damage flags and the game's god mode in every settled world.
#ifndef MUTANT_CONFIG_ACHIEVEMENT_DEFAULT
    c.achievementGuard=boolean("achievement_guard",true);
#else
    c.achievementGuard=boolean("achievement_guard",false);
#endif
    c.labGodmode=boolean("lab_godmode",false);
    c.labMissionStartProbe=boolean("lab_mission_start_probe",false);   // read-only mission start probe (missionstart.h, MSTART); lab only
#ifndef MUTANT_CONFIG_LAB_GODMODE
    if(c.labGodmode&&!c.puppetProbe)throw std::runtime_error("lab_godmode requires puppet_probe (lab only)");
#endif
#if defined(COOP_RELEASE) && !defined(MUTANT_CONFIG_GODMODE_RELEASE)
    // The launcher sets puppet_probe in every config, so puppet_probe alone does not keep a player out of god mode.
    if(c.labGodmode)throw std::runtime_error("lab_godmode is refused in release builds (lab only)");
#endif
    c.groupRescue=boolean("group_rescue",false);
#ifndef MUTANT_CONFIG_GROUP_RESCUE
    if(c.groupRescue&&(c.relay.empty()||c.others==0||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_rescue requires others, game_thread and puppet_probe");
#endif
    // Gestures (gestures.h): NumPad 1-5 ask the game for one of its in-game gestures on this porter (a player message, on
    // the game thread); the mirrored animation controls carry it to the other players. Off by default.
    c.gestures=boolean("gestures",false);
#ifndef MUTANT_CONFIG_GESTURES
    if(c.gestures&&(!c.gameThread||!c.puppetProbe||!c.partnerAnimation))
        throw std::runtime_error("gestures requires game_thread, puppet_probe and partner_animation (the others see a gesture through it)");
#endif
    // Odradek scans shared with the players near (groupscan.h): a signal of the broadcast relay; only in group play.
    c.groupScan=boolean("group_scan",false);
#ifndef MUTANT_CONFIG_GROUP_SCAN
    if(c.groupScan&&(c.relay.empty()||c.others==0||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_scan requires others, game_thread and puppet_probe");
#endif
    // Deliveries made together (together.h): the players near from the broadcast relay, said to the server with the
    // notice token, the credits read back and told in the info log; only in group play.
    c.groupTogether=boolean("group_together",false);
#ifndef MUTANT_CONFIG_GROUP_TOGETHER
    if(c.groupTogether&&(c.relay.empty()||c.others==0||!c.gameThread||!c.puppetProbe||c.onlineServer.empty()||c.strandToken.empty()))
        throw std::runtime_error("group_together requires others, game_thread, puppet_probe, online_server and strand_token");
#endif
    // The player list and watching a player (roster.h): hold O; the relay's players near and the server's map list.
    c.groupRoster=boolean("group_roster",false);
#ifndef MUTANT_CONFIG_GROUP_ROSTER
    if(c.groupRoster&&(c.relay.empty()||c.others==0||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_roster requires others, game_thread and puppet_probe");
#endif
    // The group story display (storypanel.h): the order strip and, while the key is held, the group panel, drawn with the game's own
    // HUD text. Group play only; the key is not one this game or another co-op feature uses.
    c.storyPanel=boolean("story_panel",false);
    if(values.count("story_panel_key")){
        auto k=number("story_panel_key");
        if(!c.storyPanel)throw std::runtime_error("story_panel_key requires story_panel");
        if(k==0||k>0xfe)throw std::runtime_error("story_panel_key must be a virtual-key code 1..254");
        c.storyPanelKey=unsigned(k);}
    // The mod status screen (modstatus.h): on in every mode, a key (F5) opens it and turns its pages; 0 leaves only the one-time notice.
    c.statusScreen=boolean("status_screen",true);
    c.overlay=boolean("overlay",true);c.peopleOnWay=boolean("people_on_way",true);
    if(values.count("status_key")){
        auto k=number("status_key");
        if(k>0xfe)throw std::runtime_error("status_key must be a virtual-key code 0..254 (0: off)");
        if(!c.statusScreen&&k)throw std::runtime_error("status_key requires status_screen");
        c.statusKey=unsigned(k);}
    // The group's menu (groupmenu.h): on wherever there is a group's server and the overlay to draw it; without a key of its own it shares the group panel's.
    c.replaceRuinedCargo=boolean("replace_ruined_cargo",true);
    c.groupMenu=boolean("group_menu",true);c.groupMenuNews=boolean("group_menu_news",true);
    if(values.count("group_menu_key")){
        auto k=number("group_menu_key");
        if(k>0xfe)throw std::runtime_error("group_menu_key must be a virtual-key code 0..254 (0: the key of the group panel)");
        if(k&&!c.groupMenu)throw std::runtime_error("group_menu_key requires group_menu");
        c.groupMenuKey=unsigned(k);}
    // The player's own look across a start from another player's save (ownlook.h): on in every mode. The launcher says who the player is
    // (look_player, the Steam account; 0: not known) and whether this start loads another player's save (look_from_other: the active
    // playthrough still holds the host's save as taken); both only mean something with the feature on.
    c.keepOwnLook=boolean("keep_own_look",true);
    if(values.count("look_player")){
        auto p=number("look_player");
        if(!c.keepOwnLook)throw std::runtime_error("look_player requires keep_own_look");
        if(p>0xffffffffull)throw std::runtime_error("look_player must be a Steam account number");
        c.lookPlayer=uint32_t(p);}
    c.lookFromOther=boolean("look_from_other",false);
    if(c.lookFromOther&&!c.keepOwnLook)throw std::runtime_error("look_from_other requires keep_own_look");
    // Joiner cargo (docs/design/joiner-cargo.md): the launcher says when this start loads the host's save as taken (joiner_origin "host-save")
    // and which host save (joiner_generation: letters, digits and . _ : -, at most 64); both or neither. joiner_cargo is the player's standing
    // answer to the server's question: ask (the default), host, order or merge.
    if(values.count("joiner_origin")||values.count("joiner_generation")){
        c.joinerOrigin=text("joiner_origin");c.joinerGeneration=text("joiner_generation");
        if(c.joinerOrigin!="host-save")throw std::runtime_error("joiner_origin must be host-save");
        auto& g=c.joinerGeneration;
        if(g.empty()||g.size()>64||!std::all_of(g.begin(),g.end(),[](char ch){return (ch>='0'&&ch<='9')||(ch>='a'&&ch<='z')||(ch>='A'&&ch<='Z')||ch=='.'||ch=='_'||ch==':'||ch=='-';}))throw std::runtime_error("joiner_generation must be 1 to 64 letters, digits and . _ : -");}
    if(values.count("joiner_cargo")){c.joinerCargo=text("joiner_cargo");
        if(c.joinerCargo!="ask"&&c.joinerCargo!="host"&&c.joinerCargo!="order"&&c.joinerCargo!="merge")throw std::runtime_error("joiner_cargo must be ask, host, order or merge");}
    c.joinerRestoreKey=c.caseLedger?0x78u:0u;   // F9
    if(values.count("joiner_restore_key")){
        auto k=number("joiner_restore_key");
        if(k>0xfe)throw std::runtime_error("joiner_restore_key must be a virtual-key code 0..254 (0: off)");
        if(k&&!c.caseLedger)throw std::runtime_error("joiner_restore_key requires case_ledger");
        if(k&&testKeyRefused(unsigned(k)))throw std::runtime_error("joiner_restore_key must not be a key the game or the mod uses");
        c.joinerRestoreKey=unsigned(k);}
    // The two cards (storycards.h) are on with the display; a live run turns one off to see whether the HUD's text can be drawn there.
    c.storyCardTerminal=boolean("story_card_terminal",true);c.storyCardCutscene=boolean("story_card_cutscene",true);
    if((values.count("story_card_terminal")||values.count("story_card_cutscene"))&&!c.storyPanel)throw std::runtime_error("story_card_terminal and story_card_cutscene require story_panel");
#ifndef MUTANT_CONFIG_STORY_PANEL
    if(c.storyPanel&&(c.relay.empty()||!c.gameThread))
        throw std::runtime_error("story_panel requires game_thread");
#endif
#ifndef MUTANT_CONFIG_STORY_PANEL_KEY
    if(c.storyPanel&&(testKeyRefused(c.storyPanelKey)||c.storyPanelKey==c.passengerKey||c.storyPanelKey==c.routeRecordKey||(c.groupHandover&&c.storyPanelKey==c.handoverKey)
       ||(c.groupRoster&&(c.storyPanelKey==0x4f||c.storyPanelKey==0x21||c.storyPanelKey==0x22||c.storyPanelKey==0xdb||c.storyPanelKey==0xdd))
       ||c.storyPanelKey==0x48||c.storyPanelKey==0x4a||c.storyPanelKey==0x4b||c.storyPanelKey==0x79||c.storyPanelKey==0x7a))
        throw std::runtime_error("story_panel_key is a key co-op or the game already uses");
#endif
#ifndef MUTANT_CONFIG_GROUP_MENU_KEY
    if(c.groupMenuKey&&(testKeyRefused(c.groupMenuKey)||c.groupMenuKey==c.passengerKey||c.groupMenuKey==c.routeRecordKey||c.groupMenuKey==c.statusKey||(c.groupHandover&&c.groupMenuKey==c.handoverKey)
       ||(c.groupRoster&&(c.groupMenuKey==0x4f||c.groupMenuKey==0x21||c.groupMenuKey==0x22||c.groupMenuKey==0xdb||c.groupMenuKey==0xdd))))
        throw std::runtime_error("group_menu_key is a key co-op or the game already uses");
#endif
#ifndef MUTANT_CONFIG_STATUS_KEY
    if(c.statusScreen&&c.statusKey&&(testKeyRefused(c.statusKey)||c.statusKey==c.passengerKey||c.statusKey==c.routeRecordKey||(c.groupHandover&&c.statusKey==c.handoverKey)
       ||(c.storyPanel&&c.statusKey==c.storyPanelKey)
       ||(c.groupRoster&&(c.statusKey==0x4f||c.statusKey==0x21||c.statusKey==0x22||c.statusKey==0xdb||c.statusKey==0xdd))
       ||c.statusKey==0x48||c.statusKey==0x4a||c.statusKey==0x4b||c.statusKey==0x79||c.statusKey==0x7a))
        throw std::runtime_error("status_key is a key co-op or the game already uses");
#endif
    // Carrying another player (carryplayer.h): H on a player near who is down or caught carries him; through the
    // broadcast relay's signals; only in group play.
    c.groupCarry=boolean("group_carry",false);
#ifndef MUTANT_CONFIG_GROUP_CARRY
    if(c.groupCarry&&(c.relay.empty()||c.others==0||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_carry requires others, game_thread and puppet_probe");
#endif
#ifndef MUTANT_CONFIG_FIGHTS
    if((c.hostFights||c.joinFights)&&(c.relay.empty()||c.provider!="game"||!c.gameThread))
        throw std::runtime_error("host_fights and join_fights require the game provider and game_thread");
#endif
    // Story bosses together (storyboss.h): over the broadcast relay's fight channel (kinds 110..114), group play only. On by
    // default where its needs hold (owner 2026-12-16: the shared story bosses ship on); "group_bosses":false keeps it out.
#ifndef MUTANT_CONFIG_GROUP_BOSSES_DEFAULT
    c.groupBosses=boolean("group_bosses",!c.relay.empty()&&c.others!=0&&c.gameThread&&c.puppetProbe);
#else
    c.groupBosses=boolean("group_bosses",false);
#endif
#ifndef MUTANT_CONFIG_GROUP_BOSSES
    if(c.groupBosses&&(c.relay.empty()||c.others==0||!c.gameThread||!c.puppetProbe))
        throw std::runtime_error("group_bosses requires others, game_thread and puppet_probe");
#endif
    c.groupBossReplays=boolean("group_boss_replays",false);
#ifndef MUTANT_CONFIG_GROUP_BOSS_REPLAYS
    if(c.groupBossReplays&&!c.groupBosses)throw std::runtime_error("group_boss_replays requires group_bosses");
#endif
    // The human bosses (Higgs, Cliff) go with the story bosses unless turned off one by one.
#ifndef MUTANT_CONFIG_HUMAN_BOSSES_DEFAULT
    c.groupBossHiggs=boolean("group_boss_higgs",c.groupBosses);
    c.groupBossCliff=boolean("group_boss_cliff",c.groupBosses);
#else
    c.groupBossHiggs=boolean("group_boss_higgs",false);
    c.groupBossCliff=boolean("group_boss_cliff",false);
#endif
#ifndef MUTANT_STORYBOSS_HUMAN_CONFIG
    if((c.groupBossHiggs||c.groupBossCliff)&&!c.groupBosses)
        throw std::runtime_error("group_boss_higgs and group_boss_cliff require group_bosses");
#endif
    // The visitors' copy of a human boss follows the owner's, their hits reach the owner's boss, and a catcher's last hit is a real hit.
    // On by default; the lethal guard keeps a visitor's hit from taking the owner's boss to 0 unless this is on (nothing is refused for it).
    c.groupBossMirror=boolean("group_boss_mirror",true);
    c.groupBossHits=boolean("group_boss_hits",true);
    c.groupBossFinish=boolean("group_boss_finish",true);
    c.groupBossScale=boolean("group_boss_scale",true);
    c.groupBossHitsLethal=boolean("group_boss_hits_lethal",false);
    auto bossUnitRva=[&](const char* key,uint64_t measured){
        uint64_t rva=values.count(key)?number(key):measured;
#ifndef MUTANT_STORYBOSS_HUMAN_RVA
        if(rva>0xffffffffull||(rva&7))throw std::runtime_error(std::string(key)+" must be an aligned 32-bit RVA (0 = unknown)");
#endif
        return rva;
    };
    // Higgs: DSHiggsGameActorUnit, measured live (Boss Battle replay 290); Cliff: DSCliffGameActorUnit, measured live (replays 292-294).
    c.groupBossHiggsUnitRva=bossUnitRva("group_boss_higgs_unit_rva",0x3e2b878);
    c.groupBossCliffUnitRva=bossUnitRva("group_boss_cliff_unit_rva",0x3e2a8b0);
    // Other players' gear and carried cases (others.h): only where there are other players and a porter to read.
    c.othersGear=boolean("others_gear",false);
    // How other players' Sams look (looks.h): suit colour, exos variation, cap and glasses, with their gear.
    c.othersLooks=boolean("others_looks",false);
    // What other players hold (held.h): rides with the gear set; the native writes have a key of their own.
    c.othersHeld=boolean("others_held",false);c.othersHeldApply=boolean("others_held_apply",false);
#ifndef MUTANT_CONFIG_OTHERS_HELD
    if(c.othersHeld&&!c.othersGear)throw std::runtime_error("others_held requires others_gear (the held items go with the gear set)");
#endif
#ifndef MUTANT_CONFIG_OTHERS_HELD_APPLY
    if(c.othersHeldApply&&!c.othersHeld)throw std::runtime_error("others_held_apply requires others_held");
#endif
#ifndef MUTANT_CONFIG_OTHERS_LOOKS
    if(c.othersLooks&&!c.othersGear)throw std::runtime_error("others_looks requires others_gear (the looks go with the gear set)");
#endif
    // How each piece of gear looks and the BB's pod light (gearlook.h): rides with the gear set; the native writes have a key of their own.
    c.othersGearLooks=boolean("others_gearlooks",false);c.othersGearLooksApply=boolean("others_gearlooks_apply",false);
#ifndef MUTANT_CONFIG_OTHERS_GEARLOOKS
    if(c.othersGearLooks&&!c.othersGear)throw std::runtime_error("others_gearlooks requires others_gear (the gear looks go with the gear set)");
#endif
#ifndef MUTANT_CONFIG_OTHERS_GEARLOOKS_APPLY
    if(c.othersGearLooksApply&&!c.othersGearLooks)throw std::runtime_error("others_gearlooks_apply requires others_gearlooks");
#endif
    if(values.count("others_carry")){
        auto n=number("others_carry");
#ifndef MUTANT_CONFIG_OTHERS_SHOW
        if(n>OthersCarryMax)throw std::runtime_error("others_carry must be 0..32");
        if(n&&!c.othersGear)throw std::runtime_error("others_carry requires others_gear (the cases hang on the copy of the backpack)");
#endif
        c.othersCarry=unsigned(n);
    }
#ifndef MUTANT_CONFIG_OTHERS_SHOW
    if(c.othersGear&&(!c.others||c.provider!="game"))throw std::runtime_error("others_gear requires others and the game provider");
#endif
    // A weapon on other players' bodies (gear.h, planFor): with their gear.
    if(values.count("others_weapon")){
        auto w=text("others_weapon");
        if(w=="hand")w="HLP_R_Hand";   // gear.h: MaxHelper 63, WeaponHolster "holster"
        bool helper=w.size()>4&&w.size()<=63&&w.compare(0,4,"HLP_")==0&&w.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_")==std::string::npos;
        if(!w.empty()&&w!="holster"&&!helper)throw std::runtime_error("others_weapon is \"hand\", \"holster\" or a helper name HLP_...");
#ifndef MUTANT_CONFIG_OTHERS_WEAPON
        if(!w.empty()&&!c.othersGear)throw std::runtime_error("others_weapon requires others_gear (the weapon is one of the copies on the body)");
#endif
        c.othersWeapon=w;
    }
    if(c.virtualPad&&(c.discovery||!c.required||(!c.selfTick&&!c.gameThread)))throw std::runtime_error("virtual_pad requires a ticking mod (self_tick or game_thread), no discovery and required true");
    if(c.discovery && (c.selfTick||values.count("presence_log_max_mib"))) throw std::runtime_error("discovery is exclusive with self_tick and presence");
    if(c.provider=="game" && !c.discovery) {
        // Reads happen off the game thread (no hook exists), so the mod must tick itself; the executable pin is mandatory.
        if(!c.selfTick&&!c.gameThread) throw std::runtime_error("provider game requires self_tick true or game_thread true");
        c.discoveryOptions.sha256=text("discovery_sha256");
        if(c.discoveryOptions.sha256!=discovery::PinnedHash) throw std::runtime_error("pinned executable SHA-256 required (discovery_sha256)");
    }
    if(values.count("presence_log_max_mib")) {
        if(c.provider!="game") throw std::runtime_error("presence log requires game provider");
        auto v=number("presence_log_max_mib");if(v<1||v>32) throw std::runtime_error("presence_log_max_mib must be 1..32");c.presenceLogMaxMiB=unsigned(v);
    }
    auto bounded=[&](const char* key,unsigned fallback,unsigned lo,unsigned hi){if(!values.count(key))return fallback;auto v=number(key);if(v<lo||v>hi)throw std::runtime_error("discovery budget bounds");return unsigned(v);};
    c.discoveryOptions.hz=bounded("discovery_hz",10,1,20);
    c.discoveryOptions.maxMiB=bounded("discovery_max_mib",32,1,64);
    c.discoveryOptions.animationSlots=bounded("discovery_animation_slots",0,0,32);
    for(auto name:{"player","worldnode","controller","animation","vehicle","bb","velocity","angular_velocity"}) {
        auto key=std::string("discovery_")+name+"_rva";
        if(values.count(key))c.discoveryOptions.roots[name]=number(key.c_str());
    }
    // Test mode (testmode.h): every switch on unless the object says otherwise; only where the game thread runs (the
    // gauges are written there), and the material crates only where the game's cargo calls are (puppet_probe).
    if(testGiven){
        for(auto& kv:test)if(!std::set<std::string>{"materials","stamina","blood","battery"}.count(kv.first))throw std::runtime_error("unknown test_mode key: "+kv.first);
        auto flag=[&](const char* k){if(!test.count(k))return true;auto v=test[k];if(v!="true"&&v!="false")throw std::runtime_error(std::string("test_mode ")+k+" must be true or false");return v=="true";};
        TestMode& t=c.testMode;
#ifndef MUTANT_CONFIG_TEST_DEFAULTS
        t.on=true;t.materialsKey=TestMaterialsKey;
#endif
        t.stamina=flag("stamina");t.blood=flag("blood");t.battery=flag("battery");
        if(test.count("materials")){auto v=test["materials"];
            if(v.empty()||v.size()>3||v.find_first_not_of("0123456789")!=std::string::npos||(v.size()>1&&v[0]=='0')||std::stoul(v)>0xfe)
                throw std::runtime_error("test_mode materials must be a virtual-key code 0..254 (0: none)");
            t.materialsKey=unsigned(std::stoul(v));}
#ifndef MUTANT_CONFIG_TEST_KEYS
        if(t.materialsKey&&(testKeyRefused(t.materialsKey)||t.materialsKey==c.passengerKey||(c.groupHandover&&t.materialsKey==c.handoverKey)))
            throw std::runtime_error("test_mode materials: that key is OpenStrand's own (F1, F2, F3, F7, P, Y, Tab, B, L, N, the passenger key) or a mouse button or modifier");
#endif
#ifndef MUTANT_CONFIG_TEST_NEEDS
        if(c.provider!="game"||!c.gameThread)throw std::runtime_error("test_mode requires the game provider and game_thread");
        if(t.materialsKey&&!c.puppetProbe)throw std::runtime_error("test_mode materials requires puppet_probe (the game's cargo calls)");
#endif
    }
    // Jobs: on in test mode unless the config says otherwise; where the game thread runs.
#ifndef MUTANT_CONFIG_JOBS_DEFAULT_ON
    c.jobs=boolean("jobs",c.testMode.on);
#else
    c.jobs=boolean("jobs",true);
#endif
    // The catcher notify feed (catchfeed.h): capture only, so on wherever the mod can hook the game; "catch_feed":false keeps it out.
#ifndef MUTANT_CONFIG_CATCH_FEED_DEFAULT
    c.catchFeed=boolean("catch_feed",c.provider=="game"&&c.gameThread);
#else
    c.catchFeed=boolean("catch_feed",false);
#endif
    if(c.catchFeed&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("catch_feed requires the game provider and game_thread");
    auto optional=[&](const char* k,const std::string& d){return values.count(k)?text(k):d;};
    c.job=optional("job","");c.jobMode=optional("job_mode","");const bool maker=c.testMode.on||(values.count("strandbox")&&boolean("strandbox",false));   // who makes jobs tries all of them: bosses too
    c.jobActions=optional("job_actions",maker?"boss":"enemies");
    {   // `job`: a paste string (DSJ1-, DSR1-; base32 and dashes) or a file name of jobs\ (a-z, 0-9, _ and -, without .dsjob.json)
        const bool string=c.job.size()>5&&(c.job.compare(0,5,"DSJ1-")==0||c.job.compare(0,5,"DSR1-")==0)&&c.job.size()<=120000&&c.job.find_first_not_of("0123456789ABCDEFGHJKMNPQRSTVWXYZ-",5)==std::string::npos;
        const bool file=!c.job.empty()&&c.job.size()<=48&&c.job.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")==std::string::npos;
        if(!c.job.empty()&&!string&&!file)throw std::runtime_error("job must be a job string (DSJ1-...), a route challenge (DSR1-...) or a file name of jobs\\ (a-z, 0-9, _, -)");}
    c.jobSaves=boolean("job_saves",false);c.jobArenaFallback=boolean("job_arena_fallback",false);
    // Titan and whale traps (bosstrap.h): their arena loaded where the porter is and the boss made at the trap's place.
    // On in test mode and with Strandbox (a titan placed from the air came live, sb2 2026-12-22), off otherwise. The arena is loaded ahead
    // when the porter comes within job_arena_preload_metres (flat) of such a trap's place (0: only when it fires).
    c.jobArenaBosses=boolean("job_arena_bosses",c.testMode.on||(maker&&c.jobs));
    if(values.count("job_arena_preload_metres")){auto n=number("job_arena_preload_metres");if(n>5000)throw std::runtime_error("job_arena_preload_metres must be 0..5000");c.jobArenaPreloadMetres=unsigned(n);}
    if(c.jobArenaBosses&&!c.jobs&&values.count("job_arena_bosses"))throw std::runtime_error("job_arena_bosses requires jobs");
    if(c.jobs&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("jobs requires the game provider and game_thread");
    if(!c.jobs&&(!c.job.empty()||!c.jobMode.empty()))throw std::runtime_error("job and job_mode require jobs");
    if(!c.jobMode.empty()&&c.jobMode!="coop"&&c.jobMode!="race"&&c.jobMode!="hostile")throw std::runtime_error("job_mode must be coop, race or hostile");
    // Hostile mode (hostile.h): off unless asked for, also in test mode; this player's consent to be shoved and to shove
    // in a hostile race. hostile_key: a key of its own for the shove (a virtual-key code; 0, the default: puppet.job shove only).
    c.shotSync=boolean("shot_sync",true);
    // The war sections' shell launchers observed, their shells sent on the throw channel (warshell.h). On by default where it can
    // run (shot_sync, the game provider, game_thread; proven live 2026-12-16 in a war area); asked for without them it is refused.
    // The launcher freeze (which this does not do) is not built.
#ifndef MUTANT_CONFIG_WAR_SHELLS_DEFAULT
    c.warShells=boolean("war_shells",c.shotSync&&c.provider=="game"&&c.gameThread);
#else
    c.warShells=boolean("war_shells",false);
#endif
    if(c.warShells&&!c.shotSync)throw std::runtime_error("war_shells requires shot_sync (its samples ride the shot channel)");
    if(c.warShells&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("war_shells requires the game provider and game_thread");
    // The other players' war shells drawn here (warshell.h "The receiver", throwprops.h): a stand-in carrier prop along the arc
    // with the shell's own effects (the game's effect call). On with war_shells (it needs the same channel and the game thread);
    // asked for without them it is refused.
#ifndef MUTANT_CONFIG_WAR_SHELLS_DRAW_DEFAULT
    c.warShellsDraw=boolean("war_shells_draw",c.warShells);
#else
    c.warShellsDraw=boolean("war_shells_draw",false);
#endif
    if(c.warShellsDraw&&!c.shotSync)throw std::runtime_error("war_shells_draw requires shot_sync (the shells arrive on the shot channel)");
    if(c.warShellsDraw&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("war_shells_draw requires the game provider and game_thread");
    // The freeze (warshell.h "The freeze"): a launcher another player's game runs is not fired here, so its shells show once. On with
    // war_shells_draw; without the drawing it does nothing (the runtime holds a launcher only while the shells are drawn here).
#ifndef MUTANT_CONFIG_WAR_SHELLS_FREEZE_DEFAULT
    c.warShellsFreeze=boolean("war_shells_freeze",c.warShellsDraw);
#else
    c.warShellsFreeze=boolean("war_shells_freeze",false);
#endif
    // Opt-in receiver-only visual placement for exact pre-existing cinematic throw props (throwprops.h). Off by default:
    // fails closed on unsupported kinds (including war shells until an exact shell prop resource/GUID is proved).
    c.throwPropsApply=boolean("throw_props_apply",false);
#ifndef MUTANT_CONFIG_THROW_PROPS_APPLY
    if(c.throwPropsApply&&!c.shotSync)throw std::runtime_error("throw_props_apply requires shot_sync (throws arrive on the shot channel)");
    if(c.throwPropsApply&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("throw_props_apply requires the game provider and game_thread");
#endif
    // Opt-in player throw capture (throwsend.h): this game observes its own native DSThrowable/DSJavelin ejects and sends
    // its own Sam's throws on the throw channel. Off by default: the ejector detour is new and has not been run live.
    c.throwSend=boolean("throw_send",false);
#ifndef MUTANT_CONFIG_THROW_SEND
    if(c.throwSend&&!c.shotSync)throw std::runtime_error("throw_send requires shot_sync (its samples ride the shot channel)");
    if(c.throwSend&&(c.provider!="game"||!c.gameThread))throw std::runtime_error("throw_send requires the game provider and game_thread");
#endif
#ifndef MUTANT_CONFIG_HOSTILE_DEFAULT_ON
    c.hostile=boolean("hostile",false);
#else
    c.hostile=boolean("hostile",c.jobs);
#endif
    if(values.count("hostile_key")){auto k=number("hostile_key");if(k>0xfe)throw std::runtime_error("hostile_key must be a virtual-key code 0..254 (0: off)");c.hostileKey=unsigned(k);}
    // hostile_damage: the level of hurt this player opted in to (hostiledmg.h Level): `stamina`, the default, `job` (what a job says, of which the finder tells before it is loaded) or `full`. A server whose
    // rule is above it switches this player's hostile mode off (jobclient.cpp apply).
    c.hostileDamage=optional("hostile_damage","stamina");
#ifndef MUTANT_CONFIG_HOSTILE_DAMAGE
    if(c.hostileDamage!="stamina"&&c.hostileDamage!="full"&&c.hostileDamage!="job")throw std::runtime_error("hostile_damage must be stamina, job or full");
    if(values.count("hostile_damage")&&!c.hostile)throw std::runtime_error("hostile_damage requires hostile");
#endif
    // hostile_aim_degrees: the most a round of this player's is turned onto another player's body (shotaim.h), 1..90, default 45.
    if(values.count("hostile_aim_degrees")){auto d=number("hostile_aim_degrees");
#ifndef MUTANT_CONFIG_HOSTILE_AIM
        if(d<1||d>90)throw std::runtime_error("hostile_aim_degrees must be 1..90");
#endif
        c.hostileAimDegrees=unsigned(d);}
    if(c.hostile&&!c.jobs)throw std::runtime_error("hostile requires jobs (a hostile race is a job's run)");
    if(!c.hostile&&c.hostileKey)throw std::runtime_error("hostile_key requires hostile");
    if(c.jobMode=="hostile"&&!c.hostile)throw std::runtime_error("job_mode hostile requires hostile");
    if(c.jobActions!="message"&&c.jobActions!="weather"&&c.jobActions!="enemies"&&c.jobActions!="boss")throw std::runtime_error("job_actions must be message, weather, enemies or boss");
    // The server's jobs (jobclient.h): the job token the launcher took (runs, likes; publishing when it asked for that).
    c.jobToken=optional("job_token","");
    if(!c.jobToken.empty()&&(!c.jobs||c.onlineServer.empty()||!serverApiBase(c.onlineServer)||c.jobToken.size()>64||c.jobToken.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")!=std::string::npos))
        throw std::runtime_error("job_token requires jobs and online_server (http://ADDRESS:PORT[/PREFIX]/auth/ds); letters and digits, at most 64");
    // Strandbox, the job editor (jobeditor.h): on in test mode unless the config says otherwise; it needs the runner (the
    // dry run). strandbox_key: a key of its own that shows it, without the debug menu (a virtual-key code; F6 by default
    // when strandbox is on, 0: F7's Strandbox only).
#ifndef MUTANT_CONFIG_STRANDBOX_DEFAULT_ON
    c.strandbox=boolean("strandbox",c.testMode.on&&c.jobs);
#else
    c.strandbox=boolean("strandbox",true);
#endif
#ifndef MUTANT_CONFIG_STRANDBOX_KEY_DEFAULT
    c.strandboxKey=c.strandbox?StrandboxKey:0;
#endif
    if(values.count("strandbox_key")){auto k=number("strandbox_key");if(k>0xfe)throw std::runtime_error("strandbox_key must be a virtual-key code 0..254 (0: off)");c.strandboxKey=unsigned(k);}
    if(c.strandbox&&!c.jobs)throw std::runtime_error("strandbox requires jobs (its dry run is the job runner)");
    if(!c.strandbox&&c.strandboxKey)throw std::runtime_error("strandbox_key requires strandbox");
    // The job board (jobboard.h): with jobs, on F7's Job board; job_board_key: a key of its own that shows it (a
    // virtual-key code; 0, the default: F7 only).
    if(values.count("job_board_key")){auto k=number("job_board_key");if(k>0xfe)throw std::runtime_error("job_board_key must be a virtual-key code 0..254 (0: off)");c.jobBoardKey=unsigned(k);}
    if(!c.jobs&&c.jobBoardKey)throw std::runtime_error("job_board_key requires jobs");
    // The job finder (finder.h): the server's jobs on the overlay, on one key that always does the next thing.
    c.jobFinder=boolean("job_finder",false);
    if(c.jobFinder&&(!c.jobs||c.onlineServer.empty()||c.jobToken.empty()))throw std::runtime_error("job_finder requires jobs, online_server and job_token");
    c.language=optional("language","");if(c.language.size()>16||c.language.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-")!=std::string::npos)throw std::runtime_error("language: a code such as zh-Hans, de or en; \"\" is the one of Windows");
    c.playAs=optional("play_as","");if(!c.playAs.empty()&&c.playAs!="matches"&&c.playAs!="deliver"&&c.playAs!="people"&&c.playAs!="build")throw std::runtime_error("play_as is matches, deliver, people or build");
    c.jobOpen=optional("job_open","");c.jobLinks=boolean("job_links",false);c.jobTour=boolean("job_tour",true);
    if(c.jobLinks&&!c.jobFinder)throw std::runtime_error("job_links requires job_finder");
    if(!c.jobOpen.empty()&&(!c.jobFinder||c.jobOpen.size()!=12||c.jobOpen.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz")!=std::string::npos))throw std::runtime_error("job_open must be a job id, with job_finder");
    if(values.count("play_key")){
        const auto k=number("play_key");
        if(!c.jobFinder)throw std::runtime_error("play_key requires job_finder");
        if(!k||k>0xfe||testKeyRefused(unsigned(k)))throw std::runtime_error("play_key must be a free virtual-key code");
        c.playKey=unsigned(k);}
    c.playerColours=boolean("player_colours",false);
#ifndef MUTANT_CONFIG_PLAYER_COLOURS
    if(c.playerColours&&(!c.gameThread||c.onlineServer.empty()||c.strandToken.empty()||c.relay.empty()))
        throw std::runtime_error("player_colours requires group broadcast, game_thread, online_server and strand_token");
#endif
    c.entityListener=boolean("entity_listener",false);
    c.testFastTimers=boolean("test_fast_timers",false);
#ifdef MUTANT_CONFIG_FAST_TIMERS
    c.testFastTimers=true;
#endif
#ifdef COOP_RELEASE
    if(c.testFastTimers)throw std::runtime_error("test_fast_timers is refused in release builds");
#endif
    c.gameService=boolean("game_service",false);
    if(c.gameService){
        if(c.provider!="game"||!c.gameThread||c.onlineServer.empty()||!serverApiBase(c.onlineServer)||!tokenText||c.relay.empty())
            throw std::runtime_error("game_service requires group play (relay, online_server, strand_token, game_thread)");
        if(c.testMode.on||c.debugMenu||c.labGodmode)throw std::runtime_error("game_service cannot run with test_mode, debug_menu or lab_godmode");
        serviceOnly(c);
    }
    if(values.count("game_service_stand_in")){
        c.serviceStandIn=text("game_service_stand_in");
#ifdef COOP_RELEASE
        throw std::runtime_error("game_service_stand_in is refused in release builds");
#endif
        if(!c.gameService||!onlineAddress(c.serviceStandIn))throw std::runtime_error("game_service_stand_in requires game_service and an address on this PC (http://127.0.0.1:PORT/auth/ds)");
    }
    return c;
}
void serviceOnly(Config& c){
    auto off=[&](const char* key,bool& on){if(on)c.serviceOff.push_back(key);on=false;};
#ifndef MUTANT_CONFIG_SERVICE_KEEPS
    // The world as a workshop: nothing built for a job, no rule of the game lifted.
    off("strandbox",c.strandbox);off("hostile",c.hostile);off("job_finder",c.jobFinder);off("jobs",c.jobs);off("free_build",c.freeBuild);off("powers",c.powers);
    c.strandboxKey=c.jobBoardKey=c.hostileKey=0;c.job.clear();c.jobOpen.clear();c.jobToken.clear();c.jobLinks=c.jobSaves=c.jobArenaBosses=false;
    // One cargo, one set of materials, one durability for a group: whatever a player hands on or puts in counts once, in his own game.
    off("case_ledger",c.caseLedger);off("share_world_cargo",c.shareWorldCargo);off("share_story_cases",c.shareStoryCases);c.caseMarkers=c.storyDialogs=false;c.joinerRestoreKey=0;
    off("group_handover",c.groupHandover);off("group_load",c.groupLoad);c.handoverPrompt=false;
    off("group_roads",c.groupRoads);off("group_materials",c.groupMaterials);off("group_wear",c.groupWear);off("group_voidouts",c.groupVoidouts);
    // What this mod lets the game's online layer do beyond its own habits, or needs the game signed in to the group's server for.
    off("build_social",c.buildSocial);off("group_footpaths",c.groupFootpaths);off("offer_strand",c.offerStrand);off("strand_notices",c.strandNotices);off("lost_cargo_notices",c.lostCargoNotices);
    off("group_signs",c.groupSigns);off("group_ziplines",c.groupZiplines);off("parked_vehicles",c.parkedVehicles);c.vehicleDriveApply=false;
    if(!c.serverWorld.empty()){c.serviceOff.push_back("server_world");c.serverWorld.clear();}
#else
    (void)off;
#endif
}
bool testKeyRefused(unsigned vk){
    for(unsigned k:{0x01u,0x02u,0x04u,0x05u,0x06u,   // mouse buttons
                    0x09u,0x0du,0x1bu,                // Tab (the player list), Enter, Escape
                    0x10u,0x11u,0x12u,0xa0u,0xa1u,0xa2u,0xa3u,0xa4u,0xa5u,   // Shift, Ctrl, Alt
                    0x70u,0x71u,0x72u,0x76u,          // F1 the guide, F2 the bug mark, F3 the test-mode switches, F7 the debug menu
                    0x42u,0x4cu,0x50u,0x58u,0x59u,    // B the ping, L the like, P the server page, X the quick chat, Y the chat
                    0x4eu})                           // N blood for a downed or caught player (rescue.h)
        if(vk==k)return true;
    return false;
}
std::optional<uint32_t> peerAddress(const std::string& t){
    if(t.empty()||t.size()>15)return std::nullopt;
    uint32_t a=0;unsigned parts=0;size_t at=0;
    while(at<=t.size()){
        size_t end=t.find('.',at);if(end==std::string::npos)end=t.size();
        auto p=t.substr(at,end-at);
        if(p.empty()||p.size()>3||p.find_first_not_of("0123456789")!=std::string::npos||(p.size()>1&&p[0]=='0'))return std::nullopt;
        auto v=std::stoul(p);if(v>255)return std::nullopt;
        a=a<<8|uint32_t(v);++parts;at=end+1;if(end==t.size())break;
    }
    if(parts!=4)return std::nullopt;
    uint8_t first=uint8_t(a>>24);
#ifndef MUTANT_PEER_ANY
    if(first==0||first>=224)return std::nullopt;   // 0/8, multicast 224/4, reserved 240/4 and broadcast
#endif
    return a;
}
std::optional<std::string> serverApiBase(const std::string& url){
    const std::string scheme="http://",signIn="/auth/ds";
    size_t slash=url.compare(0,scheme.size(),scheme)==0?url.find('/',scheme.size()):std::string::npos;
    if(slash==std::string::npos||url.size()<slash+signIn.size()||url.compare(url.size()-signIn.size(),signIn.size(),signIn)!=0)return std::nullopt;
    const std::string path=url.substr(slash,url.size()-signIn.size()-slash);   // "", "/PREFIX", "/PREFIX/k/NAME", ...
    std::vector<std::string> parts;   // its elements
    for(size_t at=0;at<path.size();){
        size_t end=path.find('/',at+1);if(end==std::string::npos)end=path.size();
        if(path[at]!='/'||end==at+1)return std::nullopt;
        parts.push_back(path.substr(at+1,end-at-1));at=end;}
    // The account: /k/NAME (two games on one PC) or /t/TICKET (a launcher's ticket); the prefix before it, if any.
    if(parts.size()>=2&&(parts[parts.size()-2]=="k"||parts[parts.size()-2]=="t"))parts.resize(parts.size()-2);
    if(parts.size()>1)return std::nullopt;
    return parts.empty()?std::string():"/"+parts[0];
}
std::optional<std::string> onlineAddress(const std::string& url,uint32_t server){
    const std::string scheme="http://";
    if(url.size()>OnlineAddressMax||url.compare(0,scheme.size(),scheme)!=0)return std::nullopt;
    size_t colon=url.find(':',scheme.size()),slash=url.find('/',scheme.size());
    if(colon==std::string::npos||slash==std::string::npos||colon>slash)return std::nullopt;
    auto host=peerAddress(url.substr(scheme.size(),colon-scheme.size()));
    if(!host)return std::nullopt;
#ifndef MUTANT_ONLINE_HOST_ANY
#ifndef MUTANT_CONFIG_SERVER_ANY
    if((*host>>24)!=127&&!(server&&*host==server))return std::nullopt;
#else
    if((*host>>24)!=127&&!server)return std::nullopt;
#endif
#else
    (void)server;
#endif
    auto port=url.substr(colon+1,slash-colon-1);
    if(port.empty()||port.size()>5||port[0]=='0'||port.find_first_not_of("0123456789")!=std::string::npos||std::stoul(port)>65535)return std::nullopt;
    for(size_t i=slash;i<url.size();++i){
        char c=url[i];
        bool ok=(c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='/'||c=='_'||c=='-'||c=='.';
#ifndef MUTANT_ONLINE_PATH_ANY
        if(!ok)return std::nullopt;
#endif
        (void)ok;
    }
    return url;
}
}
