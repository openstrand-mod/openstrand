// The launcher's router port mapping without a network or a window (portmap.h): addresses, SSDP and the IGD description,
// SOAP, NAT-PMP and PCP packets, and the whole open / renew / close cycle against fake routers of each kind. A fake
// router keeps a mapping table like a real one, so the test checks what a router would hold, not only what was sent.
// MUTANT_PORTMAP_* must fail here.
#include "portmap.h"
#include <cstdio>
#include <cstring>
#include <set>
using namespace launcher::portmap;
static int failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"portmap oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)

static const uint32_t Gateway=0xC0A80101,Me=0xC0A80114,Other=0xC0A8014D,PublicIp=0x5DB8D822;   // 192.168.1.1, .20, .77, 93.184.216.34
static const std::string Search1="urn:schemas-upnp-org:device:InternetGatewayDevice:1";

struct Mapping {uint32_t client=0;unsigned internal=0,lease=0;std::string description;};
// A router. Each protocol can be on or off; a few switches make it misbehave in the ways real ones do.
struct Router : Net {
    bool pmp=false,pcp=false,upnp=false;
    bool pcpAnswersOld=false;                 // a NAT-PMP-only router answering a PCP request with "unsupported version"
    bool onlyPermanent=false;                 // UPnP error 725 for a lease other than 0
    bool refuseResult=false;                  // NAT-PMP / PCP result code 2 (not authorized)
    int shiftPort=0;                          // assign this many ports higher than asked
    int addError=0;                           // AddPortMapping answers this UPnP error
    uint32_t external=PublicIp;
    bool chunked=false,absoluteControl=false,relativeControl=false,spoofLocation=false,strangerReply=false,otherControlHost=false,noWanService=false;
    uint32_t foreignClient=0;                 // another device already holds the port: UPnP 718
    bool noExternalAddress=false;
    std::map<std::pair<unsigned,std::string>,Mapping> table;   // (external port, "TCP"/"UDP")
    std::vector<uint32_t> contacted;          // every unicast address sent anything
    int udpSent=0,httpSent=0,ssdpSent=0,deletes=0;
    uint8_t seed=1;
    std::vector<std::string> soapActions;

    uint32_t gateway() override {return Gateway;}
    uint32_t localFor(uint32_t) override {return Me;}
    void random(uint8_t* out,size_t n) override {for(size_t i=0;i<n;++i)out[i]=uint8_t(seed+i);seed=uint8_t(seed+13);}

    static std::string be16(unsigned v){std::string s;s+=char(v>>8);s+=char(v&255);return s;}
    static std::string be32(uint32_t v){std::string s;for(int i=24;i>=0;i-=8)s+=char((v>>i)&255);return s;}
    static unsigned r16(const std::string& s,size_t i){return (unsigned(uint8_t(s[i]))<<8)|uint8_t(s[i+1]);}
    static uint32_t r32(const std::string& s,size_t i){return (uint32_t(r16(s,i))<<16)|r16(s,i+2);}

    bool udp(uint32_t ip,unsigned port,const std::string& req,std::string& reply,unsigned) override {
        contacted.push_back(ip);++udpSent;
        if(ip!=Gateway||port!=5351||req.empty())return false;
        if(uint8_t(req[0])==2) {   // PCP
            if(pcpAnswersOld&&pmp){reply=std::string("\0\x80\0\x01",4)+be32(5);return true;}
            if(!pcp||req.size()!=60)return false;
            unsigned lifetime=r32(req,4);std::string proto=req[36]==6?"TCP":"UDP";unsigned internal=r16(req,40),ext=r16(req,42);
            if(ext==0)ext=internal;
            if(lifetime==0){table.erase({internal,proto});++deletes;}
            else if(!refuseResult){table[{internal,proto}]={r32(req,20),internal,lifetime,"pcp"};}
            reply=std::string("\2\x81\0",3)+char(refuseResult?2:0)+be32(refuseResult?0:lifetime)+be32(77)+std::string(12,'\0')+req.substr(24,12)+req.substr(36,1)+std::string(3,'\0')+be16(internal)+be16(ext+unsigned(shiftPort))+
                   std::string(10,'\0')+"\xff\xff"+be32(external);
            return true;
        }
        if(req[0]!=0||!pmp)return false;
        if(req.size()==2){reply=std::string("\0\x80\0\0",4)+be32(77)+be32(noExternalAddress?0:external);return true;}
        if(req.size()!=12)return false;
        unsigned op=uint8_t(req[1]),internal=r16(req,4),ext=r16(req,6),lifetime=r32(req,8);std::string proto=op==2?"TCP":"UDP";
        if(lifetime==0){table.erase({internal,proto});++deletes;}
        else if(!refuseResult)table[{internal,proto}]={Me,internal,lifetime,"pmp"};
        reply=std::string("\0",1)+char(128+op)+be16(refuseResult?2:0)+be32(77)+be16(internal)+be16((lifetime?ext:0)+unsigned(shiftPort))+be32(lifetime);
        return true;
    }

