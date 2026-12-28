#include "playthroughs.h"
#include "saves.h"
#include "swallow.h"
#include "../common/utf8.h"
#include "../common/random.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <fstream>
#include <map>
#include <set>
#include <stdexcept>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
// The one thing this file needs from the launcher (core.cpp there), as saves.cpp does.
namespace launcher { void atomicWrite(const std::filesystem::path&,const std::string&); }

namespace fs=std::filesystem;
namespace launcher::playthroughs {
namespace {
[[noreturn]] void fail(const std::string& s) {throw std::runtime_error(s);}
std::string pad12(int64_t v) {char b[32];std::snprintf(b,sizeof b,"%012lld",(long long)std::max<int64_t>(v,0));return b;}

// ---- files ----
bool reparse(const fs::path& p) {
#ifdef MUTANT_PT_LINKED
    (void)p;return false;
#elif defined(_WIN32)
    auto a=GetFileAttributesW(p.c_str());return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_REPARSE_POINT);
#else
    std::error_code ec;return fs::is_symlink(fs::symlink_status(p,ec));
#endif
}
bool present(const fs::path& p) {std::error_code ec;auto s=fs::symlink_status(p,ec);return !ec&&s.type()!=fs::file_type::not_found;}
bool linkedFile(const fs::path& p) {
#ifdef MUTANT_PT_LINKED
    (void)p;return false;
#else
    if(reparse(p))return true;
    std::error_code ec;return fs::is_regular_file(p,ec)&&fs::hard_link_count(p,ec)!=1;
#endif
}
std::string readFile(const fs::path& p) {
    std::ifstream f(p,std::ios::binary);if(!f)fail("Cannot read a save file.");
    std::string bytes;char buffer[65536];
    while(f.read(buffer,sizeof(buffer))||f.gcount()){bytes.append(buffer,size_t(f.gcount()));if(bytes.size()>MaxHostSave)fail("A save file is larger than 16 MB.");}
    return bytes;
}
bool sameTree(const fs::path& a,const fs::path& b) {
    std::error_code ec;
#ifdef MUTANT_PT_COPY_VERIFY
    (void)a;(void)b;return true;
#endif
    auto sa=fs::symlink_status(a,ec),sb=fs::symlink_status(b,ec);
    if(sa.type()!=sb.type())return false;
    if(fs::is_directory(sa)) {
        std::map<std::string,fs::path> x,y;
        for(fs::directory_iterator it(a,ec),end;!ec&&it!=end;it.increment(ec))x[it->path().filename().string()]=it->path();
        if(ec)return false;
        for(fs::directory_iterator it(b,ec),end;!ec&&it!=end;it.increment(ec))y[it->path().filename().string()]=it->path();
        if(ec||x.size()!=y.size())return false;
        for(auto& [name,path]:x){auto f=y.find(name);if(f==y.end()||!sameTree(path,f->second))return false;}
        return true;
    }
    if(!fs::is_regular_file(sa))return false;
    if(fs::file_size(a,ec)!=fs::file_size(b,ec))return false;
    std::ifstream f(a,std::ios::binary),g(b,std::ios::binary);
    char u[65536],v[65536];
    while(f&&g) {
        f.read(u,sizeof u);g.read(v,sizeof v);
        if(f.gcount()!=g.gcount()||memcmp(u,v,size_t(f.gcount())))return false;
    }
    return true;
}
bool digits(const std::string& n) {return !n.empty()&&n.size()<=10&&n.find_first_not_of("0123456789")==std::string::npos;}
// The account folders of a save tree (the tree itself may be missing), and the checkpoint folders of one account.
std::vector<fs::path> accountFolders(const fs::path& tree) {
    std::vector<fs::path> out;std::error_code ec;
    for(fs::directory_iterator it(tree,ec),end;!ec&&it!=end;it.increment(ec)) {
        auto name=it->path().filename().string();std::error_code e;
#ifdef MUTANT_PT_EPIC_FOLDERS
        if(digits(name)&&(it->is_directory(e)||it->is_symlink(e)))out.push_back(it->path());
#else
        if((digits(name)||saves::validEpicId(name)||saves::validXboxFolder(name))&&(it->is_directory(e)||it->is_symlink(e)))out.push_back(it->path());   // Steam's number, an Epic id, or an Xbox save folder
#endif
    }
    std::sort(out.begin(),out.end());return out;
}
std::vector<fs::path> checkpointFolders(const fs::path& account) {
    std::vector<fs::path> out;std::error_code ec;
    for(fs::directory_iterator it(account,ec),end;!ec&&it!=end;it.increment(ec)) {
        std::error_code e;
#ifndef MUTANT_PT_PROFILE_MOVED
        if(!saves::saveFolder(it->path().filename().string()))continue;
#endif
        if(it->is_directory(e)||it->is_symlink(e))out.push_back(it->path());
    }
    std::sort(out.begin(),out.end());return out;
}

// ---- the save header ----
std::string pctDecode(const std::string& raw) {
    auto hex=[](char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;};
    std::string out;
    for(size_t i=0;i<raw.size();++i) {
        char c=raw[i];
        if(c=='%'&&i+2<raw.size()&&hex(raw[i+1])>=0&&hex(raw[i+2])>=0){c=char(hex(raw[i+1])*16+hex(raw[i+2]));i+=2;}
        out+=c;
    }
    return out;
}
std::string trim(const std::string& s) {
    auto a=s.find_first_not_of(" \t\r\n"),b=s.find_last_not_of(" \t\r\n");
    return a==std::string::npos?std::string():s.substr(a,b-a+1);
}
std::string printable(const std::string& s,size_t max) {   // control characters out, a cut never splits a character
    std::string out;for(unsigned char c:s)if(c>=0x20&&c!=0x7f)out+=char(c);
    out=trim(out);
    out=unicode::cut(out,max);
    return out;
}
std::map<std::string,std::string> headerFields(const std::string& file) {   // `file` has been through saves::inspect
    size_t size=0;for(int k=0;k<8&&file[size_t(k)];++k)size=size*10+size_t(file[size_t(k)]-'0');
    std::string meta=file.substr(24,size);std::map<std::string,std::string> out;
    size_t at=0;
    while(at<meta.size()) {
        auto end=meta.find('\n',at);if(end==std::string::npos)end=meta.size();
        std::string line=meta.substr(at,end-at);at=end+1;
        auto eq=line.find('=');if(eq==std::string::npos)continue;
        auto key=trim(line.substr(0,eq));if(!key.empty()&&!out.count(key))out[key]=trim(line.substr(eq+1));
    }
    return out;
}
}

