// The launcher's update check without a network or a window (update.h): version precedence, the release list, the
// choice of an update, the daily limit, the settings, the checksum file, which addresses may be asked for, the check
// and the download over a stand-in Fetch. MUTANT_UPDATE_* must fail here.
#include "update.h"
#include "update_stage.h"
#include <fstream>
#include "../dist/sha256.h"
#include <cstdio>
#include <map>
#include "../common/test_support.h"
using namespace launcher::update;

static const std::string Down="https://github.com/openstrand-mod/openstrand/releases/download/";
static std::string sha(const std::string& bytes){char h[65];sha256_hex(bytes.data(),bytes.size(),h);return h;}
// One release as GitHub's list shows it. The hash asset comes first on purpose.
static std::string release(const std::string& tag,const std::string& setup,bool draft=false,bool flagged=true,const std::string& hashUrlTag="") {
    std::string t=hashUrlTag.empty()?tag:hashUrlTag;
    return "{\"tag_name\":\""+tag+"\",\"draft\":"+(draft?"true":"false")+",\"prerelease\":"+(flagged?"true":"false")+",\"html_url\":\"https://github.com/openstrand-mod/openstrand/releases/tag/"+tag+"\","
        "\"assets\":[{\"name\":\"OpenStrand-Setup.exe.sha256\",\"size\":90,\"browser_download_url\":\""+Down+t+"/OpenStrand-Setup.exe.sha256\"},"
        "{\"name\":\"openstrand-"+tag+".zip\",\"size\":5,\"browser_download_url\":\""+Down+tag+"/openstrand-"+tag+".zip\"},"
        "{\"name\":\"OpenStrand-Setup.exe\",\"size\":"+std::to_string(setup.size())+",\"browser_download_url\":\""+Down+tag+"/OpenStrand-Setup.exe\"}]}";
}
static std::string list(std::initializer_list<std::string> items){std::string s="[";for(auto& i:items){if(s.size()>1)s+=",";s+=i;}return s+"]";}

struct Net {
    std::map<std::string,std::pair<int,std::string>> pages;
    std::vector<std::string> asked;
    bool down=false;
    Fetch fetch(){return [this](const std::string& url,size_t,int& status,std::string& body){
        asked.push_back(url);if(down)return false;
        auto at=pages.find(url);if(at==pages.end()){status=404;return true;}
        status=at->second.first;body=at->second.second;return true;};}
};

static void versions() {
    auto v=parseVersion("v1.2.3-rc.1+build.5");
    CHECK(v.valid&&v.major==1&&v.minor==2&&v.patch==3&&v.pre.size()==2&&v.pre[0]=="rc"&&v.pre[1]=="1");
    CHECK(parseVersion("0.2.1").valid&&!parseVersion("0.2.1").prerelease()&&parseVersion("0.1.0-dev").prerelease());
    for(auto bad:{"","1.2","1.2.3.4","1.2.x","01.2.3","1.2.3-","1.2.3-01","v","1.2.3-a..b","1.2.3-a b","99999999999.0.0","1.2.3+"})CHECK(!parseVersion(bad).valid);
    auto less=[](const char* a,const char* b){return compare(parseVersion(a),parseVersion(b))<0&&compare(parseVersion(b),parseVersion(a))>0;};
    CHECK(less("0.9.0","0.10.0"));            // numbers, not text
    CHECK(less("0.2.9","0.2.10"));
    CHECK(less("0.2.1","1.0.0"));
    CHECK(less("1.0.0-alpha","1.0.0"));       // a pre-release precedes its release
    CHECK(less("1.0.0-alpha","1.0.0-alpha.1"));
    CHECK(less("1.0.0-alpha.1","1.0.0-alpha.beta"));
    CHECK(less("1.0.0-alpha.9","1.0.0-alpha.10"));
    CHECK(less("1.0.0-beta.2","1.0.0-beta.11"));
    CHECK(less("1.0.0-rc.1","1.0.0"));
    CHECK(compare(parseVersion("1.0.0+a"),parseVersion("v1.0.0"))==0);
    CHECK(compare(parseVersion("nonsense"),parseVersion("0.0.1"))<0);
}

