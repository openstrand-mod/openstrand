// The lab's puppet.cargo verbs (the Runtime's interpreter is mod_runtime_lab.cpp): one table from a line's first word to the
// handlers that read that verb. The interpreter parses a line once per handler of its verb instead of trying every parser in
// turn. The table is a prefilter: a handler still decides with its own parser whether the line is its own, so an extra word
// costs a parse and a missing one drops the verb (labverbs_test.cpp holds each word and the unknown-verb answer).
#pragma once
#include <string>
#include <vector>

namespace mod::labverbs {
// One value per handler, in the order the interpreter runs them for a line that several handlers read.
enum class Lab{
    PerfRate,PerfShadow,PerfHide,PerfFar,RepTrace,Replay,ReplayLog,RecProbe,WorldCargo,RoomExit,PrivateRoom,
    ReplayCode,ArenaPlan,MuleAt,ArenaLoad,HumanLoad,BossApi,SpawnFront,MState,MReset,SpawnMembers,Authority,
    WorldMules,WorldBts,EnemyHit,MuleEngage,MuleHit,PorterState,StructState,KillGroup,LifeState,EnemyAnim,LastRun,
    JobDoc,BoardState,MemState,PeekQ,AnimSet,BtProbe,Prompt,UiProbe,AnimCopy,AnimVars,WriteWatch,TrapLife,SpawnLab,
    HandsWatch,ArenaKinds,MultiBoss,BossState,UnitCensus,Godmode,HiggsWatch,BossLife,StoryBossHit,PerfMinLod,
    PerfPbd,Give,Hand,ToCart,Delete,Part,Stream,Gear,Upgrade,Supply,VoidOut,Paver,Gazer,GazerWatch,Catcher,CartDel,CartMove,
    CartLink,Cart,CatcherEnd,Rain,UnitLose,Unit,Order,Goal,Finish,Mule,MuleCargo,MuleMove,MuleGoal,MuleGoto,
    Unbuild,Request,Construct,Spawner,BtAreas,Snapshot,List,Create,StorySmall,Deliver,ShelfMove,Facility,
    Asset,HunterTar,HuntShow,VehicleTackle,TimerStart,WarShellTest,ShotTest,Count};
struct Entry{const char* word;Lab lab;};
// Every verb and the handler that reads it (a handler may read several words, a word may have several handlers).
const std::vector<Entry>& table();
// The line's first word (leading blanks skipped), empty for a blank line.
std::string firstWord(const std::string& line);
// The handlers for the line's first word, each once, in handler order; empty for a verb nothing reads.
std::vector<Lab> route(const std::string& line);
}
