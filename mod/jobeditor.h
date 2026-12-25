#pragma once
// Strandbox, the job editor in the game (docs/reference/features/jobs.md, "The editor in the game"; config `strandbox`). The draft
// is one job document (jobs.h): every edit changes that document and checks it again with the format's own parser, so
// what the editor saves, copies, dry-runs or publishes is exactly what the runner and the server read.
//
// Every edit is one command line, "edit VERB ARGS", for the job command file (puppet.job, through commands.h): the
// telop's rows post those lines and a test driver writes the same ones, so there is one way to change a draft.
// Pages: Job, Line, Points, Areas, Traps, Triggers, Rules, Dry run, Share, Stages, Actions, Story. The keys are the debug menu's (arrows or the
// D-pad choose, Enter runs or edits a row's numbers, Esc goes back); a text row takes typed characters.
//
// What Strandbox makes (a "managed" draft): one stage whose objectives are "reach every checkpoint in the order placed"
// and "follow the line" (when one is recorded); the start and the finish are the line's ends (the start can be moved);
// traps and messages are triggers. A job opened from a file, a string or the server with other stages keeps them as
// they are (not managed): its places, triggers and rules can still be edited. A draft turns into its own stages
// (not managed) when a stage is added (Stages page: stageadd): then every stage's objectives are edited as written.
// A story job (Story page: story ENTRY) is the catalogue entry's own start and end; rules and triggers go on top of it.
//
// Pure: no game, no files, no clock. Axes: the presence axes of route.h (x and z on the ground, y up, metres).
#include "kits.h"
#include "assets.h"
#include "jobs.h"
#include "route.h"
#include "scene.h"
#include <array>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace mod::jobeditor {
constexpr size_t UndoMax=200;           // edits that can be undone
constexpr uint64_t AutosaveMs=2000;     // the draft is kept on the disk this long after a change, at the latest
inline constexpr const char* Autosave="autosave";                    // jobs/autosave.dsjob.json: the draft as last edited
inline constexpr const char* AutosavePrevious="autosave-previous";   // the draft edited before it
// The file a draft is saved in: `base` ("draft-NAME"), unless another draft has it. `own`: the file this draft was opened
// from or saved in ("" none), kept while it is still named so. `exists`: is there a file of this name.
// What `write TEXT` would change now, for the screen: what is asked, the text as it is, and how long it may be.
struct Writing { std::string what,text;size_t most=0; };
std::string saveName(const std::string& base,const std::string& own,const std::function<bool(const std::string&)>& exists);
constexpr double UndoLineMetres=50;     // "rec undo": the last 50 m of the line
constexpr size_t MarksMax=16;           // places drawn on the HUD while editing, the nearest first
constexpr size_t RowsShown=8,LogShown=3,LogKept=24,ErrorsShown=2;
constexpr unsigned DraftsMax=32;        // saved drafts offered on the Job page
enum class Page : uint8_t { Job, Line, Points, Areas, Traps, Triggers, Rules, DryRun, Share, Stages, Actions, Story };
constexpr unsigned PageCount=12;
const char* pageName(Page);
// Conditions a trap or a message fires on (the rows' "when" picker): enter or leave an area, reach a checkpoint, after N
// seconds from the start, the porter down, caught by BTs.
// Cleared: every group of a spawn trap beaten (WHICH: its trigger's number, 0 the last spawn trap; format 3).
// StageStart, StageEnd: a stage begins or ends (WHICH: its number, 0 the last); CasesBelow: fewer cases than the
// seconds picker's number.
enum class On : uint8_t { Enter=0, Leave=1, Checkpoint=2, After=3, Down=4, Caught=5, Cleared=6, StageStart=7, StageEnd=8, CasesBelow=9 };
constexpr unsigned OnLast=9;
const char* onName(unsigned);
// The boss kinds of a boss trap, in the kind picker's order (jobs.h BossNames); a catcher (spawners.h catcherat), the
// whale and the titan (the arena load, bosstrap.h) start outside their story fights; Higgs and Cliff are listed as not
// available.
constexpr unsigned BossKinds=7;
const char* bossName(unsigned);
std::string bossUnavailable(unsigned);  // "" when a boss trap of this kind can run in this build
// The spawn kinds (the spawn registry's, spawnkinds.h, in its order): the Traps page's "Spawn" rows take any of them; a
// kind refused in this build is listed greyed with its reason and its edit is refused. A spawn trap makes the draft
// (jobs.h Object).
size_t spawnKinds();                    // the placeable assets (assets.h): the `spawn` line's KIND indexes them
std::string spawnName(size_t);
std::string spawnUnavailable(size_t);   // "" when it can run in this build, else why not
// The Boss Battle replays an arena trap can start (jobs.h ReplayFirst..ReplayLast, named by the story catalogue); one not
// verified as a job is listed greyed with its reason and refused. An arena is the temporary fallback: it runs only
// where the config (`job_arena_fallback`) and the server's policy allow it.
std::string arenaName(unsigned replay);
std::string arenaUnavailable(unsigned replay);      // "" when an arena trap of this replay can run in this build
// The story catalogue's entries a story job can be made of, in the catalogue's order (the any-order family is typed).
const std::vector<jobs::StoryEntry>& storyEntries();
const char* whoName(unsigned);                      // a trigger's who: first, each, all, team
const char* whereName(unsigned);                    // an action's where: self, team, one
// The rules the editor offers, in its rows' order (jobs.h Rule; corridor is the line's "must follow").
constexpr unsigned RuleRows=7;
jobs::Rule ruleOf(unsigned row);
// The restrictions the format reserves but this build cannot check, shown greyed with why.
struct Unchecked { const char* name;const char* why; };
const std::vector<Unchecked>& unchecked();
// A draft's name as a file name: a-z, 0-9 and '-', at most 40 ("job" when nothing is left).
std::string slug(const std::string& name);
// The draft's problems: "" none. The format's parser over the canonical document, and the editor's own ("nothing to
// do yet").
std::vector<std::string> problems(const jobs::Job&);

