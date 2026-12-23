#pragma once
// Who else is on the server, as the travel answer says it (travel.h, ../world/travel.cpp) and the job finder shows it (finder.h).
#include <cstdint>
#include <string>
namespace mod::travel {
// metres: how far away on the ground, to ten; -1 not known (another part of the map). why: "" he can be gone to, else rule, friends, region, you, busy.
// likes, walked (metres) and pieces of cargo delivered: from the porter profile his game told the server, -1 none.
struct Here {uint64_t id=0;std::string name;int metres=-1;std::string why;int64_t likes=-1,walked=-1,pieces=-1;};
}
