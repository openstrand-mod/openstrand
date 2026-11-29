#include "portmap.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace launcher::portmap {
namespace {
void put16(std::string& s,unsigned v){s+=char(v>>8);s+=char(v&255);}
void put32(std::string& s,uint32_t v){for(int i=24;i>=0;i-=8)s+=char((v>>i)&255);}
unsigned get16(const std::string& s,size_t i){return (unsigned(uint8_t(s[i]))<<8)|uint8_t(s[i+1]);}
uint32_t get32(const std::string& s,size_t i){return (uint32_t(get16(s,i))<<16)|get16(s,i+2);}
bool digitsOnly(const std::string& s,size_t max){return !s.empty()&&s.size()<=max&&std::all_of(s.begin(),s.end(),[](char c){return c>='0'&&c<='9';});}
std::string lower(std::string s){for(auto& c:s)c=char(std::tolower(static_cast<unsigned char>(c)));return s;}
std::string hex(const uint8_t* b,size_t n){std::string s;for(size_t i=0;i<n;++i){s+="0123456789abcdef"[b[i]>>4];s+="0123456789abcdef"[b[i]&15];}return s;}
bool unhex(const std::string& s,uint8_t* out,size_t n){
    if(s.size()!=2*n)return false;
    for(size_t i=0;i<s.size();++i){auto c=s[i];int v=c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;if(v<0)return false;if(i%2==0)out[i/2]=uint8_t(v<<4);else out[i/2]|=uint8_t(v);}
    return true;
}
std::string trim(const std::string& s){auto a=s.find_first_not_of(" \t\r\n");if(a==std::string::npos)return {};return s.substr(a,s.find_last_not_of(" \t\r\n")-a+1);}

// ---- A very small XML reader: enough for a device description and a SOAP answer. Prefixes are ignored; a tag does not
// nest inside a tag of its own name.
struct Tag {size_t open=0,from=0,to=0,end=0;};   // '<' of the opening tag, start and end of its text, after the closing tag
bool tagName(const std::string& x,size_t lt,std::string& name,size_t& gt,bool& closing,bool& selfClosed) {
    if(lt+1>=x.size())return false;
    size_t i=lt+1;closing=x[i]=='/';if(closing)++i;
    size_t start=i;while(i<x.size()&&x[i]!='>'&&x[i]!=' '&&x[i]!='\t'&&x[i]!='\r'&&x[i]!='\n'&&x[i]!='/')++i;
    name=x.substr(start,i-start);auto colon=name.find(':');if(colon!=std::string::npos)name=name.substr(colon+1);
    gt=x.find('>',i);if(gt==std::string::npos)return false;
    selfClosed=gt>0&&x[gt-1]=='/';
    return !name.empty()&&name[0]!='?'&&name[0]!='!';
}
std::optional<Tag> findTag(const std::string& x,const std::string& name,size_t from) {
    for(size_t lt=x.find('<',from);lt!=std::string::npos;lt=x.find('<',lt+1)) {
        std::string n;size_t gt;bool closing,self;
        if(!tagName(x,lt,n,gt,closing,self)||closing||n!=name||self)continue;
        for(size_t c=x.find('<',gt);c!=std::string::npos;c=x.find('<',c+1)) {
            std::string m;size_t g2;bool cl,sf;
            if(tagName(x,c,m,g2,cl,sf)&&cl&&m==name)return Tag{lt,gt+1,c,g2+1};
        }
        return std::nullopt;
    }
    return std::nullopt;
}
std::string unescape(std::string s) {
    static const std::pair<const char*,char> table[]={{"&lt;",'<'},{"&gt;",'>'},{"&quot;",'"'},{"&apos;",'\''},{"&amp;",'&'}};
    for(auto& [from,to]:table)for(size_t at=0;(at=s.find(from,at))!=std::string::npos;++at)s.replace(at,std::strlen(from),1,to);
    return s;
}
std::string escape(const std::string& s) {
    std::string o;
    for(char c:s) {
#ifndef MUTANT_PORTMAP_SOAP_ESCAPE
        if(c=='&')o+="&amp;";else if(c=='<')o+="&lt;";else if(c=='>')o+="&gt;";else if(c=='"')o+="&quot;";else
#endif
        o+=c;
    }
    return o;
}
std::string textOf(const std::string& x,const std::string& name){auto t=findTag(x,name,0);return t?trim(unescape(x.substr(t->from,t->to-t->from))):std::string();}
}

