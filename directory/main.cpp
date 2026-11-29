// openstrand-directory: the optional public directory. No world files or credentials are stored here.
#include "http.h"
#include "../world/limits.h"
#include <atomic>
#include <fstream>
#include <iostream>
#include <thread>

int main(int argc,char** argv){
    std::string bind="127.0.0.1",site;int port=0;bool loopback=false;
    for(int i=1;i<argc;++i){std::string a=argv[i];
        if(a=="--allow-loopback"){loopback=true;continue;}
        if(i+1>=argc){std::cerr<<"missing option value\n";return 2;}
        std::string v=argv[++i];
        if(a=="--bind")bind=v;
        else if(a=="--port"&&v.size()<=5&&!v.empty()&&v.find_first_not_of("0123456789")==std::string::npos)port=std::stoi(v);
        else if(a=="--site")site=v;
        else{std::cerr<<"usage: openstrand-directory --port N [--bind IPv4] [--site DIRECTORY] [--allow-loopback]\n";return 2;}}
    if(port<1||port>65535){std::cerr<<"--port 1..65535 required\n";return 2;}
    directory::Directory directory(loopback);world::GateConfig config;config.loopback=true;world::Gate gate(config);
    std::map<std::string,directory::Reply> assets;
    if(!site.empty())for(auto& item:std::map<std::string,std::pair<std::string,std::string>>{{"/",{"index.html","text/html; charset=utf-8"}},{"/app.js",{"app.js","application/javascript"}},{"/style.css",{"style.css","text/css"}}}){
        std::ifstream f(site+"/"+item.second.first,std::ios::binary);if(!f){std::cerr<<"cannot read site asset\n";return 2;}
        std::string text((std::istreambuf_iterator<char>(f)),{});if(text.size()>1024*1024)return 2;assets[item.first]={200,text,item.second.second};}
    if(!directory::http::initialize())return 1;
    auto listener=directory::http::listen(bind,port);if(listener==directory::http::Invalid){std::cerr<<"cannot listen\n";return 1;}
    std::atomic<int> connections{0};std::cout<<"openstrand-directory listening on "<<bind<<":"<<port<<std::endl;
    for(;;){
        std::string peer;auto s=directory::http::accept(listener,peer);if(s==directory::http::Invalid)continue;
        uint32_t ip=0;size_t start=0;for(int i=0;i<4;++i){auto end=peer.find('.',start);ip=(ip<<8)|uint32_t(std::stoul(peer.substr(start,end-start)));start=end+1;}
        auto ms=uint64_t(directory::http::now())*1000;
        if(connections>=16){directory::http::close(s);continue;}
        if(gate.open(ip,ms)!=world::Gate::Open::Ok){directory::http::close(s);continue;}
        ++connections;
        std::thread([&,s,peer,ip]{
            directory::Request r;directory::Reply reply{400};
            if(directory::http::receive(s,r)){
                auto time=directory::http::now();
                if(!gate.request(ip,uint64_t(time)*1000))reply={429};
                else try{
                    auto asset=assets.find(r.target);
                    reply=r.method=="GET"&&asset!=assets.end()?asset->second:directory.handle(r,peer,time,directory::http::request);
                }catch(const std::exception&){reply={500};}}
            directory::http::respond(s,reply);directory::http::close(s);gate.close(ip);--connections;
        }).detach();
    }
}