// ---- text and values ----
const char* text(Kind k) {return k==Kind::Own?"own":"shared";}
const char* text(Start s) {return s==Start::HostFirst?"host_first":s==Start::HostAlways?"host_always":s==Start::Mine?"mine":"ask";}
std::optional<Kind> kindFrom(const std::string& s) {if(s=="own")return Kind::Own;if(s=="shared")return Kind::Shared;return std::nullopt;}
std::optional<Start> startFrom(const std::string& s) {
    for(auto v:{Start::HostFirst,Start::HostAlways,Start::Mine,Start::Ask})if(s==text(v))return v;
    return std::nullopt;
}
// The title of a save ends with " - H:MM:SS", the play time, in every language of the game (checked on saves in
// Portuguese and English). Anything else is unknown: a title is free text.
int64_t playSecondsOfTitle(const std::string& raw) {
    auto title=trim(raw);
#ifdef MUTANT_PT_PLAYTIME_LOOSE
    auto dash=title.find_last_of(' ');if(dash==std::string::npos)return -1;
    std::string t=title.substr(dash+1);
#else
    auto dash=title.rfind(" - ");if(dash==std::string::npos)return -1;
    std::string t=title.substr(dash+3);
#endif
    auto c1=t.find(':'),c2=t.find(':',c1==std::string::npos?0:c1+1);
    if(c1==std::string::npos||c2==std::string::npos||t.find(':',c2+1)!=std::string::npos)return -1;
    std::string h=t.substr(0,c1),m=t.substr(c1+1,c2-c1-1),s=t.substr(c2+1);
    auto num=[](const std::string& x,size_t lo,size_t hi){return x.size()>=lo&&x.size()<=hi&&x.find_first_not_of("0123456789")==std::string::npos;};
    if(!num(h,1,4)||!num(m,2,2)||!num(s,2,2))return -1;
    int64_t mm=std::stoi(m),ss=std::stoi(s);
    if(mm>59||ss>59)return -1;
    return int64_t(std::stoi(h))*3600+mm*60+ss;
}
Summary summaryOf(const std::string& file) {
    auto info=saves::inspect(file);if(!info.checkpoint)fail("This is not a checkpoint.");
    Summary s;s.known=true;
    auto f=headerFields(file);
    s.title=printable(pctDecode(f.count("Title")?f["Title"]:std::string()),512);
    if(s.title.empty())s.title=info.title;
    s.playSeconds=playSecondsOfTitle(s.title);
    if(f.count("Detail")) {   // lines separated by %0A; the last one names the place
        auto detail=pctDecode(f["Detail"]);std::string last;size_t at=0;
        while(at<=detail.size()){auto end=detail.find('\n',at);if(end==std::string::npos)end=detail.size();auto line=printable(detail.substr(at,end-at),saves::TitleMax);if(!line.empty())last=line;at=end+1;}
        // On the way it is what to do next, a sentence; it goes into sentences of the launcher's own.
#ifndef MUTANT_PT_FULL_STOP
        for(const std::string stop:{".","\xe3\x80\x82"})if(last.size()>stop.size()&&last.compare(last.size()-stop.size(),stop.size(),stop)==0&&last[last.size()-stop.size()-1]!='.'){last.erase(last.size()-stop.size());break;}
#endif
        s.place=last;
    }
    if(f.count("ModificationTime")&&!f["ModificationTime"].empty()&&f["ModificationTime"].size()<=18&&f["ModificationTime"].find_first_not_of("0123456789")==std::string::npos) {
        unsigned long long micros=std::stoull(f["ModificationTime"]);   // microseconds since 0001-01-01 (read off a real save)
        long long unix=(long long)(micros/1000000ull)-62135596800ll;
        if(unix>0&&unix<4102444800ll)s.savedAt=unix;
    }
    return s;
}
std::string fingerprint(const std::string& file) {
    char b[32];std::snprintf(b,sizeof b,"%08x-",saves::crc32(file));return b+std::to_string(file.size());
}

// ---- decisions ----
Ahead compare(const Summary& mine,const Summary& host) {
    if(!mine.known||!host.known||mine.playSeconds<0||host.playSeconds<0)return Ahead::Unknown;
    return mine.playSeconds>host.playSeconds?Ahead::MineAhead:mine.playSeconds==host.playSeconds?Ahead::Equal:Ahead::HostAhead;
}
Decision decide(Start start,bool hasOwn,const Offer& offer,const std::string& lastTaken,const Summary& mine) {
    Decision d;d.mine=mine;d.host=offer.host;
    auto use=[&](const char* why){d.choice=Choice::UseMine;d.keepHistory=false;d.reason=why;return d;};
    if(!offer.present)return use("The host offers no save.");
    d.ahead=hasOwn?compare(mine,offer.host):Ahead::Unknown;
    auto take=[&](const char* why){
        d.choice=Choice::TakeHost;d.keepHistory=true;d.reason=why;
        d.report=hasOwn&&d.ahead!=Ahead::HostAhead&&d.ahead!=Ahead::Equal;   // what is replaced may be further ahead: say so
        return d;
    };
    auto ask=[&](const char* why){d.choice=Choice::Ask;d.keepHistory=false;d.reason=why;return d;};
    if(start==Start::Mine)return use("This playthrough always starts from your own save.");
    if(!hasOwn) {
        if(start==Start::Ask)return ask("Start from the host's save or from a new story?");
        return take("You have no save in this playthrough yet: it starts from the host's save.");
    }
    switch(start) {
    case Start::Ask:return ask("Start from the host's save or continue your own?");
    case Start::HostAlways:return take("This playthrough always starts from the host's save. Your own save is kept in the history.");
    default:
        if(!lastTaken.empty())return use("You took a host save into this playthrough before: it continues from your own save.");
        if(d.ahead==Ahead::MineAhead
#ifdef MUTANT_PT_DECIDE_SILENT
           &&false
#endif
           ){d.choice=Choice::WarnMineAhead;d.keepHistory=false;d.reason="Your own save is further ahead than the host's. Taking the host's save would replace it (it would stay in the history).";return d;}
        if(d.ahead==Ahead::Unknown
#ifdef MUTANT_PT_DECIDE_UNKNOWN
           &&false
#endif
           )return ask("The host's save and yours cannot be compared. Which one do you start from?");
        return take("The first time in this playthrough starts from the host's save. Your own save is kept in the history.");
    }
}