// ---- Addresses
std::string ipText(uint32_t ip){char b[20];std::snprintf(b,sizeof(b),"%u.%u.%u.%u",unsigned(ip>>24),unsigned((ip>>16)&255),unsigned((ip>>8)&255),unsigned(ip&255));return b;}
std::optional<uint32_t> parseIp(const std::string& s) {
    uint32_t ip=0;size_t at=0;
    for(int part=0;part<4;++part) {
        size_t end=part<3?s.find('.',at):s.size();
        if(end==std::string::npos)return std::nullopt;
        auto piece=s.substr(at,end-at);if(!digitsOnly(piece,3)||(piece.size()>1&&piece[0]=='0'))return std::nullopt;
        unsigned v=unsigned(std::stoul(piece));if(v>255)return std::nullopt;
        ip=(ip<<8)|v;at=end+1;
    }
    return ip;
}
bool homeAddress(uint32_t ip) {
    return (ip>>24)==10||(ip>>20)==0xAC1||(ip>>16)==0xC0A8||(ip>>16)==0xA9FE;
}
bool publicAddress(uint32_t ip) {
    if(!ip||(ip>>24)==0||(ip>>24)==127||(ip>>24)>=224||homeAddress(ip))return false;
#ifndef MUTANT_PORTMAP_CGNAT_PUBLIC
    if((ip>>22)==(0x64400000u>>22))return false;   // 100.64.0.0/10: the provider's shared address space
#endif
    return true;
}

// ---- SSDP and HTTP
std::string ssdpSearch(const std::string& target) {
    return "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: "+target+"\r\n\r\n";
}
std::optional<Url> parseUrl(const std::string& text) {
    static const std::string scheme="http://";
    if(text.compare(0,scheme.size(),scheme)!=0)return std::nullopt;
    auto rest=text.substr(scheme.size());auto slash=rest.find('/');
    auto authority=rest.substr(0,slash);Url u;u.path=slash==std::string::npos?"/":rest.substr(slash);
    if(u.path.find_first_of(" \r\n\t")!=std::string::npos||u.path.size()>512)return std::nullopt;
    auto colon=authority.find(':');
    auto ip=parseIp(authority.substr(0,colon));if(!ip)return std::nullopt;u.ip=*ip;
    if(colon!=std::string::npos){auto p=authority.substr(colon+1);if(!digitsOnly(p,5)||std::stoul(p)<1||std::stoul(p)>65535)return std::nullopt;u.port=unsigned(std::stoul(p));}
    return u;
}
std::string urlText(const Url& u){return "http://"+ipText(u.ip)+":"+std::to_string(u.port)+u.path;}
std::optional<SsdpReply> parseSsdp(uint32_t from,const std::string& d) {
    if(d.size()>4096||d.compare(0,9,"HTTP/1.1 ")!=0||d.compare(9,3,"200")!=0)return std::nullopt;
    size_t at=0;
    while(at<d.size()) {
        auto eol=d.find("\r\n",at);if(eol==std::string::npos)eol=d.size();
        auto line=d.substr(at,eol-at);at=eol+2;
        auto colon=line.find(':');if(colon==std::string::npos||lower(line.substr(0,colon))!="location")continue;
        auto url=parseUrl(trim(line.substr(colon+1)));if(!url)return std::nullopt;
#ifndef MUTANT_PORTMAP_SSDP_SPOOF
        if(url->ip!=from)return std::nullopt;                  // a description must be on the router that answered
        if(!homeAddress(from))return std::nullopt;
#endif
        return SsdpReply{from,urlText(*url)};
    }
    return std::nullopt;
}
std::string httpGet(const Url& u){return "GET "+u.path+" HTTP/1.1\r\nHost: "+ipText(u.ip)+":"+std::to_string(u.port)+"\r\nUser-Agent: OpenStrand\r\nConnection: close\r\n\r\n";}
std::optional<HttpReply> parseHttp(const std::string& raw) {
    if(raw.size()>MaxHttpBytes||raw.compare(0,5,"HTTP/")!=0)return std::nullopt;
    auto split=raw.find("\r\n\r\n");if(split==std::string::npos)return std::nullopt;
    auto space=raw.find(' ');if(space==std::string::npos||space+4>raw.size()||!digitsOnly(raw.substr(space+1,3),3))return std::nullopt;
    HttpReply r;r.status=std::stoi(raw.substr(space+1,3));
    auto head=lower(raw.substr(0,split));auto body=raw.substr(split+4);
    if(head.find("transfer-encoding: chunked")!=std::string::npos) {
        size_t at=0;
        for(;;) {
            auto eol=body.find("\r\n",at);if(eol==std::string::npos)return std::nullopt;
            auto sizeText=body.substr(at,eol-at);auto semi=sizeText.find(';');if(semi!=std::string::npos)sizeText.resize(semi);
            if(sizeText.empty()||sizeText.size()>6||sizeText.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)return std::nullopt;
            size_t n=std::stoul(sizeText,nullptr,16);at=eol+2;
            if(!n)break;
            if(at+n>body.size())return std::nullopt;
            r.body+=body.substr(at,n);at+=n+2;
        }
    } else {
        auto cl=head.find("\r\ncontent-length:");
        if(cl!=std::string::npos){auto eol=head.find("\r\n",cl+2);auto v=trim(head.substr(cl+17,eol==std::string::npos?std::string::npos:eol-cl-17));if(digitsOnly(v,9)&&std::stoul(v)<=body.size())body.resize(std::stoul(v));}
        r.body=body;
    }
    return r;
}