enum class Key : uint8_t { Up, Down, Left, Right, Enter, Back, PageUp, PageDown, Erase };
// What the caller (mod.cpp) does after an edit: open the telop, write a file, read the clipboard, ask the server, ...
enum class Effect : uint8_t { None, Show, Hide, Close, Save, Publish, Copy, DryRun, Back, Goto, OpenFile, OpenServer, OpenPaste, Keep, Film };
struct Result {
    bool ok=false;std::string line;     // line: what the editor's log says ("refused ..." when not ok)
    Effect effect=Effect::None;
    std::string file,text;              // Save, Copy: the file name (without folder) and its text; OpenFile: the name; OpenServer: the id
    uint64_t draft=0;                   // Publish: the draft's identity (Editor::draftSerial), to hand back with the server's id
};
// The porter's place (presence axes: y is the height). settled: his height has held still (HeightWatch below); a place
// taken "here" while he falls (live jsp1: a teleport into ground not streamed yet left him 165 m under the surface) is
// refused, so a trap or a checkpoint never records a height he only passed through.
struct Here { bool known=false;jobs::Point at;bool settled=true;unsigned region=0; };   // region: the game's map (east, central), 0 not known
// His height over the last SettleMs: settled while a recent sample exists and they all stay within SettleMetres (a
// walk on a slope moves less than that in 1.5 s; a fall far more).
constexpr uint64_t SettleMs=1500;constexpr double SettleMetres=1.5;
class HeightWatch {
public:
    void feed(const jobs::Point& at,uint64_t now);
    bool settled(uint64_t now) const;
private:
    std::deque<std::pair<uint64_t,double>> seen_;
};
struct Mark { jobs::Point at;std::string what; };
// A row of a page: a verb with its numbers (number pickers) and, for a text row, the text typed.
struct Param { std::string name;int64_t min=0,max=0,step=1,value=0; };
struct Row {
    std::string name,verb;std::vector<Param> params;bool text=false;size_t textMax=0;
    std::string notYet;                 // listed, refused, with this reason
};