// ---- the real file system ----
void Fs::rename(const fs::path& from,const fs::path& to) {
    if(present(to))fail("Refusing to replace "+to.filename().string()+".");
    fs::rename(from,to);
}
void Fs::write(const fs::path& file,const std::string& bytes) {atomicWrite(file,bytes);}
void Fs::makeDirs(const fs::path& p) {fs::create_directories(p);}
void Fs::copyTree(const fs::path& from,const fs::path& to) {fs::copy(from,to,fs::copy_options::recursive);}
void Fs::removeAll(const fs::path& p) {std::error_code ec;fs::remove_all(p,ec);if(ec)fail("Cannot remove "+p.filename().string()+".");}

// ---- names and ids ----
bool Store::validId(const std::string& s) {
    if(s.size()!=14||s.compare(0,2,"p-"))return false;
    for(size_t i=2;i<s.size();++i)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return false;
    return true;
}
bool Store::validServerId(const std::string& s) {
    if(s.empty()||s.size()>64)return false;
    for(char c:s)if(!((c>='0'&&c<='9')||(c>='a'&&c<='z')||(c>='A'&&c<='Z')||c=='-'||c=='_'))return false;
    return true;
}
std::string Store::cleanName(const std::string& s) {return printable(s,NameMax);}

namespace {
std::string randomId() {
    return "p-"+common::randomHex(12);
}
bool relOk(const std::string& r) {   // a path from a journal: inside redirect-data or playthroughs, no way out
#ifdef MUTANT_PT_JOURNAL_PATH
    return !r.empty();
#else
    if(r.empty()||r.size()>400||r[0]=='/'||r.find('\\')!=std::string::npos||r.find(':')!=std::string::npos)return false;
    size_t at=0;
    while(at<=r.size()) {
        auto end=r.find('/',at);if(end==std::string::npos)end=r.size();
        auto part=r.substr(at,end-at);if(part.empty()||part=="."||part=="..")return false;
        at=end+1;
    }
    return r.rfind("redirect-data/",0)==0||r.rfind("playthroughs/",0)==0;
#endif
}
const std::set<std::string> PatchKeys={"last_played","title","place","play_seconds","saved_at","host_fingerprint","taken_account","taken_epic","taken_xbox","taken_crc"};
}

// An account in an index or history record: "account" (the Steam number), "epic" (the Epic id), or "xbox" and "xbox_user".
static saves::Account accountOf(const json::Value& v) {
    if(v.get("epic").isString())if(auto a=saves::epicAccount(v.get("epic").string()))return *a;
    if(v.get("xbox").isString())if(auto a=saves::xboxAccount(v.get("xbox").string(),v.get("xbox_user").string()))return *a;
    return saves::Account(uint32_t(v.get("account").integer()));
}
static void setAccount(json::Value& m,const saves::Account& a) {
    if(a.store==saves::Store::Epic)m.set("epic",a.epic);else if(a.store==saves::Store::Xbox){m.set("xbox",a.xbox);m.set("xbox_user",a.xboxUser);}else m.set("account",int64_t(a.steam));
}
// Whether the file a playthrough last took was taken for that account.
static bool takenBy(const Playthrough& p,const saves::Account& a) {
#ifndef MUTANT_PT_XBOX_TAKEN
    if(a.store==saves::Store::Xbox)return !a.xbox.empty()&&p.takenXbox==a.xbox;
#endif
    return a.store==saves::Store::Epic?!a.epic.empty()&&p.takenEpic==a.epic:p.takenEpic.empty()&&p.takenXbox.empty()&&p.takenAccount==a.steam;
}
static void setTaken(json::Value& pt,const saves::Account& a) {
#ifdef MUTANT_PT_EPIC_TAKEN
    pt.set("taken_account",int64_t(a.steam));pt.set("taken_epic",std::string());   // (mutant) an Epic account is not remembered
#else
    pt.set("taken_account",int64_t(a.store==saves::Store::Steam?a.steam:0));pt.set("taken_epic",a.store==saves::Store::Epic?a.epic:std::string());
#endif
    pt.set("taken_xbox",a.store==saves::Store::Xbox?a.xbox:std::string());
}

Store::Store(Config c):cfg(std::move(c)) {
    fs=cfg.fs?cfg.fs:&realFs;
    if(!cfg.gameRunning)fail("Playthroughs need to know whether the game runs.");
}
fs::path Store::root() const {return cfg.data/"playthroughs";}
fs::path Store::tree() const {
#ifdef MUTANT_PT_EPIC_TREE
    return saves::gameFolder(cfg.data/"redirect-data"/"local");
#else
    saves::Account a;if(cfg.store)a.store=cfg.store();
    return saves::gameFolder(a.store,saves::coopRoot(a,cfg.data));
#endif
}
fs::path Store::abs(const std::string& r) const {return cfg.data/fs::path(r);}
std::string Store::rel(const fs::path& p) const {return p.lexically_relative(cfg.data).generic_string();}
int64_t Store::now() const {return cfg.clock?cfg.clock():int64_t(std::time(nullptr));}
bool Store::running() const {
#ifdef MUTANT_PT_GAME_RUNNING
    return false;
#else
    try {return cfg.gameRunning();} catch(...) {
#ifndef MUTANT_PT_SWALLOW_SILENT
        launcher::logSwallowCurrent("playthroughs: looking for the game (counted as running)");
#endif
        return true;}
#endif
}
Playthrough* Store::find(const std::string& id) {for(auto& p:items)if(p.id==id)return &p;return nullptr;}
const Playthrough* Store::find(const std::string& id) const {for(auto& p:items)if(p.id==id)return &p;return nullptr;}
std::vector<Playthrough> Store::list() const {return items;}
std::optional<Playthrough> Store::get(const std::string& id) const {if(auto p=find(id))return *p;return std::nullopt;}
fs::path Store::setFolder(const std::string& id) const {
    if(!validId(id))fail("Not a playthrough.");
    return id==activeId?tree():root()/id/"saves";
}
void Store::requireChange() const {
    if(!loaded||!blocked.empty())fail(blocked.empty()?"Playthroughs are not available.":blocked);
}

