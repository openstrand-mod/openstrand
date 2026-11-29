#pragma once
#include "protocol.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
namespace directory::http {using Socket=SOCKET;constexpr Socket Invalid=INVALID_SOCKET;}
#else
namespace directory::http {using Socket=int;constexpr Socket Invalid=-1;}
#endif
namespace directory::http {
bool initialize();
void close(Socket);
Socket listen(const std::string& bind,int port);
Socket accept(Socket,std::string& peer);
bool receive(Socket,Request&);
void respond(Socket,const Reply&);
Reply request(const Endpoint&,const Request&);
int64_t now();
}
