// Game-free oracle for saves.{h,cpp}: the file format against vectors from an independent implementation, the folder
// operations in a temporary tree.
#include "saves.h"
#include "saves_vectors.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <random>
#define TEST_LABEL "launcher"
#include "../common/test_support.h"
namespace fs=std::filesystem;
using namespace launcher::saves;
template<class F> static bool throws(F f) {try{f();}catch(const std::exception&){return true;}return false;}
#define VEC(v) std::string(v,sizeof(v)-1)
static std::string read(const fs::path& p) {std::ifstream f(p,std::ios::binary);return std::string((std::istreambuf_iterator<char>(f)),{});}
// A valid checkpoint of any size: the vector's header and picture, its block followed by `extra` bytes.
static std::string big(size_t extra,unsigned seed) {
    std::string a=VEC(VectorA);size_t meta=std::stoul(a.substr(0,8)),picture=std::stoul(a.substr(8,8));
    std::string block=a.substr(24+meta+picture);std::mt19937 r(seed);for(size_t i=0;i<extra;++i)block+=char(r());
    std::string out;for(size_t v:{meta,picture,block.size()}){auto t=std::to_string(v);t.resize(8,'\0');out+=t;}
    return out+a.substr(24,meta+picture)+block;
}
static std::string blockOf(const std::string& file) {return file.substr(24+std::stoul(file.substr(0,8))+std::stoul(file.substr(8,8)));}
int main(int argc,char** argv) {
    require_exit_msg(argc==2,"temporary test root required");fs::path root=argv[1];
    const std::string A=VEC(VectorA),B=VEC(VectorB),Short=VEC(VectorShort),Profile=VEC(VectorProfile);
    const std::string userA="steam_76561197960265729",userB="steam_76561198000000000";const uint32_t accountB=39734272;

    {   // the file
        auto i=inspect(A);
        require_exit_msg(i.checkpoint&&i.user==userA,"reads the account a checkpoint belongs to");
        require_exit_msg(i.title=="Order No. 7: \xc3\xa9t\xc3\xa9","decodes the title");
        require_exit_msg(resign(A,userB)==B,"re-signs like the reference");
        require_exit_msg(resign(A,"steam_9")==Short,"re-signs to a shorter id like the reference");
        require_exit_msg(resign(B,userA)==A&&resign(Short,userA)==A,"re-signing back restores the file");
        require_exit_msg(inspect(B).user==userB,"the re-signed file names the new account");
        {   // the key goes on through the bytes after the last whole 8-byte word (until 2026-11-24 they restarted it)
            const std::string TailA=VEC(VectorTailA),TailB=VEC(VectorTailB);
            require_exit_msg(inspect(TailA).user==userA&&inspect(TailB).user=="steam_765611979","reads files that end in part of a word");
            require_exit_msg(resign(TailA,"steam_765611979")==TailB,"re-signs the last bytes like the reference (odd words to even)");
            require_exit_msg(resign(TailB,userA)==TailA,"and back (even words to odd)");
            // Every tail length after an odd and an even number of words. An id 8 bytes longer moves the rest of the
            // block by one word, so what re-signing does to each byte repeats every 8 bytes, the last ones included.
            const std::string longer=userA+"12345678";
            for(size_t extra=0;extra<32;++extra) {
                auto x=big(extra,unsigned(extra)+11),y=resign(x,longer);auto bx=blockOf(x),by=blockOf(y);
                bool periodic=by.size()==bx.size()+8;
                for(size_t i=12+userA.size()+8;periodic&&i<bx.size();++i)periodic=uint8_t(bx[i]^by[i+8])==uint8_t(bx[i-8]^by[i]);
                require_exit_msg(periodic,"the last bytes are re-signed like every other byte");
                require_exit_msg(resign(y,userA)==x,"to an id of another length and back gives the same file");
                require_exit_msg(resign(resign(x,userB),userB)==resign(x,userB),"re-signing twice is re-signing once");
            }
        }
        auto p=inspect(Profile);require_exit_msg(!p.checkpoint&&p.user==userA,"reads a profile");
        require_exit_msg(userForAccount(1)==userA&&userForAccount(accountB)==userB,"account number to id");
        require_exit_msg(crc32("123456789")==0xCBF43926u,"checksum");
        for(size_t n:{size_t(0),size_t(10),size_t(23),size_t(40),A.size()-1})require_exit_msg(throws([&]{inspect(A.substr(0,n));}),"refuses a cut file");
        {auto x=A;x[0]='x';require_exit_msg(throws([&]{inspect(x);}),"refuses a bad size field");}
        {auto x=Profile;x[0]^=1;require_exit_msg(throws([&]{inspect(x);}),"refuses a wrong magic");}
        require_exit_msg(throws([&]{resign(A,"");})&&throws([&]{resign(A,std::string(300,'a'));}),"refuses an impossible id");
        require_exit_msg(saveFolder("autosave12")&&saveFolder("ManualSave0")&&saveFolder("quicksave3"),"save folder names");
        for(auto bad:{"manualsave","manualsave0.moved-20261108","save1","..","autosave12345","profile","manualsave-1","autosave1/x"})require_exit_msg(!saveFolder(bad),"not a save folder");
        require_exit_msg(big(5000,1).size()==A.size()+5000&&inspect(big(5000,1)).checkpoint,"test builder makes valid files");
        std::mt19937 r(7);
        for(int k=0;k<20000;++k){std::string junk(r()%64,'\0');for(auto& c:junk)c=char(r());if(r()%4==0)junk=A.substr(0,r()%A.size())+junk;try{inspect(junk);resign(junk,userB);}catch(const std::exception&){}}
    }
    {   // accounts of the two stores (docs/design/epic.md)
        const std::string id="0123456789abcdef0123456789abcdef";
        require_exit_msg(validEpicId(id)&&validEpicId("0123456789ABCDEF0123456789abcdef"),"an Epic id is 32 hex digits");
        for(auto bad:{"","0123456789abcdef0123456789abcde","0123456789abcdef0123456789abcdef0","0123456789abcdef0123456789abcdeg","0123456789abcdef0123456789abcde-","123"})
            require_exit_msg(!validEpicId(bad)&&!epicAccount(bad),"anything else is not an Epic id");
        require_exit_msg(epicAccount("0123456789ABCDEF0123456789ABCDEF")->epic=="0123456789abcdef0123456789abcdef","an Epic id is kept lower case");
        auto e=*epicAccount(id);Account s(39734272);
        require_exit_msg(std::string(e.root())=="locallow","the Epic copy's saves are under LocalLow");
        require_exit_msg(std::string(s.root())=="local"&&s.folder()=="39734272"&&e.folder()==id,"the Steam copy's stay under Local, by number");
        require_exit_msg(userFor(e)=="epic_"+id&&e.user()==userFor(e),"the Epic save user");
        require_exit_msg(userFor(s)==userB&&userFor(Account(1))==userA,"the Steam save user is unchanged");
        require_exit_msg(coopRoot(e,"/d")==fs::path("/d")/"redirect-data"/"locallow"&&coopRoot(s,"/d")==fs::path("/d")/"redirect-data"/"local","the co-op tree by store");
        require_exit_msg(profileRoot(s,"/u/AppData/Local")==fs::path("/u/AppData/Local")&&profileRoot(e,"/u/AppData/Local")==fs::path("/u/AppData/LocalLow"),"the real profile by store");
        require_exit_msg(!Account().known()&&!Account::unknownEpic().known()&&e.known()&&s.known()&&e!=s&&Account(5)==Account(5),"accounts and unknown ones");
        require_exit_msg(unknownWhy(Store::Epic).find("Steam")==std::string::npos&&unknownWhy(Store::Steam).find("Start Steam")!=std::string::npos,"an unknown account is told in the store's words");
        auto game=root/"epicfolders"/"kojimaproductions"/"deathstrandingdc";
        const std::string older="aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa",newer="bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb";
        fs::create_directories(game/older);fs::create_directories(game/newer);fs::create_directories(game/"_coop_probe");fs::create_directories(game/"123");
        testsup::write_file(game/"cccccccccccccccccccccccccccccccc","a file, not a folder");
        fs::last_write_time(game/older,fs::file_time_type::clock::now()-std::chrono::hours(5));
        fs::last_write_time(game/newer,fs::file_time_type::clock::now()-std::chrono::hours(1));
        fs::last_write_time(game/"_coop_probe",fs::file_time_type::clock::now());
        require_exit_msg(epicAccounts(game)==std::vector<std::string>{newer,older},"the Epic folders, newest first, ignore every other name");
        auto pick=newestEpicAccount({root/"nothing-here",game});
        require_exit_msg(pick&&pick->epic==newer&&pick->store==Store::Epic,"the newest Epic folder is the account, skipping folders that are not there");
        require_exit_msg(!newestEpicAccount({root/"nothing-here"})&&!newestEpicAccount({}),"no Epic folder, no account");
    }
    {   // the Xbox app's copy (docs/design/xbox.md): the folder and the save user are two names
        const std::string name="000900000123ABCD_00000000000000000000000012ABCDEF",low="000900000123abcd_00000000000000000000000012abcdef";
        const std::string user="ms_0123456789abcdef0123456789ABCDEF",other="ms_ffffffffffffffffffffffffffffffff";
        auto x=xboxAccount(name,user);
        require_exit_msg(x&&x->store==Store::Xbox&&x->known()&&x->folder()==low&&x->user()==user&&std::string(x->root())=="local","an Xbox account: its folder, and the user its profile names");
        for(auto bad:{"","000900000123ABCD","000900000123ABCD-00000000000000000000000012ABCDEF","000900000123ABCG_00000000000000000000000012ABCDEF","000900000123ABCD_00000000000000000000000012ABCDEF0","..\\"})
            require_exit_msg(!xboxAccount(bad,user),"not an Xbox save folder");
        for(auto bad:{"","ms_","steam_76561198000000000","ms_0123456789abcdef0123456789ABCDE","ms_0123456789abcdef0123456789ABCDEG"})require_exit_msg(!xboxAccount(name,bad),"not an Xbox save user");
        require_exit_msg(*x!=*xboxAccount(name,other)&&*x!=Account(5)&&!Account::unknownXbox().known()&&unknownWhy(Store::Xbox).find("Xbox")!=std::string::npos,"Xbox accounts and unknown ones");
        auto tree=root/"xboxroot"/"packages"/"kojimaproductionsco.ltd.dsdc_98qq2hk7wynyj"/"systemappdata"/"xgs";
        require_exit_msg(gameFolder(Store::Xbox,root/"xboxroot")==tree&&gameFolder(Store::Steam,root/"xboxroot")==gameFolder(root/"xboxroot"),"the package's save folder, lower case in a new co-op tree");
        const std::string old="0009000001111111_00000000000000000000000012abcdef",bare="0009000002222222_00000000000000000000000012abcdef";
        testsup::write_file(tree/low/"profile"/"profile.dat",resign(Profile,user));testsup::write_file(tree/old/"profile"/"profile.dat",resign(Profile,other));
        fs::create_directories(tree/bare/"profile");fs::create_directories(tree/"t");
        fs::last_write_time(tree/old/"profile"/"profile.dat",fs::file_time_type::clock::now()-std::chrono::hours(5));
        require_exit_msg(gameFolder(Store::Xbox,root/"xboxroot")==tree&&xboxFolders(tree)==std::vector<std::string>{old,low,bare},"its account folders");
        auto pick=newestXboxAccount({root/"nothing-here",tree});
        require_exit_msg(pick&&*pick==*x,"the account of the profile written last");
        testsup::write_file(tree/low/"profile"/"profile.dat","junk");
        require_exit_msg(newestXboxAccount({tree})==xboxAccount(old,other)&&!newestXboxAccount({root/"nothing-here"}),"a folder without a readable profile is no account");
    }
    {   // folders: newest
        auto game=root/"local"/"kojimaproductions"/"deathstrandingdc";auto account=game/"123";
        testsup::write_file(account/"autosave1"/"checkpoint.dat",A);testsup::write_file(account/"manualsave2"/"checkpoint.dat",big(100,2));
        testsup::write_file(account/"profile"/"profile.dat",Profile);testsup::write_file(account/"autosave7.moved-20261108"/"checkpoint.dat",A);
        fs::create_directories(game/"_coop_probe");fs::create_directories(game/"0");
        fs::last_write_time(account/"autosave1"/"checkpoint.dat",fs::file_time_type::clock::now()-std::chrono::hours(2));
        require_exit_msg(gameFolder(root/"local")==game,"finds the game's folder whatever its letter case");
        require_exit_msg(accounts(game)==std::vector<uint32_t>{123},"lists account folders only");
        {   // The game leaves what was in its buffer after a size's terminator (live 2026-11-15: two autosaves of five
            // had non-zero bytes there, and the host could not offer them). Such a file is the same checkpoint.
            std::string junk=A;size_t z=0;while(z<8&&junk[z])++z;
            require_exit_msg(z<7,"the vector's first size leaves room after its terminator");
            for(size_t k=z+1;k<8;++k)junk[k]=char(0xf0+k);
            bool same=false,copy=false;
            try{auto plain=inspect(A),odd=inspect(junk);same=odd.checkpoint&&odd.title==plain.title&&odd.user==plain.user;
                copy=resign(junk,"steam_76561198000000000")==resign(A,"steam_76561198000000000");}catch(const std::exception&){}
            require_exit_msg(same,"bytes after a size's terminator are not read");require_exit_msg(copy,"and the copy made for the guest is the same");
            std::string digits=A;digits[z]='7';bool refused=false;try{inspect(digits);}catch(const std::exception&){refused=true;}
            require_exit_msg(refused,"a size that reads differently is still refused");
        }
        auto n=newest(account);require_exit_msg(n&&n->folder=="manualsave2"&&n->bytes==big(100,2)&&n->title=="Order No. 7: \xc3\xa9t\xc3\xa9","offers the newest checkpoint");
        require_exit_msg(!newest(root/"nothing"),"no checkpoint, nothing to offer");
        {auto broken=game/"555";testsup::write_file(broken/"autosave1"/"checkpoint.dat",A);testsup::write_file(broken/"autosave2"/"checkpoint.dat","garbage");
         fs::last_write_time(broken/"autosave1"/"checkpoint.dat",fs::file_time_type::clock::now()-std::chrono::hours(2));
         auto b=newest(broken);require_exit_msg(b&&b->folder=="autosave1","a damaged newest file is passed over");
         std::string why;require_exit_msg(!named(broken,"autosave2",&why)&&!why.empty(),"a named damaged checkpoint is not replaced by another");
         auto o=named(broken,"autosave1");require_exit_msg(o&&o->folder=="autosave1"&&o->bytes==A,"a named checkpoint is read");
         require_exit_msg(!named(broken,"autosave7")&&!named(broken,"../555/autosave1"),"a named folder that is missing or not a save folder gives nothing");fs::remove_all(broken);}
    }
    {   // copying the ordinary saves in
        auto from=root/"real"/"KojimaProductions"/"DeathStrandingDC"/"123",to=root/"coop"/"kojimaproductions"/"deathstrandingdc"/"123";
        testsup::write_file(from/"manualsave1"/"checkpoint.dat",A);testsup::write_file(from/"autosave3"/"checkpoint.dat","garbage");testsup::write_file(from/"notes"/"checkpoint.dat",A);
        testsup::write_file(from/"profile"/"bindings.cfg","keys");testsup::write_file(from/"profile"/"profile.dat",Profile);
        testsup::write_file(to/"autosave9"/"checkpoint.dat",B);
        auto aside=root/"backups"/"before-import-1";
        require_exit_msg(throws([&]{importOrdinary(root/"real"/"none",to,aside);})&&throws([&]{importOrdinary(from,from,aside);}),"needs ordinary saves, from elsewhere");
        require_exit_msg(importOrdinary(from,to,aside)==1,"copies the valid checkpoints");
        require_exit_msg(read(to/"manualsave1"/"checkpoint.dat")==A&&!fs::exists(to/"autosave3")&&!fs::exists(to/"notes"),"copies checkpoints only");
        require_exit_msg(read(aside/"autosave9"/"checkpoint.dat")==B&&!fs::exists(to/"autosave9"),"keeps the co-op saves that were there aside");
        require_exit_msg(read(to/"profile"/"bindings.cfg")=="keys"&&read(to/"profile"/"profile.dat")==Profile,"copies the settings when there were none");
        require_exit_msg(read(from/"manualsave1"/"checkpoint.dat")==A&&read(from/"autosave3"/"checkpoint.dat")=="garbage"&&read(from/"profile"/"bindings.cfg")=="keys","the ordinary saves are untouched");
        {   // a linked save folder is never moved (it could pull an outside folder into the backups)
            auto outside=root/"outside";testsup::write_file(outside/"checkpoint.dat",A);auto linkTo=root/"coop"/"kojimaproductions"/"deathstrandingdc"/"789";fs::create_directories(linkTo);
            fs::create_directory_symlink(outside,linkTo/"autosave4");
            require_exit_msg(throws([&]{importOrdinary(from,linkTo,root/"backups"/"before-import-link");}),"refuses linked save folders");
            require_exit_msg(read(outside/"checkpoint.dat")==A&&!fs::exists(linkTo/"manualsave1"),"and leaves everything as it was");}
        testsup::write_file(to/"profile"/"bindings.cfg","mine");
        require_exit_msg(importOrdinary(from,to,root/"backups"/"before-import-2")==1&&read(to/"profile"/"bindings.cfg")=="mine","existing co-op settings are kept");
        require_exit_msg(read(root/"backups"/"before-import-2"/"manualsave1"/"checkpoint.dat")==A,"a second copy keeps the first aside");
    }
    std::cout<<"saves: file format and folders pass\n";
    return 0;
}
