#include "protocol.h"
#include <cstdlib>
#include <iostream>
#include <memory>
#include "../common/test_support.h"

namespace {
world::identity::Keys key(unsigned char n){world::identity::Seed seed{};seed.fill(n);return world::identity::keysFromSeed(seed);}
json::Value metadata(){
    auto v=json::Value::object();v.set("format",1);v.set("server_id","0123456789abcdef");v.set("name","Test server");
    v.set("address","93.184.216.34");v.set("port",49100);v.set("relay_port",49101);v.set("prefix","group");
    v.set("region","Oceania");v.set("preset","public");v.set("version","v0.2.1");v.set("players",2);v.set("capacity",16);return v;
}
constexpr int64_t Now=1000000;
struct Fixture {
    directory::Directory service;directory::Publisher publisher{key(1)};json::Value value=metadata();int probes=0;
    std::string instance;
    Fixture(){instance=json::parse(service.handle({"GET","/v1/info","",{}},"",Now,{}).body).get("instance").string();}
    directory::Request heartbeat(int64_t time=Now){return publisher.heartbeat(value,instance,time);}
    directory::Reply send(const directory::Request& r,int64_t now=Now){
        return service.handle(r,"93.184.216.34",now,[&](const directory::Endpoint& e,const directory::Request& q){
            ++probes;require_exit_msg(e.address==value.get("address").string()&&e.port==49100,"probe endpoint");return publisher.answer(q);});}
    json::Value list(int64_t now=Now){return json::parse(service.handle({"GET","/v1/servers","",{}},"",now,{}).body);}
};
// Several servers of one directory, each with its own key, address and answer.
struct Farm {
    directory::Directory service;std::string instance;
    struct Server {directory::Publisher pub;json::Value value;std::string address;Server(unsigned char n):pub(key(n)){}};
    std::vector<std::unique_ptr<Server>> servers;
    Farm(){instance=json::parse(service.handle({"GET","/v1/info","",{}},"",Now,{}).body).get("instance").string();}
    size_t add(const std::string& id,int players,int capacity,const std::string& region="Oceania",const std::string& version="v0.2.1",const std::string& preset="public"){
        auto s=std::make_unique<Server>(static_cast<unsigned char>(servers.size()+1));
        s->address="93.184.216."+std::to_string(30+servers.size());
        s->value=metadata();s->value.set("server_id",id);s->value.set("address",s->address);s->value.set("players",players);s->value.set("capacity",capacity);
        s->value.set("region",region);s->value.set("version",version);s->value.set("preset",preset);
        servers.push_back(std::move(s));beat(servers.size()-1,Now);return servers.size()-1;}
    int beat(size_t i,int64_t now,int players=-1){
        auto& s=*servers[i];if(players>=0)s.value.set("players",players);
        return service.handle(s.pub.heartbeat(s.value,instance,now),s.address,now,[&](const directory::Endpoint&,const directory::Request& q){return s.pub.answer(q);}).status;}
    // The server id placed (empty: none), "?" when the reply is not a well formed answer.
    std::string place(const std::string& query,const std::string& peer="198.51.100.7",int64_t now=Now){
        auto r=service.handle({"GET","/v1/place"+query,"",{}},peer,now,{});
        if(r.status!=200)return "status "+std::to_string(r.status);
        auto v=json::parse(r.body);if(v.get("format").integer()!=1)return "?";
        return v.get("server").isNull()?"":v.get("server").get("server_id").string();}
};
}
int main(){
    using namespace directory;
    {Fixture f;auto r=f.heartbeat();require_exit_msg(f.send(r).status==200,"signed heartbeat accepted");
        auto result=f.list();require_exit_msg(result.get("format").integer()==1,"versioned list");
        auto rows=result.get("servers").items();require_exit_msg(rows.size()==1&&f.probes==1,"reachable server listed");
        auto& row=rows[0];require_exit_msg(row.get("owner_key").string()==world::identity::hex(key(1).pub),"public owner key");
        require_exit_msg(row.get("region").string()=="Oceania"&&row.get("preset").string()=="public"&&row.get("players").integer()==2&&row.get("version").string()=="v0.2.1","list metadata");
        require_exit_msg(row.get("expires_at").integer()==Now+ExpirySeconds,"expiry format");
        require_exit_msg(f.list(Now+ExpirySeconds-1).get("servers").items().size()==1,"visible until expiry");
        require_exit_msg(f.list(Now+ExpirySeconds).get("servers").items().empty(),"silent server expires at boundary");}
    {Fixture f;auto r=f.heartbeat();r.headers.clear();require_exit_msg(f.send(r).status==401,"unsigned refused");require_exit_msg(f.probes==0,"no unsigned callback");}
    {Fixture f;auto r=f.heartbeat();r.headers.erase("x-coop-signature");require_exit_msg(f.send(r).status==401,"partial signature refused");}
    {Fixture f;auto r=f.heartbeat();auto changed=f.value;changed.set("name","Tampered");r.body=changed.dump();require_exit_msg(f.send(r).status==401,"signature covers body");require_exit_msg(f.probes==0,"invalid signature no probe");}
    {Fixture f;auto r=f.heartbeat(Now-301);require_exit_msg(f.send(r).status==401,"old signed heartbeat refused");}
    {Fixture f;auto r=f.heartbeat(Now+301);require_exit_msg(f.send(r).status==401,"future signed heartbeat refused");}
    {Fixture f;auto r=f.heartbeat();require_exit_msg(f.send(r).status==200,"first heartbeat");require_exit_msg(f.send(r,Now+16).status==401,"replayed heartbeat refused");
        require_exit_msg(f.send(f.heartbeat(Now+60),Now+60).status==200,"fresh nonce refreshes");
        require_exit_msg(f.list(Now+ExpirySeconds).get("servers").items().size()==1,"heartbeat extends lease");}
    {Fixture f;auto r=f.heartbeat();require_exit_msg(f.send(r).status==200,"initial rate test");require_exit_msg(f.send(f.heartbeat(Now+1),Now+1).status==429,"probe rate limited");require_exit_msg(f.probes==1,"rate refusal before callback");}
    {Fixture f;require_exit_msg(f.send(f.heartbeat()).status==200,"first world of owner");f.value.set("server_id","1123456789abcdef");
        require_exit_msg(f.send(f.heartbeat()).status==200,"same owner may publish another world");require_exit_msg(f.list().get("servers").items().size()==2,"separate worlds listed");}
    {Fixture f;auto r=f.heartbeat();Directory other;require_exit_msg(other.handle(r,"93.184.216.34",Now,{}).status==401,"instance prevents cross-directory and restart replay");}
    {Fixture f;auto r=f.heartbeat();require_exit_msg(f.service.handle(r,"93.184.216.35",Now,[&](const Endpoint&,const Request& q){return f.publisher.answer(q);}).status==403,"callback address bound to peer");}
    for(int mode=0;mode<6;++mode){Fixture f;auto r=f.heartbeat();
        auto reply=f.service.handle(r,"93.184.216.34",Now,[&](const Endpoint&,const Request& q)->Reply{
            if(mode==0)return {502}; // offline
            if(mode==1)return {200,"{}"}; // unrelated HTTP server
            if(mode==2){Publisher other(key(2));other.heartbeat(f.value,f.instance,Now);return other.answer(q);} // another key
            if(mode==3){auto answer=f.publisher.answer(q);answer.status=404;return answer;}
            if(mode==4){auto stale=q;auto pos=stale.target.find("challenge=")+10;stale.target[pos]=stale.target[pos]=='0'?'1':'0';return f.publisher.answer(stale);}
            throw std::runtime_error("unreachable");});
        require_exit_msg(reply.status==502,"offline, wrong key, wrong challenge or bad answer refused");require_exit_msg(f.list().get("servers").items().empty(),"failed answer not listed");}
    {Fixture f;auto r=f.heartbeat();require_exit_msg(f.send(r).status==200,"initial answer check");auto retry=f.heartbeat(Now+60);
        require_exit_msg(f.service.handle(retry,"93.184.216.34",Now+60,[](const Endpoint&,const Request&){return Reply{502};}).status==502,"failed refresh refused");
        require_exit_msg(f.list(Now+ExpirySeconds).get("servers").items().empty(),"failed callback cannot extend expiry");}
    {Fixture f;require_exit_msg(f.send(f.heartbeat()).status==200,"initial identity");Publisher impostor(key(2));auto r=impostor.heartbeat(f.value,f.instance,Now+60);
        require_exit_msg(f.service.handle(r,"93.184.216.34",Now+60,[&](const Endpoint&,const Request& q){return impostor.answer(q);}).status==403,"live server id cannot change key");}
    {Fixture f;auto r=f.heartbeat();r.body=std::string(4097,' ');require_exit_msg(f.send(r).status==413,"body bounded");r.body="{";require_exit_msg(f.send(r).status==400,"malformed JSON");}
    for(auto address:{"127.0.0.1","10.0.0.1","169.254.169.254","172.16.0.1","192.168.1.1","100.64.0.1","224.0.0.1","0.0.0.0","256.1.1.1","1.2.3","01.2.3.4","example.invalid"}){
        auto v=metadata();v.set("address",address);require_exit_msg(!listing(v),"nonpublic address refused");}
    {auto v=metadata();v.set("players",17);require_exit_msg(!listing(v),"players bounded");v=metadata();v.set("port",0);require_exit_msg(!listing(v),"valid port required");
        v=metadata();v.set("prefix","../secret");require_exit_msg(!listing(v),"prefix path injection refused");
        v=metadata();v.set("name","line\nbreak");require_exit_msg(!listing(v),"control characters refused");
        for(auto name:{std::string("\xff"),std::string("\xc0\xaf"),std::string("\xed\xa0\x80"),std::string("\xf4\x90\x80\x80")}){
            v=metadata();v.set("name",name);require_exit_msg(!listing(v),"invalid UTF-8 cannot break public JSON");}
        v=metadata();v.set("name","Server \xf0\x9f\x8c\x8d");require_exit_msg(listing(v),"valid UTF-8 name");
        v=metadata();v.set("prefix","..");require_exit_msg(!listing(v),"dot path segments refused");
        v=metadata();v.set("unknown",true);require_exit_msg(!listing(v),"unknown fields refused");
        auto duplicate=metadata().dump();duplicate.insert(1,"\"name\":\"duplicate\",");require_exit_msg(!listing(json::parse(duplicate)),"duplicate fields refused");}
    {Endpoint e;require_exit_msg(endpoint("http://127.0.0.1:49100",e)&&e.port==49100,"numeric development directory URL");
        require_exit_msg(!endpoint("http://127.0.0.1:0",e)&&!endpoint("http://example.invalid:80",e)&&!endpoint("http://127.0.0.1:80/x/y",e),"invalid URLs refused");}
    // ---- Placement of new players on the least full server of a region.
    {Farm f;f.add("a000000000000001",8,16);f.add("a000000000000002",2,16);f.add("a000000000000003",15,16);
        require_exit_msg(f.place("?region=Oceania")=="a000000000000002","least full server of the region");
        auto r=f.service.handle({"GET","/v1/place?region=Oceania","",{}},"198.51.100.8",Now,{});auto v=json::parse(r.body);
        require_exit_msg(v.get("region").string()=="Oceania"&&v.get("server").get("address").string()=="93.184.216.31"&&v.get("server").get("port").integer()==49100&&v.get("server").get("relay_port").integer()==49101,"placement carries the connection details");}
    {Farm f;f.add("a000000000000001",0,16,"Europe");f.add("a000000000000002",9,16,"Oceania");
        require_exit_msg(f.place("?region=Oceania")=="a000000000000002","only the region's servers");require_exit_msg(f.place("?region=Asia")=="","a region without servers places nobody");
        require_exit_msg(f.place("?region=oceania")=="","region names match exactly");}
    {Farm f;f.add("a000000000000001",0,16,"Oceania","v0.2.0");f.add("a000000000000002",9,16,"Oceania","v0.2.1");
        require_exit_msg(f.place("?region=Oceania&version=v0.2.1")=="a000000000000002","only servers of the player's version");
        require_exit_msg(f.place("?region=Oceania&version=v0.3.0")=="","no server of that version");
        require_exit_msg(f.place("?region=Oceania",std::string("198.51.100.9"))=="a000000000000001","no version asked: any");}
    {Farm f;f.add("a000000000000001",0,16,"Oceania","v1","friends");f.add("a000000000000002",9,16,"Oceania","v1","public");
        require_exit_msg(f.place("?region=Oceania&preset=public")=="a000000000000002","preset narrows");require_exit_msg(f.place("?region=Oceania&preset=solo")=="","no server of that preset");}
    {Farm f;f.add("a000000000000001",16,16);f.add("a000000000000002",4,4);
        require_exit_msg(f.place("?region=Oceania")=="","full servers are never placed");f.beat(0,Now+16,15);
        require_exit_msg(f.place("?region=Oceania","198.51.100.9",Now+16)=="a000000000000001","a place frees up");}
    {Farm f;f.add("a000000000000002",8,16);f.add("a000000000000001",4,8);f.add("a000000000000003",1,2);
        require_exit_msg(f.place("?region=Oceania")=="a000000000000001","equal fill (compared as a fraction): the lowest server id");}
    {Farm f;f.add("a000000000000001",0,16);f.add("a000000000000002",0,16);std::string order;
        for(int i=0;i<7;++i)order+=f.place("?region=Oceania","198.51.100."+std::to_string(10+i))=="a000000000000001"?'A':'B';
        require_exit_msg(order=="AABBBBA",("places held by the directory count, and the choice changes only by a margin: "+order).c_str());}
    {Farm f;f.add("a000000000000001",0,1);
        require_exit_msg(f.place("?region=Oceania")=="a000000000000001","placed");require_exit_msg(f.place("?region=Oceania","198.51.100.8")=="","the placed player's place is counted before the next heartbeat");
        require_exit_msg(f.beat(0,Now+60,0)==200&&f.place("?region=Oceania","198.51.100.8",Now+60)=="a000000000000001","a heartbeat replaces the count");}
    {Farm f;f.add("a000000000000001",0,1);
        require_exit_msg(f.place("?region=Oceania")=="a000000000000001","first ask");require_exit_msg(f.place("?region=Oceania")=="a000000000000001","the same peer asking again gets the same server and no second place");
        require_exit_msg(f.place("?region=Oceania&version=v0.2.1")=="","another question is another place");
        require_exit_msg(f.place("?region=Oceania","198.51.100.7",Now+PlaceHoldSeconds-1)=="a000000000000001","held until the hold ends");
        require_exit_msg(f.place("?region=Oceania","198.51.100.7",Now+PlaceHoldSeconds)=="","hold ended: the full server is not offered again");}
    {Farm f;f.add("a000000000000001",0,16);f.add("a000000000000002",10,16);
        require_exit_msg(f.place("?region=Oceania")=="a000000000000001","before expiry");
        f.beat(1,Now+100,10);require_exit_msg(f.place("?region=Oceania","198.51.100.9",Now+ExpirySeconds)=="a000000000000002","a silent server is not placed");}
    {Farm f;f.add("a000000000000001",0,16,"New York");
        require_exit_msg(f.place("?region=New%20York")=="a000000000000001","percent-encoded region");
        for(const std::string& bad:std::vector<std::string>{"","?","?region=","?region=Oceania&region=Oceania","?region=Oceania&extra=1","?region=Oceania&preset=other","?region=Oceania&version=","?region=%zz","?region=%2","?region=Oceania&","?region=a%0Ab","?region=Oceania&version="+std::string(65,(char)118)})
            require_exit_msg(f.place(bad)=="status 400","malformed placement query refused");
        require_exit_msg(f.service.handle({"POST","/v1/place?region=Oceania","",{}},"",Now,{}).status==404,"placement reads only");
        require_exit_msg(f.service.handle({"GET","/v1/placement?region=Oceania","",{}},"",Now,{}).status==404,"other paths stay unknown");}
    // ---- Region groups.
    {auto tag=groupTag("a-shared-secret");require_exit_msg(tag.size()==16&&tag==groupTag("a-shared-secret")&&tag!=groupTag("another-secret"),"group tag");
        require_exit_msg(tag.find("shared")==std::string::npos,"the tag does not reveal the secret");
        auto key=pairKey("a-shared-secret","a000000000000001","a000000000000002");
        require_exit_msg(key.size()==48&&key==pairKey("a-shared-secret","a000000000000002","a000000000000001"),"both servers derive the same pair key");
        require_exit_msg(key!=pairKey("another-secret","a000000000000001","a000000000000002")&&key!=pairKey("a-shared-secret","a000000000000001","a000000000000003"),"the key depends on the secret and on the pair");
        require_exit_msg(key.find_first_not_of("0123456789abcdef")==std::string::npos,"the key is link key text");
        auto v=metadata();v.set("group",tag);require_exit_msg(listing(v),"listing may carry a group tag");
        for(auto bad:{"","0123456789abcde","0123456789abcdeg","0123456789abcdef0"}){v.set("group",bad);require_exit_msg(!listing(v),"group tag is 16 hex digits");}
        v.set("group",1);require_exit_msg(!listing(v),"group tag is text");
        v=metadata();v.set("other","0123456789abcdef");require_exit_msg(!listing(v),"no other optional field");
}
    {Farm f;f.add("a000000000000001",0,16);auto& s=*f.servers[0];s.value.set("group",groupTag("secret-one"));
        require_exit_msg(f.beat(0,Now+16)==200,"a grouped heartbeat is accepted");
        auto rows=json::parse(f.service.handle({"GET","/v1/servers","",{}},"",Now+16,{}).body).get("servers").items();
        require_exit_msg(rows.size()==1&&rows[0].get("group").string()==groupTag("secret-one"),"the list carries the group tag");}
    std::cout<<"directory protocol tests passed\n";
}