// ---- UPnP IGD
std::optional<Service> parseDescription(const std::string& xml,const Url& location) {
    if(xml.size()>MaxHttpBytes)return std::nullopt;
    auto base=textOf(xml,"URLBase");
    Url root=location;
    if(!base.empty()){auto b=parseUrl(base);if(b&&b->ip==location.ip)root=*b;}
    std::optional<Service> best;int bestRank=0;
    for(size_t at=0;;) {
        auto t=findTag(xml,"service",at);if(!t)break;at=t->end;
        auto inner=xml.substr(t->from,t->to-t->from);
        auto type=textOf(inner,"serviceType"),control=textOf(inner,"controlURL");
        int rank=type.find(":WANIPConnection:")!=std::string::npos?2:type.find(":WANPPPConnection:")!=std::string::npos?1:0;
        if(!rank||control.empty()||rank<=bestRank||type.size()>128||type.find_first_of("\"<>& \r\n")!=std::string::npos)continue;
        Url u;
        if(control.compare(0,7,"http://")==0) {
            auto parsed=parseUrl(control);
#ifndef MUTANT_PORTMAP_CONTROL_HOST
            if(!parsed||parsed->ip!=location.ip)continue;       // the router itself, never another host
#else
            if(!parsed)continue;
#endif
            u=*parsed;
        } else {
            u=root;
            if(control[0]=='/')u.path=control;
            else{auto dir=root.path.substr(0,root.path.rfind('/')+1);u.path=dir+control;}
        }
        if(u.path.find_first_of(" \r\n\t")!=std::string::npos)continue;
        best=Service{type,u};bestRank=rank;
    }
    return best;
}
std::string soapRequest(const Service& s,const std::string& action,const Args& args) {
    std::string body="<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:"+action+" xmlns:u=\""+s.type+"\">";
    for(auto& [k,v]:args)body+="<"+k+">"+escape(v)+"</"+k+">";
    body+="</u:"+action+"></s:Body></s:Envelope>";
    return "POST "+s.control.path+" HTTP/1.1\r\nHost: "+ipText(s.control.ip)+":"+std::to_string(s.control.port)+"\r\nUser-Agent: OpenStrand\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \""+s.type+"#"+action+"\"\r\nContent-Length: "+std::to_string(body.size())+"\r\nConnection: close\r\n\r\n"+body;
}
SoapReply parseSoap(const HttpReply& h) {
    SoapReply r;
    // Every leaf element: <Name>text</Name>.
    const auto& x=h.body;
    for(size_t lt=x.find('<');lt!=std::string::npos;lt=x.find('<',lt+1)) {
        std::string n;size_t gt;bool closing,self;
        if(!tagName(x,lt,n,gt,closing,self)||closing||self)continue;
        auto next=x.find('<',gt+1);if(next==std::string::npos)break;
        std::string m;size_t g2;bool cl,sf;
        if(next>gt+1&&tagName(x,next,m,g2,cl,sf)&&cl&&m==n&&r.values.size()<64)r.values[n]=trim(unescape(x.substr(gt+1,next-gt-1)));
    }
    if(h.status==200){r.ok=r.values.count("faultcode")==0;return r;}
    auto code=r.values.find("errorCode");
    if(code!=r.values.end()&&digitsOnly(code->second,5))r.error=std::stoi(code->second);else r.error=-1;
    return r;
}

