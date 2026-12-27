// Catching up with the group, game-free: three players with their own keys, saves and launchers against the server's own code.
#include "groupflow.h"
#include "playflow.h"
#include "saves_vectors.h"
#include "../world/front.h"
#include <cctype>
#include <cstdio>
#include <ctime>
#include <fstream>
#include "../common/test_support.h"
namespace fs=std::filesystem;
using namespace launcher;using namespace launcher::groupflow;
namespace id=world::identity;namespace gs=world::groupstory;namespace pt=launcher::playthroughs;
// A whole save container of the test vector, made longer: `n` says which one it is.
static std::string save(size_t n){auto a=std::string(VectorA,sizeof VectorA-1);size_t meta=std::stoul(a.substr(0,8)),picture=std::stoul(a.substr(8,8));auto block=a.substr(24+meta+picture)+std::string(8*n,char('a'+n%26));std::string out;
    for(size_t x:{meta,picture,block.size()}){auto s=std::to_string(x);s.resize(8,'\0');out+=s;}return out+a.substr(24,meta+picture)+block;}
struct Server {
    world::World w;world::Front f;id::Keys owner=id::makeKeys();int lostPosts=0,posts=0;std::function<void()> beforeLast;
    Server():f(w,"secret"){w.setOwner(id::account(owner.pub));policy("story_save=on");}
    void policy(const std::string& rule){auto p=w.policy();world::setPolicy(p,rule);w.setPolicy(p);}
    strand::Transport fetch(){return [this](const std::string& method,const std::string& path,const strand::Headers& headers,const std::string& body,strand::Http& h){
        world::Request r;r.method=method;r.target=path;r.body=body;for(auto& pair:headers){auto k=pair.first;for(auto& c:k)c=char(std::tolower(static_cast<unsigned char>(c)));r.headers[k]=pair.second;}
        if(method=="POST"&&beforeLast&&body.find("\"chunk\"")!=std::string::npos){auto go=beforeLast;beforeLast=nullptr;go();}
        auto reply=f.handle(r,std::time(nullptr));h={reply.status,reply.body};if(method=="POST"){++posts;if(lostPosts){--lostPosts;return false;}}
        return true;};}
};
struct Player {
    Server& s;id::Keys keys;strand::Target t;fs::path mod,account;groupflow::Session c;std::string refused;int saves=0;
    Player(Server& server,const fs::path& dir,const std::string& name,const id::Keys* own=nullptr):s(server),keys(own?*own:id::makeKeys()),mod(dir/name/"mod"),account(dir/name/"76561"){
        fs::create_directories(mod);fs::create_directories(account);t.prefix="secret";t.keys=&keys;t.account=id::account(keys.pub);t.server=s.w.serverId();t.sign=true;s.w.apiChoices(t.account,"yes","no");s.w.apiNoticeToken(t.account,std::time(nullptr),"",1,{},name);
        c.playthrough="p-"+name;}
    // The game wrote a save with these orders finished; `noted` as the mod does it.
    void play(size_t which,const Orders& done,bool noted=true){auto folder="autosave"+std::to_string(saves%10);auto file=account/folder/"checkpoint.dat";testsup::write_file(file,save(which));
        fs::last_write_time(file,fs::file_time_type::clock::now()+std::chrono::seconds(++saves));
        if(noted){auto b=readBook(mod);gs::note(b,world::storysave::hash(save(which)),done);testsup::write_file(mod/BookFile,gs::document(b).dump());}}
    // ... and with that many of the ledger's cases in it, as the mod does it.
    void holds(size_t which,size_t n){auto list=json::Value::array();for(size_t i=0;i<n;++i){auto o=json::Value::object();o.set("book","77");o.set("id","c"+std::to_string(i));o.set("slot",std::to_string(0xfffffe0000000000ull+i));o.set("hash",int64_t(100+i));o.set("x",1.5);o.set("y",2.0);o.set("z",3.0);o.set("area",226);o.set("more","x");list.push(o);}
        gs::Gears all;gs::noteCases(all,{world::storysave::hash(save(which)),list,true,c.playthrough,json::Value::array(),{}});testsup::write_file(mod/gs::CasesFile,gs::document(all).dump());}
    Round go(){auto r=round(t,s.fetch(),c,mod,account,refused);if(r.adopt)c.epoch=r.state.epoch;return r;}
};
static std::string hashOf(size_t n){return world::storysave::hash(save(n));}
static void words(){
    CHECK(numbers({142})=="19"&&numbers({142,144,150})=="19, 20 and 22"&&numbers({320,142})=="19 and 39"&&numbers({3999})=="");
    State s;Meta m;m.name="Anna";m.title="Lake Knot City - 28:51:39";s.save=m;Decision d;d.next=Next::CatchUp;d.name="Anna";d.gained={142,144};pt::Summary mine;mine.known=true;mine.title="Port Knot City - 27:00:00";
    auto q=question(d,s,mine);CHECK(q.title=="Your group is further on"&&q.text.find("Anna finished orders 19 and 20 while you were away.")==0&&q.text.find("Undo")!=std::string::npos&&q.text.find(mine.title)!=std::string::npos&&q.text.find("still to do")==std::string::npos&&q.text.find("played on since")==std::string::npos);
    CHECK(q.text.find("Likes, porter grade")!=std::string::npos);
    d.gained={142};d.lost={146};d.sure=false;q=question(d,s,{});CHECK(q.text.find("Anna finished order 19 while")==0&&q.text.find("You have finished order 21, and the group has not.")!=std::string::npos&&q.text.find("played on since")!=std::string::npos&&q.text.find("Undo")==std::string::npos);
    d.next=Next::Moved;d.gained={142};CHECK(question(d,s,mine).text.find("there, order 19 is finished.")!=std::string::npos);d.gained={142,144};CHECK(question(d,s,mine).text.find("there, orders 19 and 20 are finished.")!=std::string::npos);d.gained={};q=question(d,s,mine);CHECK(q.text.find("an earlier save was put back")!=std::string::npos&&q.text.find("asked again when the group has got further")!=std::string::npos&&q.yes!="Catch up");}
