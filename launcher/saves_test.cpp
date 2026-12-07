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
namespace fs=std::filesystem;
using namespace launcher::saves;
static void check(bool b,const char* what) {if(!b){std::cerr<<"launcher oracle: "<<what<<'\n';std::exit(1);}}
template<class F> static bool throws(F f) {try{f();}catch(const std::exception&){return true;}return false;}
#define VEC(v) std::string(v,sizeof(v)-1)
static void write(const fs::path& p,const std::string& b) {fs::create_directories(p.parent_path());std::ofstream f(p,std::ios::binary);f.write(b.data(),b.size());}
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
    check(argc==2,"temporary test root required");fs::path root=argv[1];
    const std::string A=VEC(VectorA),B=VEC(VectorB),Short=VEC(VectorShort),Profile=VEC(VectorProfile);
    const std::string userA="steam_76561197960265729",userB="steam_76561198000000000";const uint32_t accountB=39734272;

    {   // the file
        auto i=inspect(A);
        check(i.checkpoint&&i.user==userA,"reads the account a checkpoint belongs to");
        check(i.title=="Order No. 7: \xc3\xa9t\xc3\xa9","decodes the title");
        check(resign(A,userB)==B,"re-signs like the reference");
        check(resign(A,"steam_9")==Short,"re-signs to a shorter id like the reference");
        check(resign(B,userA)==A&&resign(Short,userA)==A,"re-signing back restores the file");
        check(inspect(B).user==userB,"the re-signed file names the new account");
        {   // the key goes on through the bytes after the last whole 8-byte word (until 2026-11-24 they restarted it)
            const std::string TailA=VEC(VectorTailA),TailB=VEC(VectorTailB);
            check(inspect(TailA).user==userA&&inspect(TailB).user=="steam_765611979","reads files that end in part of a word");
            check(resign(TailA,"steam_765611979")==TailB,"re-signs the last bytes like the reference (odd words to even)");
            check(resign(TailB,userA)==TailA,"and back (even words to odd)");
            // Every tail length after an odd and an even number of words. An id 8 bytes longer moves the rest of the
            // block by one word, so what re-signing does to each byte repeats every 8 bytes, the last ones included.
            const std::string longer=userA+"12345678";
            for(size_t extra=0;extra<32;++extra) {
                auto x=big(extra,unsigned(extra)+11),y=resign(x,longer);auto bx=blockOf(x),by=blockOf(y);
                bool periodic=by.size()==bx.size()+8;
                for(size_t i=12+userA.size()+8;periodic&&i<bx.size();++i)periodic=uint8_t(bx[i]^by[i+8])==uint8_t(bx[i-8]^by[i]);
                check(periodic,"the last bytes are re-signed like every other byte");
                check(resign(y,userA)==x,"to an id of another length and back gives the same file");
                check(resign(resign(x,userB),userB)==resign(x,userB),"re-signing twice is re-signing once");
            }
        }
        auto p=inspect(Profile);check(!p.checkpoint&&p.user==userA,"reads a profile");
        check(userForAccount(1)==userA&&userForAccount(accountB)==userB,"account number to id");
        check(crc32("123456789")==0xCBF43926u,"checksum");
        for(size_t n:{size_t(0),size_t(10),size_t(23),size_t(40),A.size()-1})check(throws([&]{inspect(A.substr(0,n));}),"refuses a cut file");
        {auto x=A;x[0]='x';check(throws([&]{inspect(x);}),"refuses a bad size field");}
        {auto x=Profile;x[0]^=1;check(throws([&]{inspect(x);}),"refuses a wrong magic");}
        check(throws([&]{resign(A,"");})&&throws([&]{resign(A,std::string(300,'a'));}),"refuses an impossible id");
        check(saveFolder("autosave12")&&saveFolder("ManualSave0")&&saveFolder("quicksave3"),"save folder names");
        for(auto bad:{"manualsave","manualsave0.moved-20261108","save1","..","autosave12345","profile","manualsave-1","autosave1/x"})check(!saveFolder(bad),"not a save folder");
        check(big(5000,1).size()==A.size()+5000&&inspect(big(5000,1)).checkpoint,"test builder makes valid files");
        std::mt19937 r(7);
        for(int k=0;k<20000;++k){std::string junk(r()%64,'\0');for(auto& c:junk)c=char(r());if(r()%4==0)junk=A.substr(0,r()%A.size())+junk;try{inspect(junk);resign(junk,userB);}catch(const std::exception&){}}
    }
    {   // folders: newest
        auto game=root/"local"/"kojimaproductions"/"deathstrandingdc";auto account=game/"123";
        write(account/"autosave1"/"checkpoint.dat",A);write(account/"manualsave2"/"checkpoint.dat",big(100,2));
        write(account/"profile"/"profile.dat",Profile);write(account/"autosave7.moved-20261108"/"checkpoint.dat",A);
        fs::create_directories(game/"_coop_probe");fs::create_directories(game/"0");
        fs::last_write_time(account/"autosave1"/"checkpoint.dat",fs::file_time_type::clock::now()-std::chrono::hours(2));
        check(gameFolder(root/"local")==game,"finds the game's folder whatever its letter case");
        check(accounts(game)==std::vector<uint32_t>{123},"lists account folders only");
        {   // The game leaves what was in its buffer after a size's terminator (live 2026-11-15: two autosaves of five
            // had non-zero bytes there, and the host could not offer them). Such a file is the same checkpoint.
            std::string junk=A;size_t z=0;while(z<8&&junk[z])++z;
            check(z<7,"the vector's first size leaves room after its terminator");
            for(size_t k=z+1;k<8;++k)junk[k]=char(0xf0+k);
            bool same=false,copy=false;
            try{auto plain=inspect(A),odd=inspect(junk);same=odd.checkpoint&&odd.title==plain.title&&odd.user==plain.user;
                copy=resign(junk,"steam_76561198000000000")==resign(A,"steam_76561198000000000");}catch(const std::exception&){}
            check(same,"bytes after a size's terminator are not read");check(copy,"and the copy made for the guest is the same");
            std::string digits=A;digits[z]='7';bool refused=false;try{inspect(digits);}catch(const std::exception&){refused=true;}
            check(refused,"a size that reads differently is still refused");
        }
        auto n=newest(account);check(n&&n->folder=="manualsave2"&&n->bytes==big(100,2)&&n->title=="Order No. 7: \xc3\xa9t\xc3\xa9","offers the newest checkpoint");
        check(!newest(root/"nothing"),"no checkpoint, nothing to offer");
        {auto broken=game/"555";write(broken/"autosave1"/"checkpoint.dat",A);write(broken/"autosave2"/"checkpoint.dat","garbage");
         fs::last_write_time(broken/"autosave1"/"checkpoint.dat",fs::file_time_type::clock::now()-std::chrono::hours(2));
         auto b=newest(broken);check(b&&b->folder=="autosave1","a damaged newest file is passed over");
         std::string why;check(!named(broken,"autosave2",&why)&&!why.empty(),"a named damaged checkpoint is not replaced by another");
         auto o=named(broken,"autosave1");check(o&&o->folder=="autosave1"&&o->bytes==A,"a named checkpoint is read");
         check(!named(broken,"autosave7")&&!named(broken,"../555/autosave1"),"a named folder that is missing or not a save folder gives nothing");fs::remove_all(broken);}
    }
    {   // copying the ordinary saves in
        auto from=root/"real"/"KojimaProductions"/"DeathStrandingDC"/"123",to=root/"coop"/"kojimaproductions"/"deathstrandingdc"/"123";
        write(from/"manualsave1"/"checkpoint.dat",A);write(from/"autosave3"/"checkpoint.dat","garbage");write(from/"notes"/"checkpoint.dat",A);
        write(from/"profile"/"bindings.cfg","keys");write(from/"profile"/"profile.dat",Profile);
        write(to/"autosave9"/"checkpoint.dat",B);
        auto aside=root/"backups"/"before-import-1";
        check(throws([&]{importOrdinary(root/"real"/"none",to,aside);})&&throws([&]{importOrdinary(from,from,aside);}),"needs ordinary saves, from elsewhere");
        check(importOrdinary(from,to,aside)==1,"copies the valid checkpoints");
        check(read(to/"manualsave1"/"checkpoint.dat")==A&&!fs::exists(to/"autosave3")&&!fs::exists(to/"notes"),"copies checkpoints only");
        check(read(aside/"autosave9"/"checkpoint.dat")==B&&!fs::exists(to/"autosave9"),"keeps the co-op saves that were there aside");
        check(read(to/"profile"/"bindings.cfg")=="keys"&&read(to/"profile"/"profile.dat")==Profile,"copies the settings when there were none");
        check(read(from/"manualsave1"/"checkpoint.dat")==A&&read(from/"autosave3"/"checkpoint.dat")=="garbage"&&read(from/"profile"/"bindings.cfg")=="keys","the ordinary saves are untouched");
        {   // a linked save folder is never moved (it could pull an outside folder into the backups)
            auto outside=root/"outside";write(outside/"checkpoint.dat",A);auto linkTo=root/"coop"/"kojimaproductions"/"deathstrandingdc"/"789";fs::create_directories(linkTo);
            fs::create_directory_symlink(outside,linkTo/"autosave4");
            check(throws([&]{importOrdinary(from,linkTo,root/"backups"/"before-import-link");}),"refuses linked save folders");
            check(read(outside/"checkpoint.dat")==A&&!fs::exists(linkTo/"manualsave1"),"and leaves everything as it was");}
        write(to/"profile"/"bindings.cfg","mine");
        check(importOrdinary(from,to,root/"backups"/"before-import-2")==1&&read(to/"profile"/"bindings.cfg")=="mine","existing co-op settings are kept");
        check(read(root/"backups"/"before-import-2"/"manualsave1"/"checkpoint.dat")==A,"a second copy keeps the first aside");
    }
    std::cout<<"saves: file format and folders pass\n";
    return 0;
}