// ---- the index ----
static json::Value toJson(const Playthrough& p) {
    json::Value o=p.extra.isObject()?p.extra:json::Value::object();
    o.set("id",p.id);o.set("name",p.name);o.set("kind",text(p.kind));o.set("server_id",p.serverId);o.set("start",text(p.start));
    o.set("created",p.created);o.set("last_played",p.lastPlayed);
    o.set("title",p.last.title);o.set("place",p.last.place);o.set("play_seconds",p.last.playSeconds);o.set("saved_at",p.last.savedAt);
    o.set("host_fingerprint",p.hostFingerprint);o.set("taken_account",int64_t(p.takenAccount));o.set("taken_crc",int64_t(p.takenCrc));
    if(!p.takenEpic.empty()||o.has("taken_epic"))o.set("taken_epic",p.takenEpic);
    if(!p.takenXbox.empty()||o.has("taken_xbox"))o.set("taken_xbox",p.takenXbox);
    return o;
}
void Store::writeIndex() {
    json::Value o=raw.isObject()?raw:json::Value::object();
#ifndef MUTANT_PT_UNKNOWN_FIELDS
    o.set("format",IndexFormat);
#else
    o=json::Value::object();o.set("format",IndexFormat);
#endif
    o.set("active",activeId);
    json::Value a=json::Value::array();for(auto& p:items)a.push(toJson(p));
    o.set("playthroughs",a);
    fs->write(root()/"index.json",o.dump());
    raw=o;
}
void Store::loadIndex(const std::string& text_) {
    json::Value v;
    try {v=json::Parser::parse(text_);} catch(const std::exception&) {fail("The playthroughs file is damaged and was left as it is. Your saves are untouched.");}
    if(!v.isObject()||!v.get("format").isInt()||v.get("format").integer()<1)fail("The playthroughs file is damaged and was left as it is. Your saves are untouched.");
    auto format=v.get("format").integer();
#ifndef MUTANT_PT_INDEX_NEWER
    if(format>IndexFormat)fail("The playthroughs file was written by a newer OpenStrand (format "+std::to_string(format)+"). Update OpenStrand; your saves are untouched.");
#endif
    std::vector<Playthrough> read;std::set<std::string> seen;
    if(!v.get("playthroughs").isArray())fail("The playthroughs file is damaged and was left as it is. Your saves are untouched.");
    for(auto& e:v.get("playthroughs").items()) {
        Playthrough p;
        p.id=e.get("id").string();
#ifndef MUTANT_PT_ID_VALID
        if(!validId(p.id))fail("The playthroughs file names an unsafe folder and was left as it is. Your saves are untouched.");
#endif
        if(!seen.insert(p.id).second)fail("The playthroughs file lists a playthrough twice and was left as it is. Your saves are untouched.");
        p.name=cleanName(e.get("name").string());if(p.name.empty())p.name="Playthrough";
        auto kind=kindFrom(e.get("kind").string());
        auto st=startFrom(e.get("start").string());
        if(!kind||!st)fail("The playthroughs file has values this OpenStrand does not know and was left as it is. Your saves are untouched.");
        p.kind=*kind;p.start=*st;
        p.serverId=e.get("server_id").string();
        if(!p.serverId.empty()&&!validServerId(p.serverId))fail("The playthroughs file is damaged and was left as it is. Your saves are untouched.");
        p.created=e.get("created").integer();p.lastPlayed=e.get("last_played").integer();
        p.last.title=printable(e.get("title").string(),512);p.last.place=printable(e.get("place").string(),saves::TitleMax);
        p.last.playSeconds=e.has("play_seconds")?e.get("play_seconds").integer(-1):-1;p.last.savedAt=e.get("saved_at").integer();
        p.last.known=!p.last.title.empty()||p.last.playSeconds>=0;
        p.hostFingerprint=e.get("host_fingerprint").string().substr(0,64);
        p.takenAccount=uint32_t(e.get("taken_account").integer());p.takenCrc=uint32_t(e.get("taken_crc").integer());
        p.takenEpic=e.get("taken_epic").string().substr(0,32);p.takenXbox=e.get("taken_xbox").string().substr(0,49);
        p.extra=e;
        read.push_back(std::move(p));
    }
    auto active=v.get("active").string();
    if(!seen.count(active))fail("The playthroughs file names no active playthrough and was left as it is. Your saves are untouched.");
    items=std::move(read);activeId=active;raw=v;
}

// ---- opening ----
void Store::open() {
    loaded=false;migrated=false;blocked.clear();notice.clear();items.clear();activeId.clear();
    try {
        auto index=root()/"index.json",journal=root()/"journal.json";
        std::error_code ec;
        if(present(root())&&reparse(root()))fail("Refusing a linked playthroughs folder.");
        if(fs::is_regular_file(index,ec)) {
            loadIndex(readFile(index));
        } else {
            if(present(index))fail("The playthroughs file cannot be read and was left as it is.");
            if(present(journal))fail("A switch of playthroughs was interrupted and its list is missing. Nothing was changed; ask for help before playing.");
#ifndef MUTANT_PT_INDEX_LOST
            for(fs::directory_iterator it(root(),ec),end;!ec&&it!=end;it.increment(ec))
                if(validId(it->path().filename().string()))fail("The playthroughs list is missing but playthrough folders exist. Nothing was changed; ask for help before playing.");
#endif
            migrate();return;
        }
        loaded=true;
        if(present(journal)) {
            if(running())fail("A switch of playthroughs was interrupted. Close the game and start the launcher again to finish it.");
            recover();
        }
    } catch(const std::exception& e) {blocked=e.what();}
}
void Store::migrate() {
    // The saves where they are become the first playthrough: the index is the only thing written.
    Playthrough p;p.id=cfg.newId?cfg.newId():randomId();
    if(!validId(p.id))fail("Cannot make a playthrough id.");
    p.name="My co-op story";p.kind=Kind::Own;p.start=Start::Mine;p.created=p.lastPlayed=now();
    items={p};activeId=p.id;
    try {refreshIn(items[0]);} catch(const std::exception& e) {launcher::logSwallow("playthroughs: reading the first playthrough",e);}
    writeIndex();
    loaded=true;migrated=true;
#ifdef MUTANT_PT_MIGRATE_MOVES
    // (mutant) the saves are moved into the playthrough's folder, as an activation would
    for(auto& account:accountFolders(tree()))for(auto& f:checkpointFolders(account)) {
        auto to=root()/p.id/"saves"/account.filename()/f.filename();fs::create_directories(to.parent_path());fs::rename(f,to);
    }
#endif
}

