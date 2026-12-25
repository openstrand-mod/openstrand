#pragma once
// The relay's broadcast mode: envelope version 2 (CORE.md, "Broadcast envelope"). A game publishes its presence and its
// animation sample once per tick to the players' own server (world/relay.h), which copies them to every player near
// it, several players' updates to one datagram, stamped on the server's clock. What a player only shows of himself (his
// name, gear, what he carries and where each case sits) is versioned state the server keeps and hands out: when a player
// comes near, when it changes, and when a receiver asks because it saw it had missed a version. Game-free and
// header-only, used by the server, the mod and the test tools; the player's side is broadcast_client.h.
//
// Version 1 (relay.h: one presence-core session per pair, the server passing each core datagram on) is unchanged. A
// player says in its HELLO which version it speaks; the server speaks both and puts a player near only players of the
// same version (and, in broadcast, of the same game and mod build, which the HELLO carries once).
//
// Every datagram starts with the same 8 bytes as version 1, with 2 in the version field. Integers are little endian,
// reserved bytes are zero, every datagram is at most 1200 bytes (a 1280-byte path with IPv4 and UDP headers to spare).
//
//   0  4  magic "DSR1"      4  2  version (2)      6  1  type      7  1  reserved
//
//   HELLO    1  player -> server, 140 bytes; every half second: keep-alive, position and the clock's ping
//            8..111 as version 1's HELLO, but byte 65 (reserved there) is who this player wants to be shown: 0 everyone
//            (the bytes of before), 1 his friends, 2 nobody | 112 u32 game build | 116 mod build[16] | 132 u64 t0: the
//            player's clock (ms)
//   WELCOME  2  server -> player, 76 bytes; the answer to every accepted HELLO, and the clock's pong
//            8..31 as version 1's WELCOME | 32 u64 t0 echoed | 40 u64 server time (ms) | 48 u32 x4 the versions of this
//            player's state the server holds (0: none) | 64 u16 full metres | 66 u16 animation metres | 68 u16 interval
//            ms beyond full | 70 u16 players near with another build | 72 u16 datagram budget | 74 reserved[2]
//   REFUSED  3  server -> player, 24 bytes: as version 1, reason 1 server full, 2 id in use, 3 the server wants another build
//   ROSTER   4  server -> player: as version 1
//   PUBLISH  5  player -> server: 8 u64 player id | 16 u32 sequence | 20 u8 parts (1 presence, 2 animation) | 21 reserved
//            | 22 u16 animation bytes | 24 u64 stamp: the sample's time on the server's clock (ms) | 32 presence[52]
//            when part 1 | then the animation payload when part 2 (the core's ANIMATION payload, 1..1100 bytes)
//   FRAME    6  server -> player: 8 u64 server time | 16 u8 count (1..) | 17 reserved[3] | 20 count x entry:
//            u64 source | u32 sequence | u64 stamp | u8 parts | u8 reserved | u16 animation bytes | u16 state generation
//            | u16 reserved | presence[52] when part 1 | animation when part 2
//   STATE    7  player -> server: 8 u64 player id | 16 u8 kind (1..4) | 17 reserved | 18 u16 bytes (1..1100)
//            | 20 u32 version (not 0) | 24 payload
//   SHARE    8  server -> player: 8 u64 source | 16 u8 kind | 17 reserved | 18 u16 bytes | 20 u32 version | 24 u16 state
//            generation | 26 reserved[2] | 28 u32 x4 the source's versions of every kind now | 44 payload
//            (version 0 with no payload: the source holds nothing of that kind; only in the answer to a FETCH)
//   FETCH    9  player -> server, 24 bytes: 8 u64 player id | 16 u64 source (send me that player's state again)
//   BYE     10  player -> server, 48 bytes: as version 1
//
// Fights with visitors (CORE.md, "Fight channel"): one game owns a fight and others join it as visitors. The owner's
// state goes to its joined visitors only, and a visitor's reports go to the owner only; the server enforces both.
//   FIGHT   11  player -> server, 44 bytes: the owner opens or keeps (op 1, every second) or closes (op 2) a fight
//            8 u64 player id | 16 u32 fight (not 0) | 20 u8 op | 21 u8 kind (not 0) | 22 u8 visitors at most (1..32)
//            | 23 reserved | 24 u16 radius metres (1..1000) | 26 reserved[2] | 28 i32 x3 place (cm) | 40 u32 area
//   OFFER   12  server -> player, 44 bytes: a fight near this player: 8 u64 owner | 16 u32 fight | 20 u8 visitors now
//            | 21 kind | 22 visitors at most | 23 reserved | 24 radius | 26 reserved[2] | 28 place | 40 area
//   JOIN    13  player -> server, 32 bytes: 8 u64 player id | 16 u64 owner | 24 u32 fight | 28 u8 op (1 join, 2 leave)
//            | 29 reserved[3]
//   STATUS  14  server -> player, 24 bytes: 8 u64 owner | 16 u32 fight | 20 u8 status (FightStatus) | 21 u8 visitors now
//            | 22 reserved[2]
//   POST    15  player -> server: 8 u64 player id | 16 u64 owner | 24 u32 fight | 28 u32 version (not 0)
//            | 32 u16 bytes (1..1100) | 34 reserved[2] | 36 payload. The owner's: the fight's state for its visitors; a
//            joined visitor's: his report for the owner
//   DELIVER 16  server -> player: as POST with the source (the server's record of the sender) in place of the player id
// An older server refuses types 11..16 as unknown, and offers go only to players of the owner's build, so a game
// without them is never sent one.
//
// Bug marks (F2, mod/README.md "F2 bug marks"): a player's mark goes to the server, which writes it to its own log and
// passes it to the players near who are sent his presence, and to nobody else.
//   MARK    17  player -> server, 24 bytes: 8 u64 player id | 16 u32 mark (not 0) | 20 reserved[4]
//   MARKED  18  server -> player, 24 bytes: 8 u64 source (the server's record of the sender) | 16 u32 mark | 20 reserved[4]
// At most one mark every MarkEveryMs and MarksPerHour in an hour from one player: his game sends no more, the server
// takes no more. An older server refuses both as unknown types; players near each other share one build.
//
// Pings, likes and quick chat between players (mod/README.md "Pings and likes in group play", "Quick chat in group play"):
// a player's signal goes to the server, which passes a ping or quick chat to the players near who are shown him and a like
// to the one player it names, only while that player is near, shown the sender and within LikeReachMetres of him.
//   SIGNAL    19  player -> server, 44 bytes: 8 u64 player id | 16 u8 kind (1 ping, 2 like, 3 quick chat) | 17 reserved[3]
//             | 20 u32 serial (not 0) | 24 u64 target (like: the player liked, not the sender; ping: 0; quick chat: 1..8)
//             | 32 i32 x3 place (cm, within 100 km; the core's State axes): a ping's place, a like's or quick chat's sender
//   SIGNALLED 20  server -> player, 44 bytes: as SIGNAL with the source (the server's record of the sender) in place of
//             the player id
// At most one signal every SignalEveryMs and SignalsPerMinute in a minute from one player; a ping's place at most
// PingReachMetres from where the server last had the sender. An older server refuses both as unknown types.
// Blood for a downed or caught player (mod/README.md "Blood for a downed or caught player"; kinds 61..64 are reserved for
// it): BloodGive (61) names the player helped and goes to him only while he is near, shown the sender and within
// RescueReachMetres of him; BloodGiven (62), his game's answer when it gave the blood, names the helper and goes to him
// under the like's rule (LikeReachMetres). Its serial carries the share given (percent, high byte) and the ask's serial
// (low 24 bits). Both count against the same rate as pings and likes. An older server refuses both kinds as out of range.
// Odradek scans (mod/README.md "Odradek scans in group play"; signal kinds 69..72 are reserved for them, 69 is used): a
// SIGNAL of kind Scan (69) is a ping's 44 bytes (target 0, place: where the porter scanned) and a tail of what it marked:
//             44 u16 marks (0..ScanMarksMax) | 46 u16 range (m, 1..ScanRangeMax) | 48 marks x ScanMarkSize:
//                0 u8 kind (1 a BT, 2 cargo) | 1 reserved[3] | 4 i32 x3 place (cm, the core's State axes, at most range +
//                ScanSlackMetres from the scan's place) | 16 id[16] (a BT: its locator UUID, the same in every game;
//                cargo: its item hash in the first four bytes, the rest zero)
// SIGNALLED passes the tail on unchanged. The server passes a scan as it passes a ping (the players near who are shown the
// sender, its place near where it has him, the same rate). An older server refuses kind 69 as out of range.
// Cases changed (docs/design/case-ledger.md, "The poke"; kind 80): a SIGNAL of kind CasesChanged (target 0, serial not 0,
// place: the sender's) says "a case changed here, read the ledger now". It carries nothing else (the datagram is the ping's
// 44 bytes); the server passes it to the shown players within CasePokeReachMetres of where it has the sender, stamped with
// that place, under its own rate (CasePokesPerSecond, CasePokesPerMinute), never across a link. An older server refuses it
// as out of range; a lost datagram costs only the ledger feed's own pace.
// Carrying another player (mod/README.md "Carrying another player"; kinds 73..76 are reserved for it): CarryAsk (73)
// names the player to carry and goes to him only while he is near, shown the sender and within CarryReachMetres of him;
// CarryAccept (74, his game's answer), CarryEnd (75, either side; the serial's high byte says why) and CarryHold (76, the
// carrier's heartbeat) name the other player and go under the like's rule (LikeReachMetres). Every kind counts against
// the same rate as pings and likes. An older server refuses them as out of range.
//
// Enemies in the same place in group play (the mod's trap members, mod/trapsteer.h, and with its option
// group_enemy_authority the world's camp MULEs and BTs, mod/worldmules.h): poses grouped by the cell of a 128 m grid
// they stand in are said by the game that runs them, and the other games near put their own copies there. A game says
// its poses about twice a second; the server passes them on (STEERED, the server's record of the sender as its source)
// to the players near who are shown him, and to nobody else. Types 106 and 107 (above the range other features take their numbers from).
//   STEER   106  player -> server: 8 u64 player id | 16 u32 sequence | 20 u8 groups (1..4) | 21 u8 poses (0..12)
//                | 22 reserved[2] | 24 groups x 12 bytes: i32 cell x | i32 cell y | u16 the sender's distance to the
//                cell's centre (decimetres, flat) | u8 poses of the group | u8 reserved; then the poses, group by group,
//                22 bytes each as the core's ENEMIES (CORE.md, kind 11): u56 key (1..2^52-1) | i32 x3 position (cm)
//                | i16 heading (pi/32767) | u8 flags (0..15). Cells in increasing order (x, then y), keys increasing
//                within a group and each key once in the datagram.
//   STEERED 107  server -> player: as STEER with the source (the server's record of the sender) in place of the player id
// Positions and cells are in the game's axes (x, y flat, z up): a cell is floor(x / 128), floor(y / 128); the core's
// State axes are (x, z, y). The server takes at most one STEER every SteerEveryMs from a player, only while its rule
// `enemies` is on, and only when every cell's centre is within SteerReachMetres (flat) of where it has the sender.
//
// Enemy animation in group play: the game that holds a trap's enemies (the authority) says their animation controls
// about 17 times a second to the players near, whose games show puppet copies. The payload is the mod's own and opaque:
// the server and the client never read it. Types 116 and 117, same rule (`enemies`) as STEER.
//   ACT     116  player -> server: 8 u64 player id | 16 u32 sequence | 20 u16 payload bytes (1..ActMax)
//                | 22 reserved[2] (zero) | 24 payload
//   ACTED   117  server -> player: as ACT with the source (the server's record of the sender) in place of the player id
// Sound and voice from other players' bodies (mod/soundsync.h; SOUND 120, SOUNDED 121; the numbers after SHOT 118 and SHOTTED 119 of the
// shot sync): ACT's body (24-byte header, an opaque payload of 1..SoundMax bytes the relay never reads) and the way it is passed on: to the
// players near who are shown the sender and speak this version, never to a linked server. Their own rate, at most one SOUND every
// SoundEveryMs from a player (the relay's relayActEveryMs); no rule of the server's, and none while it has no place for the sender.
// Every datagram is at most ActHeader + ActMax = 1124 bytes. The server takes at most one ACT every ActEveryMs from a
// player, only while its rule `enemies` is on and while it has a place for the sender, and passes it on to the players
// near who are shown him and speak this version (never a linked server's). The sequence rises with each ACT sent.
// Shots in group play (mod/shotsync.h; SHOT 118, SHOTTED 119): a player's own gunfire, seen on the other players' screens. The body
// is ACT's (24-byte header, an opaque payload of 1..ShotMax bytes the relay never reads) and so is the way it is passed on: to the
// players near who are shown the sender and speak this version, never to a linked server. Their own rate, at most one SHOT every
// ShotEveryMs from a player (the relay's relayActEveryMs); no rule of the server's, and none while it has no place for the sender.
// Driven vehicles in group play (mod/drivewire.h; DRIVE 122, DRIVEN 123; 118..121 belong to shots and sound): the owner's input
// bytes and chassis velocities while he drives a truck or bike, so another game can drive a real vehicle the way he does. The body is
// ACT's (24-byte header, an opaque payload of 1..DriveMax bytes the relay never reads) and so is the way it is passed on: to the
// players near who are shown the sender and speak this version, never to a linked server. At most one DRIVE every DriveEveryMs from a
// player (the relay takes one in four fifths of that, for the network's jitter); no rule of the server's, and none while it has no
// place for the sender. An older server refuses both types as unknown, and an older client never sends or reads one.
// A route challenge started together (../docs/ROUTES.md, "Starting together"): RaceStart (111), a player at the start of
// a challenge asks for a start; its serial is the challenge's id (the CRC-32 of its DSR1 string), its target 0, its place
// where he stands (within PingReachMetres of where the server has him). The server answers with RaceGo (112, the same
// serial, the sender as source, the server's place of him) at once to him and to every player near who is shown him and
// within RaceReachMetres of him: each game's countdown starts when it arrives and the run starts RaceCountdownMs later.
// At most one start every RaceEveryMs from one player, on top of the signals' rate; never across a link. An older server
// refuses both kinds as out of range.
// Jobs run as a convoy or a race (../docs/reference/features/jobs.md, "Sync between team members", "Interfaces as built"; kinds
// 113..115, the next few left for hostile mode): JobJoin (113) while a player stands at a job's start, JobEvent (114) one
// event of his run, JobLeave (115) his run is over for the convoy. Serial: the job's digest32 (never 0); place: where he
// stands (within PingReachMetres of where the server has him); target: bits 0..23 the convoy id (JobJoin: 0 or the
// convoy), 24..31 JobJoin's mode (1 coop, 2 race, 3 hostile) / JobEvent's kind (1..JobEventKindLast) / JobLeave's reason
// (1..JobLeaveLast), 32..47 the argument, 48..63 JobEvent's sequence (from 1; 0 for the other two). The server passes
// JobJoin to the players near who are shown the sender (as a ping); a JobJoin naming a convoy makes the sender a member
// (of the group of a member near him, or a new one). A member's JobEvent and JobLeave go also to every member of his
// group, wherever he is; JobLeave ends his membership; a non-member's only to the players near. Their own rate, apart
// from the other signals: one every JobEveryMs and JobsPerMinute a minute (the server: JobBurst in JobBurstMs). Never across a link. An older server refuses
// the kinds as out of range.
// Hostile mode (../docs/reference/features/jobs.md, "Hostile mode"): a job run as a hostile race (JobJoin's mode 3) lets
// its runners shove each other. HostileHit (116) names the runner shoved; its serial is hostileSerial(the convoy id, a
// sequence 1..255), its place where the sender stands. The server passes it to him only while its policy `hostile` is
// on, both last named the same convoy and job with mode 3 (JobJoin, then JobEvent), he is near, shown the sender and
// within HostileReachMetres of him, and (unless the policy `friendly_fire` is on) neither has the other among his
// friends. HostileAck (117), the shoved runner's game's answer when the shove landed (the same serial), names the
// sender and goes to him under the like's rule while both are in that convoy. Their own rate: one every HostileEveryMs
// and HostilePerMinute a minute from one player. Never across a link. An older server refuses both kinds as out of range.
// HostileBattery (118) is a second action under every rule of HostileHit and with the same answer: the named runner's
// game drains its battery, not its stamina. The server passes it only for a job it holds whose rules list the action.
//
// presence[52] is the core's PRESENCE frame (core.cpp) bytes 60..63 (flags, action, phase) and 72..119 (position,
// velocity, yaw, health, stamina, the BYE reason and reserved byte, the vehicle block): the receiver rebuilds the
// 128-byte frame around it and the core's own decoder checks every value. The animation payload is the core's
// (encodeAnimationPayload). State payloads are the adapter's; the mod sends its CARGO events of that kind (crowd.h).
//
// No identifier here is called `near` or `far`: the Windows headers define both as macros.
#include "relay.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
namespace ds::broadcast {
using relay::Buffer;using relay::Error;
constexpr uint16_t Version=2;
constexpr size_t MaxDatagram=1200;
constexpr size_t HelloSize=140,WelcomeSize=76,RefusedSize=24,FetchSize=24,ByeSize=48;
constexpr size_t PublishHeader=32,FrameHeader=20,EntryHeader=28,PresenceBytes=52,StateHeader=24,ShareHeader=44;
constexpr size_t AnimationMax=1100;    // the controls others are sent (held, rose, floats) are at most 1029 bytes
constexpr size_t StateMax=1100;
constexpr size_t StateKinds=4;
constexpr size_t FightSize=44,OfferSize=44,JoinSize=32,StatusSize=24,PostHeader=36,PostMax=1100;
constexpr size_t MarkSize=24;
constexpr uint64_t MarkEveryMs=2000,MarkHourMs=3600000;
constexpr size_t MarksPerHour=30;
constexpr size_t SignalSize=44;
constexpr uint64_t SignalEveryMs=500,SignalMinuteMs=60000;
constexpr size_t SignalsPerMinute=20;
constexpr double PingReachMetres=300,LikeReachMetres=50;
constexpr double RescueReachMetres=8;   // the mod's key reaches 3 m; the rest is movement between two presence updates
constexpr size_t ScanHeader=48,ScanMarkSize=32,ScanMarksMax=32;   // a scan's datagram: at most 1072 bytes
constexpr uint16_t ScanRangeMax=1000;
constexpr double ScanSlackMetres=50;   // a mark a little beyond the range: what the wave reached moves a little
constexpr double CarryReachMetres=8;    // the mod's key reaches 3 m; the rest is movement between two presence updates
constexpr double RaceReachMetres=100;
constexpr uint64_t RaceCountdownMs=5000,RaceEveryMs=10000;   // a start together: the countdown each game counts; one start a player
constexpr double HostileReachMetres=6;  // the mod's shove reaches 3 m; the rest is movement between two presence updates
constexpr uint64_t HostileEveryMs=1000;constexpr size_t HostilePerMinute=30;
// "Cases changed here, read the ledger now" (CasesChanged, kind 80): to the shown players within CasePokeReachMetres of the
// sender, under its own rate (not the pings'): CasePokesPerSecond in any second and CasePokesPerMinute in a minute.
constexpr double CasePokeReachMetres=50;constexpr uint64_t CasePokeSecondMs=1000;constexpr size_t CasePokesPerSecond=4,CasePokesPerMinute=120;
constexpr uint16_t FightRadiusMax=1000;
constexpr size_t SteerHeader=24,SteerGroupBytes=12,SteerPoseBytes=22,SteerGroupsMax=4,SteerPosesMax=12;
constexpr uint64_t SteerEveryMs=400;
constexpr size_t ActHeader=24,ActMax=1100;
constexpr uint64_t ActEveryMs=50;
constexpr size_t ShotHeader=ActHeader,ShotMax=ActMax;   // SHOT / SHOTTED: ACT's layout, their own rate (the shots that others' games replay)
constexpr uint64_t ShotEveryMs=50;
constexpr size_t SoundHeader=ActHeader,SoundMax=ActMax;   // SOUND / SOUNDED: ACT's layout, their own rate (the sounds and voice lines other games play at the body)
constexpr uint64_t SoundEveryMs=100;
constexpr size_t DriveHeader=ActHeader,DriveMax=ActMax;   // DRIVE / DRIVEN: ACT's layout, their own rate
constexpr uint64_t DriveEveryMs=50;
constexpr double SteerCellMetres=128,SteerReachMetres=250;
constexpr uint64_t SteerKeyMax=(uint64_t(1)<<52)-1;
constexpr uint8_t SteerFlagMask=15;
constexpr uint8_t FightVisitorsMax=32;
// Story bosses fought together in group play (mod/storyboss.h, config group_bosses): FightInfo::kind values 110..114
// only. Each kind names one story boss family so players in the same BossBattle share one authoritative health bar and
// never mix with ordinary BT-area catchers (kind 1) or with a different boss.
constexpr uint8_t StoryBossKindFirst=110,StoryBossKindLast=114;
constexpr uint8_t StoryBossCatcher=110,StoryBossWhale=111,StoryBossTitan=112,StoryBossHiggs=113,StoryBossCliff=114;
inline bool storyBossFightKind(uint8_t k){return k>=StoryBossKindFirst&&k<=StoryBossKindLast;}
enum class Type : uint8_t { Hello=1, Welcome, Refused, Roster, Publish, Frame, State, Share, Fetch, Bye, Fight, Offer, Join, Status, Post, Deliver, Mark, Marked, Signal, Signalled,
                            Steer=106, Steered=107, Transfer=115, Act=116, Acted=117, Shot=118, Shotted=119, Sound=120, Sounded=121, Drive=122, Driven=123 };
constexpr uint8_t TypeLast=uint8_t(Type::Signalled);   // the contiguous types; typeKnown has every type
inline bool typeKnown(uint8_t t){return (t>=1&&t<=TypeLast)||t==uint8_t(Type::Steer)||t==uint8_t(Type::Steered)||t==uint8_t(Type::Transfer)||t==uint8_t(Type::Act)||t==uint8_t(Type::Acted)||t==uint8_t(Type::Shot)||t==uint8_t(Type::Shotted)||t==uint8_t(Type::Sound)||t==uint8_t(Type::Sounded)||t==uint8_t(Type::Drive)||t==uint8_t(Type::Driven);}
enum class SignalKind : uint8_t { Ping=1, Like=2, QuickChat=3, BloodGive=61, BloodGiven=62, Scan=69, CarryAsk=73, CarryAccept=74, CarryEnd=75, CarryHold=76, CasesChanged=80, RaceStart=111, RaceGo=112, JobJoin=113, JobEvent=114, JobLeave=115, HostileHit=116, HostileAck=117, HostileBattery=118, PullFree=125, PullHelped=126, PullOrBlood=127 };
constexpr uint8_t SignalKindLast=uint8_t(SignalKind::QuickChat);   // the contiguous kinds; signalKindKnown has every kind
constexpr uint64_t QuickChatMax=8;
inline bool signalKindKnown(uint8_t k){return (k>=1&&k<=SignalKindLast)||k==uint8_t(SignalKind::BloodGive)||k==uint8_t(SignalKind::BloodGiven)||k==uint8_t(SignalKind::Scan)
                                              ||(k>=uint8_t(SignalKind::CarryAsk)&&k<=uint8_t(SignalKind::CarryHold))
                                              ||k==uint8_t(SignalKind::CasesChanged)
                                              ||k==uint8_t(SignalKind::RaceStart)||k==uint8_t(SignalKind::RaceGo)
                                              ||(k>=uint8_t(SignalKind::JobJoin)&&k<=uint8_t(SignalKind::HostileBattery))
                                              ||(k>=uint8_t(SignalKind::PullFree)&&k<=uint8_t(SignalKind::PullOrBlood));}
// A signal for one named player (a like, a transfusion and its answer, a carry's messages), not for everyone near (a ping,
// a scan, quick chat: its target is the line, 1..QuickChatMax).
inline bool jobKind(SignalKind k){return k==SignalKind::JobJoin||k==SignalKind::JobEvent||k==SignalKind::JobLeave;}
constexpr uint8_t JobStateNone=0,JobStateHeld=3,JobStateRunning=4;   // of JobJoin's argument (mod/jobs.h State): none, naming no convoy, he wants to play it no more; running, told every JoinRunningMs by who is in a run that takes others
constexpr uint8_t JobEventKindLast=26,JobLeaveLast=4,JobStateLast=8,JobModeLast=3,JobModeHostile=3;
constexpr uint64_t JobEveryMs=250;constexpr size_t JobsPerMinute=120;
// The server's rate for them: JobBurst in any JobBurstMs (twice the player's) and JobsPerMinute. The player's spacing is
// by its own clock; a stall on either side or the network brings two of them closer together, and a refused JobEvent is
// lost to the convoy (a trap's trigger never reaches a member).
constexpr size_t JobBurst=8;constexpr uint64_t JobBurstMs=1000;
constexpr uint32_t JobTeamMask=0xffffff;
// A job signal's target and its fields (bits above).
inline uint64_t jobTarget(uint32_t team,uint8_t kind,uint16_t arg,uint16_t seq){return uint64_t(team&JobTeamMask)|uint64_t(kind)<<24|uint64_t(arg)<<32|uint64_t(seq)<<48;}
inline uint32_t jobTeam(uint64_t t){return uint32_t(t&JobTeamMask);}
inline uint8_t jobField(uint64_t t){return uint8_t(t>>24);}
inline uint16_t jobArg(uint64_t t){return uint16_t(t>>32);}
inline uint16_t jobSeq(uint64_t t){return uint16_t(t>>48);}
inline bool jobSignalValid(SignalKind k,uint64_t t){
    const uint8_t f=jobField(t);
    if(k==SignalKind::JobJoin)return f>=1&&f<=JobModeLast&&jobArg(t)<=JobStateLast&&jobSeq(t)==0;
    if(k==SignalKind::JobEvent)return jobTeam(t)!=0&&f>=1&&f<=JobEventKindLast&&jobSeq(t)!=0;
    return jobTeam(t)!=0&&f>=1&&f<=JobLeaveLast&&jobSeq(t)==0;}
// Hostile mode's kinds (above): the serial is the convoy id (24 bits, not 0) and a sequence (8 bits, not 0).
inline bool hostileKind(SignalKind k){return k==SignalKind::HostileHit||k==SignalKind::HostileAck||k==SignalKind::HostileBattery;}
inline uint32_t hostileSerial(uint32_t team,uint8_t seq){return (team&JobTeamMask)<<8|seq;}
inline uint32_t hostileTeam(uint32_t serial){return serial>>8;}
inline uint8_t hostileSeq(uint32_t serial){return uint8_t(serial&0xff);}
inline bool signalTargeted(SignalKind k){return k!=SignalKind::Ping&&k!=SignalKind::Scan&&k!=SignalKind::QuickChat&&k!=SignalKind::CasesChanged&&k!=SignalKind::RaceStart&&k!=SignalKind::RaceGo&&!jobKind(k);}
enum class ScanMarkKind : uint8_t { Bt=1, Cargo=2 };
constexpr uint8_t ScanMarkKindLast=uint8_t(ScanMarkKind::Cargo);
enum class FightOp : uint8_t { Open=1, Close=2 };
// Yield (owner to server): the owner of an opt-in handoff fight asks the server to hand it to one of its eligible visitors (Join::owner
// names the successor) and stays in it as a visitor (the boss runs in the game of the Sam it is nearest, mod/fights.h).
enum class JoinOp : uint8_t { Join=1, Leave=2, Yield=3 };
// What the server says of a fight (STATUS): to the owner Open (it holds the fight; how many visitors) or Off (this
// server takes no fights); to a player who asked to join Joined, or why not (Full, NoFight, Far, Busy: he owns or visits
// another); to a visitor the end of his visit (Closed by the owner, Gone: the owner left or went silent, Released: he
// went out of reach, Left: he asked).
enum class FightStatus : uint8_t { Open=1, Joined, Full, NoFight, Far, Busy, Closed, Gone, Released, Left, Off };
constexpr uint8_t FightStatusLast=uint8_t(FightStatus::Off);
enum class Refusal : uint8_t { None=0, Full=1, IdInUse=2, Build=3 };
enum class StateKind : uint8_t { Name=1, Gear=2, Carry=3, Places=4 };   // state kinds
enum Part : uint8_t { HasPresence=1, HasAnimation=2 };
enum class Show : uint8_t { Everyone=0, Friends=1, Nobody=2 };         // who a player wants to be shown (HELLO byte 65)
using Presence=std::array<uint8_t,PresenceBytes>;
using Versions=std::array<uint32_t,StateKinds>;
using BuildId=std::array<uint8_t,16>;
struct Hello { relay::Hello base; uint32_t game=0; BuildId build{}; uint64_t t0=0; Show show=Show::Everyone; };
struct Welcome { relay::Welcome base; uint64_t t0=0,serverTime=0; Versions versions{}; uint16_t fullMetres=0,animationMetres=0,intervalMs=0,otherBuild=0,budget=0; };
struct Refused { uint64_t id=0; uint32_t sequence=0; Refusal reason=Refusal::None; };
// An update: what PUBLISH carries up and what one FRAME entry carries down. payload pointers point into the datagram.
struct Update {
    uint64_t player=0;                 // PUBLISH: the sender's own id (checked against its address); FRAME: the source
    uint32_t sequence=0; uint64_t stamp=0; uint8_t parts=0; uint16_t generation=0;
    const uint8_t* presence=nullptr;   // PresenceBytes, when parts has HasPresence
    const uint8_t* animation=nullptr; size_t animationSize=0;
};
struct Frame { uint64_t serverTime=0; std::vector<Update> entries; };
struct StatePost { uint64_t player=0; StateKind kind=StateKind::Name; uint32_t version=0; const uint8_t* payload=nullptr; size_t size=0; };
struct Share { uint64_t source=0; StateKind kind=StateKind::Name; uint32_t version=0; uint16_t generation=0; Versions versions{}; const uint8_t* payload=nullptr; size_t size=0; };
struct Fetch { uint64_t player=0,source=0; };
// A fight as its owner announces it and the server offers it: place in the axes of the core's State (metres).
struct FightInfo { bool handoff=false; uint32_t fight=0; uint8_t kind=0,most=0; uint16_t radius=0; std::array<double,3> place{}; uint32_t area=0; };
struct Fight { uint64_t player=0; FightOp op=FightOp::Open; FightInfo info; };
struct Offer { uint64_t owner=0; uint8_t visitors=0; FightInfo info; };
struct Join { uint64_t player=0,owner=0; uint32_t fight=0; JoinOp op=JoinOp::Join; bool takeover=false; };
struct Status { uint64_t owner=0; uint32_t fight=0; FightStatus status=FightStatus::Open; uint8_t visitors=0; };
// POST up (player: the sender's own id) and DELIVER down (player: the source). payload points into the datagram.
struct Post { uint64_t player=0,owner=0; uint32_t fight=0,version=0; const uint8_t* payload=nullptr; size_t size=0; };
// A bug mark: MARK up (player: the sender's own id) and MARKED down (player: the source).
struct Mark { uint64_t player=0; uint32_t mark=0; };
// A ping or a like: SIGNAL up (player: the sender's own id) and SIGNALLED down (player: the source). place in the axes
// of the core's State (metres).
// A scan's marks (kind Scan only; every other kind has none and range 0): place in the same axes.
struct ScanMark { ScanMarkKind kind=ScanMarkKind::Bt; std::array<double,3> place{}; std::array<uint8_t,16> id{}; };
struct Signal { uint64_t player=0; SignalKind kind=SignalKind::Ping; uint32_t serial=0; uint64_t target=0; std::array<double,3> place{};
                uint16_t range=0; std::vector<ScanMark> marks; };
// Enemy poses one game says: STEER up (player: the sender's own id) and STEERED down (player: the
// source). Positions in the game's axes (metres), heading in radians, distance in decimetres.
struct SteerPose { uint64_t key=0; std::array<double,3> position{}; double heading=0; uint8_t flags=0;
    bool operator==(const SteerPose& o) const {return key==o.key&&position==o.position&&heading==o.heading&&flags==o.flags;} };
struct SteerGroup { int32_t x=0,y=0; uint16_t distance=0; std::vector<SteerPose> poses;
    bool operator==(const SteerGroup& o) const {return x==o.x&&y==o.y&&distance==o.distance&&poses==o.poses;} };
struct Steer { uint64_t player=0; uint32_t sequence=0; std::vector<SteerGroup> groups; };
// An enemy animation payload (ACT up, ACTED down): opaque bytes. On decode `payload` points into the datagram.
struct Act { uint64_t player=0; uint32_t sequence=0; const uint8_t* payload=nullptr; size_t size=0; };
// The cell of a place (the game's axes) and the centre of a cell.
inline std::array<int32_t,2> steerCell(const std::array<double,3>& p){return {int32_t(std::floor(p[0]/SteerCellMetres)),int32_t(std::floor(p[1]/SteerCellMetres))};}
inline std::array<double,2> steerCentre(int32_t x,int32_t y){return {(double(x)+0.5)*SteerCellMetres,(double(y)+0.5)*SteerCellMetres};}
// Relay election: old owner/fight, successor and new fight description, committed owner snapshot.
struct Transfer { uint64_t previous=0,owner=0; uint32_t fight=0; FightInfo info; Buffer state; };
struct Message {
    Type type=Type::Hello; Hello hello; Welcome welcome; Refused refused; relay::Roster roster; Update publish; Frame frame;
    StatePost state; Share share; Fetch fetch; relay::Bye bye;
    Fight fight; Offer offer; Join join; Status status; Post post; Mark mark; Signal signal; Steer steer; Transfer transfer; Act act;
};
// The version of a datagram's envelope (0 when it is no envelope at all): the server's dispatch.
inline uint16_t versionOf(const uint8_t* b,size_t n){
    if(!b||n<relay::HeaderSize||relay::detail::get(b,4)!=relay::Magic)return 0;
    return uint16_t(relay::detail::get(b+4,2));}
// Serial-number order for 32-bit counters: a is later than b.
inline bool later(uint32_t a,uint32_t b){return a!=b&&uint32_t(a-b)<0x80000000u;}
inline bool later16(uint16_t a,uint16_t b){return a!=b&&uint16_t(a-b)<0x8000u;}
namespace detail {
using relay::detail::put;using relay::detail::get;using relay::detail::need;
inline Buffer start(Type t,size_t size){Buffer b;b.reserve(size);put(b,relay::Magic,4);put(b,Version,2);b.push_back(uint8_t(t));b.push_back(0);return b;}
// Version 1's encoders and parser for the parts the two versions share, with the version field swapped.
inline Buffer asVersion(Buffer b,uint16_t v){b[4]=uint8_t(v);b[5]=uint8_t(v>>8);return b;}
inline Error parseShared(const uint8_t* b,size_t size,relay::Type type,relay::Message& m){
    Buffer copy(b,b+size);copy[4]=1;copy[5]=0;copy[6]=uint8_t(type);return relay::parse(copy.data(),copy.size(),m);}
inline void putVersions(Buffer& b,const Versions& v){for(auto x:v)put(b,x,4);}
inline Versions getVersions(const uint8_t* p){Versions v{};for(size_t i=0;i<StateKinds;++i)v[i]=uint32_t(get(p+4*i,4));return v;}
inline bool kindValid(uint8_t k){return k>=1&&k<=StateKinds;}
// An animation payload's shape as far as the server needs it: [u8 n <= 32][held n][rose n]...
inline bool animationShape(const uint8_t* p,size_t n){return n>=1&&n<=AnimationMax&&p[0]<=32&&size_t(1)+2*size_t(p[0])<=n;}
}
// Encoders throw invalid_argument for a message the wire cannot carry.
inline Buffer encode(const Hello& h){
    using namespace detail;need(h.t0<=(1ull<<53),"broadcast: t0");need(h.show<=Show::Nobody,"broadcast: show");
    auto b=asVersion(relay::encode(h.base),Version);b.reserve(HelloSize);b[65]=uint8_t(h.show);
    put(b,h.game,4);b.insert(b.end(),h.build.begin(),h.build.end());put(b,h.t0,8);return b;}
inline Buffer encode(const Welcome& w){
    using namespace detail;need(w.t0<=(1ull<<53)&&w.serverTime<=(1ull<<53),"broadcast: time");
    auto b=asVersion(relay::encode(w.base),Version);b.reserve(WelcomeSize);
    put(b,w.t0,8);put(b,w.serverTime,8);putVersions(b,w.versions);
    put(b,w.fullMetres,2);put(b,w.animationMetres,2);put(b,w.intervalMs,2);put(b,w.otherBuild,2);put(b,w.budget,2);put(b,0,2);return b;}
inline Buffer encode(const Refused& r){
    using namespace detail;need(r.id!=0,"broadcast: player id 0");need(r.reason>=Refusal::Full&&r.reason<=Refusal::Build,"broadcast: reason");
    auto b=start(Type::Refused,RefusedSize);put(b,r.id,8);put(b,r.sequence,4);b.push_back(uint8_t(r.reason));put(b,0,3);return b;}
inline Buffer encodeRoster(const relay::Roster& r){return detail::asVersion(relay::encode(r),Version);}
inline Buffer encodeBye(const relay::Bye& y){auto b=detail::asVersion(relay::encode(y),Version);b[6]=uint8_t(Type::Bye);return b;}
inline size_t updateSize(const Update& u){return (u.parts&HasPresence?PresenceBytes:0)+(u.parts&HasAnimation?u.animationSize:0);}
inline void checkUpdate(const Update& u){
    using namespace detail;
    need(u.player!=0,"broadcast: player id 0");need(u.parts&&!(u.parts&~3),"broadcast: parts");need(u.stamp<=(1ull<<53),"broadcast: stamp");
    need(!(u.parts&HasPresence)||u.presence,"broadcast: presence");
    need(u.parts&HasAnimation?(u.animation&&animationShape(u.animation,u.animationSize)):u.animationSize==0,"broadcast: animation");}
inline Buffer encodePublish(const Update& u){
    using namespace detail;checkUpdate(u);
    auto b=start(Type::Publish,PublishHeader+updateSize(u));put(b,u.player,8);put(b,u.sequence,4);b.push_back(u.parts);b.push_back(0);
    put(b,u.animationSize,2);put(b,u.stamp,8);
    if(u.parts&HasPresence)b.insert(b.end(),u.presence,u.presence+PresenceBytes);
    if(u.parts&HasAnimation)b.insert(b.end(),u.animation,u.animation+u.animationSize);
    return b;}
// FRAME, built entry by entry by the server: begin, append while it fits, finish with the count and the time.
inline size_t entrySize(const Update& u){return EntryHeader+updateSize(u);}
inline void beginFrame(Buffer& b){b.clear();b=detail::start(Type::Frame,MaxDatagram);detail::put(b,0,8);b.push_back(0);detail::put(b,0,3);}
inline void appendEntry(Buffer& b,const Update& u){
    using namespace detail;checkUpdate(u);need(b.size()+entrySize(u)<=MaxDatagram&&b[16]<255,"broadcast: frame full");
    put(b,u.player,8);put(b,u.sequence,4);put(b,u.stamp,8);b.push_back(u.parts);b.push_back(0);put(b,u.animationSize,2);put(b,u.generation,2);put(b,0,2);
    if(u.parts&HasPresence)b.insert(b.end(),u.presence,u.presence+PresenceBytes);
    if(u.parts&HasAnimation)b.insert(b.end(),u.animation,u.animation+u.animationSize);
    ++b[16];}
inline void finishFrame(Buffer& b,uint64_t serverTime){
    detail::need(b.size()>FrameHeader&&b[16]>0&&serverTime<=(1ull<<53),"broadcast: frame");
    for(unsigned i=0;i<8;++i)b[8+i]=uint8_t(serverTime>>(8*i));}
inline Buffer encode(const StatePost& s){
    using namespace detail;need(s.player!=0,"broadcast: player id 0");need(kindValid(uint8_t(s.kind)),"broadcast: kind");need(s.version!=0,"broadcast: version");
    need(s.payload&&s.size>=1&&s.size<=StateMax,"broadcast: state size");
    auto b=start(Type::State,StateHeader+s.size);put(b,s.player,8);b.push_back(uint8_t(s.kind));b.push_back(0);put(b,s.size,2);put(b,s.version,4);
    b.insert(b.end(),s.payload,s.payload+s.size);return b;}
inline Buffer encode(const Share& s){
    using namespace detail;need(s.source!=0,"broadcast: player id 0");need(kindValid(uint8_t(s.kind)),"broadcast: kind");
    need((s.version==0)==(s.size==0)&&s.size<=StateMax&&(!s.size||s.payload),"broadcast: state size");
    need(s.versions[size_t(s.kind)-1]==s.version,"broadcast: versions");
    auto b=start(Type::Share,ShareHeader+s.size);put(b,s.source,8);b.push_back(uint8_t(s.kind));b.push_back(0);put(b,s.size,2);put(b,s.version,4);
    put(b,s.generation,2);put(b,0,2);putVersions(b,s.versions);if(s.size)b.insert(b.end(),s.payload,s.payload+s.size);return b;}
inline Buffer encode(const Fetch& f){
    using namespace detail;need(f.player!=0&&f.source!=0,"broadcast: player id 0");
    auto b=start(Type::Fetch,FetchSize);put(b,f.player,8);put(b,f.source,8);return b;}
namespace detail {
inline bool fightValid(const FightInfo& f){
    return f.fight!=0&&f.kind!=0&&f.most>=1&&f.most<=FightVisitorsMax&&f.radius>=1&&f.radius<=FightRadiusMax&&relay::positionValid(f.place);}
// FIGHT and OFFER share their layout from byte 16: fight, a byte (op or visitors now), kind, most, radius, place, area.
inline Buffer fightBody(Type t,uint64_t who,uint8_t third,const FightInfo& f){
    auto b=start(t,FightSize);put(b,who,8);put(b,f.fight,4);b.push_back(third);b.push_back(f.kind);b.push_back(f.most);b.push_back(f.handoff?1:0);
    put(b,f.radius,2);put(b,0,2);for(double x:f.place)put(b,uint32_t(int32_t(std::llround(x*100))),4);put(b,f.area,4);return b;}
inline Error fightOf(const uint8_t* b,FightInfo& f){
    if(b[23]>1||get(b+26,2))return Error::Reserved;
    f.handoff=b[23]!=0;f.fight=uint32_t(get(b+16,4));f.kind=b[21];f.most=b[22];f.radius=uint16_t(get(b+24,2));f.area=uint32_t(get(b+40,4));
    for(unsigned i=0;i<3;++i)f.place[i]=int32_t(uint32_t(get(b+28+4*i,4)))/100.;
    return fightValid(f)?Error::None:Error::Range;}
inline Buffer postBody(Type t,const Post& p){
    need(p.player!=0&&p.owner!=0,"broadcast: player id 0");need(p.fight!=0&&p.version!=0,"broadcast: fight");
    need(p.payload&&p.size>=1&&p.size<=PostMax,"broadcast: post size");
    auto b=start(t,PostHeader+p.size);put(b,p.player,8);put(b,p.owner,8);put(b,p.fight,4);put(b,p.version,4);put(b,p.size,2);put(b,0,2);
    b.insert(b.end(),p.payload,p.payload+p.size);return b;}
}
inline Buffer encode(const Fight& f){
    using namespace detail;need(f.player!=0,"broadcast: player id 0");need(f.op==FightOp::Open||f.op==FightOp::Close,"broadcast: fight op");
    need(fightValid(f.info),"broadcast: fight");return fightBody(Type::Fight,f.player,uint8_t(f.op),f.info);}
inline Buffer encode(const Offer& o){
    using namespace detail;need(o.owner!=0,"broadcast: player id 0");need(fightValid(o.info)&&o.visitors<=FightVisitorsMax,"broadcast: offer");
    return fightBody(Type::Offer,o.owner,o.visitors,o.info);}
inline Buffer encode(const Join& j){
    using namespace detail;need(j.player!=0&&j.owner!=0,"broadcast: player id 0");need(j.fight!=0,"broadcast: fight");
    need(j.op==JoinOp::Join||j.op==JoinOp::Leave||j.op==JoinOp::Yield,"broadcast: join op");
    auto b=start(Type::Join,JoinSize);put(b,j.player,8);put(b,j.owner,8);put(b,j.fight,4);b.push_back(uint8_t(j.op));b.push_back(j.takeover?1:0);put(b,0,2);return b;}
inline Buffer encode(const Status& s){
    using namespace detail;need(s.owner!=0&&s.fight!=0,"broadcast: fight");
    need(uint8_t(s.status)>=1&&uint8_t(s.status)<=FightStatusLast&&s.visitors<=FightVisitorsMax,"broadcast: status");
    auto b=start(Type::Status,StatusSize);put(b,s.owner,8);put(b,s.fight,4);b.push_back(uint8_t(s.status));b.push_back(s.visitors);put(b,0,2);return b;}
inline Buffer encode(const Transfer& t){
    using namespace detail;need(t.previous&&t.owner&&t.fight&&t.state.size()<=1076,"broadcast: transfer");
    auto b=fightBody(Type::Transfer,t.owner,0,t.info);put(b,t.previous,8);put(b,t.fight,4);put(b,t.state.size(),2);put(b,0,2);
    b.insert(b.end(),t.state.begin(),t.state.end());return b;}
inline Buffer encodePost(const Post& p){return detail::postBody(Type::Post,p);}
inline Buffer encodeDeliver(const Post& p){return detail::postBody(Type::Deliver,p);}
namespace detail {
inline Buffer markBody(Type t,const Mark& k){
    need(k.player!=0,"broadcast: player id 0");need(k.mark!=0,"broadcast: mark 0");
    auto b=start(t,MarkSize);put(b,k.player,8);put(b,k.mark,4);put(b,0,4);return b;}
}
inline Buffer encodeMark(const Mark& k){return detail::markBody(Type::Mark,k);}
inline Buffer encodeMarked(const Mark& k){return detail::markBody(Type::Marked,k);}
namespace detail {
inline bool scanMarkValid(const Signal& s,const ScanMark& k){
    if(uint8_t(k.kind)<1||uint8_t(k.kind)>ScanMarkKindLast||!relay::positionValid(k.place))return false;
    double d=0;for(int i=0;i<3;++i)d+=(k.place[i]-s.place[i])*(k.place[i]-s.place[i]);
    const double reach=double(s.range)+ScanSlackMetres;return d<=reach*reach;}
inline bool signalValid(const Signal& s){
    if(!s.player||!s.serial||!relay::positionValid(s.place))return false;
    if(!signalKindKnown(uint8_t(s.kind)))return false;
    if(s.kind==SignalKind::Scan){
        if(s.target!=0||s.range<1||s.range>ScanRangeMax||s.marks.size()>ScanMarksMax)return false;
        for(auto& k:s.marks)if(!scanMarkValid(s,k))return false;
        return true;}
    if(s.range||!s.marks.empty())return false;
    if(s.kind==SignalKind::Ping)return s.target==0;
    if(s.kind==SignalKind::QuickChat)return s.target>=1&&s.target<=QuickChatMax;
    if(s.kind==SignalKind::CasesChanged)return s.target==0;   // names nobody and carries nothing: the receiver reads the ledger
    if(s.kind==SignalKind::RaceStart||s.kind==SignalKind::RaceGo)return s.target==0;   // a start together names nobody
#ifndef MUTANT_BCAST_WIRE_JOB
    if(jobKind(s.kind))return jobSignalValid(s.kind,s.target);
#else
    if(jobKind(s.kind))return true;
#endif
    if(hostileKind(s.kind)&&(!hostileTeam(s.serial)||!hostileSeq(s.serial)))return false;
    return s.target!=0&&s.target!=s.player;}
inline void putPlace(Buffer& b,const std::array<double,3>& p){for(double x:p){put(b,uint32_t(int32_t(std::llround(x*100))),4);}}
inline Buffer signalBody(Type t,const Signal& s){
    need(s.player!=0,"broadcast: player id 0");need(signalValid(s),"broadcast: signal");
    const bool scan=s.kind==SignalKind::Scan;
    auto b=start(t,scan?ScanHeader+ScanMarkSize*s.marks.size():SignalSize);put(b,s.player,8);b.push_back(uint8_t(s.kind));put(b,0,3);put(b,s.serial,4);put(b,s.target,8);
    putPlace(b,s.place);
    if(scan){put(b,s.marks.size(),2);put(b,s.range,2);
        for(auto& k:s.marks){b.push_back(uint8_t(k.kind));put(b,0,3);putPlace(b,k.place);b.insert(b.end(),k.id.begin(),k.id.end());}}
    return b;}
}
inline Buffer encodeSignal(const Signal& s){return detail::signalBody(Type::Signal,s);}
inline Buffer encodeSignalled(const Signal& s){return detail::signalBody(Type::Signalled,s);}
namespace detail {
// A cell index the wire can carry: its centre within the 100 km of every place.
inline bool steerCellValid(int32_t c){return c>=-int32_t(relay::PositionMax/SteerCellMetres)-1&&c<=int32_t(relay::PositionMax/SteerCellMetres);}
inline bool steerPoseValid(const SteerPose& p){
    if(!p.key||p.key>SteerKeyMax||p.flags>SteerFlagMask||!std::isfinite(p.heading)||std::fabs(p.heading)>3.1416)return false;
    for(double x:p.position)if(!std::isfinite(x)||std::fabs(x)>relay::PositionMax)return false;
    return true;}
inline bool steerValid(const Steer& s){
    if(!s.player||s.groups.empty()||s.groups.size()>SteerGroupsMax)return false;
    size_t poses=0;std::vector<uint64_t> keys;
    for(size_t i=0;i<s.groups.size();++i){
        auto& g=s.groups[i];
        if(!steerCellValid(g.x)||!steerCellValid(g.y))return false;
        if(i&&!(s.groups[i-1].x<g.x||(s.groups[i-1].x==g.x&&s.groups[i-1].y<g.y)))return false;
        poses+=g.poses.size();if(poses>SteerPosesMax)return false;
        for(size_t k=0;k<g.poses.size();++k){
            if(!steerPoseValid(g.poses[k]))return false;
            if(k&&g.poses[k].key<=g.poses[k-1].key)return false;
            keys.push_back(g.poses[k].key);}}
    std::sort(keys.begin(),keys.end());
    return std::adjacent_find(keys.begin(),keys.end())==keys.end();}
inline Buffer steerBody(Type t,const Steer& s){
    need(steerValid(s),"broadcast: steer");
    size_t poses=0;for(auto& g:s.groups)poses+=g.poses.size();
    auto b=start(t,SteerHeader+s.groups.size()*SteerGroupBytes+poses*SteerPoseBytes);
    put(b,s.player,8);put(b,s.sequence,4);b.push_back(uint8_t(s.groups.size()));b.push_back(uint8_t(poses));put(b,0,2);
    for(auto& g:s.groups){put(b,uint32_t(g.x),4);put(b,uint32_t(g.y),4);put(b,g.distance,2);b.push_back(uint8_t(g.poses.size()));b.push_back(0);}
    for(auto& g:s.groups)for(auto& p:g.poses){
        put(b,p.key,7);for(double x:p.position)put(b,uint32_t(int32_t(std::llround(x*100))),4);
        put(b,uint16_t(int16_t(std::lround(std::max(-1.,std::min(1.,p.heading/3.14159265358979323846))*32767))),2);b.push_back(p.flags);}
    return b;}
inline Buffer actBody(Type t,const Act& a){
    need(a.player&&a.payload&&a.size>=1&&a.size<=ActMax,"broadcast: act");
    auto b=start(t,ActHeader+a.size);put(b,a.player,8);put(b,a.sequence,4);put(b,a.size,2);put(b,0,2);
    b.insert(b.end(),a.payload,a.payload+a.size);return b;}
}
inline Buffer encodeAct(const Act& a){return detail::actBody(Type::Act,a);}
inline Buffer encodeActed(const Act& a){return detail::actBody(Type::Acted,a);}
inline Buffer encodeShot(const Act& a){return detail::actBody(Type::Shot,a);}        // the same body as ACT: an opaque payload
inline Buffer encodeShotted(const Act& a){return detail::actBody(Type::Shotted,a);}
inline Buffer encodeSound(const Act& a){return detail::actBody(Type::Sound,a);}        // the same body as ACT: an opaque payload
inline Buffer encodeSounded(const Act& a){return detail::actBody(Type::Sounded,a);}
inline Buffer encodeDrive(const Act& a){return detail::actBody(Type::Drive,a);}      // the same body as ACT: an opaque payload
inline Buffer encodeDriven(const Act& a){return detail::actBody(Type::Driven,a);}
inline Buffer encodeSteer(const Steer& s){return detail::steerBody(Type::Steer,s);}
inline Buffer encodeSteered(const Steer& s){return detail::steerBody(Type::Steered,s);}
// The size a STEER or STEERED of these groups takes on the wire.
inline size_t steerSize(const Steer& s){size_t n=SteerHeader+s.groups.size()*SteerGroupBytes;for(auto& g:s.groups)n+=g.poses.size()*SteerPoseBytes;return n;}


// Refused whole: another magic or version, an unknown type, a nonzero reserved byte, a size that is not the type's, a
// player id 0, a part, kind, count or length out of range, entries that do not fill a FRAME exactly.
inline Error parse(const uint8_t* b,size_t n,Message& m){
    using namespace detail;
    if(!b||n<relay::HeaderSize||n>MaxDatagram)return Error::Length;
    if(get(b,4)!=relay::Magic)return Error::Magic;
#ifndef MUTANT_BCAST_WIRE_VERSION
    if(get(b+4,2)!=Version)return Error::Version;
#endif
    if(!typeKnown(b[6]))return Error::Type;
    if(b[7])return Error::Reserved;
    m.type=Type(b[6]);
    auto exact=[&](size_t size){
#ifndef MUTANT_BCAST_WIRE_LENGTH
        return n==size;
#else
        return n>=size;
#endif
    };
    // An update's parts and lengths, from the bytes at p (parts) and q (animation bytes); `rest` bytes follow its header.
    auto update=[&](uint8_t parts,uint8_t reserved,size_t animation,size_t rest)->Error{
        if(!parts||(parts&~3)||reserved)return parts&~3||reserved?Error::Reserved:Error::Range;
        if(!(parts&HasAnimation)&&animation)return Error::Range;
        if((parts&HasAnimation)&&(animation<1||animation>AnimationMax))return Error::Range;
        size_t want=(parts&HasPresence?PresenceBytes:0)+animation;
        return rest<want?Error::Length:Error::None;};
    switch(m.type){
    case Type::Hello:{
        if(!exact(HelloSize))return Error::Length;
        // Byte 65 is version 1's reserved byte: the choice is read here, and version 1's parser sees it zero.
#ifndef MUTANT_BCAST_WIRE_SHOW
        if(b[65]>uint8_t(Show::Nobody))return Error::Range;
#endif
        uint8_t head[112];std::memcpy(head,b,112);head[65]=0;
        relay::Message shared;auto e=parseShared(head,112,relay::Type::Hello,shared);if(e!=Error::None)return e;
        m.hello.base=std::move(shared.hello);m.hello.game=uint32_t(get(b+112,4));std::memcpy(m.hello.build.data(),b+116,16);m.hello.t0=get(b+132,8);
        m.hello.show=Show(b[65]);
        if(m.hello.t0>(1ull<<53))return Error::Range;
        return Error::None;}
    case Type::Welcome:{
        if(!exact(WelcomeSize))return Error::Length;
        relay::Message shared;auto e=parseShared(b,32,relay::Type::Welcome,shared);if(e!=Error::None)return e;
        auto& w=m.welcome;w.base=shared.welcome;w.t0=get(b+32,8);w.serverTime=get(b+40,8);w.versions=getVersions(b+48);
        w.fullMetres=uint16_t(get(b+64,2));w.animationMetres=uint16_t(get(b+66,2));w.intervalMs=uint16_t(get(b+68,2));w.otherBuild=uint16_t(get(b+70,2));w.budget=uint16_t(get(b+72,2));
        if(get(b+74,2))return Error::Reserved;
        if(w.t0>(1ull<<53)||w.serverTime>(1ull<<53))return Error::Range;
        return Error::None;}
    case Type::Refused:{
        if(!exact(RefusedSize))return Error::Length;
        Refused r;r.id=get(b+8,8);if(!r.id)return Error::Range;r.sequence=uint32_t(get(b+16,4));
        if(b[20]<1||b[20]>3)return Error::Range;
        if(get(b+21,3))return Error::Reserved;
        r.reason=Refusal(b[20]);m.refused=r;return Error::None;}
    case Type::Roster:{
        relay::Message shared;auto e=parseShared(b,n,relay::Type::Roster,shared);if(e!=Error::None)return e;
        m.roster=std::move(shared.roster);return Error::None;}
    case Type::Publish:{
        if(n<PublishHeader)return Error::Length;
        Update u;u.player=get(b+8,8);if(!u.player)return Error::Range;
        u.sequence=uint32_t(get(b+16,4));u.parts=b[20];u.animationSize=size_t(get(b+22,2));u.stamp=get(b+24,8);
        if(u.stamp>(1ull<<53))return Error::Range;
        auto e=update(u.parts,b[21],u.animationSize,n-PublishHeader);if(e!=Error::None)return e;
        if(n!=PublishHeader+updateSize(u))return Error::Length;
        size_t o=PublishHeader;
        if(u.parts&HasPresence){u.presence=b+o;o+=PresenceBytes;}
        if(u.parts&HasAnimation){u.animation=b+o;if(!animationShape(u.animation,u.animationSize))return Error::Range;}
        m.publish=u;return Error::None;}
    case Type::Frame:{
        if(n<FrameHeader+EntryHeader)return Error::Length;
        Frame f;f.serverTime=get(b+8,8);if(f.serverTime>(1ull<<53))return Error::Range;
        size_t count=b[16];if(!count)return Error::Range;
        if(b[17]||b[18]||b[19])return Error::Reserved;
        size_t o=FrameHeader;
        for(size_t i=0;i<count;++i){
            if(o+EntryHeader>n)return Error::Length;
            Update u;u.player=get(b+o,8);if(!u.player)return Error::Range;
            u.sequence=uint32_t(get(b+o+8,4));u.stamp=get(b+o+12,8);u.parts=b[o+20];u.animationSize=size_t(get(b+o+22,2));u.generation=uint16_t(get(b+o+24,2));
            if(u.stamp>(1ull<<53))return Error::Range;
            if(get(b+o+26,2))return Error::Reserved;
            auto e=update(u.parts,b[o+21],u.animationSize,n-o-EntryHeader);if(e!=Error::None)return e;
            o+=EntryHeader;
            if(u.parts&HasPresence){u.presence=b+o;o+=PresenceBytes;}
            if(u.parts&HasAnimation){u.animation=b+o;if(!animationShape(u.animation,u.animationSize))return Error::Range;o+=u.animationSize;}
            f.entries.push_back(u);}
#ifndef MUTANT_BCAST_WIRE_FRAME
        if(o!=n)return Error::Length;
#endif
        m.frame=std::move(f);return Error::None;}
    case Type::State:{
        if(n<=StateHeader)return Error::Length;
        StatePost s;s.player=get(b+8,8);if(!s.player)return Error::Range;
#ifndef MUTANT_BCAST_WIRE_RANGE
        if(!kindValid(b[16]))return Error::Range;
#endif
        if(b[17])return Error::Reserved;
        s.kind=StateKind(b[16]);s.size=size_t(get(b+18,2));s.version=uint32_t(get(b+20,4));
        if(!s.version||s.size<1||s.size>StateMax)return Error::Range;
        if(n!=StateHeader+s.size)return Error::Length;
        s.payload=b+StateHeader;m.state=s;return Error::None;}
    case Type::Share:{
        if(n<ShareHeader)return Error::Length;
        Share s;s.source=get(b+8,8);if(!s.source)return Error::Range;
        if(!kindValid(b[16]))return Error::Range;
        if(b[17]||get(b+26,2))return Error::Reserved;
        s.kind=StateKind(b[16]);s.size=size_t(get(b+18,2));s.version=uint32_t(get(b+20,4));s.generation=uint16_t(get(b+24,2));s.versions=getVersions(b+28);
        if((s.version==0)!=(s.size==0)||s.size>StateMax||s.versions[size_t(s.kind)-1]!=s.version)return Error::Range;
        if(n!=ShareHeader+s.size)return Error::Length;
        s.payload=s.size?b+ShareHeader:nullptr;m.share=s;return Error::None;}
    case Type::Fetch:{
        if(!exact(FetchSize))return Error::Length;
        m.fetch.player=get(b+8,8);m.fetch.source=get(b+16,8);
        if(!m.fetch.player||!m.fetch.source)return Error::Range;
        return Error::None;}
    case Type::Bye:{
        relay::Message shared;auto e=parseShared(b,n,relay::Type::Bye,shared);if(e!=Error::None)return e;
        m.bye=std::move(shared.bye);return Error::None;}
    case Type::Fight:{
        if(!exact(FightSize))return Error::Length;
        auto& f=m.fight;f.player=get(b+8,8);if(!f.player)return Error::Range;
        if(b[20]!=uint8_t(FightOp::Open)&&b[20]!=uint8_t(FightOp::Close))return Error::Range;
        f.op=FightOp(b[20]);return fightOf(b,f.info);}
    case Type::Offer:{
        if(!exact(OfferSize))return Error::Length;
        auto& o=m.offer;o.owner=get(b+8,8);if(!o.owner)return Error::Range;
        o.visitors=b[20];if(o.visitors>FightVisitorsMax)return Error::Range;
        return fightOf(b,o.info);}
    case Type::Join:{
        if(!exact(JoinSize))return Error::Length;
        auto& j=m.join;j.player=get(b+8,8);j.owner=get(b+16,8);j.fight=uint32_t(get(b+24,4));
        if(b[29]>1||get(b+30,2))return Error::Reserved;
        j.takeover=b[29]!=0;
        if(!j.player||!j.owner||!j.fight||(b[28]!=uint8_t(JoinOp::Join)&&b[28]!=uint8_t(JoinOp::Leave)&&b[28]!=uint8_t(JoinOp::Yield)))return Error::Range;
        j.op=JoinOp(b[28]);return Error::None;}
    case Type::Transfer:{
        if(n<60||n>1136)return Error::Length;
        auto& t=m.transfer;t.owner=get(b+8,8);t.previous=get(b+44,8);t.fight=uint32_t(get(b+52,4));
        if(b[20]||get(b+58,2))return Error::Reserved;
        if(!t.owner||!t.previous||!t.fight)return Error::Range;
        if(n!=60+get(b+56,2))return Error::Length;
        auto e=fightOf(b,t.info);if(e!=Error::None)return e;
        t.state.assign(b+60,b+n);return Error::None;}
    case Type::Status:{
        if(!exact(StatusSize))return Error::Length;
        auto& s=m.status;s.owner=get(b+8,8);s.fight=uint32_t(get(b+16,4));
        if(get(b+22,2))return Error::Reserved;
#ifndef MUTANT_BCAST_WIRE_FIGHT
        if(!s.owner||!s.fight||b[20]<1||b[20]>FightStatusLast||b[21]>FightVisitorsMax)return Error::Range;
#endif
        s.status=FightStatus(b[20]);s.visitors=b[21];return Error::None;}
    case Type::Post:case Type::Deliver:{
        if(n<=PostHeader)return Error::Length;
        auto& p=m.post;p.player=get(b+8,8);p.owner=get(b+16,8);p.fight=uint32_t(get(b+24,4));p.version=uint32_t(get(b+28,4));p.size=size_t(get(b+32,2));
        if(get(b+34,2))return Error::Reserved;
        if(!p.player||!p.owner||!p.fight||!p.version||p.size<1||p.size>PostMax)return Error::Range;
        if(n!=PostHeader+p.size)return Error::Length;
        p.payload=b+PostHeader;return Error::None;}
    case Type::Mark:case Type::Marked:{
        if(!exact(MarkSize))return Error::Length;
        if(get(b+20,4))return Error::Reserved;
        auto& k=m.mark;k.player=get(b+8,8);k.mark=uint32_t(get(b+16,4));
#ifndef MUTANT_BCAST_WIRE_MARK
        if(!k.player||!k.mark)return Error::Range;
#endif
        return Error::None;}
    case Type::Steer:case Type::Steered:{
        if(n<SteerHeader)return Error::Length;
        auto& s=m.steer;s.player=get(b+8,8);s.sequence=uint32_t(get(b+16,4));s.groups.clear();
        if(get(b+22,2))return Error::Reserved;
        size_t groups=b[20],poses=b[21];
        if(!s.player||groups<1||groups>SteerGroupsMax||poses>SteerPosesMax)return Error::Range;
        if(n!=SteerHeader+groups*SteerGroupBytes+poses*SteerPoseBytes)return Error::Length;
        size_t o=SteerHeader,p=SteerHeader+groups*SteerGroupBytes,counted=0;
        for(size_t i=0;i<groups;++i,o+=SteerGroupBytes){
            SteerGroup g;g.x=int32_t(uint32_t(get(b+o,4)));g.y=int32_t(uint32_t(get(b+o+4,4)));g.distance=uint16_t(get(b+o+8,2));
            if(b[o+11])return Error::Reserved;
            size_t count=b[o+10];counted+=count;if(counted>poses)return Error::Range;
            for(size_t k=0;k<count;++k,p+=SteerPoseBytes){
                SteerPose q;q.key=get(b+p,7);
                for(unsigned a=0;a<3;++a)q.position[a]=int32_t(uint32_t(get(b+p+7+4*a,4)))/100.;
                q.heading=double(int16_t(uint16_t(get(b+p+19,2))))*3.14159265358979323846/32767.;q.flags=b[p+21];
                g.poses.push_back(q);}
            s.groups.push_back(std::move(g));}
        if(counted!=poses)return Error::Range;
#ifndef MUTANT_BCAST_WIRE_STEER
        if(!detail::steerValid(s))return Error::Range;
#endif
        return Error::None;}
    case Type::Act:case Type::Acted:case Type::Shot:case Type::Shotted:case Type::Sound:case Type::Sounded:case Type::Drive:case Type::Driven:{
        if(n<ActHeader)return Error::Length;
        auto& k=m.act;k=Act{};k.player=get(b+8,8);k.sequence=uint32_t(get(b+16,4));k.size=size_t(get(b+20,2));
        if(get(b+22,2))return Error::Reserved;
#ifndef MUTANT_BCAST_WIRE_ACT
        if(!k.player||k.size<1||k.size>ActMax)return Error::Range;
#endif
        if(n!=ActHeader+k.size)return Error::Length;
        k.payload=b+ActHeader;return Error::None;}
    case Type::Signal:case Type::Signalled:{
        if(n<SignalSize)return Error::Length;
        auto& s=m.signal;s=Signal{};
        if(b[16]==uint8_t(SignalKind::Scan)){   // a scan: the ping's bytes, then its marks
            if(n<ScanHeader)return Error::Length;
            const size_t count=size_t(get(b+44,2));
#ifndef MUTANT_BCAST_WIRE_SCAN
            if(count>ScanMarksMax)return Error::Range;
#endif
            if(!exact(ScanHeader+ScanMarkSize*count))return Error::Length;
            s.range=uint16_t(get(b+46,2));
            for(size_t i=0;i<count;++i){const uint8_t* e=b+ScanHeader+ScanMarkSize*i;
                if(get(e+1,3))return Error::Reserved;
                ScanMark k;k.kind=ScanMarkKind(e[0]);for(unsigned j=0;j<3;++j)k.place[j]=int32_t(uint32_t(get(e+4+4*j,4)))/100.;
                std::memcpy(k.id.data(),e+16,16);s.marks.push_back(k);}}
        else if(!exact(SignalSize))return Error::Length;
        if(get(b+17,3))return Error::Reserved;
        s.player=get(b+8,8);s.serial=uint32_t(get(b+20,4));s.target=get(b+24,8);
        for(unsigned i=0;i<3;++i)s.place[i]=int32_t(uint32_t(get(b+32+4*i,4)))/100.;
        if(!signalKindKnown(b[16]))return Error::Range;
        s.kind=SignalKind(b[16]);
#ifndef MUTANT_BCAST_WIRE_SIGNAL
        if(!signalValid(s))return Error::Range;
#endif
        return Error::None;}
    }
    return Error::Type;
}

// The presence block: the core's PRESENCE bytes 60..63 and 72..119 (see the top), and the few fields the server reads.
inline Presence presenceOf(const uint8_t* frame128){Presence p{};std::memcpy(p.data(),frame128+60,4);std::memcpy(p.data()+4,frame128+72,48);return p;}
inline void presenceInto(const uint8_t* block,uint8_t* frame128){std::memcpy(frame128+60,block,4);std::memcpy(frame128+72,block+4,48);}
inline uint16_t presenceFlags(const uint8_t* block){return uint16_t(relay::detail::get(block,2));}
inline std::array<double,3> presencePosition(const uint8_t* block){
    std::array<double,3> p{};for(unsigned i=0;i<3;++i)p[i]=int32_t(uint32_t(relay::detail::get(block+4+4*i,4)))/100.;return p;}
constexpr uint16_t TeleportFlag=32;   // ds::Teleport
}
