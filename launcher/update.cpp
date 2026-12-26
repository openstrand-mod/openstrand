// Update check core (update.h). Mutants: MUTANT_UPDATE_* (update_test.cpp must fail on each).
#include "update.h"
#include <sstream>
#include "../dist/sha256.h"
#include "../common/json.h"
#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace launcher::update {
namespace {
const std::string DownloadPath="https://github.com/openstrand-mod/openstrand/releases/download/";
const std::string PagePath="https://github.com/openstrand-mod/openstrand/releases/";
bool digits(const std::string& s,size_t max=9) {
    return !s.empty()&&s.size()<=max&&std::all_of(s.begin(),s.end(),[](unsigned char c){return c>='0'&&c<='9';});
}
bool plainChars(const std::string& s) {
    return !s.empty()&&std::all_of(s.begin(),s.end(),[](unsigned char c){return std::isalnum(c)||c=='-';});
}
std::string trimmed(const std::string& s) {
    auto a=s.find_first_not_of(" \t\r\n"),b=s.find_last_not_of(" \t\r\n");
    return a==std::string::npos?std::string():s.substr(a,b-a+1);
}
// The value of `key` in launcher.ini's [launcher] section.
std::string iniValue(const std::string& ini,const std::string& key) {
    std::istringstream in(ini);std::string row;bool inside=false;
    while(std::getline(in,row)) {
        row=trimmed(row);
        if(!row.empty()&&row[0]=='['){inside=row=="[launcher]";continue;}
        auto eq=row.find('=');
        if(inside&&eq!=std::string::npos&&trimmed(row.substr(0,eq))==key)return trimmed(row.substr(eq+1));
    }
    return {};
}
std::vector<std::string> split(const std::string& s,char c) {
    std::vector<std::string> out;size_t at=0;
    for(;;){auto n=s.find(c,at);out.push_back(s.substr(at,n==std::string::npos?n:n-at));if(n==std::string::npos)break;at=n+1;}
    return out;
}
bool coreNumber(const std::string& s,uint64_t& v) {
    if(!digits(s)||(s.size()>1&&s[0]=='0'))return false;
    v=std::stoull(s);return true;
}
int cmp(uint64_t a,uint64_t b) {return a<b?-1:a>b?1:0;}
int compareIds(const std::string& a,const std::string& b) {
    bool na=digits(a,64),nb=digits(b,64);
    if(na&&nb)return a.size()!=b.size()?(a.size()<b.size()?-1:1):a<b?-1:a>b?1:0;
    if(na!=nb)return na?-1:1;
    return a<b?-1:a>b?1:0;
}
}

Version parseVersion(const std::string& text) {
    Version v;std::string s=text;
    if(!s.empty()&&s[0]=='v')s.erase(0,1);
    if(s.empty()||s.size()>64)return v;
    auto plus=s.find('+');
    if(plus!=std::string::npos){for(auto& id:split(s.substr(plus+1),'.'))if(!plainChars(id))return v;s.erase(plus);}
    std::string pre;auto dash=s.find('-');
    if(dash!=std::string::npos){pre=s.substr(dash+1);s.erase(dash);if(pre.empty())return v;}
    auto core=split(s,'.');
    if(core.size()!=3||!coreNumber(core[0],v.major)||!coreNumber(core[1],v.minor)||!coreNumber(core[2],v.patch))return v;
    if(!pre.empty())for(auto& id:split(pre,'.')){
        if(!plainChars(id)||(digits(id,64)&&id.size()>1&&id[0]=='0'))return v;
        v.pre.push_back(id);
    }
    v.valid=true;return v;
}

int compare(const Version& a,const Version& b) {
    if(a.valid!=b.valid)return a.valid?1:-1;
#ifdef MUTANT_UPDATE_NUMERIC
    {auto s=[](uint64_t n){return std::to_string(n);};   // "10" < "9"
     if(s(a.major)!=s(b.major))return s(a.major)<s(b.major)?-1:1;
     if(s(a.minor)!=s(b.minor))return s(a.minor)<s(b.minor)?-1:1;
     if(s(a.patch)!=s(b.patch))return s(a.patch)<s(b.patch)?-1:1;}
#else
    if(int c=cmp(a.major,b.major))return c;
    if(int c=cmp(a.minor,b.minor))return c;
    if(int c=cmp(a.patch,b.patch))return c;
#endif
#ifdef MUTANT_UPDATE_SEMVER_PRE
    return 0;   // 1.0.0-rc.1 equal to 1.0.0
#else
    if(a.pre.empty()||b.pre.empty())return a.pre.empty()==b.pre.empty()?0:a.pre.empty()?1:-1;
    for(size_t i=0;i<a.pre.size()&&i<b.pre.size();++i)if(int c=compareIds(a.pre[i],b.pre[i]))return c;
    return cmp(a.pre.size(),b.pre.size());
#endif
}