// ---- the journal ----
void Store::writeJournal(const Journal& j) {
    json::Value o=json::Value::object(),steps=json::Value::array(),remove=json::Value::array();
    o.set("format",1);o.set("op",j.op);o.set("time",j.time);o.set("done",int64_t(j.done));
    for(auto& s:j.steps){json::Value a=json::Value::array();a.push(s.src);a.push(s.dst);steps.push(a);}
    o.set("steps",steps);o.set("active",j.active);o.set("patch",j.patch);
    for(auto& r:j.remove)remove.push(r);
    o.set("remove",remove);
    fs->write(root()/"journal.json",o.dump());
}
Store::Journal Store::readJournal() const {
    const char* damaged="The journal of an interrupted switch is damaged. Nothing was changed; ask for help before playing.";
    json::Value v;
    try {v=json::Parser::parse(readFile(root()/"journal.json"));} catch(const std::exception&) {fail(damaged);}
    if(!v.isObject()||v.get("format").integer()!=1||!v.get("steps").isArray())fail(damaged);
    Journal j;j.op=v.get("op").string();j.time=v.get("time").integer();
    auto done=v.get("done").integer();
    for(auto& s:v.get("steps").items()) {
        if(!s.isArray()||s.items().size()!=2||!relOk(s.items()[0].string())||!relOk(s.items()[1].string()))fail(damaged);
        j.steps.push_back({s.items()[0].string(),s.items()[1].string()});
    }
    if(done<0||size_t(done)>j.steps.size())fail(damaged);
    j.done=size_t(done);
    j.active=v.get("active").string();
    if(!j.active.empty()&&!validId(j.active))fail(damaged);
    for(auto& r:v.get("remove").items()){if(!validId(r.string()))fail(damaged);j.remove.push_back(r.string());}
    for(auto& m:v.get("patch").members()) {
        if(!validId(m.first)||!m.second.isObject())fail(damaged);
        for(auto& f:m.second.members())if(!PatchKeys.count(f.first))fail(damaged);
        j.patch.set(m.first,m.second);
    }
    return j;
}
namespace {enum class St {Pending,Done,Copied,Conflict,Lost};}
static St stateOf(const fs::path& src,const fs::path& dst) {
    bool s=present(src),d=present(dst);
    if(!s&&d)return St::Done;
    if(s&&!d)return St::Pending;
    if(s&&d)return sameTree(src,dst)?St::Copied:St::Conflict;
    return St::Lost;
}
// One rename. When the rename fails (a file held open by a scanner) the folder is copied beside its destination under a
// temporary name, compared byte for byte, renamed into place, and the original moves to kept\. Nothing is deleted.
void Store::moveOne(const fs::path& from,const fs::path& to,int64_t stamp) {
    fs->makeDirs(to.parent_path());
    try {fs->rename(from,to);return;}
    catch(const std::exception&) {if(!present(from)||present(to))throw;}
    auto part=to;part+=".part";
    if(present(part))fs->removeAll(part);   // a copy of ours that was cut short
    fs->copyTree(from,part);
    if(!sameTree(from,part)){fs->removeAll(part);fail("A save folder could not be moved or copied safely, so it was left where it is.");}
    fs->rename(part,to);
    auto kept=root()/"kept"/(pad12(stamp)+"-"+std::to_string(std::hash<std::string>()(rel(from))%100000))/from.filename();
    fs->makeDirs(kept.parent_path());
    fs->rename(from,kept);   // when this fails too the folder is in both places, identical: the next start finishes it
}
void Store::forward(Journal& j) {
    for(size_t i=j.done;i<j.steps.size();++i) {
        auto src=abs(j.steps[i].src),dst=abs(j.steps[i].dst);
        switch(stateOf(src,dst)) {
        case St::Done:break;
        case St::Pending:moveOne(src,dst,j.time);break;
        case St::Copied: {   // copied earlier, the original still in place
            auto kept=root()/"kept"/(pad12(j.time)+"-"+std::to_string(std::hash<std::string>()(rel(src))%100000))/src.filename();
            fs->makeDirs(kept.parent_path());fs->rename(src,kept);break;
        }
        default:fail("A save folder is in neither place the switch expected. Nothing was deleted.");
        }
        j.done=i+1;
#ifndef MUTANT_PT_NO_PROGRESS
        writeJournal(j);
#endif
    }
}
void Store::rollback(Journal& j) {
#ifdef MUTANT_PT_ROLLBACK_SKIP
    (void)j;return;
#endif
    if(j.steps.empty())return;
    for(long i=long(std::min(j.done,j.steps.size()-1));i>=0;--i) {
        auto src=abs(j.steps[size_t(i)].src),dst=abs(j.steps[size_t(i)].dst);
        switch(stateOf(src,dst)) {
        case St::Pending:break;
        case St::Done:moveOne(dst,src,j.time);break;
        case St::Copied:fs->removeAll(dst);break;   // the copy that is identical to the original that never left
        default:fail("A save folder is in neither place the switch expected. Nothing was deleted.");
        }
    }
}
void Store::apply(const Journal& j) {
    if(!j.active.empty()) {
        if(!find(j.active))fail("The interrupted switch names a playthrough that is not listed.");
        activeId=j.active;
    }
    for(auto& m:j.patch.members()) {
        auto* p=find(m.first);if(!p)continue;
        for(auto& f:m.second.members()) {
            const auto& k=f.first;const auto& v=f.second;
            if(k=="last_played")p->lastPlayed=v.integer();
            else if(k=="title"){p->last.title=printable(v.string(),512);p->last.known=true;}
            else if(k=="place")p->last.place=printable(v.string(),saves::TitleMax);
            else if(k=="play_seconds")p->last.playSeconds=v.integer(-1);
            else if(k=="saved_at")p->last.savedAt=v.integer();
            else if(k=="host_fingerprint")p->hostFingerprint=v.string().substr(0,64);
            else if(k=="taken_account")p->takenAccount=uint32_t(v.integer());
            else if(k=="taken_epic")p->takenEpic=v.string().substr(0,32);
            else if(k=="taken_xbox")p->takenXbox=v.string().substr(0,49);
            else if(k=="taken_crc")p->takenCrc=uint32_t(v.integer());
        }
    }
    for(auto& id:j.remove)items.erase(std::remove_if(items.begin(),items.end(),[&](const Playthrough& p){return p.id==id;}),items.end());
    writeIndex();
}
void Store::finish(Journal& j) {
    apply(j);
    fs->removeAll(root()/"journal.json");
}
void Store::run(Journal& j,bool undoOnFailure) {
    writeJournal(j);
    try {forward(j);}
    catch(const std::exception& e) {
        std::string why=e.what();
        if(!undoOnFailure)throw;
        try {rollback(j);fs->removeAll(root()/"journal.json");}
        catch(const std::exception&) {
            blocked="The switch of playthroughs stopped halfway and could not be undone yet. Nothing was lost. Close the game and start the launcher again.";
            fail(blocked);
        }
        fail("The change was not made and everything is as it was: "+why);
    }
    try {finish(j);}
    catch(const std::exception&) {
        blocked="The saves were moved but the list could not be written. Start the launcher again to finish.";
        fail(blocked);
    }
}
void Store::recover() {
    auto j=readJournal();
    try {forward(j);}
    catch(const std::exception& e) {
        try {rollback(j);fs->removeAll(root()/"journal.json");notice="An interrupted change of playthroughs was undone ("+std::string(e.what())+").";return;}
        catch(const std::exception& e2) {fail(std::string("An interrupted change of playthroughs could not be finished or undone: ")+e2.what()+" Nothing was lost.");}
    }
    finish(j);
    notice="An interrupted change of playthroughs was finished.";
}