    std::string description() const {
        std::string control=absoluteControl?"http://192.168.1.1:5000/ctl/IPConn":otherControlHost?"http://192.168.1.77:5000/ctl/IPConn":relativeControl?"ctl/IPConn":"/ctl/IPConn";
        return "<?xml version=\"1.0\"?><root xmlns=\"urn:schemas-upnp-org:device-1-0\"><device><deviceType>urn:schemas-upnp-org:device:InternetGatewayDevice:1</deviceType>"
               "<serviceList><service><serviceType>urn:schemas-upnp-org:service:Layer3Forwarding:1</serviceType><controlURL>/ctl/L3F</controlURL></service></serviceList>"
               "<deviceList><device><deviceType>urn:schemas-upnp-org:device:WANDevice:1</deviceType><deviceList><device><deviceType>urn:schemas-upnp-org:device:WANConnectionDevice:1</deviceType>"
               "<serviceList>"+(noWanService?std::string():"<service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:1</serviceType><serviceId>urn:upnp-org:serviceId:WANIPConn1</serviceId><controlURL>"+control+"</controlURL></service>")+"</serviceList>"
               "</device></deviceList></device></deviceList></device></root>";
    }
    static std::string field(const std::string& body,const std::string& name){auto a=body.find("<"+name+">");if(a==std::string::npos)return {};a+=name.size()+2;return body.substr(a,body.find("</",a)-a);}
    std::string soap(const std::string& request) {
        auto body=request.substr(request.find("\r\n\r\n")+4);
        auto at=request.find("SOAPAction: \"");auto action=request.substr(at+13);action=action.substr(action.find('#')+1);action.resize(action.find('"'));
        soapActions.push_back(action);
        auto wrap=[](int status,const std::string& inner){return "HTTP/1.1 "+std::to_string(status)+" X\r\nContent-Type: text/xml\r\n\r\n<?xml version=\"1.0\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\"><s:Body>"+inner+"</s:Body></s:Envelope>";};
        auto fail=[&](int code){return wrap(500,"<s:Fault><faultcode>s:Client</faultcode><detail><UPnPError xmlns=\"urn:schemas-upnp-org:control-1-0\"><errorCode>"+std::to_string(code)+"</errorCode></UPnPError></detail></s:Fault>");};
        if(action=="GetExternalIPAddress")return wrap(200,"<u:GetExternalIPAddressResponse xmlns:u=\"x\"><NewExternalIPAddress>"+(noExternalAddress?std::string():ipText(external))+"</NewExternalIPAddress></u:GetExternalIPAddressResponse>");
        unsigned port=unsigned(std::stoul(field(body,"NewExternalPort")));auto proto=field(body,"NewProtocol");
        if(action=="AddPortMapping") {
            if(addError)return fail(addError);
            unsigned lease=unsigned(std::stoul(field(body,"NewLeaseDuration")));
            if(onlyPermanent&&lease!=0)return fail(725);
            auto client=parseIp(field(body,"NewInternalClient"));
            auto old=table.find({port,proto});
            if(old!=table.end()&&old->second.client!=*client)return fail(718);
            if(foreignClient){table[{port,proto}]={foreignClient,port,0,"other"};return fail(718);}
            table[{port,proto}]={*client,unsigned(std::stoul(field(body,"NewInternalPort"))),lease,field(body,"NewPortMappingDescription")};
            return wrap(200,"<u:AddPortMappingResponse xmlns:u=\"x\"/>");
        }
        if(action=="DeletePortMapping") {
            ++deletes;
            if(!table.count({port,proto}))return fail(714);
            table.erase({port,proto});return wrap(200,"<u:DeletePortMappingResponse xmlns:u=\"x\"/>");
        }
        return fail(401);
    }
    bool http(uint32_t ip,unsigned port,const std::string& req,std::string& reply,unsigned) override {
        contacted.push_back(ip);++httpSent;
        if(!upnp||(ip!=Gateway&&!(otherControlHost&&ip==Other))||port!=5000)return false;
        if(req.compare(0,16,"GET /desc.xml HT")==0) {
            auto xml=description();
            if(chunked){reply="HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n";for(size_t i=0;i<xml.size();i+=100){auto piece=xml.substr(i,100);char h[16];std::snprintf(h,sizeof(h),"%zx",piece.size());reply+=std::string(h)+"\r\n"+piece+"\r\n";}reply+="0\r\n\r\n";}
            else reply="HTTP/1.1 200 OK\r\nContent-Length: "+std::to_string(xml.size())+"\r\n\r\n"+xml;
            return true;
        }
        if(req.compare(0,23,"POST /ctl/IPConn HTTP/1")==0){reply=soap(req);return true;}
        reply="HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n";return true;
    }
    std::vector<std::pair<uint32_t,std::string>> ssdp(const std::string& request,unsigned) override {
        ++ssdpSent;std::vector<std::pair<uint32_t,std::string>> out;
        if(strangerReply)out.push_back({Other,"HTTP/1.1 200 OK\r\nLOCATION: http://93.184.216.34:5000/desc.xml\r\nST: x\r\n\r\n"});
        if(spoofLocation)out.push_back({Other,"HTTP/1.1 200 OK\r\nLOCATION: http://192.168.1.1:5000/desc.xml\r\nST: x\r\n\r\n"});
        if(upnp&&request.find(Search1)!=std::string::npos)out.push_back({Gateway,"HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=120\r\nLOCATION: http://192.168.1.1:5000/desc.xml\r\nST: "+Search1+"\r\nUSN: uuid:1\r\n\r\n"});
        return out;
    }
    bool holds(unsigned port) const {return table.count({port,"TCP"})&&table.count({port,"UDP"});}
    bool onlyHomeContacted() const {for(auto ip:contacted)if(!homeAddress(ip))return false;return true;}
};

