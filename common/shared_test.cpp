// The shared helpers of every tree (README "Shared code"): HTTP framing and the client, FNV-1a, UTF-8 checks and cuts,
// JSON quoting, the atomic file write and the system's random generator. `make -C common test` runs it and its mutants.
#include "http_client.h"
#include "hash.h"
#include "json.h"
#include "utf8.h"
#include "fileio.h"
#include "random.h"
#include "../core/api.h"
#include <atomic>
#include <cstring>
#include <fstream>
#include <iostream>
#include <thread>
#include "test_support.h"
#ifndef _WIN32
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
namespace http=common::http;
namespace {
std::string read(const std::filesystem::path& p){std::ifstream f(p,std::ios::binary);return {(std::istreambuf_iterator<char>(f)),{}};}
bool present(const std::filesystem::path& p){std::error_code ec;return std::filesystem::exists(p,ec);}
// A one-shot server on 127.0.0.1: reads the request head, then plays `script` (text and pauses).
struct Step {std::string text;unsigned pauseMs=0;};
class Server {
public:
    explicit Server(std::vector<Step> script):script_(std::move(script)){
        listener_=socket(AF_INET,SOCK_STREAM,0);sockaddr_in a{};a.sin_family=AF_INET;a.sin_addr.s_addr=htonl(0x7f000001);a.sin_port=0;
        int one=1;setsockopt(listener_,SOL_SOCKET,SO_REUSEADDR,&one,sizeof one);
        if(bind(listener_,reinterpret_cast<sockaddr*>(&a),sizeof a)!=0||listen(listener_,4)!=0)throw std::runtime_error("listen");
        socklen_t size=sizeof a;getsockname(listener_,reinterpret_cast<sockaddr*>(&a),&size);port_=ntohs(a.sin_port);
        thread_=std::thread([this]{
            int s=accept(listener_,nullptr,nullptr);if(s<0)return;
            std::string in;char chunk[4096];
            while(in.find("\r\n\r\n")==std::string::npos){auto n=recv(s,chunk,sizeof chunk,0);if(n<=0)break;in.append(chunk,size_t(n));}
            request_=in;
            for(auto& step:script_){if(!step.text.empty())::send(s,step.text.data(),step.text.size(),MSG_NOSIGNAL);
                if(step.pauseMs)std::this_thread::sleep_for(std::chrono::milliseconds(step.pauseMs));}
            ::close(s);});
    }
    ~Server(){::shutdown(listener_,SHUT_RDWR);::close(listener_);if(thread_.joinable())thread_.join();}
    unsigned port() const {return port_;}
    std::string request() {if(thread_.joinable())thread_.join();return request_;}
private:
    std::vector<Step> script_;int listener_=-1;unsigned port_=0;std::thread thread_;std::string request_;
};
const char* Answer="HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: 2\r\n\r\n{}";
}
int main(){
    // Framing: the strict head rules (X7: the server's parser was the loosest copy).
    {
        http::Headers h;
        CHECK(http::parseHeaders("Host: a\r\nContent-Length:  5 \r\n",h)&&h["host"]=="a"&&h["content-length"]=="5");
        CHECK(!http::parseHeaders("Content-Length: 5\r\ncontent-length: 7\r\n",h));    // a second length is not the winner
        CHECK(!http::parseHeaders("X-A: 1\r\nX-A: 2\r\n",h));
        CHECK(!http::parseHeaders("Host a\r\n",h));                                     // no colon
        CHECK(!http::parseHeaders("Bad Name: 1\r\n",h));                                // a space in the name
        CHECK(!http::parseHeaders(": 1\r\n",h));
        size_t n=0;
        auto length=[&](const char* v){http::Headers x{{"content-length",v}};return http::bodyLength(x,100,n);};
        CHECK(length("5")==http::Length::Ok&&n==5);
        CHECK(length("+5")==http::Length::Bad);
        CHECK(length("5abc")==http::Length::Bad);
        CHECK(length("")==http::Length::Bad);
        CHECK(length("1234567890")==http::Length::Bad);
        CHECK(length("101")==http::Length::TooLarge);
        http::Headers chunked{{"transfer-encoding","chunked"}};CHECK(http::bodyLength(chunked,100,n)==http::Length::Bad);
        http::Headers none;CHECK(http::bodyLength(none,100,n)==http::Length::Ok&&n==0);
        http::RequestHead r;
        CHECK(http::parseRequestHead("GET /coop/policy HTTP/1.1\r\nHost: x",r)&&r.method=="GET"&&r.target=="/coop/policy"&&r.headers["host"]=="x");
        CHECK(http::parseRequestHead("POST /a HTTP/1.0",r)&&r.headers.empty());
        CHECK(!http::parseRequestHead("GET /a HTTP/2",r));
        CHECK(!http::parseRequestHead("GET /a",r));
        CHECK(!http::parseRequestHead("GET /a HTTP/1.1 extra",r));
        CHECK(!http::parseRequestHead("GET  /a HTTP/1.1",r));
        http::Response a;
        CHECK(http::parseResponse(Answer,100,a)&&a.status==200&&a.body=="{}");
        CHECK(http::parseResponse("HTTP/1.0 404 Not Found\r\nContent-Length: 0\r\n\r\n",100,a)&&a.status==404&&a.body.empty());
        CHECK(!http::parseResponse("HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{}x",100,a));   // more than it said
        CHECK(!http::parseResponse("HTTP/1.1 200 OK\r\nContent-Length: 3\r\n\r\n{}",100,a));    // less
        CHECK(!http::parseResponse("HTTP/1.1 200 OK\r\n\r\n{}",100,a));                         // no length
        CHECK(!http::parseResponse("HTTP/1.1 2x0 OK\r\nContent-Length: 0\r\n\r\n",100,a));
        CHECK(!http::parseResponse("HTTP/1.1 200 OK\r\nContent-Length: 200\r\n\r\n",100,a));
        CHECK(http::responseSize("HTTP/1.1 200 OK\r\nContent-Len",100)==0);
        CHECK(http::responseSize(Answer,100)==std::strlen(Answer));
        CHECK(http::responseSize("HTTP/1.1 200 OK\r\nContent-Length: 9x\r\n\r\n",100)==SIZE_MAX);
        CHECK(http::requestText("GET","/a","h:1",{{"X-K","v"}},"")=="GET /a HTTP/1.1\r\nHost: h:1\r\nX-K: v\r\nContent-Type: application/json\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
        CHECK(http::requestText("GET","/a","h:1",{},"",false)=="GET /a HTTP/1.1\r\nHost: h:1\r\nConnection: close\r\n\r\n");
        CHECK(http::hostText(0x7f000001,80)=="127.0.0.1:80");
    }
    // The client against a server of its own.
    {
        http::ClientLimits l;l.connectMs=1000;l.totalMs=2000;l.maxBody=100;http::Response r;
        {Server s({{Answer,0}});CHECK(http::exchange(0x7f000001,s.port(),http::requestText("GET","/x","127.0.0.1",{},""),l,r)&&r.status==200&&r.body=="{}");
         CHECK(s.request().compare(0,6,"GET /x")==0);}
        {Server s({{"HTTP/1.1 500 Error\r\nContent-Length: 1\r\n\r\nx",0}});CHECK(http::exchange(0x7f000001,s.port(),"GET / HTTP/1.1\r\n\r\n",l,r)&&r.status==500&&r.body=="x");}
        {Server s({{std::string(Answer)+"junk",0}});CHECK(!http::exchange(0x7f000001,s.port(),"GET / HTTP/1.1\r\n\r\n",l,r));}
        {Server s({{"HTTP/1.1 200 OK\r\nContent-Length: 500\r\n\r\n",0}});CHECK(!http::exchange(0x7f000001,s.port(),"GET / HTTP/1.1\r\n\r\n",l,r));}
        {Server s({{"HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\n{",0}});CHECK(!http::exchange(0x7f000001,s.port(),"GET / HTTP/1.1\r\n\r\n",l,r));}   // cut short
        // A server that drips a good answer, a byte every 60 ms (about 4 s in all), is not waited for past totalMs.
        {std::vector<Step> drip;for(const char* c=Answer;*c;++c)drip.push_back({std::string(1,*c),60});
         l.totalMs=500;Server s(drip);const auto began=std::chrono::steady_clock::now();
         CHECK(!http::exchange(0x7f000001,s.port(),"GET / HTTP/1.1\r\n\r\n",l,r));
         CHECK(std::chrono::steady_clock::now()-began<std::chrono::milliseconds(1500));}
        // Nobody listening: a refused connection is no answer, at once.
        {unsigned port;{Server s({});port=s.port();}
         const auto began=std::chrono::steady_clock::now();CHECK(!http::exchange(0x7f000001,port,"GET / HTTP/1.1\r\n\r\n",l,r));
         CHECK(std::chrono::steady_clock::now()-began<std::chrono::milliseconds(1000));}
        CHECK(!http::exchange(0x7f000001,0,"x",l,r));
    }
    // FNV-1a: the published test values, and the short basis the wire keys use.
    {
        CHECK(common::fnv1a64("")==0xcbf29ce484222325ull&&common::fnv1a64("a")==0xaf63dc4c8601ec8cull&&common::fnv1a64("foobar")==0x85944171f73967e8ull);
        CHECK(common::fnv1a32("")==0x811c9dc5u&&common::fnv1a32("a")==0xe40c292cu&&common::fnv1a32("foobar")==0xbf9cf968u);
        static_assert(common::fnv1a32c("a")==0xe40c292cu,"constexpr FNV-1a 32");
        uint64_t h=1469598103934665603ull;for(unsigned char c:std::string("player")){h^=c;h*=1099511628211ull;}
        CHECK(common::fnv1a64("player",common::Fnv64ShortBasis)==h);
        uint64_t seeded=1469598103934665603ull^0x5199ull;for(unsigned char c:std::string("p1")){seeded^=c;seeded*=1099511628211ull;}
        CHECK(common::fnv1a64Seeded("p1",0x5199)==seeded&&common::key52("p1",0x5199)==int64_t(seeded&((uint64_t(1)<<52)-1)));
        CHECK(common::key52("x")==int64_t(common::fnv1a64("x",common::Fnv64ShortBasis)&((uint64_t(1)<<52)-1))&&common::key52("x")<(int64_t(1)<<52));
        {uint8_t p[130];for(size_t i=0;i<130;++i)p[i]=uint8_t(i*7+1);uint32_t h=2166136261u;
         for(size_t i=0;i<130;++i){h^=(i>=120&&i<124)?0:p[i];h*=16777619u;}
         CHECK(common::fnv1a32Masked(p,130,120,4)==h);p[121]^=0xff;CHECK(common::fnv1a32Masked(p,130,120,4)==h);}
        CHECK(std::strlen(common::Digits62)==62&&common::Digits62[10]=='A'&&common::Digits62[36]=='a');
    }
    // UTF-8: what the strict decoder refuses, the text rule, and cuts on a character boundary.
    {
        CHECK(unicode::valid("abc \xc3\xa9 \xe2\x82\xac \xf0\x9f\x98\x80")&&unicode::validText("Sam \xc3\xa9"));
        CHECK(!unicode::valid("\xc0\x80")&&!unicode::valid("\xe0\x80\xaf"));   // overlong
        CHECK(!unicode::valid("\xed\xa0\x80"));                                // an encoded surrogate
        CHECK(!unicode::valid("\xf4\x90\x80\x80")&&!unicode::valid("\xf8\x88\x80\x80\x80"));   // above U+10FFFF
        CHECK(!unicode::valid("\xc3")&&!unicode::valid("\xc3(")&&!unicode::valid("\x80"));
        CHECK(unicode::valid("a\nb")&&!unicode::validText("a\nb")&&!unicode::validText("a\x7f")&&unicode::validText(""));
        CHECK(unicode::cut("ab\xc3\xa9",3)=="ab"&&unicode::cut("ab\xc3\xa9",4)=="ab\xc3\xa9"&&unicode::cut("abc",2)=="ab");
        CHECK(unicode::cut("\xe2\x82\xac\xe2\x82\xac",5)=="\xe2\x82\xac");
        // What a player writes for others: letters of any language, nothing that hides or turns the line, counted in characters.
        for(const char* good:{"Porter","\u0414\u043e\u0441\u0442\u0430\u0432\u043a\u0430 7","\u914d\u8fbe\u5458","\uc0d8 \ud3ec\ud130","Zo\u00eb","\u00c5se & Bj\u00f8rn!"})CHECK(unicode::playerText(good,12));
        for(const char* bad:{""," a","a ","a\tb","a\u200bb","\u202eabc","a\u00adb","\ue000","\ufeffa","a\x7f","\xff","\u2028","\u3164\u3164","A\u3164dmin","\u2800","a\u00a0b","a\u2003b","\u115f","a\ufe0f","\u3000a","a\u3000"})CHECK(!unicode::playerText(bad,12));
        CHECK(unicode::playerText("\u5c71\u7530\u3000\u592a\u90ce",12)&&unicode::playerTextOf("\u3000 \u5c71\u3000\u592a \u3000",12)=="\u5c71\u3000\u592a");
        CHECK(unicode::playerText("\u914d\u8fbe\u5458",3)&&!unicode::playerText("\u914d\u8fbe\u5458",2));
        CHECK(unicode::playerTextOf("  Zo\u00eb\u200b\xff\n ",24)=="Zo\u00eb"&&unicode::playerTextOf(" \t ",24).empty());
        CHECK(unicode::playerTextOf("\u914d\u8fbe\u5458",24,8)=="\u914d\u8fbe"&&unicode::playerTextOf("\u914d\u8fbe\u5458",1)=="\u914d"&&unicode::playerTextOf("ab cd",3)=="ab");
        {auto v=json::Parser::parse("\"\\ud83d\\ude00 \\u914d \\ud83d\"");CHECK(v.string()=="\xf0\x9f\x98\x80 \u914d \xed\xa0\xbd");}   // two halves are one character
        CHECK(unicode::slug("Hold the hill: teams")=="Hold-the-hill-teams"&&unicode::slug("  \"A/B\" & c! ")=="A-B-c"&&unicode::slug("\u0425\u043e\u043b\u043c 7")=="%D0%A5%D0%BE%D0%BB%D0%BC-7"&&unicode::slug("?!").empty()&&unicode::slug("").empty());
        CHECK(unicode::slug("\u5c71\u3000\u592a")=="%E5%B1%B1-%E5%A4%AA"&&unicode::slug("abcdef",4)=="abcd"&&unicode::slug("a\u914d",5)=="a"&&unicode::slug("a <img> \u2028 b")=="a-img-b");
        CHECK(unicode::first("a\u914db",2)=="a\u914d"&&unicode::characters("a\u914db")==3);
        CHECK(unicode::small("\u0414\u041e\u041c \u0401 \u00c5 \u0141 \u03a9 \u017d ABC \u00d7")=="\u0434\u043e\u043c \u0451 \u00e5 \u0142 \u03c9 \u017e abc \u00d7");
        CHECK(unicode::units("a\u914d\xff\xf0\x9f\x98\x80")==std::u16string(u"a\u914d\U0001f600"));
    }
    // JSON quoting: control characters escaped (the unit census's own quote left them raw: invalid JSON).
    {
        CHECK(json::quote("a\"b\\c")=="\"a\\\"b\\\\c\"");
        CHECK(json::quote(std::string("x\x01y\n",4))=="\"x\\u0001y\\u000a\"");
        CHECK(json::quote("\xc3\xa9")=="\"\xc3\xa9\"");
        CHECK(json::parse(json::quote(std::string("t\tz\x1f",4))).string()==std::string("t\tz\x1f",4));
    }
    // The atomic file write.
    {
        auto folder=std::filesystem::temp_directory_path()/("openstrand-shared-test-"+std::to_string(common::random32()));
        std::filesystem::create_directories(folder);auto path=folder/"world.json";std::string why;
        CHECK(common::replaceFile(path,"first",why,100)&&read(path)=="first");
        CHECK(common::replaceFile(path,"second",why,100)&&read(path)=="second"&&!present(folder/"world.json.tmp"));
        common::fileFaults().writeAfter=3;   // a full disk
        CHECK(!common::replaceFile(path,"a longer third text",why,100)&&!why.empty()&&read(path)=="second"&&!present(folder/"world.json.tmp"));
        common::fileFaults().writeAfter=SIZE_MAX;
        common::fileFaults().move=true;      // the move fails: the old file is still there
        CHECK(!common::replaceFile(path,"fourth",why,100)&&read(path)=="second");
        common::fileFaults().move=false;
        {   // The target held by another program for a moment (a sharing violation): tried again, then it goes through.
            common::fileFaults()={};common::fileFaults().moveBlocked=2;
            CHECK(common::replaceFile(path,"after a wait",why,100)&&read(path)=="after a wait"&&common::fileFaults().moveTries==3&&!present(folder/"world.json.tmp"));
            // Held for good: gives up after a bounded number of tries, says the system error and the file name (not the
            // folder), keeps the old file and leaves no .tmp.
            common::fileFaults()={};common::fileFaults().moveBlocked=1000;
            CHECK(!common::replaceFile(path,"never",why,100)&&common::fileFaults().moveTries>=3&&common::fileFaults().moveTries<=10);
            CHECK(why.find("world.json")!=std::string::npos&&why.find("32")!=std::string::npos&&why.find(folder.u8string())==std::string::npos);
            CHECK(read(path)=="after a wait"&&!present(folder/"world.json.tmp"));
            // An error that waiting cannot cure is not retried.
            common::fileFaults()={};common::fileFaults().move=true;
            CHECK(!common::replaceFile(path,"never",why,100)&&common::fileFaults().moveTries==1);
            common::fileFaults()={};
            // The target missing: the file is created.
            auto fresh=folder/"fresh.json";
            CHECK(!present(fresh)&&common::replaceFile(fresh,"new",why,100)&&read(fresh)=="new");
            common::fileFaults()={};common::fileFaults().moveBlocked=1;
            auto fresh2=folder/"fresh2.json";
            CHECK(common::replaceFile(fresh2,"new",why,100)&&read(fresh2)=="new");
            common::fileFaults()={};
            CHECK(common::replaceFile(path,"second",why,100));
        }
        CHECK(!common::replaceFile(path,std::string(101,'x'),why,100)&&why.find("101")!=std::string::npos&&read(path)=="second");
        CHECK(common::replaceFile(path,std::string(100,'x'),why,100)&&read(path)==std::string(100,'x'));
        CHECK(!common::replaceFile(folder/"no"/"such"/"world.json","x",why));
        CHECK(common::replaceFileParts(path,{"head\n","one","two"},why,100)&&read(path)=="head\nonetwo");
        common::fileFaults().writeAfter=7;   // the disk fills in the second part
        CHECK(!common::replaceFileParts(path,{"head\n","one","two"},why,100)&&read(path)=="head\nonetwo");
        common::fileFaults().writeAfter=SIZE_MAX;
        CHECK(!common::replaceFileParts(path,{std::string(60,'a'),std::string(41,'b')},why,100)&&read(path)=="head\nonetwo");
        bool threw=false;try{common::replaceFileOrThrow(folder/"no"/"such","x");}catch(const std::exception&){threw=true;}CHECK(threw);
        std::filesystem::remove_all(folder);
    }
    // The system's random generator.
    {
        const auto a=common::random64(),b=common::random64();CHECK(a&&b&&a!=b);
        const auto h=common::randomHex(15);CHECK(h.size()==15&&h.find_first_not_of("0123456789abcdef")==std::string::npos&&h!=common::randomHex(15));
        uint8_t bytes[32]{};CHECK(common::osRandom(bytes,sizeof bytes));
    }
    // The API's names (core/api.h).
    CHECK(std::string(api::callOf(api::Policy))=="policy"&&std::string(api::callOf(api::OwnerPlayers))=="owner/players");
    if(failures){std::cerr<<failures<<" failed\n";return 1;}
    std::cout<<"shared helpers: all checks passed\n";return 0;
}