// ---- reading saves ----
static void scanSet(const fs::path& set,Summary& out,bool& any) {
    std::error_code ec;fs::file_time_type newest{};bool first=true;
    for(auto& account:accountFolders(set)) {
        if(reparse(account))continue;
        for(auto& folder:checkpointFolders(account)) {
            auto file=folder/"checkpoint.dat";
            if(reparse(folder)||linkedFile(file)||!fs::is_regular_file(file,ec))continue;
            try {
                auto s=summaryOf(readFile(file));auto t=fs::last_write_time(file,ec);
                out.playSeconds=std::max(out.playSeconds,s.playSeconds);
                if(first||t>newest){first=false;newest=t;out.title=s.title;out.place=s.place;out.savedAt=s.savedAt;}
                any=true;
            } catch(const std::exception& e) {launcher::logSwallow("playthroughs: reading the summary of a save folder",e);}
        }
    }
}
Summary Store::progress(const std::string& id) const {
    Summary s;bool any=false;
    scanSet(setFolder(id),s,any);s.known=any;return s;
}
bool Store::hasProgress(const std::string& id) const {return progress(id).known;}
void Store::refreshIn(Playthrough& p) {p.last=progress(p.id);}
void Store::refresh(const std::string& id) {
    requireChange();
    auto* p=find(id);if(!p)fail("No such playthrough.");
    refreshIn(*p);writeIndex();
}

// ---- changes ----
std::string Store::create(const std::string& name,Kind kind,const std::string& serverId,std::optional<Start> start) {
    requireChange();
    Playthrough p;p.name=cleanName(name);if(p.name.empty())fail("Give the playthrough a name.");
    p.kind=kind;
    if(kind==Kind::Shared){if(!validServerId(serverId))fail("A shared playthrough needs the server's id.");p.serverId=serverId;}
    else if(!serverId.empty())fail("A playthrough of your own has no server.");
    p.start=start?*start:kind==Kind::Shared?Start::HostFirst:Start::Mine;
    for(int tries=0;tries<20;++tries) {
#ifdef MUTANT_PT_ID_PATH
        p.id=p.name;break;
#endif
        p.id=cfg.newId?cfg.newId():randomId();
        if(!validId(p.id))fail("Cannot make a playthrough id.");
        if(!find(p.id)&&!present(root()/p.id))break;
        if(tries==19)fail("Cannot make a playthrough id.");
    }
    p.created=now();
    items.push_back(p);
    try {writeIndex();} catch(...) {items.pop_back();throw;}
    return p.id;
}
void Store::rename(const std::string& id,const std::string& name) {
    requireChange();
    auto* p=find(id);if(!p)fail("No such playthrough.");
    auto n=cleanName(name);if(n.empty())fail("Give the playthrough a name.");
    auto old=p->name;p->name=n;
    try {writeIndex();} catch(...) {p->name=old;throw;}
}
void Store::setField(const std::string& id,const std::string& key,const std::string& value) {
    requireChange();
    auto* p=find(id);if(!p)fail("No such playthrough.");
    if(key.empty()||key.size()>32||key.find_first_not_of("abcdefghijklmnopqrstuvwxyz_")!=std::string::npos||value.size()>128)fail("That setting cannot be kept.");
    for(unsigned char c:value)if(c<32||c==127)fail("That setting cannot be kept.");
    auto before=p->extra;if(!p->extra.isObject())p->extra=json::Value::object();
    p->extra.set(key,value);
    try {writeIndex();} catch(...) {p->extra=before;throw;}
}
std::string Store::field(const std::string& id,const std::string& key) const {
    auto* p=find(id);return p&&p->extra.isObject()&&p->extra.get(key).isString()?p->extra.get(key).string():std::string();
}
void Store::setStart(const std::string& id,Start s) {
    requireChange();
    auto* p=find(id);if(!p)fail("No such playthrough.");
    auto old=p->start;p->start=s;
    try {writeIndex();} catch(...) {p->start=old;throw;}
}
void Store::checkLinks(const fs::path& set) const {
    // every folder from the data folder down to the set: a junction anywhere on the way would send the moves elsewhere
    for(auto up=set;up.has_parent_path()&&up!=cfg.data&&up!=up.parent_path();up=up.parent_path()) {
#ifndef MUTANT_PT_LINKED_PARENT
        if(reparse(up))fail("Refusing linked save folders.");
#endif
    }
    for(auto& account:accountFolders(set)) {
        if(reparse(account))fail("Refusing linked save folders.");
        for(auto& folder:checkpointFolders(account))if(reparse(folder)||linkedFile(folder/"checkpoint.dat"))fail("Refusing linked save folders.");
    }
}
void Store::activate(const std::string& id) {
    requireChange();
    auto* to=find(id);if(!to)fail("No such playthrough.");
    if(id==activeId)return;
    if(running())fail("Close the game before changing playthrough.");
    auto* cur=find(activeId);if(!cur)fail("No playthrough is active.");
    if(reparse(root()))fail("Refusing linked save folders.");
    auto active=tree(),incoming=root()/id/"saves",outgoing=root()/activeId/"saves";
    checkLinks(active);checkLinks(incoming);checkLinks(outgoing);   // the stored copy that may be put aside is no link either
    Journal j;j.op="activate";j.time=now();j.active=id;
    for(auto& account:accountFolders(active))
        for(auto& folder:checkpointFolders(account)) {
            auto dst=outgoing/account.filename()/folder.filename();
            // An earlier copy of this folder is already stored where the active one goes (a returning player's stored copy of this
            // playthrough, or the leftover of an interrupted change). Refusing would keep the player out of the game for a copy
            // nothing needs in that place, so it is put aside whole in kept/, never replaced or deleted, and the switch goes on.
#ifndef MUTANT_PT_OVERWRITE
            if(present(dst)) {
#ifndef MUTANT_PT_STALE_KEEP
                auto aside=root()/"kept"/(pad12(j.time)+"-"+activeId+"-"+account.filename().string()+"-"+folder.filename().string());
                for(int n=2;present(aside);++n)aside=root()/"kept"/(pad12(j.time)+"-"+activeId+"-"+account.filename().string()+"-"+folder.filename().string()+"-"+std::to_string(n));
                j.steps.push_back({rel(dst),rel(aside)});
#else
                fs->removeAll(dst);   // (mutant) the stored copy is simply gone
#endif
            }
#endif
            j.steps.push_back({rel(folder),rel(dst)});
        }
    for(auto& account:accountFolders(incoming))
        for(auto& folder:checkpointFolders(account)) {
            auto dst=active/account.filename()/folder.filename();
            j.steps.push_back({rel(folder),rel(dst)});
        }
    // the summary of what leaves, read before it moves
    Summary left=progress(activeId);
    json::Value pc=json::Value::object(),pt=json::Value::object();
    if(left.known){pc.set("title",left.title);pc.set("place",left.place);pc.set("play_seconds",left.playSeconds);pc.set("saved_at",left.savedAt);}
    pt.set("last_played",j.time);
    j.patch.set(activeId,pc);j.patch.set(id,pt);
    run(j,true);
    refreshIn(*find(id));try {writeIndex();} catch(const std::exception& e) {launcher::logSwallow("playthroughs: saving the index after a refresh",e);}
}
void Store::remove(const std::string& id) {
    requireChange();
    auto* p=find(id);if(!p)fail("No such playthrough.");
#ifndef MUTANT_PT_DELETE_ACTIVE
    if(id==activeId)fail("The active playthrough cannot be deleted. Switch to another one first.");
#endif
    Journal j;j.op="remove";j.time=now();j.remove.push_back(id);
    if(present(root()/id)) {
        auto trash=root()/"trash"/(id+"-"+pad12(j.time));
        for(int n=2;present(trash);++n)trash=root()/"trash"/(id+"-"+pad12(j.time)+"-"+std::to_string(n));
#ifndef MUTANT_PT_DELETE_REMOVE
        j.steps.push_back({rel(root()/id),rel(trash)});
#else
        fs::remove_all(root()/id);
#endif
    }
    run(j,true);
}