static void addresses() {
    CHECK(ipText(0xC0A80101)=="192.168.1.1"&&parseIp("10.0.0.255")==0x0A0000FFu);
    for(auto bad:{"","1.2.3","1.2.3.4.5","256.1.1.1","01.2.3.4","1.2.3.-4","a.b.c.d","1..2.3","1.2.3.4 "})CHECK(!parseIp(bad));
    for(auto ip:{"10.1.2.3","172.16.0.1","172.31.255.254","192.168.0.9","169.254.3.4"})CHECK(homeAddress(*parseIp(ip)));
    for(auto ip:{"172.15.0.1","172.32.0.1","8.8.8.8","100.64.0.1","127.0.0.1","192.169.0.1"})CHECK(!homeAddress(*parseIp(ip)));
    CHECK(publicAddress(*parseIp("93.184.216.34"))&&publicAddress(*parseIp("203.0.113.5"))&&publicAddress(*parseIp("172.32.0.1")));
    for(auto ip:{"0.0.0.0","10.0.0.1","100.64.0.1","100.127.255.254","127.0.0.1","169.254.1.1","172.20.0.1","192.168.1.1","224.0.0.1","255.255.255.255"})CHECK(!publicAddress(*parseIp(ip)));
    CHECK(publicAddress(*parseIp("100.63.255.255"))&&publicAddress(*parseIp("100.128.0.1")));
}