static void releases() {
    const std::string setup="setup-bytes";
    auto all=parseReleases(list({release("v0.3.0",setup),release("v0.4.0-rc.1",setup),release("v0.5.0",setup,true),release("v0.2.1",setup)}));
    CHECK(all.size()==3);                      // the draft is left out
    CHECK(all[0].tag=="v0.3.0"&&all[0].setupUrl==Down+"v0.3.0/OpenStrand-Setup.exe"&&all[0].hashUrl==Down+"v0.3.0/OpenStrand-Setup.exe.sha256");
    CHECK(all[0].setupSize==setup.size()&&all[0].page=="https://github.com/openstrand-mod/openstrand/releases/tag/v0.3.0");
    CHECK(parseReleases(release("v0.3.0",setup)).size()==1);   // `latest` answers with one object
    // A release without its checksum or Setup, with an unreadable tag, from another project's address or with an
    // asset address that names another release is not offered.
    CHECK(parseReleases("[{\"tag_name\":\"v1.0.0\",\"html_url\":\"https://github.com/openstrand-mod/openstrand/releases/tag/v1.0.0\",\"assets\":[]}]").empty());
    CHECK(parseReleases(list({release("latest",setup)})).empty());
    CHECK(parseReleases(list({release("v1.0.0",setup,false,true,"v0.9.0")})).empty());
    auto foreign=release("v1.0.0",setup);foreign.replace(foreign.find("openstrand-mod/openstrand/releases/tag"),20,"someone/else/releases");
    CHECK(parseReleases(list({foreign})).empty());
    auto zero=release("v1.0.0","");CHECK(parseReleases(list({zero})).empty());
    auto big=release("v1.0.0",setup);big.replace(big.find("\"size\":"+std::to_string(setup.size())),9,"\"size\":999999999999");
    CHECK(parseReleases(list({big})).empty());
    bool threw=false;try{parseReleases("<html>");}catch(const std::exception&){threw=true;}CHECK(threw);
}

static void choice() {
    const std::string setup="x";
    auto all=parseReleases(list({release("v0.10.0",setup),release("v0.9.0",setup),release("v0.11.0-rc.1",setup),release("v0.2.1",setup)}));
    Settings s;
    auto pick=choose(all,"0.2.1",s);
    CHECK(pick&&pick->tag=="v0.10.0");                     // newest stable, numerically
    CHECK(!choose(all,"v0.10.0",s));                       // the same version: nothing
    CHECK(!choose(all,"0.12.0",s));                        // newer than every release: nothing, never a downgrade
    s.prereleases=true;
    pick=choose(all,"0.10.0",s);
    CHECK(pick&&pick->tag=="v0.11.0-rc.1");                // only with the opt-in
    CHECK(!choose(all,"0.11.0",s));                        // the release is newer than its candidate
    CHECK(choose(all,"0.11.0-beta.1",s));
    CHECK(!choose(all,"not a version",Settings()));
    CHECK(!choose({},"0.2.1",Settings()));
    // The GitHub pre-release flag is the project's alpha label on every release; the version decides.
    CHECK(choose(parseReleases(list({release("v0.3.0",setup,false,true)})),"0.2.1",Settings()));
    CHECK(!choose(parseReleases(list({release("v0.3.0-rc.2",setup,false,false)})),"0.2.1",Settings()));
}

static void settings() {
    Settings d=settingsFromIni("");
    CHECK(d.check&&!d.prereleases&&d.last==0&&d.skipped.empty());
    auto s=settingsFromIni("[launcher]\nupdate_check=0\nupdate_prereleases=1\nupdate_last=1795000000\nupdate_skipped=v0.3.0\n");
    CHECK(!s.check&&s.prereleases&&s.last==1795000000&&s.skipped=="v0.3.0");
    auto back=settingsFromIni("[launcher]\n"+[&]{std::string t;for(auto& kv:settingsPairs(s))t+=kv.first+"="+kv.second+"\n";return t;}());
    CHECK(!back.check&&back.prereleases&&back.last==s.last&&back.skipped==s.skipped);
    auto odd=settingsFromIni("[launcher]\nupdate_check=maybe\nupdate_last=-5\nupdate_skipped=../evil\n");
    CHECK(odd.check&&odd.last==0&&odd.skipped.empty());
    CHECK(due(d,1795000000));                               // never checked
    Settings t;t.last=1000000;
    CHECK(!due(t,1000000+CheckInterval-1)&&due(t,1000000+CheckInterval));
    CHECK(due(t,500000));                                   // the clock went back
    t.check=false;CHECK(!due(t,1000000+10*CheckInterval));  // switched off
}

