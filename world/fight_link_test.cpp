// Real relay/client/mod fight logic on two linked relays, including colliding home ids.
#define main presence_tests_main
#include "presence_test.cpp"
#undef main
#include "../mod/fights.h"
namespace mf=mod::fights;
struct Fighters {
    Net net;Net::Server &a,&b;
    struct Game {Net::Peer* p;mf::Sandbox game;std::unique_ptr<mf::Fights> fights;};
    std::vector<std::unique_ptr<Game>> games;
    Fighters(bool send=true,bool take=true):a(net.server("north",1300)),b(net.server("south",-1500)){
        net.link(a,b,"fight-link-key");a.config.links[0].fights=send;b.config.links[0].fights=take;net.startAll();}
    Game& add(Net::Server& server,uint64_t id,double x,bool host=true,bool join=true,bool handoff=true){
        auto g=std::make_unique<Game>();g->p=&net.add(server,id,"Sam",{x,0,0});
        mf::Settings settings;settings.host=host;settings.join=join;settings.handoff=handoff;
        g->fights=std::make_unique<mf::Fights>(settings,g->game.api(),[](const std::string&){});
        games.push_back(std::move(g));return *games.back();}
    void run(uint64_t ms){for(uint64_t t=0;t<ms;t+=20){net.step(20);
        for(auto& g:games)if(!g->p->silent)g->fights->tick(g->game.local(g->p->pose(0).position),*g->p->client,g->p->clock(net.now));
        net.pump();}}
    static float life(const Game& g){return g.game.lives().empty()?-1:g.game.lives()[0];}
};
static void linkedFights(){
    Fighters f;auto& o=f.add(f.a,1,0);auto& x=f.add(f.b,1,3);auto& y=f.add(f.a,2,8);auto& z=f.add(f.b,2,12);
    f.run(2000);o.game.start();f.run(3000);
    CHECK(o.fights->role()==mf::Role::Owner&&x.fights->joined()&&y.fights->joined()&&z.fights->joined());
    x.game.hit(0,7);y.game.hit(0,9);z.game.hit(0,11);f.run(2500);
    for(auto& g:f.games)CHECK(std::fabs(Fighters::life(*g)-73)<.06);
    auto& late=f.add(f.b,3,15);f.run(3000);CHECK(late.fights->joined()&&std::fabs(Fighters::life(late)-73)<.06);
    // Leave the relay's original owner. The nearest visitor is on the other server; that server must never elect itself.
    o.p->silent=true;f.run(4500);
    CHECK(f.a.relay->fightOf(1)==0);

    CHECK(x.fights->role()==mf::Role::Owner&&y.fights->joined()&&z.fights->joined()&&late.fights->joined());
    size_t owners=0;for(auto& g:f.games)if(!g->p->silent&&g->fights->role()==mf::Role::Owner)++owners;CHECK(owners==1);
    y.game.hit(0,5);z.game.hit(0,6);f.run(2500);
    for(auto& g:f.games)if(!g->p->silent)CHECK(std::fabs(Fighters::life(*g)-62)<.06);
    // A fresh visitor after the hand-off is routed by the coordinator, including one on the new owner's home server.
    auto& after=f.add(f.b,4,18);f.run(3000);CHECK(after.fights->joined()&&std::fabs(Fighters::life(after)-62)<.06);
    // Link loss releases the home server's proxy roles instead of promoting a second owner.
    f.net.drop=[](const Net::Datagram&){return true;};f.run(5000);
    CHECK(x.fights->role()==mf::Role::None&&y.fights->role()==mf::Role::Owner);
    CHECK(z.fights->role()==mf::Role::None&&late.fights->role()==mf::Role::None&&after.fights->role()==mf::Role::None);
}
static void fightPolicies(){
    for(auto flags:{std::pair<bool,bool>{false,false},{false,true},{true,false}}){
        Fighters f(flags.first,flags.second);auto& o=f.add(f.a,1,0);auto& v=f.add(f.b,1,5);
        f.run(2000);o.game.start();f.run(3000);CHECK(!v.fights->joined()&&v.game.commands.empty());
        for(auto& d:f.net.between){presence::Header h;const uint8_t* body=nullptr;size_t n=0;
            if(presence::open(d.bytes.data(),d.bytes.size(),presence::keyOf("fight-link-key"),h,body,n))CHECK(h.type!=presence::Type::Fight);}
    }
}
static void remoteOwnerStopsKeeping(){
    Fighters f;auto& o=f.add(f.a,1,0);auto& x=f.add(f.b,1,3);auto& y=f.add(f.a,2,8);auto& z=f.add(f.b,2,12);
    f.run(2000);o.game.start();f.run(3000);o.p->silent=true;f.run(4500);
    CHECK(x.fights->role()==mf::Role::Owner);
    // Keep the presence link and all games alive, but lose the remote owner's fight keeps and posts.
    f.net.drop=[&](const Net::Datagram& d){
        if(!(d.from==f.b.address))return false;
        presence::Header h;const uint8_t* body=nullptr;size_t n=0;
        if(!presence::open(d.bytes.data(),d.bytes.size(),presence::keyOf("fight-link-key"),h,body,n)||h.type!=presence::Type::Fight||n<16)return false;
        bc::Message m;if(bc::parse(body+16,n-16,m)!=ds::relay::Error::None)return false;
        return (m.type==bc::Type::Fight&&m.fight.player==x.p->id)||(m.type==bc::Type::Post&&m.post.player==x.p->id);};
    f.run(4500);
    CHECK(y.fights->role()==mf::Role::Owner&&z.fights->joined());
    CHECK(x.fights->role()==mf::Role::None&&!x.p->client->hosting());
    CHECK(f.b.relay->fightOf(x.p->id)==0);
    z.game.hit(0,7);f.run(2000);CHECK(std::fabs(Fighters::life(y)-93)<.06);
}
static void lostHomeTransfer(){
    Fighters f;auto& o=f.add(f.a,1,0);auto& x=f.add(f.b,1,3);auto& y=f.add(f.a,2,8);auto& z=f.add(f.b,2,12,true,true,false);
    f.run(2000);o.game.start();f.run(3000);
    // Drop only the last hop to the elected game. Its home relay still receives and commits the transfer.
    f.net.peerAt.erase(x.p->address);f.net.peerAt.erase(z.p->address);o.p->silent=true;f.run(3800);
    f.net.peerAt[x.p->address]=x.p;f.net.peerAt[z.p->address]=z.p;f.run(2200);
    CHECK(x.fights->role()==mf::Role::Owner&&y.fights->joined()&&z.fights->joined());
    CHECK(z.fights->owner()==x.p->id);
    y.game.hit(0,7);f.run(2200);
    for(auto& g:f.games)if(!g->p->silent)CHECK(std::fabs(Fighters::life(*g)-93)<.06);
}
static void remoteOwnerCloses(){
    Fighters f;auto& o=f.add(f.a,1,0);auto& x=f.add(f.b,1,3);auto& y=f.add(f.a,2,8);auto& z=f.add(f.b,2,12);
    f.run(2000);o.game.start();f.run(3000);o.p->silent=true;f.run(4500);
    CHECK(x.fights->role()==mf::Role::Owner);
    x.game.end(true);f.run(2500);
    CHECK(x.fights->role()==mf::Role::None&&f.b.relay->fightOf(x.p->id)==0);
    x.game.start();f.run(3000);
    CHECK(x.fights->role()==mf::Role::Owner&&y.fights->joined()&&z.fights->joined());
    y.game.hit(0,7);f.run(2200);
    for(auto& g:f.games)if(!g->p->silent)CHECK(std::fabs(Fighters::life(*g)-93)<.06);
}
static void forgedLocalJoin(){
    Fighters f;auto& owner=f.add(f.a,1,0,true,false);auto& free=f.add(f.a,7,5,false,false);f.add(f.b,1,8,false,false);
    f.run(2000);owner.game.start();f.run(2200);
    presence::Header next;bool have=false;
    auto key=presence::keyOf("fight-link-key");
    for(auto& d:f.net.between)if(d.from==f.b.address&&d.to==f.a.address){presence::Header h;const uint8_t* body=nullptr;size_t n=0;
        if(presence::open(d.bytes.data(),d.bytes.size(),key,h,body,n)&&(!have||h.sequence>next.sequence)){next=h;have=true;}}
    CHECK(have);next.type=presence::Type::Fight;++next.sequence;
    bc::Join j;j.player=free.p->id;j.owner=owner.p->id;j.fight=owner.fights->fight();auto bytes=bc::encode(j);
    Buffer body(16,0);body[8]=3;body.insert(body.end(),bytes.begin(),bytes.end()); // both ids name the receiving server's own players
    auto wire=presence::seal(next,body.data(),body.size(),key);f.net.raw(f.b.address,f.a,wire);
    CHECK(f.a.relay->visiting(free.p->id)==0);
}
static void forgedOffPolicy(){
    Fighters f(true,false);auto& owner=f.add(f.b,1,0,true,false);f.add(f.a,1,5,false,false);
    f.run(2000);owner.game.start();f.run(2000);
    presence::Header next;bool have=false;auto key=presence::keyOf("fight-link-key");
    for(auto& d:f.net.between)if(d.from==f.a.address&&d.to==f.b.address){presence::Header h;const uint8_t* body=nullptr;size_t n=0;
        if(presence::open(d.bytes.data(),d.bytes.size(),key,h,body,n)&&(!have||h.sequence>next.sequence)){next=h;have=true;}}
    CHECK(have);next.type=presence::Type::Fight;++next.sequence;
    bc::Join j;j.player=1;j.owner=1;j.fight=owner.fights->fight();auto bytes=bc::encode(j);
    Buffer body(16,0);body[8]=2;body.insert(body.end(),bytes.begin(),bytes.end());
    auto wire=presence::seal(next,body.data(),body.size(),key);f.net.raw(f.a.address,f.b,wire);
    CHECK(f.b.relay->visitorsOf(1)==0);
}
int main(){linkedFights();remoteOwnerStopsKeeping();lostHomeTransfer();remoteOwnerCloses();fightPolicies();forgedLocalJoin();forgedOffPolicy();if(failures)return 1;std::puts("linked fights passed");}
