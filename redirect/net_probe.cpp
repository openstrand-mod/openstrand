// Windows probe for the outbound network policy. Never runs the game.
// net_probe.exe <proxy.dll>. The expected mode comes from COOP_NETWORK_POLICY (absent = enforce).
//
// Under enforce nothing leaves the PC: every external attempt must be refused before a packet or a DNS query exists.
// Under log-only one UDP datagram goes to 192.0.2.1:9 (TEST-NET-1, RFC 5737: documentation space, never routed) to
// show the call passes and is recorded; no external name is resolved in that mode.
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <ws2tcpip.h>
#include <mswsock.h>
#include <winhttp.h>
#include <cstdio>
#include <string>

static std::wstring env(const wchar_t* k) {wchar_t b[256];auto n=GetEnvironmentVariableW(k,b,256);return n&&n<256?b:L"";}
static sockaddr_in v4(const char* ip,unsigned short port) {sockaddr_in a{};a.sin_family=AF_INET;a.sin_port=htons(port);inet_pton(AF_INET,ip,&a.sin_addr);return a;}

// COOP_GAME_SERVICE (game_service.h). A request the way the game makes one: an asynchronous session, whose name lookup and connection Windows does on threads
// of its own. Returns the HTTP status, 0 without an answer, -1 when no connection handle and -2 when no request handle was given.
static HANDLE answered=nullptr;static DWORD answer_error=0;
static void CALLBACK heard(HINTERNET request,DWORD_PTR,DWORD what,LPVOID info,DWORD) {
    if(what==WINHTTP_CALLBACK_STATUS_SENDREQUEST_COMPLETE) WinHttpReceiveResponse(request,nullptr);
    else if(what==WINHTTP_CALLBACK_STATUS_HEADERS_AVAILABLE) SetEvent(answered);
    else if(what==WINHTTP_CALLBACK_STATUS_REQUEST_ERROR) {answer_error=((WINHTTP_ASYNC_RESULT*)info)->dwError;SetEvent(answered);}
}
static int ask(const wchar_t* host,unsigned short port,bool https,const wchar_t* verb,const wchar_t* path,bool send) {
    answer_error=0;answered=CreateEventW(nullptr,TRUE,FALSE,nullptr);
    HINTERNET session=WinHttpOpen(L"coop-net-probe",WINHTTP_ACCESS_TYPE_NO_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,WINHTTP_FLAG_ASYNC);
    WinHttpSetStatusCallback(session,heard,WINHTTP_CALLBACK_FLAG_ALL_NOTIFICATIONS,0);
    HINTERNET connection=WinHttpConnect(session,host,port,0);if(!connection) {answer_error=GetLastError();WinHttpCloseHandle(session);return -1;}
    HINTERNET request=WinHttpOpenRequest(connection,verb,path,nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,https?WINHTTP_FLAG_SECURE:0);
    int status=0;
    if(!request) {answer_error=GetLastError();status=-2;}
    else if(send) {
        if(WinHttpSendRequest(request,WINHTTP_NO_ADDITIONAL_HEADERS,0,(void*)"{}",2,2,0)) WaitForSingleObject(answered,15000);
        else answer_error=GetLastError();
        DWORD code=0,size=sizeof code;if(WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,nullptr,&code,&size,nullptr)) status=(int)code;
    }
    if(request) WinHttpCloseHandle(request);
    WinHttpCloseHandle(connection);WinHttpCloseHandle(session);Sleep(50);CloseHandle(answered);return status;
}
static SOCKET stand_in=INVALID_SOCKET;static int stand_in_calls=0;
static DWORD WINAPI serve(void*) {
    for(;;) {SOCKET c=accept(stand_in,nullptr,nullptr);if(c==INVALID_SOCKET) return 0;
        char b[4096];int n=recv(c,b,sizeof b,0);(void)n;++stand_in_calls;const char a[]="HTTP/1.1 302 Found\r\nLocation: http://127.0.0.1:1/elsewhere\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
        send(c,a,sizeof a-1,0);shutdown(c,SD_SEND);Sleep(20);closesocket(c);}
}
static int service(const std::wstring& how,const wchar_t* outside) {
    bool ok=true;std::string out="{";auto field=[&](const char* k,long long v,bool good){char b[120];snprintf(b,sizeof b,"%s\"%s\":%lld",out.size()>1?",":"",k,v);out+=b;ok=ok&&good;};
    stand_in=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);auto at=v4("127.0.0.1",0);int len=sizeof at;bind(stand_in,(sockaddr*)&at,sizeof at);listen(stand_in,4);getsockname(stand_in,(sockaddr*)&at,&len);
    CreateThread(nullptr,0,serve,nullptr,0,nullptr);const auto port=ntohs(at.sin_port);const wchar_t* real=L"prod-pc-15.wws-gs2.com";
    // The stand-in answers with a way to another place, which is not followed: that place was never read.
    int v=ask(L"127.0.0.1",port,false,L"POST",L"/s/gate/e/createObject",true);field("create",v,v==302);
    v=ask(L"127.0.0.1",port,false,L"GET",L"/s/auth/ds",true);field("sign_in",v,v==302);
    for(auto path:{L"/s/gate/e/putRankingRecords",L"/s/gate/e/deleteAll",L"/s/gate/e/newCall",L"/s/coop/built"}) {v=ask(L"127.0.0.1",port,false,L"POST",path,true);field("refused",v,v==-2&&answer_error==ERROR_WINHTTP_CANNOT_CONNECT);}
    field("stand_in_calls",stand_in_calls,stand_in_calls==2);
    // The service itself: only handles, nothing is sent to it from here.
    const bool open=how==L"1";
    if(!outside) {
    v=ask(real,443,true,L"POST",L"/ds/gate/e/createObject",false);field("service_own",v,v==(open?0:-1));
    v=ask(real,443,true,L"POST",L"/ds/gate/e/putRankingRecords",false);field("service_ranking",v,v==(open?-2:-1));
    v=ask(real,80,false,L"GET",L"/auth/ds",false);field("service_in_the_open",v,v==(open?-2:-1));
    }
    v=ask(L"clientconfig.api.wwsga.me",443,true,L"GET",L"/auth/ds",false);field("telemetry",v,v==-1);
    if(outside) {   // service-probe-outside only (Makefile): a build whose service is another host
        v=ask(outside,443,true,L"GET",L"/auth/ds",true);field("outside_status",v,v>=200);field("outside_error",answer_error,true);
        SOCKET s=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);auto testnet=v4("192.0.2.1",9);int c=connect(s,(sockaddr*)&testnet,sizeof testnet);field("own_socket_error",c?WSAGetLastError():0,c&&WSAGetLastError()==WSAEACCES);closesocket(s);}
    closesocket(stand_in);std::printf("%s,\"ok\":%s}\n",out.c_str(),ok?"true":"false");return ok?0:5;
}
// net_probe.exe <proxy.dll> steam: what a server really receives of the player's Steam account (steam_private.h), read from the wire. A stand-in on this PC takes
// what the game sends when it signs in and asks for its friends, by both kinds of address; the bodies are written the way the game writes them (WinHttpWriteData).
static std::string received;static HANDLE taken=nullptr;
static DWORD WINAPI listen_whole(void*) {
    for(;;) {SOCKET c=accept(stand_in,nullptr,nullptr);if(c==INVALID_SOCKET) return 0;
        std::string all;char b[4096];size_t need=0;
        for(int n;(n=recv(c,b,sizeof b,0))>0;) {all.append(b,n);auto end=all.find("\r\n\r\n");if(end==std::string::npos) continue;
            auto at=all.find("Content-Length: ");need=end+4+(at<end?strtoul(all.c_str()+at+16,nullptr,10):0);if(all.size()>=need) break;}
        received=all;const char a[]="HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}";send(c,a,sizeof a-1,0);shutdown(c,SD_SEND);Sleep(20);closesocket(c);SetEvent(taken);}
}
static std::string wire(unsigned short port,const wchar_t* verb,const std::wstring& path,std::string body) {
    received.clear();ResetEvent(taken);
    HINTERNET session=WinHttpOpen(L"coop-net-probe",WINHTTP_ACCESS_TYPE_NO_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);
    HINTERNET connection=WinHttpConnect(session,L"127.0.0.1",port,0);HINTERNET request=WinHttpOpenRequest(connection,verb,path.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,0);
    if(request&&WinHttpSendRequest(request,WINHTTP_NO_ADDITIONAL_HEADERS,0,nullptr,0,(DWORD)body.size(),0)) {
        const size_t half=body.size()/2;DWORD n=0;   // in two parts, cut inside the list
        if(body.empty()||(WinHttpWriteData(request,body.data(),(DWORD)half,&n)&&WinHttpWriteData(request,body.data()+half,(DWORD)(body.size()-half),&n))) {WinHttpReceiveResponse(request,nullptr);WaitForSingleObject(taken,15000);}
    }
    if(request) WinHttpCloseHandle(request);
    WinHttpCloseHandle(connection);WinHttpCloseHandle(session);return received;
}
static int steam() {
    bool ok=true;std::string out="{";auto field=[&](const char* k,bool good){char b[120];snprintf(b,sizeof b,"%s\"%s\":%s",out.size()>1?",":"",k,good?"true":"false");out+=b;ok=ok&&good;};
    stand_in=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);auto at=v4("127.0.0.1",0);int len=sizeof at;bind(stand_in,(sockaddr*)&at,sizeof at);listen(stand_in,4);getsockname(stand_in,(sockaddr*)&at,&len);
    taken=CreateEventW(nullptr,FALSE,FALSE,nullptr);CreateThread(nullptr,0,listen_whole,nullptr,0,nullptr);const auto port=ntohs(at.sin_port);
    const std::string id="7856341201001001",secret="aabbccddeeff0011",proof(400,'7'),ticket="14000000"+secret+id+proof;
    const std::wstring ask=L"/auth/ds?provider=steam&display_name=&code="+std::wstring(ticket.begin(),ticket.end());
    const std::string friends="{\"data\":\"{\"p\":\"steam\", \"bs\":[\"76561198265685624\", \"76561197960265728\", \"76561198265685624\"]}\"}";
    const auto has=[](const std::string& t,const std::string& what){return t.find(what)!=std::string::npos;};
    const auto clean=[&](const std::string& t){return !t.empty()&&!has(t,secret)&&!has(t,"7777");};
    // The main server and every server with player keys, and the address of a named player.
    for(auto named:{L"/public/t/Abc123",L"/w1/k/p5"}) {
        auto got=wire(port,L"GET",named+ask,"");field("named_no_ticket",clean(got)&&!has(got,id)&&has(got,"code=00 HTTP/1.1"));
        got=wire(port,L"POST",L"/public/gate/e/reverseLookup",friends);
        field("named_no_friends",has(got,"Content-Length: "+std::to_string(friends.size())+"\r\n")&&has(got,"\"p\":\"steam\", \"bs\":[\"00000000000000000\", \"00000000000000000\", \"00000000000000000\"]}\"}")&&!has(got,"7656"));
        got=wire(port,L"POST",L"/public/gate/e/lookup",friends);field("other_calls_untouched",has(got,friends));
    }
    // A friend's server without player keys: the player and his friends there are found by Steam account, as before.
    auto got=wire(port,L"GET",L"/w1"+ask,"");field("account_no_ticket",clean(got)&&has(got,"code=140000000000000000000000"+id+" HTTP/1.1"));
    got=wire(port,L"POST",L"/w1/gate/e/reverseLookup",friends);field("account_friends",has(got,friends));
    if(env(L"COOP_GAME_SERVICE")==L"1") {   // the game's own service: only a handle, nothing is sent; it would carry the whole ticket, as the game made it
        HINTERNET session=WinHttpOpen(L"coop-net-probe",WINHTTP_ACCESS_TYPE_NO_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0),connection=WinHttpConnect(session,L"prod-pc-15.wws-gs2.com",443,0);
        HINTERNET request=WinHttpOpenRequest(connection,L"GET",ask.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE);
        wchar_t url[2048]{};DWORD size=sizeof url;const bool read=request&&WinHttpQueryOption(request,WINHTTP_OPTION_URL,url,&size);
        field("own_service_whole_ticket",read&&std::wstring(url).find(ask)!=std::wstring::npos);
        if(request) WinHttpCloseHandle(request);
        WinHttpCloseHandle(connection);WinHttpCloseHandle(session);
    }
    closesocket(stand_in);std::printf("%s,\"ok\":%s}\n",out.c_str(),ok?"true":"false");return ok?0:5;
}
int wmain(int argc,wchar_t** argv) {
    if(argc!=2&&argc!=3) return 2;
    if(!LoadLibraryW(argv[1])) return 3;
    WSADATA w;if(WSAStartup(MAKEWORD(2,2),&w)) return 4;
    if(argc==3&&std::wstring(argv[2])==L"steam") return steam();
    if(auto how=env(L"COOP_GAME_SERVICE");!how.empty()) return service(how,argc==3?argv[2]:nullptr);
    bool enforce=env(L"COOP_NETWORK_POLICY")!=L"log-only";
    bool ok=true;
    auto check=[&](bool c){ok=ok&&c;return c;};
    std::string out="{";
    auto field=[&](const char* k,long long v){char b[96];snprintf(b,sizeof b,"%s\"%s\":%lld",out.size()>1?",":"",k,v);out+=b;};

    // 1. Loopback TCP must work in every mode (two game copies on one PC talk this way).
    SOCKET listener=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);auto any=v4("127.0.0.1",0);int alen=sizeof any;
    bind(listener,(sockaddr*)&any,sizeof any);listen(listener,1);getsockname(listener,(sockaddr*)&any,&alen);
    SOCKET client=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);
    int loop=connect(client,(sockaddr*)&any,sizeof any);int loop_error=loop?WSAGetLastError():0;
    field("loopback_connect_error",loop_error);check(loop==0);
    closesocket(client);closesocket(listener);

    // 2. UDP to an external address: refused under enforce, passed and logged under log-only.
    SOCKET udp=socket(AF_INET,SOCK_DGRAM,IPPROTO_UDP);auto testnet=v4("192.0.2.1",9);
    int sent=sendto(udp,"x",1,0,(sockaddr*)&testnet,sizeof testnet);int send_error=sent<0?WSAGetLastError():0;
    field("external_sendto_error",send_error);check(enforce?send_error==WSAEACCES:sent==1);

    // 3. Resolving localhost always works.
    addrinfo* r=nullptr;int local_lookup=getaddrinfo("localhost","9",nullptr,&r);if(r) freeaddrinfo(r);
    field("localhost_lookup_error",local_lookup);check(local_lookup==0);

    // 4. WinHTTP connection handle to an external host (creating it sends nothing in either mode).
    HINTERNET session=WinHttpOpen(L"coop-net-probe",WINHTTP_ACCESS_TYPE_NO_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);
    HINTERNET connection=session?WinHttpConnect(session,L"example.invalid",443,0):nullptr;
    DWORD http_error=connection?0:GetLastError();
    field("winhttp_session",session!=nullptr);field("winhttp_connect_error",(long long)http_error);
    check(session!=nullptr && (enforce?(connection==nullptr && http_error==ERROR_WINHTTP_CANNOT_CONNECT):connection!=nullptr));
    if(connection) WinHttpCloseHandle(connection);
    if(session) WinHttpCloseHandle(session);

    if(!enforce) {
        // 4b. Log-only: a non-blocking TCP connect to TEST-NET-1. Without any block it stays pending (nothing answers);
        // an outbound firewall block refuses it at once (WSAEACCES). Separates "sent" from "blocked" where UDP cannot:
        // Windows may drop a blocked datagram silently while sendto reports success.
        SOCKET tcp=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);u_long nb=1;ioctlsocket(tcp,FIONBIO,&nb);
        int c=connect(tcp,(sockaddr*)&testnet,sizeof testnet);int first=c?WSAGetLastError():0,final=first;
        if(first==WSAEWOULDBLOCK) {
            fd_set w,e;FD_ZERO(&w);FD_ZERO(&e);FD_SET(tcp,&w);FD_SET(tcp,&e);timeval t{1,0};
            int n=select(0,nullptr,&w,&e,&t);
            if(n==0) final=WSAETIMEDOUT;
            else if(FD_ISSET(tcp,&e)) {int err=0,len=sizeof err;getsockopt(tcp,SOL_SOCKET,SO_ERROR,(char*)&err,&len);final=err;}
            else final=0;
        }
        field("external_tcp_first_error",first);field("external_tcp_error",final);
        closesocket(tcp);
    }
    if(enforce) {
        // 5. External name lookups fail as on an offline PC, before any DNS query.
        r=nullptr;int ext_lookup=getaddrinfo("example.invalid","443",nullptr,&r);if(r) freeaddrinfo(r);
        field("external_lookup_error",ext_lookup);check(ext_lookup==WSAHOST_NOT_FOUND);
        hostent* h=gethostbyname("example.invalid");int hb_error=h?0:WSAGetLastError();
        field("gethostbyname_error",hb_error);check(!h && hb_error==WSAHOST_NOT_FOUND);
        // 6. ConnectEx (an extension pointer from WSAIoctl, not an import) is wrapped too.
        SOCKET tcp=socket(AF_INET,SOCK_STREAM,IPPROTO_TCP);auto bound=v4("0.0.0.0",0);bind(tcp,(sockaddr*)&bound,sizeof bound);
        GUID id=WSAID_CONNECTEX;LPFN_CONNECTEX connect_ex=nullptr;DWORD bytes=0;
        int ioctl=WSAIoctl(tcp,SIO_GET_EXTENSION_FUNCTION_POINTER,&id,sizeof id,&connect_ex,sizeof connect_ex,&bytes,nullptr,nullptr);
        OVERLAPPED o{};BOOL cx=ioctl==0&&connect_ex?connect_ex(tcp,(sockaddr*)&testnet,sizeof testnet,nullptr,0,nullptr,&o):TRUE;
        int cx_error=cx?0:WSAGetLastError();
        field("connectex_ioctl",ioctl);field("connectex_error",cx_error);check(ioctl==0 && !cx && cx_error==WSAEACCES);
        closesocket(tcp);
        // 7. A pointer resolved at run time (GetProcAddress) is the filtered one.
        using SendTo=int(WSAAPI*)(SOCKET,const char*,int,int,const sockaddr*,int);
        auto dynamic=(SendTo)GetProcAddress(GetModuleHandleW(L"ws2_32.dll"),"sendto");
        int dsent=dynamic?dynamic(udp,"x",1,0,(sockaddr*)&testnet,sizeof testnet):0;int d_error=dsent<0?WSAGetLastError():0;
        field("dynamic_sendto_error",d_error);check(dynamic && d_error==WSAEACCES);
    }
    closesocket(udp);
    out+=std::string(",\"mode\":\"")+(enforce?"enforce":"log-only")+"\",\"ok\":"+(ok?"true":"false")+"}";
    std::printf("%s\n",out.c_str());
    return ok?0:5;
}
