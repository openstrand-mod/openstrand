#include "protocol.h"
#include <cstdlib>
#include <iostream>

namespace {
void check(bool ok,const char* why){if(!ok){std::cerr<<"FAIL: "<<why<<"\n";std::exit(1);}}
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
            ++probes;check(e.address==value.get("address").string()&&e.port==49100,"probe endpoint");return publisher.answer(q);});}
    json::Value list(int64_t now=Now){return json::parse(service.handle({"GET","/v1/servers","",{}},"",now,{}).body);}
};
}
int main(){
    using namespace directory;
    {Fixture f;auto r=f.heartbeat();check(f.send(r).status==200,"signed heartbeat accepted");
        auto result=f.list();check(result.get("format").integer()==1,"versioned list");
        auto rows=result.get("servers").items();check(rows.size()==1&&f.probes==1,"reachable server listed");
        auto& row=rows[0];check(row.get("owner_key").string()==world::identity::hex(key(1).pub),"public owner key");
        check(row.get("region").string()=="Oceania"&&row.get("preset").string()=="public"&&row.get("players").integer()==2&&row.get("version").string()=="v0.2.1","list metadata");
        check(row.get("expires_at").integer()==Now+ExpirySeconds,"expiry format");
        check(f.list(Now+ExpirySeconds-1).get("servers").items().size()==1,"visible until expiry");
        check(f.list(Now+ExpirySeconds).get("servers").items().empty(),"silent server expires at boundary");}
    {Fixture f;auto r=f.heartbeat();r.headers.clear();check(f.send(r).status==401,"unsigned refused");check(f.probes==0,"no unsigned callback");}
    {Fixture f;auto r=f.heartbeat();r.headers.erase("x-coop-signature");check(f.send(r).status==401,"partial signature refused");}
    {Fixture f;auto r=f.heartbeat();auto changed=f.value;changed.set("name","Tampered");r.body=changed.dump();check(f.send(r).status==401,"signature covers body");check(f.probes==0,"invalid signature no probe");}
    {Fixture f;auto r=f.heartbeat(Now-301);check(f.send(r).status==401,"old signed heartbeat refused");}
    {Fixture f;auto r=f.heartbeat(Now+301);check(f.send(r).status==401,"future signed heartbeat refused");}
    {Fixture f;auto r=f.heartbeat();check(f.send(r).status==200,"first heartbeat");check(f.send(r,Now+16).status==401,"replayed heartbeat refused");
        check(f.send(f.heartbeat(Now+60),Now+60).status==200,"fresh nonce refreshes");
        check(f.list(Now+ExpirySeconds).get("servers").items().size()==1,"heartbeat extends lease");}
    {Fixture f;auto r=f.heartbeat();check(f.send(r).status==200,"initial rate test");check(f.send(f.heartbeat(Now+1),Now+1).status==429,"probe rate limited");check(f.probes==1,"rate refusal before callback");}
    {Fixture f;check(f.send(f.heartbeat()).status==200,"first world of owner");f.value.set("server_id","1123456789abcdef");
        check(f.send(f.heartbeat()).status==200,"same owner may publish another world");check(f.list().get("servers").items().size()==2,"separate worlds listed");}
    {Fixture f;auto r=f.heartbeat();Directory other;check(other.handle(r,"93.184.216.34",Now,{}).status==401,"instance prevents cross-directory and restart replay");}
    {Fixture f;auto r=f.heartbeat();check(f.service.handle(r,"93.184.216.35",Now,[&](const Endpoint&,const Request& q){return f.publisher.answer(q);}).status==403,"callback address bound to peer");}
    for(int mode=0;mode<6;++mode){Fixture f;auto r=f.heartbeat();
        auto reply=f.service.handle(r,"93.184.216.34",Now,[&](const Endpoint&,const Request& q)->Reply{
            if(mode==0)return {502}; // offline
            if(mode==1)return {200,"{}"}; // unrelated HTTP server
            if(mode==2){Publisher other(key(2));other.heartbeat(f.value,f.instance,Now);return other.answer(q);} // another key
            if(mode==3){auto answer=f.publisher.answer(q);answer.status=404;return answer;}
            if(mode==4){auto stale=q;auto pos=stale.target.find("challenge=")+10;stale.target[pos]=stale.target[pos]=='0'?'1':'0';return f.publisher.answer(stale);}
            throw std::runtime_error("unreachable");});
        check(reply.status==502,"offline, wrong key, wrong challenge or bad answer refused");check(f.list().get("servers").items().empty(),"failed answer not listed");}
    {Fixture f;auto r=f.heartbeat();check(f.send(r).status==200,"initial answer check");auto retry=f.heartbeat(Now+60);
        check(f.service.handle(retry,"93.184.216.34",Now+60,[](const Endpoint&,const Request&){return Reply{502};}).status==502,"failed refresh refused");
        check(f.list(Now+ExpirySeconds).get("servers").items().empty(),"failed callback cannot extend expiry");}
    {Fixture f;check(f.send(f.heartbeat()).status==200,"initial identity");Publisher impostor(key(2));auto r=impostor.heartbeat(f.value,f.instance,Now+60);
        check(f.service.handle(r,"93.184.216.34",Now+60,[&](const Endpoint&,const Request& q){return impostor.answer(q);}).status==403,"live server id cannot change key");}
    {Fixture f;auto r=f.heartbeat();r.body=std::string(4097,' ');check(f.send(r).status==413,"body bounded");r.body="{";check(f.send(r).status==400,"malformed JSON");}
    for(auto address:{"127.0.0.1","10.0.0.1","169.254.169.254","172.16.0.1","192.168.1.1","100.64.0.1","224.0.0.1","0.0.0.0","256.1.1.1","1.2.3","01.2.3.4","example.invalid"}){
        auto v=metadata();v.set("address",address);check(!listing(v),"nonpublic address refused");}
    {auto v=metadata();v.set("players",17);check(!listing(v),"players bounded");v=metadata();v.set("port",0);check(!listing(v),"valid port required");
        v=metadata();v.set("prefix","../secret");check(!listing(v),"prefix path injection refused");
        v=metadata();v.set("name","line\nbreak");check(!listing(v),"control characters refused");
        for(auto name:{std::string("\xff"),std::string("\xc0\xaf"),std::string("\xed\xa0\x80"),std::string("\xf4\x90\x80\x80")}){
            v=metadata();v.set("name",name);check(!listing(v),"invalid UTF-8 cannot break public JSON");}
        v=metadata();v.set("name","Server \xf0\x9f\x8c\x8d");check(listing(v),"valid UTF-8 name");
        v=metadata();v.set("prefix","..");check(!listing(v),"dot path segments refused");
        v=metadata();v.set("unknown",true);check(!listing(v),"unknown fields refused");
        auto duplicate=metadata().dump();duplicate.insert(1,"\"name\":\"duplicate\",");check(!listing(json::parse(duplicate)),"duplicate fields refused");}
    {Endpoint e;check(endpoint("http://127.0.0.1:49100",e)&&e.port==49100,"numeric development directory URL");
        check(!endpoint("http://127.0.0.1:0",e)&&!endpoint("http://example.invalid:80",e)&&!endpoint("http://127.0.0.1:80/x/y",e),"invalid URLs refused");}
    std::cout<<"directory protocol tests passed\n";
}