static void hashes() {
    const std::string h(64,'a');
    CHECK(parseHash(h+"  OpenStrand-Setup.exe\n","OpenStrand-Setup.exe")==h);
    CHECK(parseHash(h+" *OpenStrand-Setup.exe\r\n","OpenStrand-Setup.exe")==h);
    CHECK(parseHash(h+"\n","OpenStrand-Setup.exe")==h);
    CHECK(parseHash("ABCDEF"+std::string(58,'0')+"\n","x")=="abcdef"+std::string(58,'0'));
    CHECK(parseHash(h+"  other.exe\n","OpenStrand-Setup.exe").empty());
    CHECK(parseHash(h+"  OpenStrand-Setup.exe\n"+h+"  OpenStrand-Setup.exe\n","OpenStrand-Setup.exe").empty());
    CHECK(parseHash(h.substr(1)+"\n","x").empty()&&parseHash(h+"0\n","x").empty()&&parseHash("zz"+h.substr(2)+"\n","x").empty());
    CHECK(parseHash("","x").empty()&&parseHash("<html>404</html>","x").empty()&&parseHash(h+" a b\n","a").empty());
    CHECK(hashMatches("abc","ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    CHECK(!hashMatches("abd","ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    CHECK(!hashMatches("abc","")&&!hashMatches("abc","ba78"));
}

static void addresses() {
    CHECK(allowedUrl(ListUrl)&&allowedUrl(Down+"v0.3.0/OpenStrand-Setup.exe")&&allowedUrl(Down+"v0.3.0-rc.1/OpenStrand-Setup.exe.sha256"));
    for(auto bad:{"http://api.github.com/repos/openstrand-mod/openstrand/releases?per_page=20","https://example.com/OpenStrand-Setup.exe",
                  "https://github.com/someone/else/releases/download/v1/OpenStrand-Setup.exe",
                  "https://api.github.com/repos/openstrand-mod/openstrand/releases?per_page=20&client=0.2.1",
                  "https://github.com/openstrand-mod/openstrand/releases/download/v1/other.exe",
                  "https://github.com/openstrand-mod/openstrand/releases/download/../OpenStrand-Setup.exe",
                  "https://github.com/openstrand-mod/openstrand/releases/download/v1/x/OpenStrand-Setup.exe",
                  "https://github.com/openstrand-mod/openstrand/releases/download/OpenStrand-Setup.exe",
                  "https://github.com/openstrand-mod/openstrand/releases/download/v1/OpenStrand-Setup.exe?id=7"})CHECK(!allowedUrl(bad));
    CHECK(stagedName("v0.3.0")=="OpenStrand-Setup-v0.3.0.exe");
    for(auto bad:{"","../x","a/b","a\\b","-x","v1..2","C:\\x"})CHECK(stagedName(bad).empty());
    CHECK(blocked(true)!=""&&blocked(false).empty());
}

static void checking() {
    const std::string setup="the new Setup";
    Net net;net.pages[ListUrl]={200,list({release("v0.3.0",setup),release("v0.2.1",setup)})};
    Settings s;const int64_t now=1795000000;
    auto o=check(net.fetch(),"0.2.1",s,now,false);
    CHECK(o.state==State::Available&&o.release.tag=="v0.3.0"&&o.asked&&!o.message.empty());
    CHECK(net.asked.size()==1&&net.asked[0]==ListUrl);      // the one request there is, with nothing added to it
    net.asked.clear();
    o=check(net.fetch(),"0.3.0",s,now,false);CHECK(o.state==State::Current&&o.asked);
    // Not due, or switched off: no request at all.
    net.asked.clear();s.last=now-100;
    o=check(net.fetch(),"0.2.1",s,now,false);CHECK(o.state==State::NotDue&&!o.asked&&net.asked.empty());
    o=check(net.fetch(),"0.2.1",s,now,true);CHECK(o.state==State::Available&&net.asked.size()==1);   // About's button ignores the day
    net.asked.clear();s=Settings();s.check=false;
    o=check(net.fetch(),"0.2.1",s,now,false);CHECK(o.state==State::Off&&net.asked.empty());
    o=check(net.fetch(),"0.2.1",s,now,true);CHECK(o.state==State::Available);                        // ... and so does the switch
    // A skipped version is not offered by the automatic check, but is by the button.
    s=Settings();s.skipped="v0.3.0";
    o=check(net.fetch(),"0.2.1",s,now,false);CHECK(o.state==State::Skipped&&o.release.tag=="v0.3.0");
    o=check(net.fetch(),"0.2.1",s,now,true);CHECK(o.state==State::Available);
    // Offline: quiet, and not recorded as a check.
    net.down=true;
    o=check(net.fetch(),"0.2.1",Settings(),now,false);CHECK(o.state==State::Offline&&!o.asked);
    net.down=false;
    // An error answer or an odd one is a message, recorded.
    net.pages[ListUrl]={403,"rate limited"};
    o=check(net.fetch(),"0.2.1",Settings(),now,false);CHECK(o.state==State::Failed&&o.asked&&o.message.find("403")!=std::string::npos);
    net.pages[ListUrl]={200,"<html>"};
    o=check(net.fetch(),"0.2.1",Settings(),now,false);CHECK(o.state==State::Failed&&o.asked);
    // Pre-releases only with the opt-in.
    net.pages[ListUrl]={200,list({release("v0.4.0-rc.1",setup)})};
    o=check(net.fetch(),"0.2.1",Settings(),now,false);CHECK(o.state==State::Current);
    Settings p;p.prereleases=true;
    o=check(net.fetch(),"0.2.1",p,now,false);CHECK(o.state==State::Available&&o.release.tag=="v0.4.0-rc.1");
}

static void downloading() {
    const std::string setup="MZ the new Setup bytes";
    Net net;net.pages[ListUrl]={200,list({release("v0.3.0",setup)})};
    auto rel=check(net.fetch(),"0.2.1",Settings(),1795000000,true).release;
    net.pages[rel.hashUrl]={200,sha(setup)+"  OpenStrand-Setup.exe\n"};net.pages[rel.setupUrl]={200,setup};
    net.asked.clear();
    auto d=download(net.fetch(),rel);
    CHECK(d.ok&&d.bytes==setup&&d.sha256==sha(setup)&&net.asked.size()==2&&net.asked[0]==rel.hashUrl&&net.asked[1]==rel.setupUrl);
    // Different bytes, the right size: refused, and nothing is handed back.
    net.pages[rel.setupUrl]={200,"MZ the NEW Setup bytes"};
    d=download(net.fetch(),rel);CHECK(!d.ok&&d.bytes.empty()&&d.message.find("SHA-256")!=std::string::npos);
    // The right bytes with a hash that names no such file, an unreadable hash file, or none.
    net.pages[rel.setupUrl]={200,setup};
    net.pages[rel.hashUrl]={200,sha(setup)+"  something-else.exe\n"};CHECK(!download(net.fetch(),rel).ok);
    net.pages[rel.hashUrl]={200,"<html>"};CHECK(!download(net.fetch(),rel).ok);
    net.pages[rel.hashUrl]={404,""};CHECK(!download(net.fetch(),rel).ok);
    net.pages[rel.hashUrl]={200,sha(setup)+"\n"};CHECK(download(net.fetch(),rel).ok);
    // A body of another size than the release lists, even with a matching hash.
    net.pages[rel.setupUrl]={200,setup+"!"};net.pages[rel.hashUrl]={200,sha(setup+"!")+"\n"};
    d=download(net.fetch(),rel);CHECK(!d.ok&&d.bytes.empty());
    // The network failing half way, or the Setup missing.
    net.pages[rel.setupUrl]={200,setup};net.pages[rel.hashUrl]={200,sha(setup)+"\n"};
    net.pages.erase(rel.setupUrl);CHECK(!download(net.fetch(),rel).ok);
    net.down=true;CHECK(!download(net.fetch(),rel).ok);
    // A release whose addresses are not the project's is never fetched.
    net.down=false;auto evil=rel;evil.setupUrl="https://example.com/OpenStrand-Setup.exe";net.asked.clear();
    CHECK(!download(net.fetch(),evil).ok);
    for(auto& a:net.asked)CHECK(a.compare(0,8,"https://")==0&&allowedUrl(a));
}

static void staging() {
    namespace fs = std::filesystem;
    testsup::TempDir temp("update-stage");
    const fs::path directory = temp.path / "update";
    Release release;
    release.tag = "v0.3.7";
    Download download{true, "MZ the verified Setup", "", sha("MZ the verified Setup")};
    bool damaged = false;
    bool written = false;
    auto write = [&](const fs::path& path, const std::string& bytes) {
        written = true;
        fs::create_directories(path.parent_path());
        std::ofstream(path, std::ios::binary) << (damaged ? "damaged" : bytes);
    };
    auto hash = [](const fs::path& path) {
        std::ifstream file(path, std::ios::binary);
        return sha({std::istreambuf_iterator<char>(file), {}});
    };
    const auto file = stageSetup(directory, release, download, write, hash);
    CHECK(file.filename() == "OpenStrand-Setup-v0.3.7.exe");
    CHECK(hash(file) == download.sha256);
    damaged = true;
    bool rejected = false;
    try { (void)stageSetup(directory, release, download, write, hash); }
    catch (const std::runtime_error&) { rejected = true; }
    CHECK(rejected && !fs::exists(file));
    release.tag = "../escape";
    written = false;
    rejected = false;
    try { (void)stageSetup(directory, release, download, write, hash); }
    catch (const std::runtime_error&) { rejected = true; }
    CHECK(rejected && !written);
}

int main() {
    versions();releases();choice();settings();hashes();addresses();checking();downloading();staging();
    if(failures){std::fprintf(stderr,"%d update checks failed\n",failures);return 1;}
    std::puts("update checks passed");return 0;
}
