#pragma once
// Lab reads and commands for the Strandbox live matrix (docs/design/strandbox-dream.md, "Read commands the matrix
// needs"), beside mstate.h's: the parsing, the selection, the effect on the spawn registry and the answer lines, tested
// without a game (labreads_test.cpp). mod.cpp (labreads_glue.inc) reads the game, the job glue, Strandbox and the job
// board and prints what is here.
//
// Lab (puppet.cargo, stamped). Every line needs puppet_probe (the lab's command files) and is refused in a release
// build: `NAME refused: WHY` (refusal below).
//   killgroup KEY|tag K|trap ID STAMP   every member of the group (of a lab tag; of the loaded job's spawn trap fired by
//                                trigger ID) taken away as a beating would end it: the members are given back by their
//                                family's own release (the backend a despawn uses), outside the registry, so the
//                                registry's next step finds the group with none alive and none coming and counts it
//                                beaten (Gone, beaten, its respawn timed), as gone (not by life). The game's death
//                                path is not called (a native death is seen by the members' life: spawnreg.h life::,
//                                `lifestate`): the answer says `method=released_as_beaten death=not_native`.
//                                  KILLGROUP row=group key kind owner state members result why   (one per group asked)
//                                  KILLGROUP row=end ask groups killed method death
//                                result: released (its members given back; beaten at the next step), waits (the
//                                release waits: why), skipped (not alive: why).
//   lifestate KEY|tag K|trap ID STAMP   each member's life as the registry reads it for `beaten in a fight`
//                                (spawnreg.h life::; read only, nothing changed): the offsets it reads are the ones to
//                                check live (MULE-class +0xea0/+0xea4, gazer +0x180/+0x1b4).
//                                  LIFESTATE row=member key id actor body live read state flags hp life fallen
//                                  LIFESTATE row=group key kind owner state lives standing fallen down beaten by why
//                                  LIFESTATE row=end ask groups
//                                lives: read (the kind has a life read) or none (only what its spawner holds counts);
//                                by: life (beaten in a fight), gone (its members left the world: killgroup), or none.
//   lastrun STAMP                `LASTRUN {json}`: the job glue's last run (jobrunner.h Glue::lastRunJson), kept after
//                                the job is unloaded.
//   jobdoc STAMP                 `JOBDOC {json}`: the open Strandbox draft (jobdocJson below).
//   boardstate STAMP             `BOARDSTATE {json}`: the in-game job board page (boardJson below).
//   memstate [mark] STAMP        `MEMSTATE {json}`: the process memory (memJson below); `mark` keeps the private bytes
//                                now as the mark the next reads measure from.
#include "jobboard.h"
#include "jobeditor.h"
#include "spawnreg.h"
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace mod::labreads {
// ---- The gate every line passes ----
struct Gate {bool lab=false,release=false;};
const char* refusal(const Gate&);   // "" or why not (a release build first)

// Lines with no argument: `lastrun STAMP`, `jobdoc STAMP`, `boardstate STAMP`.
bool parseWord(const std::string& line,const std::string& stamp,const char* verb);

// ---- killgroup ----
struct KillAsk {enum By:uint8_t {Key,Tag,Trap} by=Key;uint32_t n=0;std::string trap;};
std::optional<KillAsk> parseKill(const std::string& line,const std::string& stamp);
std::string askText(const KillAsk&);   // "3", "tag 7", "trap t1"
// The registry tag of the loaded job's spawn trap fired by trigger `id`: traps are Glue::spawnTraps() (trigger index,
// tag); nullopt when the job has no such trigger or its trap is not open.
std::optional<uint32_t> trapTag(const jobs::Job&,const std::vector<std::pair<unsigned,uint32_t>>& traps,const std::string& id);
// The groups asked, by key: Key: that group when it exists; Tag: every group of owner "tag:K".
std::vector<uint32_t> killKeys(const std::map<uint32_t,spawnreg::Group>&,const KillAsk&,uint32_t tag);
struct Killed {uint32_t key=0;std::string kind,owner,state,result,why;size_t members=0;};
// Each group asked: an Alive group's members given back by its family's backend release, outside the registry; any
// other state skipped with why. The registry is not changed here: its next step counts the group beaten.
std::vector<Killed> kill(const spawnreg::Registry&,const std::vector<uint32_t>& keys);
std::vector<std::string> killLines(const std::string& ask,const std::vector<Killed>&);

// ---- lifestate ----
std::optional<KillAsk> parseLife(const std::string& line,const std::string& stamp);   // the same selection as killgroup
struct LifeSeen {uint32_t id=0;uint64_t actor=0;spawnreg::life::Body body=spawnreg::life::Body::Other;spawnreg::life::Read read;std::optional<float> hp;std::optional<double> yaw={};};   // yaw: the way it stands, degrees from +y to +x
struct LifeGroup {const spawnreg::Group* group=nullptr;bool lives=false;std::vector<LifeSeen> members;};   // lives: the kind has a life read
std::vector<std::string> lifeLines(const std::string& ask,const std::vector<LifeGroup>&);

// ---- jobdoc ----
// {"open":false} when no draft is open; else open, name, id, valid, errors (the parser's and the editor's), format (the
// document's own), digest (jobs::digestHex of the document read back; null when it cannot be read), tier, and doc: the
// canonical document itself (null when it cannot be written). Paths in the document are the format's: points are
// presence axes [x, height, z].
std::string jobdocJson(const jobeditor::Editor*);

// ---- boardstate ----
// {"on":false} without jobs; else open (shown), drawn (its telop up), source, filter, level (0 the list, 1 a row's
// actions), row (the selected row's index in rows), selected (that row, or null), rows (the list shown, filtered:
// id, name, mode convoy|race|both, source, tier, version, why), community and story (the rows each list holds).
std::string modeOf(const jobboard::Row&);
std::string boardJson(const jobboard::Board*,bool drawn);

// ---- memstate ----
// The process's memory in bytes (nullopt: not read): its working set, its private bytes (the mod's own measure: the
// spawn mode logs the same before and after) and its peak working set.
struct Memory {std::optional<uint64_t> workingSet,privateBytes,peak;};
std::optional<bool> parseMem(const std::string& line,const std::string& stamp);   // true: `memstate mark`
class MemMark {
public:
    void mark(const Memory& m,uint64_t now){at_=now;bytes_=m.privateBytes;}
    // {"working_set_mb","private_mb","peak_mb","mark_mb","since_mark_mb","mark_ago_ms","spawn_mode_mb"}: MB with one
    // decimal; since_mark_mb private now less the mark's (negative when it shrank); null for a value not read or no mark.
    // spawnModeMb: the private MB the spawn mode measured at its start (0: none).
    std::string json(const Memory&,uint64_t now,double spawnModeMb) const;
private:
    uint64_t at_=0;std::optional<uint64_t> bytes_;
};
}
