#pragma once
// HTTP/1.1 framing for every tree: the server's and the directory's request heads, and the answers the launcher, the
// mod, a linked server and the directory client read. One strict parser (no sockets here; http_client.h sends):
// - a head is at most `maxHead` bytes and ends with an empty line;
// - every header line is NAME ":" VALUE with a token name (letters, digits and !#$%&'*+-.^_`|~); a line without a colon,
//   a name with a space (or a folded line) and a name given twice refuse the message;
// - names are kept lower-case, values without the spaces and tabs around them;
// - Transfer-Encoding refuses the message (only Content-Length framing is spoken);
// - Content-Length is 1 to 9 digits and nothing else ("+5", "5abc", " 5x" refuse), at most the caller's cap.
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>
namespace common::http {
using Headers=std::map<std::string,std::string>;   // lower-case names
constexpr size_t MaxHeadBytes=16*1024;
inline bool tokenChar(unsigned char c){
    if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9'))return true;
    for(const char* t="!#$%&'*+-.^_`|~";*t;++t)if(c==static_cast<unsigned char>(*t))return true;
    return false;}
// The header lines of a head (the text after its first line, up to the empty line, without it).
inline bool parseHeaders(const std::string& lines,Headers& out){
    out.clear();
    for(size_t at=0;at<lines.size();){
        size_t end=lines.find('\n',at);if(end==std::string::npos)end=lines.size();
        std::string row=lines.substr(at,end-at);at=end+1;
        if(!row.empty()&&row.back()=='\r')row.pop_back();
        if(row.empty())continue;
        const auto colon=row.find(':');
#ifndef MUTANT_HTTP_LOOSE_LINE
        if(colon==std::string::npos||colon==0)return false;
        for(size_t i=0;i<colon;++i)if(!tokenChar(static_cast<unsigned char>(row[i])))return false;
#else
        if(colon==std::string::npos)continue;
#endif
        std::string name=row.substr(0,colon),value=row.substr(colon+1);
        for(auto& c:name)c=char((c>='A'&&c<='Z')?c-'A'+'a':c);
        size_t b=0,e=value.size();
        while(b<e&&(value[b]==' '||value[b]=='\t'))++b;
        while(e>b&&(value[e-1]==' '||value[e-1]=='\t'))--e;
        value=value.substr(b,e-b);
#ifndef MUTANT_HTTP_DUPLICATE
        if(!out.emplace(std::move(name),std::move(value)).second)return false;
#else
        out[name]=value;
#endif
    }
    return true;}
// The body's length a head names: Ok with `length` (0 without the header), Bad when the framing cannot be trusted,
// TooLarge when it is over `cap`.
enum class Length {Ok,Bad,TooLarge};
inline Length bodyLength(const Headers& h,size_t cap,size_t& length){
    length=0;
    if(h.count("transfer-encoding"))return Length::Bad;
    const auto it=h.find("content-length");if(it==h.end())return Length::Ok;
    const auto& v=it->second;
#ifndef MUTANT_HTTP_LENGTH_DIGITS
    if(v.empty()||v.size()>9||v.find_first_not_of("0123456789")!=std::string::npos)return Length::Bad;
#else
    if(v.empty()||v.size()>9)return Length::Bad;
    try{(void)std::stoul(v);}catch(...){return Length::Bad;}
#endif
    length=size_t(std::stoul(v));
    return length>cap?Length::TooLarge:Length::Ok;}
// The head of a request: METHOD SP TARGET SP HTTP/1.x, then its headers. `head` is the text before the empty line.
struct RequestHead {std::string method,target,version;Headers headers;};
inline bool parseRequestHead(const std::string& head,RequestHead& out){
    const auto eol=head.find('\n');
    std::string first=head.substr(0,eol);if(!first.empty()&&first.back()=='\r')first.pop_back();
    const auto a=first.find(' '),b=a==std::string::npos?a:first.find(' ',a+1);
    if(a==std::string::npos||b==std::string::npos||a==0||b==a+1||first.find(' ',b+1)!=std::string::npos)return false;
    out.method=first.substr(0,a);out.target=first.substr(a+1,b-a-1);out.version=first.substr(b+1);
    for(char c:out.method)if(!tokenChar(static_cast<unsigned char>(c)))return false;
    for(unsigned char c:out.target)if(c<=0x20||c==0x7f)return false;
    if(out.version!="HTTP/1.1"&&out.version!="HTTP/1.0")return false;
    return parseHeaders(eol==std::string::npos?std::string():head.substr(eol+1),out.headers);}
// A whole answer as read from a connection: status line HTTP/1.x and three digits, the strict headers, a
// Content-Length (required), and exactly that many bytes after the head (no more, no less).
struct Response {int status=0;std::string body;Headers headers;};
inline bool parseResponse(const std::string& raw,size_t maxBody,Response& out,size_t maxHead=MaxHeadBytes){
    const auto end=raw.find("\r\n\r\n");
    if(end==std::string::npos||end>maxHead)return false;
    if(raw.size()<12||(raw.compare(0,9,"HTTP/1.1 ")!=0&&raw.compare(0,9,"HTTP/1.0 ")!=0))return false;
    int status=0;for(size_t i=9;i<12;++i){if(raw[i]<'0'||raw[i]>'9')return false;status=status*10+(raw[i]-'0');}
    if(status<100||(raw.size()>12&&raw[12]!=' '&&raw[12]!='\r'))return false;
    const auto eol=raw.find("\r\n");
    Headers h;if(!parseHeaders(raw.substr(eol+2,end>eol+2?end-eol-2:0),h))return false;
    size_t length=0;
    if(bodyLength(h,maxBody,length)!=Length::Ok||!h.count("content-length"))return false;
    if(raw.size()-end-4!=length)return false;
    out.status=status;out.body=raw.substr(end+4);out.headers=std::move(h);return true;}
// How many bytes of `raw` the answer takes once its head is complete (head, empty line, body), or 0 while the head is
// not complete yet; SIZE_MAX when the head can already be refused.
inline size_t responseSize(const std::string& raw,size_t maxBody,size_t maxHead=MaxHeadBytes){
    const auto end=raw.find("\r\n\r\n");
    if(end==std::string::npos)return raw.size()>maxHead?SIZE_MAX:0;
    if(end>maxHead)return SIZE_MAX;
    const auto eol=raw.find("\r\n");
    Headers h;if(!parseHeaders(raw.substr(eol+2,end>eol+2?end-eol-2:0),h))return SIZE_MAX;
    size_t length=0;if(bodyLength(h,maxBody,length)!=Length::Ok||!h.count("content-length"))return SIZE_MAX;
    return end+4+length;}
// A request's text: request line, Host, the caller's headers, Content-Type and Content-Length when there is a body
// (or when `alwaysLength`), Connection: close.
inline std::string requestText(const std::string& method,const std::string& target,const std::string& host,
                               const std::vector<std::pair<std::string,std::string>>& headers,const std::string& body,
                               bool alwaysLength=true,const char* contentType="application/json"){
    std::string out=method+" "+target+" HTTP/1.1\r\nHost: "+host+"\r\n";
    for(auto& h:headers)out+=h.first+": "+h.second+"\r\n";
    if(alwaysLength||!body.empty())out+=std::string("Content-Type: ")+contentType+"\r\nContent-Length: "+std::to_string(body.size())+"\r\n";
    return out+"Connection: close\r\n\r\n"+body;}
// An answer's text: status line, Content-Type, the caller's headers (each "Name: value\r\n"), Content-Length, and
// Connection: close when the connection ends after it.
inline const char* reason(int status){
    return status==200?"OK":status==400?"Bad Request":status==401?"Unauthorized":status==403?"Forbidden":status==404?"Not Found":
           status==413?"Payload Too Large":status==429?"Too Many Requests":status==503?"Service Unavailable":"Error";}
inline std::string responseText(int status,const std::string& type,const std::string& headers,const std::string& body,bool close){
    return "HTTP/1.1 "+std::to_string(status)+" "+reason(status)+"\r\nContent-Type: "+type+"\r\n"+headers+"Content-Length: "
           +std::to_string(body.size())+"\r\n"+(close?"Connection: close\r\n":"")+"\r\n"+body;}
inline std::string hostText(uint32_t ip,unsigned port){
    return std::to_string(ip>>24)+"."+std::to_string((ip>>16)&255)+"."+std::to_string((ip>>8)&255)+"."+std::to_string(ip&255)+":"+std::to_string(port);}
}