// ---- NAT-PMP and PCP
std::string pmpExternalRequest(){return std::string("\0\0",2);}
std::optional<PmpExternal> parsePmpExternal(const std::string& s) {
    if(s.size()!=12||s[0]!=0||uint8_t(s[1])!=128)return std::nullopt;
    return PmpExternal{get16(s,2),get32(s,8)};
}
std::string pmpMapRequest(uint8_t protocol,unsigned internal,unsigned external,unsigned lifetime) {
    std::string s;s+=char(0);s+=char(protocol==Tcp?2:1);put16(s,0);put16(s,internal);put16(s,external);put32(s,lifetime);return s;
}
std::optional<PmpMap> parsePmpMap(const std::string& s) {
    if(s.size()!=16||s[0]!=0)return std::nullopt;
    unsigned op=uint8_t(s[1]);if(op!=129&&op!=130)return std::nullopt;
    PmpMap m;m.protocol=op==130?Tcp:Udp;m.result=get16(s,2);m.internal=get16(s,8);m.external=get16(s,10);m.lifetime=get32(s,12);return m;
}
std::string pcpMapRequest(uint32_t client,const uint8_t nonce[12],uint8_t protocol,unsigned internal,unsigned external,unsigned lifetime) {
    std::string s;s+=char(2);s+=char(1);put16(s,0);put32(s,lifetime);
    s.append(10,'\0');s+=char(0xff);s+=char(0xff);put32(s,client);          // the client's address, IPv4-mapped
    s.append(reinterpret_cast<const char*>(nonce),12);s+=char(protocol);s.append(3,'\0');put16(s,internal);put16(s,external);
    s.append(16,'\0');                                                      // no suggested external address
    return s;
}
std::optional<PcpMap> parsePcpMap(const std::string& s) {
    if(s.size()!=60||uint8_t(s[0])!=2||uint8_t(s[1])!=0x81)return std::nullopt;
    PcpMap m;m.result=uint8_t(s[3]);m.lifetime=get32(s,4);
    std::memcpy(m.nonce,s.data()+24,12);m.protocol=uint8_t(s[36]);m.internal=get16(s,40);m.external=get16(s,42);
    bool mapped=true;for(int i=44;i<54;++i)mapped&=s[size_t(i)]==0;mapped&=uint8_t(s[54])==0xff&&uint8_t(s[55])==0xff;
    m.v4=mapped;m.externalIp=mapped?get32(s,56):0;
    return m;
}