// ---- host saves ----
std::string Store::historyName(const std::string& id,int64_t t) const {
    auto base=pad12(t),name=base;
    for(int n=2;present(root()/id/"history"/name);++n)name=base+"-"+std::to_string(n);
    return name;
}
std::vector<HistoryEntry> Store::history(const std::string& id) const {
    std::vector<HistoryEntry> out;std::error_code ec;
    if(!validId(id))return out;
    for(fs::directory_iterator it(root()/id/"history",ec),end;!ec&&it!=end;it.increment(ec)) {
        auto file=it->path()/"entry.json";
        if(!fs::is_regular_file(file,ec))continue;
        try {
            auto v=json::Parser::parse(readFile(file));
            if(!v.isObject()||v.get("format").integer()!=1)continue;
            HistoryEntry e;e.name=it->path().filename().string();
#ifndef MUTANT_PT_HISTORY_EMPTY
            // a change that was undone leaves its entry.json with no folders: that is not a set to go back to
            {bool any=false;for(auto& folder:v.get("folders").items())if(fs::is_directory(it->path()/accountOf(v).folder()/folder.string(),ec))any=true;
             if(!any)continue;}
#endif
            e.reason=v.get("reason").string();e.time=v.get("time").integer();
            e.account=accountOf(v);e.fingerprintBefore=v.get("fingerprint_before").string();
            e.folders=int(v.get("folders").items().size());e.disposable=v.get("disposable").boolean();
            out.push_back(e);
        } catch(const std::exception& e) {launcher::logSwallow("playthroughs: reading a history entry",e);}
    }
    std::sort(out.begin(),out.end(),[](const HistoryEntry& a,const HistoryEntry& b){return a.name>b.name;});
    return out;
}
void Store::prune(const std::string& id) {
#ifdef MUTANT_PT_PRUNE_NONE
    (void)id;return;
#endif
    auto all=history(id);   // newest first
    int count=int(all.size());
    for(size_t i=all.size();i-->0&&count>HistoryKeep;) {
        const auto& e=all[i];
        // Only an entry whose set was a host save that nobody played on can go: the host still has that save. Anything
        // else may be the only copy of a player's own progress.
#ifndef MUTANT_PT_PRUNE_ALL
        if(!e.disposable)continue;
#endif
        try {fs->removeAll(root()/id/"history"/e.name);--count;} catch(const std::exception& e) {launcher::logSwallow("playthroughs: removing an old history entry",e);}
    }
}