std::string stagedName(const std::string& tag) {
#ifndef MUTANT_UPDATE_TAG_PATH
    if(tag.empty()||tag.size()>64||!std::isalnum(static_cast<unsigned char>(tag[0]))||tag.find("..")!=std::string::npos)return {};
    for(unsigned char c:tag)if(!std::isalnum(c)&&c!='.'&&c!='_'&&c!='+'&&c!='-')return {};
#endif
    return "OpenStrand-Setup-"+tag+".exe";
}

std::string assetUrl(const std::string& tag,const std::string& name){return DownloadPath+tag+"/"+name;}
bool allowedUrl(const std::string& url) {
#ifdef MUTANT_UPDATE_URL_ANY
    return url.compare(0,8,"https://")==0;
#else
    if(url==ListUrl)return true;
    if(url.compare(0,DownloadPath.size(),DownloadPath)!=0)return false;
    auto rest=url.substr(DownloadPath.size());auto slash=rest.find('/');
    if(slash==std::string::npos)return false;
    auto tag=rest.substr(0,slash),name=rest.substr(slash+1);
    return !stagedName(tag).empty()&&(name==SetupAsset||name==SetupHashAsset);
#endif
}

namespace {
bool assetName(const std::string& have,const char* want) {
#ifdef MUTANT_UPDATE_ASSET_CHOICE
    std::string key=std::string(want)==SetupAsset?"Setup":"sha256";return have.find(key)!=std::string::npos;
#else
    return have==want;
#endif
}
std::string str(const json::Value& v,const char* key) {const auto& s=v.get(key);return s.isString()?s.string():std::string();}
bool one(const json::Value& r,Release& out) {
    if(!r.isObject())return false;
#ifndef MUTANT_UPDATE_DRAFT
    if(r.get("draft").boolean())return false;
#endif
    Release x;x.tag=str(r,"tag_name");x.page=str(r,"html_url");x.version=parseVersion(x.tag);
    if(!x.version.valid||stagedName(x.tag).empty()||x.page.compare(0,PagePath.size(),PagePath)!=0)return false;
    for(auto& a:r.get("assets").items()) {
        auto name=str(a,"name"),url=str(a,"browser_download_url");
#ifdef MUTANT_UPDATE_URL_TAG
        bool own=allowedUrl(url);
#else
        bool own=url==DownloadPath+x.tag+"/"+name&&allowedUrl(url);
#endif
        if(!own)continue;
        if(assetName(name,SetupAsset)&&x.setupUrl.empty()){
            auto size=a.get("size").integer();
            if(size<=0||uint64_t(size)>MaxSetupBytes)continue;
            x.setupUrl=url;x.setupSize=uint64_t(size);
        }
        else if(assetName(name,SetupHashAsset)&&x.hashUrl.empty())x.hashUrl=url;
    }
    if(x.setupUrl.empty()||x.hashUrl.empty())return false;
    out=std::move(x);return true;
}
}

std::vector<Release> parseReleases(const std::string& text) {
    auto v=json::parseFile(text,MaxListBytes);
    std::vector<Release> out;Release r;
    if(v.isArray()){for(auto& item:v.items())if(one(item,r))out.push_back(r);}
    else if(one(v,r))out.push_back(r);
    return out;
}

Settings settingsFromIni(const std::string& ini) {
    Settings s;
    auto on=[&](const char* key,bool fallback){auto v=iniValue(ini,key);return v=="1"?true:v=="0"?false:fallback;};
    s.check=on("update_check",true);s.prereleases=on("update_prereleases",false);
    auto last=iniValue(ini,"update_last");
    if(digits(last,12))s.last=int64_t(std::stoull(last));
    auto skipped=iniValue(ini,"update_skipped");
    if(!stagedName(skipped).empty())s.skipped=skipped;
    return s;
}

std::vector<std::pair<std::string,std::string>> settingsPairs(const Settings& s) {
    return {{"update_check",s.check?"1":"0"},{"update_prereleases",s.prereleases?"1":"0"},
            {"update_last",std::to_string(s.last<0?0:s.last)},{"update_skipped",s.skipped}};
}

bool due(const Settings& s,int64_t now) {
#ifndef MUTANT_UPDATE_OFF
    if(!s.check)return false;
#endif
#ifdef MUTANT_UPDATE_DAILY
    return true;
#else
    return s.last>now||now-s.last>=CheckInterval;
#endif
}

std::optional<Release> choose(const std::vector<Release>& list,const std::string& current,const Settings& s) {
    auto have=parseVersion(current);
    if(!have.valid)return std::nullopt;
    const Release* best=nullptr;
    for(auto& r:list) {
#ifndef MUTANT_UPDATE_PRERELEASE_OPTIN
        if(r.version.prerelease()&&!s.prereleases)continue;
#endif
#ifdef MUTANT_UPDATE_OLDER
        if(compare(r.version,have)==0)continue;
#else
        if(compare(r.version,have)<=0)continue;
#endif
        if(!best||compare(r.version,best->version)>0)best=&r;
    }
    if(!best)return std::nullopt;
    return *best;
}

