#pragma once
// The Players section of the server page (P, serverinfo.h): the server's leaderboards (GET .../coop/stats,
// ../world/README.md "Player statistics") laid out as pages of the game's common dialogue. Pure and bounded: text from
// the server is cleaned (serverinfo::wide), names and labels cut, at most MaxBoards statistics and MaxLeaders lines each.
// When the server shows everyone's (others): one page a statistic somebody has counted, its leaders and this player's
// own line with his rank. When it shows only his own: his totals, OwnPerPage to a page, and nobody else's.
#include <cstdint>
#include <string>
#include <vector>
namespace mod::playerstats {
constexpr size_t MaxBoards=16,MaxLeaders=5,NameChars=24,LabelChars=48,OwnPerPage=8,MaxBody=65536;
constexpr unsigned ReadMs=1400;   // each of the page's two reads (policy, then stats): both within serverinfo::WaitMs
std::u16string value(const std::string& stat,int64_t n);   // centimetres as m or km, milliseconds as min or h, else the number
std::vector<std::u16string> pages(const std::string& json); // none for an answer of an unknown format; never throws
// The policy answer with the stats answer as its "leaderboard" (what serverinfo::parse reads); the policy unchanged when
// either is not JSON or the stats answer is over MaxBody. Never throws.
std::string withLeaderboard(const std::string& policy,const std::string& stats);
}
