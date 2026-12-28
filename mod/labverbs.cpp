#include "labverbs.h"
#include <cstring>
#include "spawners.h"   // the spawner verbs' names (constants), so a new one cannot drift from the table

namespace mod::labverbs {
namespace sp=mod::spawners;
const std::vector<Entry>& table(){
    // Handler order = the order of the interpreter's old inline chain (the order of effects for a line two handlers read).
    static const std::vector<Entry> t={
        {"perfrate",Lab::PerfRate},{"perfshadow",Lab::PerfShadow},{"perfhide",Lab::PerfHide},{"perffar",Lab::PerfFar},{"reptrace",Lab::RepTrace},
        {"replay",Lab::Replay},{"replaylog",Lab::ReplayLog},{"rec",Lab::RecProbe},{"move",Lab::RecProbe},{"field",Lab::RecProbe},
        {"wcargo",Lab::WorldCargo},{"roomexit",Lab::RoomExit},{"roomexit_state",Lab::RoomExit},{"roomload",Lab::RoomExit},
        {"privateroom",Lab::PrivateRoom},{"replaycode",Lab::ReplayCode},{"arenaplan",Lab::ArenaPlan},{"mulecensus",Lab::MuleAt},
        {"muleat_release",Lab::MuleAt},{"muleat_drop",Lab::MuleAt},{"muleat",Lab::MuleAt},{"arenaload",Lab::ArenaLoad},{"arenaloaded",Lab::ArenaLoad},
        {"arenaunload",Lab::ArenaLoad},{"arenascene",Lab::ArenaLoad},{"humanload",Lab::HumanLoad},{"humanrelease",Lab::HumanLoad},
        {"humanat",Lab::HumanLoad},{"cliffrelease",Lab::HumanLoad},{"cliffat",Lab::HumanLoad},{"humanloaded",Lab::HumanLoad},
        {"humanunload",Lab::HumanLoad},{"humanscene",Lab::HumanLoad},{"bosses",Lab::BossApi},{"bossplace",Lab::BossApi},{"bossrelease",Lab::BossApi},
        {"assetspawn",Lab::Asset},{"assetdrop",Lab::Asset},{"spawn",Lab::SpawnFront},{"spawned",Lab::SpawnFront},{"despawn",Lab::SpawnFront},{"mstate",Lab::MState},{"mreset",Lab::MReset},
        {"spawnmembers",Lab::SpawnMembers},{"authority",Lab::Authority},{"worldmules",Lab::WorldMules},{"worldbts",Lab::WorldBts},{"gazerhp",Lab::WorldBts},
        {"enemyhit",Lab::EnemyHit},{"muleengage",Lab::MuleEngage},{"mulehit",Lab::MuleHit},{"porterstate",Lab::PorterState},
        {"structstate",Lab::StructState},{"killgroup",Lab::KillGroup},{"lifestate",Lab::LifeState},{"enemyanim",Lab::EnemyAnim},
        {"lastrun",Lab::LastRun},{"jobdoc",Lab::JobDoc},{"boardstate",Lab::BoardState},{"memstate",Lab::MemState},{"peekq",Lab::PeekQ},
        {"animset",Lab::AnimSet},{"btprobe",Lab::BtProbe},{"prompt",Lab::Prompt},{"uiprobe",Lab::UiProbe},{"animcopy",Lab::AnimCopy},
        {"animvars",Lab::AnimVars},{"watch",Lab::WriteWatch},{"watchreport",Lab::WriteWatch},{"traplife",Lab::TrapLife},{"spawnmode",Lab::SpawnLab},
        {"groundz",Lab::SpawnLab},{"ray",Lab::SpawnLab},{"spotcheck",Lab::SpawnLab},{"spawnpreload",Lab::SpawnLab},{"walkstart",Lab::SpawnLab},{"scenefog",Lab::SpawnLab},{"huntnear",Lab::SpawnLab},
        {"handswatch",Lab::HandsWatch},{"catcherloc",Lab::ArenaKinds},{"multiboss",Lab::MultiBoss},{"bosshit",Lab::BossState},
        {"bossstate",Lab::BossState},{"unitcensus",Lab::UnitCensus},{"godmode",Lab::Godmode},{"higgswatch",Lab::HiggsWatch},{"bosslife",Lab::BossLife},
        {"storybosshit",Lab::StoryBossHit},{"bossstrike",Lab::StoryBossHit},{"bossapplier",Lab::StoryBossHit},{"perfminlod",Lab::PerfMinLod},{"perfpbd",Lab::PerfPbd},{"give",Lab::Give},{"hand",Lab::Hand},
        {"tocart",Lab::ToCart},{"delete",Lab::Delete},{"part",Lab::Part},{"stream",Lab::Stream},{"gear",Lab::Gear},{"upgrade",Lab::Upgrade},
        {"supply",Lab::Supply},{"voidout",Lab::VoidOut},{"paver",Lab::Paver},{"gazer",Lab::Gazer},{"gazerwatch",Lab::GazerWatch},{"catcher",Lab::Catcher},{"cartdel",Lab::CartDel},
        {"cartmove",Lab::CartMove},{"cartlink",Lab::CartLink},{"cart",Lab::Cart},{"catcherend",Lab::CatcherEnd},{"rain",Lab::Rain},
        {"unitlose",Lab::UnitLose},{"unit",Lab::Unit},{"order",Lab::Order},{"goal",Lab::Goal},{"finish",Lab::Finish},{"deliver",Lab::Deliver},{"shelfmove",Lab::ShelfMove},{"facility",Lab::Facility},{"mule",Lab::Mule},
        {"muleat",Lab::MuleCargo},{"mulemove",Lab::MuleMove},{"mulegoal",Lab::MuleGoal},{"mulegoto",Lab::MuleGoto},{"unbuild",Lab::Unbuild},
        {"request",Lab::Request},{"construct",Lab::Construct},{sp::CatcherAt,Lab::Spawner},{sp::CatcherAtMove,Lab::Spawner},
        {sp::CatcherAtEnd,Lab::Spawner},{sp::MuleReinforce,Lab::Spawner},{sp::MuleRelease,Lab::Spawner},{sp::CatcherKeep,Lab::Spawner},
        {sp::GhostKeep,Lab::Spawner},{sp::CatcherKept,Lab::Spawner},{sp::CatcherKeepNear,Lab::Spawner},{sp::ArenaKeep,Lab::Spawner},
        {sp::ArenaDrop,Lab::Spawner},{sp::ArenaRestore,Lab::Spawner},{sp::CatcherFar,Lab::Spawner},{sp::CatcherFarDrop,Lab::Spawner},
        {sp::SceneFact,Lab::Spawner},{sp::MissionCheck,Lab::Spawner},{sp::HumanInv,Lab::Spawner},{sp::WarriorAt,Lab::Spawner},
        {sp::WarriorRelease,Lab::Spawner},{sp::WarriorKeep,Lab::Spawner},{sp::WarriorKept,Lab::Spawner},{sp::WarriorDrop,Lab::Spawner},
        {sp::WarriorRestore,Lab::Spawner},{sp::WarriorBody,Lab::Spawner},{sp::HiggsInv,Lab::Spawner},{sp::HiggsKeep,Lab::Spawner},
        {sp::HiggsKept,Lab::Spawner},{sp::HiggsRestore,Lab::Spawner},{sp::HiggsDrop,Lab::Spawner},{sp::HiggsAt,Lab::Spawner},
        {sp::HiggsRelease,Lab::Spawner},{sp::MissionStart,Lab::Spawner},{"btarea",Lab::BtAreas},{"btarea_drop",Lab::BtAreas},
        {"btarea_state",Lab::BtAreas},{"btat",Lab::BtAreas},{"btinv",Lab::BtAreas},{"btrelease",Lab::BtAreas},{"snapshot",Lab::Snapshot},
        {"list",Lab::List},{"create",Lab::Create},{"titleload",Lab::StorySmall},{"titleflow",Lab::StorySmall},{"roomwake",Lab::StorySmall},{"ordergate",Lab::StorySmall},{"orderhide",Lab::StorySmall},
        {"huntertar",Lab::HunterTar},{"huntshow",Lab::HuntShow},{"vehicletackle",Lab::VehicleTackle},{"timerstart",Lab::TimerStart},{"cutwatch",Lab::StorySmall},
        {"warshelltest",Lab::WarShellTest},{"shotat",Lab::ShotTest},
    };
    return t;
}
std::string firstWord(const std::string& line){
    const size_t from=line.find_first_not_of(" \t\r\n");
    if(from==std::string::npos)return {};
#ifdef MUTANT_LABVERBS_SECOND
    const size_t next=line.find_first_of(" \t\r\n",from);
    if(next==std::string::npos)return {};
    const size_t from2=line.find_first_not_of(" \t\r\n",next);
    if(from2==std::string::npos)return {};
    return line.substr(from2,line.find_first_of(" \t\r\n",from2)-from2);
#else
    return line.substr(from,line.find_first_of(" \t\r\n",from)-from);
#endif
}
std::vector<Lab> route(const std::string& line){
    std::vector<Lab> out;
    const std::string word=firstWord(line);
    if(word.empty())return out;
    for(const auto& e:table()){
#ifdef MUTANT_LABVERBS_PREFIX
        if(std::strncmp(word.c_str(),e.word,std::strlen(e.word))==0)out.push_back(e.lab);
#else
        if(word==e.word)out.push_back(e.lab);
#endif
    }
#ifdef MUTANT_LABVERBS_UNKNOWN
    if(out.empty())for(int i=0;i<int(Lab::Count);++i)out.push_back(Lab(i));   // the mutant: an unknown verb reaches every handler
#endif
    return out;
}
}