static void packets() {
    CHECK(pmpExternalRequest()==std::string("\0\0",2));
    CHECK(pmpMapRequest(Tcp,49100,49100,3600)==std::string("\0\2\0\0\xbf\xcc\xbf\xcc\0\0\x0e\x10",12));
    CHECK(pmpMapRequest(Udp,49101,0,0)==std::string("\0\1\0\0\xbf\xcd\0\0\0\0\0\0",12));
    auto e=parsePmpExternal(std::string("\0\x80\0\0\0\0\0\5\x5d\xb8\xd8\x22",12));CHECK(e&&e->result==0&&e->ip==PublicIp);
    CHECK(!parsePmpExternal(std::string("\0\x80\0\0\0\0\0\5\x5d\xb8\xd8",11))&&!parsePmpExternal(std::string("\0\x81\0\0\0\0\0\5\x5d\xb8\xd8\x22",12))&&!parsePmpExternal(std::string("\2\x80\0\0\0\0\0\5\x5d\xb8\xd8\x22",12)));
    auto m=parsePmpMap(std::string("\0\x82\0\0\0\0\0\5\xbf\xcc\xbf\xcc\0\0\x0e\x10",16));CHECK(m&&m->protocol==Tcp&&m->internal==49100&&m->external==49100&&m->lifetime==3600&&m->result==0);
    CHECK(!parsePmpMap(std::string("\0\x82\0\0",4))&&!parsePmpMap(std::string("\0\x80\0\0\0\0\0\5\xbf\xcc\xbf\xcc\0\0\x0e\x10",16)));
    uint8_t nonce[12];for(int i=0;i<12;++i)nonce[i]=uint8_t(0xA0+i);
    auto q=pcpMapRequest(Me,nonce,Udp,49100,49100,3600);
    CHECK(q.size()==60&&q[0]==2&&q[1]==1&&q.compare(4,4,std::string("\0\0\x0e\x10",4))==0);
    CHECK(q.compare(8,12,std::string(10,'\0')+"\xff\xff")==0&&q.compare(20,4,std::string("\xc0\xa8\x01\x14",4))==0&&q.compare(24,12,std::string(reinterpret_cast<const char*>(nonce),12))==0);
    CHECK(uint8_t(q[36])==17&&q.compare(40,4,std::string("\xbf\xcc\xbf\xcc",4))==0&&q.compare(44,16,std::string(16,'\0'))==0);
    // A router's answer to it.
    std::string a=std::string("\2\x81\0\0\0\0\x0e\x10\0\0\0\5",12)+std::string(12,'\0')+q.substr(24,12)+q.substr(36,1)+std::string(3,'\0')+std::string("\xbf\xcc\xbf\xcc",4)+std::string(10,'\0')+"\xff\xff"+std::string("\x5d\xb8\xd8\x22",4);
    auto p=parsePcpMap(a);CHECK(p&&p->result==0&&p->v4&&p->externalIp==PublicIp&&p->external==49100&&p->internal==49100&&p->protocol==Udp&&p->lifetime==3600&&std::memcmp(p->nonce,nonce,12)==0);
    CHECK(!parsePcpMap(a.substr(0,59))&&!parsePcpMap("\x02"+a.substr(1,0))&&!parsePcpMap(std::string("\0",1)+a.substr(1)));
    auto b=a;b[1]=char(0x82);CHECK(!parsePcpMap(b));
}

static void http() {
    auto u=parseUrl("http://192.168.1.1:5000/desc.xml");CHECK(u&&u->ip==Gateway&&u->port==5000&&u->path=="/desc.xml"&&urlText(*u)=="http://192.168.1.1:5000/desc.xml");
    CHECK(parseUrl("http://192.168.1.1")->path=="/"&&parseUrl("http://192.168.1.1")->port==80);
    for(auto bad:{"https://192.168.1.1/","http://router.local/x","http://192.168.1.1:0/","http://192.168.1.1:70000/","http://192.168.1.1:x/","ftp://1.2.3.4/","http://192.168.1.1/a b","192.168.1.1"})CHECK(!parseUrl(bad));
    CHECK(httpGet(*u)=="GET /desc.xml HTTP/1.1\r\nHost: 192.168.1.1:5000\r\nUser-Agent: OpenStrand\r\nConnection: close\r\n\r\n");
    auto r=parseHttp("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhelloEXTRA");CHECK(r&&r->status==200&&r->body=="hello");
    r=parseHttp("HTTP/1.0 500 Err\r\n\r\nbody");CHECK(r&&r->status==500&&r->body=="body");
    r=parseHttp("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n2;x=1\r\nde\r\n0\r\n\r\n");CHECK(r&&r->body=="abcde");
    CHECK(!parseHttp("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\nabc"));
    CHECK(!parseHttp("garbage")&&!parseHttp("HTTP/1.1 200 OK")&&!parseHttp("HTTP/1.1 2x0 OK\r\n\r\n")&&!parseHttp("HTTP/1.1 200 OK\r\n\r\n"+std::string(MaxHttpBytes,'a')));
    // SSDP answers: only from the router that names its own description.
    std::string ok="HTTP/1.1 200 OK\r\nCACHE-CONTROL: max-age=120\r\nLocation: http://192.168.1.1:5000/desc.xml\r\nST: x\r\n\r\n";
    auto s=parseSsdp(Gateway,ok);CHECK(s&&s->location=="http://192.168.1.1:5000/desc.xml"&&s->from==Gateway);
    CHECK(!parseSsdp(Other,ok));                                                        // a neighbour pointing at the router
    CHECK(!parseSsdp(*parseIp("93.184.216.34"),"HTTP/1.1 200 OK\r\nLOCATION: http://93.184.216.34:5000/d.xml\r\n\r\n"));   // not on the home network
    CHECK(!parseSsdp(Gateway,"NOTIFY * HTTP/1.1\r\nLOCATION: http://192.168.1.1:5000/desc.xml\r\n\r\n")&&!parseSsdp(Gateway,"HTTP/1.1 200 OK\r\nST: x\r\n\r\n"));
    CHECK(!parseSsdp(Gateway,"HTTP/1.1 200 OK\r\nLOCATION: http://evil.example/d.xml\r\n\r\n"));
    CHECK(ssdpSearch(Search1)=="M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 1\r\nST: "+Search1+"\r\n\r\n");
}

