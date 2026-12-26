#include "creator.h"
#include "places.h"
#include "pickart.h"
#include "signart.h"
#include "../common/factions.h"
#include "../common/utf8.h"
#include "forceart.h"
#include "formation.h"
#include "assets.h"
#include "buildkinds.h"
#include "cargokinds.h"
#include "icons.h"
#include "scenejob.h"
#include "scenerykinds.h"
#include "lampkinds.h"
#include "lightkinds.h"
#include "movekinds.h"
#include "skykinds.h"
#include "vehiclekinds.h"
#include <algorithm>
#include <iterator>
#include <tuple>
#include <cmath>
#include <map>
#include <set>
namespace mod::creator {
namespace {
using namespace icons;
// 0xAABBGGRR
constexpr uint32_t rgb(uint32_t v){return 0xff000000|(v&0xff)<<16|(v&0xff00)|(v>>16&0xff);}
constexpr uint32_t Ice=rgb(0x8BE0FF),Amber=rgb(0xFFB84D),Gold=rgb(0xFFDC73),Mint=rgb(0x6FE3C4),Clay=rgb(0xFFA978),Sky=rgb(0xA9C6FF),Coral=rgb(0xFF8178),Violet=rgb(0xCBA4FF),Rose=rgb(0xFF93B0),Blood=rgb(0xFF5C70),White=rgb(0xF2F7FA),Leaf=rgb(0x8CE99A),Chosen=rgb(0xFFCF5C);
struct Text { const char* id;const char* text;uint16_t icon;const char* tag; };
// What each thing is, for someone who has never seen it.
const Text Texts[]={
    {"shelter","Keeps the timefall off. Rest and repair cargo under it.",Shelter,""},{"generator","Charges vehicles and gear next to it.",Generator,""},{"postbox","Stores cargo for everyone.",Postbox,""},
    {"watchtower","Climb it to look far and mark what you see.",Tower,""},{"zipline","Two within reach of each other carry you across.",Zipline,""},{"ladder","Up a cliff, or across a gap.",Ladder,""},
    {"bridge_30","Crosses up to 30 metres.",Bridge,""},{"bridge_45","Crosses up to 45 metres.",Bridge,""},{"chiral_bridge","A light bridge over a chasm.",Bridge,""},{"jump_ramp","Sends a trike flying.",Ramp,""},
    {"trike","Fast, light, and it jumps.",Trike,""},{"truck","Slow and strong: carries a lot of cargo.",Truck,""},
    {"low_gravity","Everyone weighs next to nothing here. Jumps go high, falls are slow.",Lighter,""},{"high_gravity","Everyone weighs far more here. Leaps are short.",Heavier,""},
    {"well","Drags everyone in to its middle. A jump throws them out again, in the direction they look.",Vortex,""},{"repulsor","Pushes everyone away from its middle.",Push,""},{"updraft","Rising air that carries everyone up.",Lift,""},
    {"slipstream","A wind the way it points. Ride it for speed.",Wind,""},{"launch_pad","Throws whoever steps or drives on it. The arc shows how far.",Launch,""},{"cannon","Climb in, look where you want to go, and fire yourself there.",Mortar,""},
    {"portal","Place two: whoever goes into the one comes out of the other, as fast as they went in.",Hoop,"New"},
    {"timefall","Rain that ages what it touches.",Rain,""},{"storm","The heaviest timefall there is.",Storm,""},{"clear_sky","Holds the rain back here.",Sun,""},
    {"resins_small","The lightest crate.",Crate,""},{"resins","Light to carry.",Crate,""},{"metals","Heavy to carry.",Crate,""},{"ceramics","Heavy to carry.",Crate,""},{"chemicals","Middling to carry.",Crate,""},{"special_alloys","The heaviest crate.",Crate,""},{"chiral_crystals","Light, and worth picking up.",Crystal,""},
    {"hematic_grenades","Sam's blood against BTs. Five in a case.",Grenade,""},{"grenades","Five in a case. They kill.",Grenade,""},{"stun_bombs","Knock out everyone near. Five in a case.",Bolt,""},{"smoke_grenades","Nobody sees you in it. Five in a case.",Storm,""},
    {"handgun","It kills.",Pistol,""},{"anti_bt_handgun","Rounds of blood, for BTs.",Pistol,""},{"rifle","Kills people. With blood in it, BTs too.",Rifle,""},{"rifle_rubber","Rubber bullets: hurts, does not kill.",Rifle,""},
    {"shotgun","Up close, nothing is stronger.",Rifle,""},{"shotgun_riot","Rubber bullets, up close.",Rifle,""},{"bola_gun","Ties people up from afar.",Bolas,""},{"maser_gun","A flash that knocks people out and stops vehicles.",Bolt,""},
    {"sticky_gun","Pulls cargo to you, out of their hands too.",Strands,""},{"grenade_launcher","Grenades, further than anyone throws.",Rocket,""},{"rocket_launcher","Six rockets, for whatever is as tall as a tower.",Rocket,""},
    {"quad_launcher","Twelve rockets, four at a time. Heavy.",Rocket,""},{"decoy","Whoever steals it is in for a surprise.",Crate,""},
    {"blood_bag","Fills up your blood by itself. For everyone who fights with it.",BloodBag,""},{"climbing_anchors","A rope down a cliff. Five in a case.",Anchor,""},{"carry_ladder","Up a cliff or over a gap, wherever you like.",Ladder,""},
    {"pcc","Build a bridge, a shelter or a zip-line with it, right there.",Hammer,""},{"floating_carrier","Loads of cargo that float along behind you.",Cart,""},{"power_skeleton","Carry far more.",Exo,""},{"speed_skeleton","Run far faster.",Exo,""},
    {"terrain_skeleton","Firm on rocks, in snow and in rivers.",Exo,""},{"repair_spray","Mends the containers you carry.",Spray,""},
    {"mule","Wants your cargo, and throws spears to get it.",Mule,""},{"demens","Like a MULE, but shoots to kill.",Mule,"Deadly"},{"mule_friendly","A MULE on your side.",Mule,""},{"soldier","A skeleton soldier from the trenches.",Soldier,""},
    {"soldier_ww2","A skeleton soldier from the ruined city.",Soldier,""},{"soldier_vn","A skeleton soldier from the jungle.",Soldier,""},{"soldier_afg","A skeleton soldier from the desert.",Soldier,""},
    {"gazer","Drifts about and listens. Hold your breath.",Bt,""},{"jellyfish","Floats, and bursts when touched.",Jellyfish,""},{"btarea","Timefall and BTs all around this place.",Bt,""},{"hands","Reach out of the tar and pull you in. Needs a BT area.",Hands,""},
    {"gun_ww1","Holds a trench on its own.",Gun,""},{"gun_demens","A gun nest of the Demens.",Gun,""},{"gun_rubber","Rubber bullets: hurts, does not kill.",Gun,""},{"launcher","Shells from afar.",Mortar,""},{"launcher_b","Shell after shell after shell.",Mortar,""},
    {"launcher_ww2","Shells from afar.",Mortar,""},{"launcher_vn","Drops shells on you from above.",Mortar,""},{"tank","Rolls in with its gun turning.",Tank,""},{"plane_ww1","Biplanes and bombers overhead.",Plane,""},{"plane_ww2","Fighters that strafe the ground.",Plane,""},{"plane_vn","Helicopters, and napalm.",Plane,""},
    {"titan","As tall as a tower. The ground around it turns to tar.",Titan,"Boss"},{"whale","Swims through tar and sky.",Whale,"Boss"},{"octopus","A catcher with grabbing arms.",Octopus,"Boss"},{"quad","A lion of tar: fast, and it leaps.",Lion,"Boss"},{"ghost","Rises where you stand, and grabs.",Bt,"Boss"},
    {"higgs","The man in the golden mask.",Skull,"Boss"},{"cliff","Leads his soldiers through the trenches.",Skull,"Boss"},{"cliff_ww2","Leads his soldiers through the ruined city.",Skull,"Boss"},{"cliff_vn","Leads his soldiers through the jungle.",Skull,"Boss"}};
// The cards of the game's own scenery (scenerykinds.h): what each looks like, and a line about it.
struct Look { const char* family;uint16_t icon;const char* text; };
const Look Looks[]={
    {"ruined_building",Ruin,"What is left of a city: offices, a bank, flats."},{"ruined_block",Ruin,"A whole piece of a dead city. Heavy: one or two."},
    {"ruined_mall",Ruin,"Halls and arches of a shopping centre."},{"war_house",Ruin,"Fronts and balconies from the battlefield city."},
    {"ruined_wall",Bricks,"Walls with holes in them, up to a whole street long."},{"ruined_pillar",Column,"Concrete and bent steel."},
    {"rubble",Rubble,"Chunks and slabs to hide behind."},{"rubble_heap",Rubble,"A hill of it, to climb over."},
    {"broken_road",Road,"Cracked asphalt and fallen flyovers."},{"steel_frame",Frame,"Bare frames and trusses."},
    {"beam",Frame,"Girders, one by one. Tilt them into a ramp."},{"house",House,"Homes, towers and shop fronts."},
    {"warehouse",Depot,"Halls for lorries and freight."},{"shelter_part",Bunker,"Concrete halls and passages."},
    {"shelter_wall",Bricks,"Thick walls around a bunker."},{"gate",Gate,"Big doors, open or shut. They do not move."},
    {"centre",Centre,"Halls, terminals and walls of the distribution centers."},{"prepper",Bunker,"Hatches, water tanks and antennas."},
    {"hospital",Cross,"Rooms and corridors."},{"laboratory",Flask,"Rooms full of pipes and cables."},
    {"crematorium",Flame,"The incinerator, in parts."},{"windfarm",Windmill,"The towers and halls of the wind farm."},
    {"port",Anchor,"Quays, piers and dock halls."},{"station",Antenna,"Observatory and weather station."},
    {"farm",House,"The farm, whole."},{"private_room",Bed,"What is in Sam's room, without Sam."},
    {"road",Road,"Lanes to drive on. Tilt one and it is a ramp."},{"wall",Bricks,"Plain walls and panels, from one metre to a hundred."},
    {"floor",Floor,"Slabs to stand on. Raise one and it is a roof."},{"pillar",Arch,"Columns, posts and arches."},
    {"stairs",Stairs,"Steps, ladders and walkways."},{"door",Door,"Frames, shutters and panes."},
    {"crane",Crane,"Harbour and building cranes."},{"silo",Silo,"Silos, chimneys and water tanks."},
    {"pipe",Pipe,"Pipes, ducts, sewers to crawl through."},{"camp_tent",Tent,"The tents MULEs live in. Solid, with doors."},
    {"old_tent",Tent,"Collapsed, worn, left behind."},{"barricade",Barrier,"Low cover to shoot from."},
    {"sandbags",Sandbags,"Stacks of them, straight and round."},{"trench",Trench,"Trench walls with planks."},
    {"range",Target,"Walls and ramps of a shooting range."},{"fence",Fence,"Wire, rails and boards."},
    {"container",Container,"Shipping containers and skips."},{"box",Crate,"Crates and pallets that lie about."},
    {"watchtower_old",Mast,"Lookouts, masts and poles."},{"campfire",Fire,"Fires, beds, pots and firewood."},
    {"lamp",Lamp,"Street lamps and floodlights. They shine, in the colour you choose."},{"sign",Sign,"Road signs, boards and flags."},
    {"machine",Gear,"Generators, pumps and consoles."},{"wreck",Car,"Rusted cars, vans and lorries."},
    {"big_vehicle",Ship,"What did not get away in time, and a tank from the trenches."},{"cart",Cart,"Trolleys and barrows."},
    {"furniture",Chair,"Shelves, desks, chairs and rugs."},{"garbage",Bin,"Bags, buckets and tins."},
    {"statue",Statue,"Stone people and what is left of them."},{"books",Book,"Piles of paper from before."},
    {"tools",Hammer,"Left where they were dropped."},{"boards",Boards,"Planks and metal sheets, for bridges and walls."},
    {"hologram",Eye,"Odd things the game keeps for its own use."},{"cliff",Cliff,"Rock faces, up to a mountainside."},
    {"lava",Lava,"Black, sharp and hard to walk on."},{"rock",Rock,"From a stone to a boulder like a house."},
    {"ground",Earth,"Mounds, craters and beaches."},{"tree",Tree,"Alive, dead and burnt."},
    {"plants",Grass,"Grass, moss, ivy and ferns."},{"tar",Drop,"Black puddles and shapes in the tar."},
    {"strands",Strands,"What hangs from the sky on the other side."},{"bones",Bone,"Of whales and people, and soldiers who fell in the war."},
    {"water",Waves,"Streams, falls and icebergs. No depth to it."},
    {"figure",Person,"The people of the story as toy figures, from as small as a hand to as large as a tower."},{"bt_figure",Bt,"What comes out of the tar, as figures. The titan too."},
    {"crystal_piece",Crystal,"One of them, or one as large as a house."},{"headgear",Skull,"Of the soldiers who fell, and what is left of one."},
    {"boot",Walk,"Sam's, and other people's. Large ones make a gate."},{"shell",Mortar,"What falls from the sky in a war."},
    {"aircraft",Plane,"From a war that is long over. It does not fly."},{"likeness",People,"Sam's size, without Sam."},
    {"print",Eye,"A house of blue light, as the printer sees it. Or the house itself, that nobody runs into."},{"miniature",Truck,"Small things from Sam's room, at the size of the real ones."},
    {"creature",Wind,"They stand still, whatever happens."}};
const char* const SceneryShelves[]={"Ruins","Buildings","Camps","Things","Nature","Statues"};
bool sceneryShelf(const std::string& s){for(auto* n:SceneryShelves)if(s==n)return true;return false;}
constexpr uint32_t SceneryTints[]={rgb(0xD9B690),rgb(0xA9BFD0),rgb(0xE2A65F),rgb(0xBFC6A8),rgb(0x8FD0A0),rgb(0xE8D38A)};
const Text* textOf(const std::string& id){for(auto& t:Texts)if(id==t.id)return &t;return nullptr;}
std::string trim(double v){char b[32];std::snprintf(b,sizeof b,"%.0f",v);return b;}
double ground2(const jobs::Point& a,const jobs::Point& b){return std::hypot(a.x-b.x,a.z-b.z);}
}
namespace {
struct Option { const char* name;const char* label;const char* unit;const char* off;int first,step;const char* help; };
extern const Option Options[23];
constexpr unsigned MembersDrawn=40,ArmedAtOnce=120;
bool offered(const Option&,const std::string& kind,const trapopts::Options& has,spawnkinds::Behaviour);   // this build can do it with this one
// What can be set on a thing, for the catalogue: "Size|Name|...".
std::string facts(const Kind& k){
    std::vector<std::string> v;
    if(k.id=="start:surprise")return "What it is about|Who is in the way|What to ride|The weather|The light|A song";
    if(k.shelf=="Light")return "From the start|From an area on|From a checkpoint on";
    if(whole(k.id)||together(k.id)){std::map<std::string,int> n;for(auto& p:parts(k.id))if(!p.what.empty()&&p.what!="start"){const auto* x=find(p.what);const std::string name=x?x->name:p.what;if(!n[name]++)v.push_back(name);}
        std::string s;for(auto& i:v)s+=(s.empty()?"":"|")+i+(n[i]>1?" x"+std::to_string(n[i]):"");return s;}
const auto* x=spawnkinds::find(k.id);
    if(x){if(x->limit>1)v={"How many","Spread"};int ways=0;for(auto b:{spawnkinds::Behaviour::Roam,spawnkinds::Behaviour::Hold,spawnkinds::Behaviour::Toward})ways+=spawnkinds::allows(*x,b);ways+=scenejob::follows(k.id);if(ways>1)v.push_back("What it does");
        for(auto& q:Options)if(offered(q,k.id,{},spawnkinds::allows(*x,spawnkinds::Behaviour::Roam)?spawnkinds::Behaviour::Roam:spawnkinds::Behaviour::Hold))v.push_back(q.label);}
    else if(const auto* pk=pickkinds::find(k.id)){if(pk->id==pickkinds::Id::Crystal)v={"Colour","Worth","Comes back after","Height","What follows"};else v={"Comes back after","Height","For whoever is first","What follows"};}
    else if(k.id==shotkinds::Asset)v={"How long","How it moves","Lens","Words"};else if(k.shelf=="Vehicles")v={"Facing","Jets","Wings","Hovers","Wheels"};else if(k.shelf=="Structures")v={"Facing"};else if(cargokinds::own(k.id))v={"How many","Comes back after"};else if(k.id==forcekinds::of(forcekinds::Id::Portal).name)v={"Leads to","Size","Speed","Facing","Tilt","Height"};else if(const auto* fk=forcekinds::find(k.id)){v={"Size","Strength"};if(fk->aimed)v.push_back("Facing");if(fk->id==forcekinds::Id::Pad)v.push_back("Steepness");}else if(sceneryShelf(k.shelf)){const auto* f=scenerykinds::family(k.id.substr(5));v={f?"Which of "+std::to_string(f->count):"Which one"};if(f&&scenerykinds::Kinds[f->first].file)v.push_back("Size");for(auto* q:{"Facing","Height","Tilt","In a row"})v.push_back(q);}else if(k.shelf=="Weather")v={"Size"};else if(k.id=="patrol")v={"At the end of it"};else if(k.id=="message")v={"The words","Size"};else if(k.shelf=="Songs")v={"Which song","Size"};else if(k.shelf=="The job"||k.shelf=="Compete")v={"Size"};
    if(k.id!="patrol"&&k.id!="message"&&k.id!="start"&&k.id!="finish"&&k.id!="capture"&&!scene::baseOf(k.id))v.push_back("Name");
    std::string s;for(auto& i:v)s+=(s.empty()?"":"|")+i;return s;}
}
namespace { std::vector<Song>& known(){static std::vector<Song> v;return v;} bool stale=false;
std::string clock(unsigned s){char b[16];std::snprintf(b,sizeof b,"%u:%02u",s/60,s%60);return b;} }
const std::vector<Song>& songs(){return known();}
namespace { std::vector<std::pair<std::string,std::string>>& ofHis(){static std::vector<std::pair<std::string,std::string>> v;return v;} }
void published(std::vector<std::pair<std::string,std::string>> v){ofHis()=std::move(v);}
std::string songName(unsigned id){for(auto& s:known())if(s.id==id)return s.title+(s.artist.empty()?"":", "+s.artist);return "Song "+std::to_string(id);}
const std::vector<overlay::Shelf>& shelves(){
    static size_t with=size_t(-1);static std::vector<overlay::Shelf> v;
    if(with==known().size()&&!stale)return v;
    with=known().size();stale=false;v=[]{std::vector<overlay::Shelf> s{{"Begin with",Wand,Ice,0},{"The job",Flag,Ice,0},{"Compete",Capture,Amber,0},{"Pick-ups",Crystal,Gold,0},{"People",Person,Rose,0},{"Scenes",Layers,Mint,0},{"Moving",Turn,Sky,0},{"Cargo",Crate,Gold,0},{cargokinds::Arms,Rifle,Clay,0},{cargokinds::Gear,Exo,Mint,0},{"Vehicles",Truck,Mint,0},{"Forces",Vortex,Violet,0},{"Structures",Shelter,Clay,0},{"Ruins",Ruin,SceneryTints[0],0},{"Buildings",House,SceneryTints[1],0},{"Camps",Tent,SceneryTints[2],0},{"Things",Car,SceneryTints[3],0},{"Nature",Cliff,SceneryTints[4],0},{"Statues",Statue,SceneryTints[5],0},{"Weather",Rain,Sky,0},{"Light",Moon,Gold,0},{"Songs",Note,Leaf,0},
        {"Enemies",Mule,Coral,0},{"BTs",Bt,Violet,0},{"War machines",Tank,Rose,0},{"Bosses",Titan,Blood,0}};
        for(auto& k:kinds())for(auto& x:s)x.count+=x.name==k.shelf;
        s.erase(std::remove_if(s.begin(),s.end(),[](auto& x){return !x.count;}),s.end());
        return s;}();
    return v;}
namespace { std::vector<Kind>& table(); }
const std::vector<Kind>& kinds(){return table();}
bool songs(std::vector<Song> v){
    auto same=[](const Song& a,const Song& b){return a.id==b.id&&a.title==b.title;};
    if(v.size()==known().size()&&std::equal(v.begin(),v.end(),known().begin(),same))return false;
    known()=std::move(v);stale=true;auto& k=table();
    k.erase(std::remove_if(k.begin(),k.end(),[](const Kind& x){return x.shelf=="Songs";}),k.end());
    auto after=k.begin();for(auto i=k.begin();i!=k.end();++i)if(i->shelf=="Weather")after=i+1;
    std::vector<Kind> add;for(auto& s:known())add.push_back({"song:"+std::to_string(s.id),s.title,s.artist+(s.seconds?", "+clock(s.seconds):""),"",uint16_t(Note),Leaf,"Songs"});
    k.insert(after,add.begin(),add.end());return true;}
namespace {
std::vector<Kind>& table(){
    static std::vector<Kind> v=[]{
        std::vector<Kind> k{
            {"start:delivery","Delivery","Crates here, a delivery point there, and MULEs on the way.","",Delivery,Ice,"Begin with"},
            {"start:race","Race","Four checkpoints and two trikes to reach them with.","Compete",Speed,Ice,"Begin with"},
            {"start:load","Delivery race","Everyone sets out with four crates of their own, and MULEs want them. Whoever brings all of theirs home first wins.","New",Crate,Ice,"Begin with"},
            {"start:care","Eggshells","Three crates that must not get a scratch, rubble in the way, and wind from the side. Slow is fast.","New",Crate,Ice,"Begin with"},
            {"start:sky","Sky race","A truck with jets and wings, and eight gates in the air.","Wild",Hoop,Ice,"Begin with"},
            {"start:tar","The floor is tar","Half a minute, then all the ground is tar. Slabs of road in the sky, leaps from one to the next. The last one standing wins.","Wild",Drop,Ice,"Begin with"},
            {"start:flood","Outrun the tar","A wave of tar comes from the start and does not stop. Trikes, four checkpoints, and no way back.","Wild",Drop,Ice,"Begin with"},
            {"start:ride","Ride the whale","A whale to climb on, and five gates in the air. Whoever is quickest flies it, the others sit behind.","Wild",Whale,Ice,"Begin with"},
            {"start:monster","One of you is the titan","One player becomes the titan. The others find launchers and grenades at the start, and have ten minutes to bring it down.","Wild",Titan,Ice,"Begin with"},
            {"start:giant","One giant against all","Whoever starts it is five times as large, the others are small. Stay out from under those feet. The last one standing wins.","Wild",People,Ice,"Begin with"},
            {"start:cannon","Cannonballs","Three cannons, three landing places. Whoever misses walks.","Wild",Mortar,Ice,"Begin with"},
            {"start:train","The long train","One truck, ten floating wagons, and bends. The delivery is not the hard part.","Wild",Truck,Ice,"Begin with"},
            {"start:teams","Team battle","Two teams, three zones. Hold more of them than the others.","Compete",People,Ice,"Begin with"},
            {"start:sides","Side against side","Bridges, the MULEs and The Drowned: a base for each, and four zones between them. Everyone plays for the side they are on.","New",People,Ice,"Begin with"},
            {"start:shootout","Shoot-out","Two sides, a base for each, weapons in both and cover between them. Whoever knocks somebody out has the points.","Compete",Rifle,Ice,"Begin with"},
            {"start:favour","A favour","Somebody sits by a broken truck and asks you for something. What you answer decides what waits for you.","",Person,Ice,"Begin with"},
            {"start:guide","Follow the light","Pitch dark, and the dead are out. One who knows the way goes ahead with a lantern: stay close.","",Moon,Ice,"Begin with"},
            {"start:home","Bring them home","Somebody has been sitting out there for days. Lead them home, past a camp that hears you coming.","",Person,Ice,"Begin with"},
            {"start:raid","Steal the crate","Each side has a crate in its base. Take theirs, bring it home on foot, and do not lose yours.","Compete",Crate,Ice,"Begin with"},
            {"start:rush","Crystal rush","Crystals everywhere, the best ones high up, and things that make you quicker, larger or unhurt. Five minutes, the most points win.","Compete",Crystal,Ice,"Begin with"},
            {"start:hunt","Treasure hunt","Five blue crystals are hidden in the ruins. Once you have them all, a gate opens to the last ones.","",Crystal,Ice,"Begin with"},
            {"start:capture","Capture match","A zone to hold in a storm, with cover around it.","Compete",Capture,Ice,"Begin with"},
            {"start:ambush","Ambush","A quiet road, until someone walks into the wrong place.","",Warn,Ice,"Begin with"},
            {"start:waves","Last stand","A watchtower, a shelter, and MULEs who keep coming.","",Mule,Ice,"Begin with"},
            {"start:heist","Heist","The cargo is in their camp. Get in, get it, get out.","",Crate,Ice,"Begin with"},
            {"start:night","Night delivery","Pitch dark. One small crate, lamps to go by, and the dead between them.","",Moon,Ice,"Begin with"},
            {"start:dusk","One whole night","Set out at dusk, arrive at dawn. What lies between is dark.","",Moon,Ice,"Begin with"},
            {"start:dead","Through the BTs","One small crate, and the dead between you and its place.","",Bt,Ice,"Begin with"},
            {"start:boss","Boss fight","A titan, launchers at the start, a shelter to hide in, and points for beating it.","Boss",Titan,Ice,"Begin with"},
            {"start:course","Obstacle course","Up with the lift, past a sweeping beam, over a gorge, between the pistons, across the stones. Whoever falls begins again.","",Trophy,Ice,"Begin with"},
            {"start:rope","On one rope","Everyone on one rope, thirty metres up, over an obstacle course. Whoever falls hangs from the others and climbs back up.","New",Strands,Ice,"Begin with"},
            {"start:strands","On a strand","Pieces of road hang in the sky. Swing from one to the next, through the gates between them.","New",Strands,Ice,"Begin with"},
            {"start:portals","The short way","In at one portal, out at another high up. A fall into the next one is a shot over the plain.","New",Hoop,Ice,"Begin with"},
            {"start:sumo","Off the island","A piece of road in a sea of tar, and everyone can shove. The last one on it wins.","New",Push,Ice,"Begin with"},
            {"start:catch","Catch me","Whoever starts it catches, and whoever is caught catches too. Containers to run round, crystals that make you quicker, leaps to get away.","New",Speed,Ice,"Begin with"},
            {"start:hide","Hide and seek","Half a minute to hide in the ruins, then somebody comes looking. Whoever is found looks too.","New",Eye,Ice,"Begin with"},
            {"start:escort","Big Blue","An old truck that only rolls while one of you walks beside it, and never while an enemy does. Three camps lie on its way.","New",Truck,Ice,"Begin with"},
            {"start:ship","The sky freighter","A ship sails through the air, and through three gates. Whoever is on deck by then goes through them. A cannon shoots you up there.","New",Ship,Ice,"Begin with"},
            {"start:hub","A place to meet","People who know what goes on here and show you the way to it, boards with the news, and lamps all night. Let it stay as your home, or as the hub of your server.","New",Star,Ice,"Begin with"},
            {"start:siege","MULE storm","A tower, shelters, weapons for everyone, and MULEs from two sides, wave after wave. The more of you, the more of them.","New",Mule,Ice,"Begin with"},
            {"start:whale","Night of the whale","Pitch dark, the dead all around, and something large swims above them. It lasts longer the more of you there are.","New",Bt,Ice,"Begin with"},
            {"start:guard","The titan's guard","A titan, and soldiers who guard it. Bring everyone you know: both get stronger with each of you.","New",Titan,Ice,"Begin with"},
            {"start:surprise","Surprise me","No idea yet? A new job every time, to play as it is or to change.","",Star,Ice,"Begin with"},
            {"checkpoint","Checkpoint","A place to reach, in the order you place them.","",Pin,Ice,"The job"},{"finish","Delivery point","Where the cargo goes.","",Delivery,Ice,"The job"},
            {"gate","Sky gate","A ring in the air that everyone has to go through. It floats before you: fly the course and leave one at every turn.","Wild",Hoop,Ice,"The job"},
            {"area","Area","Link enemies with it: they come when someone walks in.","",Layers,Ice,"The job"},{"message","Message","Words shown to whoever walks in here.","",Message,Ice,"The job"},{"camera","Camera","For some seconds everybody sees what you see now, with your words under it. By itself it is part of the opening.","",Camera,Ice,"The job"},{"sign","Sign","Words that stand in the world: a name over a gate, the way at a fork, the rules where it begins.","",Letters,Ice,"The job"},{"start","Start","Where the job begins.","",Flag,Ice,"The job"},
            {"capture","Capture zone","A point a second for whoever holds it alone.","",Capture,Amber,"Compete"},
            {"base1","Blue base","The blue side begins here and comes back here. Here it cannot be hurt.","",Shield,jobs::SideColors[0],"Compete"},{"base2","Orange base","The orange side begins here and comes back here. Here it cannot be hurt.","",Shield,jobs::SideColors[1],"Compete"},
            {"base3","Green base","The green side begins here and comes back here. Here it cannot be hurt.","",Shield,jobs::SideColors[2],"Compete"},{"base4","Purple base","The purple side begins here and comes back here. Here it cannot be hurt.","",Shield,jobs::SideColors[3],"Compete"},
            {"scene:camp","MULE camp","Tents, crates and sandbags, and six MULEs who live there.","",Tent,Mint,"Scenes"},
            {"scene:street","Dead street","Ruins on both sides, wrecks and rubble between them.","",Ruin,Mint,"Scenes"},
            {"scene:yard","Container yard","Lanes and corners: good cover for a match.","",Container,Mint,"Scenes"},
            {"scene:roadblock","Roadblock","Cars across the way and four MULEs behind them.","",Barrier,Mint,"Scenes"},
            {"scene:trench","Trench","A line of trench with dead soldiers and a gun.","",Trench,Mint,"Scenes"},
            {"scene:square","Bombed square","Broken house fronts, rubble, and soldiers in it.","",Ruin,Mint,"Scenes"},
            {"scene:platform","Platform","A slab of road that carries you across and comes back.","",Floor,Sky,"Moving"},
            {"scene:ferry","Ferry","A raft that goes along a route and comes back. Move the points of its route, or place more.","New",Route,Sky,"Moving"},
            {"scene:train","Train","Four wagons that go round and round. Jump on.","New",Truck,Sky,"Moving"},
            {"scene:ship","Freighter in the sky","A ship of two hundred and forty metres, on its way through the air. Get up there with a leap, a strand or a cannon.","New",Ship,Sky,"Moving"},
            {"scene:lift","Lift","Twelve metres up, a rest, and down again.","",Lift,Sky,"Moving"},
            {"scene:gate","Gate","A wall whose middle sinks into the ground when somebody walks up to it, and closes behind them.","",Gate,Sky,"Moving"},
            {"scene:bridge","Drawbridge","Two halves that tip up together. Whoever is late slides off.","",Bridge,Sky,"Moving"},
            {"scene:stones","Stepping stones","Six stones that sink one after another. Keep up with them.","",Stairs,Sky,"Moving"},
            {"scene:sweeper","Sweeping beam","It goes round and throws whoever does not jump.","",Turn,Sky,"Moving"},
            {"scene:pistons","Pistons","Containers that shoot out from both sides, one after another.","",Container,Sky,"Moving"},
            {"scene:carousel","Carousel","Four slabs that go round in a circle.","",Hoop,Sky,"Moving"},
            {"scene:mill","Mill","Four long arms. Walk through between two of them.","",Windmill,Sky,"Moving"}};
        for(auto& f:pickkinds::Kinds)k.push_back({f.name,f.title,f.what,"",pickart::sign(f.id),f.color,"Pick-ups"});
        for(auto& f:personkinds::Folks)k.push_back({std::string("folk:")+f.id,f.title,f.text,"",Person,Rose,"People"});
        constexpr uint32_t Crates[]={rgb(0xF2C14E),rgb(0xF2A33C),rgb(0xB9C7D6),rgb(0xE6DCC8),rgb(0x9BD770),rgb(0xD49BE8),rgb(0xF6E27A)};size_t n=0;
        auto add=[&](const std::string& id,const std::string& name,const char* shelf,uint32_t tint){const auto* t=textOf(id);k.push_back({id,name,t?t->text:"",t?t->tag:"",t?t->icon:uint16_t(Blank),tint,shelf});};
        for(auto& c:cargokinds::Kinds)add(c.name,c.title,c.shelf,!c.own()?Crates[n++%7]:c.arms()?Clay:Mint);
        for(auto& c:vehiclekinds::Kinds)add(c.name,c.title,"Vehicles",Mint);
        for(auto& c:forcekinds::Kinds)add(c.name,c.title,"Forces",Violet);
        for(auto& c:buildkinds::Kinds)if(std::string(c.name)!="ladder")add(c.name,c.title,"Structures",Clay);   // a ladder set down like this is not to be seen (live bld1)
        for(auto& f:scenerykinds::Families)for(size_t i=0;i<std::size(SceneryShelves);++i)if(std::string(f.shelf)==SceneryShelves[i])
            for(auto& l:Looks)if(std::string(l.family)==f.id)k.push_back({std::string("look:")+f.id,f.title,l.text,f.count>1?std::to_string(f.count):std::string(),l.icon,SceneryTints[i],f.shelf});
        for(auto& c:skykinds::Kinds)add(c.name,c.title,"Weather",Sky);
        k.push_back({"do:light none","As it is","The game's own light.","",Sun,White,"Light"});
        for(auto& c:lightkinds::Kinds){const std::string id=c.id;const auto& q=c.light.tint;const auto part=[](float v){return uint32_t(std::lround(120+135*std::clamp(v,0.f,1.f)));};
            k.push_back({"do:light "+id,c.title,c.what,"",uint16_t(id=="night"||id=="dark"?Moon:id=="evening"||id=="dawn"?Sun:id=="alarm"?Warn:id=="frost"?Crystal:Cloud),0xff000000u|part(q[2])<<16|part(q[1])<<8|part(q[0]),"Light"});}
        for(auto s:{"Enemies","BTs","War machines","Bosses"})for(size_t i=0;i<assets::count();++i){const auto a=assets::at(i);const auto t=assets::shown(a.name);
            if(a.refused.empty()&&std::string(t.shelf)==s)add(a.name,t.title?t.title:a.name,s,*s=='E'?Coral:s[1]=='T'?Violet:*s=='W'?Rose:Blood);}
        for(size_t i=0;i<k.size();++i)if(k[i].id=="mule"){k.insert(k.begin()+long(i),{"patrol","Patrol point","Choose an enemy, a person or a piece of scenery, then place where it should go.","",Route,Coral,"Enemies"});break;}
        return k;}();
    return v;}
}
const Kind* find(const std::string& id){
    if(const auto* s=scenerykinds::find(id))return find(std::string("look:")+scenerykinds::familyOf(*s).id);   // a piece of scenery: its card
    if(personkinds::is(id))if(const auto* f=personkinds::folk(id))return find(std::string("folk:")+f->id);
    for(auto& k:kinds())if(k.id==id)return &k;return nullptr;}
std::vector<flyedit::Item> items(){std::vector<flyedit::Item> v;for(auto& k:kinds()){v.push_back({k.id,k.name,k.shelf,k.text});
    if(k.id.rfind("look:",0)==0)if(const auto* f=scenerykinds::family(k.id.substr(5))){v.back().shown=f->shown;for(size_t i=0;i<f->count;++i)v.back().looks.push_back(scenerykinds::asset(scenerykinds::Kinds[f->first+i]));}
    if(k.id.rfind("folk:",0)==0)for(auto& f:personkinds::Folks)if(k.id.substr(5)==f.id)v.back().looks=personkinds::bodies(f);}
    // Shelf by shelf as they are drawn: the hand's shelves are in the order of their first things, and the row that is lit has to be the one that lies open.
    const auto place=[](const flyedit::Item& i){const auto& s=shelves();return std::find_if(s.begin(),s.end(),[&](auto& x){return x.name==i.shelf;})-s.begin();};
    std::stable_sort(v.begin(),v.end(),[&](auto& a,auto& b){return place(a)<place(b);});return v;}
namespace {
// What is in it, the most first: "3 MULE, Timefall shelter".
std::string inIt(const kits::Kit& k,const char* between){
    std::vector<std::pair<std::string,unsigned>> n;for(auto& o:k.things){const auto* x=find(!o.asset.empty()?o.asset:o.kind==scene::Kind::Checkpoint?"checkpoint":"area");const std::string name=x?x->name:o.asset;
        auto i=std::find_if(n.begin(),n.end(),[&](auto& p){return p.first==name;});if(i==n.end())n.push_back({name,o.count});else i->second+=o.count;}
    std::string s;for(auto& p:n)s+=(s.empty()?"":between)+(p.second>1?std::to_string(p.second)+" ":"")+p.first;return s;}
const Kind* kitKind(const jobeditor::Editor& e,const std::string& id){   // valid until the next call
    static Kind k;for(auto& x:e.kits())if("kit:"+x.id==id){k={id,x.name,inIt(x,", "),"Mine",uint16_t(Wand),Mint,flyedit::Hand::Mine};
        if(const auto* f=x.things.size()==1||!x.things.front().asset.empty()?find(x.things.front().asset):nullptr)k.icon=f->icon;return &k;}
    return nullptr;}
// Why it cannot be played yet, for the player; "" when it can.
std::string missing(const jobeditor::Editor& e){
    if(e.valid())return {};
    if(e.things().size()<=1)return "Place something, or begin with a whole job";
    std::string s=e.errors().empty()?"Nothing to do in it yet":e.errors().front();
    if(s.rfind("nothing to do yet",0)==0)s="Give it a goal: a checkpoint, a capture zone, cargo with a delivery point, or enemies to beat";
    if(s.find("crates to steal need a base")!=std::string::npos)s="Crates to steal need a base for every side: they are under Compete";
    if(s.find("nothing gives points")!=std::string::npos)s="Nothing gives points yet: a capture zone, a checkpoint, crystals, enemies or crates to steal";
    if(s.find(" never comes to ")!=std::string::npos)s="Somebody has to get to a place their way never comes to: move their points, or let them come along";
    if(s.find(" has no end")!=std::string::npos)s="Something happens once somebody is there, but their way has no end: let them stay at the end of it, or choose where they have to get to";
    return s;}
}
std::vector<flyedit::Item> mine(const jobeditor::Editor& e){std::vector<flyedit::Item> v;for(auto& k:e.kits())v.push_back({"kit:"+k.id,k.name,flyedit::Hand::Mine,inIt(k,", ")});std::sort(v.begin(),v.end(),[](auto& a,auto& b){return a.name<b.name;});return v;}
std::vector<Deed> deeds(const jobeditor::Editor& e,const std::vector<std::string>& saved,const std::string& why,const std::string& tryWhy,const Along& along,const Stay& stay){
    std::vector<Deed> v;const std::string lacks=missing(e),name=e.draft().name;const bool named=name!="New job";
    auto add=[&](const std::string& id,const std::string& n,const std::string& text,const char* tag,uint16_t icon,uint32_t tint,const char* verb){overlay::Card c;c.name=n;c.text=text;c.tag=tag;c.icon=icon;c.tint=tint;c.verb=verb;v.push_back({id,c});};
    const std::string no=!why.empty()?why:along.on&&!along.mine?"It is "+along.by+"'s job, and only "+along.by+" can publish it":lacks;
    const bool again=!e.draft().id.empty()&&e.draft().id.rfind("local-",0)!=0;   // on the server already, by him
    add("do:publish",again?"Publish again":"Publish",!no.empty()?no:again?std::string("The next version of it. Everyone who opens it gets this one"):std::string("Puts it on this server for everyone to play")+(named?"":". You name it first"),no.empty()?"":"Not yet",Message,no.empty()?Leaf:White,"Publish");
    if(again&&why.empty()&&!along.on&&e.draft().version>1){const auto now=e.draft().version;add("do:earlier","Version "+std::to_string(now-1)+" again","The job as it was before version "+std::to_string(now)+". What you have now is saved first, beside it","",Undo,Ice,"Open");}
    const std::string hold=!why.empty()?why:!tryWhy.empty()?tryWhy:lacks;
    add("do:trial","Try it with others",!hold.empty()?hold:"Everyone here is asked to try it with you. It is not published",hold.empty()?"":"Not yet",Hands,hold.empty()?Mint:White,"Try it");
    // Building it with others, live.
    std::string with;for(size_t i=0;i<along.with.size()&&i<4;++i)with+=(i?i+1==along.with.size()?" and ":", ":"")+along.with[i];if(along.with.size()>4)with+=" and "+std::to_string(along.with.size()-4)+" more";
    if(along.on)add("do:alone","Build alone again",(with.empty()?"Nobody builds along yet: they find it under Save and share":with+(along.with.size()==1?" builds":" build")+" this job with you")+(along.mine?"":". You keep it as it is now"),"With others",People,Mint,"Stop");
    else add("do:together","Build it together",!why.empty()?why:"Others here can open this job and build it with you, all at the same time",why.empty()?"":"Not yet",People,why.empty()?Mint:White,"Open it");
    if(!along.on)for(auto& r:along.open)add("do:along "+r.id,"Build with "+r.by,"\""+r.name+"\", "+(r.building==1?"built by one player now":"built by "+std::to_string(r.building)+" players now"),"Now",People,Leaf,"Join");
    // In this world for good, as his home.
    if(stay.why!="-"){std::string no=stay.why;if(no.empty())if(!places::of(e.draft(),places::HomeMetres,&no)&&no.empty())no="Nothing in it can stay";
        add("do:stay",stay.open?stay.crews?"Put their home back":"Put your home back":"Let it stay here",!no.empty()?no:stay.open?std::string("What you changed is seen by everyone from then on"):stay.id.empty()?"Your home, for everyone to see, also while you are away: buildings, scenery, signs and people"+std::string(named?"":". You name it first"):"In the place of \""+stay.name+"\", your home until now",no.empty()?"":"Not yet",House,no.empty()?Leaf:White,"Let it stay");}
    if(stay.owner&&stay.why!="-"){std::string no;if(!places::of(e.draft(),places::HubMetres,&no)&&no.empty())no="Nothing in it can stay";
        add("do:hub",stay.hub.empty()?"Make it the hub":"Make it the hub now",!no.empty()?no:stay.hub.empty()?std::string("The place where the people of your server meet: F11 offers the way there to everyone"):"In the place of \""+stay.hub+"\", your hub until now",no.empty()?"":"Not yet",Star,no.empty()?Violet:White,"Make it the hub");}
    add("do:save","Save",lacks.empty()?named?"Keeps \""+name+"\" on this PC":"Keeps it on this PC. You name it first":lacks,lacks.empty()?"":"Not yet",Save,Ice,"Save");
    add("do:copy","Copy as text",lacks.empty()?"A text on the clipboard that others can paste into their Strandbox":lacks,lacks.empty()?"":"Not yet",Copy,Ice,"Copy");
    add("do:new","New job","Starts with nothing, where you look. This one stays saved if it has a name","",Wand,Mint,"New job");
    add("do:open paste","Open copied text","A job somebody sent you as text: copy it, then open it here","",Route,Mint,"Open");
    for(auto& f:saved){if(f.rfind("draft-",0)!=0)continue;std::string n=f.substr(6);for(auto& c:n)if(c=='-')c=' ';if(!n.empty()&&n[0]>='a'&&n[0]<='z')n[0]=char(n[0]-32);add("do:open "+f,n,"A job you saved on this PC","",Route,Gold,"Open");}
    return v;}
std::vector<Deed> placed(const jobeditor::Editor& e,const flyedit::Point& from){
    std::vector<Deed> v;const auto& j=e.draft();const auto things=e.things();if(things.size()<3)return v;
    using K=scene::Kind;unsigned nth=0;
    auto called=[&](const std::string& id)->std::string{for(auto& o:things)if(o.id==id){if(!o.name.empty()&&o.name.rfind("CP ",0)!=0)return o.name;const auto* k=find(!o.asset.empty()?o.asset:o.kind==K::Checkpoint?"checkpoint":"area");return k?k->name:id;}return id;};
    for(auto& o:things){
        if(o.kind==K::Patrol)continue;                                         // a route goes with who walks it
        const auto* k=find(!o.asset.empty()?o.asset:o.kind==K::Start?"start":o.kind==K::Finish?"finish":o.kind==K::Checkpoint?"checkpoint":"area");
        overlay::Card c;c.icon=k?k->icon:uint16_t(Blank);c.tint=k?k->tint:White;c.verb="Go to it";
        const std::string kind=k?k->name:o.asset;c.name=!o.name.empty()&&o.name.rfind("CP ",0)!=0?o.name:kind;if(o.kind==K::Checkpoint){++nth;if(c.name==kind)c.name+=" "+std::to_string(nth);}
        if(o.count>1)c.name+=" x"+std::to_string(o.count);
        // What brings it: the places and groups linked with it, or by itself.
        if(o.kind==K::Enemy){std::string by;unsigned n=0;for(auto& l:scenejob::links(j))if(l.second==o.id&&n<2){by+=(n?" and ":"")+called(l.first);++n;}
            c.text=n?"Comes with "+by:"Comes when somebody is near";
            if(const auto w=scenejob::coming(j,o.id)){using C=scenejob::Comes;if(w->how==C::After)c.text="Comes "+clock(w->seconds)+" after the start";else if(w->how==C::Caught)c.text="Comes when BTs catch someone";else if(w->how==C::Down)c.text="Comes when someone goes down";}
            for(auto& x:j.objects)if(x.id==o.id&&x.spawn.options.has("wait"))c.text+=". It waits "+x.spawn.options.get("wait")+" s first";}
        else if(o.kind==K::Area){std::string of;unsigned n=0;for(auto& l:scenejob::links(j))if(l.first==o.id&&n<2){of+=(n?" and ":"")+called(l.second);++n;}c.text=n?"It brings "+of:k?k->text:"";}
        else c.text=c.name==kind||o.kind==K::Checkpoint?k?k->text:"":kind;
        const double d=std::hypot(o.at.x-from.x,o.at.z-from.z);c.tag=d>=1000?std::to_string(int(d/100+.5)/10)+"."+std::to_string(int(d/100+.5)%10)+" km":std::to_string(int(d+.5))+" m";
        v.push_back({"do:see "+o.id,c});}
    return v;}
std::vector<flyedit::Item> deedItems(const std::vector<Deed>& d){std::vector<flyedit::Item> v;for(auto& x:d)v.push_back({x.id,x.card.name,flyedit::Hand::Share,x.card.text});return v;}
std::string because(const jobs::Job& j,const std::string& trigger,unsigned picked){
    const jobs::Trigger* t=nullptr;for(auto& x:j.triggers)if(x.id==trigger)t=&x;
    if(!t)return {};
    std::string what;int wait=0;using A=jobs::ActionKind;using W=jobs::WhenKind;
    for(auto& a:t->actions){std::string one;if(picked&&a.kind==A::Spawn&&picked!=unsigned(&a-t->actions.data())+1)continue;
        if(a.kind==A::Spawn){const auto* k=find(a.spawn);std::string name=k?k->name:a.spawn;for(auto& o:j.objects)if(o.id==a.object&&!o.name.empty())name=o.name;
            one=name+(a.count>1?" x"+std::to_string(a.count):"");wait=std::max(wait,a.options.number("wait",0));}
        else if(a.kind==A::Message)one="A message";else if(a.kind==A::Rain)one="Timefall";else if(a.kind==A::Song)one=a.song?songName(a.song):"The music ends";else if(a.kind==A::Light)one="Another light";else if(a.kind==A::Succeed)one="The job is done";else if(a.kind==A::Fail)one="The job is lost";else if(a.kind==A::Stage)one="Another stage";else if(a.kind==A::Move)one="Something moves";else if(a.kind==A::Show)one="A camera";else if(a.kind==A::Back)one="Back to the last checkpoint";else one="A trap";
        if(a.kind==A::Move&&what.find(one)!=std::string::npos)continue;
        what+=(what.empty()?"":", ")+one;}
    if(what.empty())return {};
    if(picked)what="This time "+what;
    if(wait)what+=", in "+std::to_string(wait)+" s";
    auto why=[&](const jobs::When& w)->std::string{switch(w.kind){
        case W::Near:return "you are near";case W::Enter:return "someone is in the area";case W::Leave:return "someone left the area";
        case W::Checkpoint:for(size_t i=0;i<j.checkpoints.size();++i)if(j.checkpoints[i].id==w.ref)return "checkpoint "+std::to_string(i+1)+" is reached";return "a checkpoint is reached";
        case W::Cleared:return w.beaten==1?"one of the others is beaten":w.beaten?std::to_string(w.beaten)+" of the others are beaten":"the others are beaten";case W::After:return std::to_string(w.seconds)+" s are over";case W::StageStart:return !j.stages.empty()&&w.ref==j.stages[0].id?"the job begins":"a stage began";case W::StageEnd:return "a stage is done";
        case W::Down:return "someone is down";case W::Caught:return "someone is caught";case W::CasesBelow:return "cargo was lost";case W::Talk:return w.answer?"they were given that answer":"they were heard out";case W::Picked:return "somebody took it";case W::Crystals:return w.cases?std::to_string(w.cases)+" crystals are collected":"the crystals are collected";}return {};};
    return what+": "+(t->also.empty()?why(t->when):"all of it has happened");}
std::vector<std::string> ideas(const jobeditor::Editor& e,Words of,bool whole){
    if(of==Words::Says)return {"You made it.","I have something for you.","It is not far from here.","Be careful. They are close.","Nobody has come this way for a long time.","Will you help me?","Thank you. I will not forget this.","That is all I know."};
    if(of==Words::Calls)return {"Over here!","Hey, you!","Wait!","Help!","Do not go in there!","Need a rest?"};
    if(of==Words::Answers)return {"I will do it","Not now","Tell me more","Yes","No","Goodbye"};
    if(of==Words::Message)return {"Enemies ahead","This way","Watch your step","Hold this place","It gets worse from here","Take cover","Almost there","Do not stop here","Look up","Well done","Turn back","Listen"};
    if(of==Words::Signs)return {"This way","Not this way","Wait here","Jump!","Mind the tar","Good luck","Look up","Almost there","No way back","You are here","Nobody lives here|any more","Last one there|carries the cargo","[next event]","[porters of the week]","[players here]","[the goal]"};
    if(of==Words::Own)return {"My camp","My arena","My outpost","My ambush","My course","My base","My fort","My stage"};
    if(of==Words::Thing)return {"First stop","Halfway","The climb","The crossing","The camp","The gate","The drop","The ruins","Last stretch","The top"};
    if(whole){   // names that can be said in any language: not two words put together
        std::vector<std::string> v{"Storm front","The silent ridge","Through the tar","Before dawn","The iron gate","The broken road","Cold wind","High ground","Lost cargo","The long night","Last light","No way back"};
        const auto& at=e.draft().start.at;std::rotate(v.begin(),v.begin()+long((size_t(std::llabs(std::llround(at.x)))+size_t(std::llabs(std::llround(at.z)))+e.things().size())%v.size()),v.end());return v;}
    const auto& j=e.draft();const auto things=e.things();const auto* p=jobs::pointsOf(j);bool cargo=false,enemy=false,boss=false;
    for(auto& o:things){const auto* k=find(o.asset);if(!k)continue;cargo|=k->shelf==std::string("Cargo");boss|=k->shelf==std::string("Bosses");enemy|=o.kind==scene::Kind::Enemy;}
    cargo|=jobs::givenOf(j)>0;bool waves=false;for(auto& o:j.objects)waves|=o.spawn.options.has("wave.count");
    const std::string what=p&&p->sides?"battle":waves?"stand":p&&!j.areas.empty()?"match":boss?"hunt":p?"match":cargo?"delivery":j.modes.front()!=jobs::Mode::Coop?"race":enemy?"raid":"walk";
    const char* const first[]={"Storm","Ridge","Silent","Tar","Dawn","Iron","Broken","Cold","High","Lost","Night","Long"};constexpr size_t n=sizeof first/sizeof *first;
    const size_t from=(size_t(std::llabs(std::llround(j.start.at.x)))+size_t(std::llabs(std::llround(j.start.at.z)))+things.size())%n;
    std::vector<std::string> v;for(size_t i=0;i<n;++i)v.push_back(std::string(first[(from+i)%n])+" "+what);
    return v;}
// ---- Whole scenes ----
namespace {
constexpr const char* Slab="mnmd_road_p012";constexpr const char* Stone="mnmd_base_b011_c002";constexpr const char* Beam="mnmd_beam_b009_c005";constexpr const char* Road="mnmd_road_b006_c002";constexpr const char* Panel="mnmd_wall_p005";constexpr const char* Bar="mnmd_beam_b003_c001";   // ten metres of road; four by four; eighteen metres long; twenty by twenty; a wall six metres wide and high; eight metres long, half a metre high
// Pieces that go together, looked at in the running game (dskit probe strandfly --steps scenes). Ahead is away from the camera.
std::vector<Part> scene(const std::string& id){
    std::vector<Part> v;auto put=[&](const char* piece,double ahead,double aside,int turn,int lift=0){v.push_back({std::string(scenerykinds::Prefix)+piece,ahead,aside,{},turn,lift});};
    auto who=[&](const char* kind,double ahead,double aside,std::vector<std::string> then){v.push_back({kind,ahead,aside,std::move(then)});};
    if(id=="camp"){   // three tents around a yard, what they stole and what they sit on, sandbags towards whoever comes
        put("mnmd_tent_p017",19,0,0);put("mnmd_tent_p028",3,17,270);put("mnmd_tent_p025",4,-16,90);
        put("assh_antn_b101_c002",10,9,0);put("assh_gnrt_b102_c001",11,-9,30);put("assh_boxx_b112_c003",7,5,10);put("assh_boxx_b108_c001",6,6.4,60);put("assh_wdpl_b102_c001",9,-4,80);put("assh_cmsp_b101_c007",1,0,0);
        put("assh_sdbg_b002_c016",-9,-7,0);put("assh_sdbg_b002_c016",-10,-2.4,8);put("assh_sdbg_b002_c016",-9,7,350);put("mnmd_brcd_b001_c005",-8,12,20);
        who("mule",2,1,{"set count 4","set size 7"});who("mule",13,6,{"set count 2","set size 4","set behaviour hold"});}
    else if(id=="street"){   // two rows of ruins with a road of wrecks between them
        put("ruin_buld_p005",22,-28,90);put("ruin_buld_p009",24,32,270);put("a02_ruin_buld_p011",56,-24,90);put("ruin_wall_p002",62,24,270);
        put("assh_vhcl_p022",10,-5,20);put("assh_vhcl_p018",22,4,160);put("assh_vhcl_p019",38,-3,75);put("assh_vhcl_p023",52,5,10);
        put("mnmd_rbbl_b104_c001",44,-10,0);put("mnmd_rbbl_b104_c001",12,12,130);put("mnmd_rbbl_b104_c001",66,2,60);}
    else if(id=="yard"){   // lanes between containers, two of them stacked: cover from every side
        const char* const c[]={"assh_cntn_b101_c001","assh_cntn_b101_c003","assh_cntn_b101_c004","assh_cntn_b101_c002","assh_cntn_b101_c006","assh_cntn_b101_c005"};
        put(c[0],6,-12,0);put(c[1],6,0,90);put(c[2],6,12,0);put(c[3],16,-6,90);put(c[4],16,7,90);put(c[5],26,-13,15);put(c[0],26,0,90);put(c[1],26,12,0);
        put(c[2],6,0,90,25);put(c[3],26,0,90,25);put("assh_boxx_b112_c003",11,-1,20);put("assh_boxx_b108_c001",20,3,50);put("assh_pllt_b102_c001",12,9,10);}
    else if(id=="roadblock"){   // cars across the way, barriers, and those who put them there
        put("assh_vhcl_p019",4,-4,80);put("assh_vhcl_p021",5,4,100);put("mnmd_brcd_b001_c005",0,-8,0);put("mnmd_brcd_b001_c005",0,-5.5,5);put("mnmd_brcd_b001_c005",0,6,355);put("mnmd_brcd_b001_c005",0,8.5,0);
        put("assh_sdbg_b002_c016",9,-7,0);put("assh_sdbg_b002_c016",9,7,0);put("assh_lght_b109_c001",7,0,0);who("mule",12,0,{"set count 4","set size 6","set behaviour hold"});}
    else if(id=="trench"){   // a line of trench wall, sandbags on it, and the dead soldiers in it
        for(int i=-2;i<=2;++i)put("mnmd_trch_p013",0,i*5.2,0);
        for(int i=-2;i<=2;++i)put(i%2?"assh_sdbg_b002_c016":"mnmd_sdbg_b001_c009",-3,i*5.,0);
        who("soldier",5,0,{"set count 4","set size 9","set opt.formation line"});who("gun_ww1",2,14,{});}
    else if(id=="square"){   // what the bombs left of a square
        put("war2_buld_p002",38,-22,90);put("war2_wall_p009",34,24,270);put("war2_wall_p012",62,2,180);put("mnmd_rbbl_b104_c001",20,-8,0);put("mnmd_rbbl_b104_c001",30,6,90);put("mnmd_rbbl_b104_c001",44,-4,200);
        put("assh_vhcl_p023",14,8,40);who("soldier_ww2",34,0,{"set count 4","set size 10"});}
    // ---- What moves (movekinds.h). As it is here, it moves all the time; only the gate waits for somebody.
    auto moves=[&](const char* piece,double ahead,double aside,int turn,int lift,const char* how,std::vector<std::string> then,bool level=false){then.insert(then.begin(),std::string("set moves ")+how);v.push_back({std::string(scenerykinds::Prefix)+piece,ahead,aside,std::move(then),turn,lift,level});};
    if(id=="platform")moves(Slab,0,0,0,25,"slide",{"set moveon 140","set movefor 6","set moverest 3"});
    // Along a route: the first piece gets it by its points, whatever goes along with that one takes it over.
    else if(id=="ferry"){v.push_back({std::string(scenerykinds::Prefix)+Slab,0,0,{},0,8,true});who("patrol",34,9,{});who("patrol",70,-7,{});who("patrol",104,0,{"sel @0","set moverest 4"});v.push_back({"scenery:assh_lght_b109_c001",-4,4,{"seladd @0","set moves route"},200,12,true});}
    else if(id=="train"){v.push_back({"scenery:mnmd_trin_b001_c001",0,0,{},0,3});for(auto [a,b]:{std::pair{44,0},{74,30},{44,60},{-48,60},{-78,30},{-48,0}})who("patrol",a,b,{});
        for(int i=1;i<4;++i)v.push_back({"scenery:mnmd_trin_b001_c001",i*-12.6,0,{"seladd @0","set moves route"},0,3});v.back().then.insert(v.back().then.end(),{"set movetrain 1","set movepace 60","set route loop"});}
    else if(id=="ship"){v.push_back({"scenery:mnmd_ship_p001",0,0,{},0,400,true});for(auto [a,b]:{std::pair{280,50},{520,-40},{780,30}})v.push_back({"patrol",double(a),double(b),{},-1,0,true});v.back().then={"sel @0","set movepace 80","set movelevel 1","set moverest 10"};}
    else if(id=="lift")moves(Slab,0,0,0,2,"slide",{"set moveon 0","set moveup 120","set movefor 6","set moverest 4"});
    else if(id=="stones")for(int i=0;i<6;++i)moves(Stone,i*5.2,0,0,12,"slide",{"set moveon 0","set moveup -30","set movefor 2","set moverest 3","set moveafter "+std::to_string(i)},true);
    else if(id=="gate"){moves(Panel,0,0,180,0,"slide",{"set moveon 0","set moveup -64","set movefor 3","set moverest 8"},true);for(int s:{-1,1})v.push_back({std::string(scenerykinds::Prefix)+Panel,0,s*6.1,{},180,0,true});v.push_back({"area",-7,0,{"set size 9","link @0"}});}
    else if(id=="bridge"){moves(Slab,0,0,0,2,"bridge",{"set moveturn 60","set movefor 4","set moverest 5"},true);moves(Slab,10,0,180,2,"bridge",{"set moveturn 60","set movefor 4","set moverest 5"},true);}
    else if(id=="sweeper")for(int s:{-1,1})moves(Bar,s*4.1,0,s<0?0:180,1,"round",{"set moveon 41","set movefor 7"},true);   // two halves, half a metre high: one jumps over it
    else if(id=="pistons")for(int i=0;i<3;++i)moves("assh_cntn_b101_c001",i*6.6,i%2?9:-9,i%2?270:90,2,"slide",{"set moveon 90","set movefor 2","set moverest 2","set moveafter "+std::to_string(i*2)});
    else if(id=="carousel")for(int i=0;i<4;++i){const double a=i*1.5707963267948966;moves(Stone,12*std::cos(a),12*std::sin(a),(i*90+180)%360,12,"round",{"set moveon 120","set movefor 24"},true);}
    else if(id=="mill")for(int i=0;i<2;++i)moves(Beam,i*.1,0,0,90,"mill",{"set movefor 12","set moveafter "+std::to_string(i*3)});
    return v;}
// The scenery of a scene around a place of a job, without those who live there.
void around(std::vector<Part>& v,const std::string& id,double ahead,double aside){for(auto p:scene(id))if(scenerykinds::is(p.what)){p.ahead+=ahead;p.aside+=aside;v.push_back(std::move(p));}}
// Sandbags in a ring, their fronts out.
void ring(std::vector<Part>& v,double ahead,double aside,double r,int n){for(int i=0;i<n;++i){const int turn=360*i/n;const double a=turn*3.14159265358979/180;v.push_back({"scenery:assh_sdbg_b002_c016",ahead+r*std::cos(a),aside+r*std::sin(a),{},turn});}}
// What stands around the ready-made jobs, and what is written there.
void dress(std::vector<Part>& v,const std::string& id){
    auto says=[&](const char* text,double ahead,double aside,int lift,int letters,std::vector<std::string> then={},int turn=-1,bool level=false){then.push_back("set letters "+std::to_string(letters));then.push_back(std::string("write ")+text);then.push_back("sel none");v.push_back({signkinds::Asset,ahead,aside,std::move(then),turn,lift,level});};
    if(id=="start:rope"){says("One rope|Nobody is left behind",11,8,30,4,{"set tint gold"});says("Together!",83,0,340,6,{"set tint gold"},-1,true);}
    if(id=="start:course"){says("Up with the lift|and do not look down",11,8,30,4);says("Jump!",83,0,100,6,{"set tint gold"},-1,true);}
    else if(id=="start:tar")says("Do not touch|the ground",12,-8,30,6,{"set tint violet"});
    else if(id=="start:rush")says("Crystal rush",0,0,150,28,{"set tint gold"});
    else if(id=="start:hunt"){says("KEEP OUT",99.6,0,75,9,{"set look board","set tint red","set stands 1"},180);v.back().apart=true;}
    else if(id=="start:cannon")says("Climb in|and take aim",9,6,25,4);
    else if(id=="start:ship")says("Look up! Climb in|and land on deck",12,6,25,4);
    else if(id=="start:sumo")says("Get up here",44,0,50,9,{"set tint violet"});
    else if(id=="start:strands")says("Leap, press again|and hold on",14,7,30,5,{"set tint gold"});
    else if(id=="start:escort")says("Walk beside it",13,-7,25,4);
    else if(id=="start:load")says("Keep your balance",13,-7,25,4,{"set tint gold"});
    else if(id=="start:care")says("Mind your step",13,-7,25,4,{"set tint gold"});
    else if(id=="start:night")says("Stay in the light",-14,4,25,4,{"set tint gold"});
    else if(id=="start:home")says("Home",124,-6,22,5,{"set look arrow","set tint gold"},0);
    auto put=[&](const char* piece,double ahead,double aside,int turn){v.push_back({std::string(scenerykinds::Prefix)+piece,ahead,aside,{},turn});};
    if(id=="start:delivery"){put("assh_vhcl_p018",36,9,70);put("assh_vhcl_p022",48,-7,160);put("mnmd_tent_p025",68,-26,60);put("mnmd_tent_p028",82,26,250);put("mnmd_antn_b002_c001",76,12,0);}
    else if(id=="start:load"){   // a tent wherever some of them live, wrecks and rubble to go round between them
        for(auto [a,b,t]:{std::tuple{118,-31,60},{186,37,200},{262,-29,20}}){put("mnmd_tent_p025",a,b,t);put("assh_boxx_b112_c003",a-6,b*.75,t+40);}
        put("assh_vhcl_p018",64,7,70);put("mnmd_rbbl_b104_c001",146,-4,0);put("assh_vhcl_p021",214,6,110);put("ruin_wall_p002",240,30,200);put("assh_vhcl_p022",292,-9,150);}
    else if(id=="start:care"){put("mnmd_rbbl_b104_c001",38,-9,0);put("mnmd_rbbl_b104_c001",56,9,80);put("ruin_wall_p002",78,10,180);put("assh_vhcl_p018",92,-10,70);put("mnmd_rbbl_b104_c001",116,-8,160);put("assh_vhcl_p021",134,9,110);put("mnmd_tent_p025",106,48,200);}
    else if(id=="start:race"){put("assh_vhcl_p018",92,-3,45);put("assh_vhcl_p021",152,6,120);put("assh_vhcl_p023",208,12,20);}
    else if(id=="start:capture"){int turn=0;for(auto [a,b]:{std::pair{-10,-12},{10,12}}){put("assh_cntn_b101_c001",a,b,turn);put("assh_cntn_b101_c004",a,-b,turn);turn=90;}for(int a:{-22,22})for(int b:{-6,6})put("assh_sdbg_b002_c016",a,b,0);}
    else if(id=="start:teams"){put("assh_cntn_b101_c001",-7,-9,90);put("assh_cntn_b101_c004",-7,9,90);put("assh_cntn_b101_c002",9,-10,0);put("assh_cntn_b101_c006",9,10,0);for(int s:{-85,85})for(int i=-1;i<=1;++i)put("assh_sdbg_b002_c016",20,s+i*7,i*12+(i<0?360:0));}
    else if(id=="start:sides"){   // the same for all three, a third of a turn apart: sandbags before each base, a wreck and a wall on the way, and the middle in a yard
        for(int k=0;k<3;++k){const double a=k*2.0943951023931957;const auto put3=[&](const char* what,double ahead,double aside,int turn){put(what,ahead*std::cos(a)-aside*std::sin(a),ahead*std::sin(a)+aside*std::cos(a),(turn+k*120)%360);};
            for(int i:{-1,0,1})put3("assh_sdbg_b002_c016",-74,i*10,90);put3("assh_vhcl_p018",-48,-14,60);put3("ruin_wall_p002",-44,16,90);put3("assh_cntn_b101_c001",-16,-9,90);put3("mnmd_rbbl_b104_c001",44,22,40);put3("mnmd_lght_p004",-90,14,90);}}
    else if(id=="start:shootout"){   // the same for both sides: sandbags before each base, containers for lanes, walls to go round
        for(int s:{-1,1}){const int back=s<0?0:180;for(int i:{-1,0,1})put("assh_sdbg_b002_c016",s*36,i*9,90);put("assh_cntn_b101_c001",s*20,s*-13,0);put("assh_cntn_b101_c004",s*20,s*-19,90);put("assh_cntn_b101_c002",s*9,s*8,90);put("ruin_wall_p002",s*24,s*20,back+90);put("mnmd_rbbl_b104_c001",s*13,s*30,0);put("assh_vhcl_p018",s*5,s*-26,back+35);}
        put("assh_cntn_b101_c006",0,-4,0);put("assh_sdbg_b002_c016",0,16,0);}
    else if(id=="start:rush"){around(v,"yard",-16,0);for(int s:{-1,1}){put("ruin_wall_p002",s*36,s*34,s<0?0:180);put("mnmd_rbbl_b104_c001",s*-20,s*38,s*40+40);put("assh_vhcl_p018",s*44,s*-28,s*35+90);put("assh_cntn_b101_c001",s*34,s*-3,90);}
        for(int i=0;i<3;++i){const double a=i*2.0943951+.6;for(int k=0;k<3;++k)v.push_back({std::string(scenerykinds::Prefix)+"assh_cntn_b101_c001",17*std::cos(a),17*std::sin(a),{},90,k*26});}}   // three towers of them
    else if(id=="start:hunt")around(v,"street",0,0);
    else if(id=="start:hide"){around(v,"street",14,0);around(v,"yard",96,-20);for(auto [a,b]:{std::pair{66,34},{118,30},{140,-40},{40,-52}}){put("ruin_wall_p002",a,b,(a*7)%360);put("mnmd_rbbl_b104_c001",a+9,b-12,(a*5)%360);put("assh_vhcl_p018",a-8,b+9,(a*3)%360);}}
    else if(id=="start:catch"){around(v,"yard",14,0);for(int s:{-1,1}){put("assh_cntn_b101_c001",-18,s*24,90);put("assh_cntn_b101_c004",-26,s*24,90);put("ruin_wall_p002",52,s*30,s<0?0:180);put("mnmd_rbbl_b104_c001",30,s*46,s*40+40);}}
    else if(id=="start:raid"){   // the same for both sides: sandbags before the base, two ways round through ruins, containers in the middle so that nobody sees from one base into the other
        for(int s:{-1,1}){const int back=s<0?0:180;for(int i:{-1,0,1})put("assh_sdbg_b002_c016",s*58,i*10,90);put("assh_cntn_b101_c001",s*10,s*-11,90);put("assh_cntn_b101_c003",s*10,s*1,90);put("assh_cntn_b101_c004",s*24,s*12,0);put("assh_cntn_b101_c002",s*36,s*-8,90);
            put("ruin_wall_p002",s*34,s*30,back+90);put("ruin_wall_p002",s*14,s*-38,back+90);put("mnmd_rbbl_b104_c001",s*22,s*-26,s*40+40);put("mnmd_rbbl_b104_c001",s*46,s*22,0);put("assh_vhcl_p018",s*42,s*-22,back+35);put("assh_vhcl_p021",s*20,s*42,back+110);}
        put("assh_cntn_b101_c006",0,-22,0);put("assh_cntn_b101_c005",0,22,0);put("assh_sdbg_b002_c016",0,-34,0);put("assh_sdbg_b002_c016",0,34,0);}
    else if(id=="start:waves")ring(v,0,0,20,8);
    else if(id=="start:hub"){   // round a square: stalls of containers on three sides, open towards whoever arrives
        for(int s:{-1,1}){put("assh_cntn_b101_c001",8,s*17,0);put("assh_cntn_b101_c004",15,s*17,0);put("assh_cntn_b101_c002",28,s*13,90);put("mnmd_lght_p004",0,s*13,s<0?0:180);put("mnmd_lght_p004",21,s*17,s<0?0:180);put("mnmd_tent_p025",-10,s*20,s<0?60:250);}
        put("assh_cntn_b101_c006",31,0,90);put("assh_lght_b101_c001",27,-5,200);put("assh_lght_b101_c001",27,5,160);put("assh_vhcl_p018",-20,26,70);put("mnmd_antn_b002_c001",36,9,0);}
    else if(id=="start:siege"){ring(v,0,0,24,10);for(int s:{-1,1}){put("mnmd_tent_p025",72,s*22,s<0?60:250);put("assh_vhcl_p018",56,s*-12,s*35+90);put("mnmd_rbbl_b104_c001",-22+s*8,-58,s*40+40);}}
    else if(id=="start:whale"){for(auto [a,b]:{std::pair{-58,-16},{-58,16},{-30,0},{-22,-46},{-22,46},{30,-48},{30,48}})put("mnmd_lght_p004",a,b,b<0?0:180);for(auto [a,b]:{std::pair{-20,-30},{-8,34},{34,-26},{40,24}})put("ruin_wall_p002",a,b,(a*7+360)%360);put("assh_vhcl_p021",14,6,110);put("mnmd_rbbl_b104_c001",-36,20,40);}
    else if(id=="start:guard"){for(auto [a,b]:{std::pair{-34,-24},{-30,20},{22,-34},{26,30}})put("mnmd_rbbl_b104_c001",a,b,b<0?40:200);for(int s:{-1,1}){put("assh_sdbg_b002_c016",-26,s*12,90);put("ruin_wall_p002",-48,s*36,s<0?90:270);}}
    else if(id=="start:heist")around(v,"camp",112,0);
    else if(id=="start:favour"){put("assh_vhcl_p007",-4.5,10,250);put("assh_lght_b101_c001",-13,8,160);around(v,"camp",112,0);put("mnmd_tent_p025",222,-11,200);put("mnmd_lght_p004",207,-26,0);put("assh_cntn_b101_c004",223,-28,90);}
    else if(id=="start:guide"){put("mnmd_lght_p004",-14,-8,0);put("ruin_wall_p002",24,44,20);put("assh_vhcl_p018",66,-24,140);put("mnmd_rbbl_b104_c001",112,34,0);put("ruin_wall_p002",136,-52,200);put("assh_vhcl_p021",176,14,80);}
    else if(id=="start:home"){   // lamps where somebody waits for them, a wreck and a wall where they sit, the camp between
        put("mnmd_lght_p004",-13,14,0);put("mnmd_lght_p004",-1,15,180);put("assh_cntn_b101_c001",-20,12,90);around(v,"camp",84,-26);
        put("assh_vhcl_p021",172,9,110);put("ruin_wall_p002",176,2,250);put("mnmd_rbbl_b104_c001",163,13,40);put("assh_vhcl_p018",128,6,60);}
    else if(id=="start:dead")around(v,"street",55,0);
    else if(id=="start:dusk"){   // a light at every checkpoint, and street lamps through the darkest part
        for(auto [a,b]:{std::pair{150,44},{300,-39},{450,44},{550,-24}})put("assh_lght_b101_c001",a,b,b>0?200:20);
        for(int a:{330,365,400})put("mnmd_lght_p004",a,a==365?9:-9,0);
        put("assh_vhcl_p021",228,-20,70);put("assh_vhcl_p023",382,-14,20);put("mnmd_rbbl_b104_c001",500,24,40);put("mnmd_lght_p011",606,16,0);}
    else if(id=="start:night"){   // from lamp to lamp, a little further apart each time
        put("assh_lght_b101_c001",-16,9,200);put("mnmd_lght_p004",28,-7,0);put("assh_lght_b101_c001",72,10,160);put("mnmd_lght_p004",122,-9,0);put("mnmd_lght_p011",196,14,0);
        put("assh_vhcl_p018",52,-6,65);put("assh_vhcl_p022",98,12,150);put("ruin_wall_p002",140,16,20);put("mnmd_rbbl_b104_c001",110,-22,40);}
    else if(id=="start:escort"){for(auto [a,b,t]:{std::tuple{70,42,200},{130,-42,20},{190,36,170}}){put("mnmd_tent_p025",a,b,t);put("assh_boxx_b112_c003",a+7,b*.8,t+40);}put("assh_vhcl_p018",88,8,70);put("mnmd_rbbl_b104_c001",118,16,0);put("assh_vhcl_p021",166,-10,110);put("assh_sdbg_b002_c016",176,14,30);}
    else if(id=="start:ambush")around(v,"roadblock",62,0);
    else if(id=="start:boss"){for(auto [a,b]:{std::pair{-34,-24},{-30,20},{22,-34},{26,30}})put("mnmd_rbbl_b104_c001",a,b,b<0?40:200);put("ruin_wall_p002",-44,34,270);}}
}
std::vector<Part> surprise(uint32_t number){
    uint32_t x=(number*2654435761u^0x9e3779b9u)|1u;auto rnd=[&](int lo,int hi){x^=x<<13;x^=x>>17;x^=x<<5;return lo+int(x%uint32_t(hi-lo+1));};auto chance=[&](int percent){return rnd(1,100)<=percent;};
    auto pickOf=[&](std::vector<const char*> l){l.erase(std::remove_if(l.begin(),l.end(),[](const char* k){return !find(k);}),l.end());return l.empty()?std::string():std::string(l[size_t(rnd(0,int(l.size())-1))]);};
    std::vector<Part> v;auto put=[&](const std::string& what,double ahead,double aside,std::vector<std::string> then={}){if(!what.empty())v.push_back({what,ahead,aside,std::move(then)});};
    auto stand=[&](const std::string& piece,double ahead,double aside,int turn){v.push_back({std::string(scenerykinds::Prefix)+piece,ahead,aside,{},turn});};
    const char* const wrecks[]={"assh_vhcl_p018","assh_vhcl_p021","assh_vhcl_p022","assh_vhcl_p023","assh_vhcl_p001"};auto wreck=[&](double ahead,double aside){stand(wrecks[rnd(0,4)],ahead,aside,15*rnd(0,23));};
    auto song=[&]{const auto& l=known();return l.empty()?0u:l[size_t(rnd(0,int(l.size())-1))].id;};
    std::vector<std::string> rules{"sel none"};
    // Who is in the way at this place: one kind, how many, how they stand, sometimes only once someone comes near a place before them.
    auto danger=[&](double ahead,double aside,int hard){
        const int kind=rnd(0,9);
        if(kind<=5||hard<2){const auto who=pickOf(hard>1&&chance(50)?std::vector<const char*>{"demens","soldier","soldier_ww2","soldier_vn"}:std::vector<const char*>{"mule","mule","demens","soldier"});
            std::vector<std::string> l{"set count "+std::to_string(rnd(2,3+hard)),"set size "+std::to_string(rnd(5,14))};if(chance(40))l.push_back("set behaviour hold");if(chance(35))l.push_back("set opt.formation "+std::string(chance(50)?"line":"scatter"));put(who,ahead,aside,l);
            // They live there, or they hide there.
            if((who=="mule"||who=="demens")&&chance(55)){stand(chance(50)?"mnmd_tent_p025":"mnmd_tent_p027",ahead+rnd(9,14),aside-rnd(8,13),15*rnd(0,23));if(chance(60))stand("mnmd_tent_p028",ahead+rnd(4,10),aside+rnd(13,18),270);stand("assh_sdbg_b002_c016",ahead-rnd(9,12),aside+rnd(-6,6),0);}
            else if(chance(40)){stand("mnmd_rbbl_b104_c001",ahead-rnd(6,9),aside+rnd(-8,8),15*rnd(0,23));if(chance(50))wreck(ahead+rnd(-4,8),aside+rnd(9,14));}}
        else if(kind<=7){put("btarea",ahead,aside,{"set size "+std::to_string(rnd(40,70))});put(chance(70)?"timefall":"storm",ahead,aside,{"set size "+std::to_string(rnd(80,140))});}
        else{put(pickOf({"gun_demens","gun_ww1","launcher"}),ahead+10,aside);put("mule",ahead,aside,{"set count 2"});}};
    const int about=rnd(0,4);
    if(about==0){   // a delivery: cargo here, a place there, two to four things between
        const int far=rnd(170,320),side=rnd(-90,90),between=rnd(2,4);put("start",0,0);for(int i=0,n=rnd(1,4);i<n;++i)put(pickOf({"resins_small","resins","metals","ceramics","chemicals","special_alloys","chiral_crystals"}),6,-3+3*i);
        if(chance(70))put(pickOf({"truck","trike"}),2,14);
        if(chance(50))put(pickOf({"floating_carrier","speed_skeleton","terrain_skeleton","power_skeleton","bola_gun","stun_bombs"}),2,-9);
        for(int i=1;i<=between;++i){const double t=double(i)/(between+1);danger(far*t,side*t+rnd(-35,35),1+i/2);}
        if(chance(60))put("shelter",far*.5,side*.5+rnd(25,45));if(chance(35))put("jump_ramp",far*.35,side*.35);
        if(chance(35))around(v,"street",far*.4,side*.4);else for(int i=0,n=rnd(1,3);i<n;++i)wreck(far*(.2+.25*i),side*(.2+.25*i)+rnd(-12,12));
        put("finish",far,side,{"set size 15"});if(chance(40))rules.push_back("set minutes "+std::to_string(5*rnd(2,4)));}
    else if(about==1){   // a race: a winding way, something to ride, something on it
        const int n=rnd(4,7);put("start",0,0);for(int i=0;i<4;++i)put(pickOf({"trike","trike","truck"}),4,-9+6*i);double at=0;
        for(int i=0;i<n;++i){at+=rnd(50,85);put("checkpoint",at,rnd(-60,60),{"set size "+std::to_string(rnd(8,15))});if(i&&i+1<n&&chance(35))danger(at+20,rnd(-40,40),1);}
        if(chance(60))put("jump_ramp",at*.4,rnd(-20,20));for(int i=0,m=rnd(2,5);i<m;++i)wreck(at*(i+1)/(m+1),rnd(-25,25));if(chance(50))put(pickOf({"timefall","storm"}),at*.6,0,{"set size "+std::to_string(rnd(60,150))});rules.push_back(chance(40)?"set mode hostile":"set mode race");}
    else if(about==2){   // a match: one to three zones with cover
        const int zones=rnd(1,3);const bool teams=chance(60);put("start",-70,0);for(int i=0;i<zones;++i)put("capture",zones==1?0:rnd(-20,50),zones==1?0:-70+70*i+(zones==2?35:0),{"set size "+std::to_string(rnd(14,28))});
        for(int i=0,n=rnd(2,4);i<n;++i)put(pickOf({"shelter","watchtower","generator"}),rnd(-30,40),rnd(-80,80),{"set yaw "+std::to_string(15*rnd(0,23))});if(chance(60))around(v,"yard",-16,0);else ring(v,0,0,15,6);if(chance(50))put("truck",-60,16);if(chance(45))put(pickOf({"storm","timefall"}),0,0,{"set size 150"});if(chance(40))danger(45,rnd(-60,60),1);
        rules.push_back(chance(50)?"set mode hostile":"set mode race");if(teams)rules.push_back("set teams 2");rules.push_back("set points "+std::to_string(50*rnd(2,5)));rules.push_back("set minutes 10");}
    else if(about==3){   // something large to beat, with a place to hide
        put("start",-80,0);put(pickOf({"titan","whale","quad","octopus"}),0,0,{"set opt.life 40"});put("hematic_grenades",-73,0,{"set count 4","set refill 30"});put(pickOf({"rocket_launcher","quad_launcher","grenade_launcher","rifle"}),-73,-7,{"set count 2","set refill 60"});put("blood_bag",-79,8,{"set count 3","set refill 60"});put("shelter",-65,-18);const bool power=chance(60);if(power)put("generator",-65,16);if(!power||chance(50))put("watchtower",-50,rnd(-40,40));for(int i=0,n=rnd(3,6);i<n;++i)stand(chance(70)?"mnmd_rbbl_b104_c001":"ruin_wall_p002",rnd(-50,40),(i&1?1:-1)*rnd(22,48),15*rnd(0,23));if(chance(40))danger(-10,rnd(-60,60),1);rules.push_back("set points 100");rules.push_back("set minutes 15");}
    else{   // they keep coming
        put("start",0,0);put("watchtower",8,-14);put("shelter",4,14);if(chance(70))ring(v,0,0,20,rnd(5,8));put(pickOf({"rifle_rubber","bola_gun","shotgun_riot"}),4,3,{"set refill 60"});put("stun_bombs",-4,3,{"set count 3","set refill 45"});
        for(int i=0,n=rnd(2,3);i<n;++i){const double turn=6.2831853*i/n+rnd(-30,30)*.01,r=rnd(75,110);const std::string who=pickOf({"mule","demens","soldier","soldier_ww2"});const auto* k=spawnkinds::find(who);const bool comes=k&&spawnkinds::allows(*k,spawnkinds::Behaviour::Toward);
            put(who,r*std::cos(turn),r*std::sin(turn),{"set count "+std::to_string(rnd(2,4)),"set opt.wave.count "+std::to_string(rnd(2,5)),"set opt.wave.every "+std::to_string(15*rnd(2,5)),comes?"set behaviour toward":"set behaviour roam"});
            if(!comes)for(double f:{.5,.1})put("patrol",r*f*std::cos(turn),r*f*std::sin(turn),f<.2?std::vector<std::string>{"set route once"}:std::vector<std::string>{});}
        if(chance(50)){rules.push_back("set survive "+std::to_string(rnd(3,6)));}else{rules.push_back("set points "+std::to_string(50*rnd(2,4)));rules.push_back("set minutes 10");}}
    if(chance(40)){   // not by day: and where it is dark somebody has put up lamps, all the way
        const char* const lights[]={"dawn","evening","night","night","dark","gloom"};const std::string light=lights[rnd(0,5)];rules.push_back("set light "+light);
        if(light=="night"||light=="dark"){double from=0,far=0,side=0;for(auto& q:v){from=std::min(from,q.ahead);if(q.ahead>far){far=q.ahead;side=q.aside;}}
            for(double at=from-7;at<=far;at+=rnd(32,46))stand(at<from||chance(40)?"assh_lght_b101_c001":"mnmd_lght_p004",at,(far>0&&at>0?side*at/far:0)+(chance(50)?9:-9),15*rnd(0,23));}}
    if(const unsigned s=song();s&&chance(75))rules.push_back("set song "+std::to_string(s));
    v.push_back({"",0,0,rules});return v;}
std::vector<std::string> bar(){return {"checkpoint","finish","resins_small","capture","message","shelter","truck","mule","titan"};}
namespace { uint32_t dealt=1; }
void deal(uint32_t number){dealt=number;}
jobs::Point spot(const Part& p,const jobs::Point& at,double heading){
    const double h=heading*3.14159265358979/180;return {at.x+p.ahead*std::sin(h)+p.aside*std::cos(h),at.y,at.z+p.ahead*std::cos(h)-p.aside*std::sin(h)};}
// An enemy its builder can turn: the guns, and whoever stands at a post (one who wanders or comes looks where he goes).
bool turnable(const scene::Object& o){
    if(o.kind!=scene::Kind::Enemy)return false;const auto m=o.options.find("move.mode");
    return trapopts::listed(trapopts::Fixed,o.asset)||(trapopts::turns(o.asset)&&o.behaviour=="hold"&&(m==o.options.end()||m->second.empty()));}
int facing(const Part& p,double heading){const int d=int(std::lround(heading))+std::max(0,p.turn);return (d%360+360)%360;}
double overLand(double x,double z,double height,double radius,const Land& ground){
    double up=0;
    for(int i=0;i<=8;++i){const double a=i*3.14159265358979/4,r=i<8?radius*.9:0;if(const auto g=ground(x+r*std::sin(a),z+r*std::cos(a)))up=std::max(up,*g+.5-height);}
    return std::min(up,12.);}
Lie lie(const std::vector<Part>& parts,const jobs::Point& at,double heading,const Land& land,const Built& built,double most){
    constexpr double Head=2.5,Perch=6,Porch=20;                             // so much air over it is no roof; so high up on something nobody gets to it; as far as he takes the roof over himself for granted
    constexpr double Before=60;                                             // what stands farther away than that on the way to the first goal is part of the way
    Lie l;l.heading=heading;double ride=0,near=-1e18,high=-1e18;bool low=false;
    const auto over=built.reach?built.reach(at.x,at.z):std::nullopt;const bool porch=over&&over->top>at.y+Head;
    [[maybe_unused]] const auto shut=[&](const Part& p,const jobs::Point& on,double tall){
        if(!built.reach||p.what.empty()||(porch&&std::hypot(on.x-at.x,on.z-at.z)<=Porch))return false;
        const auto c=built.reach(on.x,on.z);if(!c)return false;
        if(p.level)return c->top>at.y+tall+Head;
        if(c->top<=c->land+Head)return false;                                // open ground
        const double floor=land(on.x,on.z).value_or(c->land);
        return c->top>floor+tall+Head||(floor>c->land+Perch&&floor>at.y+Perch);};
    jobs::Point eye=at;const Part* goal=nullptr;
    for(auto& p:parts){
        const auto on=spot(p,at,heading);const auto* k=scenerykinds::find(p.what);
        if(p.what=="start")eye=on;else if(!goal&&(p.what==scene::Gate||p.what=="checkpoint"||p.what=="finish"))goal=&p;
#ifndef MUTANT_FLYEDIT_ROOM_BUILT
        l.shut+=shut(p,on,p.lift*.1+(k?k->h*.1:0));
#endif
        if(l.up-Lie::Bears+2*l.shut>most)return l;
        if(!p.level&&!p.apart)continue;
        if(p.apart){if(const auto g=land(on.x,on.z)){l.apart=l.apart?std::min(*l.apart,*g):*g;high=std::max(high,*g);}continue;}
        if(!k){if(const auto g=land(on.x,on.z))l.in=std::max(l.in,*g-at.y-(p.what=="patrol"?ride:p.lift*.1));continue;}   // a route is as high as what goes along it
        ride=p.lift*.1;const double a=facing(p,heading)*3.14159265358979/180,c=std::cos(a),s=std::sin(a),top=at.y+p.lift*.1+k->h*.1;
        for(int i=0;i<5;++i){const double x=i<4?(i&1?.45:-.45)*k->w*.1:0,z=i<4?(i&2?.45:-.45)*k->d*.1:0;const auto g=land(on.x+x*c+z*s,on.z-x*s+z*c);
            if(g&&p.lift>=100)l.in=std::max(l.in,*g-at.y-ride);
            else if(g){l.up=std::max(l.up,*g+.25-top);if(p.lift<=10){low=true;near=std::max(near,*g);}}}
        if(l.up-Lie::Bears>most)return l;}
#ifndef MUTANT_FLYEDIT_ROOM_SIGHT
    if(built.free&&(goal||porch)){
        const double h=heading*3.14159265358979/180;jobs::Point to{eye.x+Before*std::sin(h),eye.y,eye.z+Before*std::cos(h)};
        if(goal){to=spot(*goal,at,heading);if(!goal->level)to.y=land(to.x,to.z).value_or(at.y);to.y+=std::max(2.,goal->lift*.1);}
        eye.y+=1.7;const double far=std::max(1.,std::hypot(to.x-eye.x,to.z-eye.z)/Before);to={eye.x+(to.x-eye.x)/far,eye.y+(to.y-eye.y)/far,eye.z+(to.z-eye.z)/far};
        l.unseen=goal&&!built.free(eye,to);
        constexpr int Looks=6;const auto on=[&](int i){return jobs::Point{eye.x+(to.x-eye.x)*i/Looks,eye.y,eye.z+(to.z-eye.z)*i/Looks};};
        if(porch&&!built.free(eye,on(Looks/2)))l.under=1;                      // a wall: no way out there
        else if(porch)for(int i=1;i<=Looks;++i){const auto w=on(i);if(const auto c=built.reach(w.x,w.z);c&&c->top>c->land+Head&&c->top>land(w.x,w.z).value_or(c->land)+Head)l.under+=1./Looks;}}
#endif
    if(low)l.step=std::max(0.,at.y-near);
    if(l.apart)l.rise=high-*l.apart;
    return l;}
void Room::begin(std::vector<Part> parts,const jobs::Point& at,double heading,bool turns){
    parts_=std::move(parts);at_=at;heading_=heading;try_=0;turns_=false;
#ifndef MUTANT_FLYEDIT_ROOM_NONE
    turns_=turns;
#endif
}
bool Room::step(const Land& land,const std::function<bool()>& more,const Built& built){
    constexpr int Tries=24,Turn=15;
    while(try_>=0){
        const int by=(try_+1)/2*Turn*(try_&1?1:-1);const auto l=lie(parts_,at_,heading_+by,land,built,try_?least_:1e18);const double steep=l.steep();
        if(!try_||steep<=0||steep<least_-.01){best_=l;least_=steep;}
        if(steep<=0||!turns_||++try_==Tries)try_=-1;
        else if(!more())return false;}
    return true;}
Lie room(const std::vector<Part>& parts,const jobs::Point& at,double heading,const Land& land,const Built& built){Room r;r.begin(parts,at,heading);r.step(land,[]{return true;},built);return r.found();}
std::vector<std::string> lines(const Part& p,const jobs::Point& on,double heading){
    char b[200];std::snprintf(b,sizeof b,"put %s %.2f %.2f %.2f",p.what.c_str(),on.x,on.y,on.z);std::vector<std::string> v{b};
    if(p.what==shotkinds::Asset){std::snprintf(b,sizeof b,"put camera %.2f %.2f %.2f %d",on.x,on.y+p.lift*.1,on.z,facing(p,heading));return {b};}   // its height is its own
    if(p.what==scene::Gate)v[0]+=" "+std::to_string(facing(p,heading));
    else if(p.turn>=0){if(scenerykinds::is(p.what)||p.what.rfind("look:",0)==0)v[0]+=" "+std::to_string(facing(p,heading));else v.push_back("face "+std::to_string(facing(p,heading)));}
    if(p.lift)v.push_back("set lift "+std::to_string(p.lift));
    return v;}
namespace {
std::vector<Part> bare(const std::string& id){
    if(id=="start:delivery")return {{"start",0,0,{}},{"floating_carrier",2,-7,{}},{"resins_small",6,-3,{}},{"resins",6,0,{}},{"metals",6,3,{}},{"truck",2,12,{}},{"mule",60,-12,{"set count 2"}},{"mule",70,14,{}},{"finish",120,0,{"set size 15"}},{"",0,0,{"sel none"}}};
    if(id=="start:race")return {{"start",0,0,{}},{"trike",5,-4,{}},{"trike",5,4,{}},{"checkpoint",60,20,{}},{"checkpoint",120,-20,{}},{"checkpoint",180,25,{}},{"checkpoint",240,0,{"set size 15"}},{"",0,0,{"sel none","set mode race"}}};
    if(id=="start:load")return {{"start",0,0,{"set size 12"}},{"bola_gun",7,-6,{}},{"stun_bombs",7,6,{"set count 2","set refill 60"}},{"mule",112,-20,{"set count 3","set size 10"}},{"mule",180,26,{"set count 3","set size 10"}},{"mule",255,-18,{"set count 4","set size 12"}},   // the straight way passes between them
        {"pick:speed",85,34,{"set returns 40"}},{"pick:speed",160,-48,{"set returns 40"}},{"pick:shield",222,46,{"set returns 60"}},{"finish",330,0,{"set size 15"}},{"",0,0,{"sel none","set mode race","set give 4"}}};
    if(id=="start:care")return {{"start",0,0,{}},{"resins_small",7,-3,{}},{"ceramics",7,0,{}},{"chiral_crystals",7,3,{}},   // gusts across the way, from the one side and from the other, with rubble to stand behind
        {"slipstream",46,0,{"set size 12","set strength 9"},90},{"slipstream",84,0,{"set size 14","set strength 11"},270},{"slipstream",124,0,{"set size 12","set strength 13"},90},{"mule",104,40,{"set count 2","set size 8"}},
        {"finish",165,0,{"set size 12"}},{"",0,0,{"sel none","set care 75","set vehicles 0"}}};
    if(id=="start:sky"){   // up, once round to the right, and home
        std::vector<Part> l{{"start",0,0,{}},{"truck",14,0,{"set jets 30","set wings 1"},0}};auto gate=[&](double ahead,double aside,int turn,int up){l.push_back({scene::Gate,ahead,aside,{"set size 16"},turn,up*10});};
        gate(260,0,0,24);gate(497,102,45,45);gate(600,350,90,70);gate(497,597,135,95);gate(125,700,180,95);gate(-247,597,225,70);gate(-350,350,270,45);gate(-247,102,315,30);
        l.push_back({"finish",-40,-30,{"set size 25"}});l.push_back({"",0,0,{"sel none","set mode race"}});return l;}
    if(id=="start:tar"){   // a stair of slabs round and up, a leap apart
        std::vector<Part> l{{"start",0,0,{}}};for(int i=0;i<12;++i){const double a=i*50*3.14159265358979/180,r=55;l.push_back({std::string(scenerykinds::Prefix)+"mnmd_road_b006_c002",70+r*std::sin(a),r*std::cos(a)-r,{},i*50,80+i*120});}
        l.push_back({"",0,0,{"sel none","set mode race","set tar ground","set tarrise 12","set tarfrom 0","set tarwait 30","set outlast 1","set leap 80","set again 1","set glide 1"}});return l;}
    if(id=="start:flood")return {{"start",0,0,{}},{"trike",6,-5,{}},{"trike",6,5,{}},{"trike",12,-5,{}},{"trike",12,5,{}},{"checkpoint",180,30,{"set size 18"}},{"checkpoint",380,-40,{"set size 18"}},{"checkpoint",600,40,{"set size 18"}},{"checkpoint",820,-20,{"set size 18"}},{"finish",1050,0,{"set size 25"}},{"",0,0,{"sel none","set mode race","set tar spreads","set tarspread 400","set tarwait 20"}}};
    if(id=="start:ride"){   // out over the plain, round and back over their heads
        std::vector<Part> l{{"start",0,0,{}},{"whale",70,0,{"set opt.lead ride"}}};auto gate=[&](double ahead,double aside,int turn,int up){l.push_back({scene::Gate,ahead,aside,{"set size 28"},turn,up*10});};
        gate(230,0,0,34);gate(390,90,60,55);gate(400,280,120,70);gate(220,350,200,50);gate(70,230,240,40);l.push_back({"finish",0,60,{"set size 40"}});l.push_back({"",0,0,{"sel none"}});return l;}
    if(id=="start:monster")return {{"start",-90,0,{}},{"titan",0,0,{"set opt.lead boss","set opt.life 20","set goal 1"}},{"quad_launcher",-83,9,{"set count 2","set refill 60"}},{"rocket_launcher",-83,-9,{"set count 2","set refill 60"}},{"hematic_grenades",-82,0,{"set count 4","set refill 30"}},{"blood_bag",-89,10,{"set count 4","set refill 60"}},{"hematic_grenades",-40,30,{"set count 4","set refill 30"}},{"blood_bag",-38,-34,{"set count 3","set refill 60"}},{"shelter",-80,-18,{}},{"watchtower",-60,30,{}},{std::string(scenerykinds::Prefix)+"mnmd_rbbl_b104_c001",-45,-20,{}},{std::string(scenerykinds::Prefix)+"ruin_wall_p002",-38,18,{}},{std::string(scenerykinds::Prefix)+"mnmd_rbbl_b104_c001",-20,45,{}},{"",0,0,{"sel none","set minutes 10"}}};
    if(id=="start:giant")return {{"start",0,0,{"set size 20"}},{"shelter",45,-30,{}},{"shelter",70,40,{}},{"watchtower",95,-10,{}},{std::string(scenerykinds::Prefix)+"mnmd_rbbl_b104_c001",60,5,{}},{std::string(scenerykinds::Prefix)+"ruin_wall_p002",30,35,{}},{std::string(scenerykinds::Prefix)+"natr_rock_lugh_b003_c001",85,20,{}},{std::string(scenerykinds::Prefix)+"natr_rock_lugh_b003_c001",40,-60,{}},
        {"",0,0,{"sel none","set mode race","set body 60","set giant 500","set deaths 0","set outlast 1","set leap 40"}}};
    if(id=="start:cannon"){
        std::vector<Part> l{{"start",0,0,{}}};auto shot=[&](double ahead,double aside,int turn,int strength){l.push_back({"cannon",ahead,aside,{"set strength "+std::to_string(strength)},turn});};
        shot(9,0,0,180);l.push_back({"checkpoint",165,10,{"set size 18"}});shot(172,10,60,220);l.push_back({"checkpoint",275,190,{"set size 16"}});shot(280,196,300,260);l.push_back({"finish",400,-20,{"set size 14"}});l.push_back({"",0,0,{"sel none","set mode race"}});return l;}
    if(id=="start:train")return {{"start",0,0,{}},{"truck",24,14,{"set train 10"},0},{"checkpoint",140,30,{"set size 15"}},{"checkpoint",230,-60,{"set size 15"}},{"checkpoint",350,40,{"set size 15"}},{"finish",480,0,{"set size 25"}},{"",0,0,{"sel none"}}};
    if(id=="start:rush"){   // rings of them round a yard of containers; the dear ones on top, for whoever leaps
        std::vector<Part> l{{"start",-62,0,{"set size 15"}}};auto pick=[&](const char* what,double ahead,double aside,std::vector<std::string> then={},int up=0){l.push_back({what,ahead,aside,std::move(then),-1,up});};
        for(int i=0;i<12;++i){const double a=(i+.5)*.5235987756;pick("pick:crystal",30*std::cos(a),30*std::sin(a),{"set tint gold","set worth 5","set returns 20"});}
        for(int i=0;i<10;++i){const double a=i*.6283185307;pick("pick:crystal",52*std::cos(a),52*std::sin(a),{"set tint blue","set worth 10","set returns 30"});}
        for(int i=0;i<3;++i){const double a=i*2.0943951+.6;pick("pick:crystal",17*std::cos(a),17*std::sin(a),{"set tint violet","set worth 25","set returns 45"},95);}
        for(int s:{-1,1}){pick("pick:leap",0,s*9);pick("pick:speed",s*41,s*-14);pick("pick:shield",s*-41,s*-16);pick("pick:surprise",s*24,s*24);}
        pick("pick:giant",0,0,{"set returns 60"});pick("pick:blood",-50,30);pick("pick:blood",50,-30);
        l.push_back({"",0,0,{"sel none","set mode race","set points 250","set minutes 5"}});return l;}
    if(id=="start:hunt"){   // what is hidden in the street opens the strongroom behind it
        std::vector<Part> l{{"start",-12,0,{}}};
        const std::pair<double,double> in[]={{15,-19},{30,22},{44,-13},{63,12},{70,-24}};for(auto& p:in)l.push_back({"pick:crystal",p.first,p.second,{"set tint blue"}});   // 1 to 5
        l.push_back({"mule",44,4,{"set count 3","set size 14"}});l.push_back({"mule",92,-2,{"set count 3","set size 10"}});                                                      // 6, 7
        l.push_back({std::string(scenerykinds::Prefix)+Panel,100,0,{"set moves slide","set moveon 0","set moveup -64","set movefor 4","set moverest 0"},180,0,false,true});            // 8: the gate of it
        for(int s:{-1,1})l.push_back({std::string(scenerykinds::Prefix)+Panel,103.1,s*3.1,{},s<0?90:270,0,false,true});l.push_back({std::string(scenerykinds::Prefix)+Panel,106.2,0,{},0,0,false,true});
        for(int i=0;i<3;++i)l.push_back({"pick:crystal",103.2,(i-1)*1.7,{"set tint gold","set worth 25"}});                                                                     // 12 to 14
        l.push_back({"camera",86,-12,{"set tilt -4","set seconds 5","set glides right","set field words","write The way is open.","sel none"},45,30});                          // 15
        l.push_back({"camera",-6,14,{"set tilt -10","set seconds 6","set field words","write Five blue ones, somewhere in these ruins.","sel none"},40,75});
        l.push_back({"",0,0,{"sel @1","link @8","link @15","sel none"}});return l;}
    if(id=="start:capture")return {{"start",-60,0,{}},{"capture",0,0,{"set size 25"}},{"shelter",0,-45,{}},{"watchtower",0,45,{}},{"storm",0,0,{"set size 150"}},{"",0,0,{"sel none","set mode race","set points 100","set minutes 10"}}};
    if(id=="start:sides"){
        std::vector<Part> l{{"start",0,-34,{}},{"capture",0,0,{"set size 18"}}};
        for(int k=0;k<3;++k){const double a=k*2.0943951023931957,c=std::cos(a),s=std::sin(a);const auto at=[&](const char* what,double ahead,double aside,std::vector<std::string> then){l.push_back({what,ahead*c-aside*s,ahead*s+aside*c,std::move(then)});};
            at(k==0?"base1":k==1?"base2":"base3",-95,0,{});at("trike",-86,-9,{});at("bola_gun",-90,7,{"set count 3","set refill 45"});at("smoke_grenades",-98,-7,{"set count 3","set refill 45"});at("capture",58,0,{"set size 14"});}
        l.push_back({"",0,0,{"sel none","set mode race","set teams server","set points 400","set minutes 12"}});return l;}
    if(id=="start:shootout"){
        std::vector<Part> l{{"start",0,-52,{}}};
        for(int s:{-1,1}){const double b=s*52;l.push_back({s<0?"base1":"base2",b,0,{}});l.push_back({"rifle",b-s*3,-4,{"set count 3","set refill 30"}});l.push_back({"handgun",b-s*3,4,{"set count 3","set refill 30"}});l.push_back({"shotgun",b+s*3,-6,{"set refill 45"}});l.push_back({"blood_bag",b+s*3,6,{"set count 2","set refill 60"}});}
        l.push_back({"blood_bag",0,4,{"set count 2","set refill 45"}});l.push_back({"rifle",2,-14,{"set refill 45"}});
        l.push_back({"",0,0,{"sel none","set mode shoot","set teams 2","set points 200","set minutes 8","set back 5"}});return l;}
    if(id=="start:raid"){
        std::vector<Part> l{{"start",0,-80,{}}};
        for(int s:{-1,1}){const double b=s*80;l.push_back({s<0?"base1":"base2",b,0,{}});l.push_back({"handgun",b-s*4,-5,{"set count 4","set refill 25"}});l.push_back({"rifle",b-s*4,5,{"set count 2","set refill 40"}});l.push_back({"shotgun",b+s*4,-6,{"set refill 60"}});l.push_back({"blood_bag",b+s*4,6,{"set count 2","set refill 45"}});}
        l.push_back({"blood_bag",0,0,{"set count 2","set refill 45"}});
        l.push_back({"",0,0,{"sel none","set mode shoot","set teams 2","set points 200","set crate 50","set minutes 12","set back 8"}});return l;}
    if(id=="start:teams")return {{"start",-90,0,{}},{"capture",0,0,{"set size 20"}},{"capture",30,-85,{"set size 15"}},{"capture",30,85,{"set size 15"}},{"shelter",-10,-30,{}},{"shelter",-10,30,{}},{"truck",-80,-14,{}},{"truck",-80,14,{}},{"",0,0,{"sel none","set mode race","set teams 2","set points 250","set minutes 10"}}};
    if(id=="start:waves")return {{"start",0,0,{}},{"watchtower",8,-14,{}},{"shelter",4,14,{}},{"generator",-12,0,{}},{"rifle_rubber",4,3,{"set refill 60"}},{"bola_gun",4,-3,{"set refill 60"}},{"stun_bombs",-4,4,{"set count 3","set refill 45"}},{"mule",90,0,{"set count 2","set opt.wave.count 4","set opt.wave.every 45"}},{"patrol",45,4,{}},{"patrol",9,3,{"set route once"}},{"mule",-20,-90,{"set count 2","set opt.wave.count 3","set opt.wave.every 60"}},{"patrol",-12,-45,{}},{"patrol",-3,-9,{"set route once"}},{"",0,0,{"sel none","set points 100","set minutes 10"}}};
    if(id=="start:heist")return {{"start",-20,0,{}},{"bola_gun",-15,4,{}},{"smoke_grenades",-15,-4,{"set count 2"}},{"metals",120,0,{}},{"ceramics",123,4,{}},{"resins",117,-4,{}},{"watchtower",105,-18,{}},{"mule",112,10,{"set count 3","set size 14"}},{"mule",135,-12,{"set count 2"}},{"truck",85,40,{}},{"finish",-20,60,{"set size 15"}},{"",0,0,{"sel none"}}};
    if(id=="start:favour")return {{"start",-30,0,{}},{"chemicals",120,0,{}},{"chemicals",117,-4,{}},{"finish",215,-20,{"set size 12"}},{"mule",106,9,{"set count 3","set size 12"}},{"mule",128,-10,{"set count 3","set size 10"}},{"mule",120,4,{"set count 2","set size 9"}},   // who waits in the camp: six for the first answer, two for the second
        {"camera",76,-17,{"set tilt -9","set glides right","set field words","write There they are, and they have seen you.","sel none"},24,85},{"camera",84,14,{"set tilt -8","set seconds 6","set field words","write Only two of them are still awake.","sel none"},340,70},        {"person:porter",-9,4,{"set pose ground","set field say1","write You are a porter too? Then you are the right one.","set field say2","write My truck gave up, right here. MULEs came and took the chemicals I was carrying.","set field say3","write Their camp is straight ahead. Behind it waits a doctor who makes medicine from them.","set field say4","write Will you get them back?",
            "set field answer1","write I'll go in right now","set field answer2","write I'll wait until it is dark","set field call","write Over here!","set goal 1","set heed 1","link @4","link @5","link @7","set field then","write They have seen you coming. Be quick.","set heed 2","link @6","link @8","set light night","set lightover 15","set field then","write Night falls, and most of them sleep. Stay low.","sel none"},225},
        {"person:doctor_f",211,-13,{"set pose hips","set field say1","write You have them? Put them down right here.","set field say2","write Tonight nobody has to go without medicine. Thank you.","set field call","write This way!","sel none"},250},
        {"camera",-40,15,{"set tilt -7","set seconds 6","set field words","write A truck, and somebody beside it. Nobody else for miles.","sel none"},347,55},{"camera",-13,-4,{"set tilt -4","set seconds 5","set glides right","set field words","write Nothing has come this way since the rain began.","sel none"},62,16},{"",0,0,{"sel none"}}};
    if(id=="start:guide")return {{"start",-16,0,{}},{"person:porter",-5,3,{"set pose hips","set shine warm","set field say1","write They are out there tonight. I know where they do not go.","set field say2","write Stay in my light. If you fall behind, I wait for you.","set field answer1","write Lead the way","set field answer2","write Give me a moment","set field call","write You want to cross? Not alone."},180},
        {"patrol",20,-6,{}},{"patrol",50,-12,{}},{"patrol",74,-3,{}},{"patrol",100,12,{}},{"patrol",128,-6,{}},{"patrol",158,-14,{}},{"patrol",188,0,{"sel none"}},{"finish",190,0,{"set size 12"}},   // between those who are out there: 34 m from the middle of each at the least
        {"btarea",55,27,{"set size 24"}},{"btarea",100,-29,{"set size 24"}},{"btarea",150,25,{"set size 22"}},{"hematic_grenades",-9,-4,{"set count 2"}},{"blood_bag",-11,-6,{"set count 2"}},{"area",170,-8,{"set size 14","set light dawn","set lightover 20","sel none"}},
        {"camera",-24,-9,{"set tilt -8","set seconds 6","set field words","write The way across. Nobody comes back from there who went alone.","sel none"},22,45},
        {"",0,0,{"sel @1","set route once","set setsout 1","set guides 1","set bring finish","set heed 1","set light dark","set lightover 12","set field then","write Stay close to the light.","set heed 4","set field then","write The day breaks. From here on you know the way.","sel none","set light evening"}}};
    if(id=="start:home")return {{"start",-24,0,{}},{"finish",-7,8,{"set size 9"}},{"mule",80,-18,{"set count 3","set size 10"}},{"mule",58,14,{"set count 2","set size 8"}},{"bola_gun",-19,4,{}},{"stun_bombs",-19,6,{"set count 2"}},   // the camp and those before it come for the noise of the two
        {"person:porter_plain",167,5,{"set pose ground","set field say1","write You came. I had stopped counting the days.","set field say2","write My legs will carry me. But not alone, and not past their camp.","set field say3","write Will you take me home?","set field answer1","write Stay close behind me","set field answer2","write Rest a little longer","set field call","write Is somebody there?",
            "set walks along","set setsout 1","set bring finish","set heed 1","link @2","link @3","set light evening","set lightover 25","set field then","write They have heard you. Keep together.","set heed 4","set field then","write Home. Both of you.","sel none"},190},
        {"person:doctor_f",-10,11,{"set pose wave","set field say1","write You brought them back. We had left the light on every night.","set field call","write Over here!","sel none"},0},
        {"person:guard",-16,-6,{}},{"patrol",-16,18,{}},{"patrol",4,18,{}},{"patrol",4,-6,{"sel none"}},                                         // round the house, all night
        {"camera",150,-7,{"set tilt -13","set seconds 6","set glides round","set field words","write Somebody is out there, and the day is nearly over.","sel none"},35,60},{"camera",-38,-6,{"set tilt -8","set seconds 5","set field words","write Home. It is not far, for whoever does not walk alone.","sel none"},27,50},{"",0,0,{"sel none"}}};
    if(id=="start:dead")return {{"start",-20,0,{}},{"resins_small",-14,3,{}},{"hematic_grenades",-14,-3,{"set count 3"}},{"blood_bag",-17,-6,{"set count 2"}},{"btarea",90,0,{"set size 70"}},{"storm",90,0,{"set size 120"}},{"shelter",10,-14,{}},{"finish",190,0,{"set size 15"}},{"soldier",140,30,{"set count 4","set size 25","set comes caught","set opt.near 0"}},{"",0,0,{"sel none"}}};   // whoever BTs catch finds them around him
    if(id=="start:hub"){
        const auto one=[&](const char* who,double ahead,double aside,int turn,const char* pose,const char* call,std::vector<const char*> says,const char* yes,const char* no,const char* opens){
            Part p{std::string("person:")+who,ahead,aside,{std::string("set pose ")+pose},turn};int n=0;for(auto* t:says){p.then.push_back("set field say"+std::to_string(++n));p.then.push_back(std::string("write ")+t);}
            if(yes){p.then.push_back("set field answer1");p.then.push_back(std::string("write ")+yes);p.then.push_back("set field answer2");p.then.push_back(std::string("write ")+no);}
            p.then.push_back("set field call");p.then.push_back(std::string("write ")+call);p.then.push_back(std::string("set opens ")+opens);return p;};
        std::vector<Part> v{{"start",-14,0,{}}};
        v.push_back(one("porter",2,3,180,"hips","New here?",{"Welcome. This is where everybody meets.","I know everything that goes on here.","What comes next, you ask? [next event]."},"What can I play?","I am just looking","now"));v.back().then.push_back("set goal 1");
        v.push_back(one("guard",10,-12,90,"folded","Looking for a fight?",{"There is always somebody out there who needs a beating."},"Show me","Not today","fights"));
        v.push_back(one("porter_plain",10,12,270,"stand","Got a free hand?",{"More cargo than people to carry it, as always."},"What is there to carry?","My back hurts","deliveries"));
        v.push_back(one("prepper",24,-9,135,"ground","Sit down with me",{"I like to know who is around.","Go and see them. Most of them like company."},"Who is here?","Later","people"));
        v.push_back(one("doctor_f",24,8,225,"think","Have you seen their homes?",{"People have begun to build out there. For good.","You could too."},"Take me to one","Another time","homes"));
        v.push_back(one("bridges_member",0,-14,90,"hips","Still on your own?",{"Nobody gets far alone out there.","The crews take people in. Or begin one of your own."},"Show me the crews","I walk alone","crews"));
        v.push_back({"portal",-12,13,{},315});                               // alone: to somebody's home (places.h beyond), beside where they arrive and not in the way
        const auto sign=[&](const char* text,double ahead,double aside,int lift,int letters,const char* look,const char* tint,int turn){v.push_back({signkinds::Asset,ahead,aside,{"set letters "+std::to_string(letters),std::string("set look ")+look,std::string("set tint ")+tint,std::string("write ")+text,"sel none"},turn,lift});};
        sign("Welcome|[players here]",30,0,75,8,"light","gold",180);sign("[next event]",27,-13,45,4,"board","violet",135);sign("[porters of the week]",27,13,45,4,"board","blue",225);sign("[the sides]",18,-17,45,4,"board","gold",110);sign("[the crews]",18,17,45,4,"board","green",250);sign("[the land]",7,20,45,4,"board","violet",265);sign("[the goal]",7,-20,45,4,"board","gold",95);
        v.push_back({"",0,0,{"sel none"}});return v;}
    // Fit for a world event (docs/reference/features/world-events.md): larger and tougher with everyone who comes.
    if(id=="start:siege")return {{"start",0,0,{"set size 14"}},{"watchtower",9,-16,{}},{"shelter",4,16,{}},{"shelter",-14,-10,{}},{"generator",-14,8,{}},{"rifle_rubber",5,4,{"set count 4","set refill 45"}},{"bola_gun",5,-4,{"set count 4","set refill 45"}},{"stun_bombs",-4,5,{"set count 6","set refill 45"}},{"blood_bag",-6,-5,{"set count 4","set refill 60"}},
        {"mule",62,0,{"set count 3","set opt.crowd 50","set opt.wave.count 3","set opt.wave.every 60","set goal 1"}},{"patrol",34,4,{}},{"patrol",10,3,{"set route once"}},{"mule",-16,-64,{"set count 2","set opt.crowd 50","set opt.wait 30","set opt.wave.count 2","set opt.wave.every 75","set goal 1"}},{"patrol",-9,-34,{}},{"patrol",-3,-10,{"set route once"}},{"",0,0,{"sel none"}}};
    if(id=="start:whale")return {{"start",-70,0,{"set size 14"}},{"whale",0,0,{"set opt.life 40","set opt.crowd 40","set goal 1"}},{"btarea",-14,0,{"set size 45"}},{"shelter",-62,-16,{}},{"generator",-62,16,{}},{"rocket_launcher",-63,-7,{"set count 4","set refill 60"}},{"quad_launcher",-63,7,{"set count 4","set refill 60"}},{"hematic_grenades",-62,0,{"set count 6","set refill 30"}},{"blood_bag",-69,8,{"set count 6","set refill 60"}},{"",0,0,{"sel none","set light frost"}}};   // (the storm it brings is as dark as a night: in any darker light nobody sees a thing, live ps38)
    if(id=="start:guard")return {{"start",-90,0,{"set size 14"}},{"titan",0,0,{"set opt.life 40","set opt.crowd 40","set goal 1"}},{"soldier",-30,-28,{"set count 3","set size 10","set opt.crowd 50"}},{"soldier_ww2",-24,30,{"set count 3","set size 10","set opt.crowd 50"}},{"shelter",-80,-16,{}},{"generator",-80,16,{}},{"rifle",-82,4,{"set count 4","set refill 60"}},{"quad_launcher",-83,9,{"set count 4","set refill 60"}},
        {"rocket_launcher",-83,-9,{"set count 4","set refill 60"}},{"hematic_grenades",-82,0,{"set count 6","set refill 30"}},{"blood_bag",-89,8,{"set count 6","set refill 60"}},{"",0,0,{"sel none"}}};
    if(id=="start:dusk")return {{"start",0,0,{}},{"trike",5,-6,{}},{"trike",5,-2,{}},{"trike",5,2,{}},{"trike",5,6,{}},{"checkpoint",140,30,{"set size 14","set light night","set lightover 25"}},{"mule",215,0,{"set count 3","set size 12"}},{"checkpoint",290,-25,{"set size 14","set light dark","set lightover 20"}},{"btarea",365,0,{"set size 50"}},
        {"checkpoint",440,30,{"set size 14","set light night","set lightover 15"}},{"checkpoint",540,-10,{"set size 14","set light dawn","set lightover 25"}},{"finish",600,0,{"set size 18"}},{"",0,0,{"sel none","set light evening"}}};
    if(id=="start:night")return {{"start",-20,0,{}},{"resins_small",-14,3,{}},{"hematic_grenades",-14,-3,{"set count 2"}},{"blood_bag",-17,-6,{"set count 2"}},{"btarea",92,0,{"set size 65"}},{"finish",190,0,{"set size 15"}},{"",0,0,{"sel none","set light dark"}}};
    if(id=="start:course"||id=="start:rope"){   // all of it on one level over the start: up, and from there on nobody touches the ground. On one rope it is so high up that they hang in the air
        std::vector<Part> l{{"start",0,0,{}}};const bool rope=id=="start:rope";const int top=rope?300:60;
        auto put=[&](const char* piece,double ahead,double aside,int turn,int lift,std::vector<std::string> then={}){l.push_back({std::string(scenerykinds::Prefix)+piece,ahead,aside,std::move(then),turn,lift,true});};
        auto gate=[&](double ahead){l.push_back({scene::Gate,ahead,0,{"set size 6"},0,(top/10+4)*10,true});};
        put(Slab,14,0,0,5,{"set moves slide","set moveon 0","set moveup "+std::to_string(top-4),rope?"set movefor 12":"set movefor 5","set moverest 4"});
        put(Road,29.3,0,0,top);for(int s:{-1,1})put(Bar,29.3+s*4.1,0,s<0?0:180,top+6,{"set moves round","set moveon 41","set movefor 7"});gate(38);
        put(Slab,44.5,0,0,top+1,{"set moves slide","set moveon 120","set movefor 5","set moverest 3"});
        put(Road,71.8,0,0,top);for(int i=0;i<3;++i)put("assh_cntn_b101_c001",65.2+i*6.6,i%2?14:-14,i%2?270:90,top+6,{"set moves slide","set moveon 100","set movefor 2","set moverest 2","set moveafter "+std::to_string(i*2)});gate(81);
        for(int i=0;i<4;++i)put(Stone,84.6+i*4.9,0,0,top,{"set moves slide","set moveon 0","set moveup -60","set movefor 2","set moverest 3","set moveafter "+std::to_string(i)});
        put(Road,112,0,0,top);for(int i=0;i<2;++i)put(Beam,108+i*.1,0,0,top+95,{"set moves mill","set movefor 12","set moveafter "+std::to_string(i*3)});gate(121);
        if(rope)l.push_back({"",0,0,{"sel none","set tied 12","set falls 25"}});else l.push_back({"",0,0,{"sel none","set mode race","set falls 4"}});return l;}
    if(id=="start:strands"){   // each piece of road some fifty metres on from the last, the gates where whoever lets go on the way up flies through between them (flyedit_test.cpp swings through it: 15 seconds for the quickest)
        std::vector<Part> l{{"start",0,0,{}}};auto road=[&](double ahead,double aside,int up){l.push_back({std::string(scenerykinds::Prefix)+Road,ahead,aside,{},0,up*10,true});};auto gate=[&](double ahead,double aside,int up){l.push_back({scene::Gate,ahead,aside,{"set size 20"},0,up*10,true});};
        road(45,0,46);gate(74,0,21);road(101,6,50);gate(130,3,23);road(157,-6,50);gate(186,-3,27);road(213,0,50);gate(242,0,31);
        l.push_back({"finish",303,0,{"set size 20"}});l.push_back({"",0,0,{"sel none","set mode race","set strand 90","set leap 40"}});return l;}
    if(id=="start:portals"){   // up on to a piece of road, over its edge into the one below, and out of the third as from a cannon
        std::vector<Part> l{{"start",0,0,{}}};auto door=[&](double ahead,double aside,int turn,int lift,std::vector<std::string> then,bool level=false){l.push_back({"portal",ahead,aside,std::move(then),turn,lift,level});};
        door(14,0,180,0,{});l.push_back({std::string(scenerykinds::Prefix)+Road,96,-60,{},0,300,true});door(89,-60,0,306,{"set size 3"},true);              // 1; 2 the road; 3 on it, facing on
        door(116,-60,0,10,{"set tilt 90","set size 10"});door(24,45,0,10,{"set size 4","set tilt 38","set strength 130"});                                 // 4 where one lands who runs over its edge, a metre up; 5
        l.push_back({scene::Gate,70,45,{"set size 10"},0,220,true});l.push_back({"finish",122,45,{"set size 20"}});
        l.push_back({"",0,0,{"sel none","set mode race"}});return l;}
    if(id=="start:sumo"){
        std::vector<Part> l{{"start",0,0,{"set size 8"}}};for(int s:{-1,1})l.push_back({std::string(scenerykinds::Prefix)+Road,34,s*10.1,{},0,9,true});for(int s:{-1,1})l.push_back({std::string(scenerykinds::Prefix)+Road,54.2,s*10.1,{},0,9,true});
        l.push_back({"",0,0,{"sel none","set mode race","set tar ground","set tarrise 0","set tarwait 25","set outlast 1","set shove 14"}});return l;}
    if(id=="start:catch"){
        std::vector<Part> l{{"start",0,0,{"set size 12"}}};auto pick=[&](const char* what,double ahead,double aside){l.push_back({what,ahead,aside,{"set returns 40"}});};
        for(int s:{-1,1}){pick("pick:speed",38,s*26);pick("pick:leap",s*-24,s*20);pick("pick:surprise",10,s*48);}
        l.push_back({"",0,0,{"sel none","set catch spread","set minutes 5","set leap 25"}});return l;}
    if(id=="start:hide")return {{"start",-24,0,{"set size 12"}},{"",0,0,{"sel none","set catch spread","set hide 1","set lead 40","set minutes 8","set light evening"}}};
    if(id=="start:escort"){   // from camp to camp, those who live there beside its way
        std::vector<Part> l{{"start",0,0,{}},{"scenery:gmrl_vhcl_b002_c002",22,0,{"write Big Blue"},0,2}};for(auto [a,b]:{std::pair{60,12},{100,-10},{145,10},{190,-6},{235,4}})l.push_back({"patrol",double(a),double(b),{}});
        l.back().then={"sel @1","set movepace 35","set movewith 14"};
        for(auto [a,b,n]:{std::tuple{72,34,3},{128,-32,3},{186,26,4}})l.push_back({"mule",double(a),double(b),{"set count "+std::to_string(n),"set size 7"}});
        for(int s:{-1,1})l.push_back({s<0?"bola_gun":"rifle_rubber",8,s*6.,{}});
        l.push_back({"stun_bombs",11,0,{"set count 3","set refill 60"}});l.push_back({"",0,0,{"sel none"}});return l;}
    if(id=="start:ship"){   // it comes to whoever waits, and they have to be up there before its first gate
        std::vector<Part> l{{"start",0,0,{"set size 8"}},{"cannon",18,10,{"set strength 175","set tilt 70"},0},{"scenery:mnmd_ship_p001",-15,-70,{},0,320,true}};
        for(auto [a,b]:{std::pair{240,-60},{480,-20},{720,-60},{960,-40}})l.push_back({"patrol",double(a),double(b),{},-1,0,true});
        l.back().then={"sel @2","set movepace 70","set movelevel 1","set route once","set moveafter 25"};
        for(auto [a,b]:{std::pair{300,-52},{560,-34},{840,-52}})l.push_back({scene::Gate,double(a),double(b),{"set size 30"},0,560,true});
        l.push_back({"",0,0,{"sel none","set leap 60","set strand 150"}});return l;}
    if(id=="start:ambush")return {{"start",0,0,{}},{"checkpoint",120,0,{"set size 15"}},{"mule",70,-18,{"set count 2"}},{"mule",70,18,{"set count 2"}},{"area",60,0,{"set size 20","link @2","link @3","sel none"}},{"stun_bombs",5,3,{"set count 2","sel none"}}};
    if(id=="start:boss")return {{"start",-70,0,{}},{"titan",0,0,{"set opt.life 40"}},{"shelter",-60,-15,{}},{"generator",-60,15,{}},{"quad_launcher",-63,7,{"set count 2","set refill 60"}},{"rocket_launcher",-63,-7,{"set count 2","set refill 60"}},{"hematic_grenades",-62,0,{"set count 4","set refill 30"}},{"blood_bag",-69,8,{"set count 3","set refill 60"}},{"",0,0,{"sel none","set points 100","set minutes 15"}}};
    return {};
}
}
std::vector<Part> parts(const std::string& id){
    if(id=="start:surprise")return surprise(dealt);
    if(together(id))return scene(id.substr(6));
    auto v=bare(id);if(!v.empty()){dress(v,id);v.push_back({"",0,0,{"sel none"}});}
    return v;}
// ---- The settings ----
namespace {
int stepOf(int v){return v<20?1:v<100?5:v<300?10:v<1000?50:100;}
struct Rows {
    std::vector<Setting> v;
    void number(const std::string& label,const std::string& key,int value,int lo,int hi,const std::string& unit,const std::string& help,int step=0,bool changed=false){
        Setting s;s.look.label=label;s.look.value=std::to_string(value)+unit;s.look.part=hi>lo?float(value-lo)/float(hi-lo):0;s.look.changed=changed;s.help=help;
        const int down=step?step:stepOf(value-1),up=step?step:stepOf(value);
        if(value>lo)s.less="set "+key+" "+std::to_string(std::max(lo,step?value-down:(value-down)/down*down));
        if(value<hi)s.more="set "+key+" "+std::to_string(std::min(hi,step?value+up:(value+up)/up*up));
        v.push_back(s);}
    void choice(const std::string& label,const std::string& key,const std::string& value,const std::vector<std::pair<std::string,std::string>>& all,const std::string& help,bool changed=false){
        Setting s;s.look.label=label;s.look.changed=changed;s.help=help;size_t at=0;for(size_t i=0;i<all.size();++i)if(all[i].first==value)at=i;
        if(all.empty())return;
        s.look.value=all[at].second;s.less="set "+key+" "+all[(at+all.size()-1)%all.size()].first;s.more="set "+key+" "+all[(at+1)%all.size()].first;v.push_back(s);}
    void toggle(const std::string& label,const std::string& key,bool on,const std::string& help,bool changed=false,const char* yes="1",const char* no="0"){
        Setting s;s.look.label=label;s.look.toggle=true;s.look.on=on;s.look.changed=changed;s.help=help;s.less=s.more="set "+key+" "+(on?no:yes);v.push_back(s);}
};
// How a piece of scenery moves (movekinds.h).
void moveRows(Rows& r,const jobs::Job& j,const scene::Object& o){
    namespace mk=movekinds;const auto m=mk::read(o.options);const auto* k=mk::find(m.as);std::vector<std::pair<std::string,std::string>> v{{"no","Not at all"}};for(auto& x:mk::Kinds)v.push_back({x.id,x.title});
    r.choice("It moves","moves",k?m.as:"no",v,k?k->what:"A platform, a lift, a door, a beam that sweeps round. Whoever stands on it goes with it, and whoever is in its way is pushed or thrown.",k!=nullptr);
    if(!k)return;
    const auto far=[&](const char* label,const char* key,int dm,int lo,const char* zero,const char* help){const int a=std::abs(dm),step=a>=500?100:a>=100?20:a>=20?10:5;r.number(label,key,dm,lo,mk::ShiftMax,"",help,step,dm!=0);
        char b[24];std::snprintf(b,sizeof b,lo?"%+.1f m":"%.1f m",dm*.1);auto& l=r.v.back().look;l.value=dm?b:zero;l.part=lo?std::clamp(.5f+float(dm)/800.f,0.f,1.f):std::min(1.f,float(dm)/400.f);};
    const auto after=[&](const char* label,const char* key,unsigned s,const char* zero,const char* help){r.number(label,key,int(s),0,int(mk::SecondsMost)," s",help,s>=60?30:s>=20?5:1,s>0);if(!s)r.v.back().look.value=zero;};
    const bool round=mk::round(m),told=!scenejob::tellers(j,o.id).empty();
    const auto when=[&]{if(!m.with)after("Begins after","moveafter",m.after,"At once",told?"So long after it is told to.":"Several of a kind, each a little later than the one before: a wave.");
        Setting s;s.look.label="Moves when";s.look.value=told?"Told to":"All the time";s.look.changed=told;s.help=told?"By what it is linked with: the lines show it. Link it again to take that away.":"Choose it, point at an area, a checkpoint or enemies and link them: then it moves when somebody gets there, or once they are beaten.";r.v.push_back(s);};
    if(k->how==motion::How::Route){std::string mode="loop";for(auto& p:j.paths)if(p.id==m.path)mode=jobs::pathModeName(p.mode);
        r.number("Speed","movepace",int(m.pace),int(mk::PaceMin),int(mk::PaceMax),"","A ferry takes its time, a train does not. Quick ones throw whoever they hit.",m.pace>=200?50:m.pace>=80?20:m.pace>=30?10:5,m.pace!=mk::PaceDefault);r.v.back().look.value=std::to_string(std::lround(m.pace*.36))+" km/h";
        r.number("Only with somebody near","movewith",int(m.with),0,int(escort::NearMost)," m","It stands until one of you is so near to it, and stops when you leave it or while an enemy is beside it. The more of you, the quicker it goes.",m.with>=20?5:2,m.with>0);
        {auto& q=r.v.back();if(!m.with){q.look.value="Goes by itself";q.more="set movewith "+std::to_string(escort::NearDefault);}else if(m.with<=escort::NearMin)q.less="set movewith 0";}
        if(m.with){if(!jobs::pointsOf(j))r.toggle("Has to get there","escort",!scenejob::escorted(j,o.id).empty(),"The job is done only once it is at the end of its route.",false);}
        else r.choice("At the end of it","route",mode,{{"loop","Round again"},{"pingpong","Back the same way"},{"once","Stays there"}},"What it does when it has come to the end of its route.",mode!="pingpong");
        if(mode=="pingpong"&&!m.with)after("Rests at both ends","moverest",m.wait,"Not at all","Time to get on and off.");
        r.toggle("Stays level","movelevel",m.level,"It does not tip where its route climbs or falls: a ferry, a cable car.",m.level);
        {bool more=false;for(auto& x:j.objects)more|=x.id!=o.id&&movekinds::routed(x.moves)&&x.moves.path==m.path;if(more)r.toggle("Like a train","movetrain",m.train,"Each piece follows the route by itself, like the cars of a train. Off: all of them go as one, like a raft.",m.train);}
        when();return;}
    if(k->shifts){far("Forward","moveon",m.on,-mk::ShiftMax,"Not at all","How far it goes the way it faces. Less than 0: backwards.");far("To the right","moveside",m.side,-mk::ShiftMax,"Not at all","As it faces. Less than 0: to the left.");
        far("Up","moveup",m.up,-mk::ShiftMax,"Not at all","A lift, or a wall that sinks into the ground: less than 0.");r.number("Turns on the way","moveturn",m.turn,-mk::TurnMax,mk::TurnMax,"\xc2\xb0","How far it has turned when it is there.",15,m.turn!=0);}
    else if(!round){r.number("Opens","moveturn",m.turn,-mk::TurnMax,mk::TurnMax,"\xc2\xb0","How far. Less than 0: the other way.",15);{auto& q=r.v.back();if(m.turn>0&&m.turn<=15)q.less="set moveturn -15";else if(m.turn<0&&m.turn>=-15)q.more="set moveturn 15";}const bool door=k->near==motion::Hinge::Left;
        r.choice("Hinge","movefar",m.far?"1":"0",door?std::vector<std::pair<std::string,std::string>>{{"0","Left"},{"1","Right"}}:std::vector<std::pair<std::string,std::string>>{{"0","At its back"},{"1","At its front"}},"The edge that stays where it is.",m.far);}
    else{if(k->axis==motion::Axis::Up)far("Circle","moveon",m.on,0,"On the spot","How far from it the middle of its circle is, the way it faces. On the spot it turns about itself.");
        r.choice("Which way","moveturn",m.turn<0?"-360":"360",{{"360","Clockwise"},{"-360","The other way"}},"",m.turn<0);}
    r.number(round?"A round takes":"One way takes","movefor",int(m.seconds),int(mk::SecondsMin),int(mk::SecondsMost)," s","Quick ones throw whoever they hit.",m.seconds>=60?30:m.seconds>=20?5:1);
    if(!round)after(told?"Stays there":"Rests at both ends","moverest",m.wait,told?"Until told again":"Not at all",told?"Then it comes back by itself.":"Time to get on and off.");
    else if(told)after("Goes on for","moverest",m.wait,"Until told again","So long after somebody told it to.");
    when();}
// The light of the world: of the whole job, or from a place on.
void lightRow(Rows& r,const jobs::Job& j,const std::string& source){
    const std::string now=scenejob::lightAt(j,source);const auto* l=lightkinds::find(now);std::vector<std::pair<std::string,std::string>> v{{"none",source.empty()?"As it is":"No change"}};
    for(auto& x:lightkinds::Kinds)v.push_back({x.id,x.title});
    if(!source.empty())v.push_back({jobs::LightOwn,"As it was"});
    r.choice(source.empty()?"Light":"Light from here on","light",now.empty()?"none":l||now==jobs::LightOwn?now:"none",v,l?l->what:source.empty()?"The world in another light while the job is on. Lamps and signs keep theirs.":"It changes for each player who gets here.",!now.empty());
    if(!now.empty()){const int over=int(scenejob::lightOver(j,source));r.number("Changes within","lightover",over,0,int(jobs::LightOverMax)," s","How long the light takes to get there. A minute is a sunset.",over>=20?10:over>=5?5:1,over!=int(jobs::LightOver));if(!over)r.v.back().look.value="At once";}}

// The enemies' options a player gets, in his words (trapopts.h has them all). off: what it says with no value of its own.
extern const Option Options[23]={
    {"near","Where it comes","","",0,0,"At its place, or wherever the player is who brings it: around them, or ahead on their way. Set to only the others, it comes to each of them."},
    {"formation","They stand","","",0,0,"In a circle, side by side, in rows, or all over the place. Side by side and in rows they can be turned."},
    {"life","Health"," %","",0,25,"How much it takes to bring it down."},
    {"crowd","More with more players"," %","Off",50,25,"For each player after the first, so much more of it: a group gets larger, a boss tougher. A job with this can become a world event."},{"damage","Damage"," %","",0,25,"How hard it hits."},{"speed","Speed"," %","",0,25,"How fast it walks."},{"detect","Senses"," %","",0,25,"From how far it notices you."},
    {"aware","It begins","","",0,0,"Calm does not expect you. Alert is already looking."},{"mercy","Never kills","","",0,0,"A catch lets you go again."},{"lead","Who leads it","","",0,0,"Its own mind. Or whoever climbs on its back and rides it. Or one player is the monster, and the others fight it."},{"steal","Steals cargo","","",0,0,"Off: it fights instead of stealing."},
    {"move.engage","Turns on you within"," m","Any distance",20,10,"Closer than this, it leaves its route or its post."},{"kind.rooted","Stands still","","",0,0,"The titan does not walk."},{"kind.fly","Flies","","",0,0,"The whale leaves the tar."},{"kind.reinforce","Calls for help","","",0,0,"More catchers come."},
    {"tar.structures","Structures in its tar","","",0,0,"Whether your buildings sink during the fight."},{"weather","Brings its own rain","","",0,0,"Off: the sky stays as it is."},{"wait","Comes after"," s","At once",10,5,"So long after it is called: when someone is near, gets to its place, or has beaten those before it."},{"wave.count","Waves","","One",2,1,"The next wave comes when this one has had its time."},{"wave.every","Between waves"," s","30 s",10,10,"Seconds from one wave to the next."},
    {"respawn.seconds","Comes back after"," s","Never",30,15,"Beaten, it returns after this long."},{"respawn.times","Comes back"," times","",1,1,"How often it returns."},{"games","Who meets them","","",0,0,"The same ones: all players near fight them together. Only the others: in a race or a match they come to the other runners, and not to who set them off. Whoever is nearest: one player gets them alone."}};
bool offered(const Option& q,const std::string& kind,const trapopts::Options& has,spawnkinds::Behaviour b){
    const auto* d=trapopts::find(q.name);const std::string n=q.name;if(!d||!trapopts::takes(*d,kind))return false;
    if((n=="respawn.times"&&!has.has("respawn.seconds"))||(n=="wave.every"&&!has.has("wave.count")))return false;
    auto with=has;std::string some=d->type==trapopts::Type::Int?std::to_string(std::max(d->lo,q.first?q.first:125)):d->type==trapopts::Type::Bool?(d->def&&std::string(d->def)=="true"?"false":"true"):trapopts::values(*d).back();
    if(n=="games")some="all";
    if(n=="wave.every")some="40";
    if(!trapopts::put(with,q.name,some).empty())return false;
    std::vector<std::string> paths{has.get("move.route")};
    return trapopts::check(with,kind,b,&paths).empty()&&trapopts::unbuilt(with,kind,b).empty();}
}
std::vector<Setting> settings(const jobeditor::Editor& e){
    Rows r;const auto& j=e.draft();using M=jobs::Mode;using K=scene::Kind;
    if(e.selected().empty()){
        const auto* p=jobs::pointsOf(j);auto rule=[&](jobs::Rule x)->const jobs::Restriction*{for(auto& y:j.restrictions)if(y.rule==x)return &y;return nullptr;};
        r.choice("Played as","mode",j.has(M::Hostile)?jobs::shoots(j)?"shoot":"hostile":j.modes.front()==M::Race?"race":"convoy",{{"convoy","A convoy"},{"race","A race"},{"hostile","A hostile race"},{"shoot","A shoot-out"}},"A convoy works together. In a race everyone is for himself; hostile lets them shove each other, and in a shoot-out they shoot each other.");
        const bool hunts=p&&!p->chase.empty();
        if(e.managed()){
            {std::vector<std::pair<std::string,std::string>> v{{"off","No"}};for(auto& w:chase::Ways)v.push_back({w.id,w.title});const auto* w=p?chase::find(p->chase):nullptr;r.choice("They catch each other","catch",w?w->id:"off",v,w?w->what:"Whoever starts it catches, the others run. Every second one is free counts.",hunts);}
            if(hunts){r.toggle("Hide and seek","hide",p->hide,"Nobody sees the names of the others, and whoever seeks waits in the dark until it begins.",p->hide);r.number("Head start","lead",int(p->lead),0,int(chase::LeadMax)," s","So long before whoever catches may go.",p->lead>=30?10:5);}
            if(!hunts)r.number("Points to win","points",p?int(p->cases):0,0,1000,"","Zones, checkpoints, enemies and bosses give points. 0: no points.",p&&p->cases>=500?100:p&&p->cases>=100?50:10);
            if(!hunts)r.v.back().look.value=p?std::to_string(p->cases):"Off";
            if(p&&!hunts)r.choice("Teams","teams",p->factions?"server":std::to_string(p->sides),{{"0","None"},{"2","Two"},{"3","Three"},{"4","Four"},{"server","The sides of the server"}},p->factions?"Everyone plays for the side they are on: blue is Bridges, orange the MULEs, green The Drowned. Whoever is on none is dealt out.":"Sides are dealt out when it starts, and a side's points count together.");
            if(p&&!hunts){r.number("Crates to steal","crate",int(p->crate),0,int(raid::PointsMost)," points","Each side has one in its base. Whoever brings home another side's has the points. On foot only.",p->crate>=100?50:25,p->crate>0);if(!p->crate)r.v.back().look.value="None";}
            if(p&&!hunts){r.number("Knocked out for","back",int(p->back),0,60," s","Who is beaten stands at the start again after this long. 0: the game's own way back, about two minutes.",p->back>=20?10:p->back>=10?5:2);if(!p->back)r.v.back().look.value="The Seam";}}
        const auto* t=rule(jobs::Rule::TimeLimit);const int minutes=p?int(p->seconds/60):t?int(t->seconds/60):0;
        r.number("Time limit","minutes",minutes,0,120," min",p?"When it is over, the most points win.":"When it is over, the job is failed.",minutes>=30?10:minutes>=10?5:1);if(!minutes)r.v.back().look.value="None";
        r.number("Players","players",int(j.teamMax),1,32,"","How many can play it together.",1);
        if(const int given=int(jobs::givenOf(j));e.managed()&&(given||!p)){   // cargo of one's own: for whoever plays it to bring to the delivery point
            r.number("Everyone begins with","give",given,0,std::max(given,int(jobs::GiveEach)),given==1?" crate":" crates",given&&!j.finish?"There is no delivery point yet. Place one, and everyone has to bring theirs there.":"On their backs, each their own, and each has to bring theirs to the delivery point. What does not fit lies beside them.",1,given>0);if(!given)r.v.back().look.value="Nothing";
            if(given){std::vector<std::pair<std::string,std::string>> v;for(auto& k:cargokinds::Kinds)if(!k.own())v.push_back({k.name,k.title});const bool several=j.start.give.size()>1;
                r.choice("Which crates","giveof",j.start.give[0].item,v,"Small ones for whoever has to run, large ones for a slow, careful way.");if(several)r.v.back().look.value="Several kinds";}}
        {bool brings=false;for(auto& s:j.stages)for(auto& o:s.objectives)brings|=o.kind==jobs::ObjectiveKind::Deliver;const int care=int(jobs::careOf(j));
         if(brings){r.choice("Handle with care","care",std::to_string(care),{{"0","Off"},{"50","Half of it unharmed"},{"75","Three quarters unharmed"},{"90","Hardly a scratch"}},"A crate that is damaged more than this does not count. Falls, water and shots harm what is in it.",care>0);if(care&&care!=50&&care!=75&&care!=90)r.v.back().look.value=std::to_string(care)+" %";}}
        r.toggle("Vehicles","vehicles",!rule(jobs::Rule::NoVehicles),"Off: on foot only.");r.toggle("Dying is allowed","deaths",!rule(jobs::Rule::NoDeath),"Off: who dies is out.");r.toggle("Fast travel","travel",!rule(jobs::Rule::NoFastTravel),"Off: no jumping there with Fragile.");
        if(const unsigned crystals=jobs::crystalsOf(j);crystals&&e.managed()&&!p){   // how many of them, and of which colour where there are several
            std::string tint=pickkinds::Any;const auto want=scenejob::toCollect(j,&tint);const unsigned all=jobs::crystalsOf(j,tint);bool back=false;for(auto& o:j.objects)back|=!o.tint.empty()&&o.back&&(tint==pickkinds::Any||o.tint==tint);
            const int now=!want?0:*want?int(*want):int(all),most=back?int(std::max(all*5,now>0?unsigned(now):0u)):int(all);r.number("Crystals to collect","collect",now,0,most,"","The job is done only once so many are collected. 0: none has to be.",most>=100?10:most>=30?5:1,want&&*want>0);
            r.v.back().look.value=!want?"None":*want?std::to_string(*want)+" of "+std::to_string(all):"All "+std::to_string(all);
            std::vector<std::pair<std::string,std::string>> v{{pickkinds::Any,"Any colour"}};for(auto& t:pickkinds::Tints)if(jobs::crystalsOf(j,t.id))v.push_back({t.id,t.title});if(want&&v.size()>2)r.choice("Of which colour","collectof",tint,v,"The others are there all the same: for points, or to open something.",tint!=pickkinds::Any);}
        if(e.managed()&&!p){int m=0;for(auto& o:j.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Survive)m=int(o.seconds/60);r.number("Stay alive for","survive",m,0,60," min","The job is done only after this long.",m>=10?5:1);if(!m)r.v.back().look.value="Off";}
        // Rising tar, and who is left at the end.
        const auto& z=j.tar;const std::string way=!z.on?"0":z.spread?"spreads":z.ground?"ground":"rises";
        r.choice("Tar","tar",way,{{"0","None"},{"ground","The ground is tar"},{"rises","It rises"},{"spreads","It comes after you"}},way=="0"?"Turns the land to tar while they play. Whoever it has for a moment is out.":way=="ground"?"All bare ground. Rocks, buildings and whatever you place are safe.":way=="rises"?"Higher and higher. Whoever has it over their head is out.":"From the start over the land, faster than you can walk if you like.",z.on);
        if(z.on){if(z.spread)r.number("It comes","tarspread",int(z.spread),int(jobs::TarSpreadMin),int(jobs::TarSpreadMax)," m/min","100 is a slow walk, 300 a run, 1000 a truck at 60 km/h.",z.spread>=1000?200:z.spread>=300?50:z.spread>=100?20:10);
            else{r.number("It rises","tarrise",int(z.rise),z.ground?0:1,int(jobs::TarRiseMax)," m/min",z.ground?"Over the ground it lies on, so that no rock is safe for long.":"Ten metres a minute is a walk uphill.",z.rise>=60?20:z.rise>=20?5:z.rise>=10?2:1);if(!z.rise)r.v.back().look.value="No";}
            r.number("It waits","tarwait",int(z.wait),0,600," s","So long after the start it comes.",z.wait>=60?30:10);if(!z.wait)r.v.back().look.value="At once";
            if(z.rise)r.number("It begins","tarfrom",z.from,-200,500," m",z.from<0?"So far under the start.":"So far over the start.",std::abs(z.from)>=50?25:std::abs(z.from)>=10?5:1);}
        if(e.managed()&&!p){bool on=false;for(auto& o:j.stages[0].objectives)on|=o.kind==jobs::ObjectiveKind::Outlast;r.toggle("Last one standing","outlast",on,"The race is over when only one is left, and that one has won.",on);}
        r.toggle("Undisturbed","calm",j.calm,"MULEs and others who live out there take no notice of whoever plays. Enemies you place do, and so do BTs.",j.calm);
        {const int m=int(j.falls);r.number("Back after a fall of","falls",m,0,int(returns::FallsMax)," m","Whoever drops further than this stands at the last checkpoint again, unhurt. For courses high up.",m>=20?10:m>=10?5:1,m>0);if(!m){r.v.back().look.value="Never";r.v.back().more="set falls 5";}else if(m<=int(returns::FallsMin))r.v.back().less="set falls 0";}
        // What everyone can do in it.
        {const auto& w=j.powers;const int m=int(w.leap);r.number("Leaps","leap",m,0,int(forcekinds::LeapMax)," m","Hold the jump button, and you leap as far as this. Nobody is hurt by a fall.",m>=300?100:m>=100?20:m?10:80,m>0);if(!m)r.v.back().look.value="Off";else if(m==80)r.v.back().less="set leap 0";
         if(m)r.number("Leaps in the air","again",int(w.again),0,int(forcekinds::AgainMax),"","How many more before you have to land.",1,w.again>0);
         r.toggle("Gliding","glide",w.glide,"Hold the jump button on the way down.",w.glide);
         {const int s=int(w.strand);r.number("Strand","strand",s,0,int(forcekinds::StrandMax)," m","A strand to whatever you look at: it pulls you there, and from something overhead you swing.",s>=100?20:s?10:int(forcekinds::StrandDefault),s>0);if(!s)r.v.back().look.value="Off";else if(s==int(forcekinds::StrandDefault))r.v.back().less="set strand 0";}
         {const int s=int(w.shove);r.number("Shoving","shove",s,0,int(forcekinds::ShoveMax)," m","Everyone can throw whoever stands before them this far. It hurts nobody.",s>=30?10:s>=10?5:s?1:int(forcekinds::ShoveDefault),s>0);if(!s)r.v.back().look.value="Off";else if(s==int(forcekinds::ShoveDefault))r.v.back().less="set shove 0";}
         r.choice("Shared pain","pain",w.pain?w.pain<75?"50":"100":"0",{{"0","Off"},{"50","Half of it"},{"100","All of it"}},"When one of you is hurt, all of you are. It never kills anybody.",w.pain>0);
         {const int s=int(w.tied);r.number("Tied together","tied",s,0,int(forcekinds::TiedMax)," m","Everyone is on one rope, this far from one to the next. Whoever falls hangs from it and climbs back up.",s>=30?10:s?5:int(forcekinds::TiedDefault),s>0);if(!s)r.v.back().look.value="Off";else if(s<=int(forcekinds::TiedMin))r.v.back().less="set tied 0";}
         const auto near=[](unsigned v,std::initializer_list<unsigned> all){unsigned best=*all.begin();for(unsigned x:all)if(std::abs(int(x)-int(v))<std::abs(int(best)-int(v)))best=x;return std::to_string(best);};
         r.choice("Everyone's size","body",near(w.size,{35,60,100,200,400}),{{"35","Tiny"},{"60","Small"},{"100","As they are"},{"200","Large"},{"400","Giants"}},w.size<100?"Harder to see, and harder to hit.":w.size>100?"Steps as long as their legs, and a view from up there.":"Their bodies and all they carry.",w.size!=100);
         r.choice("One of them is a giant","giant",w.giant?near(w.giant,{300,500,800}):"0",{{"0","Nobody"},{"300","Three times"},{"500","Five times"},{"800","Eight times"}},"Whoever starts the job. Anyone under the giant's feet is thrown, and loses blood.",w.giant>0);}
        if(!known().empty()||scenejob::songAt(j,"")){const unsigned now=scenejob::songAt(j,"");std::vector<std::pair<std::string,std::string>> v{{"0","None"}};for(auto& x:known())v.push_back({std::to_string(x.id),x.title});
            r.choice("Song at the start","song",std::to_string(now),v,now?songName(now)+". Everyone hears it as the job begins.":"One of the game's own songs, for everyone as the job begins.",now>0);}
        lightRow(r,j,"");
        if(const auto cams=jobs::opening(j);!cams.empty()){Setting s;s.look.label="The opening";s.look.value="Show it";s.help="What whoever comes to the start for the first time sees: the cameras that are linked with nothing, one after the other.";s.more="film";r.v.push_back(s);}
        // Who it is for, and when it opens: the parts of a quest line.
        {const int s=factions::index(j.faction);std::vector<std::pair<std::string,std::string>> v{{"none","Everyone"}};for(auto& f:factions::Sides)v.push_back({f.id,f.name});
         r.choice("Who it is for","faction",s<0?"none":j.faction,v,s<0?"Everyone, or only those who play for one side: Bridges, MULEs or The Drowned.":"Only they can start it. Others can come along with them.",s>=0);}
        {std::vector<std::pair<std::string,std::string>> v{{"none","Nothing"}};bool there=j.after.empty();for(auto& x:ofHis())if(x.first!=j.id){v.push_back(x);there|=x.first==j.after;}
         if(!there)v.push_back({j.after,"Another job"});if(v.size()>1)r.choice("Comes after","opensafter",j.after.empty()?"none":j.after,v,j.after.empty()?"One of the jobs you published here. This one opens for whoever finished it: that is how a quest line is made.":"It opens for whoever finished that one, and is offered to them next.",!j.after.empty());}
        r.toggle("Unhurt while you try it","unhurt",e.dryUnhurt(),"Only when you try it from here. For the others, and for you once it is published, everything hurts.");
        // Everything as it will be: only where something would come that is not there already.
        {const auto shown=e.shownNow();unsigned all=0;for(auto& o:j.objects)all+=(!o.fixed()&&!jobs::spawnBoss(o.spawn))||!o.cargo.empty()||!o.vehicle.empty();
         if(all||!shown.empty()){r.toggle("Show it as it will be","shown",e.showsAll()||!shown.empty(),"Enemies stand there asleep while you build, cargo and vehicles too. Bosses, BTs and guns come only when it is played.");
            if(!e.showsAll()&&!shown.empty()){r.v.back().look.label="Shown now";r.v.back().look.value=std::to_string(shown.size())+(shown.size()==1?" group":" groups");r.v.back().help="Off takes away what you had shown.";}}}
        // What there is room for.
        const unsigned c=jobs::ownCargo(j),v=jobs::vehiclesOf(j),w=jobs::weatherOf(j);unsigned groups=0,bodies=0;for(auto& o:j.objects)if(!o.fixed()){++groups;bodies+=std::max(1u,o.spawn.count);}
        // People and MULEs share the game's 288 places for weapons and 256 for actors: what does not fit waits until others are gone.
        unsigned armed=0;for(auto& o:j.objects)if(!o.fixed())if(const auto* k=spawnkinds::find(o.spawn.spawn);k&&(k->family==spawnkinds::Family::Mule||k->family==spawnkinds::Family::Human))armed+=std::max(1u,o.spawn.count);
        if(armed){Setting s;s.look.label="Armed enemies";s.look.value=std::to_string(armed)+" of about "+std::to_string(ArmedAtOnce);s.look.part=std::min(1.f,float(armed)/float(ArmedAtOnce));s.look.changed=armed>ArmedAtOnce;
            s.help=armed>ArmedAtOnce?"More than the game can hold at once. Those too many wait until others are beaten.":"How many people and MULEs the game can hold at once, with some room for its own camps.";r.v.push_back(s);}
        Setting room;room.look.label="In it now";room.look.value=std::to_string(j.objects.size()+j.checkpoints.size()+j.areas.size())+" things";
        room.help=std::to_string(bodies)+" enemies in "+std::to_string(groups)+" groups, cargo "+std::to_string(c)+" of "+std::to_string(jobs::CasesMax)+", vehicles "+std::to_string(v)+" of "+std::to_string(vehiclekinds::Most)+", weather "+std::to_string(w)+" of "+std::to_string(skykinds::Most)+", zones "+std::to_string(j.areas.size())+" of "+std::to_string(jobs::AreasMax)+".";r.v.push_back(room);
        return r.v;}
    const auto things=e.things();const scene::Object* o=nullptr;for(auto& x:things)if(x.id==e.selected().front())o=&x;
    if(!o)return r.v;
    auto size=[&](const char* label,int lo,int hi,const char* help){if(o->corners.empty())r.number(label,"size",int(std::lround(o->radius)),lo,hi," m",help);};
    auto facing=[&](const char* help){const int y=int(std::lround(o->yaw))%360;r.number("Facing","yaw",y,0,345,"\xc2\xb0",help,15);
        r.v.back().less="set yaw "+std::to_string((y+345)%360);r.v.back().more="set yaw "+std::to_string((y+15)%360);};
    // The songs by their artist, one after the other, none before the first.
    auto song=[&](const std::string& source,const char* help){const unsigned now=scenejob::songAt(j,source);if(known().empty()&&!now)return;
        std::vector<std::pair<std::string,std::string>> v{{"0","None"}};for(auto& x:known())v.push_back({std::to_string(x.id),x.title});
        bool listed=!now;for(auto& x:known())listed|=x.id==now;if(!listed)v.push_back({std::to_string(now),songName(now)});
        r.choice("Song","song",std::to_string(now),v,now?songName(now)+". "+help:help,now>0);};
    // A row: how many first, whatever stands in it.
    auto inRow=[&]{const unsigned row=e.inRow();if(!row)return;if(scenerykinds::is(o->asset))r.number("In a row","row",int(row),1,60,"","Copies of it end to end, each on its own ground: a fence, a wall, a trench.",1,row>1);
        else if(row>1)r.number("In a row","row",int(row),2,60,"","As many as this from one end to the other, evenly apart.",1,true);};
    if(e.inRow()>1)inRow();
    // Several things: set out together.
    if(e.selected().size()>2){const auto now=e.arranged();r.choice("Set them out","arrange",now.first,{{"","As placed"},{"ring","In a circle"},{"line","In a line"},{"grid","In rows"}},"Around their middle, each on its own ground.",!now.first.empty());
        if(now.first.empty())r.v.back().less.clear();else if(now.first=="ring")r.v.back().less.clear();
        if(!now.first.empty())r.number("How far apart","apart",now.second,1,200," m","From one to the next.",now.second>=30?10:now.second>=10?2:1);}
    switch(o->kind){
    case K::Start:size("Size",2,50,"How near everyone has to stand to begin.");break;
    case K::Finish:size("Size",2,50,"How near the cargo has to come.");break;
    case K::Checkpoint:{const bool air=o->asset==scene::Gate;size("Size",2,50,air?"From its middle to its rim.":"How near counts as reached.");
        r.toggle("In the air","air",air,"A ring to fly or leap through, instead of a place on the ground.",air);
        if(air){auto metres=[](int dm){return std::to_string(dm/10)+" m";};const int up=o->lift;r.number("Height","lift",up,0,int(gate::UpMax)*10,"","How high its middle is over the ground.",up>=2000?200:up>=500?100:up>=100?50:10);r.v.back().look.value=metres(up);
            facing("Which way it is gone through. Either side counts.");r.number("Tilt","tilt",o->tilt,0,int(gate::TiltMax),"\xc2\xb0","How steeply the way through leads up. 90\xc2\xb0 lies flat: jump through it.",5,o->tilt!=0);}
        song(o->id,"It begins for each player who reaches this checkpoint.");lightRow(r,j,o->id);break;}
    case K::Area:{const bool tune=scenejob::songAt(j,o->id)>0;const char* begins="It begins for each player who walks in.";if(tune)song(o->id,begins);   // what it is there for comes first
        size("Size",2,500,"From its middle to its edge.");
        if(const unsigned side=scene::baseOf(o->asset)){r.choice("Whose it is","side",std::to_string(side),{{"1","Blue"},{"2","Orange"},{"3","Green"},{"4","Purple"}},"In a match with sides. Without sides everyone is dealt a base.");if(!tune)song(o->id,begins);lightRow(r,j,o->id);break;}
        r.toggle("Capture zone","capture",o->asset=="capture","Whoever holds it alone scores a point a second.");{const bool back=scenejob::sendsBack(j,o->id);r.toggle("Sends them back","sendsback",back,"Whoever gets in here stands at the last checkpoint again, unhurt: water, a hole, light nobody may touch.",back);}if(!tune)song(o->id,begins);lightRow(r,j,o->id);break;}
    case K::Weather:size("Size",int(skykinds::RadiusMin),int(skykinds::RadiusMax),"How far it reaches.");break;
    case K::Structure:if(const auto* k=scenerykinds::find(o->asset)){   // scenery: which one, then how it stands
            const auto& f=scenerykinds::familyOf(*k);const size_t at=scenerykinds::lookOf(*k);auto other=[&](size_t i){return "set look "+scenerykinds::asset(scenerykinds::Kinds[f.first+i%f.count]);};
            if(f.count>1){Setting s;s.look.label="Which one";s.look.value=std::to_string(at+1)+" of "+std::to_string(f.count);s.look.part=float(at)/float(f.count-1);s.less=other(at+f.count-1);s.more=other(at+1);
                s.help=scenerykinds::size(scenerykinds::grown(*k,scene::sizeOf(*o)))+(k->solid()?".":". It is only to look at: you walk through it.")+(k->file?"":" From the smallest to the largest.");r.v.push_back(s);}
            if(!k->solid()){const unsigned now=scene::sizeOf(*o),most=scenerykinds::sizeMost(*k);const auto big=scenerykinds::grown(*k,now);r.number("Size","scale",int(now),int(scenerykinds::SizeMin),int(most),"","From a toy to a tower. Nothing touches it, whatever its size.",now>=1000?100:now>=400?50:now>=100?20:5,now!=scenerykinds::SizeOwn);
                char b[40];const double m=big.h*.1;std::snprintf(b,sizeof b,m>=10?"%.0f m high":"%.1f m high",m);auto& look=r.v.back().look;look.value=b;look.part=float(std::log(double(now)/scenerykinds::SizeMin)/std::log(double(most)/scenerykinds::SizeMin));}
            facing("Which way it stands. The line on the ground shows its front.");
            auto metres=[](int dm){char b[24];std::snprintf(b,sizeof b,"%+.1f m",dm*.1);return dm?std::string(b):std::string("On the ground");};
            const int step=std::abs(o->lift)>=100?20:std::abs(o->lift)>=20?5:2;r.number("Height","lift",o->lift,scenerykinds::LiftMin,scenerykinds::LiftMax,"","Up in the air, or sunk into the ground.",step,o->lift!=0);r.v.back().look.value=metres(o->lift);r.v.back().look.part=std::min(1.f,.5f+float(o->lift)/400.f);
            r.number("Tilt","tilt",o->tilt,-scenerykinds::TiltMax,scenerykinds::TiltMax,"\xc2\xb0","Its front up or down: a road becomes a ramp, a wall a roof.",5,o->tilt!=0);
            {const bool lamp=lampkinds::lamp(*k);const auto i=o->options.find("shine");const std::string now=i==o->options.end()?"own":i->second;std::vector<std::pair<std::string,std::string>> v{{"own",lamp?lampkinds::own(*k).title:"Off"}};
             for(auto& c:lampkinds::Colours)if(!lamp||&c!=&lampkinds::own(*k))v.push_back({c.id,c.title});if(lamp)v.push_back({lampkinds::Off,"Off"});
             r.choice("Shines","shine",now=="own"||now==lampkinds::Off||lampkinds::colour(now)?now:"own",v,lamp?"In which colour. Lamps stand out at night: see the shelf Light.":"A light in the middle of it: a house is lit from within.",now!="own");}
            moveRows(r,j,*o);
            if(e.inRow()==1)inRow();
            break;}
        facing("Which way it stands. The line on the ground shows its front.");break;
    case K::Person:if(const auto* p=jobs::personOf(j,o->id)){
        const auto words=[&](const std::string& label,const std::string& field,const std::string& now,const std::string& help){Setting s;s.look.label=label;s.look.value=now.empty()?"Write it":now;s.look.changed=!now.empty();s.help=now.empty()?help:now;s.write=field;r.v.push_back(s);};
        if(const auto* f=personkinds::folk(p->person)){const auto l=personkinds::bodies(*f);size_t at=0;for(size_t i=0;i<l.size();++i)if(l[i]==p->person)at=i;
            if(l.size()>1){Setting s;s.look.label="Which one";s.look.value=std::to_string(at+1)+" of "+std::to_string(l.size());s.look.part=float(at)/float(l.size()-1);s.less="set look "+l[(at+l.size()-1)%l.size()];s.more="set look "+l[(at+1)%l.size()];s.help="Another face, or other clothes.";r.v.push_back(s);}}
        {const auto& now=personkinds::Poses[std::max(0,personkinds::pose(p->pose))];std::vector<std::pair<std::string,std::string>> v;for(auto& x:personkinds::Poses)v.push_back({x.id,x.title});r.choice("Pose","pose",now.id,v,now.what,!p->pose.empty());}
        facing("Which way they face.");r.toggle("Turns to you","looks",p->looks,"Their head follows whoever comes near.");
        {char b[24];std::snprintf(b,sizeof b,"%+.1f m",o->lift*.1);r.number("Height","lift",o->lift,scenerykinds::LiftMin,scenerykinds::LiftMax,"","Up on a crate or a wall.",std::abs(o->lift)>=20?5:1,o->lift!=0);r.v.back().look.value=o->lift?b:"On the ground";r.v.back().look.part=std::min(1.f,.5f+float(o->lift)*.004f);}
        {std::vector<std::pair<std::string,std::string>> v{{"own","No"}};for(auto& c:lampkinds::Colours)v.push_back({c.id,c.title});r.choice("Carries a light","shine",lampkinds::colour(p->shine)?p->shine:"own",v,"They are seen at night, and light the way for whoever goes with them.",!p->shine.empty());}
        const auto& t=p->talk;
        // Whether they walk, how, from when on, and where they have to get.
        {const auto& g=p->walks;std::vector<std::pair<std::string,std::string>> v{{"no","Stays here"}};for(auto& x:walkkinds::Kinds)if(t.any()||std::string(x.id)!="along")v.push_back({x.id,x.title});const int k=walkkinds::kind(g.as);
         r.choice("Walks","walks",g.any()?g.as:"no",v,k<0?t.any()?"They can walk about, walk a route, or come along with you.":"They can walk about, or walk a route. With something to say they can come along with you too.":walkkinds::Kinds[k].what,g.any());
         if(g.as=="about")r.number("How far","within",int(g.within),int(walkkinds::WithinMin),int(walkkinds::WithinMax)," m","No further than this from their place.",g.within>=20?5:2,g.within!=walkkinds::WithinDefault);
         if(g.any()&&g.as!="along"){std::vector<std::pair<std::string,std::string>> q;for(auto& x:walkkinds::Paces)q.push_back({x.id,x.title});r.choice("How quick","pace",g.pace,q,"As somebody on a stroll, as somebody who is late, or as somebody who runs for it.",g.pace!="walk");}
         if(g.as=="route"){std::string mode="loop";for(auto& x:j.paths)if(x.id==g.path)mode=jobs::pathModeName(x.mode);r.choice("At the end of it","route",mode,{{"loop","Round again"},{"pingpong","Back the same way"},{"once","Stays there"}},"What they do when they have walked the whole route.",mode!="loop");
             r.number("Rests there","rest",int(g.wait),0,int(walkkinds::WaitMax)," s","At each end of it, in the pose they have.",g.wait>=60?30:g.wait>=20?10:5,g.wait>0);if(!g.wait)r.v.back().look.value="Not at all";}
         if(g.any()&&t.any()){std::vector<std::pair<std::string,std::string>> q;if(g.as!="along")q.push_back({"-1","At the start"});q.push_back({"0","Once they were heard out"});for(size_t i=0;i<t.answers.size();++i)q.push_back({std::to_string(i+1),t.answers[i]});
             r.choice("Sets out","setsout",g.told||g.as=="along"?std::to_string(g.answer):"-1",q,g.as=="along"?"With this they come along, with whoever said it. Later the same key tells them to wait, or to come on.":"When they begin to walk: from the start of the job, or once somebody has talked to them.",g.told||g.answer);}
         if(g.as=="route"&&g.told)r.toggle("Waits for you","guides",g.guides,"They stop when whoever sent them falls behind, and hurry when that one runs close behind them.",g.guides);
         if(g.any()&&j.modes.front()!=M::Hostile&&!jobs::pointsOf(j)&&(j.finish||!j.checkpoints.empty())){std::vector<std::pair<std::string,std::string>> q{{"none","Nowhere"}};if(j.finish)q.push_back({"finish","The delivery point"});for(size_t i=0;i<j.checkpoints.size()&&i<24;++i)q.push_back({j.checkpoints[i].id,j.checkpoints[i].name.empty()||j.checkpoints[i].name.rfind("CP ",0)==0?"Checkpoint "+std::to_string(i+1):j.checkpoints[i].name});
             const auto to=scenejob::mustGet(j,o->id);r.choice("Has to get to","bring",to.empty()?"none":to,q,"The job is done only once they are there.",!to.empty());}}
        for(size_t i=0;i<t.lines.size();++i)words(i?"Then":"Says","say"+std::to_string(i+1),t.lines[i],"");
        if(t.lines.size()<personkinds::LinesMax)words(t.lines.empty()?"Says":"And then","say"+std::to_string(t.lines.size()+1),"","What they tell whoever talks to them, line by line.");
        words("Calls out","call",t.call,"Shown over their head to whoever comes near.");
        if(t.any()||p->walks.any()){if(t.any()){for(size_t i=0;i<t.answers.size();++i)words("Answer "+std::to_string(i+1),"answer"+std::to_string(i+1),t.answers[i],"");
            if(t.answers.size()<personkinds::AnswersMax)words(t.answers.empty()?"Asks for an answer":"Another answer","answer"+std::to_string(t.answers.size()+1),"","What one can say to their last line. Each answer can have its own consequence.");
            {std::vector<std::pair<std::string,std::string>> l{{"none","Nothing"}};for(auto& x:personkinds::Shelves)l.push_back({x.id,x.title});r.choice("Opens the list","opens",t.opens.empty()?"none":t.opens,l,"What there is to play here, on that page, once they were heard out; with answers, by the first of them.",!t.opens.empty());}
            if(e.managed()&&!jobs::pointsOf(j)){const bool must=scenejob::mustTalk(j,o->id);r.toggle("Has to be talked to","goal",must,"The job is done only once somebody has heard them out.",must);}}
            // What follows: when they were heard out, or from one answer.
            const std::string from=e.heeded(o->id);if(!t.answers.empty()||p->walks.any()){std::vector<std::pair<std::string,std::string>> v;if(t.any())v.push_back({"0","They were heard out"});for(size_t i=0;i<t.answers.size();++i)v.push_back({std::to_string(i+1),t.answers[i]});if(p->walks.any())v.push_back({std::to_string(scenejob::There),"They are there"});
                r.choice("When","heed",std::to_string(e.heed()),v,"The rows below, and whatever you link them with now, happen then.",e.heed()>0);}
            {const int how=scenejob::ending(j,from);r.choice("The job","ending",std::to_string(how),{{"0","Goes on"},{"1","Is done"},{"-1","Is lost"}},t.answers.empty()&&!p->walks.any()?"Once they were heard out. Link them with enemies or a gate for more to happen.":"With that.",how!=0);}
            const bool there=e.heed()==scenejob::There;words("Shows a message","then",scenejob::messageOf(j,from),there?"To everybody.":"To whoever talked to them.");song(from,there?"It begins for everybody.":"It begins for whoever talked to them.");lightRow(r,j,from);}}
        break;
    case K::Pick:{const auto* k=pickkinds::find(o->asset);if(!k)break;const auto get=[&](const char* n,int none){const auto i=o->options.find(n);return i==o->options.end()?none:std::atoi(i->second.c_str());};const bool crystal=k->id==pickkinds::Id::Crystal;
        std::vector<std::pair<std::string,std::string>> all;for(auto& x:pickkinds::Kinds)all.push_back({x.name,x.title});r.choice("What it is","look",o->asset,all,k->what);
        const auto ti=o->options.find("tint");const std::string tint=ti==o->options.end()?pickkinds::Tints[0].id:ti->second;
        if(crystal){std::vector<std::pair<std::string,std::string>> v;for(auto& t:pickkinds::Tints)v.push_back({t.id,t.title});r.choice("Colour","tint",tint,v,"Those of one colour belong together: there "+std::string(jobs::crystalsOf(j,tint)==1?"is ":"are ")+std::to_string(jobs::crystalsOf(j,tint))+" of this one.",tint!=pickkinds::Tints[0].id);
            if(jobs::pointsOf(j)){const int n=get("worth",int(pickkinds::WorthDefault));r.number("Worth","worth",n,int(pickkinds::WorthMin),int(pickkinds::WorthMax)," points","For whoever collects it.",n>=50?10:n>=5?5:1,n!=int(pickkinds::WorthDefault));}}
        {const int n=get("returns",int(k->back));r.number("Comes back after","returns",n,0,int(pickkinds::BackMax)," s",n?"So long after somebody took it, it is there again.":"It is there once.",n>=120?60:n>=60?15:5,n!=int(k->back));if(!n)r.v.back().look.value="Never";}
        {char b[24];std::snprintf(b,sizeof b,"%.1f m",o->lift*.1);const int step=o->lift>=200?50:o->lift>=50?10:o->lift>=20?5:3;r.number("Height","lift",o->lift,0,pickkinds::LiftMax,"","How high it floats over the ground. Up there it is for whoever leaps, climbs or flies.",step,o->lift!=pickkinds::LiftDefault);r.v.back().look.value=b;r.v.back().look.part=std::min(1.f,float(o->lift)/200.f);}
        if(!crystal&&j.modes.front()!=M::Coop&&!jobs::pointsOf(j))r.toggle("Only for whoever is first","first",get("first",0)==1,"In a race everybody has their own. On: one for all of them.",get("first",0)==1);
        // What follows: once those of its colour are collected, or as soon as somebody takes it.
        const unsigned of=crystal?jobs::crystalsOf(j,tint):1;bool follows=!scenejob::messageOf(j,o->id).empty()||scenejob::songAt(j,o->id)||!scenejob::lightAt(j,o->id).empty()||scenejob::ending(j,o->id);for(auto& x:j.objects)follows|=scenejob::brings(j,o->id,x.id);
        if(of>1&&follows){const unsigned n=scenejob::enoughOf(j,tint);std::vector<std::pair<std::string,std::string>> v{{"0","All "+std::to_string(of)}};for(unsigned x:{1u,of/2,of-1})if(x&&x<of&&std::none_of(v.begin(),v.end(),[&](auto& q){return q.first==std::to_string(x);}))v.push_back({std::to_string(x),std::to_string(x)+" of them"});
            if(n&&std::none_of(v.begin(),v.end(),[&](auto& q){return q.first==std::to_string(n);}))v.push_back({std::to_string(n),std::to_string(n)+" of them"});r.choice("Collected","enough",std::to_string(n),v,"How many of this colour are enough for what follows.",n>0);}
        {const int how=scenejob::ending(j,o->id);r.choice("Then the job","ending",std::to_string(how),{{"0","Goes on"},{"1","Is done"},{"-1","Is lost"}},of>1?"Once those of this colour are collected. Link one of them with enemies, a gate or a camera for more to happen.":"Once somebody has it. Link it with enemies, a gate or a camera for more to happen.",how!=0);}
        {Setting q;q.look.label="Shows a message";const auto t=scenejob::messageOf(j,o->id);q.look.value=t.empty()?"Write it":t;q.look.changed=!t.empty();q.help=t.empty()?"To everybody, as it happens.":t;q.write="then";r.v.push_back(q);}
        song(o->id,"It begins as it happens.");lightRow(r,j,o->id);break;}
    case K::Sign:{const auto g=scenejob::signOf(*o);const bool arrow=g.look==signkinds::Look::Arrow;
        {Setting s;s.look.label="It says";s.look.value=g.text;s.help="Up to three lines: a | begins a new one.";s.write="words";r.v.push_back(s);}
        {const auto& now=signkinds::Looks[size_t(g.look)];std::vector<std::pair<std::string,std::string>> v;for(auto& x:signkinds::Looks)v.push_back({x.id,x.title});r.choice("Looks like","look",now.id,v,now.what,g.look!=signkinds::Look::Light);}
        {std::vector<std::pair<std::string,std::string>> v;for(auto& t:signkinds::Tints)v.push_back({t.id,t.title});r.choice("Colour","tint",signkinds::Tints[g.tint].id,v,"What its letters shine in.",g.tint!=0);}
        const auto metres=[](double m){char b[24];std::snprintf(b,sizeof b,m>=10?"%.0f m":"%.1f m",m);return std::string(b);};
        r.number("Letters","letters",int(g.size),int(signkinds::SizeMin),int(signkinds::SizeMax),"","How high each letter is. Large ones are read from far away.",g.size>=40?10:g.size>=20?5:g.size>=10?2:1,g.size!=signkinds::SizeDefault);r.v.back().look.value=metres(g.size*.1);r.v.back().look.part=float(std::log(double(g.size))/std::log(double(signkinds::SizeMax)));
        r.number("Height","lift",o->lift,0,signkinds::LiftMax,"","How high over the ground it hangs.",o->lift>=500?100:o->lift>=200?50:o->lift>=50?10:5,o->lift!=signkinds::LiftDefault);r.v.back().look.value=metres(o->lift*.1);r.v.back().look.part=std::min(1.f,float(o->lift)/300.f);
        if(arrow)facing("Which way it points.");
        else{r.toggle("Stands still","stands",!g.turns,"On: it stands as you placed it, like a board on a wall. Off: it turns to whoever reads it.",!g.turns);if(!g.turns)facing("Which way its front looks.");}
        break;}
    case K::Camera:{const auto get=[&](const char* k){const auto i=o->options.find(k);return i==o->options.end()?std::string():i->second;};
        {Setting s;s.look.label="Show it";s.look.value="Now";s.help="What everybody will see. Any key ends it.";s.more="film";r.v.push_back(s);}
        {Setting s;s.look.label="Words";const auto t=get("words");s.look.value=t.empty()?"Write it":t;s.look.changed=!t.empty();s.help=t.empty()?"Shown under the picture.":t;s.write="words";r.v.push_back(s);}
        r.number("How long","seconds",std::max(int(shotkinds::SecondsMin),std::atoi(get("seconds").c_str())),int(shotkinds::SecondsMin),int(shotkinds::SecondsMax)," s","So many seconds. Several cameras linked with one thing are shown one after the other.",1);
        {const auto& now=shotkinds::Moves[std::max(0,shotkinds::move(get("glides")))];std::vector<std::pair<std::string,std::string>> v;for(auto& x:shotkinds::Moves)v.push_back({x.id,x.title});r.choice("How it moves","glides",now.id,v,now.what,std::string(now.id)!="nearer");}
        {const auto& now=shotkinds::Lenses[std::max(0,shotkinds::lens(get("lens")))];std::vector<std::pair<std::string,std::string>> v;for(auto& x:shotkinds::Lenses)v.push_back({x.id,x.title});r.choice("Lens","lens",now.id,v,now.what,std::string(now.id)!="normal");}
        {Setting s;s.look.label="From here instead";s.look.value="Take it";s.help="It stands where you are now, and sees what you see.";s.more="view";r.v.push_back(s);}
        {std::string by;for(auto& l:scenejob::links(j))if(l.second==o->id)by=l.first;Setting s;s.look.label="When";s.look.value=by.empty()?"At the start":"When it is told";s.help=by.empty()?"Whoever comes to the start of this job for the first time sees it. Link it with an area, a checkpoint, enemies or a person, and it is shown then.":"Once, to whoever sets it off. Not while they drive.";r.v.push_back(s);}
        facing("Which way it looks.");r.number("Up or down","tilt",o->tilt,-shotkinds::TiltMax,shotkinds::TiltMax,"\xc2\xb0","How far up it looks.",5,o->tilt!=0);
        break;}
    case K::Vehicle:{facing("Which way it is parked.");
        auto has=[&](const char* n,int d){const auto i=o->options.find(n);return i==o->options.end()?d:std::atoi(i->second.c_str());};
        const int jets=has("jets",0),wheels=has("wheels",int(forcekinds::WheelsOwn));
        r.number("Jets","jets",jets,0,int(forcekinds::JetsMax),"","How hard they push while the booster is held. The push ends at 1,600 km/h.",jets>=40?10:jets>=5?5:jets?1:int(forcekinds::JetsDefault),jets>0);r.v.back().look.value=jets?std::to_string(jets):"None";if(jets==int(forcekinds::JetsDefault))r.v.back().less="set jets 0";
        r.toggle("Wings","wings",has("wings",0)>0,"They fold out at a press. Fast enough, it flies.",has("wings",0)>0);
        r.toggle("Hovers","hover",has("hover",0)>0,"On a cushion of air: over rocks, rivers and snow.",has("hover",0)>0);
        if(has("wings",0)+has("hover",0)+(wheels!=int(forcekinds::WheelsOwn))>1||has("changes",0))r.toggle("Changes shape","changes",has("changes",0)>0,"One at a time: M goes from the road to giant wheels, to the cushion, to the wings.",has("changes",0)>0);
        {const int n=has("train",0);r.number("Wagons","train",n,0,int(forcekinds::TrainMost),"","A train floats along behind it. Too fast into a bend, and the last ones are gone.",n>=10?5:1,n>0);if(!n)r.v.back().look.value="None";}
        r.number("Wheels","wheels",wheels,int(forcekinds::WheelsMin),int(forcekinds::WheelsMax),"","How large they are. From twice their size on it climbs what stops every truck.",wheels>=30?10:wheels>=10?5:1,wheels!=int(forcekinds::WheelsOwn));{char b[24];std::snprintf(b,sizeof b,"x %.1f",wheels*.1);r.v.back().look.value=wheels==int(forcekinds::WheelsOwn)?"Its own":std::string(b);}
        break;}
    case K::Force:{const auto* f=forcekinds::find(o->asset);if(!f)break;
        if(f->id==forcekinds::Id::Portal){   // which one it leads to, by their names or in the order they were placed
            const auto to=o->options.find("leads"),q=o->options.find("strength");std::vector<std::pair<std::string,std::string>> v{{"none","Nowhere"}};unsigned n=0;std::string own;const std::string now=to==o->options.end()?"none":to->second;
            for(auto& x:j.objects)if(x.force==f->name){++n;const std::string name=x.name.empty()?"Portal "+std::to_string(n):x.name;if(x.id==o->id)own=name;else v.push_back({x.id,name});}
            r.choice("Leads to","leads",now,v,v.size()<2?"Place a second one: they lead to each other. Alone in a home, it leads to the hub.":now=="none"?"It is shut. Whoever comes out of it cannot go back.":"Whoever goes in here comes out there. That one can lead back, or somewhere else.",now!="none");
            size("Size",int(forcekinds::RadiusMin),int(forcekinds::PortalWide),"From its middle to its rim. A truck needs 4 m.");
            const int fast=q==o->options.end()?int(f->strength):std::atoi(q->second.c_str());r.number("Speed","strength",fast,int(f->low),int(f->high),"%","How fast they come out, of how fast they went in.",fast>=200?50:25,fast!=int(f->strength));
            facing("Which way its front looks. Who goes in at the front comes out at the other's front.");
            r.number("Tilt","tilt",o->tilt,-forcekinds::PortalTilt,forcekinds::PortalTilt,"\xc2\xb0","90\xc2\xb0 lies on the ground: fall in, and you are shot out of the other one.",15,o->tilt!=0);
            char b[24];std::snprintf(b,sizeof b,"%.1f m",o->lift*.1);r.number("Height","lift",o->lift,0,forcekinds::PortalHigh,"","How high its lower rim is over the ground.",o->lift>=200?50:o->lift>=50?10:5,o->lift>0);r.v.back().look.value=o->lift?b:"On the ground";break;}
        if(f->id!=forcekinds::Id::Cannon)size("Size",int(forcekinds::RadiusMin),int(forcekinds::RadiusMax),"How far it reaches from its middle.");
        const auto i=o->options.find("strength");const int now=i==o->options.end()?int(f->strength):std::atoi(i->second.c_str());using I=forcekinds::Id;
        if(f->id==I::Light||f->id==I::Heavy)r.number("Weight","strength",now,int(f->low),int(f->high),"%","What everyone weighs here. 100% is as usual, 17% as on the moon.",now>=200?50:now>=30?10:1);
        else if(forcekinds::steep(f->id))r.number("Throws","strength",now,int(f->low),int(f->high)," m","How far, over flat ground. The arc shows it.",now>=200?50:now>=50?10:5);
        else r.number("Strength","strength",now,int(f->low),int(f->high)," m/s","How fast it takes everyone along.",now>=20?5:1);
        if(f->aimed)facing(f->id==I::Pad?"Which way it throws.":f->id==I::Cannon?"Which way it points. Whoever is in it aims where they like.":"Which way the wind blows.");
        if(forcekinds::steep(f->id))r.number("Steepness","tilt",o->tilt,0,int(forcekinds::TiltMax),"\xc2\xb0","Flat and far, or straight up. 45\xc2\xb0 goes the furthest.",5);
        break;}
    case K::Cargo:{if(!cargokinds::own(o->asset))break;
        r.number("How many","count",int(o->count),1,int(cargokinds::CountMax),"","They lie around the place. Everyone finds their own: nobody takes yours.",1);
        const auto i=o->options.find("refill");const int back=i==o->options.end()?0:std::atoi(i->second.c_str());
        r.number("Comes back after","refill",back,0,int(cargokinds::BackMax)," s","Another one lies there so long after you took one.",back>=60?30:10,back>0);if(!back)r.v.back().look.value="Never";
        break;}
    case K::Patrol:{std::string mode="loop";for(auto& p:j.paths)if(o->id.rfind(p.id+".",0)==0)mode=jobs::pathModeName(p.mode);
        r.choice("At the end of it","route",mode,{{"loop","Round again"},{"pingpong","Back the same way"},{"once","Stays there"}},"What it does when it has walked the whole route.");break;}
    case K::Enemy:{
        const auto* k=spawnkinds::find(o->asset);if(!k)break;
        if(k->limit>1)r.number("How many","count",int(o->count),1,int(std::min<uint32_t>(k->limit,64)),"","They stand around the point.",1);
        size("Spread",0,int(std::min(500.0,double(spawnkinds::SpreadMax))),"How far apart they stand.");
        if(const auto f=o->options.find("formation");o->count>1&&f!=o->options.end()&&(f->second=="line"||f->second=="grid"))facing("Which way the group faces.");
        else if(turnable(*o))facing(trapopts::listed(trapopts::Walking,o->asset)?"Which way they stand until they have heard or seen something.":"Which way it points.");
        std::vector<std::pair<std::string,std::string>> does;for(auto& b:{std::make_pair(spawnkinds::Behaviour::Roam,"Wanders"),std::make_pair(spawnkinds::Behaviour::Hold,"Holds its post"),std::make_pair(spawnkinds::Behaviour::Toward,"Comes for you")})if(spawnkinds::allows(*k,b.first))does.push_back({spawnkinds::behaviourName(b.first),b.second});
        const auto mode=o->options.find("move.mode");const bool after=mode!=o->options.end()&&mode->second=="follow";
        if(scenejob::follows(o->asset))does.push_back({"follow","Comes for you"});
        if(does.size()>1)r.choice("What it does","behaviour",after?std::string("follow"):o->behaviour,does,after?"It knows where you are, and comes from wherever it is.":"Before it has seen you.");
        const jobs::Object* x=nullptr;for(auto& y:j.objects)if(y.id==o->id)x=&y;
        if(!x)break;
        const auto& has=x->spawn.options;
        if(!jobs::spawnBoss(x->spawn))r.toggle("Show it now","shown",e.shownNow().count(o->id)>0,"They stand there while you build, asleep. Nobody else sees them.",e.shownNow().count(o->id)>0);
        {const unsigned n=scenejob::picks(j,o->id);unsigned chosen=0;for(auto& id:e.selected())for(auto& y:j.objects)chosen+=y.id==id&&!y.fixed();
         if(n)r.toggle("Only one of "+std::to_string(n)+" comes","pick",true,"Another each time it is played. Off: they all come.",true);
         else if(chosen>1&&chosen<=jobs::ActionsMax)r.toggle("Only one of these comes","pick",false,"Of the "+std::to_string(chosen)+" chosen, another each time it is played.");}
        if(e.managed()&&!jobs::pointsOf(j)&&has.get("games")!="rival"){const bool must=scenejob::goals(j).count(o->id)>0;r.toggle("Has to be beaten","goal",must,"The job is done only once they are beaten.",must);}
        if(const auto c=scenejob::coming(j,o->id)){using C=scenejob::Comes;
            r.choice("It comes","comes",c->how==C::After?"after":c->how==C::Caught?"caught":c->how==C::Down?"down":"near",{{"near","When someone is near"},{"after","After a time"},{"caught","When BTs catch someone"},{"down","When someone goes down"}},"This brings it while nothing is linked with it. Whoever is caught or down meets it once they are up again.",c->how!=C::Near);
            if(c->how==C::After){const int s=int(c->seconds);r.number("After the start","after",s,10,3600,"","How long the run has been going when it comes.",s>=600?60:s>=120?30:10,true);r.v.back().look.value=clock(c->seconds);}}
        {unsigned of=0;const unsigned n=scenejob::after(j,o->id,&of);
         if(of>1)r.choice("Comes once","enough",std::to_string(n),[&]{std::vector<std::pair<std::string,std::string>> v{{"0","All are beaten"}};if(of>2)v.push_back({std::to_string((of+1)/2),std::to_string((of+1)/2)+" are beaten"});v.push_back({"1","One is beaten"});if(n&&n!=1&&n!=(of+1)/2)v.push_back({std::to_string(n),std::to_string(n)+" are beaten"});return v;}(),"Of the "+std::to_string(of)+" that come before it.",n>0);}
        {bool all=false;const unsigned n=scenejob::sources(j,o->id,&all);
         if(n>1)r.choice("It comes","together",all?"1":"0",{{"0","With each of them"},{"1","Once all have happened"}},"It is linked with "+std::to_string(n)+" things. Each of them brings it, or it waits until every one has happened.",all);}
        for(auto& q:Options){const auto* d=trapopts::find(q.name);
            if(!offered(q,o->asset,has,x->spawn.behaviour))continue;
            if(std::string(q.name)=="formation"&&o->count<2)continue;
            const bool set=has.has(q.name);const std::string value=has.get(q.name),key=std::string("opt.")+q.name;
            if(std::string(q.name)=="near"){std::vector<std::pair<std::string,std::string>> where{{"-","At its place"},{"0","Around whoever it is"}};bool known=value.empty()||value=="0";
                for(int m:{30,60,100,200}){where.push_back({std::to_string(m),std::to_string(m)+" m ahead of them"});known|=value==std::to_string(m);}
                if(!known)where.push_back({value,value+" m ahead of them"});
                r.choice(q.label,key,value.empty()?"-":value,where,q.help,set);continue;}
            if(std::string(q.name)=="games"){std::vector<std::pair<std::string,std::string>> who{{"-","Each their own"},{"all","The same ones"},{"nearest","Whoever is nearest"}};if(jobs::spawnBoss(x->spawn)&&j.has(jobs::Mode::Coop)&&!j.has(jobs::Mode::Race)&&!j.has(jobs::Mode::Hostile)&&value!="all")who.erase(who.begin()),who[0].first="-";   // everybody's by itself (jobs::everyones)
if(!j.has(jobs::Mode::Coop)&&value!="nearest")who.erase(std::remove_if(who.begin(),who.end(),[](const auto& w){return w.first=="nearest";}),who.end());   // (in a race nobody hears of the others')
if(j.has(jobs::Mode::Race)||j.has(jobs::Mode::Hostile)||value=="rival")who.push_back({"rival","Only the others"});r.choice(q.label,key,value.empty()?"-":value,who,q.help,set);continue;}
            if(d->type==trapopts::Type::Bool){r.toggle(q.label,key,value=="true",q.help,set,"true",d->def&&std::string(d->def)=="true"?"false":"-");continue;}
            if(d->type==trapopts::Type::Enum){std::vector<std::pair<std::string,std::string>> all;for(auto& n:trapopts::values(*d)){std::string t=n=="ring"?"In a circle":n=="line"?"Side by side":n=="grid"?"In rows":n=="scatter"?"Scattered":n=="sink"?"Sink":n=="spare"?"Stay up":n=="on"?"Yes":n=="off"?"No":n=="no"?"Its own mind":n=="ride"?"Who climbs on it":n=="boss"?"A player is it":n;t[0]=char(t[0]>='a'&&t[0]<='z'?t[0]-32:t[0]);all.push_back({n,t});}
                r.choice(q.label,key,value,all,q.help,set);continue;}
            const int lo=std::max(d->lo,q.step>1&&*q.off==0?q.step:d->lo),hi=std::min(d->hi,*q.unit==' '&&q.unit[1]=='%'?400:300);
            if(value.empty()){Setting s;s.look.label=q.label;s.look.value=*q.off?q.off:"As usual";s.help=q.help;s.look.part=0;s.more="set "+key+" "+std::to_string(q.first?q.first:100);r.v.push_back(s);continue;}
            r.number(q.label,key,std::atoi(value.c_str()),lo,hi,q.unit,q.help,q.step,set);
            if(*q.off&&std::atoi(value.c_str())<=q.first)r.v.back().less="set "+key+" -";}
        break;}
    }
    return r.v;
}
// ---- The picture ----
namespace { constexpr uint32_t Hues[]={rgb(0x6FE3C4),rgb(0xFF93B0),rgb(0xCBA4FF),rgb(0xFFB84D),rgb(0x8BE0FF),rgb(0xF6E27A)}; }   // of those who build along
std::vector<overlay::Vec3> Painter::rim(const std::string& id,const overlay::Vec3& at,double r,unsigned& budget,bool land){
    auto& c=rims_[id];const bool here=c.r==r&&c.x==at[0]&&c.y==at[1]&&c.z==at[2]&&!c.points.empty();
    if(here||!ground_)return c.points;
    // At most a few hundred looks at the ground a step: a large zone gets its edge a moment later, and is round and flat until then.
    const unsigned n=r<8?24:r<60?48:72;if(budget<n)return {};
    budget-=n;c={at[0],at[1],at[2],r,{}};double z=at[2];
    for(unsigned i=0;i<n;++i){const double a=i*6.283185307179586/n;const double x=at[0]+r*std::sin(a),y=at[1]+r*std::cos(a);z=land&&land_?land_(x,y,z):ground_(x,y,z);c.points.push_back({x,y,z+0.12});}
    return c.points;}
overlay::Scene Painter::paint(const View& v){
    overlay::Scene s;const auto& e=*v.editor;const auto& hand=*v.hand;const auto& d=e.draft();
    s.say=v.say;s.good=v.good;s.saidAt=v.saidAt;s.waiting=v.waiting;
    auto at=[](const jobs::Point& p){return overlay::Vec3{p.x,p.z,p.y};};   // y up to the game's z up
    const auto things=e.things();const auto& chosen=e.selected();unsigned budget=160;std::set<std::string> alive;
    auto ring=[&](const std::string& id,const overlay::Vec3& p,double r,uint32_t c,float w,float wall,bool strong,bool land=false){overlay::Ring g;g.at=p;g.radius=float(r);g.color=c;g.width=w;g.wall=wall;g.strong=strong;g.rim=rim(id,p,r,budget,land);alive.insert(id);s.rings.push_back(std::move(g));};
    overlay::Line way;way.color=Ice;way.width=3;way.flows=true;size_t cp=0;using K=scene::Kind;
    const bool crowd=chosen.size()>6,p_match=jobs::pointsOf(d)!=nullptr;
    if(crowd){double x=0,y=0,z=0,r=0;size_t n=0;auto isOne=[&](const scene::Object& o){return std::find(chosen.begin(),chosen.end(),o.id)!=chosen.end();};
        for(auto& o:things)if(isOne(o)){const auto p=at(o.at);x+=p[0];y+=p[1];z+=p[2];++n;}
        if(n){x/=double(n);y/=double(n);z/=double(n);for(auto& o:things)if(isOne(o))r=std::max(r,std::hypot(o.at.x-x,o.at.z-y)+double(o.radius));ring("chosen",{x,y,z},r+1.5,Chosen,4.f,0.f,true);}}
    // The portals: each pair has a colour of its own, and a light runs from the one that is chosen to where it leads.
    static const std::string Portal=forcekinds::of(forcekinds::Id::Portal).name;forceart::Doors doors;
    {std::vector<std::string> to;for(auto& o:things)if(o.asset==Portal){doors.all.push_back(forceart::door(o.id,at(o.at),double(o.radius),double(o.yaw),double(o.tilt),double(o.lift),100));const auto l=o.options.find("leads");to.push_back(l==o.options.end()?std::string():l->second);}forceart::link(doors,to);}
    const auto doorOf=[&](const std::string& id){for(size_t i=0;i<doors.all.size();++i)if(doors.all[i].id==id)return int(i);return -1;};
    const auto portal=[&](const scene::Object& o,uint32_t edge,float w,bool marked){const int i=doorOf(o.id);if(i<0)return;const auto& q=doors.all[size_t(i)];forceart::portal(s,q,marked?edge:doors.tints[size_t(i)],w);
        if(marked&&q.to>=0){overlay::Line l;l.color=(doors.tints[size_t(i)]&0xffffff)|0xC0000000;l.width=2.5f;l.flows=l.arrow=true;l.points={q.at,doors.all[size_t(q.to)].at};s.lines.push_back(std::move(l));}};
    for(auto& o:things){
        const bool on=std::find(chosen.begin(),chosen.end(),o.id)!=chosen.end(),aimed=v.aim.thing==o.id;const auto p=at(o.at);
        const auto* k=find(!o.asset.empty()?o.asset:o.kind==K::Start?"start":o.kind==K::Finish?"finish":o.kind==K::Checkpoint?"checkpoint":o.kind==K::Patrol?"patrol":"area");
        const std::string message=o.kind==K::Area?scenejob::messageOf(d,o.id):std::string();const unsigned song=o.kind==K::Area||o.kind==K::Checkpoint?scenejob::songAt(d,o.id):0;
        const std::string lit=o.kind==K::Area||o.kind==K::Checkpoint?scenejob::lightAt(d,o.id):std::string();const auto* lamp=lightkinds::find(lit);const bool lights=!lit.empty()&&!song&&o.kind==K::Area&&o.asset.empty()&&message.empty();   // an area that is there for its light
        uint32_t c=k?k->tint:White;if(song&&o.kind==K::Area&&message.empty()&&o.asset.empty())c=Leaf;if(lights)c=Gold;const uint16_t icon=!message.empty()?uint16_t(Message):song&&o.kind==K::Area&&o.asset.empty()?uint16_t(Note):lights?uint16_t(lamp?Moon:Sun):k?k->icon:uint16_t(Blank);if(o.kind==K::Start||o.kind==K::Finish)c=Leaf;
        int by=-1;if(!on)for(size_t i=0;i<v.builders.size()&&by<0;++i)if(std::find(v.builders[i].chosen.begin(),v.builders[i].chosen.end(),o.id)!=v.builders[i].chosen.end())by=int(i);   // someone else has it in his hand
        const uint32_t edge=on?Chosen:by>=0?Hues[size_t(by)%std::size(Hues)]:c;const float w=on||aimed?4.f:2.5f;
        // A piece of scenery shows itself: of it there is only its sign, until it is chosen, pointed at or in someone's hand.
        const bool one=on&&crowd&&!aimed&&o.id!=chosen.front();   // of many chosen: one ring around all of them says it
        const bool quiet=one||(!on&&!aimed&&by<0&&scenerykinds::is(o.asset)),air=o.asset==scene::Gate;
        if(o.kind==K::Camera){   // what it sees, as far as the picture is one: nothing of it for whoever looks through it now
            const double away=std::hypot(p[0]-v.eye[0],p[1]-v.eye[1],p[2]-v.eye[2]);if(away<1.5)continue;
            const auto i=o.options.find("lens");const double half=std::tan(([&]{const double a=i==o.options.end()?0:shotkinds::Lenses[std::max(0,shotkinds::lens(i->second))].across;return a>0?a:70.;}())*3.14159265358979/360),far=std::clamp(2/half,2.,5.),yaw=o.yaw*3.14159265358979/180,up=o.tilt*3.14159265358979/180;
            const overlay::Vec3 f{std::cos(up)*std::sin(yaw),std::cos(up)*std::cos(yaw),std::sin(up)},side{std::cos(yaw),-std::sin(yaw),0},top{-std::sin(up)*std::sin(yaw),-std::sin(up)*std::cos(yaw),std::cos(up)};std::array<overlay::Vec3,4> q;
            for(int n=0;n<4;++n)for(size_t x=0;x<3;++x)q[size_t(n)][x]=p[x]+f[x]*far+side[x]*half*far*(n==0||n==3?-1:1)+top[x]*half*far*.5625*(n<2?1:-1);
            for(auto& c4:q){overlay::Line l;l.color=(edge&0xffffff)|0xb0000000;l.width=w*.6f;l.points={p,c4};s.lines.push_back(l);}
            overlay::Line l;l.color=edge;l.width=w;l.closed=true;l.points.assign(q.begin(),q.end());s.lines.push_back(l);
            overlay::Label t;t.at=p;t.at[2]+=.35;t.color=edge;t.icon=icon;t.weight=on||aimed?2:1;t.text=o.name.empty()?k?k->name:"Camera":o.name;if(on||aimed||away>150)t.sub=trim(away)+" m";
            if(by>=0){t.sub+=(t.sub.empty()?"":"  ")+v.builders[size_t(by)].name;t.weight=2;}
            s.labels.push_back(t);continue;}
        if(o.kind==K::Sign){   // the words themselves; where it stands when it is chosen or pointed at
            const auto g=scenejob::signOf(o);auto q=p;q[2]+=o.lift*.1;s.signs.push_back(signart::of(g,q,double(o.yaw)));if(!on&&!aimed&&by<0)continue;
            overlay::Ring z;z.at={p[0],p[1],p[2]+.05};z.radius=.9f;z.color=edge;z.width=w;s.rings.push_back(z);if(o.lift>8){overlay::Line up;up.color=(edge&0xffffff)|0x90000000;up.width=2;up.points={z.at,{q[0],q[1],q[2]-.15}};s.lines.push_back(up);}
            if(one)continue;
            overlay::Label t;t.at={p[0],p[1],p[2]+.35};t.color=edge;t.icon=icon;t.weight=2;t.text=o.name.empty()?k?k->name:"Sign":o.name;if(by>=0)t.sub=v.builders[size_t(by)].name;
            s.labels.push_back(t);continue;}
        if(o.kind==K::Pick){   // something to pick up shows itself; its name when it is chosen or pointed at
            const auto* pk=pickkinds::find(o.asset);if(!pk)continue;auto q=p;q[2]+=o.lift*.1;const auto i=o.options.find("tint");const unsigned tint=unsigned(std::max(0,i==o.options.end()?0:pickkinds::tint(i->second)));
            s.gems.push_back(pickart::gem(pk->id,tint,q,v.drawn.count(o.id)>0));if(!on&&!aimed&&by<0)continue;
            const uint32_t line=on||by>=0?edge:pickart::color(pk->id,tint);overlay::Ring g;g.at={p[0],p[1],p[2]+.05};g.radius=.9f;g.color=line;g.width=w;s.rings.push_back(g);if(o.lift>14){overlay::Line up;up.color=(line&0xffffff)|0x90000000;up.width=2;up.points={g.at,{q[0],q[1],q[2]-.6}};s.lines.push_back(up);}
            if(one)continue;
            overlay::Label t;t.at={q[0],q[1],q[2]+.85};t.color=line;t.icon=icon;t.weight=2;t.text=o.name.empty()?pk->title:o.name;const auto n=o.options.find("worth");if(p_match&&pk->id==pickkinds::Id::Crystal)t.sub=(n==o.options.end()?std::to_string(pickkinds::WorthDefault):n->second)+" points";
            if(by>=0)t.sub+=(t.sub.empty()?"":"  ")+v.builders[size_t(by)].name;
            s.labels.push_back(t);continue;}
        if(air&&!one)forceart::gate(s,o.at,std::max(2.,double(o.radius)),{true,unsigned((std::lround(o.yaw)%360+360)%360),unsigned(std::max(0,o.tilt)),unsigned(std::max(0,o.lift/10))},edge,w,on?&v.eye:nullptr);
        if(quiet||air);else if(o.corners.empty()){
            const bool zone=o.kind==K::Area||o.kind==K::Weather||o.kind==K::Force;if(o.asset==Portal){portal(o,edge,w,on||aimed||by>=0);}else{const double r=o.kind==K::Patrol?1.2:o.kind==K::Cargo?1.2:std::max(o.kind==K::Enemy?3.0:1.5,double(o.radius));
            ring(o.id,p,r,edge,w,zone?(o.asset=="capture"?6.f:scene::baseOf(o.asset)?4.f:o.kind==K::Weather?0.f:o.kind==K::Force?1.6f:3.f):o.kind==K::Checkpoint||o.kind==K::Start||o.kind==K::Finish?2.5f:0.f,on||aimed,o.kind==K::Structure);}}
        else{overlay::Line l;l.color=edge;l.width=w;l.closed=true;for(auto& q:o.corners)l.points.push_back({o.at.x+q[0],o.at.z+q[1],o.at.y+0.1});s.lines.push_back(l);}
        if(!quiet&&(o.kind==K::Structure||o.kind==K::Vehicle||o.kind==K::Person||turnable(o))){const double a=o.yaw*3.14159265358979/180,m=std::max(3.f,o.radius);overlay::Line l;l.color=edge;l.width=w;l.arrow=true;l.points={{p[0]+m*.4*std::sin(a),p[1]+m*.4*std::cos(a),p[2]+.2},{p[0]+m*1.35*std::sin(a),p[1]+m*1.35*std::cos(a),p[2]+.2}};s.lines.push_back(l);}
        if(o.kind==K::Force&&o.asset!=Portal)if(const auto* f=forcekinds::find(o.asset)){const auto i=o.options.find("strength");forceart::draw(s,{f->id,p,double(o.radius),i==o.options.end()?double(f->strength):std::atof(i->second.c_str()),double(o.yaw),double(o.tilt)},edge,w,ground_);}
        // Each one's own place in the group (formation.h: where the game puts them).
        if(o.kind==K::Enemy&&o.count>1&&o.count<=MembersDrawn&&o.radius>0){const auto f=o.options.find("formation");
            size_t n=0;for(auto& q:formation::offsets(o.count,double(o.radius),f==o.options.end()?std::string():f->second,double(o.yaw)))ring(o.id+"/"+std::to_string(n++),{p[0]+q[0],p[1]+q[1],p[2]},.7,(edge&0xffffff)|0xC0000000,2.f,0.f,false);}
        const double tall=o.asset==Portal?o.lift*.1+2*double(o.radius)+.6:o.kind==K::Area||o.kind==K::Weather||o.kind==K::Force?1.5:o.kind==K::Patrol||o.kind==K::Cargo?1.4:o.kind==K::Enemy?3:o.kind==K::Person?2.3+std::max(0,o.lift)*.1:o.kind==K::Structure||o.kind==K::Vehicle?3.5:4.5;
        const auto* piece=scenerykinds::find(o.asset);const double sign=piece?std::max(1.,o.lift*.1+scenerykinds::grown(*piece,scene::sizeOf(o)).h*.05):air?o.lift*.1:tall;   // in the middle of it: where it is picked up
        if(o.kind==K::Checkpoint)++cp;
        overlay::Label l;l.at={p[0],p[1],p[2]+sign};l.color=edge;l.icon=icon;l.weight=quiet||(o.kind==K::Patrol&&!on&&!aimed)?0:on||aimed?2:1;
        l.text=!message.empty()?"\""+message+"\"":o.kind==K::Patrol?o.id.substr(o.id.find('.')+1):!o.name.empty()?o.name:k?k->name:o.asset;
        if(o.kind==K::Checkpoint&&o.name.rfind("CP ",0)==0)l.text="Checkpoint "+std::to_string(cp);
        if(song&&o.kind==K::Area&&o.asset.empty()&&message.empty()&&o.name.empty())l.text=songName(song);
        const std::string lightName=lamp?lamp->title:"As it is";if(lights&&o.name.empty())l.text=lightName;
        if(o.count>1)l.text+=" x"+std::to_string(o.count);
        const double away=std::hypot(p[0]-v.eye[0],p[1]-v.eye[1],p[2]-v.eye[2]);if(l.weight==2||away>150)l.sub=trim(away)+" m";
        if(air&&l.weight==2)l.sub+=(l.sub.empty()?"":"  ")+std::string("\xe2\x86\x91 ")+std::to_string(o.lift/10)+" m";
        if(song&&l.text!=songName(song))l.sub+=(l.sub.empty()?"":"  ")+std::string("\xe2\x99\xaa ")+songName(song);
        if(!lit.empty()&&l.text!=lightName)l.sub+=(l.sub.empty()?"":"  ")+lightName;
        if(quiet){l.text=one?std::string():o.name;l.sub.clear();}
        if(by>=0){l.sub+=(l.sub.empty()?"":"  ")+v.builders[size_t(by)].name;l.weight=2;}
        s.labels.push_back(l);
        if(o.kind==K::Start||o.kind==K::Checkpoint)way.points.push_back({p[0],p[1],p[2]+0.6});
        if(o.kind==K::Finish)way.points.push_back({p[0],p[1],p[2]+0.6});}
    // From the start through the checkpoints to the end.
    if(way.points.size()>1){std::vector<overlay::Vec3> ordered;auto put=[&](K kind){for(auto& o:things)if(o.kind==kind){auto p=at(o.at);p[2]+=o.asset==scene::Gate?o.lift*.1:0.6;ordered.push_back(p);}};put(K::Start);put(K::Checkpoint);put(K::Finish);way.points=ordered;s.lines.push_back(way);}
    for(auto& l:d.paths){overlay::Line r;r.color=Coral;r.width=2.5;r.flows=true;r.closed=l.mode==jobs::PathMode::Loop;for(auto& p:l.decoded){auto q=at(p);q[2]+=0.3;r.points.push_back(q);}s.lines.push_back(r);}
    // What sets off what.
    for(auto& l:scenejob::links(d)){const scene::Object *a=nullptr,*b=nullptr;for(auto& o:things){if(o.id==l.first)a=&o;if(o.id==l.second)b=&o;}
        if(!a||!b||ground2(a->at,b->at)<0.5)continue;
        auto p=at(a->at),q=at(b->at);p[2]+=a->kind==K::Pick?a->lift*.1:1;q[2]+=b->kind==K::Camera?0:1;overlay::Line r;r.color=Amber;r.width=3;r.flows=true;r.arrow=true;r.points={p,q};s.lines.push_back(r);}
    // Where somebody has to get; and how far one who walks about goes, when they are chosen.
    for(auto& x:d.objects)if(x.walks.any()){const auto p=at(x.spawn.at);
        if(x.walks.as=="about"&&!crowd&&std::find(chosen.begin(),chosen.end(),x.id)!=chosen.end())ring(x.id+"/about",p,double(x.walks.within),(Chosen&0xffffff)|0xa0000000,2.f,0.f,false);
        const auto* b=jobs::bringOf(d,x.id);jobs::Point to;unsigned round=0;if(!b||!jobs::placeOf(d,b->area,to,round)||ground2(x.spawn.at,to)<0.5)continue;
        auto a=p,q=at(to);a[2]+=1;q[2]+=1;overlay::Line r;r.color=Mint;r.width=3;r.flows=true;r.arrow=true;r.points={a,q};s.lines.push_back(r);}
    // How near to a chosen piece somebody has to be for it to go on.
    if(!crowd)for(auto& o:things)if(o.kind==K::Structure&&std::find(chosen.begin(),chosen.end(),o.id)!=chosen.end())if(const auto m=movekinds::read(o.options);m.with)ring(o.id+"/with",at(o.at),double(m.with),(Ice&0xffffff)|0xa0000000,2.f,0.f,false);
    // Where a chosen piece goes: the way it slides, or round what it circles.
    for(auto& o:things)if(o.kind==K::Structure&&std::find(chosen.begin(),chosen.end(),o.id)!=chosen.end()&&!crowd){const auto m=movekinds::read(o.options);if(!m.any())continue;
        const auto* piece=scenerykinds::find(o.asset);const double a=o.yaw*3.14159265358979/180,c=std::cos(a),q=std::sin(a),on=m.on*.1,side=m.side*.1;auto p=at(o.at);p[2]+=o.lift*.1+(piece?scenerykinds::grown(*piece,scene::sizeOf(o)).h*.05:0);
        const overlay::Vec3 there{p[0]+q*on+c*side,p[1]+c*on-q*side,p[2]+m.up*.1};if(!m.on&&!m.side&&!m.up)continue;
        if(movekinds::round(m)){overlay::Line r;r.color=Ice;r.width=3;r.flows=true;r.closed=true;const double w=std::hypot(p[0]-there[0],p[1]-there[1]),from=std::atan2(p[0]-there[0],p[1]-there[1]);for(int n=0;n<48;++n){const double x=from+(m.turn<0?-1:1)*n*6.283185307179586/48;r.points.push_back({there[0]+w*std::sin(x),there[1]+w*std::cos(x),p[2]});}s.lines.push_back(r);}
        else{overlay::Line r;r.color=Ice;r.width=4;r.flows=true;r.arrow=true;r.points={p,there};s.lines.push_back(r);}}
    // Who builds along: his name where he looks from, and which way.
    {std::set<std::string> here;for(size_t i=0;i<v.builders.size();++i){const auto& b=v.builders[i];here.insert(b.name);const uint32_t c=Hues[i%std::size(Hues)];
        auto e_=eyes_.find(b.name);if(e_==eyes_.end())e_=eyes_.emplace(b.name,b.at).first;auto& q=e_->second;
        const double far=std::hypot(b.at[0]-q[0],b.at[1]-q[1],b.at[2]-q[2]);for(size_t k=0;k<3;++k)q[k]=far>150?b.at[k]:q[k]+(b.at[k]-q[k])*.08;
        const double h=b.heading*3.14159265358979/180;overlay::Line r;r.color=c;r.width=3;r.arrow=true;r.points={q,{q[0]+6*std::sin(h),q[1]+6*std::cos(h),q[2]-2.5}};s.lines.push_back(r);
        overlay::Label l;l.at={q[0],q[1],q[2]+1};l.text=b.name;l.icon=Person;l.color=c;l.weight=1;s.labels.push_back(l);}
     for(auto i=eyes_.begin();i!=eyes_.end();)i=here.count(i->first)?std::next(i):eyes_.erase(i);}
    // What is in the hand, where it would go.
    if(hand.item().rfind("kit:",0)==0&&v.aim.found&&v.aim.thing.empty()&&!e.dragging()&&!hand.open()&&v.waiting.empty()&&v.asks.empty())   // one of his own: every part of it, faint
        for(auto& x:e.kits())if("kit:"+x.id==hand.item())for(auto& o:x.things){const auto* k=find(!o.asset.empty()?o.asset:o.kind==K::Checkpoint?"checkpoint":"area");const auto p=at(v.aim.at);
            overlay::Ring g;g.at={p[0]+o.at.x,p[1]+o.at.z,p[2]+o.at.y};g.radius=std::max(1.5f,o.radius);g.color=((k?k->tint:White)&0xffffff)|0x90000000;g.width=2;s.rings.push_back(g);
            overlay::Label l;l.at=g.at;l.at[2]+=1;l.icon=k?k->icon:uint16_t(Blank);l.color=k?k->tint:White;l.text=k?k->name:o.asset;l.weight=0;s.labels.push_back(l);}
    const auto* held=find(hand.item());const bool ready=v.aim.thing.empty()&&!e.dragging()&&!hand.open()&&v.waiting.empty()&&v.asks.empty();
    if(held&&ready&&v.aim.air.on)forceart::gate(s,v.aim.air.at,gate::RadiusDefault,{true,v.aim.air.yaw,v.aim.air.tilt,v.aim.air.up},(held->tint&0xffffff)|0xa0000000,2.5f,&v.eye);
    else if(held&&held->id!=shotkinds::Asset&&v.aim.found&&v.aim.thing.empty()&&!e.dragging()&&!hand.open()&&v.waiting.empty()&&v.asks.empty()){
        const auto p=at(v.aim.at);
        if(whole(held->id)||together(held->id)){for(auto& part:parts(held->id)){const auto* k=find(part.what);if(!k||scenerykinds::is(part.what))continue;   // scenery is seen itself
            const auto on=spot(part,v.aim.at,v.heading+v.turn);overlay::Label l;l.at={on.x,on.z,p[2]+1};l.icon=k->icon;l.color=k->tint;l.text=k->name;l.weight=0;s.labels.push_back(l);overlay::Ring g;g.at=l.at;g.at[2]-=1;g.radius=2.5;g.color=(k->tint&0xffffff)|0x90000000;s.rings.push_back(g);}}
        else if(const auto* pk=pickkinds::find(held->id)){auto q=p;q[2]+=pickkinds::LiftDefault*.1;s.gems.push_back(pickart::gem(pk->id,0,q,v.drawn.count("in the hand")>0));}
        else if(held->id==signkinds::Asset){   // like the last one of them, as it will be placed
            signkinds::Sign g;int lift=signkinds::LiftDefault;for(auto& o:things)if(o.kind==K::Sign){g=scenejob::signOf(o);lift=o.lift;}
            g.text=signkinds::Fresh;auto q=p;q[2]+=lift*.1;const double to=flyedit::Hand::facing(v.aim)+(g.look==signkinds::Look::Arrow?180:0);s.signs.push_back(signart::of(g,q,to));s.signs.back().open=.7f;
            overlay::Ring z;z.at=p;z.radius=.9f;z.color=(held->tint&0xffffff)|0xa0000000;z.width=2;s.rings.push_back(z);}
        else{double r=2;if(auto* b=buildkinds::find(held->id))r=b->radius;else if(auto* q=scenerykinds::find(hand.held()))r=q->radius();else if(auto* c=vehiclekinds::find(held->id))r=c->radius;else if(held->id=="capture")r=20;else if(scene::baseOf(held->id))r=12;else if(held->id=="area")r=30;else if(held->shelf=="Songs")r=25;else if(held->id=="message"||held->id=="checkpoint"||held->id=="finish"||held->id=="start")r=10;else if(skykinds::find(held->id))r=skykinds::RadiusDefault;else if(auto* x=spawnkinds::find(held->id))r=std::max(3.0,x->spread);
            overlay::Ring g;g.at=p;g.radius=float(r);g.color=(held->tint&0xffffff)|0xa0000000;g.width=2;s.rings.push_back(g);}}
    for(auto i=rims_.begin();i!=rims_.end();)i=alive.count(i->first)?std::next(i):rims_.erase(i);
    // The job, and whether it can be played.
    s.title=d.name;const auto* p=jobs::pointsOf(d);
    s.chips.push_back(d.has(jobs::Mode::Hostile)?overlay::Chip{jobs::shoots(d)?"Shoot-out":"Hostile race",jobs::shoots(d)?Rifle:Bolt,Coral}:d.modes.front()==jobs::Mode::Race?overlay::Chip{"Race",Speed,Amber}:overlay::Chip{"Convoy",People,Ice});
    if(p)s.chips.push_back({"First to "+std::to_string(p->cases),Trophy,Gold});
    if(p&&p->sides)s.chips.push_back({p->factions?std::string("The sides of the server"):std::to_string(p->sides)+" teams",People,Mint});
    if(p&&p->seconds)s.chips.push_back({std::to_string(p->seconds/60)+" min",Clock,White});else for(auto& r:d.restrictions)if(r.rule==jobs::Rule::TimeLimit)s.chips.push_back({std::to_string(r.seconds/60)+" min",Clock,White});
    if(const unsigned n=jobs::givenOf(d))s.chips.push_back({std::to_string(n)+(n==1?" crate each":" crates each"),Crate,Gold});
    if(jobs::careOf(d))s.chips.push_back({"Handle with care",Crate,Coral});
    if(const auto n=scenejob::goals(d).size())s.chips.push_back({n==1?std::string("Beat them"):"Beat "+std::to_string(n)+" groups",Mule,Coral});
    if(!d.stages.empty())for(auto& o:d.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Outlast)s.chips.push_back({"Last one standing",Trophy,Gold});
    if(const auto* l=lightkinds::find(scenejob::lightAt(d,"")))s.chips.push_back({l->title,Moon,Gold});
    if(d.tar.on)s.chips.push_back({d.tar.spread?"The tar comes after you":d.tar.ground?"The ground is tar":"The tar rises",Drop,Violet});
    if(!d.stages.empty())for(auto& o:d.stages[0].objectives)if(o.kind==jobs::ObjectiveKind::Survive)s.chips.push_back({"Survive "+std::to_string(o.seconds/60)+" min",Clock,White});
    s.chips.push_back({"Up to "+std::to_string(d.teamMax),Person,White});
    if(!v.builders.empty())s.chips.push_back({"With "+(v.builders.size()==1?v.builders[0].name:std::to_string(v.builders.size())+" others"),People,Hues[0]});
    s.ready=e.valid();const bool empty=things.size()<=1;s.status=s.ready?"Ready to play":missing(e);
    // The hand.
    for(auto& id:hand.bar()){const auto* k=find(id);if(!k)k=kitKind(e,id);if(k)s.bar.push_back({k->name,k->text,k->tag,"","",k->icon,k->tint});}
    s.slot=hand.slot();const auto h=hand.hints(v.aim,v.seen,v.pad);s.action=h.action;s.able=h.able;s.keys=h.keys;if(hand.help()&&!v.pad&&!hand.open()&&v.asks.empty())for(auto& g:flyedit::Hand::sheets())s.sheets.push_back({g.title,g.rows});s.asks=v.asks;s.typed=v.typed;
    if(!s.asks.empty()){if(v.pad)s.keys={{"A","keep it"},{"D-pad","another"},{"X","empty"},{"B","leave it as it was"}};else s.keys={{"Enter","keep it"},{"Up Down","ideas"},{"Ctrl+V","paste"},{"Esc","leave it as it was"}};}
    if(hand.open()){auto& c=s.catalogue;c.open=true;c.shelves=shelves();if(!e.kits().empty())c.shelves.insert(c.shelves.begin()+1,{flyedit::Hand::Mine,Hands,Mint,e.kits().size()});{const size_t seen=size_t(std::count_if(v.deeds.begin(),v.deeds.end(),[](const Deed& d){return d.id.rfind("do:see ",0)==0;}));if(seen)c.shelves.push_back({flyedit::Hand::Placed,Layers,Ice,seen});if(v.deeds.size()>seen)c.shelves.push_back({flyedit::Hand::Share,Message,Leaf,v.deeds.size()-seen});}c.shelf=hand.search().empty()?hand.shelf():size_t(-1);c.card=hand.card();c.search=hand.search();{const auto l=hand.cards();c.through=hand.card()<l.size()&&l[hand.card()]->shelf=="Light";}for(auto* i:hand.cards()){const auto* k=find(i->id);if(k&&k->shelf=="Light"){const std::string now=scenejob::lightAt(d,""),of=k->id.substr(9);c.cards.push_back({k->name,k->text,of==(now.empty()?"none":now)?"In this job":"",facts(*k),"WHERE IT CAN BEGIN",k->icon,k->tint});}else if(i->id.rfind("do:",0)==0){for(auto& d:v.deeds)if(d.id==i->id)c.cards.push_back(d.card);}else if(k)c.cards.push_back({k->name,k->text,k->tag,facts(*k),whole(k->id)?"IN IT":"YOU CAN SET",k->icon,k->tint});else if((k=kitKind(e,i->id)))for(auto& x:e.kits())if("kit:"+x.id==i->id)c.cards.push_back({k->name,k->text,"",inIt(x,"|"),"IN IT",k->icon,k->tint});}if(empty&&hand.search().empty()&&hand.shelf()==0)c.title="What will you make?";s.cursor=v.cursor;s.cx=v.cx;s.cy=v.cy;}
    // The settings.
    if(!chosen.empty()||hand.jobOpen()){const auto rows=settings(e);auto& q=s.panel;q.open=true;q.row=std::min(hand.row(),rows.empty()?size_t(0):rows.size()-1);for(auto& r:rows)q.rows.push_back(r.look);if(!rows.empty())q.help=rows[q.row].help;
        if(chosen.empty()){q.title="The rules";q.sub="How this job is played";q.icon=Gear;q.tint=Ice;}
        else for(auto& o:things)if(o.id==chosen.front()){const auto* k=find(!o.asset.empty()?o.asset:o.kind==K::Start?"start":o.kind==K::Finish?"finish":o.kind==K::Checkpoint?"checkpoint":o.kind==K::Patrol?"patrol":"area");
            q.title=!o.name.empty()&&o.name.rfind("CP ",0)!=0?o.name:k?k->name:o.asset;q.sub=chosen.size()>1?std::to_string(chosen.size())+" things":k?k->shelf:"";q.icon=k?k->icon:uint16_t(Blank);q.tint=k?k->tint:White;
            if(o.kind==K::Patrol)q.sub="Point "+o.id.substr(o.id.find('.')+1)+" of its route";
            if(q.rows.empty())q.help=k?k->text:"";}}
    s.barOn=!s.catalogue.open;s.steps=v.steps;
    return s;
}
}
