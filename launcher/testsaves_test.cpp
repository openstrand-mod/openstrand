// Game-free oracle for testsaves.{h,cpp}: the pack (zip and folder) against its manifest, the refusals, and using a
// set (re-signed for the player, the co-op saves moved aside first, the ordinary saves never touched). Synthetic saves
// only (saves_vectors.h). With a second argument, also a pack made by tools/make_test_saves.py (test_testsaves.py).
#include "testsaves.h"
#include "saves.h"
#include "saves_vectors.h"
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <random>
#define TEST_LABEL "launcher"
#include "../common/test_support.h"
namespace fs=std::filesystem;
using namespace launcher;
using namespace launcher::testsaves;
template<class F> static bool refusedPack(F f) {try{f();}catch(const PackError&){return true;}catch(const std::exception&){}return false;}
#define VEC(v) std::string(v,sizeof(v)-1)
static std::string read(const fs::path& p) {std::ifstream f(p,std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});}
static std::string big(size_t extra,unsigned seed) {   // a valid checkpoint of any size (saves_test.cpp)
    std::string a=VEC(VectorA);size_t meta=std::stoul(a.substr(0,8)),picture=std::stoul(a.substr(8,8));
    std::string block=a.substr(24+meta+picture);std::mt19937 r(seed);for(size_t i=0;i<extra;++i)block+=char(r());
    std::string out;for(size_t v:{meta,picture,block.size()}){auto t=std::to_string(v);t.resize(8,'\0');out+=t;}
    return out+a.substr(24,meta+picture)+block;
}
// Every file under a folder with its bytes: "nothing changed" is this map being equal before and after.
static std::map<std::string,std::string> tree(const fs::path& root) {
    std::map<std::string,std::string> out;std::error_code ec;
    for(fs::recursive_directory_iterator it(root,ec),end;!ec&&it!=end;it.increment(ec))if(it->is_regular_file())out[it->path().lexically_relative(root).generic_string()]=read(it->path());
    return out;
}
// A zip as the release's is made (stored entries), or with one entry deflated (method 8) when `deflate` names it.
static void zip(const fs::path& out,const std::vector<std::pair<std::string,std::string>>& files,const std::string& deflate="") {
    std::string body,cd;
    for(auto& f:files) {
        uint32_t at=uint32_t(body.size()),crc=saves::crc32(f.second),method=f.first==deflate?8:0;
        body+="PK\x03\x04";testsup::put_le(body,20,2);testsup::put_le(body,0,2);testsup::put_le(body,method,2);testsup::put_le(body,0,2);testsup::put_le(body,0x21,2);testsup::put_le(body,crc,4);testsup::put_le(body,uint32_t(f.second.size()),4);testsup::put_le(body,uint32_t(f.second.size()),4);
        testsup::put_le(body,uint32_t(f.first.size()),2);testsup::put_le(body,0,2);body+=f.first;body+=f.second;
        cd+="PK\x01\x02";testsup::put_le(cd,20,2);testsup::put_le(cd,20,2);testsup::put_le(cd,0,2);testsup::put_le(cd,method,2);testsup::put_le(cd,0,2);testsup::put_le(cd,0x21,2);testsup::put_le(cd,crc,4);testsup::put_le(cd,uint32_t(f.second.size()),4);testsup::put_le(cd,uint32_t(f.second.size()),4);
        testsup::put_le(cd,uint32_t(f.first.size()),2);testsup::put_le(cd,0,2);testsup::put_le(cd,0,2);testsup::put_le(cd,0,2);testsup::put_le(cd,0,2);testsup::put_le(cd,0,4);testsup::put_le(cd,at,4);cd+=f.first;
    }
    std::string end="PK\x05\x06";testsup::put_le(end,0,2);testsup::put_le(end,0,2);testsup::put_le(end,uint32_t(files.size()),2);testsup::put_le(end,uint32_t(files.size()),2);testsup::put_le(end,uint32_t(cd.size()),4);testsup::put_le(end,uint32_t(body.size()),4);testsup::put_le(end,0,2);
    testsup::write_file(out,body+cd+end);
}
struct Fixture {std::string id,title;std::vector<std::pair<std::string,std::string>> files;};   // (path in the pack, bytes)
static std::string manifest(const std::vector<Fixture>& sets,const std::map<std::string,std::string>& hashOverride={}) {
    std::string j="{\"schema\":1,\"version\":\"0.1.0-alpha.1\",\"sets\":[";
    for(size_t i=0;i<sets.size();++i) {
        auto& s=sets[i];j+=std::string(i?",":"")+"{\"id\":\""+s.id+"\",\"title\":\""+s.title+"\",\"description\":\"Synthetic.\\nTwo lines.\",\"episode\":3,\"play_time\":\"28 h\",\"source\":\"test\",\"files\":[";
        for(size_t k=0;k<s.files.size();++k){auto& f=s.files[k];auto o=hashOverride.find(f.first);
            j+=std::string(k?",":"")+"{\"path\":\""+f.first+"\",\"sha256\":\""+(o==hashOverride.end()?sha256(f.second):o->second)+"\",\"size\":"+std::to_string(f.second.size())+"}";}
        j+="]}";
    }
    return j+"]}";
}
static std::vector<std::pair<std::string,std::string>> entries(const std::vector<Fixture>& sets,const std::string& listing) {
    std::vector<std::pair<std::string,std::string>> out{{Manifest,listing}};
    for(auto& s:sets)for(auto& f:s.files)out.push_back(f);
    return out;
}
int main(int argc,char** argv) {
    require_exit_msg(argc==2||argc==3,"temporary test root required");fs::path root=argv[1];
    const std::string A=VEC(VectorA),B=VEC(VectorB),Profile=VEC(VectorProfile);
    const uint32_t accountB=39734272;const std::string userB="steam_76561198000000000";

    // SHA-256 (FIPS 180-2 examples) and version order
    require_exit_msg(sha256("")=="e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855","sha256 of nothing");
    require_exit_msg(sha256("abc")=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","sha256 abc");
    require_exit_msg(sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")=="248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1","sha256 two blocks");
    require_exit_msg(sha256(std::string(1000000,'a'))=="cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0","sha256 a million");
    require_exit_msg(versionBefore("0.1.0-alpha.9","0.1.0-alpha.10")&&!versionBefore("0.1.0-alpha.10","0.1.0-alpha.9")&&versionBefore("0.1.0","0.1.0.1")&&!versionBefore("1.0","1.0"),"versions compare by their numbers");

    const std::vector<Fixture> good={
        {"ep1","Episode 1 \xc3\xa9",{{"ep1/manualsave0/checkpoint.dat",A},{"ep1/autosave2/checkpoint.dat",big(3000,4)}}},
        {"late","Late game",{{"late/quicksave1/checkpoint.dat",B}}}};
    const std::string listing=manifest(good);
    auto packZip=root/"launcher"/"openstrand-test-saves-0.1.0-alpha.10.zip";zip(packZip,entries(good,listing));

    {   // reading the pack
        auto p=Pack::open(packZip);
        require_exit_msg(p.version=="0.1.0-alpha.1"&&p.sets.size()==2&&p.sets[0].id=="ep1"&&p.sets[0].title=="Episode 1 \xc3\xa9"&&p.sets[0].files.size()==2,"lists the sets");
        require_exit_msg(p.sets[0].description=="Synthetic.\nTwo lines."&&p.sets[0].episode==3&&p.sets[0].playTime=="28 h"&&p.sets[0].source=="test","reads a set's details");
        require_exit_msg(p.read(p.sets[1].files[0])==B&&p.find("late")&&!p.find("nope"),"reads a file through the zip");
        auto folder=root/"launcher"/FolderName;
        for(auto& e:entries(good,listing))testsup::write_file(folder/e.first,e.second);
        auto q=Pack::open(folder);require_exit_msg(q.sets.size()==2&&q.read(q.sets[0].files[1])==big(3000,4),"reads an extracted pack");
        require_exit_msg(find(root/"launcher")==folder,"an extracted pack in the test-saves folder comes first");
        fs::remove_all(folder);
        testsup::write_file(root/"launcher"/"openstrand-test-saves-0.1.0-alpha.9.zip","x");testsup::write_file(root/"launcher"/"other.zip","x");
        require_exit_msg(find(root/"launcher")==packZip,"else the newest zip beside the launcher");
        {auto legacy=root/"legacy"/"deathstranding-coop-test-saves-0.1.1-alpha.1.zip";fs::create_directories(legacy.parent_path());fs::copy_file(packZip,legacy);
         require_exit_msg(find(legacy.parent_path())==legacy,"a pack under the earlier name is found");
         testsup::write_file(root/"legacy"/"openstrand-test-saves-0.1.0-alpha.2.zip","x");require_exit_msg(find(legacy.parent_path())==legacy,"the newest version wins whatever its name");
         testsup::write_file(root/"legacy"/"openstrand-test-saves-0.2.0.zip","x");require_exit_msg(find(legacy.parent_path())==root/"legacy"/"openstrand-test-saves-0.2.0.zip","a newer pack under the new name wins");}
        require_exit_msg(!find(root/"empty"),"no pack, nothing found");
        auto l=listCommand(packZip);require_exit_msg(l.code==ExitOk&&l.message=="ep1\tEpisode 1 \xc3\xa9\nlate\tLate game\n","lists ids and titles");
        require_exit_msg(listCommand(std::nullopt).code==ExitPack&&listCommand(root/"none.zip").code==ExitPack,"a missing pack is exit 3");
    }
    {   // refusals: every one a PackError
        auto bad=[&](const char* name,const std::vector<std::pair<std::string,std::string>>& files,const std::string& deflate=""){auto p=root/"bad"/name;zip(p,files,deflate);return p;};
        // a file that is not a checkpoint folder's checkpoint.dat, listed in the manifest
        for(auto path:{"ep1/profile/profile.dat","ep1/manualsave0/notes.txt","ep1/manualsave0/checkpoint.dat.bak","ep1/../ep1/manualsave0/checkpoint.dat","late/manualsave0/checkpoint.dat","ep1/ManualSave0/checkpoint.dat","ep1/x/manualsave0/checkpoint.dat"}) {
            std::vector<Fixture> s={{"ep1","T",{{path,A}}}};
            require_exit_msg(refusedPack([&]{Pack::open(bad("path.zip",entries(s,manifest(s))));}),"a listed file that is not a checkpoint is refused");
        }
        {   // a file the manifest does not list
            auto files=entries(good,listing);files.push_back({"ep1/profile/profile.dat",Profile});
            require_exit_msg(refusedPack([&]{Pack::open(bad("extra.zip",files));}),"an unlisted file in the zip is refused");
            auto folder=root/"bad"/"extra-folder";for(auto& e:files)testsup::write_file(folder/e.first,e.second);
            require_exit_msg(refusedPack([&]{Pack::open(folder);}),"an unlisted file in the folder is refused");
            auto f2=entries(good,listing);f2.push_back({"README.txt","hello"});
            require_exit_msg(refusedPack([&]{Pack::open(bad("extra2.zip",f2));}),"any other file is refused");
        }
        {auto files=entries(good,listing);files.pop_back();require_exit_msg(refusedPack([&]{Pack::open(bad("missing.zip",files));}),"a listed file that is missing is refused");}
        require_exit_msg(refusedPack([&]{Pack::open(bad("deflated.zip",entries(good,listing),"ep1/manualsave0/checkpoint.dat"));}),"a compressed entry is refused");
        {auto files=entries(good,listing);files.push_back({"../escape.dat","x"});require_exit_msg(refusedPack([&]{Pack::open(bad("escape.zip",files));}),"an unsafe name is refused");}
        for(auto text:{"{","[]","{\"schema\":2,\"version\":\"1\",\"sets\":[]}","{\"schema\":1,\"version\":\"1\",\"sets\":[]}"}) {
            require_exit_msg(refusedPack([&]{std::string v;std::vector<Set> s;parseManifest(text,v,s);}),"a manifest of another kind is refused");
        }
        {std::vector<Fixture> twice={good[0],good[0]};require_exit_msg(refusedPack([&]{Pack::open(bad("twice.zip",entries({good[0]},manifest(twice))));}),"one id twice is refused");}
        {std::vector<Fixture> s={{"Bad Id","T",{{"Bad Id/manualsave0/checkpoint.dat",A}}}};require_exit_msg(refusedPack([&]{Pack::open(bad("id.zip",entries(s,manifest(s))));}),"an id with spaces is refused");}
        {std::vector<Fixture> s={{"ep1","",{{"ep1/manualsave0/checkpoint.dat",A}}}};require_exit_msg(refusedPack([&]{Pack::open(bad("title.zip",entries(s,manifest(s))));}),"a set without a title is refused");}
        {auto files=entries(good,listing);files[0].second[files[0].second.size()/2]^=1;require_exit_msg(refusedPack([&]{Pack::open(bad("crc.zip",files));}),"a damaged manifest is refused");}
        require_exit_msg(refusedPack([&]{Pack::open(bad("junk.zip",{}));})&&refusedPack([&]{testsup::write_file(root/"bad"/"junk2.zip",std::string(5000,'x'));Pack::open(root/"bad"/"junk2.zip");}),"what is not a zip is refused");
    }

    // using a set: the co-op data and the ordinary saves, as on a player's PC
    auto data=root/"local"/"OpenStrand",local=root/"local";
    auto coop=saves::gameFolder(data/"redirect-data"/"local")/std::to_string(accountB);
    auto ordinary=local/"KojimaProductions"/"DeathStrandingDC"/std::to_string(accountB);
    testsup::write_file(ordinary/"manualsave1"/"checkpoint.dat",A);testsup::write_file(ordinary/"profile"/"profile.dat",Profile);
    testsup::write_file(coop/"autosave5"/"checkpoint.dat",A);testsup::write_file(coop/"profile"/"profile.dat",Profile);
    const auto ordinaryBefore=tree(local/"KojimaProductions");
    require_exit_msg(coopAccount(data,local,accountB)==coop,"test saves go into the co-op account folder");
    {   // the Epic copy: its co-op saves are in redirect-data\locallow, signed "epic_<id>", the ordinary LocalLow never touched
        auto epicData=root/"epic"/"AppData"/"Local"/"OpenStrand",epicLocal=root/"epic"/"AppData"/"Local";
        auto id=saves::epicAccount("0123456789abcdef0123456789abcdef");require_exit_msg(id&&id->store==saves::Store::Epic,"an Epic account");
        auto where=saves::gameFolder(epicData/"redirect-data"/"locallow")/id->folder();
        require_exit_msg(coopAccount(epicData,epicLocal,*id)==where,"Epic test saves go into the locallow co-op account folder");
        auto o=useCommand(packZip,"ep1",epicData,epicLocal,*id,true,1000);
        require_exit_msg(o.code==ExitOk,o.message.c_str());
        require_exit_msg(saves::inspect(read(where/"manualsave0"/"checkpoint.dat")).user=="epic_0123456789abcdef0123456789abcdef","the Epic test save is signed for the Epic user");
        require_exit_msg(!fs::exists(saves::gameFolder(epicData/"redirect-data"/"local")),"and nothing lands in the local co-op tree");
        auto none=useCommand(packZip,"ep1",epicData,epicLocal,saves::Account::unknownEpic(),true,1000);
        require_exit_msg(none.code==ExitFailed&&none.message.find("Epic")!=std::string::npos&&none.message.find("Steam")==std::string::npos,"an unknown Epic account is told in Epic words");
    }
    {   // refused before anything changes
        const auto before=tree(data);
        require_exit_msg(useCommand(packZip,"ep1",data,local,accountB,false,1000).code==ExitRunning,"the game running: exit 4");
        require_exit_msg(tree(data)==before,"and nothing changed");
        require_exit_msg(useCommand(std::nullopt,"ep1",data,local,accountB,true,1000).code==ExitPack,"no pack: exit 3");
        require_exit_msg(useCommand(packZip,"nope",data,local,accountB,true,1000).code==ExitFailed,"an unknown id: exit 1");
        require_exit_msg(useCommand(packZip,"ep1",data,local,0,true,1000).code==ExitFailed,"no Steam account: exit 1");
        // the manifest's hash does not match the file: refused whole, nothing moved
        auto files=entries(good,manifest(good,{{"ep1/autosave2/checkpoint.dat",sha256("something else")}}));
        auto wrong=root/"bad"/"hash.zip";zip(wrong,files);
        auto o=useCommand(wrong,"ep1",data,local,accountB,true,1000);
        require_exit_msg(o.code==ExitPack,"a file that does not match its SHA-256 is refused (exit 3)");
        require_exit_msg(tree(data)==before,"and nothing changed");
        // the file's bytes changed after the manifest was made (same size)
        auto changed=entries(good,listing);changed[2].second[100]^=0x40;auto damaged=root/"bad"/"bytes.zip";zip(damaged,changed);
        require_exit_msg(useCommand(damaged,"ep1",data,local,accountB,true,1000).code==ExitPack&&tree(data)==before,"changed bytes are refused");
        // a listed checkpoint whose bytes are something else (a profile), with the right hash
        std::vector<Fixture> s={{"ep1","T",{{"ep1/manualsave0/checkpoint.dat",Profile}}}};auto prof=root/"bad"/"profile.zip";zip(prof,entries(s,manifest(s)));
        require_exit_msg(useCommand(prof,"ep1",data,local,accountB,true,1000).code==ExitPack&&tree(data)==before,"a checkpoint that is not one is refused");
        // a linked save folder in the co-op account is never moved (it could pull an outside folder into the backups)
        auto outside=root/"outside";testsup::write_file(outside/"checkpoint.dat",A);fs::create_directory_symlink(outside,coop/"autosave9");
        require_exit_msg(useCommand(packZip,"ep1",data,local,accountB,true,1000).code==ExitFailed&&!fs::exists(data/"backups")&&read(outside/"checkpoint.dat")==A,"linked save folders are refused");
        fs::remove(coop/"autosave9");require_exit_msg(tree(data)==before,"and nothing changed");
    }
    {   // used
        auto o=useCommand(packZip,"ep1",data,local,accountB,true,1000);
        require_exit_msg(o.code==ExitOk,o.message.c_str());
        require_exit_msg(o.message.find("Continue in the game loads Episode 1 \xc3\xa9.")==0,"says what Continue loads");
        require_exit_msg(o.moved==1&&o.aside==data/"backups"/"before-test-save-1000","reports the backup");
        require_exit_msg(read(o.aside/"autosave5"/"checkpoint.dat")==A,"the co-op saves that were there are in the backup");
        require_exit_msg(!fs::exists(coop/"autosave5"),"and no longer in the way");
        auto first=read(coop/"manualsave0"/"checkpoint.dat"),second=read(coop/"autosave2"/"checkpoint.dat");
        require_exit_msg(first==B,"the checkpoint is re-signed for the player's account");
        require_exit_msg(saves::inspect(second).user==userB&&second==saves::resign(big(3000,4),userB),"every checkpoint is re-signed for the player's account");
        require_exit_msg(fs::last_write_time(coop/"manualsave0"/"checkpoint.dat")>=fs::last_write_time(coop/"autosave2"/"checkpoint.dat"),"Continue's checkpoint is written last");
        require_exit_msg(read(coop/"profile"/"profile.dat")==Profile,"the profile stays");
        require_exit_msg(tree(local/"KojimaProductions")==ordinaryBefore,"the ordinary saves are never touched");
        auto again=useCommand(packZip,"late",data,local,accountB,true,1000);
        require_exit_msg(again.code==ExitOk&&again.aside==data/"backups"/"before-test-save-1000-2"&&again.moved==2,"a second use in the same second gets its own backup");
        require_exit_msg(read(again.aside/"manualsave0"/"checkpoint.dat")==B&&read(coop/"quicksave1"/"checkpoint.dat")==B&&!fs::exists(coop/"manualsave0"),"and replaces the first set");
        require_exit_msg(tree(local/"KojimaProductions")==ordinaryBefore,"the ordinary saves are still untouched");
    }
    {   // checkpoints the re-sign damaged before 2026-11-24: known by SHA-256, repaired exactly, nothing else touched
        const std::string place=saves::userForAccount(0),userC=saves::userForAccount(7);
        auto hex=[](const std::string& b){std::string h;for(unsigned char c:b){h+="0123456789abcdef"[c>>4];h+="0123456789abcdef"[c&15];}return h;};
        auto flip=[](std::string f,size_t at){f[at]^=0x20;return f;};
        require_exit_msg(KnownDamage.size()==36,"the 0.1.0-alpha.1 pack's 36 damaged checkpoints are known");
        for(auto& d:KnownDamage) {
            std::string a=d.damaged,b=d.repaired,m=d.mask;
            require_exit_msg(a.size()==64&&b.size()==64&&a!=b&&m.size()>=2&&m.size()<=14&&m.size()%2==0&&(a+b+m).find_first_not_of("0123456789abcdef")==std::string::npos
                  &&d.size>m.size()/2&&d.size<=saves::MaxSave,"each known damage names two files, at most seven bytes and a size");
            for(auto& e:KnownDamage)require_exit_msg(&e==&d||(a!=e.damaged&&a!=e.repaired),"no file is known twice, and no repaired file as damaged");
        }
        // Synthetic damage over every tail length 1..7, in files that end after an odd and an even number of words.
        std::vector<std::string> damaged,whole,text;std::vector<Damage> known;
        for(size_t k=0;k<14;++k) {
            auto d=saves::resign(big(200+k,unsigned(k)+40),place);size_t len=1+k%7;std::string mask;
            for(size_t i=0;i<len;++i)mask+=char(0x11*(i+1)+k);
            auto r=d;for(size_t i=0;i<len;++i)r[r.size()-len+i]^=mask[i];
            damaged.push_back(d);whole.push_back(r);text.push_back(sha256(d));text.push_back(sha256(r));text.push_back(hex(mask));
        }
        for(size_t k=0;k<14;++k)known.push_back({text[3*k].c_str(),text[3*k+1].c_str(),text[3*k+2].c_str(),damaged[k].size()});
        for(size_t k=0;k<14;++k) {
            require_exit_msg(repaired(damaged[k],known)==whole[k],"a known damaged checkpoint is repaired");
            require_exit_msg(repaired(saves::resign(damaged[k],userB),known)==saves::resign(whole[k],userB),"also re-signed for a player, for the same player");
            require_exit_msg(!repaired(whole[k],known)&&!repaired(saves::resign(whole[k],userB),known),"a whole checkpoint is never changed");
            require_exit_msg(!repaired(flip(saves::resign(damaged[k],userB),damaged[k].size()/2),known),"nor one that differs anywhere else");
        }
        require_exit_msg(!repaired(Profile,known)&&!repaired("junk",known)&&!repaired(A,known),"nor a profile, junk or an unknown checkpoint");
        {std::vector<Damage> wrong={{text[0].c_str(),text[4].c_str(),text[2].c_str(),damaged[0].size()}};
         require_exit_msg(!repaired(damaged[0],wrong),"a repair whose result is not the known whole file is not made");}

        // the co-op accounts as on a player's PC
        auto d=root/"repair"/"OpenStrand";auto game=saves::gameFolder(d/"redirect-data"/"local");
        auto mine=game/std::to_string(accountB),other=game/"7",outside=root/"repair-outside";
        testsup::write_file(mine/"manualsave0"/"checkpoint.dat",saves::resign(damaged[2],userB));
        testsup::write_file(mine/"autosave1"/"checkpoint.dat",saves::resign(whole[3],userB));
        testsup::write_file(mine/"quicksave2"/"checkpoint.dat",flip(saves::resign(damaged[4],userB),damaged[4].size()/2));
        testsup::write_file(mine/"notes"/"checkpoint.dat",saves::resign(damaged[8],userB));testsup::write_file(mine/"profile"/"profile.dat",Profile);
        testsup::write_file(outside/"checkpoint.dat",saves::resign(damaged[5],userB));fs::create_directory_symlink(outside,mine/"autosave9");
        testsup::write_file(other/"autosave0"/"checkpoint.dat",saves::resign(damaged[6],userC));
        auto before=tree(d);
        Repairs r;bool threw=false;try{r=repairCoopSaves(d,2000,known);}catch(const std::exception&){threw=true;}
        require_exit_msg(!threw,"a linked save folder is passed over, not an error that stops the repair");
        require_exit_msg(r.count==2&&r.aside==d/"backups"/"before-save-repair-2000","repairs the damaged checkpoints of every account");
        require_exit_msg(read(mine/"manualsave0"/"checkpoint.dat")==saves::resign(whole[2],userB)&&read(other/"autosave0"/"checkpoint.dat")==saves::resign(whole[6],userC),"each for its own account");
        require_exit_msg(read(r.aside/std::to_string(accountB)/"manualsave0"/"checkpoint.dat")==saves::resign(damaged[2],userB)
              &&read(r.aside/"7"/"autosave0"/"checkpoint.dat")==saves::resign(damaged[6],userC),"the damaged files are kept in the backup first");
        require_exit_msg(r.lines.size()==2&&r.lines[0]=="7/autosave0: the last 7 byte(s) repaired"&&r.lines[1]=="39734272/manualsave0: the last 3 byte(s) repaired","says what it repaired");
        auto after=tree(d);
        for(auto path:{"redirect-data/local/kojimaproductions/deathstrandingdc/39734272/manualsave0/checkpoint.dat","redirect-data/local/kojimaproductions/deathstrandingdc/7/autosave0/checkpoint.dat"}){before.erase(path);after.erase(path);}
        for(auto it=after.begin();it!=after.end();)it=it->first.rfind("backups/",0)==0?after.erase(it):std::next(it);
        require_exit_msg(after==before,"every other file is left as it was");
        require_exit_msg(read(outside/"checkpoint.dat")==saves::resign(damaged[5],userB),"a linked save folder is left alone");
        auto again=tree(d);auto r2=repairCoopSaves(d,2000,known);
        require_exit_msg(r2.count==0&&!fs::exists(r2.aside)&&tree(d)==again,"a second run changes nothing");

        // a pack from before the fix: the damaged checkpoint is installed repaired
        std::vector<Fixture> old={{"fix","Old",{{"fix/manualsave0/checkpoint.dat",damaged[7]},{"fix/autosave1/checkpoint.dat",whole[9]}}}};
        auto oldZip=root/"repair"/"old.zip";zip(oldZip,entries(old,manifest(old)));
        auto pack=Pack::open(oldZip);auto account=root/"repair"/"installed"/std::to_string(accountB);
        use(pack,*pack.find("fix"),account,accountB,root/"repair"/"aside",known);
        require_exit_msg(read(account/"manualsave0"/"checkpoint.dat")==saves::resign(whole[7],userB),"a known damaged checkpoint in a pack is installed repaired");
        require_exit_msg(read(account/"autosave1"/"checkpoint.dat")==saves::resign(whole[9],userB),"and a whole one as it is");
    }
    if(argc==3) {   // a pack made by tools/make_test_saves.py
        auto made=Pack::open(argv[2]);auto set=made.find("ep1");
        require_exit_msg(set&&set->title=="Episode one"&&set->files.size()==2&&set->files[0].path=="ep1/manualsave0/checkpoint.dat","reads the builder's pack");
        auto d=root/"made"/"OpenStrand";
        auto o=useCommand(fs::path(argv[2]),"ep1",d,root/"made",accountB,true,5);
        require_exit_msg(o.code==ExitOk,o.message.c_str());
        auto account=coopAccount(d,root/"made",accountB);
        require_exit_msg(read(account/"manualsave0"/"checkpoint.dat")==B,"the builder's checkpoint is re-signed for the player");
        require_exit_msg(saves::inspect(read(account/"autosave2"/"checkpoint.dat")).user==userB,"all of them");
    }
    std::cout<<"test saves: pack, refusals and use pass\n";
    return 0;
}
