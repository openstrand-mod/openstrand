#pragma once
// The Windows side of the Public servers list (publiclist.h): one GET of the directory's list with WinHTTP (http or
// https, no redirects, cookies or credentials, nothing about the player sent) and the pings on a few threads at once.
// Compiled with the launcher and not run by an automated test; the portable core is.
#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>
#include "publiclist.h"
#include "swallow.h"
#include "update_win.h"
#include <atomic>
#include <vector>

namespace launcher::publiclist {
inline bool winhttpGet(const std::string& url,size_t maxBytes,int& status,std::string& body) {
    auto wide=[](const std::string& s){std::wstring w(s.size(),L'\0');for(size_t i=0;i<s.size();++i)w[i]=wchar_t(static_cast<unsigned char>(s[i]));return w;};   // addresses are ASCII (directoryAddress)
    auto wurl=wide(url);
    URL_COMPONENTSW parts{};parts.dwStructSize=sizeof(parts);parts.dwSchemeLength=parts.dwHostNameLength=parts.dwUrlPathLength=parts.dwExtraInfoLength=DWORD(-1);
    if(!WinHttpCrackUrl(wurl.c_str(),DWORD(wurl.size()),0,&parts)||(parts.nScheme!=INTERNET_SCHEME_HTTPS&&parts.nScheme!=INTERNET_SCHEME_HTTP))return false;
    std::wstring host(parts.lpszHostName,parts.dwHostNameLength),path(parts.lpszUrlPath,parts.dwUrlPathLength+parts.dwExtraInfoLength);
    HINTERNET session=WinHttpOpen(L"OpenStrand-launcher",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);
    if(!session)return false;
    bool ok=false;HINTERNET connection=nullptr,request=nullptr;
    do {
        WinHttpSetTimeouts(session,5000,5000,8000,10000);
        connection=WinHttpConnect(session,host.c_str(),parts.nPort,0);if(!connection)break;
        request=WinHttpOpenRequest(connection,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,parts.nScheme==INTERNET_SCHEME_HTTPS?WINHTTP_FLAG_SECURE:0);if(!request)break;
        DWORD flags=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;WinHttpSetOption(request,WINHTTP_OPTION_DISABLE_FEATURE,&flags,sizeof(flags));
        DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER;WinHttpSetOption(request,WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof(redirect));   // the directory has no redirects
        if(!WinHttpSendRequest(request,L"Accept: application/json\r\n",DWORD(-1),WINHTTP_NO_REQUEST_DATA,0,0,0)||!WinHttpReceiveResponse(request,nullptr))break;
        DWORD code=0,size=sizeof(code);
        if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&code,&size,WINHTTP_NO_HEADER_INDEX))break;
        status=int(code);body.clear();ok=true;
        for(;;) {
            if(update::stopFetching){ok=false;break;}
            DWORD have=0;if(!WinHttpQueryDataAvailable(request,&have)){ok=false;break;}
            if(!have)break;
            if(body.size()+have>maxBytes){ok=false;break;}   // more than the list may be is a failure, not a truncation
            size_t at=body.size();body.resize(at+have);DWORD got=0;
            if(!WinHttpReadData(request,&body[at],have,&got)){ok=false;break;}
            body.resize(at+got);
        }
    }while(false);
    if(!ok)body.clear();
    if(request)WinHttpCloseHandle(request);
    if(connection)WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);
    return ok;
}

inline int64_t nowMs() {return int64_t(GetTickCount64());}

// Ping the first MaxPinged servers on `workers` threads (each server is asked once, by one thread), and drop the rest;
// returns how many were dropped. Called from the list's background job; returns when every ping is done.
inline size_t pingParallel(std::vector<Server>& servers,const Probe& probe,unsigned workers=8) {
    size_t dropped=0;
    if(servers.size()>MaxPinged){dropped=servers.size()-MaxPinged;servers.resize(MaxPinged);}
    struct Shared {std::vector<Server>* servers;const Probe* probe;std::atomic<size_t> next{0};} shared{&servers,&probe};
    std::vector<HANDLE> threads;
    for(unsigned i=0;i<workers&&i<servers.size();++i) {
        HANDLE t=CreateThread(nullptr,0,[](void* p)->DWORD{
            auto& s=*static_cast<Shared*>(p);
            for(;;){size_t i=s.next++;if(i>=s.servers->size()||update::stopFetching)break;try{ping((*s.servers)[i],*s.probe,nowMs);}catch(const std::exception& e){logSwallow("public servers: pinging one server",e);}catch(...){logSwallow("public servers: pinging one server",std::string("unknown error"));}}
            return 0;},&shared,0,nullptr);
        if(t)threads.push_back(t);
    }
    if(threads.empty())for(auto& s:servers)ping(s,probe,nowMs);   // no thread could start: one after another
    for(auto t:threads){WaitForSingleObject(t,INFINITE);CloseHandle(t);}
    return dropped;
}
}