static void description() {
    Router r;r.upnp=true;Url loc=*parseUrl("http://192.168.1.1:5000/desc.xml");
    auto s=parseDescription(r.description(),loc);
    CHECK(s&&s->type=="urn:schemas-upnp-org:service:WANIPConnection:1"&&s->control.ip==Gateway&&s->control.port==5000&&s->control.path=="/ctl/IPConn");
    r.relativeControl=true;s=parseDescription(r.description(),loc);CHECK(s&&s->control.path=="/ctl/IPConn");
    r.relativeControl=false;r.absoluteControl=true;s=parseDescription(r.description(),loc);CHECK(s&&s->control.path=="/ctl/IPConn"&&s->control.ip==Gateway);
    r.absoluteControl=false;r.otherControlHost=true;CHECK(!parseDescription(r.description(),loc));    // a control address on another host
    r.otherControlHost=false;r.noWanService=true;CHECK(!parseDescription(r.description(),loc));
    CHECK(!parseDescription("not xml",loc)&&!parseDescription("",loc)&&!parseDescription(std::string(MaxHttpBytes+1,'<'),loc));
    // A PPP service is taken when there is no IP one; the IP one wins when both are there.
    std::string both="<root><URLBase>http://192.168.1.1:5000/</URLBase><service><serviceType>urn:schemas-upnp-org:service:WANPPPConnection:1</serviceType><controlURL>ppp</controlURL></service>"
                     "<service><serviceType>urn:schemas-upnp-org:service:WANIPConnection:2</serviceType><controlURL>ip&amp;x</controlURL></service></root>";
    s=parseDescription(both,loc);CHECK(s&&s->type.find("WANIPConnection:2")!=std::string::npos&&s->control.path=="/ip&x");
    s=parseDescription("<root><service><serviceType>urn:schemas-upnp-org:service:WANPPPConnection:1</serviceType><controlURL>/p</controlURL></service></root>",loc);CHECK(s&&s->control.path=="/p");
    // A service type that could break out of the SOAP header is refused.
    CHECK(!parseDescription("<root><service><serviceType>urn:x:service:WANIPConnection:1\"</serviceType><controlURL>/p</controlURL></service></root>",loc));
    // SOAP.
    Service svc{"urn:schemas-upnp-org:service:WANIPConnection:1",*parseUrl("http://192.168.1.1:5000/ctl/IPConn")};
    auto req=soapRequest(svc,"AddPortMapping",{{"NewExternalPort","49100"},{"NewPortMappingDescription","a<b&\"c\""}});
    CHECK(req.compare(0,36,"POST /ctl/IPConn HTTP/1.1\r\nHost: 192")==0&&req.find("SOAPAction: \"urn:schemas-upnp-org:service:WANIPConnection:1#AddPortMapping\"")!=std::string::npos);
    CHECK(req.find("<NewExternalPort>49100</NewExternalPort>")!=std::string::npos&&req.find("a&lt;b&amp;&quot;c&quot;")!=std::string::npos);
    auto body=req.substr(req.find("\r\n\r\n")+4);CHECK(req.find("Content-Length: "+std::to_string(body.size())+"\r\n")!=std::string::npos);
    auto ok=parseSoap({200,"<s:Envelope><s:Body><u:R xmlns:u=\"x\"><NewExternalIPAddress>1.2.3.4</NewExternalIPAddress><A>x &amp; y</A></u:R></s:Body></s:Envelope>"});
    CHECK(ok.ok&&ok.values["NewExternalIPAddress"]=="1.2.3.4"&&ok.values["A"]=="x & y");
    auto bad=parseSoap({500,"<s:Fault><detail><UPnP:errorCode>718</UPnP:errorCode></detail></s:Fault>"});CHECK(!bad.ok&&bad.error==718);
    auto odd=parseSoap({500,"nonsense"});CHECK(!odd.ok&&odd.error==-1);
    CHECK(!parseSoap({404,""}).ok);
}

