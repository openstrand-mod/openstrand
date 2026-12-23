#pragma once
// The launcher's drawn face: everything the player sees, drawn with Dear ImGui (vendor/imgui) in one window. It has no logic of its own. The
// launcher's controls (main.cpp) stay as they are, in a window nobody sees: they hold the texts, choices and states, and every rule about
// them. Each frame main.cpp gives the face what they say now (Scene); the face draws it and gives back what the player did (Act), which is
// done to the control as a click or a typed letter would. So the launcher works the same with it and without it (theme_win.h draws the
// controls themselves then: a screen reader, high contrast, `--classic`, or a PC where Direct3D does not start).
// Pure but for ImGui: no Windows header, so build/face-shot draws the same screens into a file.
#include <cstdint>
#include <string>
#include <vector>
struct ImFont;
namespace launcher::face {
struct Rect { float x=0,y=0,w=0,h=0; };
enum class Is : uint8_t { Label,Heading,Title,Caption,Button,Primary,Danger,Back,Tile,Card,Check,Radio,Field,Text,Combo,List,Fact };   // Text: words that can be selected, not changed; Fact: an icon, a name and what it is, to read
enum class Tone : uint8_t { Plain,Good,Warn,Bad,Dim };
struct Node {
    int id=0;Is is=Is::Label;Rect at;std::string text,sub,tag,hint,help;uint16_t icon=0;Tone tone=Tone::Plain;
    bool enabled=true,checked=false,number=false,lines=false,many=false,bytes=false,theirs=false;size_t most=0;   // theirs: a player may have written part of it; number: digits only; most: characters, or bytes of UTF-8; many: a list of which several rows can be chosen
    std::vector<std::string> items;int selected=-1;std::vector<int> chosen;
};
// A page, or a window over it.
struct View { std::string title;std::vector<Node> nodes;float w=0,h=0;const Node* find(int id) const {for(auto& n:nodes)if(n.id==id)return &n;return nullptr;} };
struct Tab { std::string name;uint16_t icon=0; };
struct Part { int id=0;std::string name;bool on=false; };   // the pages under one tab
struct Box { bool on=false;std::string title,text,yes,no;Tone tone=Tone::Plain;bool careful=false; };   // a question or a message; no "": only one answer; careful: Enter means no
struct Mode { int id=0;std::string name,text,tag;uint16_t icon=0; };
struct Home { bool on=false;std::vector<Mode> modes;std::string online,name,story,news;bool good=false;std::vector<Part> answersTo;bool answers=false;int players=-1;int nameId=0,last=-1;std::string day,dayBest;int dayId=0; };   // the first screen; modes[0] is the large one; day: the job of the day on the main server, a button of its own
struct Playing { bool on=false;std::string title,text,link;std::vector<Part> does;int players=0; };   // the game runs: what this window is for meanwhile; does[0] is the large button
struct Scene {
    View page;Playing playing;int focus=0;std::vector<View> over;Box box;Home home;                 // over: windows on top, the last one is the one in use
    std::vector<Tab> tabs;int tab=0;std::vector<Part> parts;
    std::string version,help,update,tongue;bool busy=false,calm=false;          // tongue: the language it speaks, in its own words; calm: a game runs, or nobody looks: nothing moves
};
struct Act { enum What : uint8_t { None,Click,Type,Pick,Choose,Tab,Part,Close,Yes,No,Update,Tongue } what=None;int id=0,index=0;std::string text;std::vector<int> rows;bool pad=false; };
// Setup's window (setup_window.h): the game folders it found, one large button, three choices.
struct Found { std::string store,folder,state;bool usable=false; };
struct Setup {
    enum Stage : uint8_t { Looking,Ready,Working,Done } stage=Looking;enum Id { Primary=1,Remove,Browse,Again,Close,Shortcut,Invites,Firewall };
    std::string version,title,text,primary="Install";Tone tone=Tone::Dim;std::vector<Found> games;int selected=-1;bool shortcut=true,invites=true,firewall=false,ready=false,removable=false;Box box;
};
struct Fonts { ImFont* text=nullptr;ImFont* bold=nullptr;ImFont* icons=nullptr; };
Fonts fonts(const std::string& folder);
void widen(const Fonts&,const std::string& folder,unsigned scripts,unsigned& have,const std::string& code);   // Chinese, Japanese, Korean, once a line needs them (../mod/widefonts.h)
// face_words.cpp: everything the scene says in the player's language, before it is drawn; the scripts that has needed so far; one line.
void speak(Scene&);
void speak(Setup&);
unsigned scripts();
std::string say(const std::string& english);
void style(float scale);                                                // ImGui's own colours and sizes, for the fields
// Between ImGui's NewFrame and Render; w and h in pixels, `scale` pixels to a logical one. What the player did since the last frame.
std::vector<Act> draw(const Scene&,const Fonts&,float w,float h,float scale,double seconds);
std::vector<Act> drawSetup(const Setup&,const Fonts&,float w,float h,float scale,double seconds);
// The part of the window a page has, in logical pixels: main.cpp lays its controls out in a window of this size.
struct Size { float w=0,h=0; };
Size content(float w,float h,bool parts);
constexpr float Rail=208,Head=84,Foot=54,Edge=36,PartsHigh=58;
}