// ---- State file
std::string stateText(const State& s) {
    std::string p;for(auto port:s.ports)p+=(p.empty()?"":",")+std::to_string(port);
    return "openstrand-portmap 1\nmethod="+s.method+"\nrouter="+ipText(s.router)+"\nclient="+ipText(s.client)+"\ncontrol="+s.control+"\ntype="+s.type+"\nports="+p+"\nnonce="+s.nonce+"\npermanent="+(s.permanent?"1":"0")+"\n";
}
bool allowedPorts(const std::vector<unsigned>& ports) {
    if(ports.empty()||ports.size()>LastPort-FirstPort+1)return false;
#ifndef MUTANT_PORTMAP_PORTS
    for(auto p:ports)if(p<FirstPort||p>LastPort)return false;
#endif
    return true;
}
std::optional<State> parseState(const std::string& text) {
    if(text.size()>4096||text.compare(0,21,"openstrand-portmap 1\n")!=0)return std::nullopt;
    std::map<std::string,std::string> v;
    for(size_t at=21;at<text.size();) {
        auto eol=text.find('\n',at);if(eol==std::string::npos)return std::nullopt;
        auto line=text.substr(at,eol-at);at=eol+1;auto eq=line.find('=');if(eq==std::string::npos)return std::nullopt;
        v[line.substr(0,eq)]=line.substr(eq+1);
    }
    State s;s.method=v["method"];
    if(s.method!="PCP"&&s.method!="NAT-PMP"&&s.method!="UPnP")return std::nullopt;
    auto router=parseIp(v["router"]),client=parseIp(v["client"]);
    if(!router||!client||!homeAddress(*router))return std::nullopt;
    s.router=*router;s.client=*client;
    for(size_t at=0;at<=v["ports"].size();) {
        auto comma=v["ports"].find(',',at);auto piece=v["ports"].substr(at,comma==std::string::npos?std::string::npos:comma-at);
        if(!digitsOnly(piece,5))return std::nullopt;
        s.ports.push_back(unsigned(std::stoul(piece)));
        if(comma==std::string::npos)break;
        at=comma+1;
    }
    if(!allowedPorts(s.ports))return std::nullopt;
    if(s.method=="UPnP") {
        auto u=parseUrl(v["control"]);
        if(!u||u->ip!=s.router||v["type"].empty()||v["type"].size()>128||v["type"].find_first_of("\"<>& \r\n")!=std::string::npos)return std::nullopt;
        s.control=v["control"];s.type=v["type"];
    }
    if(s.method=="PCP"){uint8_t b[12];if(!unhex(v["nonce"],b,12))return std::nullopt;s.nonce=v["nonce"];}
    s.permanent=v["permanent"]=="1";
    return s;
}