bool Store::stillHostCopy(const std::string& id,const saves::Account& account) const {
    auto* p=find(id);
    if(!p||!account.known()||p->hostFingerprint.empty()||!takenBy(*p,account))return false;
    auto folders=checkpointFolders(setFolder(id)/account.folder());
    if(folders.size()!=1||folders[0].filename()!=saves::InstallFolder)return false;
#ifndef MUTANT_PT_HOSTCOPY_PLAYED
    try {return saves::crc32(readFile(folders[0]/"checkpoint.dat"))==p->takenCrc;} catch(const std::exception&) {return false;}
#else
    return true;   // the mutant: a save the player has played on and saved over still counts as the host's
#endif
}
std::string Store::hostGeneration(const std::string& id,const saves::Account& account) const {
#ifndef MUTANT_PT_GENERATION_PLAYED
    if(!stillHostCopy(id,account))return {};
#else
    (void)account;
#endif
    auto* p=find(id);return p?p->hostFingerprint:std::string();
}
TakeResult Store::takeHostSave(const std::string& id,const saves::Account& account,const std::string& hostFile) {
    requireChange();
    auto* p=find(id);if(!p)fail("No such playthrough.");
    if(!account.known())fail(account.store==saves::Store::Steam?"Your Steam account is not known yet. Start Steam, or play solo once, then join again.":saves::unknownWhy(account.store));
    // the 16 MB bound is saves::inspect's (MaxSave), checked next; saves_test covers it
#ifndef MUTANT_PT_TAKE_VALIDATE
    try {if(!saves::inspect(hostFile).checkpoint)fail("The host sent a profile, not a save, and it was not used.");}
    catch(const std::exception&) {fail("The host's file is not a Death Stranding save and was not used.");}
#endif
    auto user=saves::userFor(account);
#ifndef MUTANT_PT_TAKE_RESIGN
    auto mine=saves::resign(hostFile,user);
    try {if(saves::inspect(mine).user!=user)fail("The save could not be signed for your account.");}
    catch(const std::exception&) {fail("The save could not be signed for your account and was not used.");}
#else
    auto mine=hostFile;
#endif
    auto fp=fingerprint(hostFile);
    bool isActive=id==activeId;
    if(isActive&&running())fail("Close the game before taking the host's save.");
    auto set=setFolder(id),acct=set/account.folder();
    checkLinks(set);
    // Already in place and not played on since: nothing to do.
    {
        auto folders=checkpointFolders(acct);std::error_code ec;
#ifndef MUTANT_PT_TAKE_IDEMPOTENT
        if(p->hostFingerprint==fp&&takenBy(*p,account)&&folders.size()==1&&saves::saveFolder(folders[0].filename().string())&&
           folders[0].filename()==saves::InstallFolder&&fs::is_regular_file(folders[0]/"checkpoint.dat",ec)&&readFile(folders[0]/"checkpoint.dat")==mine) {
            TakeResult r;r.outcome=TakeResult::Unchanged;return r;
        }
#endif
    }
    // The new file is written whole, next to nothing that exists, before anything moves.
    auto staging=root()/id/"staging";
    if(present(staging))fs->removeAll(staging);
    auto staged=staging/account.folder()/saves::InstallFolder;
    fs->write(staged/"checkpoint.dat",mine);
#ifndef MUTANT_PT_TAKE_READBACK
    if(readFile(staged/"checkpoint.dat")!=mine)fail("The host's save could not be checked after writing. Your present saves were kept.");
#endif
    Journal j;j.op="take";j.time=now();
    auto old=checkpointFolders(acct);
    TakeResult r;r.moved=int(old.size());
    if(!old.empty()) {
        auto name=historyName(id,j.time);auto entry=root()/id/"history"/name;
        bool disposable=false;
        if(old.size()==1&&takenBy(*p,account)&&!p->hostFingerprint.empty()&&old[0].filename()==saves::InstallFolder) {
            try {disposable=saves::crc32(readFile(old[0]/"checkpoint.dat"))==p->takenCrc;} catch(const std::exception& e) {launcher::logSwallow("playthroughs: reading a save to compare",e);}
        }
        json::Value m=json::Value::object(),names=json::Value::array();
        for(auto& f:old)names.push(f.filename().string());
        m.set("format",1);m.set("time",j.time);setAccount(m,account);m.set("reason","before-host-save");
        m.set("fingerprint_before",p->hostFingerprint);m.set("taken_account_before",int64_t(p->takenAccount));m.set("taken_epic_before",p->takenEpic);m.set("taken_xbox_before",p->takenXbox);m.set("taken_crc_before",int64_t(p->takenCrc));
        m.set("host_fingerprint",fp);m.set("disposable",disposable);m.set("folders",names);
#ifndef MUTANT_PT_TAKE_HISTORY
        fs->write(entry/"entry.json",m.dump());
        for(auto& f:old)j.steps.push_back({rel(f),rel(entry/account.folder()/f.filename())});
#else
        for(auto& f:old)fs->removeAll(f);   // (mutant) the old set is simply gone
#endif
        r.historyEntry=name;r.replacedProgress=!disposable;
    }
    j.steps.push_back({rel(staged),rel(acct/saves::InstallFolder)});
    json::Value pt=json::Value::object();
    pt.set("host_fingerprint",fp);setTaken(pt,account);pt.set("taken_crc",int64_t(saves::crc32(mine)));
    j.patch.set(id,pt);
    run(j,true);
    {std::error_code ec;fs::remove_all(staging,ec);}   // only the empty folders of ours are left
    prune(id);
    if(auto* q=find(id)){refreshIn(*q);try {writeIndex();} catch(const std::exception& e) {launcher::logSwallow("playthroughs: saving the index after a refresh",e);}}
    return r;
}
bool Store::undo(const std::string& id,const saves::Account& account) {
    requireChange();
    auto* p=find(id);if(!p)fail("No such playthrough.");
    if(id==activeId&&running())fail("Close the game before undoing.");
    std::optional<HistoryEntry> entry;
    for(auto& e:history(id))if(e.account==account&&e.reason=="before-host-save"){entry=e;break;}
    if(!entry)return false;
    auto set=setFolder(id),acct=set/account.folder();
    checkLinks(set);
    auto dir=root()/id/"history"/entry->name;
    json::Value before;
    try {before=json::Parser::parse(readFile(dir/"entry.json"));} catch(const std::exception&) {fail("The history entry cannot be read.");}
    auto restore=checkpointFolders(dir/account.folder());
    if(restore.empty())fail("The history entry has no saves in it.");
    for(auto& f:restore)if(reparse(f)||linkedFile(f/"checkpoint.dat"))fail("Refusing linked save folders.");
    Journal j;j.op="undo";j.time=now();
    auto now_=checkpointFolders(acct);
    if(!now_.empty()) {
        auto name=historyName(id,std::max(j.time,entry->time+1));auto h2=root()/id/"history"/name;
        bool disposable=false;
        if(now_.size()==1&&takenBy(*p,account)&&!p->hostFingerprint.empty()&&now_[0].filename()==saves::InstallFolder) {
            try {disposable=saves::crc32(readFile(now_[0]/"checkpoint.dat"))==p->takenCrc;} catch(const std::exception& e) {launcher::logSwallow("playthroughs: reading a save to compare",e);}
        }
        json::Value m=json::Value::object(),names=json::Value::array();
        for(auto& f:now_)names.push(f.filename().string());
        m.set("format",1);m.set("time",j.time);setAccount(m,account);m.set("reason","undone");
        m.set("fingerprint_before",p->hostFingerprint);m.set("disposable",disposable);m.set("folders",names);
        fs->write(h2/"entry.json",m.dump());
#ifndef MUTANT_PT_UNDO_LOSS
        for(auto& f:now_)j.steps.push_back({rel(f),rel(h2/account.folder()/f.filename())});
#else
        for(auto& f:now_)fs->removeAll(f);
#endif
    }
    for(auto& f:restore)j.steps.push_back({rel(f),rel(acct/f.filename())});
    j.steps.push_back({rel(dir/"entry.json"),rel(dir/"undone.json")});
    json::Value pt=json::Value::object();
    pt.set("host_fingerprint",before.get("fingerprint_before").string());
    pt.set("taken_account",before.get("taken_account_before").integer());pt.set("taken_epic",before.get("taken_epic_before").string());pt.set("taken_xbox",before.get("taken_xbox_before").string());pt.set("taken_crc",before.get("taken_crc_before").integer());
    j.patch.set(id,pt);
#ifdef MUTANT_PT_UNDO_NOOP
    return true;
#endif
    run(j,true);
    prune(id);
    if(auto* q=find(id)){refreshIn(*q);try {writeIndex();} catch(const std::exception& e) {launcher::logSwallow("playthroughs: saving the index after a refresh",e);}}
    return true;
}
}
