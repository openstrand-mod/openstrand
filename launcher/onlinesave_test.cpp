// Game-free oracle for onlinesave.{h,cpp}: which save Play online uses, borrowing the ready-made one and giving it back against the real playthrough store in
// a temporary tree, and the one file it is made of. MUTANT_ONLINESAVE_* builds of onlinesave.cpp must fail here.
#include "onlinesave.h"
#include "saves_vectors.h"
#include "../dist/sha256.h"
#include <cstdio>
#include <unistd.h>
#include "../common/test_support.h"
namespace fs=std::filesystem;namespace on=launcher::onlinesave;namespace pt=launcher::playthroughs;namespace sv=launcher::saves;
#define VEC(v) std::string(v,sizeof(v)-1)
struct Tree {
    fs::path data;int64_t now=1796900000;bool running=false;
    explicit Tree(const std::string& name){data=fs::temp_directory_path()/("openstrand-on-"+std::to_string(getpid())+"-"+name);fs::remove_all(data);fs::create_directories(data);}
    ~Tree(){std::error_code ec;fs::remove_all(data,ec);}
    pt::Config cfg(){pt::Config c;c.data=data;c.gameRunning=[this]{return running;};c.clock=[this]{return ++now;};return c;}
};
int main(){
    const sv::Account me(12345678u);const auto file=VEC(VectorA);
    CHECK(on::pick("",false)==on::Pick::Ready&&on::pick("",true)==on::Pick::Own&&on::pick("own",false)==on::Pick::Own&&on::pick("ready",true)==on::Pick::Ready&&on::pick("odd",true)==on::Pick::Own);
    for(auto p:{on::Pick::Ready,on::Pick::Own})CHECK(on::pick(on::text(p),p==on::Pick::Ready)==p);
    CHECK(on::wayOf("")==0&&on::wayOf("build")==3&&on::wayOf("odd")==0);
    {   // the first time: a playthrough of its own, borrowed; the story it was borrowed from comes back untouched, and the second time it is the same one
        Tree t("first");pt::Store s(t.cfg());s.open();CHECK(s.ok());const auto story=s.active();
        CHECK(on::ready(s).what==on::Plan::Make&&on::back(s).what==on::Plan::Stay&&!on::giveBack(s));
        on::make(s,me,file);const auto online=s.active();
        CHECK(online!=story&&on::isReady(s)&&s.hasProgress(online)&&!s.hasProgress(story)&&on::ready(s).what==on::Plan::Stay);
        {auto b=on::back(s);CHECK(b.what==on::Plan::Switch&&b.id==story);}
        CHECK(on::giveBack(s)&&s.active()==story&&!on::isReady(s)&&!on::giveBack(s));
        {auto r=on::ready(s);CHECK(r.what==on::Plan::Switch&&r.id==online);on::borrow(s,r.id);CHECK(s.active()==online&&on::giveBack(s)&&s.active()==story);}
        CHECK(s.list().size()==2);
        // Chosen by the player himself (the Playthroughs window): it stays active.
        s.activate(online);CHECK(on::isReady(s)&&on::back(s).what==on::Plan::Stay&&!on::giveBack(s)&&s.active()==online);}
    {   // the story it was borrowed from is gone: another one, never the ready-made; none at all: a new one
        Tree t("gone");pt::Store s(t.cfg());s.open();const auto story=s.active();on::make(s,me,file);const auto online=s.active();
        const auto other=s.create("Anna's server",pt::Kind::Shared,"abc");s.remove(story);
        {auto b=on::back(s);CHECK(b.what==on::Plan::Switch&&b.id==other);}
        s.remove(other);CHECK(on::back(s).what==on::Plan::Make&&on::giveBack(s)&&s.active()!=online&&!s.hasProgress(s.active()));}
    {   // it fails: nothing is left behind, nothing is switched
        Tree t("fails");pt::Store s(t.cfg());s.open();const auto story=s.active();bool threw=false;
        try{on::make(s,me,"not a save");}catch(const std::exception&){threw=true;}
        CHECK(threw&&s.active()==story&&s.list().size()==1&&on::ready(s).what==on::Plan::Make);
        threw=false;t.running=true;try{on::make(s,me,file);}catch(const std::exception&){threw=true;}t.running=false;
        CHECK(threw&&s.active()==story&&s.list().size()==1);
        // A switch that fails leaves nothing that would later take a save back which he chose himself; one that was broken off knows the way back.
        on::make(s,me,file);const auto online=s.active();CHECK(on::giveBack(s));threw=false;t.running=true;try{on::borrow(s,online);}catch(const std::exception&){threw=true;}t.running=false;
        CHECK(threw&&s.active()==story&&s.field(online,on::Before).empty());
        on::borrow(s,online);CHECK(s.field(online,on::Before)==story);
        // Another account on this PC has no save in it yet.
        const sv::Account other(87654321u);CHECK(!on::lacks(s,online,me)&&on::lacks(s,online,other));s.takeHostSave(online,other,file);CHECK(!on::lacks(s,online,other)&&!on::lacks(s,online,me)&&on::giveBack(s)&&s.active()==story);}
    {   // the file: a right copy in a folder first, a wrong one passed over, else the one address; only the right bytes are taken
        Tree t("file");char hex[65];sha256_hex(file.data(),file.size(),hex);const on::File f{"save-1.dat","v9.9.9",hex,file.size()};
        std::string asked,body=file;int code=200;bool net=true;
        launcher::update::Fetch fetch=[&](const std::string& url,size_t most,int& status,std::string& b){asked=url;if(!net||body.size()>most)return false;status=code;b=body;return true;};
        auto g=on::get({t.data},fetch,f);CHECK(g.bytes==file&&g.asked&&asked=="https://github.com/openstrand-mod/openstrand/releases/download/v9.9.9/save-1.dat");
        testsup::write_file(t.data/"save-1.dat",file);asked.clear();g=on::get({t.data/"none",t.data},fetch,f);CHECK(g.bytes==file&&!g.asked&&asked.empty());
        testsup::write_file(t.data/"save-1.dat",file.substr(1));g=on::get({t.data},fetch,f);CHECK(g.bytes==file&&g.asked);
        body[7]^=1;g=on::get({t.data},fetch,f);CHECK(g.bytes.empty()&&g.why.find("damaged")!=std::string::npos);body=file;
        code=404;g=on::get({},fetch,f);CHECK(g.bytes.empty()&&g.why.find("404")!=std::string::npos);
        net=false;g=on::get({},fetch,f);CHECK(g.bytes.empty()&&g.why.find("no connection")!=std::string::npos);}
    CHECK(std::string(on::TheFile.sha256).size()==64&&on::TheFile.size<sv::MaxSave);
    if(failures){std::fprintf(stderr,"onlinesave oracle: %u check(s) failed\n",failures);return 1;}
    std::puts("the save for Play online: checks passed");return 0;}
