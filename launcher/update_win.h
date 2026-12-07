#pragma once
// The Windows side of the update check (update.h): one HTTPS GET with WinHTTP, and a background job so the window
// never waits for the network. Only update.h's Fetch is used for requests; this file adds nothing to them (no cookies,
// no credentials, no version in the User-Agent).
#include <winsock2.h>
#include <windows.h>
#include <winhttp.h>
#include "update.h"
#include "swallow.h"
#include <atomic>
#include <functional>
#include <memory>

namespace launcher::update {
inline std::atomic<bool> stopFetching{false};   // set when the launcher closes, so a download does not hold it up

inline bool winhttpFetch(const std::string& url,size_t maxBytes,int& status,std::string& body) {
    auto wide=[](const std::string& s){std::wstring w(s.size(),L'\0');for(size_t i=0;i<s.size();++i)w[i]=wchar_t(static_cast<unsigned char>(s[i]));return w;};   // addresses are ASCII (allowedUrl)
    auto wurl=wide(url);
    URL_COMPONENTSW parts{};parts.dwStructSize=sizeof(parts);parts.dwSchemeLength=parts.dwHostNameLength=parts.dwUrlPathLength=parts.dwExtraInfoLength=DWORD(-1);
    if(!WinHttpCrackUrl(wurl.c_str(),DWORD(wurl.size()),0,&parts)||parts.nScheme!=INTERNET_SCHEME_HTTPS)return false;
    std::wstring host(parts.lpszHostName,parts.dwHostNameLength),path(parts.lpszUrlPath,parts.dwUrlPathLength+parts.dwExtraInfoLength);
    HINTERNET session=WinHttpOpen(L"OpenStrand-launcher",WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0);
    if(!session)return false;
    bool ok=false;HINTERNET connection=nullptr,request=nullptr;
    do {
        WinHttpSetTimeouts(session,5000,5000,15000,20000);
        connection=WinHttpConnect(session,host.c_str(),parts.nPort,0);if(!connection)break;
        request=WinHttpOpenRequest(connection,L"GET",path.c_str(),nullptr,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE);if(!request)break;
        DWORD flags=WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;WinHttpSetOption(request,WINHTTP_OPTION_DISABLE_FEATURE,&flags,sizeof(flags));
        // A redirect (GitHub sends assets to its download host) may go from https to https only: the default policy.
        const wchar_t* headers=L"Accept: application/vnd.github+json, application/octet-stream\r\n";
        if(!WinHttpSendRequest(request,headers,DWORD(-1),WINHTTP_NO_REQUEST_DATA,0,0,0)||!WinHttpReceiveResponse(request,nullptr))break;
        DWORD code=0,size=sizeof(code);
        if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,WINHTTP_HEADER_NAME_BY_INDEX,&code,&size,WINHTTP_NO_HEADER_INDEX))break;
        status=int(code);body.clear();ok=true;
        for(;;) {
            if(stopFetching){ok=false;break;}
            DWORD have=0;if(!WinHttpQueryDataAvailable(request,&have)){ok=false;break;}
            if(!have)break;
            if(body.size()+have>maxBytes){ok=false;break;}   // more than the caller allows is a failure, not a truncation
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

// One background job at a time (a Win32 thread: the MinGW runtime here has no std::thread). The window polls
// finished() on its timer and then calls collect().
class Job {
    HANDLE thread=nullptr;
    std::atomic<bool> done{false},running{false};
    struct Work {Job* job;std::function<void()> body;};
public:
    bool busy() const {return running;}
    bool finished() const {return running&&done;}
    void start(std::function<void()> body) {
        if(running)return;
        done=false;running=true;
        auto work=new Work{this,std::move(body)};
        thread=CreateThread(nullptr,0,[](void* p)->DWORD{std::unique_ptr<Work> w(static_cast<Work*>(p));try{w->body();}catch(const std::exception& e){logSwallow("background job",e);}catch(...){logSwallow("background job",std::string("unknown error"));}w->job->done=true;return 0;},work,0,nullptr);
        if(!thread){delete work;running=false;}
    }
    void collect() {if(thread){WaitForSingleObject(thread,INFINITE);CloseHandle(thread);thread=nullptr;}running=false;done=false;}
    ~Job() {stopFetching=true;if(thread){WaitForSingleObject(thread,INFINITE);CloseHandle(thread);}}
};
}