// ---- Mapping
namespace {
struct Applied {bool ok=false;bool mapped=false;uint32_t external=0;unsigned lease=0;std::string why;bool silent=false;bool permanent=false;};
const uint8_t Protocols[2]={Tcp,Udp};
unsigned lifetimeFor(unsigned lease){
#ifdef MUTANT_PORTMAP_LEASE_PERMANENT
    (void)lease;return 0;
#else
    return lease;
#endif
}
const char* protocolName(uint8_t p){return p==Tcp?"TCP":"UDP";}
bool exchange(Net& n,uint32_t ip,const std::string& request,std::string& reply) {
    static const unsigned waits[]={250,750};
    for(auto ms:waits)if(n.udp(ip,5351,request,reply,ms))return true;
    return false;
}
// -- NAT-PMP
bool pmpMap(Net& n,const State& s,unsigned lease,Applied& a,bool remove) {
    for(auto port:s.ports)for(auto proto:Protocols) {
#ifdef MUTANT_PORTMAP_NO_UDP
        if(proto==Udp)continue;
#endif
        std::string reply;
        if(!exchange(n,s.router,pmpMapRequest(proto,port,remove?0:port,remove?0:lifetimeFor(lease)),reply)){a.why="The router did not answer a NAT-PMP request.";a.silent=true;return false;}
        auto m=parsePmpMap(reply);
        if(!m||m->protocol!=proto||m->internal!=port){a.why="The router's NAT-PMP answer was not understood.";return false;}
        if(remove)continue;
#ifndef MUTANT_PORTMAP_PMP_RESULT
        if(m->result!=0){a.why="The router refused the NAT-PMP mapping (result "+std::to_string(m->result)+").";return false;}
#endif
        a.mapped=true;a.lease=a.lease?std::min(a.lease,m->lifetime):m->lifetime;
#ifndef MUTANT_PORTMAP_EXT_PORT
        if(m->external!=port){a.why="The router gave the "+std::string(protocolName(proto))+" port another number ("+std::to_string(m->external)+"); friends could not use it.";return false;}
#endif
    }
    return true;
}
Applied applyPmp(Net& n,State& s,unsigned lease) {
    Applied a;std::string reply;
    if(!exchange(n,s.router,pmpExternalRequest(),reply)){a.why="The router did not answer a NAT-PMP request.";a.silent=true;return a;}
    auto e=parsePmpExternal(reply);
    if(!e||e->result!=0){a.why="The router does not do NAT-PMP.";return a;}
    a.external=e->ip;
    if(!pmpMap(n,s,lease,a,false)){if(a.mapped){State undo=s;Applied ignore;pmpMap(n,undo,0,ignore,true);}return a;}
    a.ok=true;return a;
}
// -- PCP
Applied applyPcp(Net& n,State& s,unsigned lease,bool remove=false) {
    Applied a;uint8_t nonce[12];unhex(s.nonce,nonce,12);
    for(auto port:s.ports)for(auto proto:Protocols) {
#ifdef MUTANT_PORTMAP_NO_UDP
        if(proto==Udp)continue;
#endif
        std::string reply;
        if(!exchange(n,s.router,pcpMapRequest(s.client,nonce,proto,port,remove?0:port,remove?0:lifetimeFor(lease)),reply)){a.why="The router did not answer a PCP request.";a.silent=true;return a;}
        auto m=parsePcpMap(reply);
        if(!m){a.why="The router does not do PCP.";return a;}
#ifndef MUTANT_PORTMAP_PCP_NONCE
        if(std::memcmp(m->nonce,nonce,12)!=0||m->protocol!=proto||m->internal!=port){a.why="The router's PCP answer was not for this request.";return a;}
#endif
        if(remove)continue;
        if(m->result!=0){a.why="The router refused the PCP mapping (result "+std::to_string(m->result)+").";return a;}
        a.mapped=true;a.lease=a.lease?std::min(a.lease,m->lifetime):m->lifetime;
        if(m->external!=port){a.why="The router gave the "+std::string(protocolName(proto))+" port another number ("+std::to_string(m->external)+"); friends could not use it.";return a;}
        if(m->v4&&m->externalIp)a.external=m->externalIp;
    }
    if(!remove&&a.why.empty())a.ok=true;
    return a;
}
// -- UPnP
SoapReply soapCall(Net& n,const State& s,const std::string& action,const Args& args,bool& answered) {
    auto url=parseUrl(s.control);SoapReply none;answered=false;
    if(!url)return none;
    std::string raw;
    if(!n.http(url->ip,url->port,soapRequest(Service{s.type,*url},action,args),raw,4000))return none;
    auto http=parseHttp(raw);if(!http)return none;
    answered=true;return parseSoap(*http);
}
bool upnpDelete(Net& n,const State& s,unsigned port,uint8_t proto) {
    bool answered;
    auto r=soapCall(n,s,"DeletePortMapping",{{"NewRemoteHost",""},{"NewExternalPort",std::to_string(port)},{"NewProtocol",protocolName(proto)}},answered);
    return r.ok||(answered&&r.error==714);          // 714: there was no such mapping
}
Applied applyUpnp(Net& n,State& s,unsigned lease) {
    Applied a;bool answered=false;
    auto ip=soapCall(n,s,"GetExternalIPAddress",{},answered);
    if(!answered){a.why="The router did not answer.";a.silent=true;return a;}
    if(ip.ok&&ip.values.count("NewExternalIPAddress")){auto e=parseIp(ip.values["NewExternalIPAddress"]);a.external=e?*e:0;}
    std::vector<std::pair<unsigned,uint8_t>> done;
    for(auto port:s.ports)for(auto proto:Protocols) {
#ifdef MUTANT_PORTMAP_NO_UDP
        if(proto==Udp)continue;
#endif
        auto add=[&](unsigned seconds){
            return soapCall(n,s,"AddPortMapping",{{"NewRemoteHost",""},{"NewExternalPort",std::to_string(port)},{"NewProtocol",protocolName(proto)},{"NewInternalPort",std::to_string(port)},
#ifndef MUTANT_PORTMAP_CLIENT_ADDR
                {"NewInternalClient",ipText(s.client)},
#else
                {"NewInternalClient",ipText(s.router)},
#endif
                {"NewEnabled","1"},{"NewPortMappingDescription",Description},{"NewLeaseDuration",std::to_string(seconds)}},answered);};
        auto r=add(s.permanent?0:lifetimeFor(lease));
#ifndef MUTANT_PORTMAP_725_FALLBACK
        if(!r.ok&&answered&&r.error==725){s.permanent=true;a.permanent=true;r=add(0);}   // the router takes only permanent leases
#endif
        if(!r.ok) {
            a.why=!answered?"The router did not answer.":r.error==718?"Another device on your network already uses port "+std::to_string(port)+" on the router.":
                  r.error==724||r.error==716||r.error==402?"The router refused the mapping (error "+std::to_string(r.error)+").":"The router refused the mapping (error "+std::to_string(r.error)+").";
            State undo=s;for(auto& [p,pr]:done)upnpDelete(n,undo,p,pr);
            return a;
        }
        done.push_back({port,proto});
    }
    a.lease=s.permanent?0:lease;a.ok=true;return a;
}
Outcome outcome(const State& s,const Applied& a){Outcome o;o.ok=a.ok;o.state=s;o.external=a.external;o.lease=a.lease;o.why=a.why;return o;}
}