static void choices(){   // what follows from two sets, an epoch and an open split
    State s;s.epoch=3;Meta m;m.done={10,20};m.by="anna";s.save=m;Mine me;me.any=me.known=me.newest=true;
    auto next=[&](const Orders& done,int64_t epoch,int64_t declined=0){me.done=done;return decide(s,me,epoch,declined,"me");};
    {auto d=next({10,20},0);CHECK(d.next==Next::Nothing&&d.adopt);}
    {auto d=next({10},3);CHECK(d.next==Next::CatchUp&&d.gained==Orders({20})&&d.lost.empty()&&!d.adopt);}CHECK(next({10},1).next==Next::CatchUp);CHECK(next({},0).next==Next::CatchUp);
    CHECK(next({10,20,30},3).next==Next::Publish);CHECK(next({10,20,30},0).next==Next::Publish);CHECK(next({10,20,30},2).next==Next::Moved);m.generation=s.save->generation=7;CHECK(next({10,20,30},2,7).next==Next::Own&&!next({10,20,30},2,7).adopt);CHECK(next({10,20,30},2,6).next==Next::Moved);
    CHECK(next({10,30},3).next==Next::Publish);CHECK(next({10,30},2).next==Next::Moved);
    Meta other;other.done={10,30};other.by="ben";s.split=other;CHECK(next({10,30},3).next==Next::Waiting);
    s.split->by="me";CHECK(next({10,30},3).next==Next::Waiting);CHECK(next({10,30,50},3).next==Next::Publish);CHECK(next({10,20,30},3).next==Next::Publish);
    me.known=false;CHECK(next({10},3).next==Next::Unknown);me.any=false;CHECK(next({},0).next==Next::Nothing);
    s.save.reset();s.split.reset();me.any=me.known=true;CHECK(next({10},0).next==Next::Publish);CHECK(next({},0).next==Next::Nothing);me.known=false;CHECK(next({},0).next==Next::Unknown);
    State a;CHECK(!firstFrom(a));a.save=m;CHECK(firstFrom(a));a.fromOwner=true;CHECK(!firstFrom(a));}
