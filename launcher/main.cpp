#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <commdlg.h>
#include "../core/netstats.h"
#include "net_win.h"
#include "launch_win.h"
#include "strand.h"
#include "../world/colours.h"
#include "owner.h"
#include "testsaves.h"
#include "install.h"
#include "challenges.h"
#include "jobs.h"
#include "voice_wasapi_win.h"
#include "update_win.h"
#include "update_stage.h"
#include "publiclist_win.h"
#include "face_win.h"
#include "../common/tongue.h"
#include "padnav_win.h"
#include "theme_win.h"
#include "options_text.h"
#include "advice.h"
#include "owner_rules.h"
#include "playflow.h"
#include "onlinesave.h"
#include "finishflow.h"
#include "ownthings.h"
#include "groupflow.h"
#include "whatsnew.h"
#include "firstguide.h"
#include "settings.h"
#include "crashcard.h"
#include "startwatch.h"
#include "diagnose.h"
#include "backups.h"
#include "swallow.h"
#include <map>
#include <algorithm>
#include "portmap_win.h"
#include "reach.h"
#include "steamlink_win.h"
#include "../common/json.h"
#include "../common/crash_handler.h"
#include <sstream>
#include <memory>
// The release version (tools/release.sh passes the tag through the Makefile's VERSION).
#ifndef COOP_VERSION
#define COOP_VERSION "0.1.0-dev"
#endif
using namespace launcher;
namespace {
diag::Session diagnostic;
HWND window,tab;
namespace ui=launcher::look;
namespace th=launcher::theme;
namespace face=launcher::face;namespace fw=launcher::facewin;
// ---- The drawn face (face.h, face_win.h). With it the launcher's own window is never shown: it holds the controls, laid out for the size the face
// has, and faceScene() reads them. A question or a message (say) and a window of its own (runPopup) are drawn by it too; each waits in its own loop.
face::Box faceBox;int faceAnswer=0;std::vector<HWND> facePopups;bool classicLook=false;
int faceFocus=0;void focusOn(HWND c){if(!fw::on())SetFocus(c);else faceFocus=GetDlgCtrlID(c);}   // the controls are never seen with the face: the keyboard stays in its window
HWND faceOwner(HWND h){return fw::on()?fw::window():h;}   // for the file dialogs of Windows
int say(HWND h,const wchar_t* text,const wchar_t* title,UINT flags){
    if(!fw::on())return MessageBoxW(h,text,title,flags);
    auto narrow=[](const wchar_t* w){const int n=WideCharToMultiByte(CP_UTF8,0,w,-1,nullptr,0,nullptr,nullptr);std::string v(size_t(std::max(1,n)),0);WideCharToMultiByte(CP_UTF8,0,w,-1,v.data(),n,nullptr,nullptr);v.resize(size_t(std::max(1,n))-1);return v;};
    const auto before=faceBox;const int answer0=faceAnswer;const UINT buttons=flags&MB_TYPEMASK,icon=flags&MB_ICONMASK;
    faceBox={true,narrow(title),narrow(text),buttons==MB_YESNO||buttons==MB_YESNOCANCEL?"Yes":"OK",buttons==MB_YESNO||buttons==MB_YESNOCANCEL?"No":buttons==MB_OKCANCEL?"Cancel":"",icon==MB_ICONERROR?face::Tone::Bad:icon==MB_ICONWARNING?face::Tone::Warn:face::Tone::Plain};
    faceBox.careful=(flags&MB_DEFMASK)==MB_DEFBUTTON2;
    if(icon==MB_ICONERROR&&buttons==MB_OK&&faceBox.title=="OpenStrand - try again")faceBox.title="That did not work";
    faceAnswer=0;MSG m{};BOOL got=1;
    while(!faceAnswer&&(got=GetMessageW(&m,nullptr,0,0))>0){TranslateMessage(&m);DispatchMessageW(&m);}
    const int out=got==0?0:faceAnswer;faceBox=before;faceAnswer=answer0;if(got==0)PostQuitMessage(int(m.wParam));
    if(buttons==MB_OK)return IDOK;if(buttons==MB_OKCANCEL)return out==1?IDOK:IDCANCEL;return out==1?IDYES:IDNO;}
std::string playStatus;   // what the Play page says it is doing (its status line)
LaunchOptions options;
fs::path settingsFile,executable;
int selectedTab=0;bool atHome=true;   // Play: the first screen (what to do) or the step of one choice
// The scalar settings kept in launcher.ini (settings.h): one object, the names below refer to its members.
launcher::settings::Values saved;
int& choice=saved.choice;
unsigned& othersDrawn=saved.othersDrawn;   // Settings: other players drawn as full bodies
launcher::GroupChoices groupChoices;   // the Group settings page (group_features.h)
bool &styleForAll=saved.styleForAll,&styleWasSet=saved.styleWasSet;   // as host: everyone who joins uses this launcher's group settings; whether this launcher set the server's rule
std::string styleNote;                    // what came of it, for the status line
bool &showAll=saved.showAll;   // Show every setting: every setting of the Group settings page and the few of Settings most players do not need (one switch, a box on each page)
// Playthroughs (playthroughs.h, playflow.h, ../docs/reference/launcher.md "Playthroughs on the Play page"): one save set per
// story, exactly one active. The store is opened before anything reads or changes a save, and it recovers what a crash left half done.
namespace pf=launcher::playflow;namespace on=launcher::onlinesave;namespace pt=launcher::playthroughs;
namespace ff=launcher::finishflow;namespace gf=launcher::groupflow;namespace own=launcher::ownthings;namespace cc=launcher::crashcard;
ff::Session finishContext;std::string finishHostPlaythrough,finishNote;ff::Taken finishTaken;int finishEpoch=0;
void prepareFinishContext(Session&,const strand::Policy&,bool publisher);void catchUpHost(Session&,const strand::Policy&);
fs::path finishMod();int64_t localOffset(int64_t);std::string crlf(const std::string&);
bool finishMode(const strand::Policy&,const Session&);
std::string menuRule;   // the play_style of the server that was joined last: what its host decides for everybody
std::unique_ptr<pt::Store> store;
pf::HostSettings hostSet;   // what Host a game starts (Settings, Play)
std::string uiPreview;     // --ui-preview NAME (see preview())
std::string linkLine;       // what the game says of its link to the server: a refusal in words, or the checklist after 60 s (core/netstats.h)
std::string playLine;       // "Playing: <name> - <place>, 0:27:51" on the Play page
void afterSavesChanged();
void requireStart();on::Pick onlinePick();
bool &buildReceived=saved.buildReceived,&quickChat=saved.quickChat,&publishJobs=saved.publishJobs,pasteGroup=false,initializing=true;
HWND ringControl=nullptr;   // the control the pad last moved to: the windows frame it (padnav_win.h drawRing)
unsigned& port=saved.port;
std::wstring player=L"Porter",gameFolder;
std::string pasted,lastState,saveNote;   // saveNote: what happened to the joiner's saves and the host's rules
uint32_t& groupSecret=saved.groupSecret;   // groupSecret: the key of the group this player hosts (settings)
uint64_t& playerNumber=saved.playerNumber;                                // this player's number on a group's relay (core.h playerId; settings)
std::string& groupPolicy=saved.groupPolicy;                      // the rules the host's launcher gives a new group world (settings)
// Updates (update.h): the settings, the background job, what the last check found and the release on offer.
update::Settings updateSettings;update::Job updateJob;update::Outcome updateSeen;update::Download updateGot;
// The Public servers list (publiclist.h, ../docs/reference/features/public-servers-list.md): the directory address is the
// player's setting (no default); one background job reads the list and pings every server; the window takes the result.
namespace pl=launcher::publiclist;
std::string directorySetting;update::Job publicJob;
// One job is a list read (servers, regions) or a quick join (`placed`): the server the directory placed in `region`, pinged.
struct PublicResult {std::vector<pl::Server> servers;std::vector<std::string> regions;std::string region,note;bool ok=false,quick=false;pl::Server placed;} publicGot;
std::vector<pl::Server> publicServers;std::vector<std::string> publicRegions;std::string quickRegion,publicNote,publicBusy;bool publicLoaded=false;
std::optional<update::Release> updateOffer;bool updateManual=false,updateDownloading=false;std::string updateNote;
void updateShow();
// Router port mapping (portmap.h, ../docs/reference/features/port-mapping.md): opt-in; opened after the group server
// starts, renewed while the launcher runs, removed when it closes (or the box is cleared) and, after a crash, at the
// next start from the state file.
enum class PortTask {None,Open,Renew,Close,Cleanup};
bool &portMapping=saved.portMapping,portMapped=false,portPending=false;portmap::WinNet portNet;update::Job portJob;portmap::Outcome portOutcome;PortTask portTask=PortTask::None;
int64_t portRenewAt=0;std::vector<unsigned> portPorts,portAsked;std::string portNote,portRenewFailed;portmap::Outcome portRenewed;bool portClosed=false,portRefused=false;
Session strandSession;bool haveStrand=false;            // the group server this launcher last hosted or joined: "My strand on this server"
world::identity::Keys keys;                             // this install's key pair (player.key beside launcher.ini; core.h playerKeys)
// The tabs (STANDARD.md A1: Play, Saves, the game's own tab, Settings, About).
enum Page {PagePlay=0,PageSaves,PageSettings,PageGroup,PageAbout,PageChallenges,PageJobs,Pages};
// Four tabs: Settings and More hold several pages, chosen by the row of tiles above them (subPages).
const wchar_t* TabNames[]={L"Play",L"Saves",L"Settings",L"More"};
constexpr int tabOf(int page){return page<=PageSettings?page:page==PageGroup?2:3;}
constexpr int pageOfTab(int t){return t<3?t:int(PageAbout);}
std::vector<HWND> controls[Pages];
long long& crashSeenMs=saved.crashSeenMs;cc::Card crashCard;   // the newest crash of the game the player was told about (launcher.ini crash_seen_ms); the card shown now
std::string& challenge=saved.challenge;   // the route challenge the next game runs (../docs/ROUTES.md; launcher.ini challenge=, Session::route)
ds::voice::Settings voiceSettings;
ds::voice::VoiceWorker voiceWorker;
bool voiceMuted=false,voiceDeafened=false,voiceSawGame=false,voiceDevicesLoaded=false;
std::vector<ds::voice::AudioDevice> voiceInputs,voiceOutputs;
enum {Name=101,Host,Join,Solo,Primary,Paste,Status,Invite,Copy,BackUp,OpenSaves,GamePath,Port,Protocol,Guide,Home,Diagnose,Import,Remove,GroupPolicy,Strand,Owner,BuildReceived,TestList,UseTest,GetTest,OthersDrawn,
      ChRecorded,ChName,ChWidth,ChStart,ChFinish,ChGrace,ChTime,ChCases,ChVehicles,ChCopy,ChPublish,ChUse,ChPaste,ChServer,ChRefresh,ChRun,ChClear,ChResults,ChSend,
      VoiceMode,VoicePtt,VoiceVolume,VoiceInput,VoiceOutput,VoiceMute,VoiceDeafen,VoiceStop,CoopRules,PublishJobs,JList,JSort,JFilter,JRefresh,JDetails,JPaste,JImport,JCopy,JLike,JUnlike,JMode,JQueue,JClear,JIdeas,JNote,JQueued,JInfo,UpdateCheck,UpdateInstall,UpdateSkip,UpdateAuto,UpdatePre,UpdateNote,PortMapBox,PubChoice,PubRows,PubAddr,PubRefresh,PubLabel,PubNote,PubRegionLabel,PubRegion,PubQuick,QuickChatBox=300,Spectate,StoryBosses,FightsBox,EnemyAuth,BodyDetail,BodyHide,CutsceneSkip,CutsceneVote,PlayChange,HostShared,HostOwn,StoryFinish,StoryEarly,StoryLead,CrashNote,CrashSend,CrashDismiss,LanguageBox,WhatsNew,FirstTime,Discord};
const char* PolicyNames[]={"friends","solo","public"};
const char* CutsceneRules[]={"each","majority","all","host"};   // the order of the choices of CutsceneSkip
HWND child(int id){return GetDlgItem(window,id);}
std::wstring text(HWND h){int n=GetWindowTextLengthW(h);std::wstring s(n+1,0);GetWindowTextW(h,s.data(),n+1);s.resize(n);return s;}
std::wstring text_(HWND h){return text(h);}   // where a local `text` hides the one above
std::string utf8(const std::wstring& s){if(s.empty())return {};int n=WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),nullptr,0,nullptr,nullptr);std::string v(n,0);WideCharToMultiByte(CP_UTF8,0,s.data(),int(s.size()),v.data(),n,nullptr,nullptr);return v;}
void set(int id,const std::wstring& s){if(text(child(id))!=s)SetWindowTextW(child(id),s.c_str());}
void error(const std::exception& e){diagnostic.Line(std::string("error: ")+e.what());say(window,wtext(e.what()).c_str(),L"OpenStrand - try again",MB_OK|MB_ICONERROR);}
// ---- Controls and layout. Pages are laid out in logical pixels (96 DPI) as a column of rows from y=0 at the top of the
// content area; place() scales to the window's DPI, moves a page that is taller than the window up by its scroll
// position and keeps each field inside the frame the window paints for it (theme_win.h). Controls are created by
// control(page,id,...) and shown by render().
// The Group settings page's built features and key choices (group_features.h extras(), the three key pickers), beside the first set.
enum {GroupPullFree=400,GroupCarry,GroupLoad,GestureBox,GroupRoster,GroupScan,GroupMarkers,GroupSignals,GroupShout,GroupRescue,LostCargoNotices,GroupMaterials,GroupSigns,StoryPanel,CaseMarkers,StatusScreen,KeepOwnLook,StoryCatchUp,StoryOffer,RiderPose,VehiclePush,ParkedVehicles,GroupVoidouts,GroupFootpaths,GroupWear,GroupZiplines,GroupBoard,GroupReplays,
      KeysBox,BoardKey,HostileKey,CutsceneWindow,CutsceneWatch,KeysReset,MyCharacter,ShowCharacters,SelfCharacter,JoinerCargo,TakeGear,OverlayBox,StyleStory,StyleTogether,StyleOwn,StyleReset,ShowAllBox,AdvancedBox,StyleWho,StyleMeans,StyleWatch,StyleNote,StyleForAll,StyleForAllFx,PortFx,SkipBtCamera,SkipResults,SkipLoadingWait,SkipKnownScenes,SkipAllScenes,FewCargoLabels,NoCargoLabels,Normal,NormalWhat,NormalNote,NormalBtCamera,NormalResults,NormalLoading,NormalKnown,NormalAll,NormalFew,NormalNone,PeopleOnWay,HideTips,NormalTips,GroupMenuBox,GroupMenuNews,RuinedCargo,SuitColor,FinishMyself,HNewTest=869,HHelping=870,HSeeing,HWorld,HFights,HKeys,HStyle,HVeteran,EffectBase=900};   // EffectBase+n: the consequence line of advice::settings()[n]
// The mod's keys (common/ownkeys.h), one row each: what it does, the list, and a line when the game does something with the chosen one too.
enum {OwnKeyName=1000,OwnKeyList=1100,OwnKeyNote=1200};bool showKeys=false;
const std::pair<int,const char*> ExtraControls[]={{GroupPullFree,"group_pull_free"},{GroupCarry,"group_carry"},{GroupLoad,"group_load"},{GestureBox,"gestures"},{GroupRoster,"group_roster"},{GroupScan,"group_scan"},{GroupMarkers,"group_markers"},
      {GroupSignals,"group_signals"},{GroupShout,"group_shout"},{GroupRescue,"group_rescue"},{LostCargoNotices,"lost_cargo_notices"},{GroupMaterials,"group_materials"},{GroupSigns,"group_signs"},{StoryPanel,"story_panel"},{CaseMarkers,"case_markers"},{StatusScreen,"status_screen"},{OverlayBox,"overlay"},{GroupMenuBox,"group_menu"},{GroupMenuNews,"group_menu_news"},{RuinedCargo,"replace_ruined_cargo"},{FinishMyself,"story_finish_myself"},{PeopleOnWay,"people_on_way"},{KeepOwnLook,"keep_own_look"},{StoryCatchUp,"story_catch_up"},{StoryOffer,"story_offer"},{RiderPose,"rider_pose"},{VehiclePush,"vehicle_push"},{ParkedVehicles,"parked_vehicles"},{GroupVoidouts,"group_voidouts"},{GroupFootpaths,"group_footpaths"},{GroupWear,"group_wear"},
      {GroupZiplines,"group_ziplines"},{GroupBoard,"group_board"},{GroupReplays,"group_replays"},
      {SkipBtCamera,"skip_bt_camera"},{HideTips,"hide_tips"},{SkipResults,"skip_results"},{SkipLoadingWait,"skip_loading_wait"},{SkipKnownScenes,"skip_known_scenes"},{SkipAllScenes,"skip_all_scenes"},{FewCargoLabels,"few_cargo_labels"},{NoCargoLabels,"no_cargo_labels"}};
// The comfort switches on the normal game's step: the same choices as under Group settings, I have played this before.
const std::pair<int,int> NormalControls[]={{NormalBtCamera,SkipBtCamera},{NormalTips,HideTips},{NormalResults,SkipResults},{NormalLoading,SkipLoadingWait},{NormalKnown,SkipKnownScenes},{NormalAll,SkipAllScenes},{NormalFew,FewCargoLabels},{NormalNone,NoCargoLabels}};
enum {Band=800,HelpLine,ScrollBar,HelpBack,HSaves=810,HTests,HMake,HRun,HRuns,HJobs,HJobImport,HGame,HGroup,HVoice,HLinks,HAbout,HUpdates,HHelp,HStory,HTogether,HOthers,HCutscenes,HMine,HInvite,StepBack=2000,StepTitle,NameFx,HostStyle,HostStyleChange,HostPort,HostSteam,HostWorld,HostShareLine,HostAsks,MainWhat,MainNowLine,PubOther,HOnlineSave,OnlineReady,OnlineOwn,OnlineSaveNote,HOnlineWay,WayMatches,WayDeliver,WayPeople,WayBuild,GameServiceBox,SubGame,SubGroup,SubChallenges,SubJobs,SubAbout,HostReach,HostElsewhere,HWhenNeeded};
const std::pair<int,int> SubPages[]={{SubGame,PageSettings},{SubGroup,PageGroup},{SubAbout,PageAbout},{SubChallenges,PageChallenges},{SubJobs,PageJobs}};
constexpr int SubRow=58;   // the height of the row of tiles above the pages of one tab
int scrollY[Pages]={},contentBottom=0,viewportH=0,contentTop=0,logicalW=0,logicalH=0,maxScroll=0;
std::vector<int> headingIds;                  // static headings: a hairline runs from the text to the right edge (paintRules)
std::wstring helpTexts[Pages];                // what the help strip shows on each page (helpFor, setHelpText)
HWND makeControl(HWND parent,int id,const wchar_t* klass,const wchar_t* label,DWORD style,bool visible){
    bool edit=wcscmp(klass,L"EDIT")==0,list=wcscmp(klass,L"LISTBOX")==0,combo=wcscmp(klass,L"COMBOBOX")==0,plain=wcscmp(klass,L"STATIC")==0;
    if(list){style&=~DWORD(WS_BORDER);style|=LBS_OWNERDRAWFIXED|LBS_HASSTRINGS|LBS_NOINTEGRALHEIGHT;}   // drawn by theme_win.h, strings kept for LB_GETTEXT
    if(combo)style|=CBS_OWNERDRAWFIXED|CBS_HASSTRINGS;
    auto h=CreateWindowExW(0,klass,label,WS_CHILD|WS_CLIPSIBLINGS|(visible?WS_VISIBLE:0)|(plain?0:WS_TABSTOP)|style,0,0,0,0,parent,reinterpret_cast<HMENU>(INT_PTR(id)),nullptr,nullptr);
    SendMessageW(h,WM_SETFONT,reinterpret_cast<WPARAM>(ui::state().body),TRUE);
    if(edit){SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(ui::px(8),ui::px(8)));ui::subclassEdit(h);}
    if(list)ui::skin(h);
    if(combo)ui::subclassCombo(h);
    if(wcscmp(klass,L"BUTTON")==0)ui::subclassButton(h);
    return h;
}
HWND control(int page,int id,const wchar_t* klass,const wchar_t* label,DWORD style=0){auto h=makeControl(window,id,klass,label,style,false);controls[page].push_back(h);return h;}
void label(int page,int id,const wchar_t* s){control(page,id,L"STATIC",s,SS_LEFT);}
void dim(int id){ui::kind(child(id),ui::Kind::Dim);}
void heading(int page,int id,const wchar_t* s){auto h=control(page,id,L"STATIC",s,SS_LEFT);ui::kind(h,ui::Kind::Heading);headingIds.push_back(id);}
// Moves a control to (x,y,w,h) of the page (logical pixels). Fields (edits, lists, drop-downs) sit 2 px inside the frame.
void place(int id,int x,int y,int w,int h){
    HWND c=child(id);if(!c)return;
    contentBottom=std::max(contentBottom,y+h);
    auto k=ui::className(c);bool field=ui::isField(k);int inset=field?ui::fieldInset():0;
    int X=ui::px(x)+inset,Y=ui::px(contentTop+y)-ui::px(scrollY[selectedTab])+inset,W=ui::px(w)-2*inset,H=ui::px(h)-2*inset;   // the scroll is rounded on its own: every control moves by the same amount
    if(std::find(headingIds.begin(),headingIds.end(),id)!=headingIds.end())W=std::min(W,ui::textWidth(text(c),ui::state().heading)+ui::px(6));   // as wide as its text: the window paints the hairline after it
    if(k==L"ComboBox"){ui::placeCombo(c,X,Y,W,H);return;}
    if(ui::isAt(c,X,Y,W,H))return;   // where it already is: nothing to repaint
    SetWindowPos(c,nullptr,X,Y,W,H,SWP_NOZORDER|SWP_NOACTIVATE|(k==L"Edit"?SWP_FRAMECHANGED:0));
}
// The option text (options_text.h): each control that is not a label is known by its identifier, a tooltip answers from
// that name, and updateHelp shows the same text in the help strip. `control(page,Identifier,...)` stays the one way to add one.
std::map<int,std::string> controlNames;
HWND tips=nullptr;
std::wstring tipText;
// A check box or radio button says in its own label how far its feature is: "New - please test" or "In development"
// (options_text.h). The style and mode tiles are too narrow for it: their help line and the style text say it.
std::wstring withBadge(const char* name,const wchar_t* klass,const wchar_t* text,DWORD style){
    std::wstring shown=text?text:L"";
    auto kind=style&BS_TYPEMASK;
    if(wcscmp(klass,L"BUTTON")||(kind!=BS_AUTOCHECKBOX&&kind!=BS_AUTORADIOBUTTON)||!strncmp(name,"Style",5)||!strncmp(name,"Sub",3)||!strcmp(name,"Host")||!strcmp(name,"Join")||!strcmp(name,"Solo")||!strcmp(name,"Normal")||!strcmp(name,"PubChoice"))return shown;   // the mode tiles too
    auto o=launcher::optiontext::forControl(name);
    if(!o)return shown;
    auto badge=launcher::optiontext::badge(*o);
    if(!badge.empty())shown+=L"  ("+wtext(badge)+L")";
    return shown;
}
HWND controlNamed(const char* name,int page,int id,const wchar_t* klass,const wchar_t* text,DWORD style=0){
    auto h=control(page,id,klass,withBadge(name,klass,text,style).c_str(),style);
    if(wcscmp(klass,L"STATIC")){
        controlNames[id]=name;
        if(tips){TOOLINFOW ti{};ti.cbSize=sizeof(ti);ti.uFlags=TTF_IDISHWND|TTF_SUBCLASS;ti.hwnd=window;ti.uId=reinterpret_cast<UINT_PTR>(h);ti.lpszText=LPSTR_TEXTCALLBACKW;SendMessageW(tips,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&ti));}
    }
    return h;
}
#define control(page,id,...) controlNamed(#id,page,id,__VA_ARGS__)
void show(int id,bool yes){ShowWindow(child(id),yes?SW_SHOW:SW_HIDE);}
// The height (logical) a label needs when wrapped to logical width w; an option (check box or radio) also keeps its row height.
std::wstring said(std::wstring t){if(!common::tongue::foreign())return t;t.erase(std::remove(t.begin(),t.end(),L'\r'),t.end());return wtext(launcher::face::say(utf8(t)));}   // as it will be read: another language is longer
int wrapH(int id,int w){auto c=child(id);auto t=said(text(c));if(t.empty())return 0;return ui::lg(ui::textHeight(t,ui::px(w),ui::fontOf(ui::kindOf(c))))+4;}
int optionH(int id,int w){auto t=said(text(child(id)));if(t.empty())return th::sizes.checkRow;return std::max<int>(th::sizes.checkRow,ui::lg(ui::textHeight(t,ui::px(w-32),ui::state().body))+10);}
// The play style and the consequences (advice.h).
namespace ad=launcher::advice;
ad::Set adviceSet(){return ad::Set{groupChoices,quickChat};}
void takeStyle(ad::Style st){auto a=ad::apply(st,adviceSet());groupChoices=a.choices;quickChat=a.quickChat;}
const std::pair<int,ad::Style> StyleTiles[]={{StyleStory,ad::Style::Story},{StyleTogether,ad::Style::Together},{StyleOwn,ad::Style::Own}};
const std::pair<int,const char*> StyleLists[]={{StoryFinish,"story_finish"},{StoryEarly,"story_early_finish"},{StoryLead,"story_lead"},{CutsceneSkip,"cutscene_skip"},{CutsceneWatch,"cutscene_watch"},{SuitColor,"suit_color"}};
const std::pair<int,const char*> StyleSwitches[]={{EnemyAuth,"group_enemy_authority"},{QuickChatBox,"quick_chat"},{Spectate,"spectate"},{StoryBosses,"group_bosses"},{FightsBox,"group_fights"}};
int effectId(const std::string& key){auto& v=ad::settings();for(size_t i=0;i<v.size();++i)if(v[i].key==key)return EffectBase+int(i);return 0;}
// The choices as the controls show them (after a style, and when the page is made).
void showChoices(){
    auto a=adviceSet();
    for(auto& l:StyleLists){auto x=ad::setting(l.second);auto now=ad::valueOf(a,l.second);for(size_t i=0;i<x->values.size();++i)if(x->values[i].value==now)SendMessageW(child(l.first),CB_SETCURSEL,WPARAM(i),0);InvalidateRect(child(l.first),nullptr,FALSE);}
    for(auto& b:StyleSwitches)SendMessageW(child(b.first),BM_SETCHECK,ad::valueOf(a,b.second)=="1"?BST_CHECKED:BST_UNCHECKED,0);
    for(auto& e:ExtraControls)SendMessageW(child(e.first),BM_SETCHECK,ad::valueOf(a,e.second)=="1"?BST_CHECKED:BST_UNCHECKED,0);
}
// My character (group_features.h): the drop-down lists Recommended, then All characters (experimental) sorted by label. A row that is
// not offered, or that the last server's rule does not allow, is drawn grey (item data 2) and cannot be chosen; its reason is in the note.
struct CharacterRow {std::string key,why;bool heading=false,usable=true;};
std::vector<CharacterRow> characterRows;std::string characterRowsFor="\x01",characterWhy;   // the server rule the rows were made for
std::string characterRuleNow(){return haveStrand?strandSession.serverCharacters:std::string();}
void fillCharacters(){
    auto rule=characterRuleNow();
    if(rule==characterRowsFor&&!characterRows.empty())return;
    characterRowsFor=rule;characterRows.clear();
    auto list=launcher::characterEntries(rule);
    auto combo=child(MyCharacter);SendMessageW(combo,CB_RESETCONTENT,0,0);
    auto add=[&](const CharacterRow& r,const std::string& text){
        characterRows.push_back(r);auto at=SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wtext(text).c_str()));
        SendMessageW(combo,CB_SETITEMDATA,WPARAM(at),r.heading?1:r.usable?0:2);};
    add({"","",true,false},"Recommended");
    for(auto& e:list)if(e.key=="sam"||e.recommended)add({e.key,e.why,false,e.usable},e.label+(e.usable?"":" ("+e.why+")"));
    add({"","",true,false},"All characters (experimental)");
    for(auto& e:list)if(e.key!="sam"&&!e.recommended)add({e.key,e.why,false,e.usable},e.label+(e.usable?"":" ("+e.why+")"));
}
// The row the saved pick sits on (Sam when the pick cannot be kept), and the note under the drop-down.
void showCharacter(){
    fillCharacters();
    auto pick=launcher::resolveCharacter(groupChoices.myCharacter,characterRuleNow());
    for(size_t i=0;i<characterRows.size();++i)if(!characterRows[i].heading&&characterRows[i].key==pick.key){SendMessageW(child(MyCharacter),CB_SETCURSEL,WPARAM(i),0);break;}
    InvalidateRect(child(MyCharacter),nullptr,FALSE);
    {auto c=child(JoinerCargo);if(SendMessageW(c,CB_GETCOUNT,0,0)!=4){SendMessageW(c,CB_RESETCONTENT,0,0);
        for(auto name:{L"Ask me in the game",L"Keep the host's cargo",L"Story cargo and gear only",L"Put aside what the host carries"})SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));}
     SendMessageW(c,CB_SETCURSEL,groupChoices.joinerCargo=="merge"?3:groupChoices.joinerCargo=="order"?2:groupChoices.joinerCargo=="host"?1:0,0);}
    {auto c=child(TakeGear);if(SendMessageW(c,CB_GETCOUNT,0,0)!=3){SendMessageW(c,CB_RESETCONTENT,0,0);
        for(auto name:{L"Keep my own",L"Both",L"Use the gear of that save"})SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));}
     SendMessageW(c,CB_SETCURSEL,groupChoices.takeGear=="save"?2:groupChoices.takeGear=="both"?1:0,0);}
    SendMessageW(child(ShowCharacters),BM_SETCHECK,groupChoices.showCharacters?BST_CHECKED:BST_UNCHECKED,0);
    SendMessageW(child(SelfCharacter),BM_SETCHECK,groupChoices.selfCharacter?BST_CHECKED:BST_UNCHECKED,0);
    std::string note=groupChoices.selfCharacter?"Others see you as this character, and so do you.":"Others see you as this character. You still see yourself as Sam.";
    if(!pick.note.empty())note+=" "+pick.note;
    if(!characterWhy.empty())note+=" "+characterWhy;
    set(298,wtext(note));
}
// The strip at the foot of every page: one or two lines that explain what is on screen (the text is set per page by helpFor
// and shown by setHelpText; empty hides nothing, the strip keeps its place).
void setHelpText(const std::wstring& s){auto c=child(HelpLine);if(c&&text(c)!=s)SetWindowTextW(c,s.c_str());}
[[maybe_unused]] void helpFor(int page,const std::wstring& s){if(page>=0&&page<Pages){helpTexts[page]=s;if(page==selectedTab)setHelpText(s);}}
// Where this player's co-op saves are, and whose they are. The account is the one signed in to Steam (the Steam copy's
// number), or the one the Epic or Xbox copy made its save folder for (docs/design/epic.md, xbox.md); without Steam running
// the Steam number is the only account folder the co-op saves (or, failing that, the ordinary saves) have.
bool epicCopy();bool xboxCopy();
fs::path coopGame(const saves::Account& a){return saves::gameFolder(a.store,saves::coopRoot(a,options.data));}
fs::path ordinaryGame(const saves::Account& a){return saves::gameFolder(a.store,saves::profileRoot(a,known(FOLDERID_LocalAppData)));}
saves::Account gameAccount(){
    if(epicCopy()) {
        // Nothing is read from the Epic launcher: the game made its save folder on its first start, named by the account id.
        auto none=saves::Account::unknownEpic();
        auto found=saves::newestEpicAccount({coopGame(none),ordinaryGame(none)});
        return found?*found:none;
    }
    if(xboxCopy()) {
        auto none=saves::Account::unknownXbox();
        auto found=saves::newestXboxAccount({coopGame(none),ordinaryGame(none)});
        return found?*found:none;
    }
    DWORD value=0,size=sizeof(value);
    if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam\\ActiveProcess",L"ActiveUser",RRF_RT_REG_DWORD,nullptr,&value,&size)==ERROR_SUCCESS&&value)return saves::Account(uint32_t(value));
    saves::Account steam;
    for(auto& folder:{coopGame(steam),ordinaryGame(steam)}){auto found=saves::accounts(folder);if(found.size()==1)return saves::Account(found[0]);}
    return steam;
}
// The name this PC's Steam last played under; "" for another store's copy or none.
std::string steamName(){
    if(epicCopy()||xboxCopy())return {};
    wchar_t v[128]{};DWORD size=sizeof v;
    return RegGetValueW(HKEY_CURRENT_USER,L"Software\\Valve\\Steam",L"LastGameNameUsed",RRF_RT_REG_SZ,nullptr,v,&size)==ERROR_SUCCESS?utf8(v):std::string();}
uint32_t steamAccount(){auto a=gameAccount();return a.store==saves::Store::Steam?a.steam:0;}   // the Steam number: 0 for another store's copy or none
// The chosen game folder is the Epic Games Store copy (docs/design/epic.md): its saves belong to the Epic account and it
// signs in to a group server by this install's key.
bool epicCopy(){try{return install::gameExe(fs::path(gameFolder)).store==install::Store::Epic;}catch(const std::exception& e){launcher::logSwallow("looking at the game folder",e);return false;}}
// The Xbox app's copy (docs/design/xbox.md): started by the Xbox app, with its saves in its package's folder.
bool xboxCopy(){try{return install::gameExe(fs::path(gameFolder)).store==install::Store::Xbox;}catch(const std::exception& e){launcher::logSwallow("looking at the game folder",e);return false;}}
const char* storeName(){return epicCopy()?"Epic":xboxCopy()?"Xbox":"Steam";}
saves::Store saveStore(){return epicCopy()?saves::Store::Epic:xboxCopy()?saves::Store::Xbox:saves::Store::Steam;}
std::string noAccount(){return saves::unknownWhy(saveStore());}
fs::path coopAccount(){auto a=gameAccount();if(!a.known())throw std::runtime_error(noAccount());return coopGame(a)/a.folder();}
std::optional<saves::Checkpoint> ownSave(){try{return saves::newest(coopAccount());}catch(const std::exception& e){launcher::logSwallow("reading the own save",e);return std::nullopt;}}
void importSaves(HWND h){
    if(!backupAllowed(gameRunning(gameFolder)))throw std::runtime_error("Close the game before copying saves.");
    auto id=gameAccount();if(!id.known())throw std::runtime_error(noAccount());
    auto from=ordinaryGame(id)/id.folder(),to=coopGame(id)/id.folder();
    bool have=bool(saves::newest(to));
    if(say(h,have?L"Copy your ordinary Death Stranding saves into co-op?\n\nYour current co-op saves move to a backups folder. Your ordinary saves are only read, never changed."
                         :L"Copy your ordinary Death Stranding saves into co-op?\n\nYour ordinary saves are only read, never changed.",L"Copy my saves",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
    auto aside=options.data/"backups"/("before-import-"+std::to_string(std::time(nullptr)));
    int copied=saves::importOrdinary(from,to,aside);afterSavesChanged();
    say(h,(std::to_wstring(copied)+L" save(s) copied into co-op. Continue in the game loads the newest."+(have?L"\n\nEarlier co-op saves: "+aside.wstring():L"")).c_str(),L"Copy complete",MB_OK);
}
// Checkpoints the re-sign damaged before 2026-11-24 (testsaves.h repairCoopSaves): repaired at each start while the
// game is closed (any copy of ds.exe: it could be writing a save), every one in the diagnostic log, the damaged files
// kept in backups.
void repairSaves(HWND h){
    if(!backupAllowed(gameRunning(gameFolder,true)))return;
    auto r=testsaves::repairCoopSaves(options.data,std::time(nullptr));
    for(auto& line:r.lines)diagnostic.Line("save repair: "+line+" (the damaged file is in backups\\"+r.aside.filename().string()+")");
    if(r.count)say(h,wtext(std::to_string(r.count)+" co-op save(s) that the game called corrupted are repaired: their last bytes were damaged when they "
        "were signed for a Steam account (test saves from 0.1.0-alpha.1). The damaged copies are in backups\\"+r.aside.filename().string()+".").c_str(),
        L"Co-op saves repaired",MB_OK|MB_ICONINFORMATION);
}
// Test saves (testsaves.h): the pack beside the launcher (or --test-saves-pack), listed on the Saves tab.
fs::path testPackGiven;                       // --test-saves-pack PATH: a pack somewhere else
std::optional<testsaves::Pack> testPack;std::string testPackNote;
std::optional<fs::path> testPackPath(){if(!testPackGiven.empty())return testPackGiven;return testsaves::find(executable.parent_path());}
std::string testSaveText(int index){
    if(!testPack||index<0||size_t(index)>=testPack->sets.size())return testPackNote;
    auto& s=testPack->sets[size_t(index)];std::string facts;
    if(s.episode)facts+="Episode "+std::to_string(s.episode);
    if(!s.playTime.empty())facts+=(facts.empty()?"":", ")+s.playTime+" played";
    return s.title+(facts.empty()?"":"\n"+facts)+(s.description.empty()?"":"\n\n"+s.description)+(s.source.empty()?"":"\n\nFrom: "+s.source);
}
void showTestSave(){auto i=int(SendMessageW(child(TestList),LB_GETCURSEL,0,0));set(213,wtext(testSaveText(i)));EnableWindow(child(UseTest),testPack&&i>=0);}
void loadTestSaves(){
    testPack.reset();SendMessageW(child(TestList),LB_RESETCONTENT,0,0);
    auto where=testPackPath();
    if(!where)testPackNote="No test saves yet. Get test saves... opens the release page: download openstrand-test-saves-<version>.zip and put it beside the launcher (no need to extract it).";
    else try{testPack=testsaves::Pack::open(*where);testPackNote="Choose a test save.";}catch(const std::exception& e){testPackNote=e.what();}
    if(testPack)for(auto& s:testPack->sets)SendMessageW(child(TestList),LB_ADDSTRING,0,reinterpret_cast<LPARAM>(wtext(s.title).c_str()));
    if(testPack&&!testPack->sets.empty())SendMessageW(child(TestList),LB_SETCURSEL,0,0);
    showTestSave();
}
void useTestSave(HWND h){
    auto i=int(SendMessageW(child(TestList),LB_GETCURSEL,0,0));if(!testPack||i<0||size_t(i)>=testPack->sets.size())return;
    auto set=testPack->sets[size_t(i)];
    if(!backupAllowed(gameRunning(gameFolder)))throw std::runtime_error("Close the game before using a test save.");
    if(say(h,wtext("Use the test save \""+set.title+"\"?\n\nYour current co-op saves move to a backups folder (never deleted). The test save is signed for your "+storeName()+" account. Your ordinary "+storeName()+" saves are not touched.").c_str(),L"Use this test save",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
    auto o=testsaves::useCommand(testPack->location(),set.id,options.data,known(FOLDERID_LocalAppData),gameAccount(),backupAllowed(gameRunning(gameFolder)),std::time(nullptr));
    if(o.code!=testsaves::ExitOk)throw std::runtime_error(o.message);
    afterSavesChanged();
    say(h,wtext(o.message+"\n\nStart the game with Play solo, Host or Join.").c_str(),L"Test save ready",MB_OK);
}
// Setup: the package this launcher was started from goes into the game, by the install logic Setup uses too
// (install.h). Asked once per start while needed. The launcher's own folder stays where it is (Setup's install puts a
// copy into the co-op data folder's app folder).
install::Layout ownLayout(){return install::Layout{executable.parent_path(),gameFolder,options.data,false};}
std::wstring lines(const std::vector<std::string>& v){std::wstring out;for(auto& s:v)out+=L"\n\n"+wtext(s);return out;}
void offerSetup(HWND h){
    if(options.direct||gameFolder.empty())return;
    auto l=ownLayout();
    if(!fs::is_regular_file(l.package/install::ManifestName))return;   // a development build: no package beside the launcher
    auto r=install::status(l);
    if(r.state==install::State::Conflict){say(h,(L"OpenStrand cannot be installed into this game folder yet."+lines(r.problems)).c_str(),L"OpenStrand setup",MB_OK|MB_ICONWARNING);return;}
    if(r.state!=install::State::NotInstalled&&r.state!=install::State::UpdateAvailable&&r.state!=install::State::NeedsRepair)return;
    std::wstring ask=std::wstring(r.state==install::State::UpdateAvailable?L"Update OpenStrand in your game to this package's version?":r.state==install::State::NeedsRepair?L"Repair OpenStrand in your game?":L"Install OpenStrand into your game?")
        +L"\n\nGame: "+gameFolder+L"\nCo-op data and saves: "+options.data.wstring()
        +L"\n\nIt adds one file (avrt.dll) to the game folder; no file of the game is replaced, and your ordinary saves are not touched.";
    if(say(h,ask.c_str(),L"OpenStrand setup",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
    install::install(l,[&]{return gameRunning(gameFolder);});
    say(h,L"Installed. Choose Host, Join or Play solo.\n\nTo remove it later: About, Remove OpenStrand from the game.",L"OpenStrand setup",MB_OK);
}
void removeSetup(HWND h){
    if(say(h,L"Remove OpenStrand from the game folder?\n\nYour co-op saves and settings are kept.",L"Remove OpenStrand",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
    auto u=install::uninstall(ownLayout(),[&]{return gameRunning(gameFolder);});
    std::wstring done=L"Removed. The game starts without OpenStrand.";
    if(!u.kept.empty())done=L"Removed, except files changed since they were installed (left in place):"+lines(u.kept);
    if(!u.foreign.empty())done+=L"\n\nLeft alone (not OpenStrand's files):"+lines(u.foreign);
    say(h,done.c_str(),L"Remove OpenStrand",MB_OK);
}
// Setup's verbs, without a window (../dist/openstrand-setup.ps1 runs them; co-op mod standard J9):
//   --setup status [--json] [<game folder>]   without a folder: every install found in the Steam libraries
//   --setup install <game folder> --yes | --setup uninstall <game folder> --yes
// The package is this launcher's folder; the files go to the game folder and %LOCALAPPDATA%\OpenStrand, the
// launcher with its package into its app folder. Exit codes as install.h Exit: 0 done, 1 failed, 2 usage, 3 unsupported
// game build, 4 the game is running.
void out(HANDLE h,const std::string& s){DWORD n=0;if(h&&h!=INVALID_HANDLE_VALUE)WriteFile(h,s.data(),DWORD(s.size()),&n,nullptr);}
std::string plain(const install::Report& r){std::string s=std::string(install::stateName(r.state))+" ("+install::button(r.state)+")\n";for(auto& p:r.problems)s+="  "+p+"\n";return s;}
int setupVerb(int argc,wchar_t** argv,const install::Migration& migration){
    HANDLE so=GetStdHandle(STD_OUTPUT_HANDLE),se=GetStdHandle(STD_ERROR_HANDLE);
    bool json=false,yes=false;std::vector<std::wstring> rest;fs::path data=known(FOLDERID_LocalAppData)/install::DataFolder;
    for(int i=2;i<argc;++i){std::wstring a=argv[i];if(a==L"--json")json=true;else if(a==L"--yes")yes=true;
        else if(a==L"--data-dir"&&i+1<argc)data=argv[++i];   // tests only: a scratch data folder instead of the player's
        else rest.push_back(a);}
    auto usage=[&](const char* why){out(se,std::string(why)+"\nUse: --setup status [--json] [<game folder>] | --setup install <game folder> --yes | --setup uninstall <game folder> --yes\n");return int(install::Usage);};
    if(rest.empty())return usage("No setup verb.");
    wchar_t self[32768];if(!GetModuleFileNameW(nullptr,self,32768))return install::Failed;
    install::Layout l{fs::path(self).parent_path(),{},data,true};
    try {
        if(rest[0]==L"status") {
            if(rest.size()>2)return usage("status takes one game folder at most.");
            if(rest.size()==2) {
                l.game=rest[1];auto r=install::status(l);out(so,json?install::reportJson(r)+"\n":plain(r));
                using S=install::State;
                return r.state==S::UnsupportedBuild?install::UnsupportedBuild:r.state==S::UpToDate||r.state==S::NotInstalled||r.state==S::UpdateAvailable||r.state==S::ByModManager?install::Ok:install::Failed;
            }
            std::string list;
            for(auto& g:installedGames()){l.game=g;auto r=install::status(l);list+=json?(list.empty()?"":",")+install::reportJson(r):utf8(g.wstring())+": "+plain(r);}
            out(so,json?"{\"schema\":1,\"games\":["+list+"]}\n":list.empty()?"No DEATH STRANDING DIRECTOR'S CUT found in the Steam libraries.\n":list);
            return install::Ok;
        }
        if(rest[0]==L"install"||rest[0]==L"uninstall") {
            if(rest.size()!=2)return usage("Give the game folder.");
            if(!yes)return usage("install and uninstall need --yes.");
            // The data folder still under its earlier name (the old launcher or the game kept it): nothing to install into.
            if(migration.result==install::Migration::Result::Busy||migration.result==install::Migration::Result::Refused){out(se,migration.message+"\n");return migration.result==install::Migration::Result::Busy?install::GameRunning:install::Failed;}
            l.game=rest[1];auto running=[&]{return gameRunning(l.game);};
            if(rest[0]==L"install"){auto r=install::install(l,running);try{install::pruneUnpacked(l);}catch(...){}out(so,json?install::reportJson(r)+"\n":plain(r));return install::Ok;}
            auto u=install::uninstall(l,running);
            auto array=[](const std::vector<std::string>& v){json::Value a=json::Value::array();for(auto& s:v)a.push(s);return a;};
            json::Value r=json::Value::object();r.set("removed",array(u.removed));r.set("kept",array(u.kept));r.set("foreign",array(u.foreign));
            out(so,json?r.dump()+"\n":"removed "+std::to_string(u.removed.size())+" files"+(u.kept.empty()?std::string():"; kept (changed since install): "+std::to_string(u.kept.size()))+"\n");
            return u.kept.empty()?install::Ok:install::Failed;
        }
        return usage("Unknown setup verb.");
    }catch(const install::Error& e){out(se,std::string(e.what())+"\n");return e.code;}
    catch(const std::exception& e){out(se,std::string(e.what())+"\n");return install::Failed;}
}
#include "setup_window.h"
// launcher.ini: the [launcher] settings, and a [server-ID] section per group server with the player's choices there.
std::string readIni(){return launcher::settings::read(settingsFile);}
// The file as a read-modify-write caller needs it: an unreadable launcher.ini throws, so nothing is written back from "" (the
// saved servers and the job queue would be dropped). readIni() is for readers, which fall back to their defaults.
std::string readIniForChange(){return readSettingsFile(settingsFile);}
launcher::startwatch::Watch startWatch;int64_t startedAt=0;   // what became of pressing Play (startwatch.h), and when that was
void watchStart(){if(options.prepareOnly)return;startedAt=int64_t(std::time(nullptr));startWatch.begin(startedAt,storeName());}
void jobLaunched(const Session& s){
    watchStart();
    try{auto before=readIniForChange(),after=jobs::launched(before,s,!options.prepareOnly);
        if(after!=before)atomicWrite(settingsFile,after);
    }catch(const std::exception& e){diagnostic.Line(std::string("job queue not updated: ")+e.what());}
}
void writeSettings(){
    launcher::settings::Pairs more;
    for(auto& kv:pf::hostPairs(hostSet))more.push_back(std::move(kv));
    for(auto& kv:pl::settingPairs(directorySetting))more.push_back(std::move(kv));
    for(auto& kv:ds::voice::settingsPairs(voiceSettings))more.push_back(std::move(kv));
    for(auto& kv:update::settingsPairs(updateSettings))more.push_back(std::move(kv));
    for(auto& kv:launcher::groupChoicesPairs(groupChoices))more.push_back(std::move(kv));
    auto done=launcher::settings::save(settingsFile,saved,utf8(player),utf8(gameFolder),std::move(more));
    if(!done.ok)diagnostic.Line(done.note);
}
void saveSettings(){if(!initializing)writeSettings();}
// A headless report (one line of JSON): to standard output for "-", else to that file.
void writeReport(const std::string& where,const std::string& line){
    if(where=="-"){DWORD n=0;HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);if(out&&out!=INVALID_HANDLE_VALUE&&!WriteFile(out,line.data(),DWORD(line.size()),&n,nullptr))launcher::logSwallow("headless report: writing to standard output","Windows error "+std::to_string(GetLastError()));return;}
    std::ofstream f(where,std::ios::binary|std::ios::trunc);f<<line;if(!f)throw std::runtime_error("Cannot write the report file.");}
// Group play: this launcher's player number, made once and kept (never the Steam id), and the key of the group this
// player hosts, made the first time it is needed and kept, so the group's invite stays good between sessions.
uint64_t settingNumber(const wchar_t* key){wchar_t b[32];GetPrivateProfileStringW(L"launcher",key,L"",b,32,settingsFile.c_str());auto v=utf8(b);
    return !v.empty()&&v.size()<=15&&v.find_first_not_of("0123456789")==std::string::npos?std::stoull(v):0;}
void identity(){
    playerNumber=settingNumber(L"player_id");auto key=settingNumber(L"group_secret");groupSecret=key<=UINT32_MAX?uint32_t(key):0;
    if(!playerIdValid(playerNumber)){playerNumber=playerId((uint64_t(random32())<<32)|random32());writeSettings();}
    keys=playerKeys(options.data/"player.key");   // made once; on servers that take keys it is this player
}
// A group server as this launcher talks to it: the account the game signs in as, and this install's key for signing.
strand::Target targetOf(const Session& s){auto t=strand::target(s,steamAccount());t.noSteam=epicCopy()?"Epic Games":xboxCopy()?"Xbox app":"";t.keys=&keys;return t;}
// The host's group settings as the server's rule play_style, which a joining launcher reads before it starts the game. Never
// in the way of the start: an older server, or a call that fails, is said and each player's own settings apply.
void shareStyle(const Session& s,const strand::Policy& rules){
    styleNote.clear();
    auto now=rules.value("play_style");
    if(now.empty()){if(styleForAll)styleNote=" The running group server is older: friends choose their own play style.";return;}
    auto want=styleForAll?launcher::advice::rule(launcher::advice::Set{s.choices,s.quickChat}):std::string("players");
    if(!styleForAll&&!styleWasSet)return;   // a rule the owner set in another way stays
    bool ok=now==want;std::string why;
    if(!ok)try{
        auto t=targetOf(s);auto send=strand::transport(t);strand::Policy fresh;owner::Action a;a.kind="policy";a.sets={"play_style="+want};
        if(owner::available(s,keys)&&owner::connect(t,send,fresh,why)){auto done=owner::act(t,send,a);ok=done.ok;why=done.message;}
    }catch(const std::exception& e){why=e.what();}
    if(ok){if(styleWasSet!=styleForAll){styleWasSet=styleForAll;writeSettings();}if(styleForAll)styleNote=" Everyone who joins plays: "+launcher::advice::ruleWords(want)+".";}
    else styleNote=" Your play style could not be set for everyone"+(why.empty()?std::string():" ("+why+")")+": friends choose their own.";
    diagnostic.Line("play style: "+want+(ok?" set":" not set: "+why));
}
// Something to play besides the story, as the host chose it: the server's rule open_play. Never in the way of the start.
void shareWorld(const Session& s,strand::Policy& rules){
    const auto sets=pf::worldRules(hostSet,rules.value("open_play"),rules.value("jobs"));std::string why;bool ok=true;
    if(!sets.empty()){ok=false;try{
        auto t=targetOf(s);auto send=strand::transport(t);strand::Policy fresh;owner::Action a;a.kind="policy";a.sets=sets;
        if(owner::available(s,keys)&&owner::connect(t,send,fresh,why)){auto done=owner::act(t,send,a);ok=done.ok;why=done.message;if(ok&&owner::connect(t,send,fresh,why))rules=fresh;}
    }catch(const std::exception& e){why=e.what();}
        diagnostic.Line(std::string("something to play for everyone: ")+(hostSet.world?"on":"off")+(ok?"":" not set: "+why));}
    if(ok&&!rules.value("open_play").empty()&&hostSet.worldWasSet!=hostSet.world){hostSet.worldWasSet=hostSet.world;writeSettings();}
    if(!ok&&hostSet.world)styleNote+=" The quests and events could not be turned on"+(why.empty()?std::string():" ("+why+")")+".";
}
// The host's own game on the server his launcher just started: on a server that takes keys, its ticket and relay token.
void hostIdentity(Session& s){
    auto t=targetOf(s);strand::Passes p;bool keyed=false;std::string why;
    strand::Policy rules;
    const bool serverHere=!options.prepareOnly||options.hostServer;   // this launcher started the group's server (launch_win.h)
    if(!strand::hostPassesOwn(t,strand::transport(t),serverHere?20:1,p,keyed,why,&rules,[&]{return serverHere&&replaceWorldServer(options,s);})){if(options.prepareOnly&&!options.hostServer&&!s.publishJobs)return;throw std::runtime_error(why);}
    shareStyle(s,rules);shareWorld(s,rules);
    // The rule open_play may be on only since a moment ago: his own game gets the jobs like everybody's.
    if(rules.value("open_play")=="on"){std::string token,none;if(strand::openJobToken(t,strand::transport(t),rules,token,none))p.jobToken=token;else diagnostic.Line("no jobs for the host's own game: "+none);}
    strand::usePolicy(s,rules);   // what his server's rules say: test mode, something to play
    if(keyed)strand::usePasses(s,p);
    strand::useJobToken(s,p);
    strand::useNoticeToken(s,p);   // what his game is told about his builds there, when the server gave a token
    if(serverHere)catchUpHost(s,rules);
    prepareFinishContext(s,rules,true);
}
// The host's newest save on his server before his game starts (Shared story): a friend who joins at once, or whose
// launcher looks before the window's sharing rounds have sent it, starts from it the first time (the owner's default) and
// plays the group's story. The window's rounds go on from there (beginSharing, shareTick). Never in the way of the start.
void shareBeforeStart(const Session& s){
    // The server learns the host's play style first (with no save of the host's there yet, a first-time joiner joins the group's playthrough
    // when the host plays the shared story: a New Game together), then the host's newest save goes up when there is one.
    try{std::string why;auto t=targetOf(s);if(!storysave::announceStyle(t,strand::transport(t),hostSet.story==pf::Story::Shared,why))diagnostic.Line("host play style not told to the server: "+why);}
    catch(const std::exception& e){diagnostic.Line(std::string("host play style not told to the server: ")+e.what());}
    if(hostSet.story!=pf::Story::Shared)return;
    storysave::Publisher publisher;std::string resetSeen,covered;pf::PublishResult r;
    try{
        for(int look=0;look<4;++look){   // the publisher sends a save two looks agree on (storysave.h)
            auto mine=ownSave();if(!mine){diagnostic.Line("shared story at the start: no save of the host's yet");return;}
            auto file=coopAccount()/mine->folder/"checkpoint.dat";auto t=targetOf(s);auto fetch=strand::transport(t);
            r=ff::sharingRound(publisher,t,fetch,finishContext,finishMod(),coopAccount(),mine,file,int64_t(std::time(nullptr)),false,false,localOffset(int64_t(std::time(nullptr))),resetSeen,covered);
            if(pf::settled(r.what))break;
            Sleep(250);
        }
    }catch(const std::exception& e){r.what=pf::Shared::Failed;r.message=e.what();}
    diagnostic.Line("shared story at the start: "+std::string(r.what==pf::Shared::Uploaded?"sent":r.what==pf::Shared::Unchanged?"the server has it":r.what==pf::Shared::NoSave?"no save":r.what==pf::Shared::RuleOff?"story_save is off":r.what==pf::Shared::Failed?"failed":"not yet")+(r.message.empty()?"":": "+r.message));
}
uint32_t groupKey(){if(!groupSecret){groupSecret=random32();writeSettings();}return groupSecret;}
// Whether the save this start loads is another player's: the active playthrough still holds the host's save as taken (playthroughs.h stillHostCopy).
std::string hostGenerationOf(const saves::Account& account){try{return store&&store->ok()&&account.known()&&!on::isReady(*store)?store->hostGeneration(store->active(),account):std::string();}catch(const std::exception& e){launcher::logSwallow("reading the host save's id",e);return {};}}
bool loadsHostSave(const saves::Account& account){try{return store&&store->ok()&&account.known()&&store->stillHostCopy(store->active(),account);}catch(const std::exception& e){launcher::logSwallow("reading whether the save is the host's",e);return false;}}
// The launcher's language: the player's choice, else the one of Windows; a translator's own table beside the data counts more (../common/tongue.h).
void useLanguage(){
    if(saved.language.size()>16||saved.language.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-")!=std::string::npos)saved.language.clear();   // launcher.ini edited by hand: the game's settings take a code only
    std::string code=saved.language;
    if(code.empty()){wchar_t name[LOCALE_NAME_MAX_LENGTH]={};if(GetUserDefaultLocaleName(name,LOCALE_NAME_MAX_LENGTH)>0)code=common::tongue::closest(utf8(name));}
    std::string own;try{std::ifstream f(std::filesystem::path(settingsFile).parent_path()/"lang.tsv",std::ios::binary);if(f)own.assign(std::istreambuf_iterator<char>(f),{});if(own.size()>2*1024*1024)own.clear();}catch(const std::exception& e){launcher::logSwallow("lang.tsv",e);}
    if(!common::tongue::use(code,own)){saved.language.clear();common::tongue::use("en",own);}}
// Every text of the launcher names the mod's keys as the player chose them (common/ownkeys.h).
void useOwnKeys(){
    namespace ok=common::ownkeys;ok::use(ok::parse(groupChoices.ownKeys));
    if(ok::changed())common::tongue::finish([](const std::string& english,std::string said){return ok::words(english,std::move(said));});else common::tongue::finish(nullptr);}
Session chosenSession(){Session s;s.playAs=on::Ways[on::wayOf(saved.playAs)].key;s.language=saved.language;s.gameService=saved.gameService;auto me=gameAccount();s.account=steamAccount();s.noSteam=saveStore()!=saves::Store::Steam;s.lookFromOther=loadsHostSave(me);s.hostGeneration=hostGenerationOf(me);s.name=utf8(player);s.port=port;s.playerId=playerNumber;s.policy=groupPolicy;s.buildReceived=buildReceived;s.quickChat=quickChat;s.othersDrawn=othersDrawn;s.route=challenge;s.publishJobs=publishJobs;s.choices=groupChoices;jobs::use(s,jobs::remembered(readIni()));return s;}
void render();
// ---- A group server's rules (strand.h): the join screen and "My strand on this server", each a window of its own
// over the launcher, which is disabled while one is open. Built without being seen on a screen (README).
struct Popup {HWND h=nullptr;bool done=false;int result=0;std::function<void(int)> command;std::function<void(int,int)> notify;std::function<void()> tick;std::function<std::string(HWND)> help;HWND tips=nullptr;};   // tick: every 150 ms while it is open (a transfer, the game starting); help: the tooltip text of a control   // notify: id and the code of a list or drop-down's change
Popup* popup=nullptr;
LRESULT CALLBACK popupProcedure(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    try{
        if(msg==WM_COMMAND&&popup&&popup->h==h&&HIWORD(wp)==BN_CLICKED){popup->command(LOWORD(wp));return 0;}
        if(msg==WM_COMMAND&&popup&&popup->h==h&&HIWORD(wp)!=BN_CLICKED&&popup->notify){popup->notify(LOWORD(wp),HIWORD(wp));return 0;}
        if(msg==WM_CLOSE&&popup&&popup->h==h){popup->done=true;return 0;}
        if(msg==WM_TIMER&&popup&&popup->h==h&&popup->tick){popup->tick();return 0;}
        if(msg==WM_NOTIFY&&popup&&popup->h==h&&popup->tips&&reinterpret_cast<NMHDR*>(lp)->hwndFrom==popup->tips&&reinterpret_cast<NMHDR*>(lp)->code==TTN_GETDISPINFOW&&popup->help){
            static std::wstring tip;auto d=reinterpret_cast<NMTTDISPINFOW*>(lp);tip=wtext(popup->help(reinterpret_cast<HWND>(d->hdr.idFrom)));d->lpszText=tip.data();return 0;}
        {LRESULT out=0;if(ui::handle(h,msg,wp,lp,out))return out;}
        if(msg==WM_PAINT||msg==WM_PRINTCLIENT){ui::paintWindow(h,reinterpret_cast<HDC>(wp),[&](HDC dc){ui::paintFrames(h,dc);});if(ringControl&&GetParent(ringControl)==h)padnav::drawRing(h,ringControl);return 0;}
    }catch(const std::exception& e){say(h,wtext(e.what()).c_str(),L"OpenStrand - try again",MB_OK|MB_ICONERROR);}
    return DefWindowProcW(h,msg,wp,lp);
}
// A control of a pop-up at (x,y,w,h) in logical pixels (the same scaling and field frames as the pages).
HWND popupControl(HWND parent,int id,const wchar_t* klass,const wchar_t* label,DWORD style,int x,int y,int w,int h){
    auto c=makeControl(parent,id,klass,label,style,true);
    bool field=ui::isField(ui::className(c));int inset=field?ui::fieldInset():0;
    int X=ui::px(x)+inset,Y=ui::px(y)+inset,W=ui::px(w)-2*inset,H=ui::px(h)-2*inset;
    if(ui::className(c)==L"ComboBox")ui::placeCombo(c,X,Y,W,ui::px(th::sizes.field)-2*inset);   // the height the caller gave was the drop-down's: a face is one field tall
    else SetWindowPos(c,nullptr,X,Y,W,H,SWP_NOZORDER|SWP_NOACTIVATE|(ui::className(c)==L"Edit"?SWP_FRAMECHANGED:0));
    if(wcscmp(klass,L"BUTTON")==0&&(style&BS_TYPEMASK)==BS_DEFPUSHBUTTON&&wcscmp(label,L"Close")==0)ui::role(c,ui::Role::Secondary);   // Close is the default key, not the page's one action
    return c;}
// One popup until it is closed (Esc or the close box: result 0). Its owner (the launcher, or the popup it was opened
// from) waits meanwhile.
int runPopup(Popup& p,const wchar_t* title,int width,int height,const std::function<void(HWND)>& build){
    static bool registered=false;
    if(!registered){WNDCLASSW cls{};cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"OpenStrandPopup";cls.lpfnWndProc=popupProcedure;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hIcon=LoadIconW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(1));RegisterClassW(&cls);registered=true;}
    HWND owner=popup?popup->h:window;RECT r;GetWindowRect(owner,&r);
    RECT work;SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);   // never larger than the screen's usable area, whatever the scale
    int ww=std::min<int>(ui::px(width),work.right-work.left),wh=std::min<int>(ui::px(height),work.bottom-work.top);
    int wx=std::clamp<int>(r.left+ui::px(30),work.left,std::max<int>(work.left,work.right-ww)),wy=std::clamp<int>(r.top+ui::px(30),work.top,std::max<int>(work.top,work.bottom-wh));
    p.h=CreateWindowExW(WS_EX_CONTROLPARENT|WS_EX_DLGMODALFRAME,L"OpenStrandPopup",title,WS_POPUP|WS_CAPTION|WS_SYSMENU|WS_CLIPCHILDREN,wx,wy,ww,wh,owner,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!p.h)throw std::runtime_error("Cannot open the window.");
    ui::titleBar(p.h);
    auto previous=popup;popup=&p;
    try{build(p.h);}catch(...){popup=previous;DestroyWindow(p.h);throw;}
    if(p.tick)SetTimer(p.h,1,150,nullptr);
    if(p.help){   // a tooltip for each control that has words (the same text the launcher's own controls give)
        p.tips=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,0,0,0,0,p.h,nullptr,nullptr,nullptr);
        if(p.tips){SendMessageW(p.tips,TTM_SETMAXTIPWIDTH,0,520);SendMessageW(p.tips,TTM_SETDELAYTIME,TTDT_INITIAL,500);
            for(HWND c=GetWindow(p.h,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT))if(!p.help(c).empty()){TOOLINFOW ti{};ti.cbSize=sizeof(ti);ti.uFlags=TTF_IDISHWND|TTF_SUBCLASS;ti.hwnd=p.h;ti.uId=reinterpret_cast<UINT_PTR>(c);ti.lpszText=LPSTR_TEXTCALLBACKW;SendMessageW(p.tips,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&ti));}}}
    if(fw::on())facePopups.push_back(p.h);else{EnableWindow(owner,FALSE);ShowWindow(p.h,SW_SHOW);}
    MSG msg{};BOOL got=1;
    while(!p.done&&(got=GetMessageW(&msg,nullptr,0,0))>0){
        if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){p.done=true;p.result=0;continue;}
        if(!IsDialogMessageW(p.h,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    if(p.tick)KillTimer(p.h,1);
    if(fw::on())facePopups.pop_back();else EnableWindow(owner,TRUE);
    DestroyWindow(p.h);popup=previous;if(!fw::on())SetForegroundWindow(owner);
    if(got==0)PostQuitMessage(int(msg.wParam));   // the launcher was asked to close meanwhile
    return p.result;
}
// The join screen, and "My choices": the server's rules in words, what the player has there, his two choices for
// this server. true: he chose (in `c`); false: he cancelled.
// Joining a friend, in a few words. The rules and the choices behind it are one button away (choicesScreen).
enum class JoinAnswer {No,Yes,Details};
JoinAnswer joinScreen(const strand::Policy& rules){
    enum {Text=411,Go=407,Cancel=408,More=412};
    Popup pop;auto answer=JoinAnswer::No;
    pop.command=[&](int id){answer=id==Go?JoinAnswer::Yes:id==More?JoinAnswer::Details:JoinAnswer::No;pop.done=true;};
    const std::wstring story=rules.value("story_save")=="on"?L"You play the host's story together. The first time you start from the host's save; after that your co-op save goes on from there."
        :L"Everyone plays their own story and keeps their own save. You meet in the same world.";
    runPopup(pop,L"Your friend's game is ready",720,440,[&](HWND h){
        popupControl(h,Text,L"STATIC",(story+L"\n\nYour ordinary saves are not touched.\n\nPlay only with people you know: everyone who has the invite can join and change this world.").c_str(),SS_LEFT,20,20,664,170);
        popupControl(h,Go,L"BUTTON",L"Join",BS_DEFPUSHBUTTON,20,206,664,50);
        popupControl(h,More,L"BUTTON",L"All the rules, and what I share...",0,20,268,664,40);
        popupControl(h,Cancel,L"BUTTON",L"Cancel",0,20,320,664,40);
        ui::role(GetDlgItem(h,Go),ui::Role::Primary);focusOn(GetDlgItem(h,Go));});
    return answer;
}
bool choicesScreen(const strand::Policy& rules,const std::string& mine,strand::Choices& c,const wchar_t* go){
    enum {Rules=401,BuildYes,BuildNo,BuildAsk,OldYes,OldNo,Go,Cancel};
    Popup pop;auto checked=[&](int id){return SendMessageW(GetDlgItem(pop.h,id),BM_GETCHECK,0,0)==BST_CHECKED;};
    pop.command=[&](int id){
        if(id==Go){c.offerBuilds=checked(BuildYes)?"yes":checked(BuildNo)?"no":"ask";c.offerOld=checked(OldYes)?"yes":"no";pop.result=1;pop.done=true;}
        if(id==Cancel)pop.done=true;};
    return runPopup(pop,L"Before you join: this server's rules",800,650,[&](HWND h){
        popupControl(h,Rules,L"EDIT",wtext(rules.text()+"\r\n\r\n"+mine).c_str(),ES_READONLY|ES_MULTILINE|WS_VSCROLL,20,20,744,300);
        popupControl(h,0,L"STATIC",L"Share what I build here:",SS_LEFT,20,335,744,24);
        popupControl(h,BuildYes,L"BUTTON",L"Yes: the other players can be handed it, as the rules above say",BS_AUTORADIOBUTTON|WS_GROUP,40,362,720,26);
        popupControl(h,BuildNo,L"BUTTON",L"No: keep it for me alone (a personal archive on this server)",BS_AUTORADIOBUTTON,40,390,720,26);
        popupControl(h,BuildAsk,L"BUTTON",L"Ask me: it waits until I offer it (Play, My strand on this server)",BS_AUTORADIOBUTTON,40,418,720,26);
        popupControl(h,0,L"STATIC",L"Let this server take my older strand (the structures already in my save):",SS_LEFT,20,456,744,24);
        popupControl(h,OldYes,L"BUTTON",L"Yes: my game uploads them to this server one by one while I play",BS_AUTORADIOBUTTON|WS_GROUP,40,483,720,26);
        popupControl(h,OldNo,L"BUTTON",L"No: only what I build while connected goes to this server",BS_AUTORADIOBUTTON,40,511,720,26);
        popupControl(h,Go,L"BUTTON",go,BS_DEFPUSHBUTTON|WS_GROUP,20,555,480,40);popupControl(h,Cancel,L"BUTTON",L"Cancel",0,520,555,244,40);
        SendMessageW(GetDlgItem(h,c.offerBuilds=="no"?BuildNo:c.offerBuilds=="ask"?BuildAsk:BuildYes),BM_SETCHECK,BST_CHECKED,0);
        SendMessageW(GetDlgItem(h,c.offerOld=="yes"?OldYes:OldNo),BM_SETCHECK,BST_CHECKED,0);focusOn(GetDlgItem(h,Go));})==1;
}
// Before a joiner's game connects: the server's rules and his choices for it (remembered per server, sent to it).
// false: he cancelled, nothing is started. An older server without rules to show is said so and joined.
bool agreeToServer(Session& s,strand::Policy* rulesOut=nullptr,bool mainServer=false){
    auto t=targetOf(s);
    auto send=strand::transport(t);strand::Policy rules;auto fetched=strand::fetchPolicy(t,send,rules);
    if(fetched==strand::Fetch::Old){
        if(s.publishJobs)throw std::runtime_error("This server does not support job publishing. Turn off Publish jobs from Strandbox to join.");
        if(t.account.empty())throw std::runtime_error(strand::noAccount(t));
        say(window,wtext(strand::fetchText(fetched)).c_str(),L"Group server",MB_OK|MB_ICONINFORMATION);return true;}
    if(fetched!=strand::Fetch::Ok)throw std::runtime_error(strand::fetchText(fetched));
    {std::string why;if(!strand::identify(t,rules,int64_t(std::time(nullptr)),why))throw std::runtime_error(why);}   // a server that takes keys: as this install's key
    if(t.account.empty())throw std::runtime_error(strand::noAccount(t));
    if(rulesOut)*rulesOut=rules;
    strand::Me me;std::string why;auto chosen=strand::remembered(readIni(),rules);
    std::string mine=strand::fetchMe(t,send,me,why)?me.text():why;
    if(me.known&&!me.offerBuilds.empty())chosen.offerBuilds=me.offerBuilds;   // what the server has for him, when he chose there before
    if(me.known&&!me.offerOld.empty())chosen.offerOld=me.offerOld;
    // On the main server the rules and the two choices are shown the first time; they stay under My strand on this server.
    // A friend's server asks one question; its test mode is a rule nobody should miss, so then all of them are shown.
    if(!(mainServer&&me.known&&!me.offerBuilds.empty())){
        const auto test=rules.value("test_mode");auto answer=mainServer||(!test.empty()&&test!="off")||rules.value("open_play")=="on"?JoinAnswer::Details:joinScreen(rules);
        if(answer==JoinAnswer::No||(answer==JoinAnswer::Details&&!choicesScreen(rules,mine,chosen,L"Join with these choices")))return false;}
    if(mainServer&&onlinePick()==on::Pick::Ready)chosen.offerOld="no";   // what stands in the ready-made save is nobody's here
    auto j=strand::join(t,send,readIniForChange(),chosen);atomicWrite(settingsFile,j.ini);
    if(!j.start)throw std::runtime_error(j.message);
    strand::usePolicy(s,j.policy);              // test mode, when the rules he has just seen say so
    if(j.keyed)strand::usePasses(s,j.passes);   // the game signs in with its ticket and says HELLO with its relay token
    strand::useJobToken(s,j.passes);
    strand::useNoticeToken(s,j.passes);         // and is told what becomes of his builds there
    saveNote=j.message;return true;
}
// "Who I see": who of the players near him in the game the server's relay shows him (everyone near, at most the
// server's cap; only his friends; nobody; or his game's own setting) and his friend list on this server, a friend
// added by the short form of his key. Each change is one call (strand.h changeFriends), signed under identity keys.
void friendsView(const strand::Target& t,const strand::Transport& send){
    enum {Info=701,Everyone,FriendsOnly,Nobody,Default,SaveChoice,List,Key,Add,Remove,Note,Close};
    Popup pop;strand::Friends now;bool shown=false;
    auto item=[&](int id){return GetDlgItem(pop.h,id);};
    auto note=[&](const std::string& text){SetWindowTextW(item(Note),wtext(text).c_str());};
    auto show=[&](const strand::Friends& f){
        now=f;SendMessageW(item(List),LB_RESETCONTENT,0,0);
        for(auto& x:f.list){auto w=wtext(x.text());SendMessageW(item(List),LB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str()));}
        for(int id:{Everyone,FriendsOnly,Nobody,Default})SendMessageW(item(id),BM_SETCHECK,BST_UNCHECKED,0);
        SendMessageW(item(f.show=="everyone"?Everyone:f.show=="friends"?FriendsOnly:f.show=="nobody"?Nobody:Default),BM_SETCHECK,BST_CHECKED,0);};
    auto refresh=[&]{
        std::string why;shown=strand::fetchFriends(t,send,now,why);
        if(shown){show(now);note(now.list.empty()?"No friends on this server yet. Add one by the short form of their key (they find it here too).":std::to_string(now.list.size())+" friends on this server.");}
        else note(why);
        for(int id:{Everyone,FriendsOnly,Nobody,Default,SaveChoice,Add,Remove})EnableWindow(item(id),shown);};
    auto change=[&](const std::vector<std::string>& add,const std::vector<std::string>& remove,const std::string& choice,const std::string& done){
        strand::Friends f;std::string why;
        if(!strand::changeFriends(t,send,add,remove,choice,f,why))throw std::runtime_error("The server did not take it: "+why);
        show(f);note(done);};
    pop.command=[&](int id){
        auto checked=[&](int x){return SendMessageW(item(x),BM_GETCHECK,0,0)==BST_CHECKED;};
        if(id==SaveChoice)change({},{},checked(Everyone)?"everyone":checked(FriendsOnly)?"friends":checked(Nobody)?"nobody":"default","Saved: the server applies it from your game's next HELLO (within a second).");
        if(id==Add){
            wchar_t typed[80]{};GetWindowTextW(item(Key),typed,79);std::string text;for(wchar_t c:std::wstring(typed))if(c<128)text+=char(c);
            auto key=strand::shortKeyText(text);
            if(key.empty())throw std::runtime_error("Type the short form of your friend's key: 16 letters and digits, as \"a1b2 c3d4 e5f6 a7b8\".");
            change({key},{},"","Added.");SetWindowTextW(item(Key),L"");}
        if(id==Remove){
            int at=int(SendMessageW(item(List),LB_GETCURSEL,0,0));
            if(at<0||size_t(at)>=now.list.size())throw std::runtime_error("Select a friend first.");
            change({},{now.list[size_t(at)].key},"","Removed.");}
        if(id==Close)pop.done=true;};
    runPopup(pop,L"Who I see on this server",760,640,[&](HWND h){
        std::string mine=t.sign&&t.keys?"Your key's short form, for your friends: "+world::identity::shortText(t.keys->pub)+".":"This server has no player keys: friends are recognised on servers that do (identity keys).";
        popupControl(h,Info,L"STATIC",wtext("Of the players near you in the game, the server shows you:\r\n"+mine).c_str(),SS_LEFT,20,16,704,44);
        popupControl(h,Everyone,L"BUTTON",L"Everyone near (at most the server's number, your friends first, then the nearest)",BS_AUTORADIOBUTTON|WS_GROUP,40,66,690,26);
        popupControl(h,FriendsOnly,L"BUTTON",L"Only my friends",BS_AUTORADIOBUTTON,40,94,690,26);
        popupControl(h,Nobody,L"BUTTON",L"Nobody (they still see you)",BS_AUTORADIOBUTTON,40,122,690,26);
        popupControl(h,Default,L"BUTTON",L"My game's own setting (show_others in its config; everyone when it has none)",BS_AUTORADIOBUTTON,40,150,690,26);
        popupControl(h,SaveChoice,L"BUTTON",L"Save this choice",WS_GROUP,40,184,260,34);
        popupControl(h,0,L"STATIC",L"My friends on this server:",SS_LEFT,20,232,704,24);
        popupControl(h,List,L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL,20,258,704,200);
        popupControl(h,Key,L"EDIT",L"",ES_AUTOHSCROLL,20,468,300,30);
        popupControl(h,Add,L"BUTTON",L"Add by short key",0,330,466,190,34);popupControl(h,Remove,L"BUTTON",L"Remove selected",0,530,466,194,34);
        popupControl(h,Note,L"STATIC",L"",SS_LEFT,20,510,704,44);
        popupControl(h,Close,L"BUTTON",L"Close",BS_DEFPUSHBUTTON,530,560,194,36);
        refresh();});
}
// Text to the clipboard (a collection's DSK string).
void copyText(HWND owner,const std::string& text){
    auto value=wtext(text);if(!OpenClipboard(owner))throw std::runtime_error("The clipboard is busy. Try again.");
    auto memory=GlobalAlloc(GMEM_MOVEABLE,(value.size()+1)*sizeof(wchar_t));if(!memory){CloseClipboard();throw std::runtime_error("Cannot copy to the clipboard.");}
    auto p=GlobalLock(memory);if(!p){GlobalFree(memory);CloseClipboard();throw std::runtime_error("Cannot copy to the clipboard.");}
    memcpy(p,value.c_str(),(value.size()+1)*sizeof(wchar_t));GlobalUnlock(memory);EmptyClipboard();
    if(!SetClipboardData(CF_UNICODETEXT,memory)){GlobalFree(memory);CloseClipboard();throw std::runtime_error("Cannot copy to the clipboard.");}
    CloseClipboard();}
// "Import a collection" (../docs/COLLECTIONS.md): a pasted DSK string or a .dsk file, here or at the original place.
void importView(const strand::Target& t,const strand::Transport& send){
    enum {Info=701,Paste,Load,Here,Original,Go,Note,Close};
    Popup pop;auto item=[&](int id){return GetDlgItem(pop.h,id);};
    auto note=[&](const std::string& text){SetWindowTextW(item(Note),wtext(text).c_str());};
    pop.command=[&](int id){
        if(id==Close){pop.done=true;return;}
        if(id==Load){
            wchar_t file[MAX_PATH]{};auto folder=(options.data/"collections").wstring();
            OPENFILENAMEW o{};o.lStructSize=sizeof o;o.hwndOwner=faceOwner(pop.h);o.lpstrFilter=L"Collections (*.dsk)\0*.dsk\0Text (*.txt)\0*.txt\0All files\0*.*\0";o.lpstrFile=file;o.nMaxFile=MAX_PATH;
            o.lpstrInitialDir=folder.c_str();o.Flags=OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
            if(!GetOpenFileNameW(&o))return;
            std::string text,description,why;
            if(!strand::loadCollection(fs::path(file),text,description,why)){note(why);return;}
            SetWindowTextW(item(Paste),wtext(text).c_str());note("Loaded: "+description+".");return;}
        if(id==Go){
            std::string text,description,why;
            if(!strand::readCollection(utf8(text_(item(Paste))),text,description,why)){note(why);return;}
            const bool here=SendMessageW(item(Here),BM_GETCHECK,0,0)==BST_CHECKED;
            strand::Imported m;
            if(!strand::importCollection(t,send,text,here?"here":"original",strandSession.playerId,m,why)){note(why);return;}
            note(m.message());}};
    runPopup(pop,L"Import a collection",760,470,[&](HWND h){
        popupControl(h,Info,L"STATIC",L"Paste a collection (a text that begins with DSK1-), or load a .dsk file. The server makes its structures as yours, "
                                     L"under its rules; your game is handed them when it loads that area.",SS_LEFT,20,16,704,44);
        popupControl(h,Paste,L"EDIT",L"",ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL,20,64,704,150);
        popupControl(h,Load,L"BUTTON",L"Load .dsk file...",0,20,222,220,34);
        popupControl(h,Here,L"BUTTON",L"Here: where my game is, turned the way I face",BS_AUTORADIOBUTTON|WS_GROUP,20,266,704,26);
        popupControl(h,Original,L"BUTTON",L"Original place: where its builder built it",BS_AUTORADIOBUTTON,20,294,704,26);
        SendMessageW(GetDlgItem(h,Here),BM_SETCHECK,BST_CHECKED,0);
        popupControl(h,Note,L"STATIC",L"",SS_LEFT,20,326,704,56);
        popupControl(h,Go,L"BUTTON",L"Import",BS_DEFPUSHBUTTON,20,390,220,36);popupControl(h,Close,L"BUTTON",L"Close",0,504,390,220,36);});
}
// "My strand on this server": what the player built on the group server he last hosted or joined, its state and
// likes; his offer and withdrawal of the selected rows or of all; his choices there; collections of the selected rows
// or of what he built near his game, and importing one.
void strandView(){
    if(!haveStrand)throw std::runtime_error("Host or join a group server first.");
    auto t=targetOf(strandSession);
    auto send=strand::transport(t);
    enum {Info=501,List,Note,OfferSelected,WithdrawSelected,OfferAll,WithdrawAll,Mine,Refresh,Close,WhoISee,CollectionName,MakeSelected,Radius,MakeNear,ImportCollection,NameLabel,RadiusLabel};
    Popup pop;strand::Policy rules;bool shown=false;strand::Me me;std::vector<strand::Object> rows;
    auto item=[&](int id){return GetDlgItem(pop.h,id);};
    auto note=[&](const std::string& text){SetWindowTextW(item(Note),wtext(text).c_str());};
    auto refresh=[&]{
        std::string why;auto fetched=strand::fetchPolicy(t,send,rules);shown=fetched==strand::Fetch::Ok;std::string info=shown?rules.text():strand::fetchText(fetched);
        if(shown&&!strand::identify(t,rules,int64_t(std::time(nullptr)),why)){shown=false;info+="\r\n\r\n"+why;}
        if(shown&&t.account.empty()){shown=false;info+="\r\n\r\n"+strand::noAccount(t);}
        me=strand::Me();
        if(shown&&strand::fetchMe(t,send,me,why))info+="\r\n\r\n"+me.text()+(me.known?"\r\nYour choices here: "+strand::choicesText({me.offerBuilds.empty()?rules.value("offer_builds"):me.offerBuilds,me.offerOld.empty()?rules.value("offer_old"):me.offerOld})+".":"");
        SetWindowTextW(item(Info),wtext(info).c_str());
        SendMessageW(item(List),LB_RESETCONTENT,0,0);rows.clear();
        if(shown&&strand::fetchMine(t,send,rows,why)){for(auto& o:rows){auto w=wtext(o.text());SendMessageW(item(List),LB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str()));}
            note(rows.empty()?"Nothing you built is on this server yet.":std::to_string(rows.size())+" of your objects on this server. Select rows, then Offer or Withdraw.");}
        else note(shown?why:"");
        for(int id:{OfferSelected,WithdrawSelected,OfferAll,WithdrawAll,Mine,WhoISee,MakeSelected,MakeNear,ImportCollection})EnableWindow(item(id),shown);};
    // A collection (../docs/COLLECTIONS.md): to the clipboard and a .dsk file in the collections folder.
    auto collect=[&](bool selected){
        std::vector<std::string> ids;int64_t metres=0;
        if(selected){int n=int(SendMessageW(item(List),LB_GETSELCOUNT,0,0));std::vector<int> at(size_t(n>0?n:0));
            if(n>0)SendMessageW(item(List),LB_GETSELITEMS,WPARAM(n),reinterpret_cast<LPARAM>(at.data()));
            for(int i:at)if(i>=0&&size_t(i)<rows.size())ids.push_back(rows[size_t(i)].id);
            if(ids.empty())throw std::runtime_error("Select one or more rows first.");}
        else{try{metres=std::stoll(utf8(text_(item(Radius))));}catch(const std::exception&){metres=0;}
            if(metres<1||metres>2000)throw std::runtime_error("A distance from 1 to 2000 metres.");}
        std::string name=utf8(text_(item(CollectionName))),why;strand::Made m;
        if(!strand::makeCollection(t,send,ids,metres,name,strandSession.playerId,m,why))throw std::runtime_error(why);
        copyText(pop.h,m.text);
        auto file=strand::saveCollection(options.data/"collections",m.text,name,int64_t(std::time(nullptr)),why);
        note(m.message()+" Copied to the clipboard"+(file.empty()?" ("+why+")":" and saved as "+file)+".");};
    auto act=[&](const char* call,bool all){
        std::vector<std::string> ids;
        if(all)ids.push_back("");
        else{int n=int(SendMessageW(item(List),LB_GETSELCOUNT,0,0));std::vector<int> at(size_t(n>0?n:0));
            if(n>0)SendMessageW(item(List),LB_GETSELITEMS,WPARAM(n),reinterpret_cast<LPARAM>(at.data()));
            for(int i:at)if(i>=0&&size_t(i)<rows.size())ids.push_back(rows[size_t(i)].id);}
        if(ids.empty())throw std::runtime_error("Select one or more rows first.");
        if(std::string(call)=="withdraw"&&say(pop.h,rules.value("withdrawal")=="stay"
                ?L"Take these back from this server?\n\nWhat you shared stays for the other players as a remnant under your name that nobody owns, not even you. The rest is removed. The server does not touch your save."
                :L"Take these back from this server?\n\nThey are removed for every player. The server does not touch your save.",L"Withdraw",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
        std::string said;
        for(auto& id:ids){std::string result;strand::act(t,send,call,id,result);said+=(said.empty()?"":" ")+result;}
        refresh();note(said);};
    pop.command=[&](int id){
        if(id==OfferSelected)act("offer",false);
        if(id==WithdrawSelected)act("withdraw",false);
        if(id==OfferAll)act("offer",true);
        if(id==WithdrawAll)act("withdraw",true);
        if(id==Refresh)refresh();
        if(id==Close)pop.done=true;
        if(id==WhoISee)friendsView(t,send);
        if(id==MakeSelected)collect(true);
        if(id==MakeNear)collect(false);
        if(id==ImportCollection){importView(t,send);refresh();}
        if(id==Mine){
            auto chosen=strand::remembered(readIni(),rules);
            if(me.known&&!me.offerBuilds.empty())chosen.offerBuilds=me.offerBuilds;
            if(me.known&&!me.offerOld.empty())chosen.offerOld=me.offerOld;
            if(!choicesScreen(rules,me.text(),chosen,L"Save my choices for this server"))return;
            auto j=strand::join(t,send,readIniForChange(),chosen,false);atomicWrite(settingsFile,j.ini);refresh();note(j.message);
            if(!j.start)throw std::runtime_error(j.message);}};
    runPopup(pop,L"My strand on this server",860,800,[&](HWND h){
        popupControl(h,Info,L"EDIT",L"",ES_READONLY|ES_MULTILINE|WS_VSCROLL,20,20,804,210);
        popupControl(h,List,L"LISTBOX",L"",LBS_EXTENDEDSEL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL,20,240,804,250);
        popupControl(h,Note,L"STATIC",L"",SS_LEFT,20,498,804,44);
        popupControl(h,OfferSelected,L"BUTTON",L"Offer selected",0,20,550,195,36);popupControl(h,WithdrawSelected,L"BUTTON",L"Withdraw selected",0,223,550,195,36);
        popupControl(h,OfferAll,L"BUTTON",L"Offer all",0,426,550,195,36);popupControl(h,WithdrawAll,L"BUTTON",L"Withdraw all",0,629,550,195,36);
        popupControl(h,Mine,L"BUTTON",L"My choices for this server",0,20,600,195,36);popupControl(h,WhoISee,L"BUTTON",L"Who I see",0,223,600,195,36);
        popupControl(h,Refresh,L"BUTTON",L"Refresh",0,426,600,195,36);
        popupControl(h,Close,L"BUTTON",L"Close",BS_DEFPUSHBUTTON,629,600,195,36);
        popupControl(h,NameLabel,L"STATIC",L"Collection name (optional):",SS_LEFT,20,654,195,24);popupControl(h,CollectionName,L"EDIT",L"",ES_AUTOHSCROLL,223,650,195,28);
        popupControl(h,RadiusLabel,L"STATIC",L"Metres around my game:",SS_LEFT,426,654,195,24);popupControl(h,Radius,L"EDIT",L"100",ES_NUMBER,629,650,195,28);
        popupControl(h,MakeSelected,L"BUTTON",L"Make a collection of selected",0,20,692,195,36);popupControl(h,MakeNear,L"BUTTON",L"Collect near me",0,223,692,195,36);
        popupControl(h,ImportCollection,L"BUTTON",L"Import a collection...",0,426,692,195,36);
        refresh();});
}
// "Server owner": the owner's actions on the group server this launcher hosts and gave its key as the owner's
// (owner.h): the players with their counts, members, removing all of a player's objects, the review queue and the
// rules, each a call signed with this install's key. Built without being seen on a screen (README).
bool ownerOpensOnRules=false,ownerOpensOnReports=false,ownerOpensOnStory=false;   // --ui-preview owner-rules, owner-reports, owner-story
gf::State sampleSplit(){   // --ui-preview owner-story, story-split
    gf::State s;const auto save=[](int64_t generation,const char* name,int64_t at,world::groupstory::Orders done){gf::Meta m;m.generation=generation;m.name=name;m.created=at;m.done=std::move(done);return m;};
    s.save=save(7,"Anna",1798300000,{10,20,30,170});s.split=save(8,"Ben",1798360000,{10,20,30,150,160});s.older={save(5,"North",1798200000,{10,20})};return s;}
void ownerView(){
    const bool sample=uiPreview.rfind("owner",0)==0;   // --ui-preview: made-up rows, no server
    if(!sample&&(!haveStrand||!owner::available(strandSession,keys)))throw std::runtime_error("Host a group server from this launcher first: only its owner key makes these calls.");
    auto t=targetOf(strandSession);auto send=strand::transport(t);
    if(!sample){strand::Policy first;std::string why;if(!owner::connect(t,send,first,why))throw std::runtime_error(why);}
    enum {Info=601,Players,MemberYes,MemberNo,AcceptPlayer,RejectPlayer,RemovePlayer,BanThem,Queue,AcceptSelected,RejectSelected,Rules,Value,SetRule,Preset,UsePreset,Note,Refresh,Close,
          SecPlayers,SecRules,SecReports,SecStory,StoryText,Stories,StoryUse,StoryEmpty,Reports,ReportsLabel,ReportText,BanPlayer,LiftBan,HideJob,Dealt,PlayersLabel,WaitingLabel,RulesLabel,RuleDetail,ValueChoice,ValueLabel,RangeNote,PresetLabel,PresetNote};
    namespace orl=launcher::ownerrules;
    Popup pop;owner::View view;bool shown=false;gf::State story;std::vector<gf::OwnerRow> storyRows;   // the group's story save (groupflow.h)
    std::vector<int> rowSetting;   // each row of the rules list: the index in view.policy.settings, or -1 for a group heading
    const std::vector<int> playerIds{PlayersLabel,Players,MemberYes,MemberNo,AcceptPlayer,RejectPlayer,RemovePlayer,BanThem,WaitingLabel,Queue,AcceptSelected,RejectSelected};
    const std::vector<int> storyIds{StoryText,Stories,StoryUse,StoryEmpty};
    const std::vector<int> reportIds{ReportsLabel,Reports,ReportText,BanPlayer,LiftBan,HideJob,Dealt};
    const std::vector<int> ruleIds{RulesLabel,Rules,RuleDetail,ValueLabel,Value,ValueChoice,RangeNote,SetRule,PresetLabel,Preset,UsePreset,PresetNote};
    auto item=[&](int id){return GetDlgItem(pop.h,id);};
    auto note=[&](const std::string& text){SetWindowTextW(item(Note),wtext(text).c_str());};
    auto fill=[&](int id,const std::vector<std::string>& rows){SendMessageW(item(id),LB_RESETCONTENT,0,0);for(auto& r:rows){auto w=wtext(r);SendMessageW(item(id),LB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str()));}};
    auto told=[&]()->const owner::Report*{const int i=int(SendMessageW(item(Reports),LB_GETCURSEL,0,0));return i<0||size_t(i)>=view.reports.size()?nullptr:&view.reports[size_t(i)];};
    auto showReport=[&]{   // the report chosen: who said so, the words; the buttons that fit it
        const auto* r=told();SetWindowTextW(item(ReportText),wtext(r?r->detail():shown&&!view.reportsWhy.empty()?view.reportsWhy:view.reports.empty()?std::string("Nobody reported anything. Players do that with F11: a player or a job, then Del."):std::string("Select one to read who said so and what was written.")).c_str());
        for(int id:{BanPlayer,LiftBan})EnableWindow(item(id),r&&!r->player.empty());EnableWindow(item(HideJob),r&&!r->job.empty());EnableWindow(item(Dealt),r!=nullptr);};
    auto storyRow=[&]()->const gf::OwnerRow*{const int i=int(SendMessageW(item(Stories),LB_GETCURSEL,0,0));return i<0||size_t(i)>=storyRows.size()?nullptr:&storyRows[size_t(i)];};
    auto showStory=[&]{const auto* r=storyRow();EnableWindow(item(StoryUse),r&&!r->op.empty());EnableWindow(item(StoryEmpty),story.save.has_value());};
    auto section=[&](bool rules,bool reports=false,bool stories=false){
        for(int id:storyIds)ShowWindow(item(id),stories?SW_SHOW:SW_HIDE);SendMessageW(item(SecStory),BM_SETCHECK,stories?BST_CHECKED:BST_UNCHECKED,0);
        for(int id:playerIds)ShowWindow(item(id),rules||reports||stories?SW_HIDE:SW_SHOW);
        for(int id:reportIds)ShowWindow(item(id),reports?SW_SHOW:SW_HIDE);SendMessageW(item(SecReports),BM_SETCHECK,reports?BST_CHECKED:BST_UNCHECKED,0);
        for(int id:ruleIds)ShowWindow(item(id),rules?SW_SHOW:SW_HIDE);
        SendMessageW(item(SecPlayers),BM_SETCHECK,rules||reports||stories?BST_UNCHECKED:BST_CHECKED,0);SendMessageW(item(SecRules),BM_SETCHECK,rules?BST_CHECKED:BST_UNCHECKED,0);
        if(rules){   // the editor that fits the selected rule
            int i=int(SendMessageW(item(Rules),LB_GETCURSEL,0,0));bool pick=false;
            if(i>=0&&size_t(i)<rowSetting.size()&&rowSetting[size_t(i)]>=0){auto r=orl::find(view.policy.settings[size_t(rowSetting[size_t(i)])].key);pick=r&&r->kind==orl::Kind::Choice;}
            ShowWindow(item(Value),pick?SW_HIDE:SW_SHOW);ShowWindow(item(ValueChoice),pick?SW_SHOW:SW_HIDE);}};
    // The rules list: grouped under headings, a readable name, the value in words and the server's own key quietly at the end.
    auto showRules=[&]{
        std::string keep;{int i=int(SendMessageW(item(Rules),LB_GETCURSEL,0,0));if(i>=0&&size_t(i)<rowSetting.size()&&rowSetting[size_t(i)]>=0)keep=view.policy.settings[size_t(rowSetting[size_t(i)])].key;}
        SendMessageW(item(Rules),LB_RESETCONTENT,0,0);rowSetting.clear();
        auto addRow=[&](const std::string& text,int index){auto w=wtext(text);auto at=int(SendMessageW(item(Rules),LB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str())));SendMessageW(item(Rules),LB_SETITEMDATA,WPARAM(at),index<0?1:0);rowSetting.push_back(index);};
        std::vector<char> used(view.policy.settings.size(),0);
        for(auto g:orl::groups()){
            bool any=false;
            for(size_t i=0;i<view.policy.settings.size();++i){
                auto r=orl::find(view.policy.settings[i].key);if(!r||r->group!=g)continue;
                if(!any){addRow(orl::groupName(g),-1);any=true;}
                auto& st=view.policy.settings[i];addRow(std::string(r->name)+"\t"+orl::valueShort(st.key,st.value)+"\t"+st.key,int(i));used[i]=1;}}
        bool more=false;   // a rule this launcher has no words for (a newer server): listed and edited as text
        for(size_t i=0;i<view.policy.settings.size();++i)if(!used[i]){if(!more){addRow("Rules this launcher has no words for",-1);more=true;}auto& st=view.policy.settings[i];addRow(st.key+"\t"+st.value+"\t"+st.text,int(i));}
        int want=-1;for(size_t i=0;i<rowSetting.size();++i)if(rowSetting[i]>=0&&(keep.empty()?want<0:view.policy.settings[size_t(rowSetting[i])].key==keep)){want=int(i);if(!keep.empty())break;}
        if(want>=0)SendMessageW(item(Rules),LB_SETCURSEL,WPARAM(want),0);
        InvalidateRect(item(Rules),nullptr,TRUE);};
    auto showRule=[&]{   // the selected rule: what it does, what each value means, and the field that fits it
        int i=int(SendMessageW(item(Rules),LB_GETCURSEL,0,0));
        if(i<0||size_t(i)>=rowSetting.size())return;
        if(rowSetting[size_t(i)]<0){   // a heading: the next row
            if(size_t(i)+1<rowSetting.size()){SendMessageW(item(Rules),LB_SETCURSEL,WPARAM(i+1),0);i+=1;}else return;}
        auto& st=view.policy.settings[size_t(rowSetting[size_t(i)])];auto r=orl::find(st.key);
        SetWindowTextW(item(RuleDetail),wtext(orl::details(st.key,st.value,st.text,view.policy.preset,st.preset)).c_str());
        SendMessageW(item(ValueChoice),CB_RESETCONTENT,0,0);
        if(r&&r->kind==orl::Kind::Choice){
            int cur=-1,n=0;for(auto& c:r->choices){auto w=wtext(std::string(c.value)+": "+c.means);SendMessageW(item(ValueChoice),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str()));if(st.value==c.value)cur=n;++n;}
            SendMessageW(item(ValueChoice),CB_SETCURSEL,WPARAM(cur),0);SetWindowTextW(item(RangeNote),L"Choose a value, then Set rule.");}
        else{SetWindowTextW(item(Value),wtext(st.value).c_str());SetWindowTextW(item(RangeNote),wtext(r?"A number from "+orl::rangeText(*r)+".":std::string("Any value; the server checks it.")).c_str());}
        section(true);};
    auto refresh=[&]{
        std::string why;shown=sample||owner::fetch(t,send,view,why);
        if(sample){view.name="North";view.policy.server="a1b2c3d4e5f6a7b8";view.policy.preset="public";view.policy.players=7;view.policy.limit=100;
            owner::Player p;p.id="zygo_bea";p.name="Bea";p.key="a1b2 c3d4 e5f6 a7b8";p.shared=12;p.likes=40;view.players={p};
            owner::Report r;r.id="r2";r.player="zygo_bea";r.name="Bea";r.why="words";r.by={"Ann","Cy","Di"};r.said={"hello all","this is the last line"};owner::Report j;j.id="r1";j.job="abcdefghjkm2";j.name="Night delivery";j.author="Ed";j.why="broken";j.by={"Ann"};view.reports={r,j};}
        std::string info=shown?"Server "+(view.name.empty()?std::string("without a name"):"\""+view.name+"\"")+" ("+view.policy.server+"), "+view.policy.preset+" preset, "
                               +std::to_string(view.policy.players)+" of "+std::to_string(view.policy.limit)+" players. You are its owner: every action here is a call signed with your key."
                         :why;
        SetWindowTextW(item(Info),wtext(info).c_str());
        std::vector<std::string> rows;
        if(shown)for(auto& p:view.players)rows.push_back(p.text());
        fill(Players,rows);rows.clear();
        if(shown)for(auto& w:view.waiting)rows.push_back(w.text());
        fill(Queue,rows);
        if(shown)showRules();else{SendMessageW(item(Rules),LB_RESETCONTENT,0,0);rowSetting.clear();}
        for(int id:{MemberYes,MemberNo,AcceptPlayer,RejectPlayer,RemovePlayer,BanThem,AcceptSelected,RejectSelected,SetRule,UsePreset,Value,ValueChoice})EnableWindow(item(id),shown);
        const bool atReports=SendMessageW(item(SecReports),BM_GETCHECK,0,0)==BST_CHECKED,atPlayers=SendMessageW(item(SecPlayers),BM_GETCHECK,0,0)==BST_CHECKED,atStory=SendMessageW(item(SecStory),BM_GETCHECK,0,0)==BST_CHECKED;showRule();   // that shows the rules' part
        rows.clear();if(shown)for(auto& r:view.reports)rows.push_back(r.text());
        fill(Reports,rows);if(!rows.empty())SendMessageW(item(Reports),LB_SETCURSEL,0,0);
        SetWindowTextW(item(SecReports),wtext("Reports"+(view.reports.empty()?std::string():" ("+std::to_string(view.reports.size())+")")).c_str());showReport();
        // The group's story: what the server keeps, and a split at the top of it. Read with the rest, so it is as fresh as the rest.
        std::string storyWhy="This server keeps no story save of the group: the rule \"group_story\" is off, or the server is an older one.";story=gf::State{};
        if(sample){story=sampleSplit();storyWhy.clear();}
        else if(shown){std::string no;const auto look=gf::describe(t,send,story,no);if(look==gf::Look::Ok)storyWhy.clear();else if(look==gf::Look::Failed)storyWhy=no;}
        storyRows=gf::ownerRows(story,[](int64_t at){return pf::dateText(at,localOffset(at));});rows.clear();for(auto& r:storyRows)rows.push_back(r.text);
        fill(Stories,rows);if(!rows.empty())SendMessageW(item(Stories),LB_SETCURSEL,0,0);
        SetWindowTextW(item(StoryText),wtext(crlf(storyWhy.empty()?gf::ownerText(story):storyWhy)).c_str());SetWindowTextW(item(SecStory),story.split?L"Group's story (split)":L"Group's story");showStory();
        if(atReports||atPlayers||atStory)section(false,atReports,atStory);};
    auto player=[&]()->const owner::Player&{
        int i=int(SendMessageW(item(Players),LB_GETCURSEL,0,0));
        if(i<0||size_t(i)>=view.players.size())throw std::runtime_error("Select a player first.");
        return view.players[size_t(i)];};
    auto run=[&](const owner::Action& a){auto done=owner::act(t,send,a);refresh();note(done.message);};
    auto sureToBan=[&](const std::string& name){return say(pop.h,wtext("Ban "+name+" from this server?\n\nTheir game is off the server at once, and they do not get in again until you lift it. What they built stays; you can remove it under Players.").c_str(),L"Ban a player",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)==IDYES;};
    pop.notify=[&](int id,int code){
        if(code==LBN_SELCHANGE&&id==Rules)showRule();
        if(code==LBN_SELCHANGE&&id==Reports)showReport();
        if(code==LBN_SELCHANGE&&id==Stories)showStory();
        if(code==CBN_SELCHANGE&&id==Preset){int i=int(SendMessageW(item(Preset),CB_GETCURSEL,0,0));SetWindowTextW(item(PresetNote),i>=0&&i<3?wtext(orl::presetSentence(PolicyNames[i])).c_str():L"");}};
    pop.command=[&](int id){
        if(id==Close){pop.done=true;return;}
        if(id==SecPlayers){section(false);return;}
        if(id==SecRules){section(true);return;}
        if(id==SecReports){section(false,true);return;}
        if(id==SecStory){section(false,false,true);return;}
        if(id==StoryUse||id==StoryEmpty){
            const auto* r=storyRow();if(id==StoryUse&&(!r||r->op.empty()))throw std::runtime_error("Select another save first.");
            const auto chosen=id==StoryUse?*r:gf::OwnerRow{"remove",0,"","Empty the group's story on this server?\n\nThe saves in this list are deleted there. Every player keeps their own save, and the next one who plays on brings the group a new one."};
            if(say(pop.h,wtext(chosen.ask).c_str(),L"Group's story",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return;
            if(sample)return;
            gf::State after;std::string why;const bool done=gf::settle(t,send,chosen.op,chosen.generation,after,why);refresh();
            note(!done?why:chosen.op=="remove"?"The group's story is empty. The next player who plays on brings a new save.":"The group goes on from the save you chose. Everyone is asked at their next start.");return;}
        if(id==BanPlayer||id==LiftBan||id==HideJob||id==Dealt){
            const auto* r=told();if(!r)throw std::runtime_error("Select a report first.");
            const auto it=*r;
            if(id==BanPlayer&&!sureToBan(it.name))return;
            if(id==HideJob&&say(pop.h,wtext("Take the job \""+it.name+"\" off this server's list?\n\nIt is gone for everyone, and a new version does not bring it back.").c_str(),L"Hide a job",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return;
            run(id==Dealt?owner::Action{"dealt",it.id,"","",{}}:id==HideJob?owner::Action{"hide-job",it.job,"","",{}}:owner::Action{"ban",it.player,id==BanPlayer?"yes":"no","",{}});return;}
        if(id==Refresh){refresh();note("");return;}
        if(id==MemberYes||id==MemberNo||id==AcceptPlayer){
            auto& p=player();if(!p.known)throw std::runtime_error(p.name+" is a builder from a linked server, not a player of this server.");
            run({id==AcceptPlayer?"accept-player":"member",p.id,id==AcceptPlayer?"":id==MemberYes?"yes":"no","",{}});}
        if(id==BanThem){
            const auto p=player();if(!p.known)throw std::runtime_error(p.name+" is a builder from a linked server, not a player of this server.");
            if(!p.banned&&!sureToBan(p.name))return;
            run({"ban",p.id,p.banned?"no":"yes","",{}});}
        if(id==RejectPlayer){
            auto& p=player();
            if(say(pop.h,wtext("Reject everything of "+p.name+" that waits for you?\n\nIt is kept for that player alone, not removed, and nobody else is handed it.").c_str(),L"Reject all of a player",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
            run({"reject-player",p.id,"","",{}});}
        if(id==RemovePlayer){
            auto& p=player();
            if(say(pop.h,wtext(owner::removalText(view.policy,p)).c_str(),L"Remove all of a player's objects",MB_YESNO|MB_ICONWARNING|MB_DEFBUTTON2)!=IDYES)return;
            run({"remove",p.id,"","",{}});}
        if(id==AcceptSelected||id==RejectSelected){
            int n=int(SendMessageW(item(Queue),LB_GETSELCOUNT,0,0));std::vector<int> at(size_t(n>0?n:0));
            if(n>0)SendMessageW(item(Queue),LB_GETSELITEMS,WPARAM(n),reinterpret_cast<LPARAM>(at.data()));
            std::vector<owner::Waiting> chosen;for(int i:at)if(i>=0&&size_t(i)<view.waiting.size())chosen.push_back(view.waiting[size_t(i)]);
            if(chosen.empty())throw std::runtime_error("Select one or more objects first.");
            std::string said;int skipped=0;
            for(auto& w:chosen){
                if(w.waitingFor=="builder"){++skipped;continue;}   // its builder answers first, not the owner
                auto done=owner::act(t,send,{id==AcceptSelected?"accept":"reject",w.id,"","",{}});said+=(said.empty()?"":" ")+done.message;}
            if(skipped)said+=(said.empty()?"":" ")+std::to_string(skipped)+" wait for their builder's answer first: not yours to answer.";
            refresh();note(said);}
        if(id==SetRule){
            int i=int(SendMessageW(item(Rules),LB_GETCURSEL,0,0));
            if(i<0||size_t(i)>=rowSetting.size()||rowSetting[size_t(i)]<0)throw std::runtime_error("Select a rule first.");
            auto& st=view.policy.settings[size_t(rowSetting[size_t(i)])];auto r=orl::find(st.key);std::string value;
            if(r&&r->kind==orl::Kind::Choice){int c=int(SendMessageW(item(ValueChoice),CB_GETCURSEL,0,0));if(c<0||size_t(c)>=r->choices.size())throw std::runtime_error("Choose the rule's new value first.");value=r->choices[size_t(c)].value;}
            else value=utf8(text(item(Value)));
            if(value.empty())throw std::runtime_error("Type the rule's new value first.");
            if(!orl::allowed(st.key,value))throw std::runtime_error(r?"This rule is a number from "+orl::rangeText(*r)+".":"The server does not accept that value.");
            run({"policy","","","",{st.key+"="+value}});}
        if(id==UsePreset){
            auto i=SendMessageW(item(Preset),CB_GETCURSEL,0,0);if(i<0||i>2)throw std::runtime_error("Choose a preset first.");
            if(say(pop.h,wtext(std::string(orl::presetSentence(PolicyNames[i]))+"\n\nUse the "+PolicyNames[i]+" preset? Every rule becomes the preset's; what you changed is lost. It applies to uploads from now on.").c_str(),L"Server rules",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES)return;
            run({"policy","","",PolicyNames[i],{}});}};
    runPopup(pop,L"Server owner",1000,650,[&](HWND h){
        popupControl(h,Info,L"EDIT",L"",ES_READONLY|ES_MULTILINE,20,10,960,64);
        popupControl(h,SecPlayers,L"BUTTON",L"Players and waiting",BS_AUTORADIOBUTTON|WS_GROUP,20,82,270,40);ui::role(item(SecPlayers),ui::Role::Tile);
        popupControl(h,SecRules,L"BUTTON",L"Rules",BS_AUTORADIOBUTTON,298,82,150,40);ui::role(item(SecRules),ui::Role::Tile);
        popupControl(h,SecReports,L"BUTTON",L"Reports",BS_AUTORADIOBUTTON,456,82,230,40);ui::role(item(SecReports),ui::Role::Tile);
        popupControl(h,SecStory,L"BUTTON",L"Group's story",BS_AUTORADIOBUTTON,694,82,286,40);ui::role(item(SecStory),ui::Role::Tile);
        popupControl(h,StoryText,L"EDIT",L"",ES_READONLY|ES_MULTILINE|WS_VSCROLL,20,134,960,120);
        popupControl(h,Stories,L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL,20,266,960,212);
        popupControl(h,StoryUse,L"BUTTON",L"The group goes on from this save...",0,20,490,360,36);popupControl(h,StoryEmpty,L"BUTTON",L"Empty the group's story...",0,390,490,280,36);
        popupControl(h,ReportsLabel,L"STATIC",L"What players told you, the most told first:",SS_LEFT,20,134,960,22);
        popupControl(h,Reports,L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL|WS_HSCROLL,20,158,960,170);
        popupControl(h,ReportText,L"EDIT",L"",ES_READONLY|ES_MULTILINE|WS_VSCROLL,20,340,960,140);
        {int bx=20;for(auto b:std::initializer_list<std::pair<int,const wchar_t*>>{{BanPlayer,L"Ban this player..."},{LiftBan,L"Lift their ban"},{HideJob,L"Hide this job..."},{Dealt,L"Dealt with"}}){popupControl(h,b.first,L"BUTTON",b.second,0,bx,490,184,36);bx+=194;}}
        popupControl(h,PlayersLabel,L"STATIC",L"Players (select one):",SS_LEFT,20,134,960,22);
        popupControl(h,Players,L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL|WS_HSCROLL,20,158,960,132);
        int x=20;for(auto b:std::initializer_list<std::pair<int,const wchar_t*>>{{MemberYes,L"Make member"},{MemberNo,L"Not a member"},{AcceptPlayer,L"Accept all of player"},{RejectPlayer,L"Reject all of player"},{RemovePlayer,L"Remove all of player..."},{BanThem,L"Ban, or lift it..."}}){
            popupControl(h,b.first,L"BUTTON",b.second,0,x,296,152,36);x+=161;}
        popupControl(h,WaitingLabel,L"STATIC",L"Waiting for you, or held by the rules (Shift and Ctrl select several):",SS_LEFT,20,344,960,22);
        popupControl(h,Queue,L"LISTBOX",L"",LBS_EXTENDEDSEL|LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL|WS_HSCROLL,20,368,960,112);
        popupControl(h,AcceptSelected,L"BUTTON",L"Accept selected",0,20,490,230,36);popupControl(h,RejectSelected,L"BUTTON",L"Reject selected (kept for its builder)",0,260,490,340,36);
        popupControl(h,RulesLabel,L"STATIC",L"Rules, by topic. Select one to read what it does and what each value means.",SS_LEFT,20,134,960,22);
        popupControl(h,Rules,L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL,20,158,520,382);
        popupControl(h,RuleDetail,L"EDIT",L"",ES_READONLY|ES_MULTILINE|WS_VSCROLL,552,158,428,210);
        popupControl(h,ValueLabel,L"STATIC",L"New value:",SS_LEFT,552,384,90,22);
        popupControl(h,Value,L"EDIT",L"",ES_AUTOHSCROLL,646,378,214,34);
        {auto c=popupControl(h,ValueChoice,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL,646,378,214,34);ui::hint(c,L"Choose a value");SendMessageW(c,CB_SETDROPPEDWIDTH,ui::px(560),0);}
        popupControl(h,SetRule,L"BUTTON",L"Set rule",0,868,378,112,34);
        popupControl(h,RangeNote,L"STATIC",L"",SS_LEFT,552,416,428,22);
        popupControl(h,PresetLabel,L"STATIC",L"Preset: replaces every rule with the preset's",SS_LEFT,552,444,428,22);
        {auto combo=popupControl(h,Preset,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL,552,468,308,34);
         for(auto name:{L"Friends",L"Solo archive",L"Public"})SendMessageW(combo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
         ui::hint(combo,L"Choose a preset to read what it does");}
        popupControl(h,UsePreset,L"BUTTON",L"Use preset",0,868,468,112,34);
        popupControl(h,PresetNote,L"STATIC",L"",SS_LEFT,552,508,428,56);
        popupControl(h,Note,L"STATIC",L"",SS_LEFT,20,566,700,44);
        popupControl(h,Refresh,L"BUTTON",L"Refresh",0,760,566,100,36);popupControl(h,Close,L"BUTTON",L"Close",BS_DEFPUSHBUTTON,874,566,106,36);
        for(int id:{Info,RuleDetail,RangeNote,PresetNote,PresetLabel,RulesLabel,ValueLabel,PlayersLabel,WaitingLabel})if(id==RangeNote||id==PresetNote||id==PresetLabel||id==RulesLabel||id==PlayersLabel||id==WaitingLabel)ui::kind(item(id),ui::Kind::Dim);
        SendMessageW(item(Players),LB_SETHORIZONTALEXTENT,1600,0);SendMessageW(item(Queue),LB_SETHORIZONTALEXTENT,1600,0);SendMessageW(item(Reports),LB_SETHORIZONTALEXTENT,1600,0);
        refresh();section(ownerOpensOnRules,ownerOpensOnReports,ownerOpensOnStory);});
}
// Group play (README "A group on one server"). The host's invite: the group's key, the server's port and this PC's
// addresses. It is the same every session while the key and the addresses stay the same.
std::vector<ci_route> inviteRoutes();uint64_t steamHostNumber();std::string crlf(const std::string&);
std::string groupCode(){
    Session s=chosenSession();s.secret=groupKey();auto code=groupInvite(s.secret,worldPort(s),inviteRoutes(),steamHostNumber());
    if(code.empty())throw std::runtime_error("No LAN or Tailscale IPv4 address is available. Connect to a network and try again.");
    return code;
}
void stopVoice(){
    if(!voiceWorker.running())return;
    auto summary=voiceWorker.statsLine();
    voiceWorker.stop();
    voiceSawGame=false;
    if(!summary.empty())diagnostic.Line("VOICE stop "+summary);
}
void startVoiceForGroup(const Session& s){
    stopVoice();
    if(options.prepareOnly)return;
    std::string host=s.group==Group::Host?"127.0.0.1":s.server;
    auto ip=mod::peerAddress(host);
    if(!ip)return;
    ds::voice::WorkerConfig cfg;
    cfg.playerId=s.playerId;
    cfg.serverIp=*ip;
    cfg.serverPort=uint16_t(relayPort(s));   // the relay's UDP port
    cfg.token=s.relayToken.empty()?worldPrefix(s):s.relayToken;
    cfg.serverVoice=s.serverVoice;
    cfg.settings=voiceSettings;
    if(voiceWorker.start(cfg)){
        voiceMuted=false;voiceDeafened=false;voiceSawGame=false;
        diagnostic.Line(std::string("VOICE start mode=")+ds::voice::modeName(voiceSettings.mode));
    }
}
void applyVoiceChange(){
    saveSettings();
    if(voiceSettings.mode==ds::voice::Mode::Off){stopVoice();return;}
    if(voiceWorker.running())voiceWorker.update(voiceSettings,voiceMuted,voiceDeafened);
    else if(haveStrand&&strandSession.serverVoice)startVoiceForGroup(strandSession);
}
void populateVoiceDevices(){
    if(voiceDevicesLoaded)return;
    voiceDevicesLoaded=true;
    voiceInputs=ds::voice::listAudioDevices(true);
    voiceOutputs=ds::voice::listAudioDevices(false);
    auto fill=[](int id,const std::vector<ds::voice::AudioDevice>& list,const std::string& chosen){
        SendMessageW(child(id),CB_RESETCONTENT,0,0);
        int sel=0;
        for(size_t i=0;i<list.size();++i){
            SendMessageW(child(id),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wtext(list[i].name).c_str()));
            if(list[i].id==chosen)sel=int(i);
        }
        SendMessageW(child(id),CB_SETCURSEL,sel,0);
    };
    fill(VoiceInput,voiceInputs,voiceSettings.inputDevice);
    fill(VoiceOutput,voiceOutputs,voiceSettings.outputDevice);
}
fs::path portStateFile(){return options.data/"portmap.state";}
void beginPortOpen(){
    auto file=portStateFile();auto ports=portAsked=portPorts;
    portTask=PortTask::Open;portNote="Opening the server's port on your router...";
    portJob.start([file,ports]{portOutcome=portmap::open(portNet,ports,portmap::Lease,[&](const portmap::State& st){atomicWrite(file,portmap::stateText(st));});});
}
void stopPortMapping();
// After the group's server started: map its port (a job: the router may take seconds to answer or not at all).
void startPortMapping(const Session& s){
    if(!portmap::wanted(portMapping,true,options.prepareOnly)||options.direct)return;
    portPorts={worldPort(s)};portClosed=false;
    if(portJob.busy()){portPending=true;return;}
    if(portMapped&&portAsked==portPorts)return;
    if(portMapped)stopPortMapping();   // opened on the Host page for another port than the one the server got
    beginPortOpen();
}
// On the page Host a game already: the invite that is shown and copied there then has the internet address in it, and a refusal is known before anyone waits for a friend.
void openPortEarly(){
    if(!uiPreview.empty()||portMapped||portRefused||(portJob.busy()&&portTask==PortTask::Open))return;   // (busy with what an earlier launcher left: then after that)
    try{startPortMapping(chosenSession());}catch(const std::exception& e){launcher::logSwallow("router: asking before the start",e);}}
launcher::reach::Router routerNow(){using R=launcher::reach::Router;return !portMapping?R::Off:portJob.busy()&&portTask==PortTask::Open?R::Asking:portRefused?R::Refused:portMapped?R::Open:R::Asking;}
std::vector<ci_route> inviteRoutes(){return portmap::withInternet(localRoutes(),portMapped?portOutcome:portmap::Outcome());}
void showElsewhere(){
    enum {Text=881,Open,Shut};Popup pop;
    pop.command=[&](int id){if(id==Open)ShellExecuteW(pop.h,L"open",wtext(launcher::reach::Guide).c_str(),nullptr,nullptr,SW_SHOWNORMAL);else if(id==Shut)pop.done=true;};
    runPopup(pop,L"How friends elsewhere can join",780,600,[&](HWND h){
        popupControl(h,Text,L"EDIT",wtext(crlf(launcher::reach::steps())).c_str(),ES_READONLY|ES_MULTILINE|WS_VSCROLL,20,20,724,456);
        popupControl(h,Open,L"BUTTON",L"Open the guide",0,20,496,352,44);
        popupControl(h,Shut,L"BUTTON",L"Close",BS_DEFPUSHBUTTON,392,496,352,44);focusOn(GetDlgItem(h,Shut));});}
// ---- Friends come in through Steam (steamlink_win.h, ../docs/design/steam-link.md): the host's side runs while the group is hosted, the friend's side from
// the join on. Both are processes of their own, so that Steam can start the game.
namespace sl=launcher::steamlink;
sl::Link hostLink,friendLink;SRWLOCK friendLinkLock=SRWLOCK_INIT;bool devSteamLink=false;std::string hostLinkSaid;   // devSteamLink: --dev-steam-link, a test copy uses Steam too
fs::path steamFile(){return fs::path(gameFolder)/L"steam_api64.dll";}
bool steamVersion(){return !gameFolder.empty()&&saveStore()==saves::Store::Steam;}
bool steamForFriends(){return saved.steamJoin&&steamVersion()&&(!options.direct||devSteamLink);}
uint64_t steamHostNumber(){   // for the invite: the account that is signed in where the link knows it, else the one that plays here
    if(!steamForFriends())return 0;
    if(hostLink.running()&&hostLink.me())return hostLink.me();
    const auto a=steamAccount();return a?76561197960265728ull+a:0;}
void openHostLink(const Session& s,bool gameComes){
    if(!steamForFriends()||(options.prepareOnly&&!options.hostServer))return;
    if(!hostLink.open(sl::Link::hostName(worldPort(s)),true,s.secret,worldPort(s),0,steamFile(),gameComes))diagnostic.Line("steam link: Windows did not start it");}
// Steam starts no game while a program of ours holds it (LaunchOptions::beforeStore).
void linksMakeWay(bool joining){
    hostLink.makeWay();if(joining)friendLink.makeWay();else friendLink.close();
    if(!sl::steamFree(15000))diagnostic.Line("steam link: Steam still counts the game as running");}
void closeHostLink(){hostLink.close();hostLinkSaid.clear();}
// What the player should know of it, for the page Host a game and while playing; empty: nothing to say.
std::string hostLinkLine(){
    if(!steamForFriends())return {};
    const int n=hostLink.friends();if(n)return n==1?"1 friend is connected through Steam.":std::to_string(n)+" friends are connected through Steam.";
    if(hostLink.running()&&hostLink.state()==sl::State::NoSteam)return "The way through Steam is closed: "+hostLink.why();
    return {};}
// The group's server of an invite: at one of its addresses, else through Steam. false: nobody there, `why` says it when Steam was tried. `waiting`: called
// while Steam looks for the host (some seconds).
bool reachGroup(const ci_invite& invite,const Session& mine,Session& out,std::string& why,const std::function<void()>& waiting={}){
    why.clear();
    if(const int route=groupRoute(invite,probeServers(invite));route>=0){out=groupJoin(invite,route,mine);return true;}
    if(!(invite.flags&CI_FLAG_STEAM)||!invite.steam_lobby||(options.direct&&!devSteamLink))return false;
    using launcher::reach::SteamEnd;using launcher::reach::noSteamAnswer;
    if(!steamVersion()){why=noSteamAnswer(SteamEnd::NotSteam,"");return false;}
    struct Alone {Alone(){AcquireSRWLockExclusive(&friendLinkLock);}~Alone(){ReleaseSRWLockExclusive(&friendLinkLock);}} alone;   // the window and the rounds after a game
    if(!friendLink.open(sl::Link::friendName(invite.steam_lobby,invite.secret),false,invite.secret,0,invite.steam_lobby,steamFile(),false)){why=noSteamAnswer(SteamEnd::NoSteam,"Windows did not start it.");return false;}
    diagnostic.Line("steam link: looking for the host");
    auto end=SteamEnd::Nobody;std::string said;
    for(const auto from=GetTickCount64();GetTickCount64()-from<35000;){
        const auto st=friendLink.state();
        if(st==sl::State::Linked&&friendLink.port()){diagnostic.Line("steam link: connected after "+std::to_string((GetTickCount64()-from)/100)+" tenths of a second");out=groupJoinSteam(invite,friendLink.port(),mine);return true;}
        if(st==sl::State::Refused){end=SteamEnd::Refused;break;}
        if(st==sl::State::NoSteam||st==sl::State::Ended){said=friendLink.why();if(st==sl::State::Ended||GetTickCount64()-from>9000){end=SteamEnd::NoSteam;break;}}
        if(st==sl::State::Calling&&friendLink.tries()>=2)break;
        if(waiting)waiting();
        Sleep(50);}
    diagnostic.Line("steam link: no way to the host ("+std::to_string(int(end))+(said.empty()?"":", "+said)+(friendLink.why().empty()?"":", "+friendLink.why())+")");
    friendLink.close();why=noSteamAnswer(end,said.empty()?"Start Steam and sign in.":said);return false;}
void startPortCleanup(){
    // A mapping a crashed launcher left behind: remove what its state file names, then the file.
    std::ifstream f(portStateFile(),std::ios::binary);if(!f)return;
    std::string text((std::istreambuf_iterator<char>(f)),{});auto st=portmap::parseState(text);std::error_code ec;
    if(!st){fs::remove(portStateFile(),ec);return;}
    auto file=portStateFile();portTask=PortTask::Cleanup;
    portJob.start([st,file]{portOutcome=portmap::Outcome();portOutcome.state=*st;portOutcome.ok=portmap::close(portNet,*st);if(portOutcome.ok){std::error_code e;fs::remove(file,e);}});
}
void portAnnounce(const std::string& text,const std::string& log){portNote=text;diagnostic.Line("port mapping: "+log);playStatus+=" "+text;}   // the log never carries an address
// The job finished (or is waited for): take its result.
void portCollect(){
    portJob.collect();
    auto task=portTask;portTask=PortTask::None;std::error_code ec;
    auto now=int64_t(std::time(nullptr));
    if(task==PortTask::Open) {
        portMapped=portOutcome.ok;
        if(portOutcome.ok){portRenewAt=portOutcome.lease?now+std::max<int64_t>(60,portOutcome.lease/2):0;}
        else fs::remove(portStateFile(),ec);   // nothing was left mapped
        portRefused=!portOutcome.ok||!portmap::publicAddress(portOutcome.external);
        portAnnounce(portmap::describe(portOutcome,portAsked.empty()?0:portAsked[0]),portOutcome.ok?"opened with "+portOutcome.state.method:"not opened: "+portOutcome.why);
    } else if(task==PortTask::Renew) {
        if(portRenewFailed.empty()){portOutcome=portRenewed;portRenewAt=portOutcome.lease?now+std::max<int64_t>(60,portOutcome.lease/2):0;}
        else{portRenewAt=now+300;portAnnounce("Could not renew the router's port mapping: "+portRenewFailed,"renew failed: "+portRenewFailed);}
    } else if(task==PortTask::Cleanup) {
        if(portOutcome.ok)diagnostic.Line("port mapping: removed what an earlier launcher left on the router");
        portOutcome=portmap::Outcome();
    }
}
void portTick(){
    if(portJob.finished())portCollect();
    if(portJob.busy())return;
    if(portPending){portPending=false;if(portmap::wanted(portMapping,true,options.prepareOnly)&&!(portMapped&&portAsked==portPorts)){if(portMapped)stopPortMapping();beginPortOpen();}return;}
    if(portMapped&&portRenewAt&&int64_t(std::time(nullptr))>=portRenewAt) {
        auto state=portOutcome.state;portTask=PortTask::Renew;
        portJob.start([state]{auto o=portmap::renew(portNet,state,portmap::Lease);portRenewFailed=o.ok?std::string():o.why.empty()?std::string("no answer"):o.why;if(o.ok)portRenewed=o;});
    }
}
// Hosting stops (the launcher closes, or the box is cleared): take the mapping off the router now, waiting for a job in progress.
void stopPortMapping(){
    portPending=portRefused=false;
    if(portJob.busy()||portJob.finished())portCollect();
    if(!portMapped)return;
    auto state=portOutcome.state;std::error_code ec;
    if(portmap::close(portNet,state))fs::remove(portStateFile(),ec);
    else diagnostic.Line("port mapping: could not remove the mapping; it ends by itself within an hour and is retried at the next start");
    portMapped=false;portOutcome=portmap::Outcome();portRenewAt=0;portNote.clear();
}
// ---- Playthroughs on the Play page (playflow.h has the rules; this is the window side) ------------------------------------
int64_t localOffset(int64_t t){time_t tt=time_t(t);tm local{};if(localtime_s(&local,&tt))return 0;return int64_t(_mkgmtime(&local))-int64_t(tt);}   // local time minus UTC, in seconds
std::string crlf(const std::string& s){std::string o;for(char c:s){if(c=='\n')o+='\r';o+=c;}return o;}
// The "Playing:" line on Play: the active playthrough and its newest save. Never throws.
void refreshPlayLine(){
    try{
        if(!store)playLine="";
        else if(!store->error().empty())playLine="Your saves cannot be used right now: "+store->error();
        else if(!store->ok())playLine="Your playthroughs could not be read.";
        else if(auto p=store->get(store->active()))playLine=pf::playingLine(*p,store->progress(p->id));
        else playLine="Playing: no playthrough yet";
    }catch(const std::exception& e){playLine=std::string("Your saves cannot be read: ")+e.what();}
}
// After a change to the active saves outside the store (the game, a test save, a copy of the Steam saves).
void afterSavesChanged(){
    try{if(store&&store->ok()&&store->error().empty())store->refresh(store->active());}catch(const std::exception& e){diagnostic.Line(std::string("playthroughs: ")+e.what());}
    refreshPlayLine();
}
// The game must not start while the store is blocked or a switch failed (a plain sentence says why).
// The save for Play online (onlinesave.h): the ready-made one is only borrowed. The player's own story again, when there is something to give back.
void ownStoryAgain(){
    if(!store||!store->ok()||store->busy())return;
    try{if(on::giveBack(*store)){diagnostic.Line("online save: the player's own story is active again");afterSavesChanged();}}
    catch(const std::exception& e){diagnostic.Line(std::string("online save: not given back: ")+e.what());}}
// Before a start that is his own story's: never with the ready-made save in its place, which a group would take for the host's story.
void ownStoryForStart(){
    ownStoryAgain();
    if(store&&store->ok()&&on::back(*store).what!=on::Plan::Stay)throw std::runtime_error("Your own story could not be put back in place of the ready-made save, so nothing was started. Another program may be holding a save file: wait a moment and try again.");}
on::Pick onlinePick(){return on::pick(saved.onlineSave,store&&store->ok()&&!on::isReady(*store)&&ownSave().has_value());}
void requireStart(){if(auto why=store?pf::startBlocker(*store):std::string("Your playthroughs are not loaded yet.");!why.empty())throw std::runtime_error(why);}
void flatBar(HWND bar){
    if(auto lib=LoadLibraryW(L"uxtheme.dll")){auto f=reinterpret_cast<HRESULT(WINAPI*)(HWND,LPCWSTR,LPCWSTR)>(reinterpret_cast<void*>(GetProcAddress(lib,"SetWindowTheme")));if(f)f(bar,L"",L"");}
    SendMessageW(bar,PBM_SETBARCOLOR,0,ui::cr(ui::state().pal.accent));SendMessageW(bar,PBM_SETBKCOLOR,0,ui::cr(ui::state().pal.card));
}
// The question when the host's save and the player's are both there to choose from: both shown, the safe answer first.
pf::Answer askJoin(const pf::Plan& plan,const std::string& mineName){
    enum {Text=811,Mine,Take,Cancel};
    Popup pop;auto answer=pf::Answer::Cancel;
    pop.command=[&](int id){if(id==Mine)answer=pf::Answer::Mine;if(id==Take)answer=pf::Answer::Take;pop.done=true;};
    runPopup(pop,plan.act==pf::Plan::Warn?L"Your save is further ahead":L"Which save do you start from?",820,640,[&](HWND h){
        popupControl(h,Text,L"EDIT",wtext(crlf(pf::askText(plan,mineName,localOffset(int64_t(std::time(nullptr)))))).c_str(),ES_READONLY|ES_MULTILINE|WS_VSCROLL,20,20,764,436);
        popupControl(h,Mine,L"BUTTON",L"Use my own save",BS_DEFPUSHBUTTON,20,476,764,46);
        popupControl(h,Take,L"BUTTON",L"Use the host's save",0,20,532,374,40);popupControl(h,Cancel,L"BUTTON",L"Cancel: do not start the game",0,410,532,374,40);
        ui::role(GetDlgItem(h,Mine),ui::Role::Primary);focusOn(GetDlgItem(h,Mine));});
    return answer;
}
// The server's id is whatever it says: when it names a playthrough the player has but the invite is another one, ask.
// Start a new one is the default; Cancel (Esc) does not start the game (Spoof::None).
pf::Spoof askSpoof(const std::string& serverName,const std::string& oldName){
    enum {Text=831,Old,New};
    Popup pop;auto answer=pf::Spoof::None;
    pop.command=[&](int id){answer=id==Old?pf::Spoof::UseOld:pf::Spoof::StartNew;pop.done=true;};
    runPopup(pop,L"A server you may know",780,420,[&](HWND h){
        popupControl(h,Text,L"EDIT",wtext(crlf("This server says it is "+serverName+", but its invite is not the one you joined with.\n\nYou have a playthrough for a server with that name: \""+oldName+"\". Anyone can run a server and give it any name, so taking a save into your playthrough could replace what you play.\n\nStart a new playthrough for this invite, or use \""+oldName+"\" anyway. Nothing changes until you choose; Esc does not start the game.")).c_str(),ES_READONLY|ES_MULTILINE|WS_VSCROLL,20,20,724,250);
        popupControl(h,New,L"BUTTON",L"Start a new one",BS_DEFPUSHBUTTON,20,290,724,46);
        popupControl(h,Old,L"BUTTON",L"Use that playthrough",0,20,346,724,40);
        ui::role(GetDlgItem(h,New),ui::Role::Primary);focusOn(GetDlgItem(h,New));});
    return answer;
}
// The first start of a co-op story with nothing in it yet: somebody who has played the game before expects to go on from there, and would
// otherwise find himself in the opening scene. Asked until there is a co-op save; false: the game is not started, `said` tells why.
enum class FirstSave {Cancel,Bring,New};
FirstSave askFirst(){
    enum {Text=891,Bring,New,Cancel};
    Popup pop;auto answer=FirstSave::Cancel;pop.command=[&](int id){answer=id==Bring?FirstSave::Bring:id==New?FirstSave::New:FirstSave::Cancel;pop.done=true;};
    runPopup(pop,L"Where does your story start?",720,430,[&](HWND h){
        popupControl(h,Text,L"STATIC",L"You have played this game on this PC before. OpenStrand keeps its saves apart from your ordinary ones, and there is none in co-op yet.\n\nBring your own progress along? It is copied. Your ordinary save stays exactly as it is.",SS_LEFT,20,20,664,130);
        popupControl(h,Bring,L"BUTTON",L"Bring my own progress",BS_DEFPUSHBUTTON,20,168,664,50);
        popupControl(h,New,L"BUTTON",L"Start the story from the beginning",0,20,230,664,44);
        popupControl(h,Cancel,L"BUTTON",L"Cancel: do not start the game",0,20,286,664,40);
        ui::role(GetDlgItem(h,Bring),ui::Role::Primary);focusOn(GetDlgItem(h,Bring));});
    return answer;
}
bool settleFirst(std::string& said){
    if(!store||!store->ok()||store->busy()||ownSave())return true;
    const auto id=gameAccount();if(!id.known())return true;   // said by the start itself
    const auto from=ordinaryGame(id)/id.folder();
    if(!saves::newest(from))return true;                      // no save on this PC: a new story is the only way
    const auto answer=askFirst();
    if(answer==FirstSave::New)return true;
    if(answer==FirstSave::Cancel){said="Not started: you cancelled before the game started.";return false;}
    if(!backupAllowed(gameRunning(gameFolder)))throw std::runtime_error("Close the game before copying saves.");
    saves::importOrdinary(from,coopGame(id)/id.folder(),options.data/"backups"/("before-import-"+std::to_string(std::time(nullptr))));
    afterSavesChanged();said="You go on from a copy of your ordinary save.";return true;
}
// The host's save from the server, with its progress and a Cancel (the part already received is kept to resume).
// `group`: the group's save instead of the host's (groupflow.h).
bool downloadStory(const strand::Target& t,const storysave::Meta& m,std::string& bytes,std::string& why,const gf::Meta* group=nullptr){
    enum {Info=821,Bar,Cancel};
    std::atomic<int64_t> got{0};std::atomic<bool> stop{false};storysave::Download result;update::Job job;
    auto temp=options.data/"playthroughs"/("host-save-"+m.hash.substr(0,16)+".part");
    {std::error_code ec;fs::create_directories(temp.parent_path(),ec);}
    job.start([&]{auto send=strand::transport(t);auto on=[&](int64_t g,int64_t){got=g;return !stop.load();};result=group?gf::download(t,send,*group,temp,on):storysave::download(t,send,m,temp,0,on);});
    Popup pop;
    pop.command=[&](int id){if(id==Cancel){stop=true;EnableWindow(GetDlgItem(pop.h,Cancel),FALSE);SetWindowTextW(GetDlgItem(pop.h,Info),L"Stopping...");}};
    pop.tick=[&]{
        int pc=m.size>0?int(got.load()*100/m.size):0;
        if(!stop)SetWindowTextW(GetDlgItem(pop.h,Info),wtext((group?"Taking the group's save: ":"Taking the host's save: ")+std::to_string(pc)+" %").c_str());
        SendMessageW(GetDlgItem(pop.h,Bar),PBM_SETPOS,WPARAM(pc),0);
        if(job.finished())pop.done=true;};
    runPopup(pop,group?L"Getting the group's save":L"Getting the host's save",640,230,[&](HWND h){
        popupControl(h,Info,L"STATIC",group?L"Taking the group's save: 0 %":L"Taking the host's save: 0 %",SS_LEFT,20,20,584,26);
        popupControl(h,Bar,PROGRESS_CLASSW,L"",PBS_SMOOTH,20,60,584,18);flatBar(GetDlgItem(h,Bar));SendMessageW(GetDlgItem(h,Bar),PBM_SETRANGE,0,MAKELPARAM(0,100));
        popupControl(h,0,L"STATIC",L"Your own saves are not touched until it is complete. Cancel keeps what was received, so the next try goes on from there.",SS_LEFT,20,92,584,48);
        popupControl(h,Cancel,L"BUTTON",L"Cancel",BS_DEFPUSHBUTTON,404,152,200,38);});
    if(!job.finished()){stop=true;}   // the window was closed: stop and wait for the transfer
    while(job.busy()){Sleep(30);if(job.finished())break;}
    job.collect();
    if(!result.ok){why=result.message.empty()?std::string("The download did not complete."):result.message;return false;}
    bytes=std::move(result.bytes);std::error_code ec;fs::remove(temp,ec);return true;
}
// Joining a group server: the host's story save, when the server keeps one and the player's choices say so. false: do not start the game.
// The right save for a group start: with the game's own online service the playthrough kept for it (made now, as a copy of the ordinary saves, when there is none), without it never that
// one (playflow.h serviceSave, serviceLeave). false: the player said no. `said`: what was changed, in a sentence.
bool settleSave(bool service,std::string& said){
    auto name=[&](const std::string& id){auto p=store->get(id);return p?p->name:std::string();};
    if(!service){
        const auto l=pf::serviceLeave(*store);if(!l.leaves)return true;
        const auto was=store->active();
        if(l.id.empty()){store->setField(was,pf::ServiceField,"0");return true;}
        store->activate(l.id);afterSavesChanged();said="You play \""+name(l.id)+"\" again; \""+name(was)+"\" is kept for the game's own online service.";return true;}
    const auto p=pf::serviceSave(*store);const auto was=store->active();
    if(p.what==pf::ServiceSave::Ready)return true;
    if(p.what==pf::ServiceSave::Switch){
        store->activate(p.id);store->setField(p.id,pf::ServiceBefore,was);afterSavesChanged();
        said="You play \""+name(p.id)+"\", the save kept for the game's own online service.";return true;}
    const auto id=gameAccount();if(!id.known())throw std::runtime_error(noAccount());
    const auto from=ordinaryGame(id)/id.folder();const auto newest=saves::newest(from);
    if(say(window,(std::wstring(L"On the game's own online service you play a copy of your ordinary save. It is kept apart from your other co-op stories, because those hold structures and cargo that service has never heard of.\n\n")
        +(newest?L"Copy your ordinary saves now? They are only read, never changed.":L"You have no ordinary save on this PC, so the game starts a new story. Go on?")).c_str(),L"A save for the game's own online service",MB_YESNO|MB_ICONQUESTION)!=IDYES){
        said="Not started: no save for the game's own online service was made.";return false;}
    const auto made=store->create("With friends, on the game's own service",pt::Kind::Own);
    store->setField(made,pf::ServiceField,"1");store->setField(made,pf::ServiceBefore,was);store->activate(made);
    if(newest)saves::importOrdinary(from,coopGame(id)/id.folder(),options.data/"backups"/("before-import-"+std::to_string(std::time(nullptr))));
    afterSavesChanged();said="You play a copy of your ordinary save, kept for the game's own online service.";return true;
}
// The file of the ready-made save: beside the launcher, or from the release, in a small window that can be left.
bool fetchReady(std::string& bytes,std::string& why){
    enum {Info=841,Cancel};
    on::Got got;update::Job job;const std::vector<fs::path> places{executable.parent_path(),options.data/"online-save"};
    job.start([&]{got=on::get(places,update::winhttpFetch);});
    for(int i=0;i<15&&!job.finished();++i)Sleep(20);   // a copy that is here already: no window
    bool left=false;
    if(!job.finished()){
        Popup pop;pop.command=[&](int id){if(id==Cancel){left=true;pop.done=true;}};pop.tick=[&]{if(job.finished())pop.done=true;};
        runPopup(pop,L"Getting the ready-made save",640,190,[&](HWND h){
            popupControl(h,Info,L"STATIC",L"Getting the ready-made save (2 MB). This happens only once.",SS_LEFT,20,20,584,60);
            popupControl(h,Cancel,L"BUTTON",L"Cancel",BS_DEFPUSHBUTTON,404,100,200,38);});
        if(!job.finished()){left=true;update::stopFetching=true;while(!job.finished())Sleep(30);update::stopFetching=false;}}
    job.collect();
    if(left){why="Not started: you cancelled before the save was there.";return false;}
    if(got.bytes.empty()){why=got.why;return false;}
    bytes=std::move(got.bytes);return true;}
// Play online: the save that was chosen, made or switched to. false: the game is not started, `said` tells why.
bool settleOnline(std::string& said){
    const auto pick=onlinePick();if(saved.onlineSave.empty()){saved.onlineSave=on::text(pick);saveSettings();}   // from now on it is his choice, whatever other saves he makes
    if(pick==on::Pick::Ready){
        const auto p=on::ready(*store);
        if(p.what!=on::Plan::Make)if(const auto id=gameAccount();id.known()){const auto of=p.what==on::Plan::Stay?store->active():p.id;
            if(on::lacks(*store,of,id)){std::string bytes;if(!fetchReady(bytes,said))return false;store->takeHostSave(of,id,bytes);}}
        if(p.what==on::Plan::Stay)return true;
        if(p.what==on::Plan::Switch)on::borrow(*store,p.id);
        else{const auto id=gameAccount();if(!id.known())throw std::runtime_error(noAccount());
            std::string bytes;if(!fetchReady(bytes,said))return false;
            on::make(*store,id,bytes);}
        afterSavesChanged();said="You play the ready-made save. Your own story is active again when you stop.";return true;}
    ownStoryForStart();
    if(ownSave())return true;
    const auto id=gameAccount();if(!id.known())throw std::runtime_error(noAccount());
    const auto from=ordinaryGame(id)/id.folder();
    if(!saves::newest(from)){
        if(say(window,L"You have no save on this PC yet, so the game starts a new story. The first hours of it are played inside, alone, before you reach the others.\n\nStart a new story? With No you can choose the ready-made save instead.",L"No save yet",MB_YESNO|MB_ICONQUESTION)==IDYES)return true;
        said="Not started. Choose the ready-made save to be in the open world at once.";return false;}
    saves::importOrdinary(from,coopGame(id)/id.folder(),options.data/"backups"/("before-import-"+std::to_string(std::time(nullptr))));
    afterSavesChanged();said="You play a copy of your ordinary save. The ordinary one is not changed.";return true;}
// ---- Catching up with the group (groupflow.h, docs/design/group-story-save.md) ----
std::string groupAnswer;   // --group-catch-up yes|no: the answer of a start without a window
std::string awayAnswer;    // --group-away yes|no: play on alone when the server does not answer
constexpr const char* AwayLater=" The orders you finish go to the group when its server is back.";
struct GroupStory {bool on=false,exiting=false,back=false;std::optional<ci_invite> away;gf::Session session;std::string refused,news,line,gear;std::optional<gf::Turn::Back> own;gf::Turn first;std::string turn;int64_t asked=0;DWORD next=0;int rounds=0;} groupStory;
update::Job groupJob;gf::Round groupGot;std::string groupGotRefused;
bool keepsGroupStory(const strand::Policy& rules){return rules.value("story_save")=="on"&&!rules.value("group_story").empty()&&rules.value("group_story")!="off";}   // an older server has no such rule
int64_t groupNumber(const std::string& id,const char* key){try{return std::stoll(store->field(id,key));}catch(const std::exception&){return 0;}}
void keepGroupNumber(const std::string& id,const char* key,int64_t value){if(groupNumber(id,key)!=value)try{store->setField(id,key,std::to_string(value));}catch(const std::exception& e){launcher::logSwallow("group story: keeping a number",e);}}
gf::Session groupSession(const std::string& id){
    gf::Session c;c.offer=groupChoices.storyOffer;c.epoch=groupNumber(id,gf::EpochField);c.declined=groupNumber(id,gf::DeclinedField);c.playthrough=id;c.store=saveStore();return c;}
// Whether the server takes this player's story, kept for a start at which it cannot be asked.
void keepPublish(const std::string& id,const gf::Round& r){
    if(r.look==gf::Look::Failed)return;
    const std::string now=r.look==gf::Look::Ok&&r.state.mayPublish?"1":"0";if(store->field(id,gf::PublishField)==now)return;
    try{store->setField(id,gf::PublishField,now);}catch(const std::exception& e){launcher::logSwallow("group story: keeping what the server takes",e);}}
bool askGroup(const gf::Question& q,const std::string& given=groupAnswer){
    if(!given.empty()||!window)return given=="yes";
    enum {Text=861,Yes,No};
    Popup pop;bool yes=false;
    pop.command=[&](int id){yes=id==Yes;pop.done=true;};
    runPopup(pop,wtext(q.title).c_str(),780,440,[&](HWND h){
        popupControl(h,Text,L"EDIT",wtext(crlf(q.text)).c_str(),ES_READONLY|ES_MULTILINE|WS_VSCROLL,20,20,724,296);
        popupControl(h,Yes,L"BUTTON",wtext(q.yes).c_str(),BS_DEFPUSHBUTTON,20,336,352,44);
        popupControl(h,No,L"BUTTON",wtext(q.no).c_str(),0,392,336,352,44);
        ui::role(GetDlgItem(h,Yes),ui::Role::Primary);focusOn(GetDlgItem(h,Yes));});
    return yes;
}
std::string splitAnswer;   // --group-split group|other: the owner's answer at a start without a window
// The story of the group is split and this player runs the server: which side it goes on from. 0: decided later.
int64_t askSplit(const gf::State& s){
    if(!s.save||!s.split)return 0;
    if(!splitAnswer.empty()||!window)return splitAnswer=="group"?s.save->generation:splitAnswer=="other"?s.split->generation:0;
    enum {Text=871,Save,Other,Later};const auto q=gf::splitQuestion(s);
    Popup pop;int64_t chosen=0;pop.command=[&](int id){chosen=id==Save?s.save->generation:id==Other?s.split->generation:0;pop.done=true;};
    runPopup(pop,wtext(q.title).c_str(),780,500,[&](HWND h){
        popupControl(h,Text,L"EDIT",wtext(crlf(q.text)).c_str(),ES_READONLY|ES_MULTILINE|WS_VSCROLL,20,20,724,240);
        popupControl(h,Save,L"BUTTON",wtext(q.yes).c_str(),0,20,276,724,44);popupControl(h,Other,L"BUTTON",wtext(q.no).c_str(),0,20,328,724,44);
        popupControl(h,Later,L"BUTTON",L"Decide later",0,20,390,724,40);focusOn(GetDlgItem(h,Later));});   // nothing chosen for the group by a quick Enter
    return chosen;
}
// The owner's own start: a split is settled first, then their story is compared with what the group goes on from.
void settleAtStart(strand::Target t,const strand::Policy& rules){
    if(!keepsGroupStory(rules))return;
    try{
        std::string why;gf::State s,after;const auto send=strand::transport(t);if(!gf::introduce(t,rules,int64_t(std::time(nullptr)),why)||gf::describe(t,send,s,why)!=gf::Look::Ok||!s.split)return;
        const auto chosen=askSplit(s);if(!chosen){diagnostic.Line("group story at the start: split, the owner decides later");return;}
        if(gf::settle(t,send,"choose",chosen,after,why))diagnostic.Line(std::string("group story at the start: the owner settled the split, ")+(chosen==s.save->generation?"the group's save":"the other side"));
        else{styleNote+=" The split of the group's story is still open: "+why;diagnostic.Line("group story at the start: the split was not settled: "+why);}
    }catch(const std::exception& e){diagnostic.Line(std::string("group story at the start: ")+e.what());}
}
// At a start, before the game: whether the group is further on than the playthrough `id` and the player wants to go on from there. A story that
// is further on than the group's goes up here too, for a launcher that was closed while the game ran. It never stands in the way of the start.
struct GroupPick {bool take=false;gf::State state;bool compared=false,undone=false;};   // undone: his own save is back, as he wished for in the game
// ---- The player's own gear and lockers over such a start (ownthings.h) ----
own::Places ownPlaces(const std::string& id,const std::string& server){return {finishMod(),store->setFolder(id)/gameAccount().folder(),options.data/"playthroughs"/id,id,server};}
// Read before another save takes the place of the one in `id`. Only a server of this version gives a player their things back.
own::Before ownBefore(const std::string& id,const strand::Policy& rules){
    if(id.empty()||!gameAccount().known()||rules.value("group_story").empty())return {};
    try{const auto at=ownPlaces(id,rules.server);own::settle(at);auto b=own::before(at);b.shared=rules.value("cargo")=="on";return b;}
    catch(const std::exception& e){launcher::logSwallow("own things: looking at the save",e);return {};}}
void ownTaken(const std::string& id,const strand::Policy& rules,const own::Before& before){
    try{const auto p=store->get(id);if(before.any()&&p&&own::taken(ownPlaces(id,rules.server),before,p->hostFingerprint,groupChoices.takeGear,int64_t(std::time(nullptr))))
            diagnostic.Line("own things: "+std::to_string(before.gear->items.items().size())+" to give back ("+groupChoices.takeGear+")"+(before.settled?", the rest is with the group":""));
        else if(before.any()&&!before.gear)diagnostic.Line("own things: nobody noted what was in the save");
    }catch(const std::exception& e){diagnostic.Line(std::string("own things: not kept: ")+e.what());}}
// "Undo last host save" of a playthrough: the save that was replaced is back, and what was made for the player in the other one is owed no more.
bool undoTake(const std::string& id){
    const auto p=store->get(id);if(!p)return false;
    const auto host=p->hostFingerprint;const bool done=store->undo(id,gameAccount());
    // The save that is back belongs to the group as it was then: without this a story the owner did not choose would go up as a new split.
    if(done){const auto epoch=groupNumber(id,gf::EpochField),before=groupNumber(id,gf::BeforeField);if(before){keepGroupNumber(id,gf::EpochField,before);keepGroupNumber(id,gf::BeforeField,epoch);}}
    if(done)try{own::undone(ownPlaces(id,{}),host,int64_t(std::time(nullptr)));}catch(const std::exception& e){diagnostic.Line(std::string("own things: the undo was not noted: ")+e.what());}
    return done;}
bool undoFirst=false;   // --group-undo: a start without a window takes the last one back before it asks the server
// The game's menu shows the settings, and what the player changes there comes back here (../world/menusettings_format.h).
void tellMenu(const Session& s){
    const bool hosted=s.group==Group::Join&&!ad::ruleWords(menuRule).empty();const ad::Set hosts{s.choices,s.quickChat};
    try{atomicWrite(finishMod()/world::menusettings::SettingsFile,world::menusettings::document(ad::forMenu(adviceSet(),hosted?&hosts:nullptr)).dump());}
    catch(const std::exception& e){launcher::logSwallow("the settings for the game's menu",e);}}
bool takeMenuWishes(){
    const auto file=finishMod()/world::menusettings::WishesFile;std::error_code ec;const auto size=fs::file_size(file,ec);if(ec)return false;
    std::string text;if(size<=world::menusettings::FileBytes){std::ifstream f(file,std::ios::binary);text.assign(std::istreambuf_iterator<char>(f),{});}
    fs::remove(file,ec);if(ec)return false;                                  // (the game is writing it: the next look)
    try{const auto w=world::menusettings::wishes(json::parseFile(text,world::menusettings::FileBytes));const auto now=ad::wished(adviceSet(),w,false);groupChoices=now.choices;quickChat=now.quickChat;
        writeSettings();for(auto& [k,v]:w)diagnostic.Line("settings: "+k+" is "+v+" now, changed in the game");return !w.empty();}
    catch(const std::exception& e){diagnostic.Line(std::string("settings changed in the game: not readable: ")+e.what());return false;}}
void menuWishTick(){static ULONGLONG at=0;const auto now=GetTickCount64();if(now<at)return;at=now+2000;if(takeMenuWishes()){showChoices();render();}}
void ownHandOver(const Session& s){
    tellMenu(s);
    if(!store||!store->ok()||!gameAccount().known())return;
    try{own::handOver(ownPlaces(store->active(),s.group==Group::None?std::string():finishContext.server));}catch(const std::exception& e){diagnostic.Line(std::string("own things: the game was not told: ")+e.what());}}
constexpr const char* BackOnOwn=" You are back on your own save. The other one is kept in its history.";
void dropWish(){std::error_code ec;fs::remove(finishMod()/world::groupstory::WishFile,ec);}
// "Go back to my own save", chosen in the game's menu: before the group is looked at, so that nobody is asked the same again at once.
bool wishedUndo(const std::optional<gf::Wish>& w,const std::string& id){
    const auto p=store->get(id);if(!w||w->say!="undo"||w->of!=id||!p||p->hostFingerprint.empty()||w->back!=p->hostFingerprint)return false;
    const bool done=undoTake(id);dropWish();if(done)afterSavesChanged();
    diagnostic.Line(std::string("group story at the start: ")+(done?"back on the own save, as wished for in the game":"the own save could not be put back"));return done;}
std::optional<gf::Turn::Back> undoable(const std::string& id){
    try{const auto me=gameAccount();if(!me.known())return {};const auto book=gf::readBook(finishMod());
        return gf::back(*store,id,me,[&](const std::string& entry){return options.data/"playthroughs"/id/"history"/entry/me.folder();},book,gf::mine(store->setFolder(id)/me.folder(),book));}
    catch(const std::exception& e){launcher::logSwallow("group story: what can be taken back",e);return {};}}
// What the game's menu shows of the next start.
void tellTurn(gf::Turn t){
    t.back=groupStory.own;const auto text=world::groupstory::document(t).dump();if(text==groupStory.turn)return;
    try{atomicWrite(finishMod()/world::groupstory::TurnFile,text);groupStory.turn=text;}catch(const std::exception& e){launcher::logSwallow("group story: telling the game about the next start",e);}}
GroupPick groupAtStart(strand::Target t,const strand::Policy& rules,const std::string& id){
    GroupPick out;groupStory.first={};if(!keepsGroupStory(rules)||!gameAccount().known())return out;
    try{
        std::string why;if(!gf::introduce(t,rules,int64_t(std::time(nullptr)),why)){diagnostic.Line("group story at the start: "+why);return out;}
        const auto wish=gf::readWish(finishMod());const bool undone=out.undone=wishedUndo(wish,id);
        auto c=groupSession(id);std::string refused;auto r=gf::round(t,strand::transport(t),c,finishMod(),store->setFolder(id)/gameAccount().folder(),refused);
        diagnostic.Line("group story at the start: "+gf::line(r));
        keepPublish(id,r);if(r.look!=gf::Look::Ok)return out;
        if(wish&&wish->of==id)dropWish();                 // done now, or about another save of the group than the one there is: he is asked
        out.state=r.state;out.compared=r.decision.next!=gf::Next::Unknown;if(r.adopt)keepGroupNumber(id,gf::EpochField,r.state.epoch);
        // What he said to it in the game's menu, or that he has just gone back to his own save: that was the answer.
        auto said=undone?std::optional<bool>(false):gf::answered(wish,id,r);
        // For the game's menu from its first moment on: the launcher may be closed before it asks the server again.
        const auto stays=[&]{if(out.take)return;if(r.decision.next==gf::Next::Moved){keepGroupNumber(id,gf::DeclinedField,r.state.save->generation);r.decision.next=gf::Next::Own;}
            groupStory.first=gf::turn(r,id,rules.value("cargo")=="on"?groupChoices.takeGear:std::string());};
        if(said){groupStory.asked=r.state.save->generation;out.take=*said;diagnostic.Line(std::string("group story at the start: decided in the game, ")+(out.take?"go along":"stay on the own save"));
            stays();return out;}
        if((r.decision.next!=gf::Next::CatchUp&&r.decision.next!=gf::Next::Moved)||!groupChoices.storyCatchUp){stays();return out;}
        groupStory.asked=r.state.save->generation;out.take=askGroup(gf::question(r.decision,r.state,store->progress(id),own::words(ownBefore(id,rules),groupChoices.takeGear)));
        stays();
    }catch(const std::exception& e){diagnostic.Line(std::string("group story at the start: ")+e.what());out.take=false;}
    return out;
}
// The save is in its place, signed for this account: its orders are known, and this story is the group's again.
void groupTaken(const std::string& id,const gf::State& state){
    try{gf::noteTaken(finishMod(),store->setFolder(id)/gameAccount().folder(),id,*state.save);}catch(const std::exception& e){launcher::logSwallow("group story: noting the save taken",e);}
    try{if(const auto p=store->get(id))store->setField(id,gf::TakenByField,p->hostFingerprint+" "+state.save->name);}catch(const std::exception& e){launcher::logSwallow("group story: keeping whose save it was",e);}
    keepGroupNumber(id,gf::BeforeField,groupNumber(id,gf::EpochField));keepGroupNumber(id,gf::EpochField,state.epoch);diagnostic.Line("group story: taken, "+std::to_string(state.save->done.size())+" main orders finished");
}
// The host's own start: his server just answered. A friend may have finished orders on it while the host was away.
void catchUpHost(Session& s,const strand::Policy& rules){
    if(hostSet.story!=pf::Story::Shared||s.gameService||!store||!store->ok()||!store->error().empty()||store->busy()||rules.server.empty())return;
    const auto id=store->active();const auto t=targetOf(s);if(owner::available(s,keys))settleAtStart(t,rules);auto pick=groupAtStart(t,rules,id);
    if(pick.undone){styleNote+=BackOnOwn;s.lookFromOther=loadsHostSave(gameAccount());s.hostGeneration=hostGenerationOf(gameAccount());}
    if(!pick.take)return;
    std::string bytes,why;const auto& save=*pick.state.save;
    try{
        if(!downloadStory(t,gf::plain(save),bytes,why,&save)){styleNote+=" The group's save was not taken: "+why+" You go on from your own save.";return;}
        const auto had=ownBefore(id,rules);store->takeHostSave(id,gameAccount(),bytes);store->refresh(id);groupTaken(id,pick.state);ownTaken(id,rules,had);refreshPlayLine();
        styleNote+=" You go on from the save of "+(save.name.empty()?std::string("another player"):save.name)+". Your earlier save is kept in its history.";
    }catch(const std::exception& e){styleNote+=std::string(" The group's save was not taken: ")+e.what()+" You go on from your own save.";diagnostic.Line(std::string("group story: not taken: ")+e.what());}
    s.lookFromOther=loadsHostSave(gameAccount());s.hostGeneration=hostGenerationOf(gameAccount());   // read before the server answered
}
bool joinStory(const Session& s,const strand::Policy& rules,std::string& said){
    requireStart();
    if(s.mainServer)return settleSave(false,said)&&settleOnline(said);   // it keeps nobody's story: everyone brings the save he chose
    ownStoryForStart();
    if(s.gameService&&!s.mainServer&&!s.noSteam&&rules.value("open_play")!="on"){   // on the game's own online service everyone plays their own save: the host's is not taken
        return settleSave(true,said);}
    if(!settleSave(false,said))return false;
    auto rule=pf::rulesOf(rules);
    if(rule.storySave!="on")return settleFirst(said);         // the server keeps no story save: the active playthrough carries on
    auto t=targetOf(s);{std::string why;if(!strand::identify(t,rules,int64_t(std::time(nullptr)),why)){said="The host's save was not looked at ("+why+"). You start from your own save.";return true;}}
    auto send=strand::transport(t);pf::Looked look;std::optional<storysave::Meta> finished;
    {storysave::Description d;look.ok=storysave::describe(t,send,d,look.why);if(look.ok){look.meta=d.save;look.next=d.nextGeneration;look.hostShared=d.hostShared;finished=d.finished;}}
    auto hash=pf::groupHash(s.secret,s.listed.on?s.listed.prefix:std::string());
    bool mismatch=false,adopt=false;auto mine=pf::findShared(*store,rules.server,hash,mismatch,adopt);
    auto spoof=pf::Spoof::None;
    if(mismatch&&pf::offerOf(look).present&&pf::effectiveStart(rule,mine->start)!=pt::Start::Mine){   // the server's id belongs to another invite: ask, never reuse silently
        spoof=askSpoof(rules.name.empty()?pf::serverStoryName("",rules.server,{}):pf::serverStoryName(rules.name,rules.server,{}),mine->name);
        if(spoof==pf::Spoof::None){said="Not joined: you cancelled before the game started.";return false;}
        if(spoof==pf::Spoof::StartNew)mine.reset();
    }
    bool hasOwn=mine&&store->hasProgress(mine->id);
    GroupPick group;
    if(const auto way=pf::effectiveStart(rule,mine?mine->start:pt::Start::HostFirst);keepsGroupStory(rules)&&(way==pt::Start::HostFirst||way==pt::Start::Ask)){
        if(hasOwn){group=groupAtStart(t,rules,mine->id);if(group.undone){mine=store->get(mine->id);said+=BackOnOwn+1;}}
        else{std::string why;group.take=gf::describe(t,send,group.state,why)==gf::Look::Ok&&gf::firstFrom(group.state);}   // a first start: from whoever is further on, the host or a friend
    }
    auto offer=ff::Offer::None;
    if(!group.take&&mine&&finished&&rules.hostFinish&&finishMode(rules,s)){
        auto taken=ff::readTaken([&](const std::string& key){return store->field(mine->id,key);});
        offer=ff::offerAtStart(mine->kind,pf::effectiveStart(rule,mine->start),*finished,taken,rules.server,store->field(mine->id,"finish_host_playthrough"),look.next);
    }
    auto plan=pf::planJoin(rule,mine?mine->start:pt::Start::HostFirst,hasOwn,hasOwn?store->progress(mine->id):pt::Summary{},mine?pf::lastTakenOf(*store,*mine):std::string(),look);
    // The finished save stands in only where the plan would keep the player's own save under host_first; every plan that takes or
    // asks about the host's save keeps the server's newest one (it is never older than what the player took).
    bool finishedOffer=ff::offerInstead(plan,offer);
    if(finishedOffer)look.meta=*finished;
    if(group.take){look.meta=gf::plain(*group.state.save);plan.act=pf::Plan::Take;plan.serverStory=true;plan.newTogether=false;plan.note.clear();}
    else if(group.compared&&plan.act==pf::Plan::Mine&&!plan.newTogether)plan.note.clear();   // the group's story was compared, and he was asked: no advice about the host's save beside it
    std::string mineName=hasOwn?mine->name:std::string();
    if(!hasOwn&&(plan.act==pf::Plan::Ask||plan.act==pf::Plan::Warn)){   // nothing of the server's own yet: show the save the player would play now
        plan.decision.mine=store->progress(store->active());if(auto a=store->get(store->active()))mineName=a->name;}
    auto answer=pf::Answer::Take;
    if(plan.act==pf::Plan::Ask||plan.act==pf::Plan::Warn){answer=askJoin(plan,mineName);}
    const auto had=hasOwn?ownBefore(mine->id,rules):own::Before{};
    auto joined=pf::enactJoin(*store,plan,answer,pf::JoinTarget{rules.server,rules.name,hash,gameAccount(),!group.take?std::string():group.state.save->name.empty()?std::string("another player"):group.state.save->name},spoof,
        [&](std::string& bytes,std::string& why){return downloadStory(t,look.meta,bytes,why,group.take?&*group.state.save:nullptr);});
    if(joined.start&&group.take)groupTaken(joined.playthrough,group.state);
    if(joined.start&&mine&&joined.playthrough==mine->id)ownTaken(mine->id,rules,had);
    if(joined.start&&!group.take&&look.meta.generation>0){
        // Every take is remembered (covered or not), and so is "use my own" to the offered finished save: it is not offered again.
        for(auto& field:ff::recordFields(ff::recordAfter(plan,answer,finishedOffer),look.meta))try{store->setField(joined.playthrough,field.first,field.second);}catch(const std::exception& e){launcher::logSwallow("finished story: recording a field on the playthrough",e);}
    }
    refreshPlayLine();
    said=(said.empty()?std::string():said+" ")+(plan.note.empty()?std::string():plan.note+" ")+joined.status;
    return joined.start;
}
// ---- What the host shares: his newest save, kept on his server for the group (storysave.h Publisher, playflow.h publishRound) ----
update::Job shareJob;storysave::Publisher sharePublisher;pf::PublishResult shareGot;
update::Job finishGuestJob,finishHostJob;int64_t finishStaged=0,finishGuestGot=0;int finishGuestEpoch=0;DWORD finishNext=0,finishHostNext=0;int finishHostTries=0;bool finishHostPending=false,gameWasUp=false;std::string finishResetSeen;
struct FinishHostResult {int epoch=0;bool authorised=false,done=false,ready=false;ff::Start plan;std::string why;} finishHostGot;
// The mode this launcher acts on: the server's rule, or the player's own choice where the server leaves it to the players.
bool finishMode(const strand::Policy& rules,const Session& s){auto mode=rules.value("story_finish");return mode=="host"||(mode=="players"&&s.choices.storyFinish=="host");}
// One launcher line for a reason the feature stays idle; the Play page shows it with the status.
void finishSay(const std::string& text){finishNote=text;lastState.clear();if(!text.empty()&&playStatus.find(text)==std::string::npos)playStatus+=(playStatus.empty()?"":" ")+text;}
fs::path finishMod(){return options.data/"redirect-data"/"mod";}
void writeFinishSession(){if(finishContext.instance.empty())return;try{atomicWrite(finishMod()/"story-finish-session.json",world::storyfinish::document(finishContext).dump());}catch(const std::exception& e){launcher::logSwallow("finished story: writing story-finish-session.json",e);}}
// Whether this group plays ONE shared story (the host's story for everyone): the mod's story_shared. Not "Each our own story" and not the
// Own pace play style, where every player keeps their own story and their own order list (mod/storymode.h).
bool oneSharedStory(bool contextShared){return contextShared&&ad::styleOf(adviceSet())!=ad::Style::Own;}
void prepareFinishContext(Session& s,const strand::Policy& rules,bool publisher){
    menuRule=publisher?std::string():rules.value("play_style");
    s.sharedStory=false;
    s.ownStory=publisher?hostSet.story==pf::Story::Own:false;   // the host's choice; a joiner's below, once the save set is known
    // No waiting on the window's thread: a job of the earlier context that is still running drops its result (the epoch).
    ++finishEpoch;
    auto p=store?store->get(store->active()):std::nullopt;
    finishContext={};finishHostPlaythrough.clear();finishTaken={};finishStaged=0;finishNext=0;finishResetSeen.clear();finishNote.clear();finishHostPending=false;finishHostTries=0;finishHostNext=0;
    const auto mod=finishMod();std::error_code ec;
    // The capture the mod made and the launcher did not send yet, and what the mod already told the player, stay across launches.
    for(auto name:{"story-finish-offer.json","story-finish-reset.json"})fs::remove(mod/name,ec);
    {const auto asked=groupStory.asked;auto first=std::move(groupStory.first);groupStory=GroupStory{};groupStory.asked=asked;groupStory.first=std::move(first);for(auto name:{gf::SessionFile,gf::NewsFile,world::groupstory::TurnFile})fs::remove(mod/name,ec);}
    if(!p||rules.server.empty()){fs::remove(mod/"story-finish-session.json",ec);return;}
    finishContext={world::identity::newNonce(),p->id,rules.server,false,false};finishContext.name=world::storysave::title(s.name);
    if(publisher){
        // Whether this launcher may publish is decided by a background job (finishHostTick), with retries.
        finishContext.shared=hostSet.story==pf::Story::Shared;finishHostPending=true;
        s.sharedStory=oneSharedStory(finishContext.shared);
        if(!finishContext.shared)finishContext.why="This group is set to each player's own story, so no finished save is shared.";
        else finishContext.why="Waiting to learn whether this launcher may publish for the group.";
    }else{
        auto start=pf::effectiveStart(pf::rulesOf(rules),p->start);
        const auto story=pf::joinerStory(pf::rulesOf(rules),p,rules.server);const bool group=story.group;
        s.ownStory=!group;   // not the group's story: a friend's cutscene (cutscene_watch auto) is not this game's business
        finishContext.shared=story.shared;
        s.sharedStory=oneSharedStory(finishContext.shared);
        if(!group)finishContext.why="This save set is not the group's story, so the host's finished saves are not offered.";
        else if(start==pt::Start::Mine)finishContext.why="Your start rule keeps your own save at every start, so the host's finished saves are not offered to you.";
        if(!finishContext.shared&&rules.hostFinish&&finishMode(rules,s))finishSay(finishContext.why);
        finishHostPlaythrough=store->field(p->id,"finish_host_playthrough");
        finishTaken=ff::readTaken([&](const std::string& key){return store->field(p->id,key);});
        // An offer staged by an earlier run is kept, neither fetched nor announced again.
        if(finishContext.shared)if(auto staged=ff::loadStaged(options.data/"playthroughs"/p->id/"finish-staging",gameAccount())){
            finishStaged=staged->generation;try{atomicWrite(mod/"story-finish-offer.json",ff::document(*staged,finishContext).dump());}catch(const std::exception& e){launcher::logSwallow("finished story: writing story-finish-offer.json",e);}}
    }
    writeFinishSession();
    if(s.sharedStory&&!s.gameService&&keepsGroupStory(rules)){   // the mod asks for a save after an order when this story is offered; the rounds send it (groupTick)
        groupStory.on=true;groupStory.session=groupSession(p->id);groupStory.own=undoable(p->id);groupStory.gear=rules.value("cargo")=="on"?groupChoices.takeGear:std::string();
        try{fs::create_directories(mod);atomicWrite(mod/gf::SessionFile,gf::sessionDocument(groupStory.session.offer).dump());}catch(const std::exception& e){launcher::logSwallow("group story: telling the game",e);}
        gf::Turn t;t.of=p->id;tellTurn(groupStory.first.of==p->id?groupStory.first:std::move(t));
    }
}
// While the game runs and after it: this player's story goes to the group when it is further on, and the game says when a friend's is.
void groupTick(){
    if(groupJob.finished()){
        groupJob.collect();auto r=std::move(groupGot);groupStory.refused=groupGotRefused;const auto& id=groupStory.session.playthrough;
        groupStory.next=GetTickCount()+(r.look==gf::Look::None?600000:r.look==gf::Look::Failed||r.sent==gf::Sent::Failed?30000:groupStory.exiting?3000:15000);
        keepPublish(id,r);const bool away=groupStory.away.has_value();if(away&&r.look==gf::Look::Failed){groupStory.next=GetTickCount()+60000;groupStory.back=false;}
        if(r.look==gf::Look::Ok){
            if(r.adopt&&groupStory.session.epoch!=r.state.epoch){groupStory.session.epoch=r.state.epoch;keepGroupNumber(id,gf::EpochField,r.state.epoch);}
            if(r.sent)diagnostic.Line("group story: "+gf::line(r));
            if(!away)tellTurn(gf::turn(r,id,groupStory.gear));   // (playing alone, the next start is about the server first)
            // What the player was asked at this start is not said again.
            const bool back=away&&!groupStory.back;const auto told=gf::news(r,id,back);
            if(back){groupStory.back=true;if(const auto at=playStatus.find(AwayLater);at!=std::string::npos)playStatus.erase(at,std::strlen(AwayLater));}
            if(!told.get("kind").string().empty()&&told.dump()!=groupStory.news&&!(r.state.save&&r.state.save->generation==groupStory.asked&&!r.sent)){
                try{atomicWrite(finishMod()/gf::NewsFile,told.dump());groupStory.news=told.dump();}catch(const std::exception& e){launcher::logSwallow("group story: telling the game",e);}
                if(const auto now=gf::playLine(r,back,haveStrand&&owner::available(strandSession,keys));now!=groupStory.line){   // one line with the status, the newest only
                    if(auto at=groupStory.line.empty()?std::string::npos:playStatus.find(groupStory.line);at!=std::string::npos)playStatus.replace(at,groupStory.line.size(),now);else playStatus+=(playStatus.empty()?"":" ")+now;
                    groupStory.line=now;lastState.clear();}}
        }
        if(groupStory.exiting&&(!away||r.look!=gf::Look::Failed)&&(++groupStory.rounds>=8||(r.look==gf::Look::Ok&&groupStory.rounds>=2&&r.sent!=gf::Sent::Failed)||r.look==gf::Look::None))groupStory.on=false;   // after the game: until it is sent, a few tries; the rest at the next start. A server that is not there is asked for as long as the launcher is open.
    }
    if(!groupStory.on||(!haveStrand&&!groupStory.away)||groupJob.busy()||GetTickCount()<groupStory.next||(!gameWasUp&&!groupStory.exiting))return;
    auto session=groupStory.away?chosenSession():strandSession;const auto invite=groupStory.away;auto c=groupStory.session;groupGotRefused=groupStory.refused;fs::path account;try{account=coopAccount();}catch(const std::exception&){return;}
    groupJob.start([session,invite,c,account]() mutable {
        gf::Round r;try{
            if(invite){std::string no;if(Session there;reachGroup(*invite,session,there,no))session=there;else{r.message="the server does not answer";groupGot=std::move(r);return;}}
            auto t=targetOf(session);auto fetch=strand::transport(t);strand::Policy rules;std::string why;
            if(strand::fetchPolicy(t,fetch,rules)==strand::Fetch::Ok&&gf::introduce(t,rules,int64_t(std::time(nullptr)),why))r=gf::round(t,fetch,c,finishMod(),account,groupGotRefused);
        }catch(const std::exception& e){launcher::logSwallow("group story: a round",e);}
        groupGot=std::move(r);});
}
// The host launch's second half, on a worker: is this player the server's publisher (retried with a growing pause, never given up),
// and what the launch does with the coverage already there (ff::planStart). The window thread applies the result.
void finishHostTick(){
    if(finishHostJob.finished()){
        finishHostJob.collect();auto r=finishHostGot;
        if(r.epoch==finishEpoch&&finishHostPending){
            if(!r.done){
                ++finishHostTries;finishHostNext=GetTickCount()+std::min<DWORD>(300000,15000u<<std::min(finishHostTries,4));
                if(!r.authorised&&finishHostTries==1){finishContext.why="This launcher could not confirm it is the server's owner (it tries again).";writeFinishSession();finishSay("Finished-save sharing waits: this launcher could not confirm it is the server's owner. It tries again.");}
            }else{
                finishHostPending=false;std::error_code ec;
                if(r.plan.dropReady)fs::remove(finishMod()/"story-finish-ready.json",ec);
                finishContext.publisher=finishContext.shared&&r.authorised;
                finishContext.covered=r.plan.covered?*r.plan.covered:world::storyfinish::Coverage{};
                finishContext.why=finishContext.shared?std::string():finishContext.why;
                writeFinishSession();
                if(!finishContext.why.empty())finishSay(finishContext.why);
                else if(r.plan.forget)lastState.clear();
            }
        }
    }
    if(!finishHostPending||finishHostJob.busy()||GetTickCount()<finishHostNext||!haveStrand||strandSession.group!=Group::Host)return;
    auto c=finishContext;c.publisher=true;auto session=strandSession;const auto epoch=finishEpoch;const auto mod=finishMod();fs::path account;try{account=coopAccount();}catch(const std::exception& e){launcher::logSwallow("finished story: finding the co-op account",e);}
    finishHostJob.start([c,session,epoch,mod,account]{
        FinishHostResult r;r.epoch=epoch;
        try{
            auto t=targetOf(session);auto fetch=strand::transport(t);
            r.authorised=ff::authorisedPublisher(t,fetch);
            if(r.authorised){
                std::string why;storysave::Description d;std::optional<world::storyfinish::Coverage> server,ready;
                bool looked=storysave::describe(t,fetch,d,why);
                if(looked&&d.finished)try{server=world::storyfinish::coverage(d.finished->coverage);}catch(const std::exception& e){launcher::logSwallow("finished story: reading the server coverage",e);}
                json::Value covered;if(!account.empty()&&ff::exact(mod,account,c,covered))try{ready=world::storyfinish::coverage(covered);}catch(const std::exception& e){launcher::logSwallow("finished story: reading the ready coverage",e);}
                r.plan=ff::planStart(c,server,ready);
                r.done=looked&&(!r.plan.forget||storysave::forgetFinished(t,fetch,why));
            }
        }catch(const std::exception& e){launcher::logSwallow("finished story: host check",e);}
        finishHostGot=r;});
}
void finishGuestTick(){
    if(finishGuestJob.finished()){finishGuestJob.collect();if(finishGuestEpoch==finishEpoch&&finishGuestGot>finishStaged)finishStaged=finishGuestGot;finishNext=GetTickCount()+15000;}
    if(finishGuestJob.busy()||GetTickCount()<finishNext||!gameWasUp||!haveStrand||!finishContext.shared||finishContext.publisher)return;
    auto c=finishContext;auto s=strandSession;auto hostPlaythrough=finishHostPlaythrough;auto taken=finishTaken;if(finishStaged>taken.generation){taken.generation=finishStaged;taken.hash.clear();}
    auto account=gameAccount();auto data=options.data;const auto epoch=finishEpoch;
    finishGuestJob.start([c,s,hostPlaythrough,taken,account,data,epoch]{
        finishGuestGot=0;finishGuestEpoch=epoch;try{
            auto t=targetOf(s);auto fetch=strand::transport(t);strand::Policy rules;
            if(strand::fetchPolicy(t,fetch,rules)!=strand::Fetch::Ok||!rules.hostFinish||rules.value("story_save")!="on"||rules.server!=c.server||!finishMode(rules,s))return;
            std::string why;if(!strand::identify(t,rules,int64_t(std::time(nullptr)),why))return;
            storysave::Description d;if(!storysave::describe(t,fetch,d,why)||!d.finished)return;
            auto offer=ff::eligible(c,*d.finished,taken,hostPlaythrough,d.nextGeneration);if(offer==ff::Offer::None)return;
            const auto m=*d.finished;auto folder=data/"playthroughs"/c.playthrough/"finish-staging";
            auto part=ff::partFile(folder);
            auto got=storysave::download(t,fetch,m,part,taken.generation);if(!got.ok)return;
            auto name=world::storysave::title(m.coverage.get("host").string());
            auto staged=ff::stage(c,m,got.bytes,account,folder/"checkpoint.dat",name.empty()?"The host":name);staged.otherStory=offer==ff::Offer::OtherStory;
            atomicWrite(folder/"offer.json",ff::document(staged,c).dump());
            atomicWrite(data/"redirect-data"/"mod"/"story-finish-offer.json",ff::document(staged,c).dump());finishGuestGot=m.generation;
            std::error_code ec;fs::remove(part,ec);
        }catch(const std::exception& e){launcher::logSwallow("finished story: guest download",e);} });
}
struct Share {bool active=false,seenGame=false,exitDone=false,startDone=false;DWORD next=0,since=0;std::string line;bool exiting=false;int rounds=0;pf::Shared last=pf::Shared::Waiting;} share;
void beginSharing(){
    if(shareJob.busy()){while(shareJob.busy()&&!shareJob.finished())Sleep(30);}
    if(shareJob.finished())shareJob.collect();
    share=Share{};sharePublisher=storysave::Publisher{};share.since=GetTickCount();
    if(hostSet.story!=pf::Story::Shared){share.line.clear();return;}
    share.active=true;share.line="Shared story: your newest save goes to the server once it is ready.";
}
void shareTick(){
    finishGuestTick();finishHostTick();groupTick();
    if(!share.active||!haveStrand||strandSession.group!=Group::Host)return;
    if(shareJob.finished()){
        shareJob.collect();auto r=std::move(shareGot);share.last=r.what;
        if(r.what!=pf::Shared::Waiting&&!r.message.empty()&&r.message!=share.line){share.line=r.message;lastState.clear();}
        if(pf::settled(r.what)){if(share.exiting)share.exitDone=true;else share.startDone=true;}
        if(share.exiting&&++share.rounds>=8)share.exitDone=true;      // after the game: a few tries, then it is left for the next time
        share.next=GetTickCount()+(r.what==pf::Shared::Failed?120000:r.what==pf::Shared::RuleOff?60000:share.exiting||!share.startDone?2000:15000);
    }
    if(shareJob.busy()||GetTickCount()<share.next)return;
    if(share.exiting&&share.exitDone)return;                           // after the game: once
    if(!share.exiting&&!share.startDone&&GetTickCount()-share.since>180000)share.startDone=true;   // the start phase gives up after three minutes
    auto session=strandSession;auto context=finishContext;bool running=gameWasUp,exit=share.exiting;auto offset=localOffset(int64_t(std::time(nullptr)));
    shareJob.start([session,context,running,exit,offset]{
        pf::PublishResult r;
        try{
            auto mine=ownSave();std::filesystem::path file;
            if(mine)file=coopAccount()/mine->folder/"checkpoint.dat";
            auto t=targetOf(session);auto fetch=strand::transport(t);std::string coveredNote;
            r=ff::sharingRound(sharePublisher,t,fetch,context,finishMod(),coopAccount(),mine,file,int64_t(std::time(nullptr)),running,exit,offset,finishResetSeen,coveredNote);
            if(!coveredNote.empty()&&r.what!=pf::Shared::Failed&&r.message.empty())r.message=coveredNote;
        }catch(const std::exception& e){r.what=pf::Shared::Failed;r.message=std::string("Shared story: your save could not be sent (")+e.what()+"). The launcher tries again.";}
        shareGot=std::move(r);});
}
// A crash of the game the player has not been told about (crashcard.h): looked for when the launcher starts, when Play is shown
// and when the game starts or ends. The card has Send diagnostics and Dismiss; either one acknowledges that crash.
void crashCheck(){
    bool up=false;try{up=gameRunning(gameFolder,!options.direct);}catch(const std::exception& e){launcher::logSwallow("looking for the game (crash card)",e);return;}
    auto now=int64_t(std::time(nullptr))*1000;
    cc::Card card;
    try{
        auto ev=cc::newest(cc::scan(options.data,fs::path(gameFolder)));
        card=cc::decide(ev,crashSeenMs,now,up,localOffset(now/1000));
        // the modules that game's proxy refused, if any: a third-party file that took the refusal badly is named
        if(auto pid=cc::pidOf(ev.file);card.show&&!pid.empty()) {
            std::error_code ec;const std::string tail="_proxy_p"+pid+".log";
            for(fs::directory_iterator it(options.data/"logs",ec),end;!ec&&it!=end;it.increment(ec)) {
                auto name=it->path().filename().u8string();
                if(name.size()<=tail.size()||name.compare(name.size()-tail.size(),tail.size(),tail)||!it->is_regular_file(ec))continue;
                std::ifstream in(it->path(),std::ios::binary);std::string log;const std::streamoff cap=8<<20;
                in.seekg(0,std::ios::end);auto size=std::streamoff(in.tellg());in.seekg(size>cap?size-cap:0);
                log.assign(std::istreambuf_iterator<char>(in),{});
                card.text+=cc::refusedNote(cc::refusedModules(log));
                break;
            }
        }
    }
    catch(const std::exception& e){launcher::logSwallow("crash card: looking for crash files",e);return;}
    if(card.show==crashCard.show&&card.newestMs==crashCard.newestMs)return;
    crashCard=card;
    if(card.show)diagnostic.Line("crash_notice=shown newest="+std::to_string(card.newestMs));
    render();
}
void acknowledgeCrash(){
    if(!crashCard.show)return;
    crashSeenMs=std::max(crashSeenMs,crashCard.newestMs);crashCard=cc::Card{};
    diagnostic.Line("crash_notice=acknowledged seen="+std::to_string(crashSeenMs));
    saveSettings();render();
}
// The language of the launcher and of the game's overlay: 0 the one of Windows and of the game, else one of the tables.
void speakIn(size_t i){
    const auto& l=common::tongue::languages();if(i>l.size())return;
    saved.language=i?l[i-1].code:std::string();useLanguage();SendMessageW(child(LanguageBox),CB_SETCURSEL,WPARAM(i),0);saveSettings();render();}
void chooseLanguage(){
    const auto& l=common::tongue::languages();Popup pop;constexpr int First=401;size_t now=0;for(size_t i=0;i<l.size();++i)if(l[i].code==saved.language)now=i+1;
    std::optional<size_t> chosen;pop.command=[&](int id){if(id>=First&&size_t(id-First)<=l.size()){chosen=size_t(id-First);pop.done=true;}};
    runPopup(pop,L"Language",380,int(l.size()+1)*34+70,[&](HWND h){for(size_t i=0;i<=l.size();++i)popupControl(h,First+int(i),L"BUTTON",i?wtext(l[i-1].own).c_str():L"Automatic",BS_AUTORADIOBUTTON|(i?0:WS_GROUP),20,16+int(i)*34,320,26);
        SendMessageW(GetDlgItem(h,First+int(now)),BM_SETCHECK,BST_CHECKED,0);});
    if(chosen&&*chosen!=now)speakIn(*chosen);}
// What this version brought (whatsnew.h): offered on the first screen once after an update, and under More.
bool newsDue=false;
void newsRead(){if(newsDue||saved.newsSeen!=COOP_VERSION){newsDue=false;saved.newsSeen=COOP_VERSION;saveSettings();}}
void whatIsNew(){
    newsRead();enum {Done=401};Popup pop;pop.command=[&](int id){if(id==Done)pop.done=true;};
    const int W=700,words=W-58;int height=20;std::vector<int> each;
    for(auto& p:launcher::whatsnew::points()){const int h=std::max(42,28+ui::lg(ui::textHeight(said(wtext(p.text)),ui::px(words),ui::state().body)));each.push_back(h);height+=h+18;}
    runPopup(pop,(L"What is new in OpenStrand "+wtext(launcher::whatsnew::of())).c_str(),W+40,height+100,[&](HWND h){
        int y=16;for(size_t i=0;i<each.size();++i){const auto& p=launcher::whatsnew::points()[i];ui::card(popupControl(h,0,L"STATIC",wtext(p.title).c_str(),SS_LEFT,20,y,W,each[i]),wchar_t(p.icon),wtext(p.text));y+=each[i]+18;}
        popupControl(h,Done,L"BUTTON",L"Close",BS_DEFPUSHBUTTON,W+20-160,y+4,160,36);});}
bool normalRuns=false;std::string normalSaid,normalSeen;   // a start of the normal game from here, and what came of its switches
// Has OpenStrand written a log in the game since that moment? (seconds since 1970)
bool loadedSince(int64_t at){
    std::error_code ec;const auto from=fs::file_time_type::clock::now()-std::chrono::seconds(int64_t(std::time(nullptr))-at);
    for(fs::directory_iterator it(options.data/"redirect-data"/"mod",ec),end;!ec&&it!=end;it.increment(ec)){
        const auto name=it->path().filename().wstring();if(name.rfind(L"mod-",0)!=0||it->path().extension()!=L".log")continue;
        std::error_code no;if(const auto t=it->last_write_time(no);!no&&t>=from)return true;}
    return false;}
// The game starts and stops: sharing follows it, and the Play line and the index follow the saves.
void watchGame(){
    static DWORD last=0;auto now=GetTickCount();if(now-last<2000||gameFolder.empty()||uiPreview=="playing")return;last=now;
    bool up=false;try{up=gameRunning(gameFolder,!options.direct);}catch(const std::exception& e){launcher::logSwallow("looking for the game (finished story)",e);return;}
    if(startWatch.looks()&&startWatch.step({int64_t(std::time(nullptr)),up,loadedSince(startedAt)}))diagnostic.Line(std::string("start: ")+startWatch.word());
    if(up&&!gameWasUp){gameWasUp=true;share.seenGame=true;share.exiting=false;share.exitDone=false;share.next=0;crashCheck();}
    if(normalRuns)if(const auto said=launcher::comfortStatus(options.data);!said.empty()&&said!=normalSeen){   // what the game said about the switches
        normalSeen=said;diagnostic.Line("normal game: "+said);
        normalSaid=said.rfind("on: ",0)==0?"The normal game, with your own saves. On: "+said.substr(4)+".":"The normal game runs, but without the switches: "+(said.rfind("off: ",0)==0?said.substr(5):said)+".";playStatus=normalSaid;render();}
    if(!up&&gameWasUp){
        normalRuns=false;gameWasUp=false;afterSavesChanged();ownStoryAgain();crashCheck();
        if(share.active){share.exiting=true;share.exitDone=false;share.rounds=0;share.next=0;}
        if(groupStory.on){groupStory.exiting=true;groupStory.rounds=0;groupStory.next=0;}
        lastState.clear();
    }
}
// ---- The Playthroughs window: which story the saves belong to, and a smooth way to change it ----------------------------------
// Everything it does goes through the store (playthroughs.h): nothing is deleted, nothing changes while the game runs, and an error
// the store reports is shown as it is, with nothing changed.
void playthroughsView(){
    if(!store)throw std::runtime_error("Your playthroughs are not loaded yet.");
    enum {PtWarn=851,PtList,PtDetail,PtStartLabel,PtStart,PtNameLabel,PtName,PtNew,PtRename,PtUse,PtUndo,PtRemove,PtNote,PtClose};
    Popup pop;std::vector<std::string> ids;bool lastBusy=false,canUndo=false;int ticks=0;
    auto stamp=[&]{std::error_code ec;auto f=options.data/"playthroughs"/"index.json";auto t=fs::last_write_time(f,ec);auto n=fs::file_size(f,ec);return std::to_string(ec?0:t.time_since_epoch().count())+"/"+std::to_string(ec?0:n);};
    std::string seen=stamp();bool stale=false;
    auto item=[&](int id){return GetDlgItem(pop.h,id);};
    auto offset=[]{return localOffset(int64_t(std::time(nullptr)));};
    auto selected=[&]()->std::optional<pt::Playthrough>{int i=int(SendMessageW(item(PtList),LB_GETCURSEL,0,0));if(i<0||size_t(i)>=ids.size())return std::nullopt;return store->get(ids[size_t(i)]);};
    auto note=[&](const std::string& t){SetWindowTextW(item(PtNote),wtext(t).c_str());};
    auto state=[&]{   // what may be done now: not while the game runs, and not when the store says it cannot
        std::string warn;bool allowed=true;lastBusy=false;
        if(stale){warn="The list of playthroughs was changed by another program or launcher. Close this window and open it again. Nothing is changed.";allowed=false;}
        else if(!store->error().empty()){warn="Your saves cannot be used right now: "+store->error()+" Nothing is changed.";allowed=false;}
        else if(!store->ok()){warn="Your playthroughs could not be read. Close the launcher and start it again. Nothing is changed.";allowed=false;}
        else if(store->busy()){warn="The game is running. Close it to change playthroughs: they cannot be switched while it runs.";allowed=false;lastBusy=true;}
        SetWindowTextW(item(PtWarn),wtext(warn).c_str());ui::tone(item(PtWarn),warn.empty()?th::Tone::Normal:th::toneOfStatus(warn));
        auto p=selected();bool other=p&&p->id!=store->active();
        EnableWindow(item(PtUse),allowed&&other);EnableWindow(item(PtRemove),allowed&&other);EnableWindow(item(PtUndo),allowed&&canUndo);
        EnableWindow(item(PtNew),allowed);EnableWindow(item(PtRename),allowed&&p);EnableWindow(item(PtName),allowed);
        bool shared=p&&p->kind==pt::Kind::Shared;ShowWindow(item(PtStart),shared?SW_SHOW:SW_HIDE);ShowWindow(item(PtStartLabel),shared?SW_SHOW:SW_HIDE);
        EnableWindow(item(PtStart),allowed&&shared);};
    auto show=[&]{
        auto p=selected();
        if(!p){SetWindowTextW(item(PtDetail),L"");canUndo=false;state();return;}
        size_t history=0;try{history=store->history(p->id).size();}catch(const std::exception& e){launcher::logSwallow("playthroughs: reading the history",e);}
        canUndo=history>0;
        SetWindowTextW(item(PtDetail),wtext(crlf(pf::detailText(*p,store->progress(p->id),p->id==store->active(),history,offset()))).c_str());
        SetWindowTextW(item(PtName),wtext(p->name).c_str());
        const auto& choices=pf::startChoices();for(size_t i=0;i<choices.size();++i)if(choices[i]==p->start)SendMessageW(item(PtStart),CB_SETCURSEL,WPARAM(i),0);
        state();};
    auto refresh=[&](const std::string& keep){
        auto items=store->list();auto active=store->active();
        std::sort(items.begin(),items.end(),[&](const pt::Playthrough& a,const pt::Playthrough& b){if((a.id==active)!=(b.id==active))return a.id==active;if(a.lastPlayed!=b.lastPlayed)return a.lastPlayed>b.lastPlayed;return a.name<b.name;});
        SendMessageW(item(PtList),LB_RESETCONTENT,0,0);ids.clear();int at=0;
        for(auto& p:items){ids.push_back(p.id);auto w=wtext(pf::listRow(p,store->progress(p.id),p.id==active,offset()));SendMessageW(item(PtList),LB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str()));
            if(p.id==(keep.empty()?active:keep))at=int(ids.size())-1;}
        if(!ids.empty())SendMessageW(item(PtList),LB_SETCURSEL,WPARAM(at),0);
        seen=stamp();show();};
    auto name=[&]{auto n=pt::Store::cleanName(utf8(text_(item(PtName))));if(n.empty())throw std::runtime_error("Type a name first.");return n;};
    pop.command=[&](int id){
        if(id==PtClose){pop.done=true;return;}
        // The game may have started or the index changed since the buttons were set: look again before every action.
        if(stamp()!=seen){stale=true;state();throw std::runtime_error("The list of playthroughs was changed by another program or launcher while this window was open. Close this window and open it again. Nothing was changed.");}
        if(store->busy()){state();throw std::runtime_error("The game is running. Close it to change playthroughs. Nothing was changed.");}
        if(id==PtNew){auto n=name();auto created=store->create(n,pt::Kind::Own);refresh(created);
            note("Created \""+n+"\". It has no saves yet. Use this playthrough makes it the one you play: the game then starts a new story in it, and your other playthroughs keep their saves.");return;}
        auto p=selected();if(!p)throw std::runtime_error("Select a playthrough in the list first.");
        if(id==PtRename){auto n=name();store->rename(p->id,n);refresh(p->id);note("Renamed to \""+n+"\".");return;}
        if(id==PtUse){auto left=store->get(store->active());store->activate(p->id);afterSavesChanged();refresh(p->id);
            note("Playing \""+p->name+"\" now."+(left?" \""+left->name+"\" keeps its saves: choose it again to go back.":""));return;}
        if(id==PtRemove){
            if(say(pop.h,wtext("Remove \""+p->name+"\"?\n\nIts saves are moved to the trash folder ("+utf8((options.data/"playthroughs"/"trash").wstring())+"). Nothing is deleted.").c_str(),L"Remove this playthrough",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
            store->remove(p->id);refresh("");note("\""+p->name+"\" is in the trash: "+utf8((options.data/"playthroughs"/"trash").wstring())+". Its saves are not deleted.");return;}
        if(id==PtUndo){
            if(say(pop.h,wtext("Put back the save that the host's save replaced in \""+p->name+"\"?\n\nThe save that is there now goes to the history, so you can undo this too.").c_str(),L"Undo last host save",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
            const bool done=undoTake(p->id);afterSavesChanged();refresh(p->id);
            note(done?"Put back the save that the host's save replaced. The save that was there is in the history.":"There is nothing to undo here.");return;}
    };
    pop.notify=[&](int id,int code){
        if(id==PtList&&code==LBN_SELCHANGE)show();
        if(id==PtStart&&code==CBN_SELCHANGE){
            auto p=selected();int i=int(SendMessageW(item(PtStart),CB_GETCURSEL,0,0));const auto& choices=pf::startChoices();
            if(p&&p->kind==pt::Kind::Shared&&i>=0&&size_t(i)<choices.size()&&choices[size_t(i)]!=p->start){
                store->setStart(p->id,choices[size_t(i)]);refresh(p->id);
                note("Saved. When you join its server: "+pf::startText(choices[size_t(i)])+". A server can decide this for all its players: then the host decides.");}}
    };
    pop.tick=[&]{if(++ticks%7)return;if(!stale&&stamp()!=seen){stale=true;state();return;}bool busy=store->busy();if(busy!=lastBusy)state();};
    pop.help=[&](HWND c)->std::string{
        static const std::pair<int,const char*> names[]={{PtList,"PtList"},{PtDetail,"PtDetail"},{PtClose,"PtClose"},{PtStart,"PtStart"},{PtName,"PtName"},{PtNew,"PtNew"},{PtRename,"PtRename"},{PtUse,"PtUse"},{PtUndo,"PtUndo"},{PtRemove,"PtRemove"}};
        for(auto& n:names)if(GetDlgCtrlID(c)==n.first)return launcher::optiontext::helpLine(n.second);
        return {};};
    runPopup(pop,L"Playthroughs",840,770,[&](HWND h){
        popupControl(h,PtWarn,L"STATIC",L"",SS_LEFT,20,14,784,40);ui::kind(GetDlgItem(h,PtWarn),ui::Kind::Status);
        popupControl(h,PtList,L"LISTBOX",L"",LBS_NOTIFY|LBS_NOINTEGRALHEIGHT|WS_VSCROLL,20,60,784,132);
        popupControl(h,PtDetail,L"EDIT",L"",ES_READONLY|ES_MULTILINE|WS_VSCROLL,20,202,784,250);
        popupControl(h,PtStartLabel,L"STATIC",L"When you join its server:",SS_LEFT,20,462,250,24);
        popupControl(h,PtStart,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL,276,456,528,200);
        for(auto st:pf::startChoices())SendMessageW(GetDlgItem(h,PtStart),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wtext(pf::startText(st)).c_str()));
        popupControl(h,PtNameLabel,L"STATIC",L"Name:",SS_LEFT,20,510,70,24);popupControl(h,PtName,L"EDIT",L"",ES_AUTOHSCROLL,96,506,300,32);SendMessageW(GetDlgItem(h,PtName),EM_SETLIMITTEXT,pt::NameMax,0);
        popupControl(h,PtNew,L"BUTTON",L"New playthrough",0,412,504,190,36);popupControl(h,PtRename,L"BUTTON",L"Rename",0,614,504,190,36);
        popupControl(h,PtUse,L"BUTTON",L"Use this playthrough",BS_DEFPUSHBUTTON,20,554,250,42);popupControl(h,PtUndo,L"BUTTON",L"Undo last host save",0,280,554,250,42);popupControl(h,PtRemove,L"BUTTON",L"Remove (to the trash)",0,540,554,264,42);
        ui::role(GetDlgItem(h,PtUse),ui::Role::Primary);
        popupControl(h,PtNote,L"STATIC",L"",SS_LEFT,20,608,784,66);
        popupControl(h,PtClose,L"BUTTON",L"Close",0,614,688,190,38);
        std::string keep;if(uiPreview=="playthroughs-shared")for(auto& p:store->list())if(p.kind==pt::Kind::Shared&&!p.hostFingerprint.empty())keep=p.id;   // a picture of a shared one
        refresh(keep);});
    afterSavesChanged();
}
const char* startedWords(){return xboxCopy()?"Xbox app launch requested":options.direct?"the test copy was started directly":epicCopy()?"Epic Games launch requested":"Steam launch requested";}   // a lab copy (--dev-direct) never goes through Steam
void startGroup(){
    requireStart();ownStoryForStart();
    std::string settled;if(!settleSave(saved.gameService&&saveStore()==saves::Store::Steam,settled)||!settleFirst(settled)){playStatus=settled;return;}
    Session s=chosenSession();s.group=Group::Host;s.secret=groupKey();s.ownerKey=world::identity::hex(keys.pub);options.game=gameFolder;
    launchGame(options,s,[&](Session& prepared){hostIdentity(prepared);if(!options.prepareOnly)shareBeforeStart(prepared);s=prepared;});
    jobLaunched(s);
    strandSession=s;haveStrand=true;startVoiceForGroup(strandSession);startPortMapping(s);openHostLink(s,!options.direct);
    if(!options.prepareOnly)beginSharing();
    playStatus=options.prepareOnly?std::string("Configuration prepared; no game started."):hostSet.story==pf::Story::Shared?"Group server started on this PC; "+std::string(startedWords())+". Friends join with the invite at any time and start from your save the first time.":"Group server started on this PC; "+std::string(startedWords())+" using separate co-op saves. Friends can join with the invite at any time.";
    if(!options.prepareOnly)playStatus+=styleNote;
    if(!settled.empty())playStatus+=" "+settled;
}
void joinSession(Session s,bool mainServer=false){
    saveNote.clear();requireStart();
    strand::Policy rules;if(!agreeToServer(s,&rules,mainServer)){playStatus="Not joined: you cancelled before the game started.";return;}
    if(!rules.server.empty()){std::string said;if(!joinStory(s,rules,said)){playStatus=said.empty()?"Not joined: the game is not started.":said;render();return;}if(!said.empty())saveNote+=(saveNote.empty()?"":" ")+said;}
    requireStart();
    strandSession=s;haveStrand=true;
    options.game=gameFolder;launchGame(options,s,[&](Session& prepared){prepared.lookFromOther=loadsHostSave(gameAccount());prepared.hostGeneration=hostGenerationOf(gameAccount());   // the host's save may have just been taken
        prepareFinishContext(prepared,rules,false);});
    jobLaunched(s);
    startVoiceForGroup(strandSession);
    {auto words=launcher::advice::ruleWords(rules.value("play_style"));if(!words.empty())saveNote+=(saveNote.empty()?"":" ")+std::string("The host's play style applies: ")+words+".";}
    playStatus=(options.prepareOnly?std::string("Configuration prepared; no game started."):s.steam?std::string("Joining the group's server through Steam; "):std::string("Joining the group's server at ")+s.server+"; "+startedWords()+" using separate co-op saves.")+(saveNote.empty()?"":" "+saveNote)+(finishNote.empty()?"":" "+finishNote);
}
// Nobody answers at any address of the invite: why that is.
[[noreturn]] void nobodyThere(const ci_invite& invite,const std::string& steam){
    if(!steam.empty())throw std::runtime_error(steam);
    std::vector<uint32_t> mine;for(auto& a:adapters())if(a.name.rfind("vEthernet",0)!=0)mine.push_back(a.ip);
    throw std::runtime_error(launcher::reach::noAnswer(std::vector<ci_route>(invite.route,invite.route+std::clamp<int>(invite.n,0,CI_MAX_ROUTES)),mine));}
// The group's server does not answer: play on alone in the group's story. What is finished goes there as soon as the server is back (groupTick), or at
// the next join. false: there is no such story here yet, so there is nothing to play on. `said`: what the launcher tells about it.
bool playAway(const ci_invite& invite,std::string& said){
    if(!store||!store->ok()||!store->error().empty()||store->busy()||!gameAccount().known())return false;
    const auto mine=gf::awayStory(*store,pf::groupHash(invite.secret,{}));if(!mine)return false;
    const bool offers=store->field(mine->id,gf::PublishField)=="1"&&groupChoices.storyOffer;
    if(!askGroup(gf::awayQuestion(mine->name,store->progress(mine->id),store->field(mine->id,gf::PublishField)=="1",groupChoices.storyOffer),awayAnswer)){said="Not joined: the group's server did not answer.";return true;}
    requireStart();ownStoryForStart();if(store->active()!=mine->id)store->activate(mine->id);
    store->refresh(mine->id);afterSavesChanged();
    ++finishEpoch;finishContext={};finishNote.clear();groupStory=GroupStory{};const auto mod=finishMod();std::error_code ec;
    for(auto name:{gf::SessionFile,gf::NewsFile,world::groupstory::TurnFile,"story-finish-session.json","story-finish-offer.json"})fs::remove(mod/name,ec);
    Session s=chosenSession();s.secret=random32();options.game=gameFolder;
    launchGame(options,s,[&](Session& prepared){prepared.lookFromOther=loadsHostSave(gameAccount());
        if(offers)try{fs::create_directories(mod);atomicWrite(mod/gf::SessionFile,gf::sessionDocument(true).dump());}catch(const std::exception& e){launcher::logSwallow("group story: telling the game",e);}});
    groupStory.on=offers;groupStory.away=invite;groupStory.session=groupSession(mine->id);diagnostic.Line(std::string("group story: the server is not there, playing on alone")+(offers?", offered later":""));
    said=std::string(options.prepareOnly?"Configuration prepared; no game started.":startedWords())+(options.prepareOnly?"":".")+" You play on alone in "+mine->name+"."+(offers?AwayLater:"");
    return true;}
void joinGroup(const ci_invite& invite){
    Session there;std::string no;const auto before=playStatus;
    const bool found=reachGroup(invite,chosenSession(),there,no,[]{   // the window stays alive; a click made meanwhile waits
        static const std::string looking="Looking for your friend's game through Steam...";if(playStatus!=looking){playStatus=looking;render();}
        for(MSG m;PeekMessageW(&m,nullptr,WM_PAINT,WM_PAINT,PM_REMOVE);)DispatchMessageW(&m);});
    playStatus=before;
    if(!found){std::string said;if(playAway(invite,said)){playStatus=said;render();return;}nobodyThere(invite,no);}
    joinSession(there);}
// ---- Public servers (publiclist.h): the list is read and every server pinged by one background job; the player joins one
// that answered. The same rules screen and choices as any group server come before the game starts (agreeToServer).
void showPublic(){
    if(!window)return;
    int selected=int(SendMessageW(child(PubRows),LB_GETCURSEL,0,0));
    SendMessageW(child(PubRows),LB_RESETCONTENT,0,0);
    for(auto& server:publicServers){auto w=wtext(pl::rowText(server));SendMessageW(child(PubRows),LB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str()));}
    if(!publicServers.empty())SendMessageW(child(PubRows),LB_SETCURSEL,selected>=0&&size_t(selected)<publicServers.size()?selected:0,0);
    bool busy=publicJob.busy();
    EnableWindow(child(PubRefresh),!busy);
    EnableWindow(child(PubRegion),!busy&&!publicRegions.empty());EnableWindow(child(PubQuick),!busy&&!publicRegions.empty());
    set(PubNote,wtext(busy?publicBusy:publicNote));
}
// The drop-down of regions for the quick join: those the last list named, on the player's own choice when it is still there.
void fillRegions(){
    SendMessageW(child(PubRegion),CB_RESETCONTENT,0,0);
    for(auto& r:publicRegions){auto w=wtext(r);SendMessageW(child(PubRegion),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str()));}
    for(size_t i=0;i<publicRegions.size();++i)if(publicRegions[i]==quickRegion)SendMessageW(child(PubRegion),CB_SETCURSEL,i,0);
}
// The directory address in the box, checked and remembered; empty (with the page's note set) when it is not one.
std::string publicDirectory(){
    std::string why;auto directory=pl::directoryAddress(utf8(text(child(PubAddr))),why);
    if(directory.empty()){publicServers.clear();publicRegions.clear();quickRegion.clear();fillRegions();publicLoaded=false;directorySetting.clear();saveSettings();publicNote=why+" Enter the address of a server directory above (https://HOST), then choose Refresh.";showPublic();return {};}
    if(directory!=directorySetting){directorySetting=directory;saveSettings();}
    set(PubAddr,wtext(directory));
    return directory;
}
void startPublicList(){
    if(publicJob.busy())return;
    auto directory=publicDirectory();if(directory.empty())return;
    publicBusy="Reading the list and pinging the servers...";
    publicJob.start([directory,previous=quickRegion]{
        PublicResult r;
        try{
            auto list=pl::fetchList(pl::winhttpGet,directory);
            r.servers=std::move(list.servers);
            r.regions=pl::regions(r.servers);   // of every valid row, not only the ones pinged
            auto dropped=pl::pingParallel(r.servers,pl::policyProbe());
            pl::order(r.servers);
            r.region=pl::defaultRegion(r.servers,r.regions,previous);
            size_t reached=0;for(auto& s:r.servers)reached+=s.reached;
            r.note=std::to_string(r.servers.size())+(r.servers.size()==1?" server":" servers")+", "+std::to_string(reached)+" answered."
                +(dropped?" "+std::to_string(dropped)+" more were not pinged.":"")+(list.refused?" "+std::to_string(list.refused)+" invalid listings were ignored.":"");
            r.ok=true;
        }catch(const std::exception& e){r.note=e.what();}
        publicGot=std::move(r);});
    showPublic();
}
// Quick join: the directory places a new player in a region (publiclist.h quickPlace, its answer as untrusted as the list);
// the server it names is pinged and then joined like a row of the list, with the same rules screen before the game starts.
void startQuickJoin(){
    if(publicJob.busy())return;
    auto directory=publicDirectory();if(directory.empty())return;
    int i=int(SendMessageW(child(PubRegion),CB_GETCURSEL,0,0));
    if(i<0||size_t(i)>=publicRegions.size()){publicNote="Choose a region first. Refresh the list if there is none.";showPublic();return;}
    auto region=publicRegions[size_t(i)];quickRegion=region;
    publicBusy="Asking the directory for the best server in "+region+"...";
    publicJob.start([directory,region]{
        PublicResult r;r.quick=true;r.region=region;
        try{r.placed=pl::quickPlace(pl::winhttpGet,pl::policyProbe(),pl::nowMs,directory,region,COOP_VERSION);r.ok=true;}
        catch(const std::exception& e){r.note=e.what();}
        publicGot=std::move(r);});
    showPublic();
}
void padRestoreFocus();
void publicTick(){
    if(!publicJob.finished())return;
    publicJob.collect();
    auto got=std::move(publicGot);publicGot=PublicResult();
    if(got.quick){
        publicNote=got.ok?"Joining "+got.placed.name+" in "+got.region+".":got.note;
        showPublic();render();padRestoreFocus();
        if(got.ok)joinSession(pl::join(got.placed,chosenSession()));
        return;
    }
    publicLoaded=true;publicServers=std::move(got.servers);publicNote=got.note;
    if(got.ok){publicRegions=std::move(got.regions);quickRegion=got.region;}else{publicServers.clear();publicRegions.clear();quickRegion.clear();}
    fillRegions();
    showPublic();render();padRestoreFocus();
}
const pl::Server* publicSelected(){int i=int(SendMessageW(child(PubRows),LB_GETCURSEL,0,0));return i>=0&&size_t(i)<publicServers.size()?&publicServers[size_t(i)]:nullptr;}
// The main server (publiclist.h mainServer): looked at in the background when the first screen or its step is shown, at most twice a minute.
update::Job mainJob;pl::MainNow mainNow,mainGot;bool mainSeen=false,otherServers=false;DWORD mainAt=0;std::string openJobId,openJobName;   // openJobName: known when it was chosen here, not from a link
void lookAtMain(){
    if(mainJob.busy()||options.prepareOnly||(mainAt&&GetTickCount()-mainAt<30000))return;
    mainAt=GetTickCount();if(!mainAt)mainAt=1;
    mainJob.start([]{mainGot=pl::lookAtMain([]{return int64_t(GetTickCount64());});});
}
void mainTick(){
    if(selectedTab==PagePlay&&(atHome||choice==3)&&(fw::on()||IsWindowVisible(window)))lookAtMain();
    if(!mainJob.finished())return;
    mainJob.collect();mainNow=mainGot;mainSeen=true;if(selectedTab==PagePlay&&!popup)render();
}
void joinPublic(){
    if(!otherServers){
        if(!mainSeen||!mainNow.why.empty())throw std::runtime_error(mainSeen?mainNow.why:"Looking at the main server. Try again in a moment.");
        auto mine=chosenSession();mine.openJob=openJobId;mine.mainServer=true;joinSession(pl::join(mainNow.server,mine,{options.direct}),true);openJobId.clear();openJobName.clear();return;}
    auto server=publicSelected();
    if(!server)throw std::runtime_error("Choose a server from the list first. Refresh the list if it is empty.");
    joinSession(pl::join(*server,chosenSession()));
}
std::wstring primaryLabel(){
    if(choice==3)return otherServers?L"Join selected server":L"Play online";
    if(choice==0)return wtext(pf::primaryLabel(hostSet.story));
    if(choice==1)return L"Join";
    if(choice==4)return L"Start the normal game";
    return L"Play solo";
}
// The report for a bug report (core.h `diagnostics`), saved in the co-op data folder. The header is what only the
// launcher can tell: its version, the game folder, whether its executable is the supported build, the installed parts.
fs::path saveDiagnostics(){
    std::error_code ec;fs::path game=gameFolder;
    launcher::diagnose::Facts facts;facts.version=COOP_VERSION;facts.gameFolder=utf8(gameFolder);
    try{
        const auto found=install::gameExe(game);using St=install::Store;
        if(found.store==St::Xbox){   // its ds.exe is encrypted on disk: the package says the build
            const auto package=install::xboxPackageOf(game);
            facts.build=package==mod::image::XboxPackage?"supported build (Xbox app "+package.substr(package.find('_')+1)+")":"another build (unsupported): "+package;
        }else if(found.store!=St::None)facts.build=!mod::image::identify(fileHash(found.exe)).known?"another build (unsupported)":found.store==St::Epic?"supported build (Epic Games Store 4027081.179)":"supported build 13300582";
    }catch(const std::exception& e){facts.build="unreadable";launcher::logSwallow("diagnostics: reading the game's build",e);}
    if(!gameFolder.empty()){try{facts.running=gameRunning(game)?"yes":"no";}catch(const std::exception& e){launcher::logSwallow("diagnostics: looking for the game",e);}}
    facts.avrt=fs::is_regular_file(game/"avrt.dll",ec);facts.modDll=fs::is_regular_file(options.data/"redirect-data/mod/mod.dll",ec);facts.savedAt=std::time(nullptr);
    auto file=options.data/("diagnostics-"+std::to_string(std::time(nullptr))+".txt");
    atomicWrite(file,diagnostics(options.data,launcher::diagnose::header(facts)));return file;
}
bool elevated(){
    HANDLE token=nullptr;if(!OpenProcessToken(GetCurrentProcess(),TOKEN_QUERY,&token))return false;
    TOKEN_ELEVATION e{};DWORD n=0;bool yes=GetTokenInformation(token,TokenElevation,&e,sizeof(e),&n)&&e.TokenIsElevated;
    CloseHandle(token);return yes;
}
// The matching exporter and privacy rules travel inside this executable. No upload.
fs::path saveDiagnosticsZip(){
    auto report=saveDiagnostics();
    const auto startedAt=GetTickCount64();
    auto noted=[&](const std::string& line){diagnostic.Line("diagnostics: "+line);};
    noted(std::string("export started; elevated ")+(elevated()?"yes":"no"));
    // Whatever goes wrong, the text report is saved and can be sent instead of the zip.
    auto failed=[&](const std::string& why){noted("failed after "+std::to_string(GetTickCount64()-startedAt)+" ms: "+why);
        return std::runtime_error("The diagnostics zip could not be made.\n\n"+why+"\n\nThe text report was saved. Send this file instead:\n"+utf8(report));};
    auto run=options.data/("diagnostics-run-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    fs::create_directories(run);
    bool keepRun=false;
    auto cleanup=[&]{if(!keepRun){std::error_code ec;fs::remove_all(run,ec);}};
    try {
        for(auto item:{std::pair<int,const char*>{101,"diag.ps1"},{102,"diag-rules.json"}}){
            auto resource=FindResourceW(nullptr,MAKEINTRESOURCEW(item.first),RT_RCDATA);
            auto loaded=resource?LoadResource(nullptr,resource):nullptr;
            auto bytes=loaded?LockResource(loaded):nullptr;
            if(!bytes)throw failed("The exporter is missing from this launcher. Reinstall it.");
            atomicWrite(run/item.second,std::string(static_cast<const char*>(bytes),SizeofResource(nullptr,resource)));
        }
        wchar_t system[MAX_PATH];if(!GetSystemDirectoryW(system,MAX_PATH))throw std::runtime_error("Windows system folder is unavailable.");
        auto powershell=fs::path(system)/L"WindowsPowerShell/v1.0/powershell.exe";
        launcher::diagnose::Command cmd{powershell.wstring(),(run/"diag.ps1").wstring(),wtext(COOP_VERSION),options.data.wstring(),report.wstring(),(run/"result.txt").wstring(),gameFolder};
        auto command=launcher::diagnose::exporterCommand(cmd);
        STARTUPINFOW startup{};startup.cb=sizeof(startup);startup.dwFlags=STARTF_USESHOWWINDOW;startup.wShowWindow=SW_HIDE;
        // What PowerShell prints is the only reason left when the script itself never runs (a policy, an antivirus).
        SECURITY_ATTRIBUTES inherit{sizeof(inherit),nullptr,TRUE};
        HANDLE said=CreateFileW((run/"output.txt").c_str(),GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,&inherit,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(said!=INVALID_HANDLE_VALUE){startup.dwFlags|=STARTF_USESTDHANDLES;startup.hStdOutput=startup.hStdError=said;}
        PROCESS_INFORMATION process{};
        const BOOL began0=CreateProcessW(powershell.c_str(),command.data(),nullptr,nullptr,said!=INVALID_HANDLE_VALUE,CREATE_NO_WINDOW,nullptr,nullptr,&startup,&process);
        const DWORD startError=GetLastError();
        if(said!=INVALID_HANDLE_VALUE)CloseHandle(said);
        if(!began0)throw failed("Windows could not start PowerShell (error "+std::to_string(startError)+").");
        CloseHandle(process.hThread);
        // A bounded wait; the exporter never starts or stops a game. Keep About responsive.
        bool done=false;auto began=GetTickCount64();
        while(GetTickCount64()-began<120000){
            DWORD wait=MsgWaitForMultipleObjects(1,&process.hProcess,FALSE,100,QS_PAINT);
            if(wait==WAIT_OBJECT_0){done=true;break;}
            MSG msg;while(PeekMessageW(&msg,nullptr,WM_PAINT,WM_PAINT,PM_REMOVE))DispatchMessageW(&msg);
        }
        if(!done){keepRun=true;CloseHandle(process.hProcess);noted("no result after 120 s; the exporter is left running");throw std::runtime_error("Diagnostics is taking longer than expected. The exporter is still working; check the Desktop for the zip.");}
        DWORD code=1;GetExitCodeProcess(process.hProcess,&code);CloseHandle(process.hProcess);
        std::string result;{std::ifstream f(run/"result.txt",std::ios::binary);result.assign((std::istreambuf_iterator<char>(f)),{});}
        // (closed here: Windows will not delete an open file, and the run folder was left behind in the data folder)
        std::string output;{std::ifstream f(run/"output.txt",std::ios::binary);output.assign((std::istreambuf_iterator<char>(f)),{});}
        auto got=diagnosticsResult(code,result,output);
        for(auto& note:got.notes)noted(note);
        if(!got.ok)throw failed(got.reason);
        noted("saved in "+std::to_string(GetTickCount64()-startedAt)+" ms, exit code "+std::to_string(code)+": "+got.zip);
        auto zip=fs::path(wtext(got.zip));cleanup();
        if(reinterpret_cast<INT_PTR>(ShellExecuteW(window,L"open",L"explorer.exe",(L"/select,\""+zip.wstring()+L"\"").c_str(),nullptr,SW_SHOWNORMAL))<=32)launcher::logSwallow("diagnostics: showing the zip in Explorer","ShellExecute refused");
        return zip;
    }catch(...){cleanup();throw;}
}
// ---- The Challenges tab (../docs/ROUTES.md, "The launcher"; challenges.h has everything but the window) -----------------
std::vector<challenges::Recorded> recorded;std::vector<challenges::Result> runResults;std::vector<challenges::Listed> serverList;
void setClipboard(const std::wstring& value,const char* what){
    if(!OpenClipboard(window))throw std::runtime_error(std::string("Clipboard is busy. Try ")+what+" again.");
    auto memory=GlobalAlloc(GMEM_MOVEABLE,(value.size()+1)*sizeof(wchar_t));if(!memory){CloseClipboard();throw std::runtime_error("Cannot allocate the clipboard.");}
    auto p=GlobalLock(memory);if(!p){GlobalFree(memory);CloseClipboard();throw std::runtime_error("Cannot write the clipboard.");}
    memcpy(p,value.c_str(),(value.size()+1)*sizeof(wchar_t));GlobalUnlock(memory);EmptyClipboard();
    if(!SetClipboardData(CF_UNICODETEXT,memory)){GlobalFree(memory);CloseClipboard();throw std::runtime_error(std::string("Cannot copy. Try ")+what+" again.");}
    CloseClipboard();}
void listInto(int id,const std::vector<std::string>& rows){
    int selected=int(SendMessageW(child(id),LB_GETCURSEL,0,0));SendMessageW(child(id),LB_RESETCONTENT,0,0);
    for(auto& r:rows){auto w=wtext(r);SendMessageW(child(id),LB_ADDSTRING,0,reinterpret_cast<LPARAM>(w.c_str()));}
    if(selected>=0&&selected<int(rows.size()))SendMessageW(child(id),LB_SETCURSEL,selected,0);}
int selectedRow(int id){return int(SendMessageW(child(id),LB_GETCURSEL,0,0));}
void showChosen(){set(244,wtext(challenge.empty()?std::string("The next game runs no challenge."):"The next game runs: "+challenges::describe(challenge)));EnableWindow(child(ChClear),!challenge.empty());}
void loadChallenges(){
    recorded=challenges::recordings(options.data);runResults=challenges::results(options.data);
    std::vector<std::string> rows;for(auto& r:recorded)rows.push_back(r.file.filename().string().substr(9,15)+"  "+challenges::describe(r.text));listInto(ChRecorded,rows);
    rows.clear();for(auto& r:runResults)rows.push_back(r.file.filename().string().substr(7,15)+"  "+challenges::describe(r));listInto(ChResults,rows);
    showChosen();}
void showRecorded(){
    int i=selectedRow(ChRecorded);if(i<0||i>=int(recorded.size()))return;
    auto e=challenges::editOf(recorded[size_t(i)].text);
    set(ChName,wtext(e.name));set(ChWidth,std::to_wstring(e.rules.width));set(ChStart,std::to_wstring(e.rules.startRadius));set(ChFinish,std::to_wstring(e.rules.finishRadius));
    set(ChGrace,std::to_wstring(e.rules.grace));set(ChTime,std::to_wstring(e.rules.timeLimit/60));set(ChCases,std::to_wstring(e.rules.minCases));
    SendMessageW(child(ChVehicles),BM_SETCHECK,e.rules.noVehicles?BST_CHECKED:BST_UNCHECKED,0);}
// The selected recording with the name and rules in the fields: a new string, or the reason it cannot be one.
std::string editedRoute(){
    int i=selectedRow(ChRecorded);if(i<0||i>=int(recorded.size()))throw std::runtime_error("Choose a recorded route first (press K in the game to record one).");
    auto number=[&](int id,const char* what){auto v=utf8(text(child(id)));if(v.empty()||v.size()>5||v.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error(std::string(what)+" is a whole number.");return unsigned(std::stoul(v));};
    auto e=challenges::editOf(recorded[size_t(i)].text);e.name=utf8(text(child(ChName)));
    e.rules.width=number(ChWidth,"The corridor's width");e.rules.startRadius=number(ChStart,"The start zone's radius");e.rules.finishRadius=number(ChFinish,"The finish zone's radius");
    e.rules.grace=number(ChGrace,"The grace");e.rules.timeLimit=number(ChTime,"The time limit")*60;e.rules.minCases=number(ChCases,"The number of cases");
    e.rules.noVehicles=SendMessageW(child(ChVehicles),BM_GETCHECK,0,0)==BST_CHECKED;
    try{return challenges::edited(recorded[size_t(i)].text,e);}catch(const std::exception& x){throw std::runtime_error(std::string("This route cannot be shared so: ")+x.what()+".");}}
void runChallenge(const std::string& text){challenge=challenges::canonical(text);writeSettings();showChosen();}
// The group server this launcher last hosted or joined, identified as every launcher call is (its keys when it takes keys).
strand::Target challengeTarget(strand::Transport& send){
    if(!haveStrand)throw std::runtime_error("Host or join a group server first: challenges are kept on the group's server.");
    auto t=targetOf(strandSession);send=strand::transport(t);strand::Policy rules;std::string why;
    auto fetched=strand::fetchPolicy(t,send,rules);if(fetched!=strand::Fetch::Ok)throw std::runtime_error(strand::fetchText(fetched));
    if(!strand::identify(t,rules,int64_t(std::time(nullptr)),why))throw std::runtime_error(why);
    if(t.account.empty())throw std::runtime_error(strand::noAccount(t));
    return t;}
void refreshServer(){
    strand::Transport send;auto t=challengeTarget(send);std::string why;
    if(!challenges::fetchList(t,send,serverList,why))throw std::runtime_error(why);
    std::vector<std::string> rows;for(auto& l:serverList)rows.push_back(l.id+"  "+l.text());listInto(ChServer,rows);
    if(serverList.empty())set(243,L"The group server has no challenges yet.");}
void publishRoute(){
    auto text=editedRoute();strand::Transport send;auto t=challengeTarget(send);std::string id,why;
    if(!challenges::publish(t,send,text,id,why))throw std::runtime_error("Not published: "+why);
    refreshServer();say(window,wtext("Published on the group server as "+id+". Everyone there can run it.").c_str(),L"Challenge published",MB_OK);}
void sendResult(){
    int i=selectedRow(ChResults);if(i<0||i>=int(runResults.size()))throw std::runtime_error("Choose a finished run first.");
    auto& r=runResults[size_t(i)];if(r.outcome!="finished")throw std::runtime_error("Only a finished run goes to the server.");
    strand::Transport send;auto t=challengeTarget(send);std::string why;
    if(!challenges::fetchList(t,send,serverList,why))throw std::runtime_error(why);
    auto id=challenges::challengeOf(serverList,r);if(id.empty())throw std::runtime_error("That challenge is not on the group server: publish it there first, then run it again.");
    int64_t place=0;bool test=false;if(!challenges::submit(t,send,id,r,place,why,&test))throw std::runtime_error("Not counted: "+why);
    refreshServer();say(window,wtext(test?"Counted on the test-mode board (apart from the normal one): place "+std::to_string(place)+" on "+id+".":"Counted: place "+std::to_string(place)+" on "+id+".").c_str(),L"Run sent",MB_OK);}
// Jobs: the portable core owns the format, server calls, policy and queue. This tab only binds controls.
std::vector<jobs::Listed> jobRows;
std::optional<jobs::Detail> jobDetail;
std::vector<mod::jobs::Mode> jobModes;
jobs::Rules jobRules;
strand::Target jobTarget;
strand::Transport jobIO;
std::string jobReadToken;
bool jobConnected=false,jobFromServer=false;
void showJobRows(){
    std::vector<std::string> rows;for(auto& j:jobRows)rows.push_back(j.text());
    listInto(JList,rows);
    auto dc=GetDC(child(JList));if(!dc)return;
    auto previous=SelectObject(dc,ui::state().body);LONG width=0;
    for(auto& row:rows){auto text=wtext(row);SIZE size{};if(GetTextExtentPoint32W(dc,text.c_str(),int(text.size()),&size))width=std::max(width,size.cx);}
    SelectObject(dc,previous);ReleaseDC(child(JList),dc);
    SendMessageW(child(JList),LB_SETHORIZONTALEXTENT,WPARAM(width+20),0);
}
void showJobQueue(){
    auto q=jobs::remembered(readIni());
    set(JQueued,wtext(q.paste.empty()?"":"Your next game on this server begins with a job ("+(q.mode=="coop"?"convoy":q.mode=="hostile"?(q.damage=="full"?"hostile, full damage":"hostile, stamina only"):q.mode)+")."));
}
void showJobActions(){
    for(int id:{JMode,JQueue})show(id,selectedTab==PageJobs&&jobConnected&&!jobModes.empty());
    show(JCopy,selectedTab==PageJobs&&bool(jobDetail));
    show(JClear,selectedTab==PageJobs&&!text(child(JQueued)).empty());
    show(JLike,selectedTab==PageJobs&&jobDetail&&jobFromServer&&jobConnected&&!jobDetail->liked);
    show(JUnlike,selectedTab==PageJobs&&jobDetail&&jobFromServer&&jobConnected&&jobDetail->liked);
}
void showJobDetail(){
    set(JDetails,wtext(jobDetail?jobDetail->text():"Choose a job to see what it is about."));
    SendMessageW(child(JMode),CB_RESETCONTENT,0,0);jobModes.clear();
    std::string why=jobConnected?"":"Refresh first: the server says how a job may be played there.";
    if(jobDetail&&jobConnected)for(auto m:jobDetail->job.modes){
        auto reason=jobs::refused(jobDetail->job,jobRules,m);
        if(!reason.empty()){why=reason;continue;}
        jobModes.push_back(m);auto name=wtext(jobs::modeLabel(m,jobRules));
        SendMessageW(child(JMode),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name.c_str()));
    }
    SendMessageW(child(JMode),CB_SETCURSEL,0,0);
    showJobActions();
    bool hostileListed=false;for(auto m:jobModes)hostileListed=hostileListed||m==mod::jobs::Mode::Hostile;
    if(hostileListed)why+=(why.empty()?"":" ")+std::string("Hostile mode on this server: ")+jobRules.damageText+" With the hostile mode you agree to exactly that, and to nothing more: a server that changes it asks you again.";
    set(JNote,wtext(why+(!jobRules.board&&jobConnected?std::string(why.empty()?"":" ")+"This server does not show results.":std::string())));
    showJobQueue();
}
void connectJobs(){
    jobConnected=false;
    if(!haveStrand)throw std::runtime_error("No server yet. Play online, or host or join a group: its jobs are listed here from then on.");
    auto t=targetOf(strandSession);auto send=strand::transport(t);strand::Policy p;std::string why;
    auto f=strand::fetchPolicy(t,send,p);if(f!=strand::Fetch::Ok)throw std::runtime_error(strand::fetchText(f));
    if(!strand::identify(t,p,int64_t(std::time(nullptr)),why))throw std::runtime_error(why);
    // Reuse the running game's credential. Taking a new one would end that game's job reports.
    if(jobRules.server!=p.server||jobTarget.account!=t.account)jobReadToken.clear();
    if(t.sign)jobReadToken.clear();
    else if(!strandSession.jobToken.empty())jobReadToken=strandSession.jobToken;
    if(!t.sign&&jobReadToken.empty()&&!t.account.empty()){
        auto read=t;read.publishJobs=false;read.playJobs=true;
        if(!strand::takeJobToken(read,send,jobReadToken,why))throw std::runtime_error(why);
    }
    jobTarget=t;jobRules=jobs::rules(p);jobIO=send;jobConnected=true;
}
void refreshJobs(){
    jobRows.clear();jobDetail.reset();jobFromServer=false;listInto(JList,{});
    try{connectJobs();
        const auto sort=SendMessageW(child(JSort),CB_GETCURSEL,0,0)==1?"likes":"new";
        const char* filters[]={"","coop","race","hostile"};auto filter=SendMessageW(child(JFilter),CB_GETCURSEL,0,0);
        std::string why;if(!jobs::list(jobTarget,jobIO,sort,filters[filter>=0&&filter<4?filter:0],jobRows,why))throw std::runtime_error(why);
        showJobRows();
        showJobDetail();if(jobRows.empty())set(JNote,L"No jobs of this kind here yet.");
    }catch(const std::exception& e){showJobDetail();set(JNote,wtext(e.what()));}
}
void selectJob(){
    int i=selectedRow(JList);if(i<0||size_t(i)>=jobRows.size())return;
    jobDetail.reset();jobFromServer=false;std::string why;jobs::Detail d;
    // Signed details identify the player's existing like. Unsigned servers use the cached run-only token.
    auto send=[&](const std::string& method,const std::string& path,const strand::Headers& headers,const std::string& body,strand::Http& h){auto hs=headers;if(!jobReadToken.empty())hs.emplace_back("X-Coop-Job-Token",jobReadToken);return jobIO(method,path,hs,body,h);};
    if(!jobs::detail(jobTarget,send,jobRows[size_t(i)],d,why)){showJobDetail();set(JNote,wtext(why));return;}
    jobDetail=std::move(d);jobFromServer=true;showJobDetail();
}
void switchTab(int next);void goStep(int mode);
void jobAction(int id){
    if(id==JRefresh){refreshJobs();return;}
    if(id==JClear){atomicWrite(settingsFile,jobs::remember(readIniForChange(),{}));showJobQueue();return;}
    if(id==JImport){if(auto job=pl::jobLink(utf8(text(child(JPaste))));!job.empty()){set(JPaste,L"");openJobId=job;openJobName.clear();switchTab(PagePlay);goStep(3);render();return;}   // a link: the job waits on the main server
        jobDetail=jobs::imported(utf8(text(child(JPaste))));jobFromServer=false;showJobDetail();return;}
    if(!jobDetail)throw std::runtime_error("Choose a job first.");
    if(id==JCopy){copyText(window,jobDetail->paste);set(JNote,L"Copied. Paste it to whoever should have the job.");}
    if(id==JQueue){
        // Refresh policy immediately; config generation checks it again at the next launch.
        connectJobs();auto index=SendMessageW(child(JMode),CB_GETCURSEL,0,0);
        if(index<0||size_t(index)>=jobModes.size())throw std::runtime_error("Choose how to play it first.");
        auto q=jobs::queue(*jobDetail,jobRules,jobModes[size_t(index)]);
        atomicWrite(settingsFile,jobs::remember(readIniForChange(),q));showJobQueue();set(JNote,L"Your next game on this server begins with it, once. Close the game if it runs, and start it again from here.");
    }
    if(id==JLike||id==JUnlike){
        connectJobs();std::string why;
        if(!jobTarget.sign&&jobReadToken.empty()){
            auto read=jobTarget;read.publishJobs=false;read.playJobs=true;
            if(!strand::takeJobToken(read,jobIO,jobReadToken,why))throw std::runtime_error(why);
        }
        if(!jobs::like(jobTarget,jobIO,jobReadToken,*jobDetail,id==JLike,why))throw std::runtime_error(why);
        for(auto& row:jobRows)if(row.id==jobDetail->job.id)row.likes=jobDetail->likes;
        showJobRows();
        showJobDetail();set(JNote,wtext("Saved: "+std::to_string(jobDetail->likes)+" likes."));
    }
}
void switchTab(int next){selectedTab=next;if(next==PagePlay)crashCheck();TabCtrl_SetCurSel(tab,tabOf(next));if(next==PageSaves)loadTestSaves();if(next==PageChallenges)loadChallenges();if(next==PageSettings)populateVoiceDevices();render();if(next==PageJobs){refreshJobs();render();}}
// ---- The pages. Every layout function runs with `contentBottom` reset; render() runs the page twice when the scroll
// position had to be corrected (the page got shorter).
constexpr int X0=24;   // left edge of the content (the page margin)
// Play asks one thing at a time: first what to do (cards), then only what that choice needs, with a way back.
const wchar_t* ModeTitles[]={L"Host a game",L"Join a friend",L"Play solo",L"Play online",L"The normal game"};
const std::array<int,5> ModeCards{Host,Join,Solo,PubChoice,Normal};   // by choice
void goHome(){atHome=true;if(!openJobName.empty()){openJobId.clear();openJobName.clear();}   // the job of the day was chosen here, and left again
    scrollY[PagePlay]=0;if(!gameWasUp)playStatus.clear();}
void goStep(int mode){if(!gameWasUp&&(atHome||mode!=choice))playStatus.clear();choice=mode;atHome=false;scrollY[PagePlay]=0;if(mode==0)openPortEarly();}   // what was said about the last start is not said about this one
const std::array<int,4> WayCards{WayMatches,WayDeliver,WayPeople,WayBuild};   // as on::Ways
// The player's own save as the card names it: his co-op story, else a copy of his ordinary save, else a new story.
std::string ownLine(){
    try{
        if(store&&store->ok()){
            const auto b=on::back(*store);const auto id=b.what==on::Plan::Switch?b.id:store->active();
            if(b.what!=on::Plan::Make&&store->hasProgress(id)){const auto p=store->get(id);const auto s=store->progress(id);const auto t=pf::playTime(s.playSeconds);
                return (p?p->name:std::string("Your co-op story"))+(s.place.empty()?"":", "+s.place)+(t.empty()?"":", "+t)+". You go on where you left it.";}}
        const auto a=gameAccount();
        if(a.known()&&saves::newest(ordinaryGame(a)/a.folder()))return "A copy of your ordinary save: your progress and your gear. Your ordinary save is not changed.";
    }catch(const std::exception& e){launcher::logSwallow("reading the own save for Play online",e);}
    return "You have no save on this PC yet, so the game starts a new story.";}
void layoutPlay(int W){
    bool strandShown=haveStrand,ownerShown=strandShown&&owner::available(strandSession,keys),voiceShown=voiceWorker.running();
    const bool host=!atHome&&choice==0,join=!atHome&&choice==1,solo=!atHome&&choice==2,pub=!atHome&&choice==3,normal=!atHome&&choice==4;
    for(auto c:controls[PagePlay])ShowWindow(c,SW_HIDE);   // what is placed below is shown
    auto at=[&](int id,int x,int y,int w,int h){show(id,true);place(id,x,y,w,h);};
    const bool played=ownSave().has_value();
    int y=0;auto line=[&](int id,int gap){int h=wrapH(id,W);if(h){at(id,X0,y,W,h);y+=h+gap;}};
    if(crashCard.show){   // a crash of the game the player has not been told about: what it was, Send diagnostics, Dismiss
        set(CrashNote,wtext(crashCard.text));ui::tone(child(CrashNote),th::Tone::Warn);
        int h=std::max(th::sizes.labelRow,wrapH(CrashNote,W));at(CrashNote,X0,y,W,h);y+=h+6;
        at(CrashSend,X0,y,190,th::sizes.button);at(CrashDismiss,X0+202,y,120,th::sizes.button);y+=th::sizes.button+16;}
    if(!atHome){at(StepBack,X0,y,120,26);y+=32;}
    set(StepTitle,atHome?L"What do you want to do?":ModeTitles[std::clamp(choice,0,4)]);at(StepTitle,X0,y,W,32);y+=32+12;
    int listTop=0;
    if(atHome){
        if(!played){at(FirstTime,X0,y,W,th::sizes.button);y+=th::sizes.button+14;}   // until there is a co-op save; later under More, About and help
        const int gap=14,w=(W-gap)/2,h=126;
        const struct {int id;wchar_t icon;const wchar_t* sub;} cards[]={
            {Host,0xE716,L"Play your story with friends. You get an invite to send."},
            {Join,0xE8FA,L"Your friend sent you an invite? Paste it and play."},
            {PubChoice,0xE774,L"Matches and deliveries with everyone on the main server. No invite needed."},
            {Solo,0xE77B,L"Your co-op story on your own. Press F6 in the game to build jobs."},
            {Normal,0xE7FC,L"Your own saves and the game's own online service, with only the comfort switches you like."}};
        for(int i=0;i<5;++i){const int mode=int(std::find(ModeCards.begin(),ModeCards.end(),cards[i].id)-ModeCards.begin());
            std::wstring tag=played&&choice==mode?L"Last time":L"";if(mode==3&&mainSeen&&mainNow.why.empty()&&mainNow.online>0)tag=wtext(std::to_string(mainNow.online)+" playing now");
            ui::card(child(cards[i].id),cards[i].icon,cards[i].sub,tag);at(cards[i].id,X0+(i%2)*(w+gap),y+(i/2)*(h+gap),w,h);}
        y+=3*(h+gap)+12;
        at(252,X0,y+7,110,th::sizes.labelRow);at(Name,X0+116,y,std::min(360,W-116),th::sizes.field);y+=th::sizes.field+6;
        set(NameFx,L"The name your friends see over your character.");at(NameFx,X0+118,y,W-118,20);y+=20+14;
    }
    // The game's own online service beside the group (docs/design/online-coop.md): this player's own choice, on Steam.
    auto serviceBox=[&]{if(saveStore()!=saves::Store::Steam)return;
        SendMessageW(child(GameServiceBox),BM_SETCHECK,saved.gameService?BST_CHECKED:BST_UNCHECKED,0);const int oh=optionH(GameServiceBox,W);at(GameServiceBox,X0,y,W,oh);y+=oh+10;};
    if(host){
        SendMessageW(child(HostShared),BM_SETCHECK,hostSet.story==pf::Story::Shared?BST_CHECKED:BST_UNCHECKED,0);
        SendMessageW(child(HostOwn),BM_SETCHECK,hostSet.story==pf::Story::Own?BST_CHECKED:BST_UNCHECKED,0);
        ui::card(child(HostShared),0,L"Everyone plays your story. A friend starts from your save the first time.",hostSet.story==pf::Story::Shared?L"":L"Recommended");
        ui::card(child(HostOwn),0,L"Everyone keeps their own story and saves. You meet in the same world.");
        const int half=(W-14)/2;at(HostShared,X0,y,half,96);at(HostOwn,X0+half+14,y,half,96);y+=96+12;
        SendMessageW(child(HostWorld),BM_SETCHECK,hostSet.world?BST_CHECKED:BST_UNCHECKED,0);const int oh=optionH(HostWorld,W);at(HostWorld,X0,y,W,oh);y+=oh+18;}
    if(host||solo){   // which save it starts from, and the way to change it
        set(253,wtext(playLine+(ownSave()||!store||!store->ok()?"":". The game starts a new story. To use a save you have: Saves, Copy my saves.")));ui::tone(child(253),th::toneOfStatus(playLine));
        int h=std::max(th::sizes.labelRow,wrapH(253,W-150));at(253,X0,y+std::max(0,(th::sizes.button-h)/2),W-150,h);at(PlayChange,X0+W-130,y,130,th::sizes.button);y+=std::max<int>(h,th::sizes.button)+12;}
    if(host){
        auto st=ad::styleOf(adviceSet());set(HostStyle,wtext(std::string("How you play together: ")+(st==ad::Style::Custom?"your own mix":ad::text(st).label)+"."));
        at(HostStyle,X0,y+9,W-150,th::sizes.labelRow);at(HostStyleChange,X0+W-130,y,130,th::sizes.button);y+=th::sizes.button+22;
        at(HInvite,X0,y,W,26);y+=32;set(203,L"Send this to your friends. They choose Join a friend and paste it, once your game is running.");line(203,8);
        std::string code;try{code=groupCode();}catch(const std::exception& e){code=e.what();}set(Invite,wtext(code));
        at(Invite,X0,y,W-150,46);at(Copy,X0+W-130,y,130,46);y+=46+10;
        {const auto routes=inviteRoutes();const auto far=launcher::reach::of(routes);const bool steam=steamHostNumber()!=0;const auto now=hostLinkLine();
         set(HostReach,wtext((routes.empty()&&!steam?std::string():launcher::reach::inviteLine(far,routerNow(),steam))+(now.empty()?"":" "+now)));
         ui::tone(child(HostReach),far.internet||(steam&&hostLink.state()!=sl::State::NoSteam)?th::Tone::Good:launcher::reach::homeOnly(far)&&routerNow()==launcher::reach::Router::Refused?th::Tone::Warn:th::Tone::Normal);if(!routes.empty()||steam)line(HostReach,10);}
        if(steamVersion()){SendMessageW(child(HostSteam),BM_SETCHECK,saved.steamJoin?BST_CHECKED:BST_UNCHECKED,0);const int sh=optionH(HostSteam,W);at(HostSteam,X0,y,W,sh);y+=sh+8;}
        if(hostSet.story==pf::Story::Shared&&!share.line.empty()){set(HostShareLine,wtext(share.line));line(HostShareLine,8);}}
    if(join){
        line(201,8);at(Paste,X0,y,W,th::sizes.field+6);y+=th::sizes.field+16;
        if(text(child(Paste)).empty())set(202,L"No invite yet? Your friend gets one when they choose Host a game.");
        line(202,10);serviceBox();}
    if(normal){   // the game as it is, and the comfort switches (docs/design/comfort-mode.md)
        line(NormalWhat,14);
        for(auto& [id,same]:NormalControls){SendMessageW(child(id),BM_SETCHECK,SendMessageW(child(same),BM_GETCHECK,0,0),0);const int oh=optionH(id,W);at(id,X0,y,W,oh);y+=oh+6;}
        y+=6;line(NormalNote,8);}
    if(pub){   // the main server first; other servers' lists only when asked for
        set(MainWhat,wtext(openJobId.empty()?"A world you share with everyone here. In the game, F11 always finds something to do: matches, deliveries and fights that other players made, and who is around."
            :openJobName.empty()?"You opened a link to a job. Your game starts on the main server, and the job is waiting for you there.":"The job of the day: "+openJobName+". Your game starts on the main server, and the job is waiting for you there."));line(MainWhat,10);
        set(MainNowLine,wtext(mainJob.busy()&&!mainSeen?std::string("Looking at the main server..."):mainSeen?pl::mainLine(mainNow):std::string()));
        ui::tone(child(MainNowLine),mainSeen&&!mainNow.why.empty()?th::Tone::Warn:th::Tone::Good);line(MainNowLine,12);
        if(otherServers){if(!ownSave()){set(253,L"You have no co-op save yet, so the game would start a new story, and jobs are out in the open world. Copy a save you have first: Saves, Copy my saves into co-op.");ui::tone(child(253),th::Tone::Warn);line(253,12);}}
        else{
            const int half=(W-14)/2;const auto pick=onlinePick();
            at(HOnlineSave,X0,y,W,26);y+=34;
            SendMessageW(child(OnlineReady),BM_SETCHECK,pick==on::Pick::Ready?BST_CHECKED:BST_UNCHECKED,0);SendMessageW(child(OnlineOwn),BM_SETCHECK,pick==on::Pick::Own?BST_CHECKED:BST_UNCHECKED,0);
            ui::card(child(OnlineReady),0,L"The whole map and all the gear from the first minute. It gives away how the story ends.",pick==on::Pick::Ready?L"":L"Recommended");
            ui::card(child(OnlineOwn),0,wtext(ownLine()));
            at(OnlineReady,X0,y,half,86);at(OnlineOwn,X0+half+14,y,half,86);y+=86+10;line(OnlineSaveNote,16);
            at(HOnlineWay,X0,y,W,26);y+=34;const size_t way=on::wayOf(saved.playAs);
            for(size_t i=0;i<WayCards.size();++i){SendMessageW(child(WayCards[i]),BM_SETCHECK,i==way?BST_CHECKED:BST_UNCHECKED,0);ui::card(child(WayCards[i]),0,wtext(on::Ways[i].text));at(WayCards[i],X0+int(i%2)*(half+14),y+int(i/2)*(86+12),half,86);}
            y+=2*(86+12)+2;}
        SendMessageW(child(PubOther),BM_SETCHECK,otherServers?BST_CHECKED:BST_UNCHECKED,0);int oh=optionH(PubOther,W);at(PubOther,X0,y,W,oh);y+=oh+10;}
    if(pub&&otherServers){
        line(PubLabel,4);at(PubAddr,X0,y,W-120,th::sizes.field);at(PubRefresh,X0+W-110,y,110,th::sizes.field);y+=th::sizes.field+8;
        line(PubNote,8);
        at(PubRegionLabel,X0,y+7,70,th::sizes.labelRow);at(PubRegion,X0+74,y,230,th::sizes.field);at(PubQuick,X0+316,y,W-316,th::sizes.field);y+=th::sizes.field+12;listTop=y;}
    // The foot: voice, this server's things, what is going on, and the one main button.
    std::string said=!linkLine.empty()?playStatus+"\n\n"+linkLine:!startWatch.says().empty()?startWatch.says():playStatus;
    if(pub&&otherServers){auto p=publicSelected();if(p&&!pl::cannotJoin(*p).empty())said=pl::cannotJoin(*p);}
    set(Status,wtext(said));ui::tone(child(Status),th::toneOfStatus(said));ui::tone(child(PubNote),th::toneOfStatus(utf8(text(child(PubNote)))));
    const int statusH=wrapH(Status,W),footH=(statusH?statusH+12:0)+(atHome?0:th::sizes.primaryButton+4)+(voiceShown?th::sizes.button+10:0)+(strandShown?th::sizes.button+10:0);
    if(pub&&otherServers){const int lh=std::max(150,viewportH-footH-22-listTop);at(PubRows,X0,listTop,W,lh);y=listTop+lh+10;}else y+=8;
    if(voiceShown){set(204,wtext(voiceWorker.statusText()));set(VoiceMute,voiceMuted?L"Unmute":L"Mute");set(VoiceDeafen,voiceDeafened?L"Undeafen":L"Deafen");
        at(204,X0,y+7,W-290,th::sizes.labelRow);at(VoiceMute,X0+W-280,y,86,th::sizes.button);at(VoiceDeafen,X0+W-188,y,92,th::sizes.button);at(VoiceStop,X0+W-90,y,90,th::sizes.button);y+=th::sizes.button+10;}
    if(strandShown){const int half=(W-12)/2;at(Strand,X0,y,ownerShown?half:W,th::sizes.button);if(ownerShown)at(Owner,X0+half+12,y,half,th::sizes.button);y+=th::sizes.button+10;}
    if(statusH){at(Status,X0,y,W,statusH);y+=statusH+12;}
    if(!atHome){
        set(Primary,primaryLabel());ui::role(child(Primary),ui::Role::Primary);
        EnableWindow(child(Primary),pub?!otherServers?mainSeen&&mainNow.why.empty():[&]{auto p=publicSelected();return p&&pl::cannotJoin(*p).empty();}():join?!text(child(Paste)).empty():TRUE);
        at(Primary,X0,y,W,th::sizes.primaryButton+4);y+=th::sizes.primaryButton+4;}
    if(host){   // what few groups need, below the button everybody needs: it was cut off at the window's edge
        if(!ownSave()){y+=10;line(HostAsks,0);}   // the question comes up over the game, where nobody can ask what it means
        y+=26;at(HWhenNeeded,X0,y,W,26);y+=36;
        SendMessageW(child(HostPort),BM_SETCHECK,portMapping?BST_CHECKED:BST_UNCHECKED,0);const int oh=optionH(HostPort,W);at(HostPort,X0,y,W,oh);y+=oh+8;
        at(HostElsewhere,X0,y,330,th::sizes.button);y+=th::sizes.button+12;
        serviceBox();}
}
void layoutSaves(int W){
    int y=0,third=(W-24)/3;
    place(HSaves,X0,y,W,26);y+=34;
    int h=wrapH(210,W);place(210,X0,y,W,h);y+=h+4;h=wrapH(211,W);place(211,X0,y,W,h);y+=h+14;
    place(OpenSaves,X0,y,third,th::sizes.button+4);place(BackUp,X0+third+12,y,third,th::sizes.button+4);place(Import,X0+2*(third+12),y,third,th::sizes.button+4);y+=th::sizes.button+4+26;
    place(HTests,X0,y,W,26);y+=34;h=wrapH(212,W);place(212,X0,y,W,h);y+=h+10;
    int half=(W-16)/2;place(TestList,X0,y,half,180);place(213,X0+half+16,y+2,W-half-16,176);y+=180+14;
    place(UseTest,X0,y,half,th::sizes.primaryButton);place(GetTest,X0+half+16,y,half,th::sizes.primaryButton);
    ui::role(child(UseTest),ui::Role::Primary);
}
void layoutChallenges(int W){
    int y=0;
    place(HMake,X0,y,W,26);y+=34;
    int h=wrapH(240,W);place(240,X0,y,W,h);y+=h+6;place(ChRecorded,X0,y,W,110);y+=110+12;
    place(241,X0,y+7,90,th::sizes.labelRow);place(ChName,X0+96,y,std::min(W-96,420),th::sizes.field);y+=th::sizes.field+8;
    int col=(W-2*16)/3,lw=col-72,rowH=th::sizes.field+4;
    struct Cell {int label,field;};
    Cell cells[]={{245,ChWidth},{246,ChStart},{247,ChFinish},{248,ChGrace},{249,ChTime},{250,ChCases}};
    int cellH=th::sizes.field+4;
    for(int i=0;i<6;++i)cellH=std::max(cellH,wrapH(cells[i].label,lw)+10);
    rowH=cellH;
    for(int i=0;i<6;++i){int cx=X0+(i%3)*(col+16),cy=y+(i/3)*rowH;int lh=wrapH(cells[i].label,lw);place(cells[i].label,cx,cy+(rowH-lh)/2-2,lw,lh);place(cells[i].field,cx+lw+6,cy,col-lw-6,th::sizes.field);}
    y+=2*rowH+4;
    place(ChVehicles,X0,y,W/2,th::sizes.checkRow);y+=th::sizes.checkRow+10;
    int third=(W-24)/3;place(ChCopy,X0,y,third,th::sizes.button);place(ChUse,X0+third+12,y,third,th::sizes.button);place(ChPublish,X0+2*(third+12),y,third,th::sizes.button);y+=th::sizes.button+26;
    place(HRun,X0,y,W,26);y+=34;
    h=wrapH(242,W);place(242,X0,y,W,h);y+=h+4;place(ChPaste,X0,y,W,th::sizes.field);y+=th::sizes.field+8;
    h=std::max(th::sizes.labelRow,wrapH(243,W));place(243,X0,y,W,h);y+=h+8;
    place(ChServer,X0,y,W,120);y+=120+12;
    int half=(W-12)/2;place(ChRefresh,X0,y,half,th::sizes.button);place(ChRun,X0+half+12,y,half,th::sizes.primaryButton);y+=th::sizes.primaryButton+10;
    h=std::max(th::sizes.labelRow,wrapH(244,half));place(244,X0,y+6,half,h);place(ChClear,X0+half+12,y,half,th::sizes.button);y+=std::max(h+12,th::sizes.button)+22;
    place(HRuns,X0,y,W,26);y+=34;
    h=wrapH(251,W);place(251,X0,y,W,h);y+=h+6;
    place(ChResults,X0,y,W-150,110);place(ChSend,X0+W-138,y,138,th::sizes.button);
    ui::role(child(ChRun),ui::Role::Primary);
}
void layoutJobs(int W){
    int y=0;
    place(HJobs,X0,y,W,26);y+=34;
    int h=wrapH(JInfo,W);place(JInfo,X0,y,W,h);y+=h+10;
    place(JSort,X0,y,180,th::sizes.field);place(JFilter,X0+192,y,180,th::sizes.field);place(JIdeas,X0+W-150-12-190,y,190,th::sizes.field);place(JRefresh,X0+W-150,y,150,th::sizes.field);y+=th::sizes.field+8;
    place(JList,X0,y,W,150);y+=150+10;place(JDetails,X0,y,W,120);y+=120+10;
    if(jobDetail){   // what can be done with the chosen one, right below it
        place(JCopy,X0,y,150,th::sizes.button);place(JLike,X0+162,y,110,th::sizes.button);place(JUnlike,X0+162,y,110,th::sizes.button);
        place(JMode,X0+284,y+(th::sizes.button-th::sizes.field)/2,150,th::sizes.field);place(JQueue,X0+446,y,W-446,th::sizes.primaryButton);y+=th::sizes.primaryButton+10;}
    if(!text(child(JNote)).empty()){h=std::max(th::sizes.labelRow,wrapH(JNote,W));place(JNote,X0,y,W,h);y+=h+8;}
    if(!text(child(JQueued)).empty()){h=std::max(th::sizes.labelRow,wrapH(JQueued,W-170));place(JQueued,X0,y+(th::sizes.button-h)/2,W-170,h);place(JClear,X0+W-158,y,158,th::sizes.button);y+=std::max(h,th::sizes.button)+8;}
    y+=14;
    place(HJobImport,X0,y,W,26);y+=34;
    place(JPaste,X0,y,W-150,th::sizes.field);place(JImport,X0+W-138,y,138,th::sizes.field);y+=th::sizes.field+10;
    ui::role(child(JQueue),ui::Role::Primary);ui::tone(child(JNote),th::toneOfStatus(utf8(text(child(JNote)))));
    showJobActions();
}
// A label with its field on the same row: the label takes the left column, the field starts at X0+fieldX.
int settingsRow(int labelId,int fieldId,int y,int fieldX,int fieldW,int W){
    int h=std::max(th::sizes.labelRow,wrapH(labelId,fieldX-12)),row=std::max(th::sizes.field,h+8);
    place(labelId,X0,y+(row-h)/2,fieldX-12,h);place(fieldId,X0+fieldX,y+(row-th::sizes.field)/2,std::min(fieldW,W-fieldX),th::sizes.field);return row+6;
}
void layoutSettings(int W){
    int y=0,col=std::min(470,W*52/100);
    auto option=[&](int id,int x,int w){int h=optionH(id,w);place(id,X0+x,y,w,h);y+=h+4;};
    bool adv=showAll;
    for(int id:std::initializer_list<int>{221,Port,CoopRules,PublishJobs,223,GroupPolicy,224,HLinks,Protocol,222})show(id,adv);
    place(HGame,X0,y,W,26);y+=34;
    int h=wrapH(220,W);place(220,X0,y,W,h);y+=h+6;place(GamePath,X0,y,W,th::sizes.field);y+=th::sizes.field+10;
    y+=settingsRow(232,LanguageBox,y,col,260,W);
    y+=settingsRow(225,OthersDrawn,y,col,100,W)+0;
    if(adv){y+=settingsRow(221,Port,y,col,100,W);}
    y+=14;place(HGroup,X0,y,W,26);y+=34;
    option(PortMapBox,0,W);h=wrapH(PortFx,W-30);place(PortFx,X0+30,y-2,W-30,h);y+=h+6;
    option(BuildReceived,0,W);
    if(adv){
        y+=16;place(CoopRules,X0,y,W,26);y+=34;
        option(PublishJobs,0,W);
        y+=6;y+=settingsRow(223,GroupPolicy,y,col,340,W)+2;
        h=wrapH(224,W);place(224,X0,y,W,h);y+=h+4;}
    y+=16;
    place(HVoice,X0,y,W,26);y+=34;
    y+=settingsRow(226,VoiceMode,y,col,220,W)+0;
    const bool talks=voiceSettings.mode!=ds::voice::Mode::Off,holds=voiceSettings.mode==ds::voice::Mode::PushToTalk;   // off: only the switch
    for(int id:{228,int(VoiceVolume),229,int(VoiceInput),231,int(VoiceOutput)})show(id,talks);
    show(227,holds);show(VoicePtt,holds);
    if(holds)y+=settingsRow(227,VoicePtt,y,col,220,W);
    if(talks){y+=settingsRow(228,VoiceVolume,y,col,100,W);y+=settingsRow(229,VoiceInput,y,col,W-col,W);y+=settingsRow(231,VoiceOutput,y,col,W-col,W);}
    y+=14;
    place(AdvancedBox,X0,y,W,th::sizes.checkRow);y+=th::sizes.checkRow+12;
    if(adv){place(HLinks,X0,y,W,26);y+=34;
        place(Protocol,X0,y,std::min(W,460),th::sizes.button);y+=th::sizes.button+12;
        h=wrapH(222,W);place(222,X0,y,W,h);}
    bool voiceOn=voiceSettings.mode!=ds::voice::Mode::Off;
    EnableWindow(child(VoicePtt),voiceSettings.mode==ds::voice::Mode::PushToTalk);
    for(int id:{VoiceVolume,VoiceInput,VoiceOutput})EnableWindow(child(id),voiceOn);
}
// The lines under the keys (group_features.h keyWarning).
void updateKeyNote(){
    namespace ok=common::ownkeys;const auto board=ok::parse(groupChoices.ownKeys);
    for(size_t n=0;n<ok::Count;++n)set(OwnKeyNote+int(n),wtext(launcher::keyWarning(board,ok::of(board,n),true)));
    set(276,wtext(launcher::keyWarning(board,groupChoices.jobBoardKey,false,groupChoices.hostileKey)));set(289,wtext(launcher::keyWarning(board,groupChoices.hostileKey,false,groupChoices.jobBoardKey)));}
void showKeyLists(){
    namespace ok=common::ownkeys;const auto board=ok::parse(groupChoices.ownKeys);const auto& all=ok::choices();
    for(size_t n=0;n<ok::Count;++n)for(size_t i=0;i<all.size();++i)if(all[i].vk==ok::of(board,n))SendMessageW(child(OwnKeyList+int(n)),CB_SETCURSEL,WPARAM(i),0);}
void layoutGroup(int W){
    int y=0,col=std::min(300,W*36/100);
    for(auto c:controls[PageGroup])ShowWindow(c,SW_HIDE);   // what is placed below is shown
    auto at=[&](int id,int x,int top,int w,int h){show(id,true);place(id,x,top,w,h);};
    auto line=[&](int id,int indent,int gap){show(id,true);int h=wrapH(id,W-indent);place(id,X0+indent,y,W-indent,h);y+=h?h+gap:0;};
    auto head=[&](int id,bool first=false){if(!first)y+=16;at(id,X0,y,W,26);y+=34;};
    auto a=adviceSet();auto style=ad::styleOf(a);
    auto effect=[&](const char* key,int indent){int id=effectId(key);set(id,wtext(ad::effect(a,key)));line(id,indent,10);};
    auto row=[&](int labelId,int fieldId,int w){show(labelId,true);show(fieldId,true);y+=settingsRow(labelId,fieldId,y,col,w,W);};
    auto list=[&](int labelId,int fieldId,const char* key){row(labelId,fieldId,W-col);y-=2;effect(key,col);};
    auto box=[&](int id,const char* key){
        show(id,true);int h=optionH(id,W);place(id,X0,y,W,h);y+=h;
        int e=effectId(key);set(e,wtext(ad::switchEffect(a,key)));line(e,fw::on()?55:30,10);};
    // The play style: one choice that sets the rest, and what it means.
    head(HStyle,true);
    set(StyleNote,styleForAll?L"Choose a style. Everyone who joins you plays it too. When you join a friend, theirs applies for that session.":L"Choose a style. Your friends should choose the same one. It applies from the next game start.");
    line(StyleNote,0,12);
    int gap=14,tw=(W-2*gap)/3;
    for(int i=0;i<3;++i){ui::card(child(StyleTiles[i].first),0,wtext(ad::text(StyleTiles[i].second).brief));at(StyleTiles[i].first,X0+i*(tw+gap),y,tw,116);SendMessageW(child(StyleTiles[i].first),BM_SETCHECK,style==StyleTiles[i].second?BST_CHECKED:BST_UNCHECKED,0);}
    y+=116+16;
    std::string means;
    if(style==ad::Style::Custom){
        auto d=ad::differences(a);
        set(StyleWho,L"Your own mix: not one of the styles above.");
        size_t n=0;for(auto& x:d){if(++n>6){means+="\n\u2022  and "+std::to_string(d.size()-6)+" more";break;}means+=(means.empty()?"":"\n")+std::string("\u2022  ")+x;}
        set(StyleWatch,styleForAll?L"Keep in mind: this mix goes to everyone who joins you.":L"Friends who chose differently may not share everything with you.");
    }else{
        auto& t=ad::text(style);set(StyleWho,wtext(t.who));
        for(auto m:t.means)means+=(means.empty()?"":"\n")+std::string("\u2022  ")+m;
        set(StyleWatch,wtext(std::string("Keep in mind: ")+t.watch));
    }
    set(StyleMeans,wtext(means));
    if(showAll||style==ad::Style::Custom){line(StyleWho,0,6);line(StyleMeans,0,8);line(StyleWatch,0,12);}   // the whole story of a style: with every setting
    if(style==ad::Style::Custom){at(StyleReset,X0,y,std::min(W,320),th::sizes.button);y+=th::sizes.button+12;}
    at(StyleForAll,X0,y,W,th::sizes.checkRow);y+=th::sizes.checkRow;
    set(StyleForAllFx,styleForAll?L"On: friends need no settings of their own, and cannot choose differently in your game. Their saved settings stay.":L"Off: each friend's own settings apply, and options marked \"everyone\" work only between players who both turn them on.");
    line(StyleForAllFx,fw::on()?55:30,10);
    head(HMine);showCharacter();
    row(297,MyCharacter,W-col);y-=2;line(298,col,10);list(284,SuitColor,"suit_color");
    row(299,JoinerCargo,W-col);y-=2;line(281,col,10);row(282,TakeGear,W-col);y-=2;line(283,col,10);
    show(ShowCharacters,true);{int sh=optionH(ShowCharacters,W);place(ShowCharacters,X0,y,W,sh);y+=sh+8;}
    show(SelfCharacter,true);{int sh=optionH(SelfCharacter,W);place(SelfCharacter,X0,y,W,sh);y+=sh+8;}
    head(HVeteran);box(SkipBtCamera,"skip_bt_camera");box(HideTips,"hide_tips");box(SkipResults,"skip_results");box(SkipLoadingWait,"skip_loading_wait");box(SkipKnownScenes,"skip_known_scenes");box(SkipAllScenes,"skip_all_scenes");box(FewCargoLabels,"few_cargo_labels");box(NoCargoLabels,"no_cargo_labels");
    head(HKeys);at(KeysBox,X0,y,W,th::sizes.checkRow);y+=th::sizes.checkRow+8;
    if(showKeys){
        updateKeyNote();line(288,0,8);
        for(size_t n=0;n<common::ownkeys::Count;++n){row(OwnKeyName+int(n),OwnKeyList+int(n),160);y-=2;line(OwnKeyNote+int(n),col,8);}
        row(274,BoardKey,160);y-=2;line(276,col,8);row(275,HostileKey,160);y-=2;line(289,col,8);y+=6;
        at(KeysReset,X0,y,std::min(W,320),th::sizes.button);y+=th::sizes.button+12;EnableWindow(child(KeysReset),!groupChoices.ownKeys.empty());}
    y+=10;at(ShowAllBox,X0,y,W,th::sizes.checkRow);y+=th::sizes.checkRow+8;
    const bool edit=true;
    if(showAll){
        line(263,0,4);line(267,0,6);
        head(HStory);line(260,0,6);
        list(278,StoryFinish,"story_finish");list(293,StoryEarly,"story_early_finish");list(296,StoryLead,"story_lead");   // story cargo is always split in group play
        head(HCutscenes);
        list(269,CutsceneSkip,"cutscene_skip");list(279,CutsceneWatch,"cutscene_watch");
        if(groupChoices.cutsceneSkip!="each"){row(270,CutsceneVote,100);row(277,CutsceneWindow,100);}
        head(HTogether);box(QuickChatBox,"quick_chat");box(GroupRoster,"group_roster");box(Spectate,"spectate");box(GestureBox,"gestures");
        head(HHelping);box(GroupPullFree,"group_pull_free");box(GroupCarry,"group_carry");box(GroupLoad,"group_load");
        head(HSeeing);box(GroupMarkers,"group_markers");box(GroupBoard,"group_board");box(GroupScan,"group_scan");box(RiderPose,"rider_pose");
        head(HWorld);box(ParkedVehicles,"parked_vehicles");box(VehiclePush,"vehicle_push");box(GroupZiplines,"group_ziplines");box(GroupFootpaths,"group_footpaths");box(GroupWear,"group_wear");box(GroupVoidouts,"group_voidouts");
        head(HFights);box(EnemyAuth,"group_enemy_authority");box(StoryBosses,"group_bosses");box(FightsBox,"group_fights");box(GroupReplays,"group_replays");
        head(HNewTest);box(GroupSignals,"group_signals");box(GroupShout,"group_shout");box(GroupRescue,"group_rescue");box(LostCargoNotices,"lost_cargo_notices");box(GroupMaterials,"group_materials");box(GroupSigns,"group_signs");box(StoryPanel,"story_panel");box(CaseMarkers,"case_markers");box(StatusScreen,"status_screen");box(OverlayBox,"overlay");box(GroupMenuBox,"group_menu");box(GroupMenuNews,"group_menu_news");box(RuinedCargo,"replace_ruined_cargo");box(FinishMyself,"story_finish_myself");box(PeopleOnWay,"people_on_way");box(KeepOwnLook,"keep_own_look");box(StoryCatchUp,"story_catch_up");box(StoryOffer,"story_offer");
        head(HOthers);line(264,0,8);row(265,BodyDetail,100);row(266,BodyHide,100);
    }
    for(auto& t:StyleTiles)EnableWindow(child(t.first),edit);
    EnableWindow(child(StyleReset),edit);EnableWindow(child(StyleForAll),edit);
    for(auto& l:StyleLists)EnableWindow(child(l.first),edit);
    for(int id:{MyCharacter,ShowCharacters,SelfCharacter,JoinerCargo,TakeGear})EnableWindow(child(id),edit);
    for(auto& b:StyleSwitches)EnableWindow(child(b.first),edit);
    for(auto& e:ExtraControls)EnableWindow(child(e.first),edit);
    for(int id:std::initializer_list<int>{BodyDetail,BodyHide,CutsceneVote,CutsceneWindow,BoardKey,HostileKey})EnableWindow(child(id),edit);
}
void layoutAbout(int W){
    int y=0,half=(W-12)/2,third=(W-24)/3;
    place(HAbout,X0,y,W,26);y+=34;
    int h=wrapH(230,W);place(230,X0,y,W,h);y+=h+22;
    place(HUpdates,X0,y,W,26);y+=34;
    h=wrapH(UpdateNote,W);place(UpdateNote,X0,y,W,std::max(h,1));y+=h?h+8:0;
    place(UpdateCheck,X0,y,third,th::sizes.button);place(UpdateInstall,X0+third+12,y,third,th::sizes.primaryButton);place(UpdateSkip,X0+2*(third+12),y,third,th::sizes.button);y+=th::sizes.primaryButton+10;
    int oh=optionH(UpdateAuto,W);place(UpdateAuto,X0,y,W,oh);y+=oh+4;oh=optionH(UpdatePre,W);place(UpdatePre,X0,y,W,oh);y+=oh+22;
    place(HHelp,X0,y,W,26);y+=34;
    place(Guide,X0,y,half,th::sizes.button);place(Discord,X0+half+12,y,half,th::sizes.button);y+=th::sizes.button+10;
    place(WhatsNew,X0,y,half,th::sizes.button);place(Home,X0+half+12,y,half,th::sizes.button);y+=th::sizes.button+10;
    place(Diagnose,X0,y,half,th::sizes.button);place(Remove,X0+half+12,y,half,th::sizes.button);
    updateShow();ui::role(child(Remove),ui::Role::Danger);
    ui::tone(child(UpdateNote),th::toneOfStatus(utf8(text(child(UpdateNote)))));
    ui::role(child(UpdateInstall),ui::Role::Primary);
}
// While a page is laid out nothing is painted (controls are shown, hidden and moved one by one); drawPage shows the result.
void drawPage();
struct Quiet {
    bool on=IsWindowVisible(window)!=0;
    Quiet(){if(on)SendMessageW(window,WM_SETREDRAW,FALSE,0);}
    void end(){if(on)SendMessageW(window,WM_SETREDRAW,TRUE,0);on=false;}
    ~Quiet(){end();}
    Quiet(const Quiet&)=delete;Quiet& operator=(const Quiet&)=delete;
};
// The header, the tab strip, the help strip and the scroll bar, then the page.
void render(){
    if(!window||!tab)return;
    RECT rect;GetClientRect(window,&rect);logicalW=ui::lg(rect.right);logicalH=ui::lg(rect.bottom);
    int margin=th::sizes.margin;contentTop=th::sizes.header+margin/2+4+(selectedTab>=PageSettings?SubRow:0);
    viewportH=logicalH-contentTop-th::sizes.help;
    int W=logicalW-2*margin;
    Quiet quiet;
    SetWindowPos(child(Band),nullptr,0,0,rect.right,ui::px(th::sizes.header),SWP_NOZORDER|SWP_NOACTIVATE);
    int logoW=int(double(th::sizes.header-18)*ui::state().logoW/std::max<UINT>(1,ui::state().logoH));
    int tabX=margin+logoW+36;
    SetWindowPos(tab,nullptr,ui::px(tabX),ui::px(th::sizes.header-th::sizes.tab),rect.right-ui::px(tabX+margin),ui::px(th::sizes.tab),SWP_NOZORDER|SWP_NOACTIVATE);
    SetWindowPos(child(HelpLine),nullptr,ui::px(margin),rect.bottom-ui::px(th::sizes.help)+ui::px(10),rect.right-ui::px(2*margin),ui::px(th::sizes.help-14),SWP_NOZORDER|SWP_NOACTIVATE);
    SetWindowPos(child(HelpBack),nullptr,0,rect.bottom-ui::px(th::sizes.help),rect.right,ui::px(th::sizes.help),SWP_NOZORDER|SWP_NOACTIVATE);
    for(int page=0;page<Pages;++page)if(page!=selectedTab)for(auto c:controls[page])ShowWindow(c,SW_HIDE);
    for(auto c:controls[selectedTab])ShowWindow(c,SW_SHOW);   // last: a tile of SubPages is on several pages
    for(int pass=0;pass<2;++pass){
        contentBottom=0;
        switch(selectedTab){
        case PagePlay:layoutPlay(W);break;
        case PageSaves:layoutSaves(W);break;
        case PageChallenges:layoutChallenges(W);break;
        case PageJobs:layoutJobs(W);break;
        case PageSettings:layoutSettings(W);break;
        case PageGroup:layoutGroup(W);break;
        case PageAbout:layoutAbout(W);break;
        }
        {int x=X0;const int bottom=contentBottom;for(auto& [id,page]:SubPages)if(tabOf(page)==tabOf(selectedTab)&&selectedTab>=PageSettings){
            show(id,true);SendMessageW(child(id),BM_SETCHECK,page==selectedTab?BST_CHECKED:BST_UNCHECKED,0);place(id,x,-SubRow,180,40);x+=190;}contentBottom=bottom;}
        maxScroll=std::max(0,contentBottom+12-viewportH);
        int clamped=std::clamp(scrollY[selectedTab],0,maxScroll);
        if(clamped==scrollY[selectedTab])break;
        scrollY[selectedTab]=clamped;
    }
    auto bar=child(ScrollBar);
    SetWindowPos(bar,nullptr,rect.right-ui::px(margin/2+4),ui::px(contentTop),ui::px(th::sizes.scrollbar),ui::px(viewportH),SWP_NOZORDER|SWP_NOACTIVATE);
    ShowWindow(bar,maxScroll>0?SW_SHOW:SW_HIDE);
    SendMessageW(bar,ui::ScrollSet,WPARAM(contentBottom+12),MAKELPARAM(viewportH,scrollY[selectedTab]));
    quiet.end();
    if(!IsWindowVisible(window))return;
    RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN);drawPage();
}
// What the window itself paints under its controls: a hairline after each heading and above the help strip.
void paintRules(HDC dc){
    auto& p=ui::pal();RECT cl;GetClientRect(window,&cl);
    for(int id:headingIds){
        HWND c=child(id);if(!c||!IsWindowVisible(c))continue;
        RECT r;GetWindowRect(c,&r);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&r),2);
        int tw=ui::textWidth(text(c),ui::state().heading);RECT line{r.left+tw+ui::px(14),(r.top+r.bottom)/2,cl.right-ui::px(th::sizes.margin),(r.top+r.bottom)/2+std::max(1,ui::px(1))};
        if(line.right>line.left)ui::fill(dc,line,p.rule);
    }
}
RECT rectOf(HWND c){RECT r{};GetWindowRect(c,&r);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&r),2);return r;}
// Draws the page's area (under the header, above the help strip) with its controls in memory and shows it in one step.
void drawPage(){
    RECT view{0,std::max(rectOf(child(Band)).bottom,rectOf(tab).bottom),rectOf(child(ScrollBar)).left,std::min(rectOf(child(HelpBack)).top,rectOf(child(HelpLine)).top)};
    int w=view.right-view.left,h=view.bottom-view.top;
    if(w>0&&h>0){
        HDC target=GetDCEx(window,nullptr,DCX_CACHE),mem=CreateCompatibleDC(target);HBITMAP bmp=CreateCompatibleBitmap(target,view.right,view.bottom);auto old=SelectObject(mem,bmp);   // from the window's own corner (theme_win.h paintWindow)
        IntersectClipRect(mem,view.left,view.top,view.right,view.bottom);
        ui::fill(mem,view,ui::pal().bg);ui::paintFrames(window,mem);paintRules(mem);
        for(auto c:controls[selectedTab]){
            RECT r=rectOf(c),hit;if(!IsWindowVisible(c)||!IntersectRect(&hit,&r,&view))continue;
            int saved=SaveDC(mem);RECT cl;GetClientRect(c,&cl);POINT o{0,0};MapWindowPoints(c,window,&o,1);
            if(ui::className(c)==L"Edit")ui::fill(mem,r,ui::pal().card);   // above and below a field's text (editProc)
            bool list=ui::className(c)==L"ListBox";   // a list's own scroll bar is outside its client area
            if(list)SetViewportOrgEx(mem,r.left,r.top,nullptr);
            else{SetViewportOrgEx(mem,o.x,o.y,nullptr);IntersectClipRect(mem,0,0,cl.right,cl.bottom);}
            SendMessageW(c,WM_PRINT,reinterpret_cast<WPARAM>(mem),PRF_CLIENT|PRF_ERASEBKGND|(list?PRF_NONCLIENT:0));
            RestoreDC(mem,saved);
        }
        BitBlt(target,view.left,view.top,w,h,mem,view.left,view.top,SRCCOPY);
        SelectObject(mem,old);DeleteObject(bmp);DeleteDC(mem);ReleaseDC(window,target);
        RedrawWindow(window,&view,nullptr,RDW_VALIDATE|RDW_NOERASE|RDW_ALLCHILDREN);
    }
}
// Scrolls the page to `pos` logical pixels (the wheel, the scroll bar, the focus). The controls move without painting, the
// moved page is drawn in memory and shown in one step: moving and painting each control by itself, or the strip that comes
// into view after the rest, flickers.
void scrollTo(int pos){
    pos=std::clamp(pos,0,maxScroll);int before=scrollY[selectedTab];if(pos==before)return;
    scrollY[selectedTab]=pos;int dy=ui::px(before)-ui::px(pos);
    for(auto c:controls[selectedTab])if(ui::className(c)==L"ComboBox"&&SendMessageW(c,CB_GETDROPPEDSTATE,0,0))SendMessageW(c,CB_SHOWDROPDOWN,FALSE,0);   // an open list would stay behind
    HideCaret(nullptr);   // drawn over the old picture by inverting it
    if(auto d=BeginDeferWindowPos(int(controls[selectedTab].size()))){
        for(auto c:controls[selectedTab]){if(!d)break;RECT r=rectOf(c);d=DeferWindowPos(d,c,nullptr,r.left,r.top+dy,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW|SWP_NOCOPYBITS);}
        if(d)EndDeferWindowPos(d);
    }
    drawPage();
    ShowCaret(nullptr);
    SendMessageW(child(ScrollBar),ui::ScrollSet,WPARAM(contentBottom+12),MAKELPARAM(viewportH,pos));
    if(ringControl&&GetParent(ringControl)==window)padnav::drawRing(window,ringControl);
    UpdateWindow(child(ScrollBar));
}
// A control reached by Tab or the pad that is under the header or the help strip: scroll to show it.
void ensureVisible(HWND c){
    if(!c||GetParent(c)!=window||!IsWindowVisible(c)||maxScroll<=0)return;
    auto k=ui::className(c);if(k==L"SysTabControl32"||c==child(ScrollBar))return;
    RECT r;GetWindowRect(c,&r);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&r),2);
    int top=ui::lg(r.top)-contentTop+scrollY[selectedTab]-6,bottom=ui::lg(r.bottom)-contentTop+scrollY[selectedTab]+6;
    int pos=scrollY[selectedTab];
    if(top<pos)pos=top;else if(bottom>pos+viewportH)pos=bottom-viewportH;
    scrollTo(pos);
}
void copyInvite(){
    auto code=groupCode();char msg[1024];ci_message(utf8(player).c_str(),"OpenStrand","openstrand-mod.github.io/openstrand/join",code.c_str(),msg,sizeof(msg));
    auto value=wtext(msg);if(!OpenClipboard(window))throw std::runtime_error("Clipboard is busy. Try Copy invite again.");
    auto memory=GlobalAlloc(GMEM_MOVEABLE,(value.size()+1)*sizeof(wchar_t));if(!memory){CloseClipboard();throw std::runtime_error("Cannot allocate the invite clipboard.");}
    auto p=GlobalLock(memory);if(!p){GlobalFree(memory);CloseClipboard();throw std::runtime_error("Cannot write the invite clipboard.");}
    memcpy(p,value.c_str(),(value.size()+1)*sizeof(wchar_t));GlobalUnlock(memory);EmptyClipboard();if(!SetClipboardData(CF_UNICODETEXT,memory)){GlobalFree(memory);CloseClipboard();throw std::runtime_error("Cannot copy the invite. Try again.");}CloseClipboard();playStatus="Invite copied. Send it to your friend.";
}
void offerClipboard(){
    static DWORD lastClipboard=0;
    auto sequence=GetClipboardSequenceNumber();
    if(sequence==lastClipboard||updateDownloading||!OpenClipboard(window))return;   // while a new version is fetched: later
    lastClipboard=sequence;
    auto h=GetClipboardData(CF_UNICODETEXT);std::string value;
    if(h&&GlobalSize(h)<=CI_SCAN_MAX*2){auto p=static_cast<const wchar_t*>(GlobalLock(h));if(p){auto cap=GlobalSize(h)/sizeof(wchar_t);size_t n=0;while(n<cap&&p[n])++n;if(n<cap)value=utf8(std::wstring(p,n));GlobalUnlock(h);}}CloseClipboard();
    ci_invite invite{};char name[33],prompt[256];const char* prefix=GroupPrefix;   // a group invite (DSG-...)
    if(!ci_find_invite(value.data(),value.size(),prefix,&invite,name))return;
    if(launcher::reach::own(invite,groupSecret))return;   // the host's own, copied for a friend
    ci_clipboard_prompt(name,prompt,sizeof(prompt));
    if(say(window,wtext(prompt).c_str(),L"OpenStrand invite",MB_YESNO|MB_ICONQUESTION)==IDYES){char code[CI_CODE_MAX];ci_encode(&invite,prefix,code,sizeof(code));set(Paste,wtext(code));goStep(1);switchTab(PagePlay);}
}
// The short guide for somebody who has never done this: both sides, step by step. The long one is on the project's page.
constexpr const wchar_t* GuidePage=L"https://github.com/openstrand-mod/openstrand/blob/main/docs/players/first-time.md";
void firstGuide(){
    enum {Text=895,Page,Close};
    Popup pop;pop.command=[&](int id){if(id==Page){ShellExecuteW(window,L"open",GuidePage,nullptr,nullptr,SW_SHOWNORMAL);return;}pop.done=true;};
    runPopup(pop,L"Playing with friends, step by step",820,720,[&](HWND h){
        popupControl(h,Text,L"EDIT",wtext(crlf(launcher::firstGuideText())).c_str(),ES_READONLY|ES_MULTILINE|WS_VSCROLL,20,20,764,560);
        popupControl(h,Close,L"BUTTON",L"Close",BS_DEFPUSHBUTTON,20,596,374,44);popupControl(h,Page,L"BUTTON",L"More, on the web...",0,410,596,374,44);
        ui::role(GetDlgItem(h,Close),ui::Role::Primary);focusOn(GetDlgItem(h,Close));});
}
// The normal game with only the comfort switches. Explained once, before the first start: what it is, and that it is a modification all the same.
void startNormal(){
    requireStart();const auto on=launcher::comfortOf(groupChoices);
    if(!on.any())throw std::runtime_error("Turn on at least one switch first. Without one, start the game from "+std::string(storeName())+" as always.");
    if(!saved.normalTold&&!options.prepareOnly){
        if(say(window,(L"This starts the game as "+wtext(storeName())+L" does: your own saves and the game's own online service. OpenStrand adds only the switches you turned on, nothing of co-op.\n\n"
            L"They change nothing other players see. Even so, playing online with any modification may be against the terms of the game or its service. To play with nothing of OpenStrand, start the game from "+wtext(storeName())+L".\n\nStart now?").c_str(),L"The normal game",MB_YESNO|MB_ICONINFORMATION)!=IDYES)return;
        saved.normalTold=true;saveSettings();}
    options.game=gameFolder;launchComfort(options,on);normalRuns=!options.prepareOnly;normalSaid.clear();normalSeen.clear();
    playStatus=options.prepareOnly?"Configuration prepared; no game started.":std::string(storeName())+" starts the normal game. On: "+mod::comfort::words(on)+".";
}
void primary(){
    if(choice==0)startGroup();
    else if(choice==3)joinPublic();
    else if(choice==4)startNormal();
    else if(choice==2){requireStart();ownStoryForStart();std::string first;if(!settleFirst(first)){playStatus=first;render();return;}auto s=chosenSession();s.secret=random32();options.game=gameFolder;launchGame(options,s);watchStart();playStatus=options.prepareOnly?"Configuration prepared; no game started.":std::string(storeName())+" launch requested using separate co-op saves.";}
    else {
        auto paste=utf8(text(child(Paste)));
        if(auto job=pl::jobLink(paste);!job.empty()){openJobId=job;openJobName.clear();set(Paste,L"");goStep(3);render();return;}   // a job of the main server
        if(paste.empty())throw std::runtime_error("Paste the group invite your friend sent you first (it starts with DSG-), or their openstrand:// link.");
        cr_result r{};bool group=false;int kind=recognise(paste,r,group);
        if(kind==CR_ERROR){char b[256];throw std::runtime_error(ci_error_text(r.error,r.other,b,sizeof(b)));}
        if(group&&(kind==CR_INVITE||kind==CR_LINK)){launcher::reach::addTyped(r.invite,paste);joinGroup(r.invite);render();return;}   // the server is the meeting place
        throw std::runtime_error(kind==CR_INVITE||kind==CR_LINK?"This is an invite to the two-player connection, which is retired. Ask your friend to choose Host a game and send you the group invite (it starts with DSG-).":"Paste a group invite (it starts with DSG-) or an openstrand:// link. Addresses and the earlier two-player invites no longer join a game.");
    }
    render();
}
// Updates (update.h, update_win.h, ../docs/reference/features/auto-updates.md): one request a day to the release page
// (and About's button), an offer the player accepts or not, a download checked against the release's SHA-256, then
// the new Setup is started and this launcher closes. Never while a game runs; quiet when the PC is offline.
bool gameBusy(){try{return gameRunning({},true);}catch(const std::exception& e){launcher::logSwallow("looking for the game (counted as running)",e);return true;}}   // an unreadable process list counts as busy
void updateShow(){
    set(UpdateNote,wtext(updateNote));
    bool idle=!updateJob.busy();
    EnableWindow(child(UpdateCheck),idle);
    EnableWindow(child(UpdateInstall),idle&&updateOffer);EnableWindow(child(UpdateSkip),idle&&updateOffer);
    set(UpdateInstall,updateOffer?wtext("Download and install "+updateOffer->tag):L"Download and install");
}
void startUpdateCheck(bool manual){
    if(updateJob.busy())return;
    updateManual=manual;updateDownloading=false;if(manual)updateNote="Checking the release page...";
    auto settings=updateSettings;auto now=int64_t(std::time(nullptr));
    updateJob.start([settings,now,manual]{updateSeen=update::check(update::winhttpFetch,COOP_VERSION,settings,now,manual);});
    updateShow();
}
void startUpdateDownload(bool confirmed){
    if(!updateOffer||updateJob.busy())return;
    auto why=update::blocked(gameBusy());
    if(!why.empty()){say(window,wtext(why).c_str(),L"OpenStrand update",MB_OK|MB_ICONINFORMATION);return;}
    auto release=*updateOffer;
    if(!confirmed&&say(window,wtext("Download OpenStrand "+release.tag+" and run its Setup?\n\nThe download is checked before it runs. This launcher closes when Setup starts; choose Update there. Your co-op saves and settings are kept.").c_str(),L"OpenStrand update",MB_YESNO|MB_ICONQUESTION)!=IDYES)return;
    updateDownloading=true;updateNote="Downloading "+release.tag+"...";
    updateJob.start([release]{updateGot=update::download(update::winhttpFetch,release);});
    updateShow();
}
void finishUpdateDownload(){
    auto fail=[&](const std::string& why){updateNote=why;diagnostic.Line("update: "+why);updateShow();say(window,wtext(why).c_str(),L"OpenStrand update",MB_OK|MB_ICONWARNING);};
    if(!updateGot.ok||!updateOffer){fail(updateGot.message.empty()?"The download did not finish.":updateGot.message);return;}
    auto why=update::blocked(gameBusy());   // the game may have started during the download
    if(!why.empty()){fail(why+" The download is discarded; choose Download and install again afterwards.");return;}
    auto dir=options.data/"update";
    fs::path file;
    try {file=update::stageSetup(dir,*updateOffer,updateGot,atomicWrite,fileHash);}
    catch(const std::exception& e){fail(e.what());return;}
    auto r=reinterpret_cast<INT_PTR>(ShellExecuteW(window,L"open",file.c_str(),nullptr,dir.c_str(),SW_SHOWNORMAL));
    if(r<=32){fail("Windows could not start the new Setup. It is saved in "+dir.string()+".");return;}
    diagnostic.Line("update: started Setup of "+updateOffer->tag);
    PostMessageW(window,WM_CLOSE,0,0);
}
void updateTick(){
    if(!updateJob.finished())return;
    updateJob.collect();
    if(updateDownloading){updateDownloading=false;finishUpdateDownload();return;}
    auto o=updateSeen;
    if(o.asked){updateSettings.last=int64_t(std::time(nullptr));writeSettings();}
    using S=update::State;
    updateOffer.reset();updateNote.clear();
    if(o.state==S::Available||o.state==S::Skipped)updateOffer=o.release;
    if(o.state==S::Skipped)updateNote=o.message+" You chose to skip it; Download and install still works.";
    else if(o.state==S::Available||o.state==S::Current||o.state==S::Failed)updateNote=o.message;
    else if(o.state==S::Offline&&updateManual)updateNote=o.message+" Check your internet connection.";
    diagnostic.Line("update check: "+(updateNote.empty()?std::string("nothing to report"):updateNote));
    updateShow();
    if(o.state==S::Available&&!updateManual&&!gameBusy()&&say(window,wtext("OpenStrand "+o.release.tag+" is available (this is "+COOP_VERSION+").\n\nDownload it now and run its Setup? The download is checked before it runs. Choose No to decide later: About has the button.").c_str(),L"OpenStrand update",MB_YESNO|MB_ICONQUESTION)==IDYES)
        startUpdateDownload(true);
}
// ---- Controller (padnav.h). A timer polls the pad while one of this launcher's windows is in front; the core decides
// what a button does, the code below carries it out. Not tried on a Steam Deck (docs/reference/features/launcher-controller.md).
padnav::XInputReader padReader;padnav::Mapper padMapper;
HWND padFront=nullptr,padCombo=nullptr;int padComboBefore=-1;
padnav::Osk* oskOpen=nullptr;std::function<void()> oskUpdate;   // the on-screen keyboard being shown
void setRing(HWND c){auto old=ringControl;ringControl=c;padnav::redrawRing(old);padnav::redrawRing(c);}
std::string clipboardUtf8(){
    std::string value;if(!OpenClipboard(window))return value;
    auto h=GetClipboardData(CF_UNICODETEXT);
    if(h&&GlobalSize(h)<=(1u<<20)){auto p=static_cast<const wchar_t*>(GlobalLock(h));if(p){auto cap=GlobalSize(h)/sizeof(wchar_t);size_t n=0;while(n<cap&&p[n])++n;if(n<cap)value=utf8(std::wstring(p,n));GlobalUnlock(h);}}
    CloseClipboard();return value;
}
// Types into a text field with the on-screen keyboard: a popup whose keys are buttons, so the pad moves over them like
// over any control (X erases, Y types a space, LB is Shift, Start is Done, B cancels). Done writes the field.
void typeWithPad(HWND field){
    bool numeric=(GetWindowLongPtrW(field,GWL_STYLE)&ES_NUMBER)!=0;
    padnav::Osk osk(utf8(text(field)),size_t(SendMessageW(field,EM_GETLIMITTEXT,0,0)),numeric);
    std::vector<padnav::Key> keys;std::vector<HWND> buttons;HWND shown=nullptr;
    auto refresh=[&]{
        keys.clear();for(auto& r:osk.layout())for(auto& k:r)keys.push_back(k);
        for(size_t i=0;i<keys.size()&&i<buttons.size();++i)SetWindowTextW(buttons[i],wtext(keys[i].label).c_str());
        auto s=wtext(osk.text());if(s.size()>56)s=L"..."+s.substr(s.size()-56);SetWindowTextW(shown,(s+L"_").c_str());};
    Popup p;
    p.command=[&](int id){int i=id-700;if(i>=0&&size_t(i)<keys.size()){osk.press(keys[size_t(i)],clipboardUtf8());refresh();if(osk.done()||osk.cancelled())p.done=true;}};
    struct Restore {padnav::Osk* o;std::function<void()> u;~Restore(){oskOpen=o;oskUpdate=u;}} restore{oskOpen,oskUpdate};
    oskOpen=&osk;oskUpdate=refresh;
    size_t rows=osk.layout().size();
    runPopup(p,L"Type with the controller",690,int(56+rows*52+60),[&](HWND h){
        shown=popupControl(h,720,L"STATIC",L"",SS_LEFTNOWORDWRAP,20,14,640,30);
        int y=56;size_t index=0;
        for(auto& r:osk.layout()){
            int n=int(r.size()),gap=6,w=(640-(n-1)*gap)/n;
            for(int k=0;k<n;++k){buttons.push_back(popupControl(h,700+int(index),L"BUTTON",wtext(r[size_t(k)].label).c_str(),BS_PUSHBUTTON,20+k*(w+gap),y,w,44));++index;}
            y+=52;}
        refresh();focusOn(buttons[buttons.size()>10&&!numeric?10:0]);});
    if(osk.done()&&!osk.cancelled())SetWindowTextW(field,wtext(GetDlgCtrlID(field)==Name?unicode::cut(osk.text(),32):osk.text()).c_str());   // a name has 32 bytes; the field's own EN_CHANGE does the rest
}
void padFocus(HWND scope,HWND c){
    focusOn(c);padnav::showFocusRectangles(scope);setRing(c);
    if(padnav::className(c)==L"Edit"&&!(GetWindowLongPtrW(c,GWL_STYLE)&(ES_MULTILINE|ES_READONLY)))SendMessageW(c,EM_SETSEL,0,-1);
}
// A control the pad was on is usable again (the list was being read and Refresh was off): the focus goes back to it.
void padRestoreFocus(){
    if(!ringControl||popup||GetFocus()||GetParent(ringControl)!=window||!IsWindowVisible(ringControl)||!IsWindowEnabled(ringControl)||GetForegroundWindow()!=window)return;
    padFocus(window,ringControl);
}
void padFocusPage(){
    std::vector<HWND> controls;std::vector<padnav::Rect> rects;padnav::focusables(window,controls,rects);
    if(selectedTab==PagePlay&&IsWindowVisible(child(Primary))&&IsWindowEnabled(child(Primary))){padFocus(window,child(Primary));return;}
    if(selectedTab==PagePlay&&atHome){padFocus(window,child(ModeCards[size_t(std::clamp(choice,0,4))]));return;}
    int i=padnav::firstFocus(rects);if(i>=0)padFocus(window,controls[size_t(i)]);
}
void padNotify(HWND list,UINT code){SendMessageW(GetParent(list),WM_COMMAND,MAKEWPARAM(GetDlgCtrlID(list),code),reinterpret_cast<LPARAM>(list));}
void padAct(padnav::Scene scene,HWND scope,padnav::Intent intent){
    using namespace padnav;using K=Action::Kind;
    if(scene==Scene::Dialog){   // a message box: its buttons through the system's own dialog navigation
        Action a=decide(scene,Widget::Button,Edge{},intent,selectedTab);
        if(a.kind==K::Focus){showFocusRectangles(scope);SendMessageW(scope,WM_NEXTDLGCTL,a.direction==Intent::Left||a.direction==Intent::Up?1:0,0);}
        else if(a.kind==K::Click){HWND f=GetFocus();if(f&&GetParent(f)==scope&&className(f)==L"Button")SendMessageW(f,BM_CLICK,0,0);else if(HWND ok=GetDlgItem(scope,IDOK))SendMessageW(ok,BM_CLICK,0,0);}
        else if(a.kind==K::Close){for(int id:{IDCANCEL,IDNO,IDOK}){HWND b=GetDlgItem(scope,id);if(b&&IsWindowEnabled(b)){SendMessageW(b,BM_CLICK,0,0);break;}}}
        return;}
    std::vector<HWND> controls;std::vector<Rect> rects;focusables(scope,controls,rects);
    HWND f=GetFocus();int cur=-1;for(size_t i=0;i<controls.size();++i)if(controls[i]==f)cur=int(i);
    Edge edge;Widget w=cur>=0?classify(f,edge):Widget::Button;
    if(w==Widget::List&&(GetDlgCtrlID(f)==PubRows))w=Widget::JoinList;   // A joins the entry
    Action a=decide(scene,w,edge,intent,selectedTab);
    bool needsControl=a.kind==K::Focus||a.kind==K::Click||a.kind==K::TypeInto||a.kind==K::ListUp||a.kind==K::ListDown||a.kind==K::ListChoose||
        a.kind==K::ScrollUp||a.kind==K::ScrollDown||a.kind==K::ComboPrev||a.kind==K::ComboNext||a.kind==K::ComboOpen;
    if(needsControl&&cur<0){   // the focus is somewhere a pad cannot use (or nowhere): this press only shows where it starts
        if(scene==Scene::Main&&ringControl&&GetParent(ringControl)==scope&&IsWindowVisible(ringControl)&&!IsWindowEnabled(ringControl)){   // it was switched off under the pad (a job running): the nearest one
            RECT r;GetWindowRect(ringControl,&r);int i=focusAfterLoss(rects,{r.left,r.top,r.right,r.bottom});if(i>=0){padFocus(scope,controls[size_t(i)]);return;}}
        if(scene==Scene::Main)padFocusPage();else{int i=firstFocus(rects);if(i>=0)padFocus(scope,controls[size_t(i)]);}
        return;}
    switch(a.kind){
    case K::None:break;
    case K::Focus:{int next=moveFocus(rects,cur,a.direction);if(next>=0&&next!=cur)padFocus(scope,controls[size_t(next)]);else{showFocusRectangles(scope);setRing(f);}break;}
    case K::Click:SendMessageW(f,BM_CLICK,0,0);break;
    case K::TypeInto:typeWithPad(f);setRing(f);break;
    case K::ListUp:case K::ListDown:{
        int sel=int(SendMessageW(f,LB_GETCURSEL,0,0)),n=int(SendMessageW(f,LB_GETCOUNT,0,0));
        int to=std::clamp(sel+(a.kind==K::ListUp?-1:1),0,n-1);
        if(n>0&&to!=sel){SendMessageW(f,LB_SETCURSEL,to,0);padNotify(f,LBN_SELCHANGE);}
        break;}
    case K::ListChoose:SendMessageW(child(Primary),BM_CLICK,0,0);break;   // only a JoinList chooses: the Play page's main button is "Join ..." for it
    case K::ScrollUp:SendMessageW(f,EM_SCROLL,SB_LINEUP,0);break;
    case K::ScrollDown:SendMessageW(f,EM_SCROLL,SB_LINEDOWN,0);break;
    case K::ComboPrev:case K::ComboNext:{
        int sel=int(SendMessageW(f,CB_GETCURSEL,0,0)),n=int(SendMessageW(f,CB_GETCOUNT,0,0));
        int to=std::clamp(sel+(a.kind==K::ComboPrev?-1:1),0,n-1);
        if(n>0&&to!=sel){SendMessageW(f,CB_SETCURSEL,to,0);padNotify(f,CBN_SELCHANGE);}
        break;}
    case K::ComboOpen:padCombo=f;padComboBefore=int(SendMessageW(f,CB_GETCURSEL,0,0));SendMessageW(f,CB_SHOWDROPDOWN,TRUE,0);break;
    case K::ComboKeyUp:case K::ComboKeyDown:{
        int sel=int(SendMessageW(f,CB_GETCURSEL,0,0)),n=int(SendMessageW(f,CB_GETCOUNT,0,0));
        if(n>0)SendMessageW(f,CB_SETCURSEL,std::clamp(sel+(a.kind==K::ComboKeyUp?-1:1),0,n-1),0);   // chosen when A closes the list
        break;}
    case K::ComboAccept:{
        int sel=int(SendMessageW(f,CB_GETCURSEL,0,0));SendMessageW(f,CB_SHOWDROPDOWN,FALSE,0);
        if(padCombo!=f||sel!=padComboBefore)padNotify(f,CBN_SELCHANGE);
        break;}
    case K::ComboCancel:if(padCombo==f&&padComboBefore>=0)SendMessageW(f,CB_SETCURSEL,padComboBefore,0);SendMessageW(f,CB_SHOWDROPDOWN,FALSE,0);break;
    case K::Close:if(popup){popup->result=0;popup->done=true;}break;
    case K::ShowPlay:goHome();switchTab(PagePlay);padFocusPage();break;
    case K::Page:switchTab(pageStep(selectedTab,a.delta,Pages));padFocusPage();break;
    case K::PressPlay:SendMessageW(child(atHome?ModeCards[size_t(std::clamp(choice,0,4))]:int(Primary)),BM_CLICK,0,0);if(ringControl&&!IsWindowVisible(ringControl))padFocusPage();break;
    case K::KeyErase:if(oskOpen){oskOpen->backspace();oskUpdate();}break;
    case K::KeySpace:if(oskOpen){oskOpen->space();oskUpdate();}break;
    case K::KeyShift:if(oskOpen){oskOpen->toggleShift();oskUpdate();}break;
    case K::KeyDone:if(oskOpen&&popup){oskOpen->accept();popup->done=true;}break;
    }
}
// Every 33 ms. Only while a window of this launcher is in front (so a game in front never feels the pad), and what
// is held when one comes to the front is ignored until let go (the mapper's reset).
void padPoll(){
    HWND front=GetForegroundWindow();DWORD pid=0;if(front)GetWindowThreadProcessId(front,&pid);
    if(!front||pid!=GetCurrentProcessId()){padFront=nullptr;return;}
    padnav::Scene scene;
    if(popup&&front==popup->h)scene=oskOpen?padnav::Scene::Keyboard:padnav::Scene::Popup;
    else if(!popup&&front==window)scene=padnav::Scene::Main;
    else if(padnav::className(front)==L"#32770")scene=padnav::Scene::Dialog;
    else{padFront=nullptr;return;}   // something else of ours (a file chooser): left to the mouse and keyboard
    if(front!=padFront){padMapper.reset();padFront=front;}
    DWORD now=GetTickCount();
    for(auto intent:padMapper.poll(now,padReader.read(now)))padAct(scene,front,intent);
}
// The game's link-state.txt (core/netstats.h), read while the game runs; stale or missing means nothing to say.
void linkTick(){
    static DWORD last=0;auto now=GetTickCount();if(now-last<3000)return;last=now;
    std::string note;
    try{
        if(gameWasUp){
            std::ifstream f(options.data/"redirect-data"/"mod"/ds::netstats::LinkFile,std::ios::binary);
            std::string text((std::istreambuf_iterator<char>(f)),{});ds::netstats::LinkState st;
            if(f&&text.size()<512&&ds::netstats::parseLinkState(text,st))note=ds::netstats::launcherNote(st,int64_t(std::time(nullptr)));}
    }catch(const std::exception& e){launcher::logSwallow("reading the link state",e);}
    linkLine=note;
}
void steamLinkTick(){
    static DWORD at=0;if(GetTickCount()-at<1000)return;
    static DWORD mended=0;
    if(gameWasUp&&haveStrand&&GetTickCount()-mended>15000){   // the way broke while the game runs: open it again
        const bool host=strandSession.group==Group::Host&&steamForFriends()&&!hostLink.running(),guest=strandSession.steam&&!friendLink.running();
        if(host||guest){mended=GetTickCount();diagnostic.Line("steam link: it had ended while the game runs; opened again");if(host)openHostLink(strandSession,false);
            if(guest&&TryAcquireSRWLockExclusive(&friendLinkLock)){friendLink.again();ReleaseSRWLockExclusive(&friendLinkLock);}}}
    at=GetTickCount();if(const auto now=hostLinkLine();now!=hostLinkSaid){hostLinkSaid=now;diagnostic.Line("steam link: "+(now.empty()?std::string("quiet"):now));lastState.clear();render();}}
void timer(){
    updateTick();
    linkTick();
    publicTick();mainTick();
    portTick();steamLinkTick();menuWishTick();
    watchGame();shareTick();
    if(voiceWorker.running()&&!gameFolder.empty()){
        bool up=false;try{up=gameRunning(gameFolder);}catch(const std::exception& e){launcher::logSwallow("looking for the game",e);}
        if(up)voiceSawGame=true;
        else if(voiceSawGame)stopVoice();
    }
    std::string state=saveNote+playStatus+voiceWorker.statusText()+playLine+share.line+linkLine+startWatch.says();
    if(state!=lastState){diagnostic.Line("STATE "+state);lastState=state;render();}
}
// --ui-preview NAME (a test copy only, --dev-direct): opens one of the pop-ups over the window with no server behind it, so
// its look can be photographed (the server's answers are then errors, which show the error colours too). NAME: choices,
// strand, who, import, owner, keyboard, crash.
void preview(const std::string& name){
    if(name.rfind("help:",0)==0){   // the help strip as it reads for one control (by its identifier), without a pointer or focus
        for(auto& kv:controlNames)if(kv.second==name.substr(5))for(int page=0;page<Pages;++page)for(auto c:controls[page])if(GetDlgCtrlID(c)==kv.first){
            switchTab(page);helpTexts[page]=wtext(launcher::optiontext::helpLine(kv.second));render();return;}
        return;}
    if(name=="guide"){goHome();render();firstGuide();return;}
    if(name=="firstsave"){goStep(0);render();askFirst();return;}
    if(name=="friendready"){goStep(1);render();strand::Policy p;p.settings.push_back({"story_save","on","on",""});joinScreen(p);return;}
    if(name=="about"){switchTab(PageAbout);return;}
    if(name=="keys"||name=="keys2"){   // the co-op keys, two of them moved: one to a key of the game's, one to where another was
        groupChoices.ownKeys="ping=G,like=O,players=L,tools=F8";groupChoices.jobBoardKey='G';useOwnKeys();switchTab(PageGroup);showKeys=true;SendMessageW(child(KeysBox),BM_SETCHECK,BST_CHECKED,0);showKeyLists();render();
        RECT r{};GetWindowRect(child(HKeys),&r);MapWindowPoints(nullptr,window,reinterpret_cast<POINT*>(&r),2);scrollTo(ui::lg(r.top)-contentTop+scrollY[selectedTab]-8+(name=="keys2"?viewportH-60:0));return;}
    if(name=="elsewhere"){goStep(0);render();showElsewhere();return;}
    if(name=="joinfail"){goStep(1);render();ci_route home{};home.kind=CI_LAN;home.ip[0]=192;home.ip[1]=168;home.ip[3]=20;say(window,wtext(launcher::reach::noAnswer({home},{0x0a000005})).c_str(),L"OpenStrand - try again",MB_OK|MB_ICONERROR);return;}
    if(name=="join"||name=="public"){
        goStep(name=="join"?1:3);otherServers=name=="public";
        if(name=="join")set(Paste,L"DSG-");
        else{for(auto row:{L"Anna's game | 1/8 | 4 ms",L"Tailscale host | 2/4 | 23 ms | different version 0.1.0",L"Invite-only host | full | 4/4 | 6 ms"})SendMessageW(child(PubRows),LB_ADDSTRING,0,reinterpret_cast<LPARAM>(row));
            SendMessageW(child(PubRows),LB_SETCURSEL,0,0);set(PubAddr,L"directory.example.org");set(PubNote,L"Could not reach the directory.");}
        render();return;}
    if(name=="host-shared"||name=="host-own"){   // the Play page's host question, in each state
        goStep(0);hostSet.story=name=="host-shared"?pf::Story::Shared:pf::Story::Own;
        if(name=="host-shared"){share.line="Shared story: your newest save is on the server (Order In Progress: No. 12 \"Delivery\" - 12:05:09, 2026-12-01 10:30).";}
        render();return;}
    if(name=="playing"){gameWasUp=true;choice=0;atHome=false;return;}   // while the game runs
    if(name=="news"){newsDue=true;render();return;}
    if(name=="whatsnew"){whatIsNew();return;}
    if(name=="language"){chooseLanguage();return;}
    if(name=="crash"){crashCard.show=true;crashCard.newestMs=1;crashCard.text=cc::decide(cc::Evidence{1796825040000LL,"the game's crash report (error.txt)"},0,1796825040000LL,false,0).text;render();return;}   // the card after a game crash
    if(name=="solo"||name=="normal"){goStep(name=="solo"?2:4);render();return;}
    if(name=="online"||name=="joblink"){goStep(3);if(name=="joblink")openJobId="abcdef012345";render();return;}
    if(name=="jobs-full"){   // a list and a chosen job, as on a server that has some
        switchTab(PageJobs);jobs::Listed a,b,c;a.title="Ridge run";a.author="Ann";a.modes="race";a.likes=12;a.summary="Nobody in the way | on foot only";b.title="Hold the hill";b.author="Bea";b.modes="convoy, race";b.likes=3;b.summary="Enemies";c.title="Titan at the crossing";c.author="Porter 7";c.modes="convoy";c.likes=1;c.summary="A boss";
        jobRows={a,b,c};showJobRows();jobs::Detail d;d.job.name="Hold the hill";d.job.author=mod::jobs::Author{};d.job.author->name="Bea";d.job.text="Two sides, one hill, five minutes.";d.job.modes={mod::jobs::Mode::Race,mod::jobs::Mode::Coop};d.job.teamMin=1;d.job.teamMax=8;
        jobDetail=d;jobRules.actions=mod::jobs::Tier::Boss;jobFromServer=jobConnected=true;showJobDetail();render();return;}
    if(name=="challenges"||name=="jobs"||name=="about"||name=="saves"){switchTab(name=="jobs"?PageJobs:name=="about"?PageAbout:name=="saves"?PageSaves:PageChallenges);return;}
    if(name=="settings"){switchTab(PageSettings);return;}
    if(name=="group"){switchTab(PageGroup);return;}
    if(name=="playthroughs"||name=="playthroughs-shared"){playthroughsView();return;}
    if(name=="ask"||name=="warn"){   // the question with both saves shown (no server)
        pf::Plan plan;plan.act=name=="warn"?pf::Plan::Warn:pf::Plan::Ask;plan.serverStory=true;
        plan.decision.mine={true,"Order In Progress: No. 20 \"Delivery\" - 28:51:39","Capital Knot City",28*3600+51*60+39,1795000000};
        plan.decision.host={true,"Order In Progress: No. 12 \"Delivery\" - 12:05:09","",12*3600+5*60+9,1796100000};
        plan.decision.reason=name=="warn"?"Your own save is further ahead than the host's. Taking the host's save would replace it (it would stay in the history).":"The host's save and yours cannot be compared. Which one do you start from?";
        askJoin(plan,"Server 3fa9c2");return;}
    if(name=="catch-up"||name=="catch-up-moved"){   // the question of the group's story save (no server)
        gf::State st;st.epoch=2;gf::Meta m;m.name="Anna";m.title="Order In Progress: No. 25 \"Delivery\" - 31:20:11";st.save=m;gf::Decision d;d.name="Anna";
        if(name=="catch-up"){d.next=gf::Next::CatchUp;d.gained={160,170};}else{d.next=gf::Next::Moved;d.gained={170};d.lost={160};d.sure=false;}
        pt::Summary mine;mine.known=true;mine.title="Order In Progress: No. 23 \"Delivery\" - 28:51:39";own::Before b;b.save="x";b.gear=own::Gear{};auto things=json::Value::array();for(int i=0;i<34;++i)things.push(json::Value::object());b.gear->items=things;askGroup(gf::question(d,st,mine,own::words(b,groupChoices.takeGear)));return;}
    if(name=="story-split"){askSplit(sampleSplit());return;}   // the owner's question at the start
    if(name=="away"){pt::Summary mine;mine.known=true;mine.title="Order In Progress: No. 23 \"Delivery\" - 28:51:39";askGroup(gf::awayQuestion("Anna's group",mine,true,true));return;}   // the group's server does not answer
    if(name=="spoof"){askSpoof("Anna's server","Anna's server");return;}
    if(name=="blocked"){store.reset();pt::Config c;c.data=options.data;c.store=[]{return saveStore();};c.gameRunning=[]{return false;};store=std::make_unique<pt::Store>(std::move(c));
        atomicWrite(options.data/"playthroughs"/"index.json","{not json");store->open();refreshPlayLine();playthroughsView();return;}
    Session s=chosenSession();s.group=Group::Host;s.secret=424242;s.ownerKey=world::identity::hex(keys.pub);strandSession=s;haveStrand=true;render();
    auto t=targetOf(s);auto send=strand::transport(t);
    if(name=="choices"){strand::Policy rules;strand::Choices c;choicesScreen(rules,"Your account has no objects on this server yet.",c,L"Join with these choices");}
    else if(name=="strand")strandView();
    else if(name=="who")friendsView(t,send);
    else if(name=="import")importView(t,send);
    else if(name=="owner"||name=="owner-rules"||name=="owner-reports"||name=="owner-story"){ownerOpensOnStory=name=="owner-story";ownerOpensOnRules=name=="owner-rules";ownerOpensOnReports=name=="owner-reports";ownerView();}
    else if(name=="keyboard")typeWithPad(child(Name));
}
// The window's DPI: per monitor (the manifest asks for it), OPENSTRAND_UI_DPI for a test copy (to look at 150 %), else the system's.
int windowDpi(HWND h){
    if(options.direct){wchar_t v[16]={};if(GetEnvironmentVariableW(L"OPENSTRAND_UI_DPI",v,16)&&v[0]){int d=_wtoi(v);if(d>=48&&d<=960)return d;}}
    static auto get=reinterpret_cast<UINT(WINAPI*)(HWND)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"GetDpiForWindow")));
    if(get&&h){UINT d=get(h);if(d)return int(d);}
    HDC dc=GetDC(nullptr);int d=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);return th::sanitiseDpi(d);
}
// Fonts, item heights and margins after the DPI (or the high-contrast setting) changed.
void restyle(){
    auto& st=ui::state();
    for(HWND c=GetWindow(window,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT)){
        auto k=ui::className(c);
        if(k==L"OpenStrandBand"||k==L"OpenStrandScroll")continue;
        SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(ui::fontOf(ui::kindOf(c))),TRUE);
        if(k==L"Edit")SendMessageW(c,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,MAKELPARAM(ui::px(8),ui::px(8)));
        if(k==L"ListBox")SendMessageW(c,LB_SETITEMHEIGHT,0,ui::px(th::sizes.listRow));
        if(k==L"ComboBox")SendMessageW(c,CB_SETITEMHEIGHT,0,ui::px(th::sizes.listRow));
        if(k==L"SysTabControl32")SendMessageW(c,TCM_SETPADDING,0,MAKELPARAM(ui::px(18),ui::px(8)));
    }
    padnav::ringWidth=ui::px(th::sizes.focusRing);padnav::ringGap=ui::px(4);padnav::ringColour=ui::cr(st.pal.accent);
}
void applyDpi(int dpi,const RECT* suggested){
    ui::state().dpi=th::sanitiseDpi(dpi);ui::loadFonts();restyle();
    if(suggested)SetWindowPos(window,nullptr,suggested->left,suggested->top,suggested->right-suggested->left,suggested->bottom-suggested->top,SWP_NOZORDER|SWP_NOACTIVATE);
    render();InvalidateRect(window,nullptr,TRUE);
}
// High contrast turned on or off, or the colours changed: the palette, the brushes and the title bar again.
void applyTheme(){ui::loadPalette();ui::titleBar(window);restyle();render();RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);}
// The control that had the focus when the last message was handled: a frame around a field changes when the focus moves.
HWND lastFocus=nullptr;
void focusMoved(){
    HWND f=GetFocus();if(f==lastFocus)return;
    for(HWND c:{lastFocus,f})if(c&&IsWindow(c)&&GetParent(c)==window&&ui::isField(ui::className(c))){RECT r=ui::frameRect(c);InvalidateRect(window,&r,FALSE);}
    lastFocus=f;ensureVisible(f);
}
// The help strip (options_text.h): what the control under the mouse does while the mouse moves over it, otherwise what
// the control with the focus does, so the keyboard and the controller read it too. There is one strip; setHelpText shows the text.
POINT helpMouse{-1,-1};DWORD helpMoved=0;
HWND windowControl(HWND h){for(;h;h=GetParent(h))if(GetParent(h)==window)return h;return nullptr;}
std::string helpOf(HWND c){auto it=c?controlNames.find(GetDlgCtrlID(c)):controlNames.end();return it==controlNames.end()?std::string():launcher::optiontext::helpLine(it->second);}
void updateHelp(){
    if(!window||!child(HelpLine)||popup)return;
    POINT p{};GetCursorPos(&p);if(p.x!=helpMouse.x||p.y!=helpMouse.y){helpMouse=p;helpMoved=GetTickCount();}
    std::string line;
    if(GetTickCount()-helpMoved<4000){auto under=windowControl(WindowFromPoint(p));if(under&&IsWindowVisible(under))line=helpOf(under);}
    if(line.empty())line=helpOf(windowControl(GetFocus()));
    setHelpText(line.empty()?helpTexts[selectedTab]:wtext(line));
}
LRESULT CALLBACK procedure(HWND h,UINT msg,WPARAM wp,LPARAM lp){
    try {
        {LRESULT out=0;if(ui::handle(h,msg,wp,lp,out))return out;}
        if(msg==WM_SIZE){if(wp!=SIZE_MINIMIZED)render();return 0;}
        if(msg==WM_GETMINMAXINFO){
            if(fw::on()||fw::window())return 0;
            auto p=reinterpret_cast<MINMAXINFO*>(lp);RECT nc{0,0,ui::px(th::MinWindowWidth),ui::px(th::MinWindowHeight)};
            AdjustWindowRectEx(&nc,GetWindowLongW(h,GWL_STYLE),FALSE,GetWindowLongW(h,GWL_EXSTYLE));
            p->ptMinTrackSize={nc.right-nc.left,nc.bottom-nc.top};return 0;}
        if(msg==WM_APP+3){preview(uiPreview);return 0;}
        if(msg==WM_DPICHANGED){RECT* r=reinterpret_cast<RECT*>(lp);applyDpi(LOWORD(wp),r);return 0;}
        if(msg==WM_SETTINGCHANGE||msg==WM_THEMECHANGED||msg==WM_SYSCOLORCHANGE){applyTheme();return 0;}
        if(msg==WM_MOUSEWHEEL&&maxScroll>0){scrollTo(scrollY[selectedTab]-GET_WHEEL_DELTA_WPARAM(wp)*56/WHEEL_DELTA);return 0;}
        if(msg==ui::ScrollMoved){scrollTo(int(wp));return 0;}
        if(msg==WM_ACTIVATE&&LOWORD(wp)!=WA_INACTIVE&&!initializing){PostMessageW(h,WM_APP+2,0,0);}
        if(msg==WM_APP+2){offerClipboard();return 0;}
        if(msg==WM_TIMER&&wp==1)if(static const char* const out=std::getenv("OPENSTRAND_MISSES");out&&common::tongue::foreign()){   // for the translators' tools: what the tables did not know
            static DWORD last=0;if(GetTickCount()-last>1000){last=GetTickCount();std::ofstream f(out,std::ios::binary);for(auto& m:common::tongue::misses())f<<m<<"\n";}}
        if(msg==WM_TIMER){if(wp==2){if(!fw::on())padPoll();}else{timer();if(!fw::on())updateHelp();}return 0;}
        if(msg==WM_PAINT||msg==WM_PRINTCLIENT){ui::paintWindow(h,reinterpret_cast<HDC>(wp),[&](HDC dc){ui::paintFrames(h,dc);paintRules(dc);});if(ringControl&&GetParent(ringControl)==h)padnav::drawRing(h,ringControl);return 0;}
        if(msg==WM_NOTIFY&&tips&&reinterpret_cast<NMHDR*>(lp)->hwndFrom==tips&&reinterpret_cast<NMHDR*>(lp)->code==TTN_GETDISPINFOW){   // a tooltip asks for its text
            auto d=reinterpret_cast<NMTTDISPINFOW*>(lp);tipText=wtext(helpOf(reinterpret_cast<HWND>(d->hdr.idFrom)));d->lpszText=tipText.data();return 0;}
        if(msg==WM_NOTIFY&&reinterpret_cast<NMHDR*>(lp)->hwndFrom==tab&&reinterpret_cast<NMHDR*>(lp)->code==TCN_SELCHANGE){const int t=TabCtrl_GetCurSel(tab);if(t==0)goHome();switchTab(pageOfTab(t));return 0;}
        if(msg==WM_COMMAND){int id=LOWORD(wp),event=HIWORD(wp);
            if(id==JList&&event==LBN_SELCHANGE){selectJob();render();}
            if((id==JSort||id==JFilter)&&event==CBN_SELCHANGE){refreshJobs();render();}
            if(id==TestList&&event==LBN_SELCHANGE)showTestSave();
            if(id==ChRecorded&&event==LBN_SELCHANGE)showRecorded();
            if(id==ChServer&&event==LBN_SELCHANGE){int i=selectedRow(ChServer);if(i>=0&&i<int(serverList.size()))set(243,wtext(serverList[size_t(i)].text()));}
            if(id==ChPaste&&event==EN_CHANGE){auto v=utf8(text(child(ChPaste)));set(243,v.empty()?L"":wtext(challenges::describe(v)));}
            if(id==Name&&event==EN_CHANGE){player=text(child(Name));saveSettings();}
            if(id==GamePath&&event==EN_CHANGE){gameFolder=text(child(GamePath));saveSettings();}
            if(id==OthersDrawn&&event==EN_CHANGE){auto v=utf8(text(child(OthersDrawn)));if(!v.empty()&&v.size()<=2&&v.find_first_not_of("0123456789")==std::string::npos){auto n=unsigned(std::stoul(v));if(n<=32){othersDrawn=n;saveSettings();}}}
            if(id==Port&&event==EN_CHANGE){auto v=utf8(text(child(Port)));if(!v.empty()&&v.find_first_not_of("0123456789")==std::string::npos&&v.size()>=4&&v.size()<=5){auto p=std::stoul(v);if(p>=launcher::MinHostPort&&p<=launcher::MaxHostPort){port=unsigned(p);saveSettings();}}}
            if(id==StoryFinish&&event==CBN_SELCHANGE){auto n=SendMessageW(child(id),CB_GETCURSEL,0,0);groupChoices.storyFinish=n==1?"together":n==2?"one":"each";saveSettings();render();}
            if(id==MyCharacter&&event==CBN_SELCHANGE){   // a heading or a grey row is not taken: the choice stays and the note says why
                auto i=SendMessageW(child(id),CB_GETCURSEL,0,0);
                if(i>=0&&size_t(i)<characterRows.size()&&!characterRows[size_t(i)].heading&&characterRows[size_t(i)].usable){groupChoices.myCharacter=characterRows[size_t(i)].key;characterWhy.clear();saveSettings();}
                else characterWhy=i>=0&&size_t(i)<characterRows.size()&&!characterRows[size_t(i)].heading?"That character cannot be chosen: "+characterRows[size_t(i)].why+".":std::string();
                render();}
            if(id==TakeGear&&event==CBN_SELCHANGE){auto n=SendMessageW(child(id),CB_GETCURSEL,0,0);groupChoices.takeGear=n==2?"save":n==1?"both":"own";saveSettings();render();}
            if(id==JoinerCargo&&event==CBN_SELCHANGE){auto n=SendMessageW(child(id),CB_GETCURSEL,0,0);groupChoices.joinerCargo=n==3?"merge":n==2?"order":n==1?"host":"ask";saveSettings();render();}
            if(id==SuitColor&&event==CBN_SELCHANGE){auto i=SendMessageW(child(id),CB_GETCURSEL,0,0);auto x=ad::setting("suit_color");if(x&&i>=0&&size_t(i)<x->values.size()){groupChoices.suitColor=x->values[size_t(i)].value;saveSettings();render();}}
            if(id==StoryLead&&event==CBN_SELCHANGE){auto n=SendMessageW(child(id),CB_GETCURSEL,0,0);groupChoices.storyLead=n==1?"one":"each";saveSettings();render();}
            if(id==StoryEarly&&event==CBN_SELCHANGE){auto n=SendMessageW(child(id),CB_GETCURSEL,0,0);groupChoices.storyEarly=n==2?"all":n==1?"ask":"allow";saveSettings();render();}
            if(id==CutsceneSkip&&event==CBN_SELCHANGE){auto i=SendMessageW(child(id),CB_GETCURSEL,0,0);if(i>=0&&i<4){groupChoices.cutsceneSkip=CutsceneRules[i];saveSettings();render();}}
            if(id==CutsceneWatch&&event==CBN_SELCHANGE){auto i=SendMessageW(child(id),CB_GETCURSEL,0,0);auto x=ad::setting("cutscene_watch");if(x&&i>=0&&size_t(i)<x->values.size()){groupChoices.cutsceneWatch=x->values[size_t(i)].value;saveSettings();render();}}
            if(id==CutsceneVote&&event==EN_CHANGE){auto v=utf8(text(child(id)));   // 10..120 seconds; anything else is not taken
                if(!v.empty()&&v.size()<=3&&v.find_first_not_of("0123456789")==std::string::npos&&std::stoul(v)>=launcher::CutsceneVoteMin&&std::stoul(v)<=launcher::CutsceneVoteMax){groupChoices.cutsceneVote=unsigned(std::stoul(v));saveSettings();}}
            if(id==CutsceneWindow&&event==EN_CHANGE){auto v=utf8(text(child(id)));   // 10..600 seconds; anything else is not taken
                if(!v.empty()&&v.size()<=3&&v.find_first_not_of("0123456789")==std::string::npos&&std::stoul(v)>=launcher::CutsceneWindowMin&&std::stoul(v)<=launcher::CutsceneWindowMax){groupChoices.cutsceneWindow=unsigned(std::stoul(v));saveSettings();}}
            if((id==BodyDetail||id==BodyHide)&&event==EN_CHANGE){auto v=utf8(text(child(id)));   // 0..10000 metres; anything else is not taken
                if(!v.empty()&&v.size()<=5&&v.find_first_not_of("0123456789")==std::string::npos&&std::stoul(v)<=launcher::BodyMetresMax){(id==BodyDetail?groupChoices.bodyDetail:groupChoices.bodyHide)=unsigned(std::stoul(v));saveSettings();}}
            if((id==BoardKey||id==HostileKey)&&event==CBN_SELCHANGE){   // Off first, then the keys of group_features.h keyOptions()
                const auto i=SendMessageW(child(id),CB_GETCURSEL,0,0)-1;const auto& opts=launcher::keyOptions();
                (id==BoardKey?groupChoices.jobBoardKey:groupChoices.hostileKey)=i>=0&&size_t(i)<opts.size()?opts[size_t(i)].vk:0;saveSettings();render();}
            if(id>=OwnKeyList&&id<OwnKeyList+int(common::ownkeys::Count)&&event==CBN_SELCHANGE){   // the key that had it takes this one's
                namespace ok=common::ownkeys;const auto i=SendMessageW(child(id),CB_GETCURSEL,0,0);auto board=ok::parse(groupChoices.ownKeys);
                if(i>=0&&size_t(i)<ok::choices().size())ok::choose(board,size_t(id-OwnKeyList),ok::choices()[size_t(i)].vk);
                groupChoices.ownKeys=ok::format(board);useOwnKeys();showKeyLists();saveSettings();render();}
            if(id==LanguageBox&&event==CBN_SELCHANGE)speakIn(size_t(SendMessageW(child(id),CB_GETCURSEL,0,0)));
            if(id==GroupPolicy&&event==CBN_SELCHANGE){auto i=SendMessageW(child(GroupPolicy),CB_GETCURSEL,0,0);if(i>=0&&i<3){groupPolicy=PolicyNames[i];saveSettings();}}
            if(id==VoiceMode&&event==CBN_SELCHANGE){auto i=SendMessageW(child(VoiceMode),CB_GETCURSEL,0,0);
                voiceSettings.mode=i==1?ds::voice::Mode::PushToTalk:i==2?ds::voice::Mode::Activity:ds::voice::Mode::Off;
                applyVoiceChange();render();}
            if(id==VoicePtt&&event==CBN_SELCHANGE){auto i=SendMessageW(child(VoicePtt),CB_GETCURSEL,0,0);
                const auto& opts=ds::voice::pttOptions();if(i>=0&&size_t(i)<opts.size()){voiceSettings.pttKey=opts[size_t(i)].vk;applyVoiceChange();}}
            if(id==VoiceVolume&&event==EN_CHANGE){auto v=utf8(text(child(VoiceVolume)));
                if(!v.empty()&&v.size()<=3&&v.find_first_not_of("0123456789")==std::string::npos){voiceSettings.volume=ds::voice::clampVolume(int(std::stoul(v)));applyVoiceChange();}}
            if(id==VoiceInput&&event==CBN_SELCHANGE){auto i=SendMessageW(child(VoiceInput),CB_GETCURSEL,0,0);
                if(i>=0&&size_t(i)<voiceInputs.size()){voiceSettings.inputDevice=voiceInputs[size_t(i)].id;applyVoiceChange();}}
            if(id==VoiceOutput&&event==CBN_SELCHANGE){auto i=SendMessageW(child(VoiceOutput),CB_GETCURSEL,0,0);
                if(i>=0&&size_t(i)<voiceOutputs.size()){voiceSettings.outputDevice=voiceOutputs[size_t(i)].id;applyVoiceChange();}}
            if(id==PubRows&&event==LBN_SELCHANGE)render();
            if(id==PubRegion&&event==CBN_SELCHANGE){auto i=SendMessageW(child(PubRegion),CB_GETCURSEL,0,0);if(i>=0&&size_t(i)<publicRegions.size())quickRegion=publicRegions[size_t(i)];}
            if(id==Paste&&event==EN_CHANGE){auto s=utf8(text(child(Paste)));cr_result r{};bool group=false;int kind=recognise(s,r,group);char desc[256];
                pasteGroup=group&&(kind==CR_INVITE||kind==CR_LINK);
                set(202,!pl::jobLink(s).empty()?std::wstring(L"That is a link to a job on the main server. Join takes you there."):pasteGroup?std::wstring(L"That is a group invite. Join starts your game on your friend's server."):kind==CR_ERROR&&r.error==CI_NOT_RECOGNISED?std::wstring(L"That is not a group invite yet. Copy the whole line your friend sent you; it starts with DSG-."):wtext(std::string(cr_describe(&r,desc,sizeof(desc)))+(kind==CR_INVITE||kind==CR_LINK?" This is an invite to the retired two-player connection: ask for a group invite (DSG-).":"")));
                if(selectedTab==PagePlay&&!initializing)render();}
            if(event==BN_CLICKED){
                if(id>=JRefresh&&id<=JClear){try{jobAction(id);}catch(...){render();throw;}render();}
                if(id==JIdeas)ShellExecuteW(h,L"open",L"https://github.com/openstrand-mod/openstrand/blob/main/docs/players/job-recipes.md",nullptr,nullptr,SW_SHOWNORMAL);
                if(id>=Host&&id<=Solo){goStep(id-Host);saveSettings();render();focusOn(child(id==Join?int(Paste):int(Primary)));}
                if(id==Normal){goStep(4);saveSettings();render();focusOn(child(Primary));}
                for(auto& [mine,same]:NormalControls)if(id==mine){   // its twin under Group settings, which holds the choice (a click on a hidden control is not heard: told as a word)
                    SendMessageW(child(same),BM_SETCHECK,SendMessageW(child(mine),BM_GETCHECK,0,0),0);SendMessageW(h,WM_COMMAND,MAKEWPARAM(same,BN_CLICKED),reinterpret_cast<LPARAM>(child(same)));}
                if(id==StepBack){goHome();render();focusOn(child(ModeCards[size_t(std::clamp(choice,0,4))]));}
                if(id==HostStyleChange)switchTab(PageGroup);
                if(id==HostElsewhere)showElsewhere();
                if(id==GameServiceBox){   // explained once, before it is on for the first time
                    const bool on=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;
                    if(on&&!saved.serviceTold&&say(h,L"Your game stays signed in to its own online service with your account, as without the mod: strangers' structures, likes and your lost cargo are there. What you build goes to the service once, "
                        L"from your game, and friends who have this on too get a copy of it in theirs, as you get theirs. Each of you chooses this for themselves.\n\nWhile it is on, you play a save of your own, never the host's, and these are off for you: the Strandbox and matches, cargo and materials shared with friends, and entries in the game's "
                        L"leaderboards.\n\nPlaying online with any modification may be against the terms of the game or its service, and it is your account. Turn it on?",L"The game's own online service",MB_YESNO|MB_ICONINFORMATION)!=IDYES){
                        SendMessageW(child(id),BM_SETCHECK,BST_UNCHECKED,0);}
                    else{saved.gameService=on;if(on)saved.serviceTold=true;saveSettings();}render();}
                for(auto& [sub,page]:SubPages)if(id==sub&&page!=selectedTab){switchTab(page);focusOn(child(id));}
                if(id==HostShared||id==HostOwn){hostSet.story=id==HostShared?pf::Story::Shared:pf::Story::Own;saveSettings();render();}
                if(id==OnlineReady||id==OnlineOwn){saved.onlineSave=on::text(id==OnlineReady?on::Pick::Ready:on::Pick::Own);saveSettings();render();}
                for(size_t i=0;i<WayCards.size();++i)if(id==WayCards[i]){saved.playAs=on::Ways[i].key;saveSettings();render();}
                if(id==PlayChange)playthroughsView();
                if(id==CrashDismiss)acknowledgeCrash();
                if(id==CrashSend){EnableWindow(child(CrashSend),FALSE);try{auto file=saveDiagnosticsZip();acknowledgeCrash();
                    say(h,(L"Saved:\n"+file.wstring()+L"\n\nAttach this zip to a bug report. Nothing was uploaded.").c_str(),L"Diagnostics saved",MB_OK);
                    }catch(...){EnableWindow(child(CrashSend),TRUE);throw;}EnableWindow(child(CrashSend),TRUE);}
                if(id==PubOther){otherServers=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;render();}
                if(id==PubChoice){goStep(3);saveSettings();render();focusOn(child(IsWindowEnabled(child(Primary))?int(Primary):int(StepBack)));if(!publicLoaded&&!directorySetting.empty())startPublicList();else showPublic();}
                if(id==PubRefresh)startPublicList();
                if(id==PubQuick)startQuickJoin();
                if(id==Primary)primary();
                if(id==Strand)strandView();
                if(id==Owner)ownerView();
                if(id==VoiceMute){voiceMuted=!voiceMuted;voiceWorker.update(voiceSettings,voiceMuted,voiceDeafened);render();}
                if(id==VoiceDeafen){voiceDeafened=!voiceDeafened;voiceWorker.update(voiceSettings,voiceMuted,voiceDeafened);render();}
                if(id==VoiceStop){stopVoice();render();}
                if(id==Copy)copyInvite();
                if(id==Import)importSaves(h);
                if(id==ChCopy){setClipboard(wtext(editedRoute()),"Copy string");set(243,L"Challenge string copied. Send it to anyone who plays with OpenStrand.");}
                if(id==ChUse)runChallenge(editedRoute());
                if(id==ChPublish)publishRoute();
                if(id==ChRefresh)refreshServer();
                if(id==ChRun){auto pasted=utf8(text(child(ChPaste)));int i=selectedRow(ChServer);
                    if(!pasted.empty())runChallenge(pasted);
                    else if(i>=0&&i<int(serverList.size()))runChallenge(serverList[size_t(i)].route);
                    else throw std::runtime_error("Paste a challenge string, or choose one of the server's.");}
                if(id==ChClear){challenge.clear();writeSettings();showChosen();}
                if(id==ChSend)sendResult();
                if(id==UseTest)useTestSave(h);
                if(id==GetTest)ShellExecuteW(h,L"open",wtext(testsaves::ReleasePage).c_str(),nullptr,nullptr,SW_SHOWNORMAL);
                if(id==Remove)removeSetup(h);
                if(id==UpdateCheck)startUpdateCheck(true);
                if(id==UpdateInstall)startUpdateDownload(false);
                if(id==UpdateSkip&&updateOffer){updateSettings.skipped=updateOffer->tag;updateOffer.reset();updateNote="Skipped. You will be told about a newer version.";writeSettings();updateShow();}
                if(id==UpdateAuto||id==UpdatePre){auto on=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;(id==UpdateAuto?updateSettings.check:updateSettings.prereleases)=on;if(id==UpdatePre)updateSettings.skipped.clear();saveSettings();}
                if(id==HostSteam){saved.steamJoin=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;saveSettings();if(!saved.steamJoin)closeHostLink();else if(share.active&&gameWasUp)openHostLink(strandSession,false);render();}
                if(id==HostWorld){hostSet.world=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;saveSettings();}
                if(id==BuildReceived||id==PublishJobs||id==PortMapBox||id==HostPort){auto checked=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;if(id==BuildReceived)buildReceived=checked;if(id==PublishJobs)publishJobs=checked;if(id==PortMapBox||id==HostPort){portMapping=checked;for(int box:{int(PortMapBox),int(HostPort)})SendMessageW(child(box),BM_SETCHECK,checked?BST_CHECKED:BST_UNCHECKED,0);if(!checked)stopPortMapping();else if(id==HostPort)openPortEarly();}saveSettings();if(id==HostPort)render();}
                if(id==QuickChatBox||id==Spectate||id==StoryBosses||id==EnemyAuth||id==FightsBox){
                    auto checked=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;auto& g=groupChoices;
                    bool* flag=id==QuickChatBox?&quickChat:id==Spectate?&g.spectate:id==StoryBosses?&g.storyBosses:id==EnemyAuth?&g.enemyAuthority:&g.fights;
                    *flag=checked;saveSettings();render();}
                for(auto& t:StyleTiles)if(id==t.first){   // a style replaces the player's own mix only when they say so
                    auto a=adviceSet();
                    if(ad::styleOf(a)==ad::Style::Custom&&say(h,(L"This replaces your own mix of settings with \""+wtext(ad::text(t.second).label)+L"\".\n\nContinue?").c_str(),L"Play style",MB_YESNO|MB_ICONQUESTION)!=IDYES){render();break;}
                    takeStyle(t.second);showChoices();saveSettings();render();}
                if(id==StyleReset){takeStyle(ad::Style::Story);showChoices();saveSettings();render();}
                if(id==StyleForAll){styleForAll=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;saveSettings();render();}
                if(id==ShowCharacters){groupChoices.showCharacters=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;saveSettings();render();}
                if(id==SelfCharacter){groupChoices.selfCharacter=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;saveSettings();render();}
                if(id==KeysBox){showKeys=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;render();}
                if(id==KeysReset){groupChoices.ownKeys.clear();useOwnKeys();showKeyLists();saveSettings();render();}
                if(id==ShowAllBox||id==AdvancedBox){   // one switch, a box on each page: the other box follows
                    showAll=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;
                    SendMessageW(child(id==ShowAllBox?AdvancedBox:ShowAllBox),BM_SETCHECK,showAll?BST_CHECKED:BST_UNCHECKED,0);saveSettings();render();}
                for(auto& e:ExtraControls)if(id==e.first){   // the built group features (group_features.h extras())
                    auto checked=SendMessageW(child(id),BM_GETCHECK,0,0)==BST_CHECKED;
                    for(auto& x:launcher::extras())if(std::string(x.key)==e.second)groupChoices.*x.field=checked;
                    saveSettings();render();}
                if(id==Protocol){registerHandler(executable);say(h,L"Invite links now open this launcher for your Windows account.",L"Invite links",MB_OK);}
                if(id==OpenSaves){fs::create_directories(options.data/"redirect-data");ShellExecuteW(h,L"open",(options.data/"redirect-data").c_str(),nullptr,nullptr,SW_SHOWNORMAL);}
                if(id==BackUp){if(!backupAllowed(gameRunning(gameFolder)))throw std::runtime_error("Close the game before backing up.");auto made=launcher::backups::make(options.data,std::time(nullptr),[&](const fs::path& into){backup(options.data,into);});say(h,(L"Co-op saves backed up to:\n"+made.dir.wstring()+(made.removed.empty()?L"":L"\n\nBack up keeps the newest "+std::to_wstring(launcher::backups::Keep)+L" backups it made; "+std::to_wstring(made.removed.size())+L" older "+(made.removed.size()==1?L"one was":L"ones were")+L" removed.")).c_str(),L"Backup complete",MB_OK);}
                if(id==WhatsNew)whatIsNew();
                if(id==Guide||id==FirstTime)firstGuide();
                if(id==Discord)ShellExecuteW(h,L"open",L"https://discord.gg/cXVDf3dfSt",nullptr,nullptr,SW_SHOWNORMAL);
                if(id==Home)ShellExecuteW(h,L"open",L"https://github.com/openstrand-mod/openstrand",nullptr,nullptr,SW_SHOWNORMAL);
                if(id==Diagnose){EnableWindow(child(Diagnose),FALSE);try{auto file=saveDiagnosticsZip();
                    say(h,(L"Saved:\n"+file.wstring()+L"\n\nAttach this zip to a bug report. Nothing was uploaded.").c_str(),L"Diagnostics saved",MB_OK);
                    }catch(...){EnableWindow(child(Diagnose),TRUE);throw;}EnableWindow(child(Diagnose),TRUE);}
            }return 0;
        }
        if(msg==WM_CLOSE){stopVoice();stopPortMapping();if(!hostLink.friends()&&!gameBusy()&&startWatch.is()!=launcher::startwatch::Watch::Is::Waits&&startWatch.is()!=launcher::startwatch::Watch::Is::Slow)closeHostLink();DestroyWindow(h);return 0;}
        if(msg==WM_DESTROY){PostQuitMessage(0);return 0;}
    }catch(const std::exception& e){error(e);}
    return DefWindowProcW(h,msg,wp,lp);
}
void buildControls(){
    tips=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,0,0,0,0,window,nullptr,nullptr,nullptr);
    if(tips){SendMessageW(tips,TTM_SETMAXTIPWIDTH,0,520);SendMessageW(tips,TTM_SETDELAYTIME,TTDT_INITIAL,500);}
    // First (so they are above every page control): the tab strip, the header band with the logo, the help strip and the
    // scroll bar. The page controls carry WS_CLIPSIBLINGS, so a page scrolled under the band or the strip is cut off there.
    tab=CreateWindowExW(0,WC_TABCONTROLW,L"",WS_CHILD|WS_VISIBLE|WS_TABSTOP|WS_CLIPSIBLINGS,0,0,0,0,window,nullptr,nullptr,nullptr);SendMessageW(tab,WM_SETFONT,reinterpret_cast<WPARAM>(ui::state().body),TRUE);
    SendMessageW(tab,TCM_SETPADDING,0,MAKELPARAM(ui::px(18),ui::px(8)));ui::subclassTab(tab);
    for(auto name:TabNames){TCITEMW t{};t.mask=TCIF_TEXT;t.pszText=const_cast<wchar_t*>(name);TabCtrl_InsertItem(tab,TabCtrl_GetItemCount(tab),&t);}
    CreateWindowExW(0,L"OpenStrandBand",(L"Version "+wtext(COOP_VERSION)).c_str(),WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,0,0,0,0,window,reinterpret_cast<HMENU>(INT_PTR(Band)),nullptr,nullptr);
    {auto help=CreateWindowExW(0,L"STATIC",L"",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS|SS_LEFT,0,0,0,0,window,reinterpret_cast<HMENU>(INT_PTR(HelpLine)),nullptr,nullptr);ui::kind(help,ui::Kind::Help);
     CreateWindowExW(0,L"OpenStrandRule",L"",WS_CHILD|WS_VISIBLE|WS_CLIPSIBLINGS,0,0,0,0,window,reinterpret_cast<HMENU>(INT_PTR(HelpBack)),nullptr,nullptr);}   // HelpBack fills the rest of the strip so a scrolled page is cut off there
    CreateWindowExW(0,L"OpenStrandScroll",L"",WS_CHILD|WS_CLIPSIBLINGS,0,0,0,0,window,reinterpret_cast<HMENU>(INT_PTR(ScrollBar)),nullptr,nullptr);
    control(0,FirstTime,L"BUTTON",L"First time here? How to play with friends, step by step");label(0,252,L"Your name");control(0,Name,L"EDIT",player.c_str(),ES_AUTOHSCROLL);SendMessageW(child(Name),EM_SETLIMITTEXT,32,0);    control(0,Host,L"BUTTON",L"Host a game",WS_GROUP);control(0,Join,L"BUTTON",L"Join a friend");control(0,PubChoice,L"BUTTON",L"Play online");control(0,Solo,L"BUTTON",L"Play solo");control(0,Normal,L"BUTTON",L"The normal game");
    label(0,NormalWhat,L"The game as it is: your own saves and the game's own online service. Nothing of co-op is in it. OpenStrand adds only what you turn on here. These are the same switches as in Settings, Group settings, I have played this before.");
    label(0,NormalNote,L"A start from Steam, Epic or the Xbox app itself has none of them.");
    control(0,NormalBtCamera,L"BUTTON",L"No camera swing at BTs",BS_AUTOCHECKBOX);control(0,NormalTips,L"BUTTON",L"No tip cards",BS_AUTOCHECKBOX);control(0,NormalResults,L"BUTTON",L"Pages after a delivery go by themselves",BS_AUTOCHECKBOX);control(0,NormalLoading,L"BUTTON",L"Loading screens close by themselves",BS_AUTOCHECKBOX);control(0,NormalKnown,L"BUTTON",L"Skip scenes the game repeats",BS_AUTOCHECKBOX);control(0,NormalAll,L"BUTTON",L"Skip every cutscene",BS_AUTOCHECKBOX);control(0,NormalFew,L"BUTTON",L"Fewer labels on loaded cargo",BS_AUTOCHECKBOX);control(0,NormalNone,L"BUTTON",L"No labels on loaded cargo",BS_AUTOCHECKBOX);
    label(0,MainWhat,L"");label(0,MainNowLine,L"");heading(0,HOnlineSave,L"Which save do you play with?");control(0,OnlineReady,L"BUTTON",L"Ready-made: everything unlocked",BS_AUTORADIOBUTTON|WS_GROUP);control(0,OnlineOwn,L"BUTTON",L"My own save",BS_AUTORADIOBUTTON);
    label(0,OnlineSaveNote,L"Your points, your jobs and what you build for others are kept by the server. Your place and your gear stay in the save you choose, and your ordinary save is never changed.");
    heading(0,HOnlineWay,L"What are you here for?");auto way=[&](size_t i){return wtext(on::Ways[i].title);};
    control(0,WayMatches,L"BUTTON",way(0).c_str(),BS_AUTORADIOBUTTON|WS_GROUP);control(0,WayDeliver,L"BUTTON",way(1).c_str(),BS_AUTORADIOBUTTON);control(0,WayPeople,L"BUTTON",way(2).c_str(),BS_AUTORADIOBUTTON);control(0,WayBuild,L"BUTTON",way(3).c_str(),BS_AUTORADIOBUTTON);
    control(0,PubOther,L"BUTTON",L"Choose another server from a list",BS_AUTOCHECKBOX);
    control(0,StepBack,L"BUTTON",L"\u2039  Back");label(0,StepTitle,L"");label(0,NameFx,L"");label(0,HostStyle,L"");control(0,HostStyleChange,L"BUTTON",L"Change...");label(0,HostShareLine,L"");label(0,HostAsks,L"The first time, Windows may ask whether openstrand-server may use your network. Choose Allow.");label(0,HostReach,L"");control(0,HostElsewhere,L"BUTTON",L"How friends elsewhere can join...");heading(0,HInvite,L"Invite your friends");heading(0,HWhenNeeded,L"When you need it");
    control(0,HostWorld,L"BUTTON",L"More to play: quests, world events, homes and a place to meet, for everyone who joins",BS_AUTOCHECKBOX);
    control(0,HostSteam,L"BUTTON",L"Friends can join through Steam",BS_AUTOCHECKBOX);
    control(0,HostPort,L"BUTTON",L"My friends are not at my home: open my router's port while I host",BS_AUTOCHECKBOX);
    control(0,GameServiceBox,L"BUTTON",L"Stay on the game's own online service while we play",BS_AUTOCHECKBOX);
    label(0,253,L"");control(0,PlayChange,L"BUTTON",L"Change...");
    label(0,CrashNote,L"");control(0,CrashSend,L"BUTTON",L"Send diagnostics");control(0,CrashDismiss,L"BUTTON",L"Dismiss");
    control(0,HostShared,L"BUTTON",wtext(pf::hostLabel(pf::Story::Shared)).c_str(),BS_AUTORADIOBUTTON|WS_GROUP);control(0,HostOwn,L"BUTTON",wtext(pf::hostLabel(pf::Story::Own)).c_str(),BS_AUTORADIOBUTTON);
    label(0,201,L"Paste the invite your friend sent you. It starts with DSG- or openstrand://");control(0,Paste,L"EDIT",L"",ES_AUTOHSCROLL);SendMessageW(child(Paste),EM_SETLIMITTEXT,CR_INPUT_MAX,0);
    label(0,202,L"Your friend chooses Host a game and sends you the invite. Join starts your game on their server.");label(0,Status,L"");control(0,Primary,L"BUTTON",L"Host and play",BS_DEFPUSHBUTTON);
    label(0,PubLabel,L"Server directory address (the list is read from it; no address is built in)");control(0,PubAddr,L"EDIT",wtext(directorySetting).c_str(),ES_AUTOHSCROLL);SendMessageW(child(PubAddr),EM_SETLIMITTEXT,pl::MaxSetting,0);
    control(0,PubRefresh,L"BUTTON",L"Refresh");label(0,PubNote,L"");
    label(0,PubRegionLabel,L"Region");control(0,PubRegion,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);control(0,PubQuick,L"BUTTON",L"Join the best server in this region");
    control(0,PubRows,L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_BORDER);
    label(0,203,L"");label(0,204,L"");control(0,VoiceMute,L"BUTTON",L"Mute");control(0,VoiceDeafen,L"BUTTON",L"Deafen");control(0,VoiceStop,L"BUTTON",L"Stop voice");control(0,Strand,L"BUTTON",L"My strand on this server");control(0,Owner,L"BUTTON",L"Server owner");control(0,Invite,L"EDIT",L"",ES_READONLY|ES_MULTILINE);control(0,Copy,L"BUTTON",L"Copy invite");
    control(PageSettings,SubGame,L"BUTTON",L"Game and launcher",BS_AUTORADIOBUTTON|WS_GROUP);control(PageSettings,SubGroup,L"BUTTON",L"Group settings",BS_AUTORADIOBUTTON);
    control(PageChallenges,SubAbout,L"BUTTON",L"About and help",BS_AUTORADIOBUTTON|WS_GROUP);control(PageChallenges,SubChallenges,L"BUTTON",L"Challenges",BS_AUTORADIOBUTTON);control(PageChallenges,SubJobs,L"BUTTON",L"Jobs",BS_AUTORADIOBUTTON);
    controls[PageGroup]=controls[PageSettings];controls[PageJobs]=controls[PageAbout]=controls[PageChallenges];
    label(1,210,L"Your co-op saves are kept apart. Your ordinary saves are only read when you copy them, and never changed.");
    label(1,211,(L"They are in "+options.data.wstring()+L"\nClose the game before you make a backup. The newest 5 are kept.").c_str());
    control(1,OpenSaves,L"BUTTON",L"Open co-op save folder");control(1,BackUp,L"BUTTON",L"Back up co-op saves");control(1,Import,L"BUTTON",L"Copy my saves into co-op");
    label(1,212,L"Ready-made co-op saves to start from (a separate download beside each release)");
    control(1,TestList,L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_BORDER);label(1,213,L"");
    control(1,UseTest,L"BUTTON",L"Use this test save");control(1,GetTest,L"BUTTON",L"Get test saves...");
    label(PageChallenges,240,L"In development \u2014 not ready for testing. Recorded routes (press K in the game to start and stop recording; the newest first)");control(PageChallenges,ChRecorded,L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_BORDER);
    label(PageChallenges,241,L"Name");control(PageChallenges,ChName,L"EDIT",L"",ES_AUTOHSCROLL);SendMessageW(child(ChName),EM_SETLIMITTEXT,32,0);
    label(PageChallenges,245,L"Corridor m");control(PageChallenges,ChWidth,L"EDIT",L"10",ES_NUMBER);label(PageChallenges,246,L"Start zone m");control(PageChallenges,ChStart,L"EDIT",L"10",ES_NUMBER);
    label(PageChallenges,247,L"Finish zone m");control(PageChallenges,ChFinish,L"EDIT",L"10",ES_NUMBER);label(PageChallenges,248,L"Grace s");control(PageChallenges,ChGrace,L"EDIT",L"5",ES_NUMBER);
    label(PageChallenges,249,L"Minutes (0 none)");control(PageChallenges,ChTime,L"EDIT",L"0",ES_NUMBER);label(PageChallenges,250,L"Cases (0 none)");control(PageChallenges,ChCases,L"EDIT",L"0",ES_NUMBER);
    control(PageChallenges,ChVehicles,L"BUTTON",L"No vehicles",BS_AUTOCHECKBOX);
    for(int id:{ChWidth,ChStart,ChFinish,ChGrace,ChTime,ChCases})SendMessageW(child(id),EM_SETLIMITTEXT,4,0);
    control(PageChallenges,ChCopy,L"BUTTON",L"Copy string");control(PageChallenges,ChUse,L"BUTTON",L"Run it next game");control(PageChallenges,ChPublish,L"BUTTON",L"Publish on the group server");
    label(PageChallenges,242,L"Run a challenge: paste a DSR1- string, or choose one of the group server's (Refresh)");control(PageChallenges,ChPaste,L"EDIT",L"",ES_AUTOHSCROLL);SendMessageW(child(ChPaste),EM_SETLIMITTEXT,4100,0);
    label(PageChallenges,243,L"");control(PageChallenges,ChServer,L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_BORDER);
    control(PageChallenges,ChRefresh,L"BUTTON",L"Refresh the server's challenges");control(PageChallenges,ChRun,L"BUTTON",L"Run this challenge next game");
    label(PageChallenges,244,L"");control(PageChallenges,ChClear,L"BUTTON",L"Run no challenge");
    label(PageChallenges,251,L"Your runs (a finished run of a server's challenge can go on its board)");control(PageChallenges,ChResults,L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_BORDER);
    control(PageChallenges,ChSend,L"BUTTON",L"Send to server");
    label(PageJobs,JInfo,L"Players made these. F11 in the game finds and starts them; here you can choose one your next game begins with.");
    control(PageJobs,JSort,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    for(auto name:{L"New",L"Most liked"})SendMessageW(child(JSort),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
    SendMessageW(child(JSort),CB_SETCURSEL,0,0);
    control(PageJobs,JFilter,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    for(auto name:{L"All modes",L"Convoy",L"Race",L"Hostile"})SendMessageW(child(JFilter),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
    SendMessageW(child(JFilter),CB_SETCURSEL,0,0);
    control(PageJobs,JRefresh,L"BUTTON",L"Refresh");control(PageJobs,JList,L"LISTBOX",L"",LBS_NOTIFY|WS_VSCROLL|WS_HSCROLL|WS_BORDER);
    control(PageJobs,JDetails,L"EDIT",L"",ES_READONLY|ES_MULTILINE|WS_VSCROLL);
    control(PageJobs,JPaste,L"EDIT",L"",ES_AUTOHSCROLL);SendMessageW(child(JPaste),EM_SETLIMITTEXT,220000,0);
    control(PageJobs,JImport,L"BUTTON",L"Look at it");control(PageJobs,JCopy,L"BUTTON",L"Copy as text");
    control(PageJobs,JLike,L"BUTTON",L"Like");control(PageJobs,JUnlike,L"BUTTON",L"Unlike");
    control(PageJobs,JMode,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);control(PageJobs,JQueue,L"BUTTON",L"Begin my next game with it");
    control(PageJobs,JClear,L"BUTTON",L"Begin without it");control(PageJobs,JIdeas,L"BUTTON",L"Ideas for your own");label(PageJobs,JQueued,L"");label(PageJobs,JNote,L"");
    label(PageSettings,220,L"Game folder: your Steam, Epic Games or Xbox app copy. It is used from the next start.");control(PageSettings,GamePath,L"EDIT",gameFolder.c_str(),ES_AUTOHSCROLL);
    label(PageSettings,232,L"Language");control(PageSettings,LanguageBox,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    SendMessageW(child(LanguageBox),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Automatic"));
    for(auto& l:common::tongue::languages())SendMessageW(child(LanguageBox),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wtext(l.own).c_str()));
    {int at=0;for(size_t i=0;i<common::tongue::languages().size();++i)if(common::tongue::languages()[i].code==saved.language)at=int(i)+1;SendMessageW(child(LanguageBox),CB_SETCURSEL,at,0);}
    label(PageSettings,225,L"How many other players you see (15 is a good number; more costs frame rate)");control(PageSettings,OthersDrawn,L"EDIT",std::to_wstring(othersDrawn).c_str(),ES_NUMBER|ES_AUTOHSCROLL);
    label(PageSettings,221,L"Network / host UDP port (1024..65435, default 49000)");control(PageSettings,Port,L"EDIT",std::to_wstring(port).c_str(),ES_NUMBER|ES_AUTOHSCROLL);
    control(PageSettings,BuildReceived,L"BUTTON",L"Build other players' structures when they arrive",BS_AUTOCHECKBOX|BS_MULTILINE|BS_TOP);
    SendMessageW(child(BuildReceived),BM_SETCHECK,buildReceived?BST_CHECKED:BST_UNCHECKED,0);
    label(PageSettings,CoopRules,L"Co-op rules");
    control(PageSettings,PublishJobs,L"BUTTON",L"Publish jobs from Strandbox on group servers (opt-in)",BS_AUTOCHECKBOX);
    SendMessageW(child(PublishJobs),BM_SETCHECK,publishJobs?BST_CHECKED:BST_UNCHECKED,0);
    control(PageSettings,PortMapBox,L"BUTTON",L"Open my router's port while I host",BS_AUTOCHECKBOX);
    SendMessageW(child(PortMapBox),BM_SETCHECK,portMapping?BST_CHECKED:BST_UNCHECKED,0);
    label(PageSettings,PortFx,L"Turn it on when you host and a friend outside your home cannot join, unless you both use Tailscale. Your router then lets players reach this PC while you host.");
    control(PageSettings,AdvancedBox,L"BUTTON",L"Show every setting",BS_AUTOCHECKBOX);SendMessageW(child(AdvancedBox),BM_SETCHECK,showAll?BST_CHECKED:BST_UNCHECKED,0);
    label(PageSettings,223,L"Rules of a new group world:");control(PageSettings,GroupPolicy,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    for(auto name:{L"Friends: everything shared",L"Solo archive: one player",L"Public: members, review, limits"})SendMessageW(child(GroupPolicy),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
    for(int i=0;i<3;++i)if(groupPolicy==PolicyNames[i])SendMessageW(child(GroupPolicy),CB_SETCURSEL,i,0);
    label(PageSettings,224,wtext("Your player key (made by this launcher; its secret half never leaves this PC): "+world::identity::shortText(keys.pub)+". On group servers that take keys it is you, and the host's key is the owner's.").c_str());
    label(PageSettings,226,L"Talk to players near you:");control(PageSettings,VoiceMode,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    for(auto name:{L"Off",L"Push to talk",L"Voice activation"})SendMessageW(child(VoiceMode),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
    SendMessageW(child(VoiceMode),CB_SETCURSEL,voiceSettings.mode==ds::voice::Mode::PushToTalk?1:voiceSettings.mode==ds::voice::Mode::Activity?2:0,0);
    label(PageSettings,227,L"Hold this key to talk:");control(PageSettings,VoicePtt,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    {const auto& opts=ds::voice::pttOptions();int pttSel=0;for(size_t i=0;i<opts.size();++i){SendMessageW(child(VoicePtt),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wtext(opts[i].label).c_str()));if(opts[i].vk==voiceSettings.pttKey)pttSel=int(i);}SendMessageW(child(VoicePtt),CB_SETCURSEL,pttSel,0);}
    label(PageSettings,228,L"How loud they are (%):");control(PageSettings,VoiceVolume,L"EDIT",std::to_wstring(voiceSettings.volume).c_str(),ES_NUMBER|ES_AUTOHSCROLL);SendMessageW(child(VoiceVolume),EM_SETLIMITTEXT,3,0);
    label(PageSettings,229,L"Microphone:");control(PageSettings,VoiceInput,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    label(PageSettings,231,L"Speakers or headphones:");control(PageSettings,VoiceOutput,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    control(PageSettings,Protocol,L"BUTTON",L"Open openstrand:// invite links in this launcher");label(PageSettings,222,L"Settings are saved on change. Each game uses two adjacent UDP ports. A group world that exists keeps its own rules.\nCo-op networking is always enforced offline. Proximity voice is opt-in: it works only where the server allows it, and it is not encrypted.");
    label(PageAbout,230,(L"OpenStrand "+wtext(COOP_VERSION)+L"\nSteam Director's Cut build 13300582\n\nInvite/discovery reference code: coop-mod-kit (MIT).\nNot affiliated with Kojima Productions or the game's publishers.\n\nWire version: "+wtext(wireVersion())).c_str());
    // The Group settings page: choices for group play only (group_features.h), each with its status in the words of the label.
    heading(PageGroup,HStyle,L"How do you want to play together?");
    label(PageGroup,StyleNote,L"Choose a style. Your friends should choose the same one. You can change it at any time; it applies from the next game start.");
    control(PageGroup,StyleStory,L"BUTTON",L"Story with friends",BS_AUTORADIOBUTTON|WS_GROUP);control(PageGroup,StyleTogether,L"BUTTON",L"Stay together",BS_AUTORADIOBUTTON);
    control(PageGroup,StyleOwn,L"BUTTON",L"Own pace",BS_AUTORADIOBUTTON);
    label(PageGroup,StyleWho,L"");label(PageGroup,StyleMeans,L"");label(PageGroup,StyleWatch,L"");
    control(PageGroup,StyleReset,L"BUTTON",L"Use the recommended settings",WS_GROUP);
    control(PageGroup,StyleForAll,L"BUTTON",L"When I host, everyone who joins uses my choices",BS_AUTOCHECKBOX|WS_GROUP);SendMessageW(child(StyleForAll),BM_SETCHECK,styleForAll?BST_CHECKED:BST_UNCHECKED,0);label(PageGroup,StyleForAllFx,L"");
    control(PageGroup,ShowAllBox,L"BUTTON",L"Show every setting",BS_AUTOCHECKBOX|WS_GROUP);SendMessageW(child(ShowAllBox),BM_SETCHECK,showAll?BST_CHECKED:BST_UNCHECKED,0);
    label(PageGroup,299,L"Host's cargo in my game:");control(PageGroup,JoinerCargo,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);label(PageGroup,281,L"If the server asks, a question appears in the game on the first join. A choice here answers it for you. Items put aside are kept safe; F9 in the game gives them back.");
    label(PageGroup,282,L"My gear when I go on from another save:");control(PageGroup,TakeGear,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);label(PageGroup,283,L"What you do not play with is kept safe; F9 in the game gives it to you.");
    label(PageGroup,297,L"My character:");control(PageGroup,MyCharacter,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);label(PageGroup,298,L"");
    label(PageGroup,284,L"Colour of Sam's suit:");control(PageGroup,SuitColor,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    control(PageGroup,ShowCharacters,L"BUTTON",L"Show other players as their characters",BS_AUTOCHECKBOX);
    control(PageGroup,SelfCharacter,L"BUTTON",L"See myself as my character",BS_AUTOCHECKBOX);
    label(PageGroup,260,L"The host's server may set these for everyone. Each of you always hands in your own order at the terminal.");
    label(PageGroup,278,L"Finish story orders:");control(PageGroup,StoryFinish,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    label(PageGroup,293,L"Finishing early:");control(PageGroup,StoryEarly,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    label(PageGroup,296,L"Leading story orders:");control(PageGroup,StoryLead,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    label(PageGroup,263,L"These settings act in group play, from the next game start.");
    control(PageGroup,QuickChatBox,L"BUTTON",L"Quick chat wheel: hold X",BS_AUTOCHECKBOX);
    control(PageGroup,Spectate,L"BUTTON",L"Watch other players' deliveries",BS_AUTOCHECKBOX);
    control(PageGroup,StoryBosses,L"BUTTON",L"Story bosses together (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,EnemyAuth,L"BUTTON",L"MULEs and BTs react to every Sam (everyone; recommended)",BS_AUTOCHECKBOX);
    control(PageGroup,FightsBox,L"BUTTON",L"Fights together: offer mine, join others' (everyone)",BS_AUTOCHECKBOX);
    for(auto kv:{std::pair<int,bool>{QuickChatBox,quickChat},{Spectate,groupChoices.spectate},{StoryBosses,groupChoices.storyBosses},{EnemyAuth,groupChoices.enemyAuthority},{FightsBox,groupChoices.fights}})
        SendMessageW(child(kv.first),BM_SETCHECK,kv.second?BST_CHECKED:BST_UNCHECKED,0);
    label(PageGroup,269,L"Skipping a cutscene:");control(PageGroup,CutsceneSkip,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    label(PageGroup,279,L"Watching a friend's cutscene:");control(PageGroup,CutsceneWatch,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    label(PageGroup,270,L"Waiting for votes (10 to 120 s)");control(PageGroup,CutsceneVote,L"EDIT",std::to_wstring(groupChoices.cutsceneVote).c_str(),ES_NUMBER|ES_AUTOHSCROLL);SendMessageW(child(CutsceneVote),EM_SETLIMITTEXT,3,0);
    label(PageGroup,277,L"Players enter within (10 to 600 s)");control(PageGroup,CutsceneWindow,L"EDIT",std::to_wstring(groupChoices.cutsceneWindow).c_str(),ES_NUMBER|ES_AUTOHSCROLL);SendMessageW(child(CutsceneWindow),EM_SETLIMITTEXT,3,0);
    label(PageGroup,264,L"Other players' characters far away (saves frame rate; 0 means never)");
    label(PageGroup,265,L"Simplified beyond (m)");control(PageGroup,BodyDetail,L"EDIT",std::to_wstring(groupChoices.bodyDetail).c_str(),ES_NUMBER|ES_AUTOHSCROLL);SendMessageW(child(BodyDetail),EM_SETLIMITTEXT,5,0);
    label(PageGroup,266,L"Hidden beyond (m)");control(PageGroup,BodyHide,L"EDIT",std::to_wstring(groupChoices.bodyHide).c_str(),ES_NUMBER|ES_AUTOHSCROLL);SendMessageW(child(BodyHide),EM_SETLIMITTEXT,5,0);
    // The built features that had no control, and the key choices. A caption says "(everyone)" where the whole group must choose
    // the same and "Unfinished" where something is missing (options_text.cpp has what); the help strip has the rest.
    heading(PageGroup,HNewTest,L"New \u2014 please test");heading(PageGroup,HHelping,L"Helping each other");heading(PageGroup,HSeeing,L"Seeing each other");heading(PageGroup,HWorld,L"The shared world");heading(PageGroup,HFights,L"Fights and bosses");heading(PageGroup,HKeys,L"Keys");
    control(PageGroup,GroupPullFree,L"BUTTON",L"Help a caught player struggle free (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupCarry,L"BUTTON",L"Carry a player who is down: H (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupLoad,L"BUTTON",L"Load cargo onto a friend's vehicle: hand-over key (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GestureBox,L"BUTTON",L"Gestures: number pad 1 to 5",BS_AUTOCHECKBOX);
    control(PageGroup,GroupRoster,L"BUTTON",L"Player list: hold O",BS_AUTOCHECKBOX);
    control(PageGroup,GroupScan,L"BUTTON",L"Share Odradek scans (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupMarkers,L"BUTTON",L"Share map pins (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupSignals,L"BUTTON",L"Signals of players near (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupShout,L"BUTTON",L"Shouts (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupRescue,L"BUTTON",L"Blood for a player who is down: N (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,LostCargoNotices,L"BUTTON",L"Lost cargo notices (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupMaterials,L"BUTTON",L"Materials and repairs together (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupSigns,L"BUTTON",L"Signs at once (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,StoryPanel,L"BUTTON",L"Story orders on screen: strip and group panel",BS_AUTOCHECKBOX);
    control(PageGroup,CaseMarkers,L"BUTTON",L"Story cases on the map",BS_AUTOCHECKBOX);
    control(PageGroup,StatusScreen,L"BUTTON",L"Mod status screen (F5)",BS_AUTOCHECKBOX);
    control(PageGroup,OverlayBox,L"BUTTON",L"Drawing over the game",BS_AUTOCHECKBOX);
    control(PageGroup,GroupMenuBox,L"BUTTON",L"Group menu",BS_AUTOCHECKBOX);
    control(PageGroup,GroupMenuNews,L"BUTTON",L"What happened while I was away",BS_AUTOCHECKBOX);
    control(PageGroup,RuinedCargo,L"BUTTON",L"Ruined story packages can be replaced",BS_AUTOCHECKBOX);
    control(PageGroup,FinishMyself,L"BUTTON",L"Hand in story orders myself",BS_AUTOCHECKBOX);
    control(PageGroup,PeopleOnWay,L"BUTTON",L"People on the way",BS_AUTOCHECKBOX);
    control(PageGroup,KeepOwnLook,L"BUTTON",L"Keep my own look in the host's save",BS_AUTOCHECKBOX);
    control(PageGroup,StoryCatchUp,L"BUTTON",L"Tell me when the group is further on",BS_AUTOCHECKBOX);
    control(PageGroup,StoryOffer,L"BUTTON",L"Offer my story to the group",BS_AUTOCHECKBOX);
    control(PageGroup,SkipBtCamera,L"BUTTON",L"No camera swing at BTs",BS_AUTOCHECKBOX);
    control(PageGroup,HideTips,L"BUTTON",L"No tip cards",BS_AUTOCHECKBOX);
    control(PageGroup,SkipResults,L"BUTTON",L"Pages after a delivery go by themselves",BS_AUTOCHECKBOX);
    control(PageGroup,SkipLoadingWait,L"BUTTON",L"Loading screens close by themselves",BS_AUTOCHECKBOX);
    control(PageGroup,SkipKnownScenes,L"BUTTON",L"Skip scenes the game repeats",BS_AUTOCHECKBOX);
    control(PageGroup,SkipAllScenes,L"BUTTON",L"Skip every cutscene",BS_AUTOCHECKBOX);
    control(PageGroup,FewCargoLabels,L"BUTTON",L"Fewer labels on loaded cargo",BS_AUTOCHECKBOX);
    control(PageGroup,NoCargoLabels,L"BUTTON",L"No labels on loaded cargo",BS_AUTOCHECKBOX);
    control(PageGroup,RiderPose,L"BUTTON",L"Seated riders",BS_AUTOCHECKBOX);
    control(PageGroup,VehiclePush,L"BUTTON",L"Solid vehicles",BS_AUTOCHECKBOX);
    control(PageGroup,ParkedVehicles,L"BUTTON",L"Vehicles left for the others (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupVoidouts,L"BUTTON",L"Share voidout craters (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupFootpaths,L"BUTTON",L"Footpaths walked together (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupWear,L"BUTTON",L"Timefall wear in step (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupZiplines,L"BUTTON",L"Ziplines across players (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupBoard,L"BUTTON",L"Shared delivery board: P (everyone)",BS_AUTOCHECKBOX);
    control(PageGroup,GroupReplays,L"BUTTON",L"Boss Battle replays together (everyone)",BS_AUTOCHECKBOX);
    for(auto& e:ExtraControls)for(auto& x:launcher::extras())if(std::string(x.key)==e.second)SendMessageW(child(e.first),BM_SETCHECK,groupChoices.*x.field?BST_CHECKED:BST_UNCHECKED,0);
    control(PageGroup,KeysBox,L"BUTTON",L"Show and change the co-op keys",BS_AUTOCHECKBOX);showKeys=!groupChoices.ownKeys.empty();SendMessageW(child(KeysBox),BM_SETCHECK,showKeys?BST_CHECKED:BST_UNCHECKED,0);
    label(PageGroup,288,L"Choose another key for anything here. If one of the others has it already, the two change places. Every text of the mod then names your keys. It applies from the next game start.");
    for(size_t n=0;n<common::ownkeys::Count;++n){
        label(PageGroup,OwnKeyName+int(n),wtext(std::string(common::ownkeys::Keys[n].what)+":").c_str());control(PageGroup,OwnKeyList+int(n),L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
        for(auto& c:common::ownkeys::choices())SendMessageW(child(OwnKeyList+int(n)),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wtext(c.name).c_str()));
        controlNames[OwnKeyList+int(n)]="KeysBox";label(PageGroup,OwnKeyNote+int(n),L"");ui::kind(child(OwnKeyNote+int(n)),ui::Kind::Caption);}
    showKeyLists();
    label(PageGroup,274,L"Key for the job board:");label(PageGroup,275,L"Key to shove in a hostile race:");
    label(PageGroup,276,L"");label(PageGroup,289,L"");for(int id:{276,289})ui::kind(child(id),ui::Kind::Caption);
    control(PageGroup,BoardKey,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);control(PageGroup,HostileKey,L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL);
    for(int id:{BoardKey,HostileKey}){   // the keys of group_features.h keyOptions(), Off first
        SendMessageW(child(id),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(L"Off"));int sel=0,at=1;
        for(auto& o:launcher::keyOptions()){SendMessageW(child(id),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wtext(o.label).c_str()));if(o.vk==(id==BoardKey?groupChoices.jobBoardKey:groupChoices.hostileKey))sel=at;++at;}
        SendMessageW(child(id),CB_SETCURSEL,sel,0);}
    control(PageGroup,KeysReset,L"BUTTON",L"Back to the usual keys");
    label(PageGroup,267,L"The line under a setting says what your present choice means. \"Everyone\" means it only works between players who both have it on.");
    control(PageAbout,WhatsNew,L"BUTTON",L"What is new");control(PageAbout,Guide,L"BUTTON",L"How to play with friends (F1)");control(PageAbout,Discord,L"BUTTON",L"Ask on Discord");control(PageAbout,Home,L"BUTTON",L"Project and issue tracker");control(PageAbout,Diagnose,L"BUTTON",L"Send diagnostics");control(PageAbout,Remove,L"BUTTON",L"Remove OpenStrand from the game");
    label(PageAbout,UpdateNote,L"");control(PageAbout,UpdateCheck,L"BUTTON",L"Check for updates");control(PageAbout,UpdateInstall,L"BUTTON",L"Download and install");control(PageAbout,UpdateSkip,L"BUTTON",L"Skip this version");
    control(PageAbout,UpdateAuto,L"BUTTON",L"Check for updates once a day",BS_AUTOCHECKBOX);SendMessageW(child(UpdateAuto),BM_SETCHECK,updateSettings.check?BST_CHECKED:BST_UNCHECKED,0);
    control(PageAbout,UpdatePre,L"BUTTON",L"Also offer pre-releases (release candidates)",BS_AUTOCHECKBOX);SendMessageW(child(UpdatePre),BM_SETCHECK,updateSettings.prereleases?BST_CHECKED:BST_UNCHECKED,0);
    for(size_t n=0;n<ad::settings().size();++n){label(PageGroup,EffectBase+int(n),L"");ui::kind(child(EffectBase+int(n)),ui::Kind::Caption);}
    for(auto& l:StyleLists){auto x=ad::setting(l.second);for(auto& v:x->values)SendMessageW(child(l.first),CB_ADDSTRING,0,reinterpret_cast<LPARAM>(wtext(ad::listLabel(*x,v)).c_str()));}
    showChoices();ui::kind(child(298),ui::Kind::Caption);showCharacter();
    // Look: group headings, quiet descriptions, the segmented choice, what the status lines are.
    heading(PageSaves,HSaves,L"Co-op saves");heading(PageSaves,HTests,L"Test saves");
    heading(PageChallenges,HMake,L"Make a challenge");heading(PageChallenges,HRun,L"Run a challenge");heading(PageChallenges,HRuns,L"Your runs");
    heading(PageJobs,HJobs,L"Jobs on your server");heading(PageJobs,HJobImport,L"A job somebody sent you: paste its link or its text");
    heading(PageSettings,HGame,L"Game");heading(PageSettings,HGroup,L"Hosting and joining");heading(PageSettings,HVoice,L"Voice");heading(PageSettings,HLinks,L"Invite links");
    heading(PageGroup,HMine,L"My character");heading(PageGroup,HVeteran,L"I have played this before");heading(PageGroup,HStory,L"Story");heading(PageGroup,HTogether,L"Playing together");heading(PageGroup,HCutscenes,L"Cutscenes");heading(PageGroup,HOthers,L"Other characters");
    for(int id:std::initializer_list<int>{260,263,264,267,276,StyleNote})dim(id);
    ui::kind(child(StyleWho),ui::Kind::Heading);ui::kind(child(PortFx),ui::Kind::Caption);ui::kind(child(StyleForAllFx),ui::Kind::Caption);ui::kind(child(StyleWatch),ui::Kind::Status);ui::tone(child(StyleWatch),th::Tone::Warn);
    heading(PageAbout,HAbout,L"About");heading(PageAbout,HUpdates,L"Updates");heading(PageAbout,HHelp,L"Help and support");
    ui::kind(child(CoopRules),ui::Kind::Heading);headingIds.push_back(CoopRules);
    for(int id:std::initializer_list<int>{202,203,210,211,212,213,220,222,224,230,240,242,243,244,251,JInfo,JQueued,JNote,PubNote,UpdateNote})dim(id);
    for(int id:std::initializer_list<int>{StyleStory,StyleTogether,StyleOwn})ui::role(child(id),ui::Role::Card);
    for(int id:{int(Host),int(Join),int(Solo),int(PubChoice),int(Normal),int(HostShared),int(HostOwn),int(OnlineReady),int(OnlineOwn),int(WayMatches),int(WayDeliver),int(WayPeople),int(WayBuild)})ui::role(child(id),ui::Role::Card);
    ui::role(child(StepBack),ui::Role::Quiet);ui::kind(child(StepTitle),ui::Kind::Title);ui::kind(child(NameFx),ui::Kind::Caption);dim(HostShareLine);dim(HostAsks);dim(OnlineSaveNote);
    for(auto& [id,page]:SubPages)ui::role(child(id),ui::Role::Tile);
    ui::kind(child(Status),ui::Kind::Status);for(int id:{int(PubNote),int(UpdateNote),int(JNote),int(CrashNote),int(MainNowLine)})ui::kind(child(id),ui::Kind::Status);
    ui::role(child(Remove),ui::Role::Danger);
    helpTexts[PagePlay]=L"";
}
}
// What the controls say now, for the face. Places in logical pixels, from the page's own corner.
std::string narrowText(HWND c){return utf8(text(c));}
void faceNodes(HWND parent,const std::vector<HWND>& all,float left,float top,face::View& out){
    static std::map<int,std::string> words;   // the help texts do not change
    RECT base;GetClientRect(parent,&base);
    for(HWND c:all){
        const auto style=GetWindowLongPtrW(c,GWL_STYLE);if(!(style&WS_VISIBLE))continue;
        const auto k=ui::className(c);const int id=GetDlgCtrlID(c);face::Node n;n.id=id;
        RECT r=rectOf(c);if(parent!=window){GetWindowRect(c,&r);MapWindowPoints(nullptr,parent,reinterpret_cast<POINT*>(&r),2);}
        n.at={float(ui::lg(r.left))-left,float(ui::lg(r.top))-top,float(ui::lg(r.right-r.left)),float(ui::lg(r.bottom-r.top))};
        n.enabled=IsWindowEnabled(c)!=0;
        if(k!=L"ListBox"&&k!=L"ComboBox")n.text=narrowText(c);
        if(parent==window&&k!=L"Static"){auto i=words.find(id);if(i==words.end())i=words.emplace(id,helpOf(c)).first;n.help=i->second;}
        else if(k!=L"Static"&&popup&&popup->h==parent&&popup->help)n.help=popup->help(c);
        if(k==L"Static"){
            if(n.text.empty())continue;
            if(auto i=ui::state().cards.find(c);i!=ui::state().cards.end()){n.is=face::Is::Fact;n.sub=utf8(i->second.sub);n.icon=uint16_t(i->second.icon);out.nodes.push_back(std::move(n));continue;}
            const auto kind=ui::kindOf(c);n.is=kind==ui::Kind::Title?face::Is::Title:kind==ui::Kind::Heading?face::Is::Heading:kind==ui::Kind::Caption||kind==ui::Kind::Help?face::Is::Caption:face::Is::Label;
            if(kind==ui::Kind::Dim)n.tone=face::Tone::Dim;
            if(auto i=ui::state().tones.find(c);i!=ui::state().tones.end())n.tone=i->second==th::Tone::Good?face::Tone::Good:i->second==th::Tone::Warn?face::Tone::Warn:i->second==th::Tone::Bad?face::Tone::Bad:n.tone;
        }else if(k==L"Button"){
            const auto type=style&BS_TYPEMASK;const auto role=ui::roleOf(c);n.checked=SendMessageW(c,BM_GETCHECK,0,0)==BST_CHECKED;
            if(role==ui::Role::Card||role==ui::Role::Tile){n.is=face::Is::Card;if(auto i=ui::state().cards.find(c);i!=ui::state().cards.end()){n.sub=utf8(i->second.sub);n.tag=utf8(i->second.tag);n.icon=uint16_t(i->second.icon);}}
            else if(type==BS_AUTOCHECKBOX||type==BS_CHECKBOX)n.is=face::Is::Check;else if(type==BS_AUTORADIOBUTTON||type==BS_RADIOBUTTON)n.is=face::Is::Radio;
            else n.is=role==ui::Role::Primary?face::Is::Primary:role==ui::Role::Danger?face::Is::Danger:role==ui::Role::Quiet?face::Is::Back:face::Is::Button;
            if(n.is==face::Is::Button&&type==BS_DEFPUSHBUTTON&&n.text!="Close")n.is=face::Is::Primary;
        }else if(k==L"Edit"){
            n.is=style&ES_READONLY?face::Is::Text:face::Is::Field;n.theirs=n.id==JDetails;n.lines=(style&ES_MULTILINE)!=0;n.number=(style&ES_NUMBER)!=0;n.most=size_t(SendMessageW(c,EM_GETLIMITTEXT,0,0));if(n.most>32000)n.most=0;
            for(size_t at=0;(at=n.text.find('\r',at))!=std::string::npos;)n.text.erase(at,1);
        }else if(k==L"ComboBox"){
            n.is=face::Is::Combo;n.selected=int(SendMessageW(c,CB_GETCURSEL,0,0));const int count=int(SendMessageW(c,CB_GETCOUNT,0,0));
            for(int i=0;i<count;++i){const auto size=SendMessageW(c,CB_GETLBTEXTLEN,WPARAM(i),0);std::wstring w(size_t(std::max<LRESULT>(0,size))+1,0);SendMessageW(c,CB_GETLBTEXT,WPARAM(i),reinterpret_cast<LPARAM>(w.data()));w.resize(wcslen(w.c_str()));n.items.push_back(utf8(w));}
            if(auto i=ui::state().hints.find(c);i!=ui::state().hints.end())n.hint=utf8(i->second);
        }else if(k==L"ListBox"){
            n.is=face::Is::List;n.many=(style&(LBS_MULTIPLESEL|LBS_EXTENDEDSEL))!=0;const int count=int(SendMessageW(c,LB_GETCOUNT,0,0));
            for(int i=0;i<count;++i){const auto size=SendMessageW(c,LB_GETTEXTLEN,WPARAM(i),0);std::wstring w(size_t(std::max<LRESULT>(0,size))+1,0);SendMessageW(c,LB_GETTEXT,WPARAM(i),reinterpret_cast<LPARAM>(w.data()));w.resize(wcslen(w.c_str()));n.items.push_back(utf8(w));if(n.many&&SendMessageW(c,LB_GETSEL,WPARAM(i),0)>0)n.chosen.push_back(i);}
            if(!n.many)n.selected=int(SendMessageW(c,LB_GETCURSEL,0,0));
        }else continue;
        if(k==L"ListBox"||k==L"ComboBox"||k==L"Edit")n.at={n.at.x-2,n.at.y-2,n.at.w+4,n.at.h+4};   // the border the controls draw around themselves
        out.nodes.push_back(std::move(n));}
}
constexpr int FaceGame=2100,FaceDetails=2101,FaceNews=2102,FaceNewsSeen=2103,FaceDay=2104,FaceStartSeen=2105,FaceGuideSeen=2106;bool faceDetails=false;
void showGame(){   // brings the game's window to the front
    EnumWindows([](HWND h,LPARAM)->BOOL{
        if(!IsWindowVisible(h)||GetWindow(h,GW_OWNER))return TRUE;DWORD pid=0;GetWindowThreadProcessId(h,&pid);const HANDLE p=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);if(!p)return TRUE;
        wchar_t path[MAX_PATH*2]={};DWORD n=MAX_PATH*2;const bool ok=QueryFullProcessImageNameW(p,0,path,&n);CloseHandle(p);const auto name=fs::path(path).filename().wstring();
        if(!ok||(_wcsicmp(name.c_str(),L"ds.exe")&&_wcsicmp(name.c_str(),L"DeathStranding.exe")))return TRUE;
        if(IsIconic(h))ShowWindow(h,SW_RESTORE);SetForegroundWindow(h);return FALSE;},0);}
bool faceHome(){return selectedTab==PagePlay&&atHome;}
face::Scene faceScene(){
    face::Scene s;s.tabs={{"Play",0xE768},{"Saves",0xE74E},{"Settings",0xE713},{"More",0xE712}};s.tab=tabOf(selectedTab);s.version="Version "+std::string(COOP_VERSION);for(auto& l:common::tongue::languages())if(l.code==common::tongue::code())s.tongue=l.own;
    if(updateOffer)s.update=updateOffer->tag;
    s.box=faceBox;s.calm=gameWasUp;fw::still(gameWasUp);s.focus=std::exchange(faceFocus,0);
    static bool wasUp=false;if(gameWasUp!=wasUp){wasUp=gameWasUp;faceDetails=false;}
    if(gameWasUp&&selectedTab==PagePlay&&!faceDetails){auto& p=s.playing;p.on=true;const bool hosts=share.active||choice==0;
        p.title="You are playing";p.text=hosts?"Leave this window open while you play. Your friends join with your invite.":"Leave this window open while you play.";
        if(choice==4)p.text=normalSaid.empty()?"The normal game, with your own saves. You can close this window.":normalSaid;
        if(choice==3){p.text="Leave this window open while you play. In the game, F11 finds something to play.";p.players=std::max(0,mainNow.online);}
        if(choice==0&&hosts){const auto routes=inviteRoutes();if(!routes.empty())p.text+=" "+launcher::reach::inviteLine(launcher::reach::of(routes),routerNow(),steamHostNumber()!=0);if(const auto now=hostLinkLine();!now.empty())p.text+=" "+now;}
        p.link=!linkLine.empty()?linkLine:startWatch.says();p.does={{FaceGame,"Back to the game"}};if(choice==0)p.does.push_back({Copy,"Copy invite"});p.does.push_back({FaceDetails,"Details"});}
    if(selectedTab>=PageSettings)for(auto& [id,page]:SubPages)if(tabOf(page)==tabOf(selectedTab))s.parts.push_back({id,narrowText(child(id)),page==selectedTab});
    static const char* names[]={"Play","Saves","Settings","Settings","More","More","More"};s.page.title=names[std::clamp(selectedTab,0,int(Pages)-1)];
    if(faceHome()){
        s.page.title="What do you want to do?";auto& h=s.home;h.on=true;h.nameId=Name;h.name=narrowText(child(Name));h.story=playLine.rfind("Playing: ",0)==0?playLine.substr(9):playLine;
        if(const auto told=startWatch.says();!told.empty()){h.news=told;h.answersTo={{FaceStartSeen,"Dismiss"}};}
        else if(crashCard.show){h.news=crashCard.text;h.answersTo={{CrashSend,"Send diagnostics"},{CrashDismiss,"Dismiss"}};}
        else if(newsDue){h.good=true;h.news="OpenStrand "+std::string(COOP_VERSION)+" is here.";h.answersTo={{FaceNews,"What is new"},{FaceNewsSeen,"Dismiss"}};}
        const bool played=ownSave().has_value();
        if(h.news.empty()&&!played&&!saved.guideSeen){h.good=true;h.news="First time here? How to play with friends, step by step";h.answersTo={{FirstTime,"Show the steps"},{FaceGuideSeen,"Dismiss"}};}auto mode=[&](int id,int c,const char* name,const char* words,uint16_t icon){h.modes.push_back({id,name,words,(played||c==4)&&choice==c?"Last time":"",icon});};
        mode(PubChoice,3,"Play online","Matches, deliveries and fights with everyone on the main server. No invite needed.",0xE774);mode(Host,0,"Host a game","Play your story with friends. You get an invite to send.",0xE716);
        mode(Join,1,"Join a friend","Paste the invite your friend sent you.",0xE8FA);mode(Solo,2,"Play solo","Your co-op story on your own. Press F6 in the game to build jobs.",0xE77B);
        mode(Normal,4,"The normal game","Your own saves, online as usual, plus the comfort switches you like.",0xE7FC);
        if(mainSeen){h.online=pl::mainLine(mainNow);h.answers=mainNow.why.empty();h.players=mainNow.online;if(!h.answers)h.online="The main server does not answer now";
            if(!mainNow.day.id.empty()){h.day=mainNow.day.name;h.dayId=FaceDay;h.dayBest=mainNow.day.best.empty()?"Job of the day":"Job of the day. Best: "+mainNow.day.best;}}
    }else{std::vector<HWND> shown;for(auto c:controls[selectedTab]){const int id=GetDlgCtrlID(c);bool part=false;for(auto& x:SubPages)part|=x.first==id;if(!part)shown.push_back(c);}
        faceNodes(window,shown,float(X0),float(contentTop-scrollY[selectedTab]),s.page);}
    for(HWND h:facePopups){face::View v;v.title=narrowText(h);RECT r;GetClientRect(h,&r);std::vector<HWND> all;for(HWND c=GetWindow(h,GW_CHILD);c;c=GetWindow(c,GW_HWNDNEXT))all.push_back(c);
        std::reverse(all.begin(),all.end());faceNodes(h,all,20,14,v);float w=0,low=0;for(auto& n:v.nodes){w=std::max(w,n.at.x+n.at.w);low=std::max(low,n.at.y+n.at.h);}v.w=std::min(float(ui::lg(r.right))-40,w);v.h=low;s.over.push_back(std::move(v));}
    return s;}
HWND faceControl(int id){return GetDlgItem(facePopups.empty()?window:facePopups.back(),id);}
void faceDid(const face::Act& a){
    using W=face::Act;const HWND parent=facePopups.empty()?window:facePopups.back();
    try{
        if(a.what==W::Yes||a.what==W::No){if(faceBox.on)faceAnswer=a.what==W::Yes?1:2;return;}
        if(faceBox.on)return;
        if(a.what==W::Close){if(popup){popup->result=0;popup->done=true;}return;}
        if(facePopups.empty()){
            if(a.what==W::Tab){if(a.index==0)goHome();switchTab(pageOfTab(a.index));return;}
            if(a.what==W::Part){for(auto& [id,page]:SubPages)if(id==a.id)switchTab(page);return;}
            if(a.what==W::Tongue){chooseLanguage();return;}
            if(a.what==W::Update){startUpdateDownload(false);return;}
            if(a.id==FaceGame){showGame();return;}if(a.id==FaceDetails){faceDetails=true;return;}if(a.id==FaceNews){whatIsNew();return;}if(a.id==FaceNewsSeen){newsRead();return;}if(a.id==FaceGuideSeen){saved.guideSeen=true;saveSettings();return;}if(a.id==FaceStartSeen){startWatch.stop();return;}
            if(a.id==FaceDay&&!mainNow.day.id.empty()){openJobId=mainNow.day.id;openJobName=mainNow.day.name;goStep(3);render();return;}}
        const HWND c=faceControl(a.id);if(!c||!IsWindowEnabled(c))return;
        const auto k=ui::className(c);auto tell=[&](UINT code){SendMessageW(parent,WM_COMMAND,MAKEWPARAM(a.id,code),reinterpret_cast<LPARAM>(c));};
        if(a.what==W::Click&&k==L"Edit"){if(a.pad)typeWithPad(c);return;}
        if(a.what==W::Click){   // as the button class does it itself: its mark first, then the word to the window
            const auto type=GetWindowLongPtrW(c,GWL_STYLE)&BS_TYPEMASK;
            if(type==BS_AUTOCHECKBOX)SendMessageW(c,BM_SETCHECK,SendMessageW(c,BM_GETCHECK,0,0)==BST_CHECKED?BST_UNCHECKED:BST_CHECKED,0);
            if(type==BS_AUTORADIOBUTTON){for(HWND g=GetNextDlgGroupItem(parent,c,FALSE);g&&g!=c;g=GetNextDlgGroupItem(parent,g,FALSE))if((GetWindowLongPtrW(g,GWL_STYLE)&BS_TYPEMASK)==BS_AUTORADIOBUTTON)SendMessageW(g,BM_SETCHECK,BST_UNCHECKED,0);SendMessageW(c,BM_SETCHECK,BST_CHECKED,0);}
            tell(BN_CLICKED);}
        else if(a.what==W::Type)SetWindowTextW(c,wtext(a.text).c_str());   // tells the window itself (EN_CHANGE)
        else if(a.what==W::Pick){SendMessageW(c,CB_SETCURSEL,WPARAM(a.index),0);tell(CBN_SELCHANGE);}
        else if(a.what==W::Choose){if(GetWindowLongPtrW(c,GWL_STYLE)&(LBS_MULTIPLESEL|LBS_EXTENDEDSEL)){SendMessageW(c,LB_SETSEL,FALSE,-1);for(int r:a.rows)SendMessageW(c,LB_SETSEL,TRUE,r);}else SendMessageW(c,LB_SETCURSEL,WPARAM(a.index),0);tell(LBN_SELCHANGE);}
    }catch(const std::exception& e){error(e);}
}
// The controls laid out for the room the face has; its page scrolls by itself.
void faceSized(float w,float h){
    const auto c=face::content(w,h,false);RECT r{0,0,ui::px(int(c.w)+2*X0),ui::px(int(c.h)+th::sizes.header+th::sizes.margin/2+4+th::sizes.help)};
    AdjustWindowRectEx(&r,DWORD(GetWindowLongPtrW(window,GWL_STYLE)),FALSE,DWORD(GetWindowLongPtrW(window,GWL_EXSTYLE)));SetWindowPos(window,nullptr,0,0,r.right-r.left,r.bottom-r.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);render();}
bool faceWanted(){
    BOOL reader=FALSE;SystemParametersInfoW(SPI_GETSCREENREADER,0,&reader,0);
    return !classicLook&&!reader&&!ui::pal().highContrast;}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR,int showCommand){
    {int n=0;auto v=CommandLineToArgvW(GetCommandLineW(),&n);if(v&&n>=3&&std::wstring(v[1])==L"--steam-link")return launcher::steamlink::run(v[2],n>3);if(v)LocalFree(v);}   // the link through Steam: no window, nothing of the launcher
    struct EndLog {~EndLog(){diagnostic.Close();}} endLog;
    try {
        // The data folder under the project's earlier name moves to %LOCALAPPDATA%\OpenStrand before anything opens the
        // new one (install.h migrateData). Not for a lab or test copy (--dev-direct, --data-dir): it never uses the
        // player's folder. Headless calls go on whatever happened; the window stops while the move cannot be done.
        install::Migration migration;bool headless=false;
        {int n=0;auto v=CommandLineToArgvW(GetCommandLineW(),&n);bool lab=false;
         for(int i=1;v&&i<n;++i){std::wstring a=v[i];lab|=a==L"--dev-direct"||a==L"--data-dir";
             headless|=(i==1&&a==L"--setup")||a==L"--register-protocol"||a==L"--diagnostics"||a==L"--diagnostics-zip"||a==L"--list-test-saves"||a==L"--use-test-save";}
         if(v)LocalFree(v);
         if(!lab)migration=install::migrateData(known(FOLDERID_LocalAppData),[]{return earlierProgramsRunning();});}
        {int n=0;auto v=CommandLineToArgvW(GetCommandLineW(),&n);   // Setup's verbs: no window, no network
         if(v&&n>=3&&std::wstring(v[1])==L"--setup"&&std::wstring(v[2])==L"window"){   // Setup's window; where it cannot be drawn, the earlier one
             fs::path data=known(FOLDERID_LocalAppData)/install::DataFolder;bool test=false;std::wstring from;std::vector<fs::path> given;for(int i=3;i+1<n;++i)if(std::wstring(v[i])==L"--data-dir"){data=v[++i];test=true;}else if(std::wstring(v[i])==L"--from")from=v[++i];else if(std::wstring(v[i])==L"--game-dir")given.push_back(v[++i]);
             settingsFile=data/"launcher.ini";try{saved.language=strand::iniGet(readIni(),"launcher","language");}catch(const std::exception&){}useLanguage();   // the one chosen in the launcher, else that of Windows
             LocalFree(v);const int c=setupwindow::open(instance,showCommand,data,test,given,migration);if(c>=0)return c;
             wchar_t self[32768],system[MAX_PATH];if(!GetModuleFileNameW(nullptr,self,32768)||!GetSystemDirectoryW(system,MAX_PATH))return install::Failed;
             const auto words=L"-NoProfile -ExecutionPolicy Bypass -STA -WindowStyle Hidden -File \""+(fs::path(self).parent_path()/L"installer-gui.ps1").wstring()+L"\" -SetupExe \""+from+L"\"";
             return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr,L"open",(std::wstring(system)+L"\\WindowsPowerShell\\v1.0\\powershell.exe").c_str(),words.c_str(),nullptr,SW_HIDE))>32?install::Ok:install::Failed;}
         if(v&&n>=2&&std::wstring(v[1])==L"--setup"){auto c=setupVerb(n,v,migration);LocalFree(v);return c;}
         if(v)LocalFree(v);}
        CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);WSADATA ws;if(WSAStartup(MAKEWORD(2,2),&ws))return 1;
        options.data=known(FOLDERID_LocalAppData)/install::DataFolder;
        // --data-dir (with --dev-direct, checked below) names the folder whose settings this launcher uses: read them from
        // there, not from the player's own co-op folder (a test copy took the player's last choice, Join, as its own).
        {int c=0;auto v=CommandLineToArgvW(GetCommandLineW(),&c);if(v){for(int i=1;i+1<c;++i)if(std::wstring(v[i])==L"--data-dir"){options.data=fs::path(v[i+1]);break;}LocalFree(v);}}
        settingsFile=options.data/"launcher.ini";
        auto maxMb=GetPrivateProfileIntW(L"launcher",L"max_log_mb",diag::DefaultMaxLogMb,settingsFile.c_str());
        if(!diag::ValidMaxLogMb(maxMb))maxMb=diag::DefaultMaxLogMb;
        if(diagnostic.Open(diag::DefaultLogsDir(),"launcher",maxMb))diag::crash::Install(diagnostic);
        launcher::swallowed().sink([](const std::string& line){diagnostic.Line(line);});   // every failure the launcher carries on after (swallow.h)
        {using M=install::Migration::Result;
         if(migration.result!=M::Nothing)diagnostic.Line("data folder: "+migration.message);
         if(!headless&&(migration.result==M::Busy||migration.result==M::Refused)){say(nullptr,wtext(migration.message).c_str(),L"OpenStrand",MB_OK|MB_ICONWARNING);return 1;}
         if(!headless&&migration.result==M::Partial&&!migration.moved.empty())say(nullptr,wtext(migration.message).c_str(),L"OpenStrand",MB_OK|MB_ICONINFORMATION);}
        // launcher.ini is UTF-8 (writeSettings): read as such, not through GetPrivateProfileStringW, which reads a file
        // without a byte-order mark in the ANSI code page (a game folder in D:\Spiele\Ä came back as D:\Spiele\Ã„).
        auto read=[&](const wchar_t* key,const wchar_t* fallback){try{auto v=strand::iniGet(readIni(),"launcher",utf8(key));return v.empty()?std::wstring(fallback):wtext(v);}catch(const std::exception& e){launcher::logSwallow(std::string("launcher.ini: reading ")+utf8(key),e);return std::wstring(fallback);}};
        player=read(L"name",L"Porter");gameFolder=read(L"game",defaultGame().c_str());
        choice=int(GetPrivateProfileIntW(L"launcher",L"choice",0,settingsFile.c_str()));if(choice<0||choice>4)choice=0;
        saved.language=utf8(read(L"language",L""));useLanguage();
        saved.onlineSave=utf8(read(L"online_save",L""));if(saved.onlineSave!="ready"&&saved.onlineSave!="own")saved.onlineSave.clear();
        saved.playAs=utf8(read(L"play_as",L""));if(!saved.playAs.empty())saved.playAs=on::Ways[on::wayOf(saved.playAs)].key;
        saved.newsSeen=utf8(read(L"news_seen",L""));{const bool before=!strand::iniGet(readIni(),"launcher","name").empty();newsDue=launcher::whatsnew::due(saved.newsSeen,COOP_VERSION,before);if(!newsDue)saved.newsSeen=COOP_VERSION;}   // kept with the next save
        saved.normalTold=GetPrivateProfileIntW(L"launcher",L"normal_told",0,settingsFile.c_str())!=0;saved.guideSeen=GetPrivateProfileIntW(L"launcher",L"guide_seen",0,settingsFile.c_str())!=0;
        saved.gameService=GetPrivateProfileIntW(L"launcher",L"game_service",0,settingsFile.c_str())!=0;saved.serviceTold=GetPrivateProfileIntW(L"launcher",L"service_told",0,settingsFile.c_str())!=0;
        port=GetPrivateProfileIntW(L"launcher",L"port",49000,settingsFile.c_str());if(port<launcher::MinHostPort||port>launcher::MaxHostPort)port=49000;
        hostSet=pf::hostSettings(readIni());
        try{auto kept=strand::iniGet(readIni(),"launcher","crash_seen_ms");if(!kept.empty())crashSeenMs=std::max(0LL,std::stoll(kept));}catch(const std::exception& e){launcher::logSwallow("launcher.ini: crash_seen_ms was dropped",e);crashSeenMs=0;}
        buildReceived=GetPrivateProfileIntW(L"launcher",L"build_received",1,settingsFile.c_str())!=0;   // on unless turned off
        {   // once, on the first start of this version: the new co-op features the settings file had turned off are turned on, and the player is told which
            launcher::advice::Upgrade up;
            try{const auto now=readIniForChange();up=launcher::advice::upgradeDefaults(now);if(up.ini!=now)atomicWrite(settingsFile,up.ini);}
            catch(const std::exception& e){diagnostic.Line(std::string("defaults upgrade: ")+e.what());up=launcher::advice::Upgrade{};}
            if(!up.turnedOn.empty()&&!headless)say(nullptr,wtext(launcher::advice::upgradeNotice(up.turnedOn)).c_str(),L"OpenStrand",MB_OK|MB_ICONINFORMATION);
        }
        quickChat=strand::iniGet(readIni(),"launcher","quick_chat")!="0";   // on unless turned off
        othersDrawn=std::min(unsigned(GetPrivateProfileIntW(L"launcher",L"others_drawn",int(GroupOthers),settingsFile.c_str())),32u);
        try{challenge=challenges::chosen(readIni());if(!challenge.empty())challenge=challenges::canonical(challenge);}catch(const std::exception& e){launcher::logSwallow("launcher.ini: the saved challenge was dropped",e);challenge.clear();}   // a damaged one is dropped
        publishJobs=GetPrivateProfileIntW(L"launcher",L"publish_jobs",0,settingsFile.c_str())!=0;
        saved.steamJoin=GetPrivateProfileIntW(L"launcher",L"steam_join",1,settingsFile.c_str())!=0;
        portMapping=GetPrivateProfileIntW(L"launcher",L"port_mapping",0,settingsFile.c_str())!=0;   // off unless turned on
        directorySetting=utf8(read(L"directory",L""));
        voiceSettings=ds::voice::settingsFromIni(readIni());
        updateSettings=update::settingsFromIni(readIni());
        groupChoices=launcher::groupChoicesFromIni(readIni());useOwnKeys();
        styleForAll=GetPrivateProfileIntW(L"launcher",L"style_for_all",1,settingsFile.c_str())!=0;styleWasSet=GetPrivateProfileIntW(L"launcher",L"style_was_set",0,settingsFile.c_str())!=0;
        showAll=GetPrivateProfileIntW(L"launcher",L"show_all_settings",0,settingsFile.c_str())!=0;   // an old show_advanced line is ignored (merged into it, v0.4.2)
        if(launcher::advice::fresh(readIni()))takeStyle(launcher::advice::Style::Story);   // a launcher that was never started begins with what is recommended
        {auto kept=utf8(read(L"group_policy",L"friends"));for(auto name:PolicyNames)if(kept==name)groupPolicy=name;}
        std::string listTests,useTest;bool listTestsOnly=false;   // --list-test-saves, --use-test-save ID
        bool registerOnly=false,devStart=false,diagnosticsOnly=false,diagnosticsZipOnly=false,devSessionGiven=false;std::string groupTarget;uint32_t devSession=1;
        std::string mainGiven;int groupMode=0;   // --play-online (3), --main-server ADDRESS:PORT:PREFIX:ID (a test copy); --group-host (1), --group-join INVITE-OR-ADDRESS (2)
        strand::Choices given;std::string strandReport;bool policyGiven=false;   // --strand-builds, --strand-old, --strand-policy FILE|-; --group-policy
        owner::Action ownerAction;std::string ownerReport;   // --owner-... (one action) and --owner-report FILE|-: the server owner's calls without the window
        std::string ownerError;   // reported in --owner-report, never in a dialog
        auto ownerKind=[&](const char* kind){if(!ownerAction.kind.empty()&&ownerAction.kind!=kind)ownerError="One --owner-... action at a time.";ownerAction.kind=kind;};
        int argc=0;auto argv=CommandLineToArgvW(GetCommandLineW(),&argc);if(!argv)throw std::runtime_error("Cannot read launcher arguments.");
        for(int i=1;i<argc;++i){std::wstring a=argv[i];auto value=[&](){if(++i>=argc)throw std::runtime_error("Missing launcher option value.");return std::wstring(argv[i]);};
            if(a==L"--dev-direct")options.direct=true;
            else if(a==L"--dev-steam-link")devSteamLink=true;   // with --dev-direct: this test copy uses the way through Steam (it holds the Steam that runs on this PC)
            else if(a==L"--classic")classicLook=true;   // the launcher's own controls, not the drawn face
            else if(a==L"--ui-preview")uiPreview=utf8(value());
            else if(a==L"--game-dir")gameFolder=value();
            else if(a==L"--data-dir")options.data=value();
            else if(a==L"--prepare-only")options.prepareOnly=true;
            else if(a==L"--dev-host-server")options.hostServer=true;   // with --prepare-only --group-host: the group's server is started as for a game (a test starts the game itself)
            else if(a==L"--register-protocol")registerOnly=true;
            else if(a==L"--diagnostics")diagnosticsOnly=true;
            else if(a==L"--diagnostics-zip")diagnosticsZipOnly=true;
            else if(a==L"--list-test-saves")listTestsOnly=true;
            else if(a==L"--use-test-save")useTest=utf8(value());
            else if(a==L"--test-saves-pack")testPackGiven=value();
            else if(a==L"--dev-start")devStart=true;
            else if(a==L"--dev-session"){auto v=utf8(value());if(v.empty()||v.size()>10||v.find_first_not_of("0123456789")!=std::string::npos||std::stoull(v)>UINT32_MAX)throw std::runtime_error("Invalid development session.");devSession=uint32_t(std::stoull(v));devSessionGiven=true;}
            else if(a==L"--publish-jobs")publishJobs=true;
            else if(a==L"--group-host")groupMode=1;
            else if(a==L"--group-undo")undoFirst=true;
            else if(a==L"--group-away"){awayAnswer=utf8(value());if(awayAnswer!="yes"&&awayAnswer!="no")throw std::runtime_error("--group-away takes yes or no");}
            else if(a==L"--group-split"){splitAnswer=utf8(value());if(splitAnswer!="group"&&splitAnswer!="other")throw std::runtime_error("--group-split takes group or other");}
            else if(a==L"--group-catch-up"){groupAnswer=utf8(value());if(groupAnswer!="yes"&&groupAnswer!="no")throw std::runtime_error("--group-catch-up takes yes or no");}
            else if(a==L"--play-online")groupMode=3;           // the main server, as the window's Play online
            else if(a==L"--main-server")mainGiven=utf8(value());
            else if(a==L"--group-join"){groupMode=2;groupTarget=utf8(value());}
            else if(a==L"--dev-client")choice=1;
            else if(a==L"--strand-builds")given.offerBuilds=utf8(value());
            else if(a==L"--strand-old")given.offerOld=utf8(value());
            else if(a==L"--strand-policy")strandReport=utf8(value());
            else if(a==L"--group-policy"){auto v=utf8(value());bool known=false;for(auto name:PolicyNames)known|=v==name;if(!known)throw std::runtime_error("--group-policy is friends, solo or public.");groupPolicy=v;policyGiven=true;}
            else if(a==L"--owner-list")ownerKind("list");
            else if(a==L"--owner-member"){ownerKind("member");ownerAction.target=utf8(value());ownerAction.value=utf8(value());}
            else if(a==L"--owner-remove"){ownerKind("remove");ownerAction.target=utf8(value());}
            else if(a==L"--owner-accept"){ownerKind("accept");ownerAction.target=utf8(value());}
            else if(a==L"--owner-reject"){ownerKind("reject");ownerAction.target=utf8(value());}
            else if(a==L"--owner-accept-player"){ownerKind("accept-player");ownerAction.target=utf8(value());}
            else if(a==L"--owner-reject-player"){ownerKind("reject-player");ownerAction.target=utf8(value());}
            else if(a==L"--owner-preset"){ownerKind("policy");ownerAction.preset=utf8(value());}
            else if(a==L"--owner-set"){ownerKind("policy");ownerAction.sets.push_back(utf8(value()));}
            else if(a==L"--owner-report")ownerReport=utf8(value());
            else if(a==L"--port"){auto raw=utf8(value());if(raw.size()<4||raw.size()>5||raw.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("Host port must be 1024..65435.");auto v=std::stoul(raw);if(v<launcher::MinHostPort||v>launcher::MaxHostPort)throw std::runtime_error("Host port must be 1024..65435.");port=unsigned(v);}
            else if(!pl::jobLink(utf8(a)).empty()){openJobId=pl::jobLink(utf8(a));openJobName.clear();choice=3;}
            else if(a.rfind(L"openstrand://",0)==0||a.rfind(L"deathstranding-coop://",0)==0){pasted=utf8(a);choice=1;}   // and the earlier name's links
            else throw std::runtime_error("Unknown launcher option.");
        }LocalFree(argv);
        if(!mainGiven.empty()&&(!options.direct||!pl::useMain(mainGiven)))throw std::runtime_error("--main-server ADDRESS:PORT:PREFIX:SERVERID goes with --dev-direct.");
        if(groupMode==3&&!devStart)throw std::runtime_error("--play-online goes with --dev-direct --dev-start.");
        if(groupMode==1)choice=0;
        if(groupMode==2){pasted=groupTarget;choice=1;}
        auto defaultData=known(FOLDERID_LocalAppData)/install::DataFolder;
        if(!equalPath(options.data,defaultData)||devStart)options.direct=true;   // --data-dir and --dev-start imply --dev-direct
        if(!headless&&!options.direct&&strand::iniGet(readIni(),"launcher","name").empty())player=wtext(launcher::firstName(steamName()));   // never chosen: as in Steam, in the field on the first page
        if((!given.offerBuilds.empty()||!given.offerOld.empty()||!strandReport.empty())&&!(devStart&&groupMode==2))throw std::runtime_error("--strand-builds, --strand-old and --strand-policy go with --dev-direct --dev-start --group-join.");
        if(policyGiven&&!(devStart&&groupMode==1))throw std::runtime_error("--group-policy goes with --dev-direct --dev-start --group-host.");
        if(options.hostServer&&!(devStart&&groupMode==1&&options.prepareOnly))throw std::runtime_error("--dev-host-server goes with --dev-direct --dev-start --prepare-only --group-host.");
        if((!ownerAction.kind.empty()||!ownerReport.empty())&&ownerError.empty()&&(!options.direct||devStart||groupMode||ownerAction.kind.empty()||ownerReport.empty()))
            ownerError="--owner-... is one action with --owner-report FILE (or -) and --dev-direct, without --dev-start.";
        // Headless owner calls: whatever goes wrong is in the report (exit 3), never a dialog nobody is there to close.
        auto ownerRefused=[&](const std::string& why){
            if(ownerReport.empty())throw std::runtime_error(why);
            json::Value r=json::Value::object();r.set("action",ownerAction.kind);r.set("ok",false);r.set("message",why);writeReport(ownerReport,r.dump()+"\n");return 3;};
        if(!ownerError.empty())return ownerRefused(ownerError);
        if(options.direct&&equalPath(options.data,defaultData)&&!environment(L"COOP_MODULE_INSTANCE").empty())options.data=environment(L"COOP_MODULE_INSTANCE");
        wchar_t self[32768];GetModuleFileNameW(nullptr,self,32768);executable=self;options.world=executable.parent_path()/L"openstrand-server.exe";
        if(registerOnly){registerHandler(executable);return 0;}
        // Playthroughs: opened before anything reads or changes a save. It finishes or rolls back a change that a crash of the
        // launcher interrupted, and never throws: when it cannot read its file, every change refuses and the game is not started.
        {pt::Config c;c.data=options.data;c.store=[]{return saveStore();};c.gameRunning=[]{return gameRunning(gameFolder,!options.direct);};store=std::make_unique<pt::Store>(std::move(c));store->open();
        options.handOver=ownHandOver;options.beforeStore=[](const Session* s){linksMakeWay(s&&s->steam);};
         if(!store->note().empty()){diagnostic.Line("playthroughs: "+store->note());}
         if(!store->error().empty()){diagnostic.Line("playthroughs: "+store->error());}
         ownStoryAgain();   // the launcher was closed while the game ran on the ready-made save
         refreshPlayLine();}
        // Headless: write the report and exit (no window), for a player who cannot get as far as the About tab.
        if(diagnosticsZipOnly){options.game=gameFolder;saveDiagnosticsZip();return 0;}
        if(diagnosticsOnly){options.game=gameFolder;saveDiagnostics();return 0;}
        // Headless test saves (testsaves.h): the list, or one set installed; the message to standard output (when
        // redirected) and the exit code: 0 done, 1 failed, 3 pack missing or damaged, 4 the game is running.
        if(listTestsOnly||!useTest.empty()){
            auto o=listTestsOnly?testsaves::listCommand(testPackPath())
                :testsaves::useCommand(testPackPath(),useTest,options.data,known(FOLDERID_LocalAppData),gameAccount(),backupAllowed(gameRunning(gameFolder)),std::time(nullptr));
            afterSavesChanged();
            auto line=o.message+(o.message.empty()||o.message.back()=='\n'?"":"\n");DWORD n=0;HANDLE out=GetStdHandle(STD_OUTPUT_HANDLE);
            if(out&&out!=INVALID_HANDLE_VALUE&&!WriteFile(out,line.data(),DWORD(line.size()),&n,nullptr))launcher::logSwallow("headless report: writing to standard output","Windows error "+std::to_string(GetLastError()));
            return o.code;
        }
        settingsFile=options.data/"launcher.ini";
        options.game=gameFolder;
        if(!ownerAction.kind.empty()){try{identity();}catch(const std::exception& e){return ownerRefused(e.what());}}   // a damaged player.key, reported
        else identity();
        if(!ownerAction.kind.empty()) {   // the server owner's call on the group server this launcher hosts, without the window
            Session s=chosenSession();s.group=Group::Host;s.ownerKey=world::identity::hex(keys.pub);
            if(!devSessionGiven&&!groupSecret)return ownerRefused("This launcher has hosted no group server yet: give its key with --dev-session N.");
            s.secret=devSessionGiven?devSession:groupSecret;
            json::Value report;
            try{auto t=targetOf(s);report=owner::run(t,strand::transport(t),ownerAction);}catch(const std::exception& e){return ownerRefused(e.what());}
            writeReport(ownerReport,report.dump()+"\n");
            return report.get("ok").boolean()?0:3;   // refused: no dialog
        }
        takeMenuWishes();   // changed in the game while no launcher ran
        if(undoFirst&&!(devStart&&groupMode))throw std::runtime_error("--group-undo goes with --dev-direct --dev-start and a group.");
        if(undoFirst&&store&&store->ok())diagnostic.Line(std::string("group story: the last save taken ")+(undoTake(store->active())?"was taken back":"could not be taken back"));
        if(devStart&&groupMode) {   // group play without the window: host the server, or join one by invite or by address
            requireStart();
            Session s=chosenSession();
            // As the window's Host a game: the server, the host's passes and story context, his save on the server before the game.
            if(groupMode==1){s.group=Group::Host;s.secret=devSessionGiven?devSession:groupKey();s.ownerKey=world::identity::hex(keys.pub);
                launchGame(options,s,[&](Session& prepared){hostIdentity(prepared);if(!options.prepareOnly||options.hostServer)shareBeforeStart(prepared);});openHostLink(s,!options.direct);jobLaunched(s);return 0;}
            else {
                cr_result r{};bool group=false;int kind=groupMode==3?int(CR_EMPTY):recognise(groupTarget,r,group);
                if(groupMode==3){const auto now=pl::lookAtMain([]{return int64_t(GetTickCount64());});diagnostic.Line("main server: "+pl::mainLine(now));if(!now.why.empty())return 3;
                    s.openJob=openJobId;s=pl::join(now.server,s,{true});s.mainServer=true;}
                else if(group&&(kind==CR_INVITE||kind==CR_LINK)){launcher::reach::addTyped(r.invite,groupTarget);std::string said,no;Session there;const bool found=reachGroup(r.invite,s,there,no);
                    if(!found&&!awayAnswer.empty()&&playAway(r.invite,said)){diagnostic.Line("group join: "+said);return awayAnswer=="yes"?0:3;}
                    if(!found)nobodyThere(r.invite,no);
                    s=there;}
                else if(!group&&kind==CR_ADDRESS&&!r.code[0]) {   // ADDRESS[:SERVER-PORT] with --dev-session as the group's key; not probed
                    ci_invite v{};v.secret=devSession;v.port=uint16_t(r.port?r.port:worldPort(s));v.n=1;v.route[0].kind=CI_LAN;memcpy(v.route[0].ip,r.ip,4);
                    if(std::string said;!awayAnswer.empty()&&groupRoute(v,probeServers(v))<0&&playAway(v,said)){diagnostic.Line("group join: "+said);return awayAnswer=="yes"?0:3;}
                    s=groupJoin(v,0,s);
                } else throw std::runtime_error("--group-join needs a group invite (DSG-...) or the server's numeric address.");
                // The server's rules and this player's choices before the game connects, without a window: the
                // remembered choices with the flags over them, sent (also with --prepare-only), and a report.
                if(groupMode==3&&onlinePick()==on::Pick::Ready)given.offerOld="no";
                auto t=targetOf(s);auto before=readIniForChange();auto j=strand::join(t,strand::transport(t),before,given);
                if(j.ini!=before)atomicWrite(settingsFile,j.ini);
                if(!strandReport.empty()){
                    const char* names[]={"ok","old","wrong-key","unreachable","bad"};
                    json::Value report=json::Value::object();report.set("fetched",names[int(j.fetched)]);report.set("start",j.start);report.set("message",j.message);report.set("account",j.target.account);report.set("keyed",j.keyed);
                    json::Value chosen=json::Value::object();chosen.set("offer_builds",j.choices.offerBuilds);chosen.set("offer_old",j.choices.offerOld);report.set("choices",chosen);
                    json::Value policy;try{if(!j.raw.empty())policy=json::parse(j.raw);}catch(const std::exception& e){launcher::logSwallow("reading the server rules of a join",e);}
                    report.set("policy",policy);writeReport(strandReport,report.dump()+"\n");}
                if(!j.start)return 3;   // refused: no game, no dialog
                strand::usePolicy(s,j.policy);
                if(j.keyed)strand::usePasses(s,j.passes);
                strand::useNoticeToken(s,j.passes);
                strand::useJobToken(s,j.passes);
                // As the window's join (joinSession): the story join first (the host's save the first time, then the player's own;
                // no question on that path), then the story context the game is told (story_shared for the group's playthrough).
                if(!j.policy.server.empty()){std::string said;const bool go=joinStory(s,j.policy,said);diagnostic.Line("group join story: "+(said.empty()?std::string("the active playthrough carries on"):said));if(!go)return 3;}
                launchGame(options,s,[&](Session& prepared){prepared.lookFromOther=loadsHostSave(gameAccount());prepared.hostGeneration=hostGenerationOf(gameAccount());prepareFinishContext(prepared,j.policy,false);});
                jobLaunched(s);return 0;
            }
            launchGame(options,s);jobLaunched(s);return 0;
        }
        if(devStart){requireStart();Session s=chosenSession();s.secret=devSession;launchGame(options,s);return 0;}   // solo
        INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_TAB_CLASSES|ICC_WIN95_CLASSES};InitCommonControlsEx(&cc);
        ui::start();ui::loadLogos(instance,110,111);ui::registerClasses(instance);
        WNDCLASSW cls{};cls.hInstance=instance;cls.lpszClassName=L"OpenStrandLauncher";cls.lpfnWndProc=procedure;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(1));RegisterClassW(&cls);
        window=CreateWindowExW(WS_EX_CONTROLPARENT,cls.lpszClassName,L"OpenStrand",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,960,770,nullptr,nullptr,instance,nullptr);if(!window)throw std::runtime_error("Cannot create launcher window.");
        {   // the DPI of the monitor the window is on: fonts, then the client size the pages are designed for (980 x 780 logical pixels)
            ui::state().dpi=th::sanitiseDpi(windowDpi(window));ui::loadFonts();ui::titleBar(window);
            static auto adjust=reinterpret_cast<BOOL(WINAPI*)(LPRECT,DWORD,BOOL,DWORD,UINT)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"user32.dll"),"AdjustWindowRectExForDpi")));
            RECT want{0,0,ui::px(th::DefaultWindowWidth),ui::px(th::DefaultWindowHeight)};
            if(adjust)adjust(&want,WS_OVERLAPPEDWINDOW,FALSE,WS_EX_CONTROLPARENT,UINT(ui::state().dpi));else AdjustWindowRectEx(&want,WS_OVERLAPPEDWINDOW,FALSE,WS_EX_CONTROLPARENT);
            RECT work;SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
            int w=std::min<int>(want.right-want.left,work.right-work.left),hgt=std::min<int>(want.bottom-want.top,work.bottom-work.top);
            SetWindowPos(window,nullptr,work.left+(work.right-work.left-w)/2,work.top+(work.bottom-work.top-hgt)/2,w,hgt,SWP_NOZORDER|SWP_NOACTIVATE);
        }
        buildControls();restyle();if(!pasted.empty()){set(Paste,wtext(pasted));goStep(1);}if(!openJobId.empty())goStep(3);initializing=false;
   // written now, so the line shows once
       crashCheck();render();
       if(faceWanted()){fw::Calls calls;calls.scene=faceScene;calls.act=faceDid;calls.sized=faceSized;calls.scaled=[](int dpi){applyDpi(dpi,nullptr);};calls.closing=[]{PostMessageW(window,WM_CLOSE,0,0);};calls.front=[]{if(!initializing)PostMessageW(window,WM_APP+2,0,0);};
           std::string why;if(!fw::open(instance,L"OpenStrand",1,1240,800,980,660,showCommand,calls,why))diagnostic.Line("the drawn face is not used: "+why);}
       if(!fw::on())ShowWindow(window,showCommand);if(!uiPreview.empty()&&options.direct)PostMessageW(window,WM_APP+3,0,0);SetTimer(window,1,100,nullptr);SetTimer(window,2,33,nullptr);        try{offerSetup(window);}catch(const std::exception& e){error(e);}
        if(!options.direct&&!options.prepareOnly&&update::due(updateSettings,int64_t(std::time(nullptr))))startUpdateCheck(false);   // lab copies and scripted runs never ask the network
        try{repairSaves(window);}catch(const std::exception& e){error(e);}
        if(!options.direct&&!options.prepareOnly)startPortCleanup();
        MSG msg;while(GetMessageW(&msg,nullptr,0,0)>0){
            try{
                if(msg.message==WM_KEYDOWN||msg.message==WM_LBUTTONDOWN)setRing(nullptr);   // the keyboard or mouse took over: no pad frame
                if(msg.message==WM_KEYDOWN&&msg.wParam==VK_F1){SendMessageW(window,WM_COMMAND,Guide,0);continue;}
                if(msg.message==WM_KEYDOWN&&msg.wParam==VK_ESCAPE){goHome();switchTab(PagePlay);continue;}
                if(msg.message==WM_KEYDOWN&&msg.wParam==VK_RETURN){auto focus=GetFocus();if(selectedTab==PagePlay&&!atHome&&focus==child(Paste)){primary();continue;}}
                if(!IsDialogMessageW(window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
                focusMoved();
            }catch(const std::exception& e){error(e);}
        }
        fw::close();update::stopFetching=true;stopVoice();stopPortMapping();WSACleanup();CoUninitialize();return 0;
    }catch(const std::exception& e){diagnostic.Line(std::string("fatal: ")+e.what());say(nullptr,wtext(e.what()).c_str(),L"OpenStrand",MB_OK|MB_ICONERROR);return 1;}
}
