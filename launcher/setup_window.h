#pragma once
// Setup's window: `openstrand.exe --setup window`, started by OpenStrand-Setup.exe from the unpacked package (../dist/installer.c). It is drawn by
// the launcher's face (face.h drawSetup) and decides nothing about files: install.h does, as for the verbs. The desktop shortcut, the invite
// links and the firewall are ../dist/openstrand-setup.ps1's (`options`), so the window and the verbs do the same there. On a PC where the face cannot be
// drawn the earlier window (installer-gui.ps1) opens instead. With --data-dir (tests) nothing outside that folder and
// the game folders given with --game-dir changes, and only those are looked at.
// Included by main.cpp, which has the launcher's helpers in scope.
#include <shobjidl.h>
namespace setupwindow {
using View=face::Setup;
struct Guard { CRITICAL_SECTION s;Guard(){InitializeCriticalSection(&s);}~Guard(){DeleteCriticalSection(&s);} };
struct Hold {   // the guard, for as long as this lives or until unlock()
    Guard& g;bool on=false;explicit Hold(Guard& of):g(of){lock();}~Hold(){if(on)unlock();}Hold(const Hold&)=delete;Hold& operator=(const Hold&)=delete;
    void lock(){EnterCriticalSection(&g.s);on=true;}void unlock(){on=false;LeaveCriticalSection(&g.s);} };
struct Work {
    Guard guard;View view;std::vector<install::Report> games;std::vector<fs::path> extra;HANDLE worker=nullptr;
    fs::path package,data;bool test=false,applying=false;std::wstring wanted;install::Migration migration;HWND h=nullptr;
} *w=nullptr;
// openstrand-setup.ps1 beside this program, without a window; its exit code and what it printed.
std::pair<int,std::string> script(const std::wstring& arguments){
    wchar_t system[MAX_PATH];if(!GetSystemDirectoryW(system,MAX_PATH))throw std::runtime_error("The Windows system folder is not available.");
    const auto shell=std::wstring(system)+L"\\WindowsPowerShell\\v1.0\\powershell.exe";std::wstring line=L"\""+shell+L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -File \""+(w->package/L"openstrand-setup.ps1").wstring()+L"\" "+arguments;
    SECURITY_ATTRIBUTES inherit{sizeof inherit,nullptr,TRUE};HANDLE read=nullptr,write=nullptr;if(!CreatePipe(&read,&write,&inherit,0))throw std::runtime_error("Windows could not start PowerShell.");SetHandleInformation(read,HANDLE_FLAG_INHERIT,0);
    STARTUPINFOW s{};s.cb=sizeof s;s.dwFlags=STARTF_USESTDHANDLES|STARTF_USESHOWWINDOW;s.wShowWindow=SW_HIDE;s.hStdOutput=s.hStdError=write;PROCESS_INFORMATION p{};
    const BOOL ok=CreateProcessW(shell.c_str(),line.data(),nullptr,nullptr,TRUE,CREATE_NO_WINDOW,nullptr,w->package.c_str(),&s,&p);CloseHandle(write);if(!ok){CloseHandle(read);throw std::runtime_error("Windows could not start PowerShell.");}
    std::string said;char part[4096];DWORD n=0;while(ReadFile(read,part,sizeof part,&n,nullptr)&&n)said.append(part,n);CloseHandle(read);
    WaitForSingleObject(p.hProcess,INFINITE);DWORD code=1;GetExitCodeProcess(p.hProcess,&code);CloseHandle(p.hThread);CloseHandle(p.hProcess);return {int(code),said};}
std::wstring quoted(const fs::path& p){auto t=p.wstring();while(!t.empty()&&(t.back()==L'\\'||t.back()==L'/'))t.pop_back();return L"\""+t+L"\"";}
fs::path installed(){return w->data/"app"/"openstrand.exe";}
bool ours(const install::Report& r){using S=install::State;return r.state==S::UpToDate||r.state==S::UpdateAvailable||r.state==S::NeedsRepair||r.installedBy=="setup";}
// The words for one folder, as the player reads them.
std::string number(const std::string& v){return v.size()>1&&v[0]=='v'?v.substr(1):v;}
bool stale(const install::Report& r){return r.state==install::State::UpdateAvailable||r.state==install::State::NeedsRepair;}
void describe(View& v,const install::Report* r){
    using S=install::State;v.ready=v.removable=false;v.tone=face::Tone::Dim;v.primary="Install";
    if(!r){v.title="Where is your game?";v.text="Setup did not find DEATH STRANDING DIRECTOR'S CUT. Choose the folder it is installed in: the one with ds.exe or DeathStranding.exe.";v.tone=face::Tone::Warn;return;}
    v.removable=ours(*r);const auto warn=[&](const char* title,std::string text){v.title=title;v.text=std::move(text);v.tone=face::Tone::Warn;};
    std::string problems;for(auto& p:r->problems)problems+=(problems.empty()?"":"\n")+p;
    switch(r->state){
    case S::NotInstalled:v.title="Add co-op to DEATH STRANDING";v.text="Setup found your game. Press Install: it takes a few seconds.";v.ready=true;break;
    case S::UpdateAvailable:v.title="Update OpenStrand";v.text="Version "+number(r->version)+" replaces "+(r->installedVersion.empty()?std::string("the one you have"):number(r->installedVersion))+". Your co-op saves and settings stay.";v.primary="Update";v.ready=true;break;
    case S::NeedsRepair:v.title="Repair OpenStrand";v.text="Some of its files are missing. Repair puts them back. Your co-op saves and settings stay.";v.primary="Repair";v.ready=true;break;
    case S::UpToDate:v.title="OpenStrand is installed";v.text="This is version "+number(r->installedVersion)+", the same as this Setup.";v.primary="Open OpenStrand";v.ready=fs::exists(installed());break;
    case S::ByModManager:v.title="Installed by a mod manager";v.text="Update or remove OpenStrand there. Setup leaves its files alone.";v.primary="Open OpenStrand";v.ready=fs::exists(installed());break;
    case S::UnsupportedBuild:warn("This version of the game does not work yet","OpenStrand needs the Director's Cut, Steam build 13300582, or the current Epic or Xbox version. On Steam: right-click the game, Properties, Betas: None; then Installed Files, Verify. Then press Look again.");break;
    case S::NotAGameFolder:warn("The game is not in this folder","Choose the folder that has ds.exe or DeathStranding.exe.");break;
    default:warn("Setup cannot install here yet",problems.empty()?"A file in the game folder is not OpenStrand's. Setup changes nothing.":problems);break;}
}
face::Found card(const install::Report& r){
    using S=install::State;face::Found f;const auto store=install::gameExe(r.game).store;f.store=store==install::Store::None?"Game folder":install::storeName(store);f.folder=utf8(r.game.wstring());
    f.usable=r.state==S::NotInstalled||r.state==S::UpToDate||r.state==S::UpdateAvailable||r.state==S::NeedsRepair||r.state==S::ByModManager;
    f.state=r.state==S::NotInstalled?"Ready to install":r.state==S::UpToDate?"Installed":r.state==S::UpdateAvailable?"Update ready":r.state==S::NeedsRepair?"Needs repair":r.state==S::ByModManager?"Mod manager":r.state==S::UnsupportedBuild?"Other version":r.state==S::NotAGameFolder?"No game here":"Needs attention";return f;}
std::string trimmed(std::string s){while(!s.empty()&&std::isspace(static_cast<unsigned char>(s.back())))s.pop_back();return s;}
void failed(const std::string& why){Hold l(w->guard);w->view.stage=View::Ready;w->view.box={true,"That did not work",why,"OK","",face::Tone::Bad};}
void finish(){if(!w->worker)return;WaitForSingleObject(w->worker,INFINITE);CloseHandle(w->worker);w->worker=nullptr;}
void run(std::function<void()> work){
    finish();auto* mine=new std::function<void()>(std::move(work));
    w->worker=CreateThread(nullptr,0,[](void* p)->DWORD{std::unique_ptr<std::function<void()>> go(static_cast<std::function<void()>*>(p));try{(*go)();}catch(const std::exception& e){failed(e.what());}return 0;},mine,0,nullptr);
    if(!w->worker){delete mine;failed("Windows could not start the work. Try again.");}}
// The choices of an install that is there: done one after another, the newest wish last.
void apply(const std::wstring& words){
    {Hold l(w->guard);w->wanted=words;if(w->applying)return;w->applying=true;}
    run([]{for(;;){std::wstring now;{Hold l(w->guard);now=std::exchange(w->wanted,L"");if(now.empty()){w->applying=false;return;}}
        std::string why;try{const auto o=script(now);if(o.first)why=o.second;}catch(const std::exception& e){why=e.what();}if(!why.empty())failed(trimmed(why));}});}
bool idle(){return w->view.stage==View::Ready&&!w->applying;}   // under the guard
void stage(View::Stage s,const char* title,const char* text){w->view.stage=s;w->view.title=title;w->view.text=text;}
// Every game there is and what is in it (each ds.exe is read whole: some seconds on a slow disk).
void look(const fs::path& wish){
    auto all=w->test?std::vector<fs::path>():installedGames();{Hold l(w->guard);for(auto& e:w->extra){bool have=false;for(auto& g:all)have|=samePlace(g,e);if(!have)all.push_back(e);}}
    std::vector<install::Report> found;for(auto& g:all){install::Report r;try{r=install::status({w->package,g,w->data,true});}catch(const install::Error& e){r.state=install::State::Conflict;r.problems={e.what()};}r.game=g;found.push_back(std::move(r));}
    int pick=-1;for(size_t i=0;i<found.size();++i)if(!wish.empty()&&samePlace(found[i].game,wish))pick=int(i);
    for(size_t i=0;i<found.size()&&pick<0;++i)if(ours(found[i]))pick=int(i);
    for(size_t i=0;i<found.size()&&pick<0;++i)if(found[i].state==install::State::NotInstalled)pick=int(i);
    if(pick<0&&!found.empty())pick=0;
    bool shortcut=true,invites=true,firewall=false;
    if(pick>=0&&ours(found[size_t(pick)])&&!w->test)try{const auto o=script(L"options "+quoted(found[size_t(pick)].game));if(!o.first){const auto j=json::parse(o.second);shortcut=j.get("desktop_shortcut").boolean();invites=j.get("invite_links").boolean();firewall=j.get("allow_hosting").boolean();}}catch(const std::exception&){}   // unreadable: the usual choices
    Hold l(w->guard);auto& v=w->view;w->games=std::move(found);v.games.clear();for(auto& r:w->games)v.games.push_back(card(r));v.selected=pick;
    v.shortcut=shortcut;v.invites=invites;v.firewall=firewall;describe(v,pick<0?nullptr:&w->games[size_t(pick)]);v.stage=View::Ready;}
std::wstring optionWords(const fs::path& game,const View& v){return L"options "+quoted(game)+(v.shortcut?L" shortcut=on":L" shortcut=off")+(v.invites?L" invites=on":L" invites=off")+(v.firewall?L" firewall=on":L" firewall=off");}
void did(const face::Act& a){
    Hold l(w->guard);auto& v=w->view;static std::function<void()> yes;
    if(v.box.on){if(a.what==face::Act::Yes||a.what==face::Act::No){v.box=face::Box();auto go=std::exchange(yes,nullptr);if(a.what==face::Act::Yes&&go){l.unlock();go();}}return;}
    if(a.what==face::Act::Choose&&idle()&&a.index>=0&&size_t(a.index)<w->games.size()){v.selected=a.index;describe(v,&w->games[size_t(a.index)]);return;}
    if(a.what!=face::Act::Click)return;
    const install::Report now=v.selected>=0&&size_t(v.selected)<w->games.size()?w->games[size_t(v.selected)]:install::Report();
    switch(a.id){
    case View::Close:PostMessageW(w->h,WM_CLOSE,0,0);return;
    case View::Primary:
        if(v.stage==View::Done||v.primary=="Open OpenStrand"){ShellExecuteW(nullptr,L"open",installed().c_str(),nullptr,(w->data/"app").c_str(),SW_SHOWNORMAL);PostMessageW(w->h,WM_CLOSE,0,0);return;}
        if(!idle()||!v.ready)return;
        if(w->migration.result==install::Migration::Result::Busy||w->migration.result==install::Migration::Result::Refused){v.box={true,"Close the old version first",w->migration.message,"OK","",face::Tone::Warn};return;}
        {const View chosen=v;const std::string word=v.primary;std::vector<fs::path> also;if(stale(now))for(auto& r:w->games)if(stale(r)&&!samePlace(r.game,now.game))also.push_back(r.game);   // the player's other copies are updated with it
         stage(View::Working,word=="Update"?"Updating...":word=="Repair"?"Repairing...":"Installing...","Adding OpenStrand to the game");l.unlock();
         run([now,chosen,also]{
            install::install({w->package,now.game,w->data,true},[&]{return gameRunning(now.game);});std::string note;
            try{install::pruneUnpacked({w->package,now.game,w->data,true});}catch(...){}   // folders of earlier starts
            for(auto& g:also)try{install::install({w->package,g,w->data,true},[&]{return gameRunning(g);});}catch(const std::exception& e){note+=(note.empty()?"":"\n\n")+utf8(g.wstring())+": "+e.what();}
            {Hold g(w->guard);w->view.text=chosen.firewall?"Windows may ask for permission now":"Setting up your shortcut and invite links";}
            if(!w->test)try{const auto o=script(optionWords(now.game,chosen));if(o.first)note+=(note.empty()?"":"\n\n")+trimmed(o.second);}catch(const std::exception& e){note=e.what();}
            Hold g(w->guard);stage(View::Done,"OpenStrand is ready",chosen.shortcut?"It is on your desktop. Start the game with it, not from your game library.":"Start the game with OpenStrand, not from your game library.");w->view.primary="Open OpenStrand";
            if(!note.empty())w->view.box={true,"Installed, but one thing did not work",note,"OK","",face::Tone::Warn};});}
        return;
    case View::Again:if(idle()){stage(View::Looking,"Looking for your game","This takes a moment.");l.unlock();run([now]{look(now.game);});}return;
    case View::Browse:{
        if(!idle())return;l.unlock();fs::path got;IFileOpenDialog* d=nullptr;
        if(SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_IFileOpenDialog,reinterpret_cast<void**>(&d)))){DWORD o=0;d->GetOptions(&o);d->SetOptions(o|FOS_PICKFOLDERS|FOS_FORCEFILESYSTEM);d->SetTitle(L"Choose the game's folder");
            IShellItem* item=nullptr;wchar_t* path=nullptr;if(d->Show(w->h)==S_OK&&SUCCEEDED(d->GetResult(&item))&&SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH,&path))){got=path;CoTaskMemFree(path);}if(item)item->Release();d->Release();}
        if(got.empty())return;
        l.lock();w->extra.push_back(got);stage(View::Looking,"Looking at this folder","This takes a moment.");l.unlock();run([got]{look(got);});return;}
    case View::Remove:
        if(!idle()||!v.removable)return;
        v.box={true,"Remove OpenStrand?","The game starts as before then. The desktop shortcut and the invite links go too. Your co-op saves and settings stay.","Remove","Keep it",face::Tone::Warn,true};
        yes=[now]{{Hold g(w->guard);stage(View::Working,"Removing...","Taking OpenStrand out of the game");}
            run([now]{
                std::string kept;
                if(w->test){for(auto& k:install::uninstall({w->package,now.game,w->data,true},[&]{return gameRunning(now.game);}).kept)kept+="\n"+k;}
                else{const auto o=script(L"uninstall "+quoted(now.game)+L" --yes --json");if(o.first==install::GameRunning)throw std::runtime_error("The game is running. Close it, then try again.");
                    const auto at=o.second.find('{');if(at!=std::string::npos)try{const auto j=json::parse(o.second.substr(at,o.second.rfind('}')-at+1));for(auto& k:j.get("kept").items())kept+="\n"+k.string();}catch(const std::exception&){}
                    if(o.first&&kept.empty())throw std::runtime_error(trimmed(o.second));}
                look(now.game);Hold g(w->guard);
                w->view.box={true,"OpenStrand was removed",kept.empty()?"The game starts as before. Your co-op saves are still there if you come back.":"These files were changed since they were installed, so Setup left them:"+kept,"OK","",face::Tone::Plain};});};
        return;
    case View::Shortcut:v.shortcut=!v.shortcut;break;
    case View::Invites:v.invites=!v.invites;break;
    case View::Firewall:v.firewall=!v.firewall;break;
    default:return;}
    // A choice of an install that is there already is done at once.
    if(v.stage==View::Ready&&ours(now)&&!w->test&&fs::exists(installed())){const auto words=optionWords(now.game,v);l.unlock();apply(words);}
}
int open(HINSTANCE instance,int show,const fs::path& data,bool test,const std::vector<fs::path>& given,const install::Migration& migration){
    wchar_t self[32768];if(!GetModuleFileNameW(nullptr,self,32768))return install::Failed;
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);Work work;w=&work;work.package=fs::path(self).parent_path();work.data=data;work.test=test;work.extra=given;work.migration=migration;
    try{work.view.version=install::readManifest(work.package).version;}catch(const std::exception& e){MessageBoxW(nullptr,wtext(e.what()).c_str(),L"OpenStrand Setup",MB_OK|MB_ICONERROR);return install::Failed;}
    stage(View::Looking,"Looking for your game","This takes a moment.");
    fw::Calls c;c.picture=[](const face::Fonts& f,float W,float H,float k,double t){View now;{Hold l(w->guard);now=w->view;}face::speak(now);return face::drawSetup(now,f,W,H,k,t);};
    c.act=did;c.closing=[]{Hold l(w->guard);if(w->view.stage!=View::Working)PostQuitMessage(0);};   // never in the middle of an install
    std::string why;if(!fw::open(instance,L"OpenStrand Setup",1,960,640,900,600,show,c,why)){w=nullptr;return -1;}
    work.h=fw::window();run([]{look({});});
    MSG m;while(GetMessageW(&m,nullptr,0,0)>0){TranslateMessage(&m);DispatchMessageW(&m);}
    finish();fw::close();w=nullptr;CoUninitialize();return install::Ok;}
}