class Editor {
public:
    // post: the shared command path ("edit VERB ARGS" for puppet.job); false: refused (the inbox is full).
    explicit Editor(std::function<bool(const std::string&)> post={});
    // ---- The document -------------------------------------------------------------------------------------------
    bool active() const {return active_;}               // a draft is open (shown or hidden)
    bool shown() const {return shown_;}
    const jobs::Job& draft() const {return draft_;}
    bool managed() const {return managed_;}
    std::string document() const;                       // the canonical JSON ("" when it cannot be written)
    const std::vector<std::string>& errors() const {return errors_;}
    bool valid() const {return errors_.empty();}
    std::string dryRunDocument() const;                 // the draft for a dry run: alone (team 1), started by a countdown at the start
    // The next dry run begins here instead: the start is moved to it, and the checkpoints that are to be reached in order before the one
    // nearest to it count as behind him. nullopt: from the job's own start. For one run.
    void dryFrom(std::optional<jobs::Point> p){dryFrom_=p;dryOnly_.clear();}
    // The next dry run is only of the chosen enemies (scenejob.h only): he stands a little way off them, on the side of `eye`, and they come at once. Ready or not, the rest
    // of the draft does not matter. false: no enemy is chosen.
    bool dryChosen(const jobs::Point& eye);
    size_t chosenEnemies() const;
    bool dryReady() const {return valid()||!dryOnly_.empty();}
    // What stands there for real while he builds (`set shown 0|1`): the chosen groups of enemies, or with nothing chosen all of the job, its cargo
    // and vehicles too. The player's, not the job's. (Structures and weather always do.)
    // How the chosen things stand to each other (`set arrange ring|line|grid`, `set apart METRES`), as long as the same ones are chosen: "" as they were placed.
    std::pair<std::string,int> arranged() const {return arrangedOf_==selected_&&!selected_.empty()?std::make_pair(arranged_,apart_):std::make_pair(std::string(),0);}
    // ---- Building together (buildmerge.h) ----
    // text: the draft as it is, ready or not. agreed: everyone has this one now. ahead: something was changed here since. take: what the others made of
    // the one agreed on last, put together with what was changed here; his undo takes back only what he did. false with why: it stays as it is.
    std::string text() const {return jobs::canonical(draft_);}
    void agreed(){agreed_=text();}
    void agreed(const std::string& text){agreed_=text;}
    bool ahead() const {return text()!=agreed_;}
    bool take(const std::string& theirs,std::string* why=nullptr);
    std::set<std::string> shownNow() const;
    bool showsAll() const {return showAll_;}
    void showNone(){shownNow_.clear();}                                // the flight is over; whether all of it stands there stays as he chose
    bool dryUnhurt() const {return unhurt_;}            // he cannot be hurt while he tries it (`set unhurt 0|1`): the player's, not the job's
    const jobs::Point& dryStart() const {return dryFrom_?*dryFrom_:draft_.start.at;}
    std::string status() const;                         // "Pass run | convoy 1-8 | 3 checkpoints, ... | tier enemies"
    // ---- Edits: one command line, "VERB ARGS" without "edit" (the mod strips it) --------------------------------------
    Result apply(const std::string& verbAndArgs,const Here&,uint64_t now=0);
    bool load(const std::string& text,std::string* why=nullptr,bool draft=false);   // a document, a DSJ1- string or a DSR1- route: the new draft
    // ---- The draft as things in the world (scene.h): what the free camera points at, chooses, places and moves ----------
    // Lines: `put WHAT X Y Z [COUNT]` (WHAT: start, checkpoint, area or a spawn registry kind; X Y Z as every place here: x and z on the
    // ground, y up), `pick X Y Z X Y Z` (from the camera through a point: chooses what it hits, or nothing),
    // `pickadd ...` (adds it or takes it out), `sel ID|next|prev|none`, `moveto X Y Z` (what is chosen, its first thing there),
    // `seladd ID` (adds it or takes it out), `selnear X Y Z METRES`, `keep NAME` (what is chosen, as a thing of the player's own: kits.h; Effect::Keep
    // with its file) and `put kit:ID X Y Z`, `turn DEGREES`, `dup X Y Z`, `row X Y Z [N]` (what is chosen again and again from where it stands to there: scenery end to end and turned that way,
    // anything else evenly apart), `del`, `size METRES`, `count N`, `group`, `ungroup`, and `drag begin|end` around the moves
    // of one drag (one step of undo).
    // `set KEY VALUE` changes one setting: of what is chosen (size, count, yaw, behaviour, capture, route, opt.NAME; `-` as VALUE: the
    // default again) or of the job (mode, points, minutes, teams, players, vehicles, deaths, travel). The same setting again within a
    // moment is the same step of undo. `redo` undoes an undo; `batch begin|end` makes all between them one step.
    void kits(std::vector<kits::Kit> k){kits_=std::move(k);}
    const std::vector<kits::Kit>& kits() const {return kits_;}
    // The ground's height near a place (x, z, y): with it, several things moved, turned, copied or put down together each stand on their own ground.
    void ground(std::function<std::optional<double>(double x,double z,double y)> g){ground_=std::move(g);}
    // How far a piece of scenery is sunk into uneven ground so that no side of it hangs over it: its lift there, 0 or less. Placed
    // pieces get it, and keep getting it where they go until their height is set by hand.
    int sunk(const std::string& asset,const jobs::Point& at,float yaw,unsigned size=100) const;
    // What was put where the ground was not known yet (a ready job can be 600 m long) stands on it now, at `y`: here and in every step back and
    // forward that has it at that place, so it is no step of its own. False: it is not there any more.
    bool landed(const std::string& id,const jobs::Point& was,double y);
    // How many stand in the chosen row (`set row N` makes it another number): scenery end to end, 1 one piece alone; anything else between the two ends of its row; 0 neither.
    unsigned inRow() const;
    bool canRow() const;   // `row` has something to go on from: one thing there can be more of, or a row
    const std::vector<std::string>& selected() const {return selected_;}
    std::vector<scene::Object> things() const;
    Writing writing() const;
    const jobs::Object* person() const;            // the one chosen, when it is somebody; nullptr
    unsigned heed() const {const auto* p=person();if(p&&!p->talk.any()&&p->walks.any())return personkinds::There;return p&&heedOf_==p->id&&(heed_<=p->talk.answers.size()||(heed_==personkinds::There&&p->walks.any()))?heed_:0;}   // of a person: what is set now happens when they are heard out (0), with that answer, or once they are there (personkinds.h There)
    std::string heeded(const std::string& id) const {return heed()&&person()->id==id?id+"#"+std::to_string(heed()):id;}   // as scenejob names it
    bool canUndo() const {return !undo_.empty();}
    bool canRedo() const {return !redo_.empty();}
    uint64_t revision() const {return revision_;}   // a new number after every change
    bool dragging() const {return dragging_;}
    // The server's id for the draft that was published (`draft`: Result::draft of its Publish): publishing again makes a
    // new version. Ignored when another draft is open now (opened, new or forked since the publish was asked).
    void published(const std::string& id,unsigned version,uint64_t draft);
    // The draft to write to jobs/autosave now, or nullopt: nothing changed since the last one, too soon, or it has a
    // problem (only a document that opens again is kept, so the last good one stays). `first`: this draft's first one, so
    // the caller moves the file of the draft before it to AutosavePrevious.
    struct Kept {std::string text;bool first=false;};
    std::optional<Kept> autosave(uint64_t now);
    uint64_t draftSerial() const {return draftSerial_;}     // a new number for every new, opened or forked draft
    void dryRunOver(const std::string& line);           // the dry run ended: shown again with its result
    bool dryRun() const {return dry_;}
    // ---- Recording the line (fed every tick while it records, shown or not) -----------------------------------------
    bool recording() const {return recording_;}
    void sample(const Here&,uint64_t ms);
    size_t samples() const {return raw_.size();}
    double recorded() const;                            // metres on the ground while recording
    // ---- The telop --------------------------------------------------------------------------------------------------
    void show(){if(active_)shown_=true;}
    void hide(){shown_=false;level_=std::min(level_,1u);}
    void key(Key,const Here&,uint64_t now);
    void type(char32_t);                                // a typed character on a text row
    unsigned level() const {return level_;}             // 0 pages, 1 rows, 2 a row's numbers, 3 typing
    Page page() const {return Page(page_);}
    size_t row() const {return row_;}
    const std::vector<Row>& rows() const {return rows_[page_];}
    std::string title() const;
    std::string body(const Here&) const;
    const std::deque<std::string>& log() const {return log_;}
    void note(const std::string&);
    // The saved drafts the Job page offers (file names without the folder and .dsjob.json).
    void drafts(std::vector<std::string> names){drafts_=std::move(names);if(drafts_.size()>DraftsMax)drafts_.resize(DraftsMax);}
    // The places to draw on the HUD: the start, the finish, the checkpoints, the areas' centres and the traps' places,
    // the nearest MarksMax to `here` first.
    std::vector<Mark> marks(const Here&) const;
    unsigned edits() const {return edits_;}
    unsigned refused() const {return refused_;}
    // A polygon being placed corner by corner (poly start, corner, close): the corners so far (x, z).
    bool placing() const {return placing_;}
    const std::vector<std::array<double,2>>& corners() const {return corners_;}
    // The row's line as the telop would post it ("" when its values make none): "edit VERB ARGS".
    std::string rowLine(size_t page,size_t row) const;
private:
    void fresh(const Here&);
    void changed();                                     // normalise the managed stage, check again
    void remember();void stillThere();                                    // an undo point before an edit
    std::string nextId(char prefix) const;
    std::optional<size_t> nearestCheckpoint(const Here&) const;
    std::optional<size_t> nearestArea(const Here&) const;
    std::string stopRecording();
    std::string optionValue(int64_t option,int64_t value) const;   // the spawnopt picker's value as text ("" unset)
    void setLine(const std::vector<jobs::Point>&);
    Result trigger(jobs::Trigger,const std::vector<std::string>& w,size_t at,const Here&);
    bool when(jobs::Trigger&,int64_t on,int64_t which,int64_t seconds,std::string& why) const;
    // The editing verbs of the polygons and height bands, the stages and objectives, the triggers and their actions, the story
    // catalogue (apply dispatches to them).
    Result polyEdit(const std::vector<std::string>& w,const Here&);
    Result bandEdit(const std::vector<std::string>& w,const Here&);
    Result stageEdit(const std::string& v,const std::vector<std::string>& w,const Here&);
    Result objectiveEdit(const std::string& v,const std::vector<std::string>& w);
    Result triggerEdit(const std::string& v,const std::vector<std::string>& w,const Here&);
    Result actionEdit(const std::string& v,const std::vector<std::string>& w,const Here&);
    Result storyEdit(const std::vector<std::string>& w);
    std::optional<Result> sceneEdit(const std::vector<std::string>& w,uint64_t now);   // nullopt: not one of its verbs
    std::string ownStages() const;                      // "" when the draft's stages are its own, else why not
    std::optional<size_t> stageAt(int64_t n) const;     // N the Nth stage (1-based)
    std::optional<size_t> triggerAt(int64_t n) const;   // 0 the last trigger, N the Nth (1-based)
    std::optional<size_t> polygonAt(int64_t n,const Here&) const;   // 0 the nearest polygon, N area N (a polygon)
    bool place(int64_t at,const Here&,jobs::Action&,std::string& why) const;   // 0 here, N checkpoint N
    std::optional<jobs::Action> makeBoss(int64_t kind,int64_t at,const Here&,std::string& why) const;
    std::optional<jobs::Action> makeMule(int64_t count,int64_t at,const Here&,std::string& why) const;
    std::optional<jobs::Action> makeSpawn(int64_t kind,int64_t count,int64_t behaviour,int64_t spread,int64_t at,const Here&,std::string& why) const;
    std::optional<jobs::Action> makeArena(int64_t replay,std::string& why) const;
    void buildRows();
    void post(size_t page,size_t row);
    std::function<bool(const std::string&)> post_;
    jobs::Job draft_;bool active_=false,shown_=false,managed_=true,dry_=false,recording_=false,recordingPath_=false;   // recordingPath_: a patrol route, not the line
    std::vector<std::string> errors_;std::deque<jobs::Job> undo_,redo_;bool batch_=false,batched_=false;std::string setKey_,field_,fieldOf_,heedOf_;unsigned heed_=0;uint64_t setAt_=0;   // batch_: everything until its end is one step of undo; setKey_: the setting changed last
    std::optional<Result> settingEdit(const std::vector<std::string>& w,uint64_t now);
    std::vector<jobs::Point> raw_;uint64_t rawAt_=0;unsigned finishRadius_=10;
    bool placing_=false;std::vector<std::array<double,2>> corners_;   // the polygon being placed
    std::vector<std::vector<Row>> rows_;unsigned level_=0;size_t page_=0,row_=0,param_=0;std::string typed_;
    std::deque<std::string> log_;std::vector<std::string> drafts_;unsigned edits_=0,refused_=0;uint64_t draftSerial_=1;
    std::string agreed_;
    std::string arranged_;int apart_=0;std::vector<std::string> arrangedOf_;   // how the chosen things were set out last, and how far apart
    bool unhurt_=false,showAll_=true;std::set<std::string> shownNow_;std::optional<jobs::Point> dryFrom_;std::vector<std::string> dryOnly_;
    std::vector<std::string> fence_;jobs::Point fenceTo_{};   // the last row made: its first piece, then the copies; where one of anything but scenery ends
    std::map<std::string,int> sunk_;   // the lift each piece was given by sunk(): still that one, still by itself
    std::vector<kits::Kit> kits_;std::function<std::optional<double>(double,double,double)> ground_;
    std::vector<std::string> selected_;bool dragging_=false,dragged_=false;   // dragged_: this drag has its undo step
    uint64_t revision_=0,keptRevision_=0,keptSerial_=0,keptAt_=0;   // autosave: changes seen, and the last one written
};
}
