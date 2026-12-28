#pragma once
// The Strandbox overlay: outlines, labels and the building controls drawn over the game's finished picture, while a
// player builds from the air, on the title screen and in a points match (cards.h). The game thread publishes what to draw (Scene) and where the camera is; the proxy calls
// mod_overlay_present on the game's present thread before the picture is shown (redirect/overlay_hook.h). That thread reads
// no game memory and waits for nothing: a frame that cannot be drawn at once goes out without the overlay.
// What it looks like is overlay_ui.cpp (Dear ImGui, vendor/imgui), the same code that draws it into a file (overlay_shot.cpp).
// Places are the game's axes (z up), metres; colours 0xAABBGGRR; icons are icons.h.
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace mod::overlay {
using Vec3=std::array<double,3>;
// open: how much of each place of its rim (of a ring without one: of the whole) or of its points shows past the hills (sight.h); none: all of it.
struct Ring { Vec3 at{};float radius=1;uint32_t color=0xffffffff;float width=2;std::vector<Vec3> rim;float wall=0;bool strong=false;std::vector<float> open={}; };   // rim: its edge on the ground; wall: a glow so many metres high
struct Line { std::vector<Vec3> points;uint32_t color=0xffffffff;float width=2;bool closed=false,flows=false,arrow=false;std::vector<float> open={}; };   // flows: dashes that run along it
struct Label { Vec3 at{};std::string text,sub;uint32_t color=0xffffffff;uint16_t icon=0;int weight=1; };                      // weight: 0 quiet, 1, 2 chosen or pointed at
struct Goal { Vec3 at{};std::string text,sub;uint32_t color=0xffffffff;uint16_t icon=0; };                                      // where he has to go next: from the edge of the picture an arrow points to it while it is out of it (pointer)
// A place seen from above, north up, instead of the card's big picture: 0..1 across and down a box PlanWide times as wide as high; r in the
// box's widths. way: walked in this order.
constexpr float PlanWide=1.5f;
struct Plan { struct Dot { float x=0,y=0,r=0;uint32_t color=0xffffffff;bool zone=false,mark=false; };std::vector<Dot> dots;std::vector<std::array<float,2>> way;std::string across;std::vector<std::array<std::array<float,2>,4>> blocks={}; };   // zone: its real size, see-through; mark: start and end
struct Card { std::string name,text,tag,facts,about;uint16_t icon=0;uint32_t tint=0xffffffff;std::string verb="Take";std::shared_ptr<const Plan> plan={};std::pair<std::string,std::string> also={}; };   // also: a second key for this card and what it does
struct Shelf { std::string name;uint16_t icon=0;uint32_t tint=0xffffffff;size_t count=0; };
struct Chip { std::string text;uint16_t icon=0;uint32_t tint=0xffffffff; };
struct Row { std::string label,value;float part=-1;bool toggle=false,on=false,changed=false; };   // part: 0..1 along its range, below 0 none
struct Panel { bool open=false;std::string title,sub,help;uint16_t icon=0;uint32_t tint=0xffffffff;std::vector<Row> rows;size_t row=0; };
struct Catalogue { bool open=false;std::string title="Catalogue";std::vector<Shelf> shelves;size_t shelf=0;std::vector<Card> cards;size_t card=0;std::string search,nothing,say;bool good=false,through=false; };   // through: what he chooses is seen in the world behind it (a light), so the glass is clear   // good: `say` tells that something went well; nothing: said where no card is; say: an answer to a press, for a while
// The group's menu (groupmenu.h): its pages on the left, what a page lists in the middle, on the right the row that is chosen: what is known of it, or what
// an action would do before it is done (ask). acts: the first is the one Enter does. first: the first row in view, kept by whoever moves the choice (MenuLayout).
struct Menu {
    struct Page { std::string name;uint16_t icon=0;uint32_t tint=0xffffffff;size_t count=0;bool news=false; };
    struct Row { std::string head,text,sub,side;uint16_t icon=0;uint32_t tint=0xffffffff;bool fresh=false,quiet=false;int on=-1; };   // head: a line over it, where a part of the list begins; on: a switch, 0 off, 1 on
    struct Act { std::string key,text;bool able=true; };
    struct Detail { std::string title,text;uint16_t icon=0;uint32_t tint=0xffffffff;std::vector<std::pair<std::string,std::string>> facts;std::vector<std::string> points;bool ask=false;std::vector<Act> acts; };
    bool open=false,good=false;std::string title,under,nothing,say;std::vector<Page> pages;size_t page=0;std::vector<Row> rows;size_t row=0,first=0;Detail detail;std::vector<std::pair<std::string,std::string>> keys; };
// What the story needs to be seen (hudcards.h), in his language already: rows of words, some of which call, and of little marks, one for each case of an
// order: his, a friend's (by the first letter of the name), put into storage, on the ground, handed in, lost, not taken yet.
struct Bit { enum class Is : uint8_t { Text,Call,Number,Mine,Friend,Stored,Ground,Delivered,Lost,Open };std::string text;Is is=Is::Text; };
struct Note { bool on=false,low=false;std::vector<std::vector<Bit>> rows; };   // the first row is its title; low: the hand-in card further down, clear of the pictures on that page
// A question to him (askbox.h), in his language already. left: the time to answer; row: what Enter does.
struct Question { bool on=false;std::string head,text,left;std::vector<std::string> rows;size_t row=0;std::vector<std::pair<std::string,std::string>> keys; };
// What the players say (chatfeed.h), at the left; as somebody wrote it. at: since when it is seen (clock()); typing: he writes himself, left: letters that still fit.
constexpr double ChatSeconds=14;
struct Chat { struct Line { std::string name,text;uint32_t color=0xffffffff;double at=-1; };bool on=false,typing=false;std::string text;size_t left=0;std::vector<Line> lines;std::vector<std::pair<std::string,std::string>> keys; };
constexpr uint32_t ofRgb(uint32_t c){return 0xff000000u|(c&0xff)<<16|(c&0xff00)|(c>>16&0xff);}   // 0xRRGGBB as the colours of a scene
struct Tidings { struct Row { std::string text,sub;uint16_t icon=0;uint32_t tint=0xffffffff; };bool on=false;std::string title,key,more;std::vector<Row> rows; };   // what happened while he was away, once after a start; key: opens the menu
struct Hint { bool on=false,ask=false;std::string key,text,sub;uint32_t color=0xffffffff; };   // one line at the top: what a key does now (finder.h)
struct Greeting { struct Row { std::string name,text;bool now=false; };bool on=false,waits=false;std::string title,tip;std::vector<Row> rows;std::vector<std::string> here; };   // the title screen's card (cards.h); now: the menu row chosen; waits: for someone
struct Score { struct Side { std::string name;unsigned points=0;uint32_t color=0xffffffff;bool mine=false;int crate=0; };   // crate: its own (raid.h): 0 the match has none, 1 at home, 2 somebody has it, 3 it lies out there
   
    bool on=false,hurry=false,beat=false;std::string job,clock,zone,big,small;std::vector<Side> sides;unsigned to=0,count=0;uint32_t zoneColor=0xffffffff,bigColor=0xffffffff;float part=0; };   // a match (cards.h); big: in the middle, count: its seconds, part: what is left of them
// Someone who is not there: a light as high as a man that runs, his name over it and his way of the last seconds behind it. path: where he is
// when (clock()), drawn between those places, so that he runs smoothly however seldom the scene is published.
struct Racer { std::vector<std::pair<double,Vec3>> path;uint32_t color=0xffffffff;std::string name,sub; };
// A run under way (cards.h): the clock in the middle, what to do now on its left, his place on its right, the checkpoints under them, and how far
// from the best run he was at the last one.
struct Run {
    bool on=false,hurry=false;std::string clock,under,step,sub,place,of,gap,big,small;uint16_t icon=0;uint32_t stepColor=0xffffffff,gapColor=0xffffffff,bigColor=0xffffffff;
    unsigned done=0,all=0;std::string peril;float near=0;     // what comes after him (the tar), and how near it is: 0 far, 1 it has him
    float life=-1;                                            // what is left of the boss they have to beat, or of him if he is it: 0 to 1, below 0 not known
    struct Row { std::string place,name,text;bool mine=false,quiet=false; };std::vector<Row> field;   // at the end of a race: everyone, the best first; quiet: gave up
};
struct News { std::string text;uint32_t color=0xffffffff;double at=0; };   // what the others say and do while he builds and the game's own notices are out of the way; at: clock()
constexpr double NewsSeconds=9;constexpr size_t NewsMost=5;
struct Sheet { std::string title;std::vector<std::pair<std::string,std::string>> rows; };   // keys of one kind
struct Steps { std::string title;struct Row { std::string key,text;bool done=false; };std::vector<Row> rows;bool right=false; };   // the first flights: what to try, ticked off (firststeps.h); right: at the top right, clear of the order on the left
struct Song { bool on=false;std::string title,artist; };   // what begins to play: its name for a while, low on the left
struct Gauge { bool on=false;unsigned kmh=0;int metres=-1;float heat=0;bool wings=false; };   // a machine's speed, how high it flies (below 0: it does not), how hard its jets burn, the wings out
struct Wheel { bool on=false;std::string key;std::vector<std::string> words;int chosen=-1; };   // the quick chat: eight lines around the middle, clockwise from the top; key: held for it
struct Fire { double hit=0,hurt=0;float turn=0,part=0; };   // in a shoot-out, at clock(): when a round of his was at somebody; when one hit him, from which side (radians, right of the way he looks), and the part of his blood it cost
// Somebody of a job speaks to him (talkview.h): the line, written letter by letter from `at` (clock()) on, `when` the seconds to each of them, and what he can answer once all of it is there. alone: nothing else is drawn, as long as the camera is not back.
struct Speech { bool on=false,alone=false;std::string who,text;uint32_t color=0xffffffff;double at=0;std::vector<float> when;std::vector<std::string> answers;int chosen=0;std::vector<std::pair<std::string,std::string>> keys; };
// Something to pick up (picks.h, pickart.h): a bubble of light with its sign in it, that floats a little; round the game's own mesh where one is drawn there. A crystal has none: it glints, and where the game does not draw it, it is drawn here. open: how much of it shows past a hill (sight.h).
// Words that stand in the world (signkinds.h). at: under the middle of their lowest line; letter: how high one is, metres; look: 0 of light, 1 on a board, 2 over an arrow that runs towards yaw (degrees from north, east 90); turns: to whoever looks, else its front is yaw.
struct Sign { Vec3 at{};double yaw=0;bool turns=true;uint8_t look=0;uint32_t color=0xffffffff;float letter=.5f;std::string text;float open=1; };
struct Gem { Vec3 at{};uint32_t color=0xffffffff;uint16_t icon=0;float radius=.6f;bool crystal=false,drawn=false;float open=1; };
struct Pop { Vec3 at{};uint32_t color=0xffffffff;std::string text;double when=0; };   // one was taken there, at clock(): a ring that flies apart, and what it was
constexpr double PopSeconds=.9;constexpr float GemsFar=320;
struct Boon { uint16_t icon=0;uint32_t color=0xffffffff;std::string text;float part=0;bool hurry=false; };   // what he has of them for a while and how much of it is left (0 to 1), or how many crystals there are
// What a camera of the job shows (film.h), at clock(): the picture goes dark from..cut, is the camera's until end, and the game's again. textAt..textTo: the words under it; title: over the first of an opening. through: what is said of the run stays over it (its end).
struct Film { bool on=false,through=false;double from=0,cut=0,end=0,textAt=0,textTo=0;std::string text,title,sub;std::vector<std::pair<std::string,std::string>> keys; };
struct Blind { bool on=false;double until=0;std::string text; };   // he sees nothing until then (clock()), and what the others do meanwhile
struct Scene {
    Film film;Blind blind;Speech speech;Song song;Wheel wheel;Gauge gauge;Fire fire;
    double go=0;                                           // when the start is (clock()): it is counted down to, 0 none
    bool play=false;Hint hint;Greeting greeting;Score score;Run run;std::vector<Racer> racers;                          // instead of the editor's
    std::vector<Ring> rings;std::vector<Line> lines;std::vector<Label> labels;std::vector<Gem> gems;std::vector<Sign> signs;std::vector<Pop> pops;std::vector<Boon> boons;std::optional<Goal> goal;
    std::string title;std::vector<Chip> chips;std::string status;bool ready=false;   // the job, and whether it can be played
    std::string action;bool able=false;                     // what the main button does now, and whether it does
    std::string say;bool good=false;uint64_t saidAt=0;      // a message: done, or why not
    std::vector<Card> bar;size_t slot=0;bool barOn=true;    // the things at hand
    Panel panel;Catalogue catalogue;Menu menu;Tidings tidings;Question question;Chat chat;Note story,handIn,vote;
    std::string asks,typed;                                 // while something is written: what is asked, and the text so far
    std::vector<std::pair<std::string,std::string>> keys;   // a button and what it does
    std::vector<Sheet> sheets;                              // every key there is, on one card; empty: not asked for
    std::pair<std::string,std::string> sheetsEnd{"H","closes this"};   // what stands under them
    std::vector<News> news;Steps steps;
    bool cursor=false;float cx=0,cy=0;                      // the mouse's own pointer, in the catalogue
    std::string waiting;                                    // instead of everything else: on the way somewhere
};
// Something solid between the camera and what is drawn: the hull of its points, `round` metres thicker all round (two points: a
// limb, eight: a box). What lies behind it is not drawn over it (Cover). silhouette.h makes a person of them.
struct Part { std::vector<Vec3> at;float round=0; };
// A jet's flame: its mouth, the way it blows, how wide it is there and how long it is now (metres). Read in the same moment as the camera, as it moves with a vehicle.
struct Flame { Vec3 at{},back{};float wide=.2f,length=3;uint32_t color=0xffffb060; };
struct Cord { Vec3 from{},to{};uint32_t color=0xff5ad1ff;float width=3;double metres=0; };   // a strand somebody hangs on: drawn where both ends are in this frame; metres: a rope that long between two of them (tether.h)
struct Camera { Vec3 at{};std::array<float,9> rotation{1,0,0,0,1,0,0,0,1};float fov=70;std::vector<Part> solid={};bool outline=false;std::vector<Flame> flames={};std::vector<Cord> cords={}; };   // rows right, forward, up; the field of view across, degrees; solid: read in the same moment; outline: they are drawn too (the lab)
void publish(std::shared_ptr<const Scene>);     // nullptr: nothing is drawn. Said in the player's language (common/tongue.h)
void speak(Scene&);                             // every line of it in that language; names, songs and what players wrote stay
unsigned scriptsOf(const Scene&);               // the scripts its words need beyond Latin (tongue.h)
unsigned scripts();                             // and all that were needed so far: the fonts for them are read once
void camera(const Camera&);                     // every frame
std::pair<float,float> cursorNow();
void cursor(float x,float y);                   // every frame: where the mouse's pointer is, for a scene with `cursor` (cx and cy: where it was as the scene was made); below 0: as the scene says
inline constexpr uint64_t CameraFreshMs=250;    // so long what moves with it is drawn, once no other comes (a job is over): a flame would stand still in the picture
void aged(Camera&,uint64_t ms);                 // a camera of so long ago: without its flames and strands
double clock();                                 // the seconds the drawing goes by (Racer)
bool drawing();                                 // the overlay has drawn a frame lately: the game's own caption is not needed
std::string trouble();                          // why it cannot draw, "" when it can (or has not tried)
std::pair<unsigned,unsigned> size();            // the picture's, 0 before the first frame
// Where a place is on a picture of w by h: x, y and the depth in metres (behind the camera: not above 0).
std::array<double,3> project(const Camera&,const Vec3&,double w,double h);
// Where to point to a place that is out of the picture: a spot on an oval around its middle, clear of the cards, and the way the arrow goes from there (a unit, y down).
// What is behind him is pointed to below, on the side that is nearer. Nothing while the place is in the picture (what is behind the run's
// card at the top is not).
struct Pointer { double x=0,y=0,dx=0,dy=0; };
std::optional<Pointer> pointer(const Camera&,const Vec3&,double w,double h);
// The camera's solid parts as they are on a picture of w by h. The overlay is drawn over the finished picture, so whatever stands in
// front of a ring has to be left out of it by hand.
class Cover {
public:
    using At=std::array<double,2>;
    Cover()=default;
    Cover(const Camera&,double w,double h);
    float clear(double x,double y,double metres) const;                  // how much shows of a place there, so many metres deep: 0 hidden, 1 clear, between them at an edge
    bool touches(double x0,double y0,double x1,double y1) const;            // whether any part is near this box
    std::vector<std::vector<At>> outlines() const;                       // for the lab
    std::pair<double,double> along(const At& a,const At& b) const;       // the stretch of a line (0..1) that comes near one; empty: first >= second
private:
    struct Flat { std::vector<At> hull;double round=0,metres=0,soft=1,x0=0,y0=0,x1=0,y1=0; };
    std::vector<Flat> flat_;double x0_=0,y0_=0,x1_=0,y1_=0;
};
// Where the catalogue's parts are on a picture of w by h, for the drawing and for the pointer.
struct Box { float x=0,y=0,w=0,h=0;bool has(float px,float py) const {return px>=x&&px<x+w&&py>=y&&py<y+h;} };
// How large everything is drawn: as designed for a picture 1080 high, and on a smaller one not smaller than can be read.
inline std::atomic<float>& larger(){static std::atomic<float> v{1.f};return v;}   // the player's choice (Sizes)
constexpr int Sizes[]={100,125,150};              // what the player can choose, in percent
inline int sizeAfter(int now,int step){size_t i=0;while(i+1<std::size(Sizes)&&Sizes[i]<now)++i;if(step>0&&i+1<std::size(Sizes))++i;if(step<0&&i)--i;return Sizes[i];}
inline float scale(float h){return std::max(h/1080.f,std::min(.8f,h/900.f))*larger().load(std::memory_order_relaxed);}
struct Layout {
    float k=1;Box window,shelves,grid,detail,search;unsigned columns=4,rows=3;float cardW=0,cardH=0,gap=0,shelfH=0;
    static Layout of(float w,float h,size_t shelves=14);               // shelves: how many there are to show
    size_t firstRow(size_t card,size_t cards) const;                    // the first row shown, so that `card` is
    Box card(size_t i,size_t first) const;                              // of the row it is in; outside the grid when not shown
    Box shelf(size_t i) const {return {shelves.x,shelves.y+float(i)*shelfH,shelves.w,shelfH};}
};
inline Layout Layout::of(float w,float h,size_t shelves){
    Layout l;const float k=l.k=scale(h);const float W=std::min(w-120*k,1620*k),H=std::min(h-170*k,850*k);
    l.window={(w-W)/2,(h-H)/2-20*k,W,H};const float p=30*k,top=96*k;
    l.shelfH=std::min(56*k,(H-top-p)/float(std::max<size_t>(14,shelves)));l.shelves={l.window.x+p,l.window.y+top,236*k,H-top-p};
    const float detail=330*k;l.detail={l.window.x+W-p-detail,l.window.y+top,detail,H-top-p};
    l.grid={l.shelves.x+l.shelves.w+26*k,l.window.y+top,l.detail.x-26*k-(l.shelves.x+l.shelves.w+26*k),H-top-p};
    l.search={l.detail.x,l.window.y+28*k,detail,44*k};
    l.gap=14*k;l.columns=4;l.cardW=(l.grid.w-l.gap*float(l.columns-1))/float(l.columns);l.cardH=168*k;l.rows=unsigned(std::max(1.f,std::floor((l.grid.h+l.gap)/(l.cardH+l.gap))));return l;}
// The same for the group's menu. Heights of the list are in points of a 1080-line picture, so whoever chooses knows what fits (room).
struct MenuLayout {
    static constexpr float High=62,Head=42,Main=52,More=38;            // a row, the line over a part of the list, the button of Enter, the others over it
    float k=1;Box window,pages,list,detail;float pageH=0;
    static MenuLayout of(float w,float h);
    float room() const {return list.h/k;}
    static float high(const Menu::Row& r){return High+(r.head.empty()?0:Head);}
    static size_t keep(const std::vector<Menu::Row>&,size_t row,size_t first,float room);   // the first row in view, moved no further than it takes to have `row` in it
    Box page(size_t i) const {return {pages.x,pages.y+float(i)*pageH,pages.w,pageH};}
    Box row(const Menu&,size_t i) const;                               // without the line over it; empty when it is out of view
    Box act(const Menu::Detail&,size_t i) const;
};
inline MenuLayout MenuLayout::of(float w,float h){
    MenuLayout l;const float k=l.k=scale(h);const float W=std::min(w-120*k,1500*k),H=std::min(h-150*k,840*k);l.window={(w-W)/2,(h-H)/2-10*k,W,H};
    const float p=30*k,top=100*k,foot=62*k,side=248*k,right=std::min(400*k,W*.3f);l.pageH=58*k;l.pages={l.window.x+p,l.window.y+top,side,H-top-foot};
    l.detail={l.window.x+W-p-right,l.window.y+top,right,H-top-foot};l.list={l.pages.x+side+24*k,l.window.y+top,l.detail.x-24*k-(l.pages.x+side+24*k),H-top-foot};return l;}
// Where a question's answers are, one under the other: what is asked grows upwards from them, so whoever reads a click needs no letters measured.
struct QuestionLayout {
    float k=1,x=0,y=0,w=0;size_t rows=0;
    static constexpr float High=50,Step=58;
    static QuestionLayout of(float w,float h,size_t rows){QuestionLayout l;l.k=scale(h);l.w=std::min(660*l.k,w-80*l.k);l.x=(w-l.w)/2;l.y=std::min(h*.54f,h-(Step*float(rows)+80)*l.k);l.rows=rows;return l;}
    Box row(size_t i) const {return i<rows?Box{x+26*k,y+float(i)*Step*k,w-52*k,High*k}:Box{};}
    float foot() const {return y+float(rows)*Step*k+44*k;}             // its lower edge
};
inline size_t MenuLayout::keep(const std::vector<Menu::Row>& rows,size_t row,size_t first,float room){
    if(rows.empty())return 0;
    row=std::min(row,rows.size()-1);first=std::min(first,row);float used=0;for(size_t i=first;i<=row;++i)used+=high(rows[i]);
    while(first<row&&used>room)used-=high(rows[first++]);
    // Nothing is left free below while there is more above.
    for(size_t i=row+1;i<rows.size()&&used<=room;++i)used+=high(rows[i]);
    while(first&&used+high(rows[first-1])<=room)used+=high(rows[--first]);
    return first;}
inline Box MenuLayout::row(const Menu& m,size_t i) const {
    if(i<m.first||i>=m.rows.size())return {};
    float y=0;for(size_t n=m.first;n<i;++n)y+=high(m.rows[n]);
    if(y+high(m.rows[i])>room()+.5f)return {};
    return {list.x,list.y+(y+high(m.rows[i])-High)*k,list.w,(High-6)*k};}
inline Box MenuLayout::act(const Menu::Detail& d,size_t i) const {
    if(i>=d.acts.size())return {};
    const float x=detail.x+22*k,w=detail.w-44*k,low=detail.y+detail.h-20*k;if(!i)return {x,low-Main*k,w,Main*k};
    return {x,low-(Main+More*float(i)+6)*k,w,More*k};}
inline size_t Layout::firstRow(size_t card,size_t cards) const {
    const size_t all=cards?(cards-1)/columns+1:0,at=card/columns;if(all<=rows)return 0;
    return std::min(at>=rows-1?at-(rows-1)+(at+1<all?1:0):size_t(0),all-rows);}
inline Box Layout::card(size_t i,size_t first) const {
    const long row=long(i/columns)-long(first);const Box b{grid.x+float(i%columns)*(cardW+gap),grid.y+float(row)*(cardH+gap),cardW,cardH};
    return row<0||row>=long(rows)?Box{}:b;}
}
