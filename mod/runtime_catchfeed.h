#pragma once
// The catcher notify feed's state (catchfeed.h), Runtime::catchFeedState: read only by mod_runtime_events.cpp, so a change
// here recompiles that part alone. The rules are in runtime.h above tickCatchFeed.
#include "runtime.h"
#include "catchfeed.h"

namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
struct Runtime::CatchFeedState {
    mod::catchfeed::Feed feed;
    mod::catchfeed::OutcomeTracker outcomes;
    bool tried=false,hooked=false,consumersWired=false;std::string why;
    uint64_t readAt=0,loggedAt=0;mod::catchfeed::Counters logged;uint64_t loggedCalls=0;
    uint64_t lastPorter=0,lastManager=0;
    unsigned readFailures=0;
};
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}  // namespace mod_runtime