Outcome open(Net& n,const std::vector<unsigned>& ports,unsigned lease,const std::function<void(const State&)>& persist) {
    Outcome failed;
    if(!allowedPorts(ports)){failed.why="Only the group server's own ports can be opened.";return failed;}
    auto gateway=n.gateway();
    std::string pmpWhy,pcpWhy,upnpWhy;bool anyAnswer=false;
    if(gateway&&homeAddress(gateway)) {
        State base;base.router=gateway;base.client=n.localFor(gateway);base.ports=ports;
        if(base.client) {
            State s=base;s.method="PCP";uint8_t nonce[12];n.random(nonce,12);s.nonce=hex(nonce,12);
            if(persist)persist(s);
            auto a=applyPcp(n,s,lease);anyAnswer|=!a.silent;
            if(a.ok)return outcome(s,a);
            if(!a.silent){pcpWhy=a.why;if(a.mapped){State undo=s;applyPcp(n,undo,0,true);}}
            s=base;s.method="NAT-PMP";
            if(persist)persist(s);
            auto b=applyPmp(n,s,lease);anyAnswer|=!b.silent;
#ifdef MUTANT_PORTMAP_PCP_FALLBACK
            if(a.silent&&!b.ok){failed.why=b.why;return failed;}
#endif
            if(b.ok)return outcome(s,b);
            if(!b.silent)pmpWhy=b.why;
        }
    }
    // UPnP: the router names its description in answer to a multicast search.
    std::vector<std::string> seen;
    for(auto target:{"urn:schemas-upnp-org:device:InternetGatewayDevice:1","urn:schemas-upnp-org:device:InternetGatewayDevice:2"}) {
        for(auto& [from,text]:n.ssdp(ssdpSearch(target),1500)) {
            auto reply=parseSsdp(from,text);if(!reply||std::find(seen.begin(),seen.end(),reply->location)!=seen.end())continue;
            seen.push_back(reply->location);
            auto location=*parseUrl(reply->location);std::string raw;
            if(!n.http(location.ip,location.port,httpGet(location),raw,3000))continue;
            auto http=parseHttp(raw);if(!http||http->status!=200)continue;
            auto service=parseDescription(http->body,location);if(!service)continue;
            State s;s.method="UPnP";s.router=location.ip;s.client=n.localFor(location.ip);s.ports=ports;s.control=urlText(service->control);s.type=service->type;
            if(!s.client)continue;
#ifndef MUTANT_PORTMAP_NO_PERSIST
            if(persist)persist(s);
#endif
            auto a=applyUpnp(n,s,lease);anyAnswer|=!a.silent;
            if(a.ok)return outcome(s,a);
            upnpWhy=a.why;
        }
        if(!seen.empty())break;
    }
    if(!upnpWhy.empty())failed.why=upnpWhy;
    else if(!pcpWhy.empty())failed.why=pcpWhy;
    else if(!pmpWhy.empty())failed.why=pmpWhy;
    else failed.why="No router answered a port-mapping request (PCP, NAT-PMP or UPnP).";
    (void)anyAnswer;
    return failed;
}