static void upnp() {
    Router r;r.upnp=true;std::vector<State> persisted;
    auto o=open(r,{49100},Lease,[&](const State& s){persisted.push_back(s);});
    CHECK(o.ok&&o.state.method=="UPnP"&&o.external==PublicIp&&o.lease==Lease&&o.state.client==Me&&o.state.router==Gateway);
    CHECK(r.holds(49100)&&r.table.size()==2);
    for(auto proto:{"TCP","UDP"}){auto& m=r.table[{49100,proto}];CHECK(m.client==Me&&m.internal==49100&&m.lease==Lease&&m.description==Description);}
    CHECK(persisted.size()==3&&persisted.back().method=="UPnP"&&persisted.back().ports==std::vector<unsigned>{49100}&&persisted.back().control==o.state.control);
    CHECK(r.onlyHomeContacted()&&r.udpSent==4&&r.ssdpSent==1);   // PCP and NAT-PMP asked first (silent), then one search
    // Renewal sends the same mappings again, and the table still has one entry each.
    r.table[{49100,"TCP"}].lease=5;auto again=renew(r,o.state,Lease);CHECK(again.ok&&r.table[{49100,"TCP"}].lease==Lease&&r.table.size()==2);
    // Closing removes exactly ours.
    r.table[{50000,"TCP"}]={Other,50000,0,"someone else"};
    CHECK(close(r,o.state)&&!r.holds(49100)&&r.table.size()==1&&r.table.count({50000,"TCP"}));
    CHECK(close(r,o.state));   // a mapping the router no longer has is not a failure
    // Two ports.
    Router two;two.upnp=true;auto t=open(two,{49100,49101},Lease,nullptr);CHECK(t.ok&&two.holds(49100)&&two.holds(49101)&&two.table.size()==4);
    CHECK(close(two,t.state)&&two.table.empty());
    // Variants of the description and of the answers.
    for(int v=0;v<3;++v) {
        Router x;x.upnp=true;x.chunked=v==0;x.relativeControl=v==1;x.absoluteControl=v==2;
        CHECK(open(x,{49100},Lease,nullptr).ok&&x.holds(49100));
    }
    // A router that takes only permanent leases: the second try uses 0 and the state remembers it.
    Router perm;perm.upnp=true;perm.onlyPermanent=true;auto p=open(perm,{49100},Lease,nullptr);
    CHECK(p.ok&&p.state.permanent&&perm.table[{49100,"TCP"}].lease==0&&perm.holds(49100));
    CHECK(renew(perm,p.state,Lease).ok&&perm.table[{49100,"TCP"}].lease==0);
    CHECK(close(perm,p.state)&&perm.table.empty());
    // A router that does not say its address: mapped, nothing claimed about it.
    Router blind;blind.upnp=true;blind.noExternalAddress=true;auto b=open(blind,{49100},Lease,nullptr);CHECK(b.ok&&b.external==0&&describe(b,49100).find("did not say")!=std::string::npos);
    // The port is held by another device: no mapping of ours, nothing of theirs removed.
    Router held;held.upnp=true;held.foreignClient=Other;auto h=open(held,{49100},Lease,nullptr);
    CHECK(!h.ok&&h.why.find("Another device")!=std::string::npos&&held.table.count({49100,"TCP"})&&held.table[{49100,"TCP"}].client==Other&&held.deletes==0);
    // Refused outright: what was mapped before the refusal is taken away again.
    Router refuse;refuse.upnp=true;refuse.addError=501;CHECK(!open(refuse,{49100},Lease,nullptr).ok&&refuse.table.empty());
    // Every router that answers a search is tried; a neighbour that points at the router, and one outside the home, are not.
    Router liar;liar.upnp=true;liar.spoofLocation=true;liar.strangerReply=true;CHECK(open(liar,{49100},Lease,nullptr).ok&&liar.onlyHomeContacted());
    Router evil;evil.upnp=true;evil.otherControlHost=true;CHECK(!open(evil,{49100},Lease,nullptr).ok&&evil.table.empty());
    for(auto ip:evil.contacted)CHECK(ip!=Other);
}