std::string parseHash(const std::string& text,const std::string& name) {
    std::vector<std::vector<std::string>> lines;std::vector<std::string> words;std::string w;
    for(char c:text+"\n") {
        if(c==' '||c=='\t'||c=='\r'){if(!w.empty())words.push_back(w);w.clear();continue;}
        if(c!='\n'){w+=c;continue;}
        if(!w.empty())words.push_back(w);
        w.clear();if(!words.empty())lines.push_back(words);words.clear();
    }
    if(lines.size()!=1||lines[0].size()>2)return {};
    auto hex=lines[0][0];
    if(hex.size()!=64)return {};
    for(auto& c:hex){if(c>='A'&&c<='F')c=char(c-'A'+'a');if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return {};}
    if(lines[0].size()==2) {
        auto n=lines[0][1];if(!n.empty()&&n[0]=='*')n.erase(0,1);
#ifndef MUTANT_UPDATE_HASH_NAME
        if(n!=name)return {};
#endif
    }
    return hex;
}

bool hashMatches(const std::string& bytes,const std::string& hex) {
    if(hex.size()!=64)return false;
    char have[65];sha256_hex(bytes.data(),bytes.size(),have);
    return hex==have;
}

std::string blocked(bool gameRunning) {
#ifdef MUTANT_UPDATE_GAME
    gameRunning=false;
#endif
    if(gameRunning)return "Close the game first. OpenStrand never updates while the game is running.";
    return {};
}

namespace {
bool get(const Fetch& fetch,const std::string& url,size_t max,int& status,std::string& body,const std::string& current) {
    std::string at=url;
#ifdef MUTANT_UPDATE_QUERY
    at+="&client="+current;
#else
    (void)current;
#endif
    if(!allowedUrl(at))return false;
    status=0;body.clear();return fetch(at,max,status,body);
}
}

Outcome check(const Fetch& fetch,const std::string& current,const Settings& s,int64_t now,bool force) {
    Outcome o;
    if(!force&&!s.check){o.state=State::Off;return o;}
    if(!force&&!due(s,now)){o.state=State::NotDue;return o;}
    int status=0;std::string body;
    if(!get(fetch,ListUrl,MaxListBytes,status,body,current)){
        o.state=State::Offline;o.message="Could not reach the release page.";
#ifdef MUTANT_UPDATE_OFFLINE_LOUD
        o.state=State::Failed;
#endif
        return o;
    }
    o.asked=true;
    if(status!=200){o.state=State::Failed;o.message="The release page answered HTTP "+std::to_string(status)+".";return o;}
    std::vector<Release> list;
    try{list=parseReleases(body);}catch(const std::exception&){o.state=State::Failed;o.message="The release page's answer could not be read.";return o;}
    Settings seen=s;if(force)seen.skipped.clear();
    auto pick=choose(list,current,seen);
#ifndef MUTANT_UPDATE_SKIPPED
    if(pick&&!force&&pick->tag==s.skipped){o.state=State::Skipped;o.release=*pick;o.message="Version "+pick->tag+" was skipped.";return o;}
#endif
    if(!pick){o.state=State::Current;o.message="OpenStrand "+current+" is up to date.";return o;}
    o.state=State::Available;o.release=*pick;o.message="OpenStrand "+pick->tag+" is available (this is "+current+").";
    return o;
}

Download download(const Fetch& fetch,const Release& r) {
    Download d;int status=0;std::string hashText;
    if(!get(fetch,r.hashUrl,MaxHashBytes,status,hashText,r.tag)||status!=200){d.message="Could not get the checksum of "+r.tag+". Nothing was downloaded.";return d;}
    auto hex=parseHash(hashText,SetupAsset);
    if(hex.empty()){d.message="The checksum published with "+r.tag+" is not readable. Nothing was installed.";return d;}
    if(!get(fetch,r.setupUrl,size_t(r.setupSize<MaxSetupBytes?r.setupSize:MaxSetupBytes),status,d.bytes,r.tag)||status!=200){d.bytes.clear();d.message="The download of "+r.tag+" did not finish.";return d;}
#ifndef MUTANT_UPDATE_SIZE
    if(d.bytes.size()!=r.setupSize){d.bytes.clear();d.message="The download of "+r.tag+" has the wrong size. Nothing was installed.";return d;}
#endif
#ifndef MUTANT_UPDATE_HASH_SKIP
    if(!hashMatches(d.bytes,hex)){d.bytes.clear();d.message="The download of "+r.tag+" does not match its published SHA-256. Nothing was installed.";return d;}
#endif
    d.sha256=hex;d.ok=true;return d;
}
}