Outcome renew(Net& n,const State& state,unsigned lease) {
    State s=state;Applied a;
#ifdef MUTANT_PORTMAP_RENEW_NOOP
    (void)n;(void)lease;a.ok=true;a.lease=Lease;return outcome(s,a);
#endif
    if(s.method=="PCP")a=applyPcp(n,s,lease);
    else if(s.method=="NAT-PMP")a=applyPmp(n,s,lease);
    else a=applyUpnp(n,s,lease);
    return outcome(s,a);
}

bool close(Net& n,const State& s) {
#ifdef MUTANT_PORTMAP_NO_CLOSE
    (void)n;(void)s;return true;
#endif
    bool all=true;State copy=s;
    if(s.method=="PCP"){auto a=applyPcp(n,copy,0,true);return a.why.empty();}
    if(s.method=="NAT-PMP"){Applied a;pmpMap(n,copy,0,a,true);return a.why.empty();}
    for(auto port:s.ports)for(auto proto:Protocols) {
#ifdef MUTANT_PORTMAP_NO_UDP
        if(proto==Udp)continue;
#endif
        all&=upnpDelete(n,s,port,proto);
    }
    return all;
}

bool wanted(bool setting,bool hostingGroup,bool prepareOnly) {
#ifdef MUTANT_PORTMAP_OPTIN
    return hostingGroup&&!prepareOnly;
#else
    return setting&&hostingGroup&&!prepareOnly;
#endif
}

std::vector<ci_route> withInternet(std::vector<ci_route> routes,const Outcome& o) {
    if(!o.ok||!publicAddress(o.external))return routes;
    ci_route r{};r.kind=CI_INTERNET;for(int k=0;k<4;++k)r.ip[k]=uint8_t(o.external>>(24-8*k));
#ifdef MUTANT_PORTMAP_ROUTE_ORDER
    routes.insert(routes.begin(),r);if(routes.size()>CI_MAX_ROUTES)routes.pop_back();
#else
    if(routes.size()>=CI_MAX_ROUTES)routes.pop_back();
    routes.push_back(r);
#endif
    return routes;
}

std::string describe(const Outcome& o,unsigned port) {
    auto ports="port "+std::to_string(port)+" (TCP and UDP)";
    if(!o.ok)return "Could not open "+ports+" on your router automatically. "+o.why+" Forward it to this PC on your router yourself, or use Tailscale; the invite lists only the addresses that work.";
    std::string s="Opened "+ports+" on your router with "+o.state.method+".";
    if(!o.external)return s+" The router did not say its internet address, so the invite lists only your home addresses.";
    if(!publicAddress(o.external))return s+" Your router's internet address ("+ipText(o.external)+") is not public (your provider shares one address between homes), so friends outside your home cannot reach you this way. Use Tailscale or a rented server.";
    return s+" Your internet address is "+ipText(o.external)+"; the invite now includes it.";
}
}
