#pragma once
// The way between two launchers through Steam (docs/design/steam-link.md): a friend's game talks to the group's server as if that server ran on the
// friend's own PC, and everything said there crosses one Steam connection to the host's PC. No open port, no VPN, no address in the invite.
// This half is the tunnel itself: TCP connections and UDP datagrams in, messages out, and back. Portable; it knows nothing of Steam (steamlink_win.h).
#include "../common/http_client.h"
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <string>
#include <vector>
#ifdef _WIN32
using LinkPoll=WSAPOLLFD;
#else
using LinkPoll=pollfd;
#endif
namespace launcher::steamlink {
using common::http::detail::Socket;using common::http::detail::NoSocket;
inline constexpr size_t Chunk=32*1024,Window=512*1024,QueueMax=1024*1024;   // one message; what one connection may have under way; what may wait for Steam
inline constexpr size_t StreamsMax=512,FlowsMax=64;                          // of one friend, so that a broken one cannot use up the host's sockets
inline constexpr int64_t FlowIdleMs=120000,ConnectMs=5000;
enum class Kind:uint8_t {Hello=1,Welcome,Refused,Open,Data,End,Reset,Credit,Datagram};
enum class Sent {Yes,Full,Gone};                      // Full: later (a datagram is dropped)
using Send=std::function<Sent(const uint8_t*,size_t,bool reliable)>;
// What a friend shows before anything is let through: made of the group's secret (the invite) and the host's Steam number, never the secret itself.
std::string proof(uint32_t secret,uint64_t host);
// One side of one connection. The host's side connects to the group's server on this PC for every connection the friend's side opens.
class Tunnel {
public:
    Tunnel(bool host,unsigned serverPort,std::string proof,Send);   // host: the group's server on 127.0.0.1:serverPort
    ~Tunnel();
    Tunnel(const Tunnel&)=delete;Tunnel& operator=(const Tunnel&)=delete;
    void begin();                                     // the friend's side: the connection stands, say hello
    void received(const uint8_t*,size_t);
    void accepted(Socket);                            // the friend's side: a program on this PC connected (Door)
    void datagram(uint16_t from,const uint8_t*,size_t);
    std::function<void(uint16_t,const uint8_t*,size_t)> answer;   // the friend's side: a datagram for the program at that port
    void collect(std::vector<LinkPoll>&) const;       // what to wait for
    void step(int64_t now);
    bool open() const {return open_;}
    bool refused() const {return refused_;}
    size_t streams() const {return streams_.size();}
    size_t flows() const {return flows_.size();}
    size_t waiting() const {return queued_;}
private:
    struct Stream {Socket s=NoSocket;bool connecting=false,here=false,there=false,shut=false;int64_t since=0;std::string in;size_t at=0,credit=Window,taken=0;};   // here/there: that side sends nothing more
    struct Flow {Socket s=NoSocket;int64_t used=0;};
    void put(Kind,uint32_t id,const char* data=nullptr,size_t n=0);
    void flush();void drop(std::map<uint32_t,Stream>::iterator&,bool tell);
    bool host_;unsigned port_;std::string proof_;Send send_;bool open_=false,refused_=false,gone_=false;uint32_t next_=0;int64_t now_=0;
    std::map<uint32_t,Stream> streams_;std::map<uint16_t,Flow> flows_;std::deque<std::string> out_;size_t queued_=0;
};
// The friend's side on this PC: 127.0.0.1:port, TCP and UDP, nothing any other PC can reach.
class Door {
public:
    ~Door();
    unsigned open(unsigned first,unsigned last);      // the first port free for both; 0: none
    unsigned port() const {return port_;}
    void collect(std::vector<LinkPoll>&) const;
    void step(Tunnel*);                               // nullptr or not open: whoever knocks is let go at once
    void close();
private:
    Socket tcp_=NoSocket,udp_=NoSocket;unsigned port_=0;
};
int wait(std::vector<LinkPoll>&,int ms);
}
