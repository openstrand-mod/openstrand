#pragma once
// The case ledger's own state in the runtime (caseledger.h, casecourier.h, worldcargo.h, mulecargo.h, worldgen.h;
// docs/design/case-ledger.md), Runtime::cases: read only by mod_runtime_cases.cpp, so a change here recompiles that part
// alone. The core, the courier, the account, the counters and pokes the status reads, the orders the replays read and the
// fake world's load stay in runtime.h, where the rules are (above caseCore).
#include "runtime.h"
#include "worldgen.h"
#include "worldpost.h"
#include "voidoutlost_rules.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::CaseState {
    uint64_t healthAt=0;bool worldCargoVetoUp=false;   // tickHealth's clock; the world cargo veto said up
    uint64_t caseLoads=0;bool caseLoadingNow=false;uint64_t caseReadAt=0,caseFullAt=0;bool caseUnavailableNoted=false,caseFeedNoted=false;
    struct CaseSent {mod::caseledger::Op op=mod::caseledger::Op::Take;std::string id;size_t count=0;std::string asked;};   // a life batch: its first id and how many; asked: what it asked and where the porter stood (said with a refusal)
    std::map<uint64_t,CaseSent> caseSent;                              // request tag -> what it was, for the log
    struct CaseGive {std::string id;uint32_t hash=0;uint64_t at=0;};
    std::vector<CaseGive> caseGives;                                   // AddToPorter done, the record not seen yet (8 s, then addFailed)
    std::map<std::string,uint64_t> caseLogAt;                          // log throttle by line kind
    bool casePokePending=false;uint64_t casePokeAt=0;uint32_t casePokeSerial=0;   // the poke (runtime.h above CasePokeEveryMs)
    struct CaseRepeat {uint64_t start=0;unsigned count=0;bool told=false;};
    std::map<std::string,CaseRepeat> caseRepeats;                      // actions repeating for one case (log only)
    std::map<std::string,uint32_t> caseRefusals;   // refused creations per case id: logged at the 1st, 2nd, 4th, 8th... (a refusal repeats every planner pass)
    std::function<std::vector<mod::cargo::Record>(bool)> caseRecords;
    std::function<void(uint32_t,const std::array<double,3>&)> caseMake;     // CreateBaggage(hash, game axes)
    std::function<void(uint32_t)> caseAdd,caseRemove;                       // CreateAndAddBaggageToPlayer(hash); DeleteBaggage(index)
    std::function<bool(uint32_t,uint64_t,bool)> caseVeto;
    std::function<bool(uint32_t,uint64_t,const std::array<double,3>&)> caseMove;   // record index, its slot handle, the place (game axes): lying cases only
    std::function<bool(uint32_t,uint64_t,unsigned,const float*)> caseWrite; // guarded record writes: +30/+34 condition, +100 amount
    // A unit of an order (Create with a tag, Arrive): made with the order's own creator (orderload.h), game axes.
    std::function<bool(const mod::caseledger::Action&,const std::array<double,3>&)> caseMakeUnit;
    std::string caseMissionsNoted;   // the log line for the last set of orders given to the core
    // Generated lost cargo (share_world_cargo; runtime.h worldCargoMark).
    std::set<std::string> worldCargoSet,worldCargoSnapshot;bool worldCargoSnapshotPending=false;std::filesystem::path worldCargoCache;std::string worldCargoScope;bool worldCargoOn=true;uint64_t worldCargoDenied=0;
    std::filesystem::path endedFile;uint64_t endedKept=0,endedAt=0;   // the cases he ended himself (caseledger.h Core::ended), and which version of them is in the file
    std::function<bool(uint32_t,uint64_t,const mod::worldcargo::Guid&)> caseTag;
    mod::mulecargo::Tracker muleCargoTracker;
    // Where a MULE that kept a stolen case too long takes it (caseledger.h Tick::mules, Tick::posts; game axes): the MULEs this game
    // runs, read with the records; the MULE posts standing here, read again every PostsEveryMs.
    std::function<std::string(uint32_t,uint64_t,const std::string&)> caseIntoPost;   // record index, slot handle, post-C-S: "" when it is in that post, else why not
    std::vector<mod::caseledger::Tick::MuleAt> mulesRun;std::vector<mod::caseledger::Tick::PostAt> mulePosts;uint64_t mulePostsAt=0;
    std::vector<mod::worldpost::Point> mulePostPoints;
    // The facilities with a private locker here, read only while something of his is to go back into one (Core::needsLockers).
    std::vector<mod::worldpost::Point> lockerPoints;std::vector<mod::caseledger::Tick::PostAt> lockers;uint64_t lockersAt=0;
    mod::worldgen::Watch worldWatch;bool worldGenNoted=false;
    std::map<uint64_t,std::string> caseGiveTo;                         // give request tag -> the receiver's name, for the line when it is done
    mod::voidoutlost::Watch voidLost;uint64_t voidLostAt=0;uint64_t voidLostLoads=0;std::array<double,3> caseCarriedAt{};   // new local craters (voidoutlost_rules.h); the porter's place (game axes) when the cases were last read on his back
    std::set<uint64_t> caseCarried;uint64_t caseDeadAt=0;              // the slots of the ledger cases on his back at the last read; when he last was down
    uint64_t caseTargetAt=0;int32_t caseWatchIndex=-1;uint8_t caseWatchWhere=0;   // the pick-up target's watch (pickuptarget.h)
#ifdef MOD_FAKE_NETWORK
    struct FakeGen {uint32_t hash=0,seed=0;std::array<double,3> at{};};std::map<uint32_t,FakeGen> fakeGens;   // the fake world's lost-cargo generators: what each last made (mod_test_cases gen / regen)
    std::map<std::string,mod::cargo::Record> fakeLocators;
    mod::voidoutlost::Table fakeCraters;   // the fake world's crater table (mod_test_cases "crater")
    uint32_t fakeLedgerNext=3000;uint64_t fakeLedgerSlot=0x5000;   // the next id and slot of the fake world's cargo
#endif
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