static void pmpAndPcp() {
    // NAT-PMP.
    Router n;n.pmp=true;std::vector<State> persisted;
    auto o=open(n,{49100},Lease,[&](const State& s){persisted.push_back(s);});
    CHECK(o.ok&&o.state.method=="NAT-PMP"&&o.external==PublicIp&&o.lease==Lease&&n.holds(49100)&&n.table[{49100,"UDP"}].lease==Lease);
    CHECK(persisted.size()==2&&persisted.back().method=="NAT-PMP"&&persisted.front().method=="PCP");
    CHECK(n.ssdpSent==0&&n.onlyHomeContacted());
    n.table[{49100,"TCP"}].lease=9;CHECK(renew(n,o.state,Lease).ok&&n.table[{49100,"TCP"}].lease==Lease);
    n.table[{50001,"TCP"}]={Other,50001,0,"other"};
    CHECK(close(n,o.state)&&!n.holds(49100)&&n.table.size()==1);
    // PCP.
    Router c;c.pcp=true;auto p=open(c,{49100,49102},Lease,nullptr);
    CHECK(p.ok&&p.state.method=="PCP"&&p.external==PublicIp&&p.state.nonce.size()==24&&c.holds(49100)&&c.holds(49102)&&c.table[{49100,"TCP"}].client==Me);
    CHECK(renew(c,p.state,Lease).ok&&c.table.size()==4&&close(c,p.state)&&c.table.empty());
    // A router with both: PCP wins.
    Router both;both.pcp=both.pmp=true;CHECK(open(both,{49100},Lease,nullptr).state.method=="PCP");
    // A NAT-PMP-only router answers PCP with "unsupported version": fall back at once.
    Router old;old.pmp=true;old.pcpAnswersOld=true;auto f=open(old,{49100},Lease,nullptr);CHECK(f.ok&&f.state.method=="NAT-PMP"&&old.udpSent<=2+1+2);
    // Refused (not authorized): a reason, nothing mapped, no UPnP on offer.
    Router no;no.pmp=true;no.refuseResult=true;auto r=open(no,{49100},Lease,nullptr);CHECK(!r.ok&&no.table.empty()&&r.why.find("refused")!=std::string::npos);
    Router nopcp;nopcp.pcp=true;nopcp.refuseResult=true;CHECK(!open(nopcp,{49100},Lease,nullptr).ok&&nopcp.table.empty());
    // An answer with another external port is no use to a friend who has the invite: it is taken away again.
    Router shift;shift.pmp=true;shift.shiftPort=7;auto s=open(shift,{49100},Lease,nullptr);CHECK(!s.ok&&s.why.find("another number")!=std::string::npos&&shift.table.empty());
    Router shiftC;shiftC.pcp=true;shiftC.shiftPort=7;CHECK(!open(shiftC,{49100},Lease,nullptr).ok&&shiftC.table.empty());
    // A PCP answer for another nonce is not ours.
    struct Wrong : Router {bool udp(uint32_t ip,unsigned port,const std::string& req,std::string& reply,unsigned ms) override {bool ok=Router::udp(ip,port,req,reply,ms);if(ok&&reply.size()==60)reply[30]=char(reply[30]^1);return ok;}} wrong;
    wrong.pcp=true;CHECK(!open(wrong,{49100},Lease,nullptr).ok);
    // The router's address, from NAT-PMP, 100.64/10: mapped, but no friend can use it.
    Router cg;cg.pmp=true;cg.external=*parseIp("100.64.3.4");auto g=open(cg,{49100},Lease,nullptr);
    CHECK(g.ok&&!publicAddress(g.external)&&describe(g,49100).find("not public")!=std::string::npos);
    auto routes=withInternet({},g);CHECK(routes.empty());
}

static void silence() {
    Router quiet;quiet.upnp=false;auto o=open(quiet,{49100},Lease,nullptr);
    CHECK(!o.ok&&o.why.find("No router answered")!=std::string::npos&&quiet.table.empty());
    CHECK(quiet.ssdpSent==2&&quiet.udpSent<=4&&quiet.onlyHomeContacted());
    auto text=describe(o,49100);CHECK(text.find("49100")!=std::string::npos&&text.find("Forward")!=std::string::npos&&text.find("Tailscale")!=std::string::npos);
    // No gateway: only the search.
    struct NoGateway : Router {uint32_t gateway() override {return 0;}} none;none.upnp=true;auto u=open(none,{49100},Lease,nullptr);CHECK(u.ok&&none.udpSent==0);
    // A gateway that is not a home address is never sent to.
    struct Far : Router {uint32_t gateway() override {return PublicIp;}} far;far.pmp=true;CHECK(!open(far,{49100},Lease,nullptr).ok&&far.udpSent==0);
    // Only unprivileged ports (1024..65535).
    Router r;r.pmp=r.pcp=r.upnp=true;
    for(auto bad:{std::vector<unsigned>{},std::vector<unsigned>{22},std::vector<unsigned>{80,49100},std::vector<unsigned>{1023},std::vector<unsigned>{65536},std::vector<unsigned>{0}}) {
        auto x=open(r,bad,Lease,nullptr);CHECK(!x.ok&&r.table.empty()&&r.udpSent==0&&r.httpSent==0&&r.ssdpSent==0);
    }
    CHECK(allowedPorts({49100})&&allowedPorts({49114})&&allowedPorts({49115})&&allowedPorts({1024})&&allowedPorts({65535})&&!allowedPorts({1023})&&!allowedPorts({65536}));
}

