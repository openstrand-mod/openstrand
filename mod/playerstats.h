#pragma once
// Pure, bounded layout for the Players section of the server page.
#include <string>
#include <vector>
namespace mod::playerstats {
constexpr size_t MaxBoards=16,MaxLeaders=5,NameChars=24;
std::vector<std::u16string> pages(const std::string& json);
}
