// What a new version brought, told once after the update and any time under More: a handful of points, not the changelog.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace launcher::whatsnew {
struct Point { uint16_t icon;const char* title;const char* text; };   // icon: Segoe MDL2 Assets
const char* of();                       // the versions these are of: "0.7" for every 0.7.x
const std::vector<Point>& points();
std::string series(const std::string& version);   // "0.7.1" -> "0.7"; "" when it is no version
// Told once: to a player who had the launcher before, when this version is one of these and the last one he was told about is not.
// seen: that version ("" none was kept); before: this PC had settings of the launcher already.
bool due(const std::string& seen,const std::string& version,bool before);
}
