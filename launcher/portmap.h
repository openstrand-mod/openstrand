#pragma once
// Router port mapping for a player who hosts a group server from the launcher: open the server's own port (TCP and
// UDP, the same number) on the home router with PCP, NAT-PMP or UPnP IGD, keep the mapping alive while hosting, and
// remove it when hosting stops (or on the next start after a crash). Portable and network-free: every packet is built
// and read here, and the sockets are a `Net` the caller supplies (portmap_win.h in the launcher, a fake router in
// portmap_test.cpp). Only addresses on the home network are ever contacted (the default gateway, the router's own UPnP
// address and the SSDP multicast group); the internet address comes from the router (GetExternalIPAddress or the
// protocol's answer), never from an outside service. See ../docs/reference/features/port-mapping.md.
#include "vendor/coop_invite.h"
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace launcher::portmap {
inline constexpr unsigned Lease=3600;            // seconds a mapping lives without a renewal
inline constexpr unsigned FirstPort=1024,LastPort=65535,MaxPorts=15;   // the group server's port (core.h worldPort): any unprivileged port, at most 15 at once
inline constexpr const char* Description="OpenStrand";
inline constexpr size_t MaxHttpBytes=256*1024;

// ---- Addresses (host byte order)
std::string ipText(uint32_t);
std::optional<uint32_t> parseIp(const std::string&);       // strict dotted quad
bool homeAddress(uint32_t);                                  // 10/8, 172.16/12, 192.168/16, 169.254/16
bool publicAddress(uint32_t);                                // an address friends on the internet can reach

// ---- SSDP and HTTP (UPnP IGD)
std::string ssdpSearch(const std::string& target);
struct SsdpReply {uint32_t from=0;std::string location;};
// A search answer that names a description on the address it came from, on the home network.
std::optional<SsdpReply> parseSsdp(uint32_t from,const std::string& datagram);
struct Url {uint32_t ip=0;unsigned port=80;std::string path="/";};
std::optional<Url> parseUrl(const std::string&);            // http://A.B.C.D[:port][/path] only
std::string urlText(const Url&);
struct HttpReply {int status=0;std::string body;};
std::optional<HttpReply> parseHttp(const std::string&);
std::string httpGet(const Url&);
struct Service {std::string type;Url control;};
// The WANIPConnection or WANPPPConnection service of a device description, its control address on the router itself.
std::optional<Service> parseDescription(const std::string& xml,const Url& location);
using Args=std::vector<std::pair<std::string,std::string>>;
std::string soapRequest(const Service&,const std::string& action,const Args&);
struct SoapReply {bool ok=false;int error=0;std::map<std::string,std::string> values;};
SoapReply parseSoap(const HttpReply&);

// ---- NAT-PMP (RFC 6886) and PCP (RFC 6887) packets
enum : uint8_t {Udp=17,Tcp=6};
std::string pmpExternalRequest();
struct PmpExternal {unsigned result=0;uint32_t ip=0;};
std::optional<PmpExternal> parsePmpExternal(const std::string&);
std::string pmpMapRequest(uint8_t protocol,unsigned internal,unsigned external,unsigned lifetime);
struct PmpMap {unsigned result=0,internal=0,external=0,lifetime=0;uint8_t protocol=0;};
std::optional<PmpMap> parsePmpMap(const std::string&);
std::string pcpMapRequest(uint32_t client,const uint8_t nonce[12],uint8_t protocol,unsigned internal,unsigned external,unsigned lifetime);
struct PcpMap {unsigned result=0,internal=0,external=0,lifetime=0;uint8_t protocol=0;uint32_t externalIp=0;uint8_t nonce[12]={};bool v4=false;};
std::optional<PcpMap> parsePcpMap(const std::string&);      // nullopt: not a PCP version 2 MAP answer

// ---- The network, as the launcher or a test provides it
struct Net {
    virtual ~Net()=default;
    virtual uint32_t gateway()=0;                            // the default gateway, 0 when unknown
    virtual uint32_t localFor(uint32_t router)=0;            // this PC's address on the way to `router`
    // Send the SSDP search to the multicast group and collect the answers for `ms`: (sender, datagram).
    virtual std::vector<std::pair<uint32_t,std::string>> ssdp(const std::string& request,unsigned ms)=0;
    // One HTTP exchange with `ip`:`port` on the home network; the raw reply.
    virtual bool http(uint32_t ip,unsigned port,const std::string& request,std::string& reply,unsigned ms)=0;
    // One UDP datagram to `ip`:`port` and the first answer from there within `ms`.
    virtual bool udp(uint32_t ip,unsigned port,const std::string& request,std::string& reply,unsigned ms)=0;
    virtual void random(uint8_t* out,size_t n)=0;
};

// ---- Mapping
// What is needed to take a mapping away again; kept in a file while it exists (stateText/parseState).
struct State {
    std::string method;                  // "PCP", "NAT-PMP" or "UPnP"
    uint32_t router=0,client=0;
    std::string control,type;            // UPnP: the control address and service type
    std::vector<unsigned> ports;
    std::string nonce;                   // PCP: 24 hex digits
    bool permanent=false;                // UPnP: the router only takes lease 0
};
std::string stateText(const State&);
std::optional<State> parseState(const std::string&);
struct Outcome {
    bool ok=false;
    State state;
    uint32_t external=0;                 // the router's internet address, 0 when it did not say
    unsigned lease=0;                    // seconds the shortest mapping lives
    std::string why;                     // when !ok: the reason, one sentence
};
// Only the group servers' own ports may be mapped.
bool allowedPorts(const std::vector<unsigned>&);
// Look for a router that maps ports (PCP, then NAT-PMP, then UPnP) and map every port for TCP and UDP. `persist` is
// told what to remove before the first mapping is made.
Outcome open(Net&,const std::vector<unsigned>& ports,unsigned lease,const std::function<void(const State&)>& persist);
// Renew the mappings of a running state (the same request again).
Outcome renew(Net&,const State&,unsigned lease);
// Remove the mappings of a state. True when every one is gone or the router no longer knew it.
bool close(Net&,const State&);
// Opt-in: map only when the player chose it, hosting a group from the launcher, and not in a prepare-only run.
bool wanted(bool setting,bool hostingGroup,bool prepareOnly);
// The group invite's routes with the internet address added last (replacing the last LAN route when all four are used).
std::vector<ci_route> withInternet(std::vector<ci_route> routes,const Outcome&);
// What to tell the player.
std::string describe(const Outcome&,unsigned port);
}
