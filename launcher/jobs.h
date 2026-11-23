#pragma once
// Jobs tab core: the shared DSJ1 reader, server calls, policy gates and the next-launch queue. No window or game.
#include "strand.h"
#include "../mod/jobs.h"
namespace launcher::jobs {
namespace format=mod::jobs;
struct Rules {
    std::string server;
    std::optional<format::Tier> actions;
    bool saves=false,fallback=false,board=false,hostile=false;
};
Rules rules(const strand::Policy&);
std::string refused(const format::Job&,const Rules&,format::Mode);
struct Listed {
    std::string id,title,author,modes,summary;
    unsigned version=0;int64_t likes=0;bool traps=false;
    std::string text() const;
};
struct Detail {format::Job job;std::string paste;bool liked=false;int64_t likes=0;std::string text() const;};
Detail imported(const std::string&); // throws the shared reader's reason; never publishes
bool list(const strand::Target&,const strand::Transport&,const std::string& sort,const std::string& mode,std::vector<Listed>&,std::string& why);
bool detail(const strand::Target&,const strand::Transport&,const Listed&,Detail&,std::string& why);
// token is only needed on a server without signed identity. No publishing permission is requested.
bool like(const strand::Target&,const strand::Transport&,const std::string& token,Detail&,bool liked,std::string& why);
struct Queue {std::string paste,server,mode;};
Queue queue(const Detail&,const Rules&,format::Mode); // validate and gate before changing the caller's queue
Queue remembered(const std::string& ini);
std::string remember(const std::string& ini,const Queue&);
void use(Session&,const Queue&);
std::string launched(const std::string& ini,const Session&,bool started); // consume only a successful group launch
std::string configKeys(const Session&); // recheck the policy and server at launch; the mod loads `job` once at startup
}
