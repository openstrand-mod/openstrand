#pragma once
// Five small story kinds of the events surface (docs/reference/server-api.md "World events"): the pure rules the
// server and the mod both compile. Header only: no clock, no I/O.
//
//   orderclaim  key = mission id (1..MissionMost), value 1 holds the order's completion, 0 lets it go. One entry per order and
//               player (party), said again every ClaimRenewSeconds while the player holds it, kept ClaimKeepSeconds. The player
//               who claimed first holds the order (holder()); the others' games leave a main order's start and success to him.
//   orderhide   key = mission id, value 1 hidden (the cuff's order list), 0 shown. One entry per order and player; the last
//               change in server order is the group's state (HideBook::latest).
//   setting     key = setting id (1 difficulty), value 0..SettingValueMost. One entry per setting and player, said again every
//               SettingRenewSeconds, kept SettingKeepSeconds. A record the games compare; the server never refuses a value.
//   subtitle    key = a 52-bit hash of the line's 16-byte key, value 1 shown, 0 removed; text and speaker in the body, data the
//               request's kind, two floats (as bits) and the text's mode. Kept SubtitleKeepSeconds.
//   titleflow   key = 52-bit title session key (1..TitleKeyMost; 1 default), value 0..5 (idle, waiting, ready_newgame,
//               start_newgame, gate_load, allow_load), data = [nonce, difficulty, save_type, save_index]. Gated by
//               story_save=on and cargo=on; owner-only for leader phases (3..5) when the server has an owner. Kept TitleKeepSeconds.
// The order claim idea, subtitle wire, and title-wait / synchronized New Game concepts come from Stranded Together
// (TrollTaylor/stranded-together@937adbe, native/mod/story_lock.cpp, sub_rules.hpp, settings_rules.hpp, order_relay.cpp,
// title_wait.cpp, newgame_together.cpp), re-made for many players with the server deciding (CREDITS.md).
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>
namespace world::orderflags {
constexpr int64_t MissionMost=(int64_t(1)<<20)-1;
constexpr int64_t ClaimKeepSeconds=40,ClaimRenewSeconds=10,SayWindowSeconds=10;
constexpr size_t ClaimPerPlayer=16,HidePerPlayer=64,SettingPerPlayer=8,SubtitlePerPlayer=8;
constexpr size_t ClaimBurst=30,HideBurst=30,SettingBurst=20,SubtitleBurst=20;
constexpr int64_t SettingKeepSeconds=120,SettingRenewSeconds=30,SettingIdMost=15,SettingValueMost=1000;
constexpr int64_t SubtitleKeepSeconds=20;constexpr size_t SubtitleTextMost=320,SubtitleSpeakerMost=64;
constexpr int64_t SubtitleKeyMost=(int64_t(1)<<52)-1;constexpr int64_t SubtitleWordMost=4294967295ll;
// ---- titleflow (B9 synchronized New Game & Continue/Load gating) ------------------------------------------------------
enum TitlePhase : int64_t {TitleIdle=0,TitleWaiting=1,TitleReadyNewGame=2,TitleStartNewGame=3,TitleGateLoad=4,TitleAllowLoad=5};
constexpr int64_t TitleKeyMost=(int64_t(1)<<52)-1,TitleDefaultKey=1,TitlePhaseMost=5;
constexpr int64_t TitleNonceMost=4294967295ll,TitleDiffMost=4,TitleDiffNone=255;
constexpr int64_t TitleSaveTypeMost=15,TitleSaveTypeNone=255,TitleSaveIndexMost=999,TitleSaveIndexNone=1000;
constexpr int64_t TitleSaveContinueType=15,TitleSaveContinueIndex=255;
constexpr int64_t TitleKeepSeconds=60,TitleRenewSeconds=15;
constexpr size_t TitlePerPlayer=4,TitleBurst=20;
inline bool titleLeaderPhase(int64_t value){return value==TitleStartNewGame||value==TitleGateLoad||value==TitleAllowLoad;}
inline bool titleValid(int64_t key,int64_t value,const std::vector<double>& data){
    if(key<1||key>TitleKeyMost||value<0||value>TitlePhaseMost||data.size()!=4)return false;
    int64_t v[4]={0,0,0,0};
    for(size_t i=0;i<4;++i){
        const double x=data[i];
        if(!std::isfinite(x)||std::floor(x)!=x||x<0||x>double(TitleNonceMost))return false;
        v[i]=int64_t(x);
    }
    const int64_t nonce=v[0],diff=v[1],sType=v[2],sIdx=v[3];
    if(diff>TitleDiffMost&&diff!=TitleDiffNone)return false;
    if(sType>TitleSaveTypeMost&&sType!=TitleSaveTypeNone)return false;
    if(sIdx>TitleSaveIndexMost&&sIdx!=TitleSaveIndexNone)return false;
    if((sType==TitleSaveTypeNone)!=(sIdx==TitleSaveIndexNone))return false;
    if(value==TitleIdle||value==TitleWaiting)return sType==TitleSaveTypeNone;
    if(value==TitleReadyNewGame||value==TitleStartNewGame)return nonce>=1&&diff<=TitleDiffMost&&sType==TitleSaveTypeNone;
    if(value==TitleGateLoad)return nonce>=1&&diff==TitleDiffNone&&sType==TitleSaveTypeNone;
    return nonce>=1&&diff==TitleDiffNone;   // TitleAllowLoad: optional slot or none (free pick)
}

// A key that names an order (orderclaim, orderhide).
inline bool missionKey(int64_t key){return key>=1&&key<=MissionMost;}

// ---- orderclaim ------------------------------------------------------------------------------------------------------
// One player's claim as the server holds it: `since` the server's stamp when the unbroken claim began, `at` when it was last said.
struct Claim {int64_t party=0;uint64_t since=0;int64_t at=0;bool hold=false;};
// The holder: among the claims held and said within ClaimKeepSeconds, the one that began first (the party breaks a tie). -1: nobody.
inline int holder(const std::vector<Claim>& claims,int64_t now){
    int best=-1;
    for(size_t i=0;i<claims.size();++i){
        const Claim& c=claims[i];
#ifndef MUTANT_ORDERFLAGS_STALE
        if(!c.hold||now-c.at>=ClaimKeepSeconds)continue;
#else
        if(!c.hold)continue;
#endif
        if(best<0){best=int(i);continue;}
        const Claim& b=claims[size_t(best)];
#ifndef MUTANT_ORDERFLAGS_FIRST
        if(c.since<b.since||(c.since==b.since&&c.party<b.party))best=int(i);
#else
        if(c.since>b.since||(c.since==b.since&&c.party<b.party))best=int(i);
#endif
    }
    return best;
}
// The `since` of a claim said now: the same as before while the claim goes on unbroken (held and said within ClaimKeepSeconds),
// else the new stamp.
inline uint64_t sinceOf(bool hadHold,int64_t hadAt,uint64_t hadSince,int64_t now,uint64_t stamp){
#ifndef MUTANT_ORDERFLAGS_SINCE
    return hadHold&&now-hadAt<ClaimKeepSeconds?hadSince:stamp;
#else
    (void)hadHold;(void)hadAt;(void)hadSince;(void)now;return stamp;
#endif
}

// ---- orderhide --------------------------------------------------------------------------------------------------------
// One player's change as the server holds it: `stamp` its place in server order.
struct Hide {int64_t party=0;uint64_t stamp=0;bool hidden=false;};
// The group's state of an order: the newest change. -1 none, 0 shown, 1 hidden.
inline int latest(const std::vector<Hide>& hides){
    int out=-1;uint64_t at=0;
    for(const Hide& h:hides)
#ifndef MUTANT_ORDERFLAGS_LATEST
        if(h.stamp>=at){at=h.stamp;out=h.hidden?1:0;}
#else
        if(out<0){at=h.stamp;out=h.hidden?1:0;}
#endif
    return out;
}

// ---- subtitle ---------------------------------------------------------------------------------------------------------
// Well-formed UTF-8 with no control character but a line feed, at most `most` bytes.
inline bool text(const std::string& s,size_t most){
    if(s.size()>most)return false;
    for(size_t i=0;i<s.size();){
        const unsigned char c=static_cast<unsigned char>(s[i]);
        size_t n=c<0x80?1:(c>>5)==6?2:(c>>4)==14?3:(c>>3)==30?4:0;
        if(!n||i+n>s.size())return false;
        if(n==1&&(c<0x20&&c!='\n'))return false;
        if(c==0x7f)return false;
        for(size_t k=1;k<n;++k)if((static_cast<unsigned char>(s[i+k])&0xc0)!=0x80)return false;
        i+=n;
    }
    return true;
}
}