int main(){
    words();choices();
    char pattern[]="/tmp/groupflow-XXXXXX";const fs::path dir=mkdtemp(pattern);
    {   // One plays on, the other catches up, the host too.
        Server s;s.f.groupStory.open(dir/"world.json");Player host(s,dir,"host",&s.owner),anna(s,dir,"anna"),ben(s,dir,"ben");
        CHECK(host.go().decision.next==Next::Nothing);                       // no save anywhere
        host.play(1,{10});auto r=host.go();CHECK(r.sent==Sent::Current&&!firstFrom(r.state)&&r.state.save&&r.state.save->hash==hashOf(1)&&host.c.epoch==1);
        anna.play(2,{10});r=anna.go();CHECK(!r.sent&&r.decision.next==Next::Nothing&&anna.c.epoch==1);
        anna.play(3,{10,20});anna.holds(3,gs::CasesMost+5);r=anna.go();CHECK(r.sent==Sent::Current&&r.state.save->by==anna.t.account&&r.state.save->name=="anna");
        CHECK(news(r,"p").get("kind").string()=="sent");
        // The host's older save goes on being the newest on their PC: it never takes the place of the group's.
        host.play(4,{10});r=host.go();CHECK(!r.sent&&r.decision.next==Next::CatchUp&&r.decision.name=="anna"&&r.decision.gained==Orders({20}));CHECK(news(r,"p").get("kind").string()=="ahead"&&news(r,"p").get("orders").string()=="2");
        // Taken: signed for the host's account, the old one in the history, and the launcher knows what it has now.
        pt::Config cfg;cfg.data=dir/"hostdata";cfg.gameRunning=[]{return false;};cfg.clock=[]{return int64_t(1800000000);};
        const saves::Account me=uint32_t(76561);auto game=saves::gameFolder(saves::coopRoot(me,cfg.data))/me.folder();testsup::write_file(game/"autosave0"/"checkpoint.dat",saves::resign(save(4),saves::userFor(me)));
        pt::Store store(cfg);store.open();CHECK(store.ok());const auto active=store.active();
        auto got=download(host.t,s.fetch(),*r.state.save,dir/"take.part");CHECK(got.ok&&got.bytes==save(3));
        auto taken=store.takeHostSave(active,me,got.bytes);CHECK(taken.outcome==pt::TakeResult::Installed&&taken.moved==1);noteTaken(host.mod,game,"p-host",*r.state.save);
        // The shared cases in it came along, under the new bytes; what anna's game did not know of is not made up.
        {const auto all=gs::gears(json::parseFile(testsup::read_file(host.mod/gs::CasesFile),gs::GearBytes));const auto* g=gs::find(all,world::storysave::hash(saves::newest(game)->bytes));
         CHECK(g&&g->of=="p-host"&&g->items.items().size()==gs::CasesMost&&g->items.items()[0].get("id").string()=="c5"&&g->items.items()[0].get("slot").string()=="18446741874686296069"&&!g->items.items()[0].has("more"));
         CHECK(!r.state.split&&r.state.older.size()==1&&r.state.older[0].cases.items().empty());}
        auto has=mine(game,readBook(host.mod));CHECK(has.known&&has.newest&&has.done==Orders({10,20})&&saves::inspect(has.save.bytes).user==saves::userFor(me)&&has.save.bytes!=save(3));
        CHECK(decide(r.state,has,1,0,host.t.account).next==Next::Nothing&&decide(r.state,has,1,0,host.t.account).adopt);
        // What can come back, as the game's menu shows it: whose save was taken, what his own is, and what is to do again then.
        {const auto folder=[&](const std::string& e){return cfg.data/"playthroughs"/active/"history"/e/me.folder();};auto known=readBook(host.mod);
         auto b=back(store,active,me,folder,known,has);CHECK(b&&b->by.empty()&&b->of==store.get(active)->hostFingerprint&&b->at>0&&b->again.empty()&&!b->title.empty());
         gs::note(known,world::storysave::hash(saves::resign(save(4),saves::userFor(me))),{10});
         store.setField(active,TakenByField,b->of+" anna B");b=back(store,active,me,folder,known,has);CHECK(b&&b->by=="anna B"&&b->again==Orders({20}));
         store.setField(active,TakenByField,std::string(b->of.size(),'0')+" anna");b=back(store,active,me,folder,known,has);CHECK(b&&b->by.empty());
         CHECK(!back(store,active,uint32_t(5),folder,known,has)&&!back(store,"p-none",me,folder,known,has));}
        // Undo: behind again, and asked again.
        CHECK(store.undo(active,me));auto b=readBook(host.mod);gs::note(b,world::storysave::hash(saves::resign(save(4),saves::userFor(me))),{10});testsup::write_file(host.mod/BookFile,gs::document(b).dump());
        has=mine(game,readBook(host.mod));CHECK(has.known&&has.done==Orders({10})&&decide(r.state,has,1,0,host.t.account).next==Next::CatchUp);
        // A server that comes back still has it.
        s.f.groupStory.open(dir/"world.json");State again;std::string why;CHECK(describe(ben.t,s.fetch(),again,why)==Look::Ok&&again.save&&again.save->hash==hashOf(3)&&again.older.size()==1);
        CHECK(firstFrom(again));
        // A lost answer, also to the very last piece, sends nothing twice.
        ben.play(5,{10,20,30});s.lostPosts=1;r=ben.go();CHECK(r.sent==Sent::Current);
        ben.play(6,{10,20,30,50});s.beforeLast=[&]{s.lostPosts=1;};r=ben.go();CHECK(r.sent==Sent::Current&&r.state.save->hash==hashOf(6));
        // A save the server will not have is offered once; one that only had to wait is offered again.
        ben.play(20,{10,20,30,50,60,70,80});for(int status:{413,429}){int asked=0;auto grumpy=[&,through=s.fetch()](const std::string& method,const std::string& path,const strand::Headers& headers,const std::string& body,strand::Http& h){if(method!="POST")return through(method,path,headers,body,h);++asked;h={status,"{}"};return true;};
            ben.refused.clear();auto a=round(ben.t,grumpy,ben.c,ben.mod,ben.account,ben.refused);const int once=asked;auto b2=round(ben.t,grumpy,ben.c,ben.mod,ben.account,ben.refused);
            CHECK(once>0&&(status==413?a.sent==Sent::Refused&&!b2.sent&&asked==once:a.sent==Sent::Failed&&b2.sent==Sent::Failed&&asked>once));}
        ben.refused.clear();fs::remove_all(ben.account);ben.play(6,{10,20,30,50});
        // Somebody else was quicker with the same orders: refused quietly, not offered again every round.
        anna.play(7,{10,20,30,50,60});ben.play(8,{10,20,30,50,60});s.beforeLast=[&]{CHECK(ben.go().sent==Sent::Current);};
        r=anna.go();CHECK(r.sent==Sent::Same);const int posts=s.posts;r=anna.go();CHECK(!r.sent&&s.posts==posts&&r.decision.next==Next::Nothing);
        // The server restarted in the middle of an upload.
        anna.play(9,{10,20,30,50,60,70});s.beforeLast=[&]{s.f.groupStory.open(dir/"world.json");};r=anna.go();CHECK(r.sent==Sent::Current&&r.state.save->hash==hashOf(9));
    }
    {   // A server without keys (a group of friends as it comes): the game signs in with an account, and the launcher signs the save all the same.
        Server s;{auto p=s.w.policy();p.identity="none";s.w.setPolicy(p);}
        const auto plain=[&](Player& p,const std::string& account,const std::string& name){p.t.sign=false;p.t.server.clear();p.t.account=account;s.w.apiChoices(account,"yes","no");s.w.apiNoticeToken(account,std::time(nullptr),"",1,{},name);
            strand::Policy rules;std::string why;CHECK(strand::fetchPolicy(p.t,s.fetch(),rules)==strand::Fetch::Ok&&!rules.keys()&&introduce(p.t,rules,std::time(nullptr),why)&&p.t.account==account);};
        Player host(s,dir,"h9",&s.owner),anna(s,dir,"a9"),ben(s,dir,"b9");plain(host,"76561190000000001","Hanna");plain(anna,"p548335755390761","Anna P");plain(ben,"p503453535066748","Ben P");
        host.play(1,{10});auto r=host.go();CHECK(r.sent==Sent::Current&&r.state.fromOwner&&r.state.save->name=="Hanna");
        anna.play(2,{10,142});r=anna.go();CHECK(r.sent==Sent::Current&&!r.state.fromOwner&&r.state.save->name=="Anna P"&&r.state.save->by==id::account(anna.keys.pub));
        r=host.go();CHECK(r.decision.next==Next::CatchUp&&r.decision.name=="Anna P");auto got=download(host.t,s.fetch(),*r.state.save,dir/"take9.part");CHECK(got.ok&&got.bytes==save(2));
        ben.play(3,{10,144});CHECK(ben.go().sent==Sent::Split);ben.play(4,{10,144,150});CHECK(ben.go().sent==Sent::Split&&anna.go().decision.next==Next::Nothing);
        s.policy("group_story=members");CHECK(!ben.go().state.mayPublish);}
    {   // Not offered by a player who keeps their story to themselves, nor where the server's rule says no; still told that the group is further on.
        Server s;Player host(s,dir,"h2",&s.owner),anna(s,dir,"a2");host.play(1,{10});CHECK(host.go().sent==Sent::Current);
        anna.play(2,{10,20});anna.c.offer=false;auto r=anna.go();CHECK(!r.sent&&r.decision.next==Next::Publish&&anna.c.epoch==0);
        anna.c.offer=true;s.policy("group_story=owner");r=anna.go();CHECK(!r.sent);
        s.policy("group_story=off");r=anna.go();CHECK(r.look==Look::None);s.policy("group_story=everyone");CHECK(anna.go().sent==Sent::Current);
        host.c.offer=false;CHECK(host.go().decision.next==Next::CatchUp);}
    {   // The orders of the newest save are not known: the newest one that is known stands in, and the question says so.
        Server s;Player host(s,dir,"h3",&s.owner),anna(s,dir,"a3");host.play(1,{10,20});CHECK(host.go().sent==Sent::Current);
        anna.play(2,{},false);CHECK(anna.go().decision.next==Next::Unknown);anna.play(3,{10});anna.play(4,{},false);auto r=anna.go();CHECK(r.decision.next==Next::CatchUp&&!r.decision.sure);
        testsup::write_file(anna.mod/BookFile,"{broken");CHECK(readBook(anna.mod).empty()&&anna.go().decision.next==Next::Unknown);}
    {   // A split, settled by the owner; and a rollback, after which nobody's launcher puts the old progress back.
        Server s;Player host(s,dir,"h4",&s.owner),anna(s,dir,"a4"),ben(s,dir,"b4");host.play(1,{10});host.go();anna.play(2,{10,142});CHECK(anna.go().sent==Sent::Current);
        ben.play(3,{10,144});auto r=ben.go();CHECK(r.sent==Sent::Split&&r.state.split&&r.state.split->by==ben.t.account&&r.state.save->hash==hashOf(2));CHECK(news(r,"p").get("kind").string()=="split");
        r=ben.go();CHECK(!r.sent&&r.decision.next==Next::Waiting);
        host.play(4,{10,150});CHECK(host.go().decision.next==Next::Waiting);
        {   // What the owner reads and picks from: both sides, who finished what, and what each choice costs.
            r.state.save->name="Anna";r.state.split->name="Ben";const auto rows=ownerRows(r.state,[](int64_t){return std::string("today");});
            CHECK(rows.size()==3&&rows[0].op=="choose"&&rows[1].op=="choose"&&rows[1].generation==r.state.split->generation&&rows[2].op=="rollback");     // MUTANT_GROUPFLOW_OWNER_SPLIT
            CHECK(rows[0].text=="The group's save: Anna, main orders finished: 2, today"&&rows[1].ask.find("Go on from the save of Ben?\n\nOrder "+numbers({142})+" is then still to do for the group.")==0);
            CHECK(rows[2].ask.find("Order "+numbers({142})+" is then still to do")!=std::string::npos);
            CHECK(ownerText(r.state).find("Anna finished order "+numbers({142})+". Ben does not have it.\nBen finished order "+numbers({144})+". Anna does not have it.")!=std::string::npos);
            const auto q=splitQuestion(r.state);CHECK(q.yes=="Go on from the save of Anna (main orders finished: 2)"&&q.no.find("Ben")!=std::string::npos&&q.text.find("Nobody loses a save")!=std::string::npos);
            CHECK(playLine(r).find("Whoever runs")!=std::string::npos&&playLine(r,false,true).find("Server owner")!=std::string::npos);
            CHECK(ownerRows(State{},{}).empty()&&ownerText(State{}).find("no story save")!=std::string::npos);}
        State after;std::string why;CHECK(!settle(ben.t,s.fetch(),"choose",r.state.split->generation,after,why));CHECK(settle(host.t,s.fetch(),"choose",r.state.split->generation,after,why)&&after.save->hash==hashOf(3)&&!after.split&&after.epoch==2);
        r=ben.go();CHECK(r.decision.next==Next::Nothing&&ben.c.epoch==2);
        r=anna.go();CHECK(!r.sent&&r.decision.next==Next::Moved&&r.decision.gained==Orders({144})&&r.decision.lost==Orders({142}));
        {   // What the game's menu is told of it, and the answer given there: it counts for this very save of the group and for this story only.
            const auto t=gs::turn(json::parseFile(gs::document(turn(r,"p-1","own")).dump(),gs::TurnBytes));CHECK(t.of=="p-1"&&t.kind=="moved"&&t.name=="b4"&&t.gear=="own"&&t.epoch==2&&t.generation==r.state.save->generation&&t.gained==Orders({144})&&t.lost==Orders({142})&&t.sure&&!t.back);
            Wish w{"p-1","yes",{},t.epoch,t.generation};const auto said=[&](const Wish& x){testsup::write_file(anna.mod/gs::WishFile,gs::document(x).dump());return answered(readWish(anna.mod),"p-1",r);};
            CHECK(said(w)==true);w.say="no";CHECK(said(w)==false);w.of="p-2";CHECK(!said(w));w.of="p-1";++w.generation;CHECK(!said(w));--w.generation;++w.epoch;CHECK(!said(w));
            w={"p-1","undo","1a2b3c4d-10",0,0};CHECK(!said(w)&&readWish(anna.mod)->back=="1a2b3c4d-10");testsup::write_file(anna.mod/gs::WishFile,"{broken");CHECK(!readWish(anna.mod));fs::remove(anna.mod/gs::WishFile);CHECK(!readWish(anna.mod));
            auto nothing=r;nothing.decision.next=Next::Nothing;w={"p-1","yes",{},t.epoch,t.generation};CHECK(!answered(w,"p-1",nothing)&&turn(nothing,"p-1","own").kind.empty());}
        anna.c.declined=r.state.save->generation;r=anna.go();CHECK(r.decision.next==Next::Own&&!r.adopt&&playLine(r).find("a story of your own")!=std::string::npos&&news(r,"p").get("kind").string().empty()&&line(r)=="goes on with a story of their own");
        ben.play(5,{10,144,150});CHECK(ben.go().sent==Sent::Current);CHECK(anna.go().decision.next==Next::Moved);anna.c.declined=0;CHECK(settle(host.t,s.fetch(),"rollback",after.save->generation,after,why)&&after.epoch==3&&after.save->hash==hashOf(3));
        r=ben.go();CHECK(!r.sent&&r.decision.next==Next::Moved&&r.decision.gained.empty());
        CHECK(settle(host.t,s.fetch(),"remove",0,after,why)&&!after.save);
        // Emptied: the next player brings a new one, from whatever state of the group he comes, and the others are asked as ever.
        r=ben.go();CHECK(r.sent==Sent::Current&&r.state.save&&ben.c.epoch==r.state.epoch);r=anna.go();CHECK(!r.sent&&r.decision.next==Next::Moved);}
    {   // What is no save never goes up, and a banned player's does not.
        Server s;Player anna(s,dir,"a5");State after;std::string why;CHECK(put(anna.t,s.fetch(),"nonsense","",{10},1,saves::Store::Steam,after,why)==Sent::Failed&&s.posts==0);
        anna.play(1,{10});auto away=[](const std::string&,const std::string&,const strand::Headers&,const std::string&,strand::Http&){return false;};
        auto r=round(anna.t,away,anna.c,anna.mod,anna.account,anna.refused);CHECK(r.look==Look::Failed&&!r.sent);CHECK(anna.go().sent==Sent::Current);}
    {   // The server is not there: which story he plays on alone in, what he is told, and that the group has it once the server answers again.
        pt::Config cfg;cfg.data=dir/"awaydata";cfg.gameRunning=[]{return false;};int64_t clock=1800000000;cfg.clock=[&]{return clock;};
        const saves::Account me=uint32_t(76561);auto game=saves::gameFolder(saves::coopRoot(me,cfg.data))/me.folder();testsup::write_file(game/"autosave0"/"checkpoint.dat",saves::resign(save(4),saves::userFor(me)));
        pt::Store store(cfg);store.open();const auto hash=playflow::groupHash(77,{}),other=playflow::groupHash(78,{});
        const auto shared=[&](const char* name,const std::string& h,pt::Start start,bool played){const auto id=store.create(name,pt::Kind::Shared,"server-1",start);store.setField(id,"group_hash",h);
            if(played){auto file=store.setFolder(id)/me.folder()/"autosave0"/"checkpoint.dat";testsup::write_file(file,saves::resign(save(3),saves::userFor(me)));store.refresh(id);}return id;};
        shared("empty",hash,pt::Start::HostFirst,false);shared("mine",hash,pt::Start::Mine,true);shared("others",other,pt::Start::HostFirst,true);CHECK(!awayStory(store,hash)&&!awayStory(store,""));
        const auto id=shared("ours",hash,pt::Start::HostFirst,true);const auto found=awayStory(store,hash);CHECK(found&&found->id==id&&found->name=="ours");
        pt::Summary mine;mine.known=true;mine.title="Port Knot City - 27:00:00";
        const auto to=[](const Question& q){return q.text.find("go to the group as soon as its server is back")!=std::string::npos;};
        auto q=awayQuestion("ours",mine,true,true);CHECK(to(q)&&q.text.find("\"ours\"")!=std::string::npos&&q.text.find(mine.title)!=std::string::npos&&q.yes=="Play on alone");
        q=awayQuestion("ours",{},false,true);CHECK(!to(q)&&q.text.find("keeps no story save")!=std::string::npos);q=awayQuestion("ours",mine,true,false);CHECK(!to(q)&&q.text.find("chose not to offer")!=std::string::npos);
        Server s;Player host(s,dir,"h6",&s.owner),anna(s,dir,"a6");host.play(1,{10});host.go();anna.play(2,{10});anna.go();anna.play(3,{10,20});
        auto gone=[](const std::string&,const std::string&,const strand::Headers&,const std::string&,strand::Http&){return false;};
        auto r=round(anna.t,gone,anna.c,anna.mod,anna.account,anna.refused);CHECK(r.look==Look::Failed&&playLine(r,true).empty()&&news(r,"p",true).get("kind").string().empty()&&!news(r,"p",true).get("back").boolean());
        r=anna.go();CHECK(r.sent==Sent::Current&&playLine(r,true).find("go on from your save. Your group's server is back.")!=std::string::npos&&news(r,"p",true).get("kind").string()=="sent"&&news(r,"p",true).get("back").boolean()&&!news(r,"p").has("back"));
        r=anna.go();CHECK(!r.sent&&news(r,"p",true).get("kind").string()=="back"&&news(r,"p").get("kind").string().empty()&&host.go().decision.next==Next::CatchUp);}
    std::error_code ec;fs::remove_all(dir,ec);
    if(failures)return 1;
    std::puts("group flow oracle passed");return 0;
}