static void state() {
    Router r;r.upnp=true;auto o=open(r,{49100},Lease,nullptr);
    auto text=stateText(o.state);auto back=parseState(text);
    CHECK(back&&back->method=="UPnP"&&back->router==Gateway&&back->client==Me&&back->control==o.state.control&&back->type==o.state.type&&back->ports==o.state.ports&&!back->permanent);
    // Cleanup after a crash: a fresh Net, the saved text, the same mappings go and nobody else's do.
    r.table[{49100,"TCP"}].lease=1;r.table[{40000,"UDP"}]={Other,40000,0,"other"};
    CHECK(back&&close(r,*back)&&!r.holds(49100)&&r.table.count({40000,"UDP"}));
    Router c;c.pcp=true;auto p=open(c,{49100,49101},Lease,nullptr);auto pb=parseState(stateText(p.state));
    CHECK(pb&&pb->method=="PCP"&&pb->nonce==p.state.nonce&&pb->ports.size()==2&&close(c,*pb)&&c.table.empty());
    Router m;m.pmp=true;auto q=open(m,{49100},Lease,nullptr);auto qb=parseState(stateText(q.state));CHECK(qb&&qb->method=="NAT-PMP"&&close(m,*qb)&&m.table.empty());
    Router perm;perm.upnp=true;perm.onlyPermanent=true;auto pp=open(perm,{49100},Lease,nullptr);CHECK(parseState(stateText(pp.state))->permanent);
    // A state file is trusted for nothing: it names the router's own address, our ports and nothing else.
    auto edit=[&](const std::string& from,const std::string& to){auto t=text;auto at=t.find(from);if(at!=std::string::npos)t.replace(at,from.size(),to);return t;};
    CHECK(!parseState("")&&!parseState("openstrand-portmap 2\n")&&!parseState(edit("method=UPnP","method=other")));
    CHECK(!parseState(edit("router=192.168.1.1","router=93.184.216.34"))&&!parseState(edit("control=http://192.168.1.1:5000","control=http://192.168.1.77:5000")));
    CHECK(!parseState(edit("ports=49100","ports=22"))&&!parseState(edit("ports=49100","ports="))&&!parseState(edit("ports=49100","ports=49100,x")));
    CHECK(!parseState(edit("type=urn","type=\"<urn")));
    auto pc=stateText(p.state);auto at=pc.find("nonce=");pc.replace(at+6,2,"zz");CHECK(!parseState(pc));
    CHECK(!parseState(text.substr(0,text.size()-3)));
}

static void policy() {
    CHECK(wanted(true,true,false)&&!wanted(false,true,false)&&!wanted(true,false,false)&&!wanted(true,true,true));
    // The invite: LAN routes keep their order and the internet address goes last, over the last LAN route when full.
    Router r;r.pmp=true;auto o=open(r,{49100},Lease,nullptr);
    ci_route lan{};lan.kind=CI_LAN;lan.ip[0]=192;lan.ip[1]=168;lan.ip[2]=1;lan.ip[3]=20;ci_route vpn{};vpn.kind=CI_VPN;vpn.ip[0]=100;vpn.ip[1]=90;vpn.ip[2]=1;vpn.ip[3]=2;
    auto routes=withInternet({lan,vpn},o);
    CHECK(routes.size()==3&&routes[0].kind==CI_LAN&&routes[1].kind==CI_VPN&&routes[2].kind==CI_INTERNET&&routes[2].ip[0]==93&&routes[2].ip[1]==184&&routes[2].ip[2]==216&&routes[2].ip[3]==34);
    routes=withInternet({lan,lan,vpn,vpn},o);CHECK(routes.size()==4&&routes[3].kind==CI_INTERNET&&routes[2].kind==CI_VPN);
    routes=withInternet({lan},o);CHECK(routes.size()==2&&routes[0].kind==CI_LAN);
    Outcome failed=o;failed.ok=false;CHECK(withInternet({lan},failed).size()==1);
    // A mapped router with no public address adds nothing.
    Outcome shared=o;shared.external=*parseIp("100.64.1.1");CHECK(withInternet({lan},shared).size()==1);
    Outcome unknown=o;unknown.external=0;CHECK(withInternet({lan},unknown).size()==1);
    // What the player reads.
    auto good=describe(o,49100);
    CHECK(good.find("93.184.216.34")!=std::string::npos&&good.find("NAT-PMP")!=std::string::npos&&good.find("49100")!=std::string::npos&&good.find("TCP and UDP")!=std::string::npos);
}

int main() {
    addresses();packets();http();description();upnp();pmpAndPcp();silence();state();policy();
    if(failures){std::fprintf(stderr,"%d portmap checks failed\n",failures);return 1;}
    std::puts("portmap checks passed");return 0;
}
