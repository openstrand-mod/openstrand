#pragma once
// The player's own things in the Strandbox: a camp, a gate, a barricade, kept under a name and put down again in any job (jobs/kits/ID.json;
// docs/reference/features/strandbox.md, "Your own things"). A kit is a list of the scene's objects, their places from the first one. The start,
// the finish and patrol routes are the job's and are not in it. Pure: text in, text out.
#include "scene.h"
#include <optional>
#include <string>
#include <vector>
namespace mod::kits {
constexpr size_t ThingsMax=200,KitsMax=200,BytesMax=256*1024,NameMax=32;
struct Kit { std::string id,name;std::vector<scene::Object> things; };
// Of what is chosen; nullopt with why when nothing of it can be kept.
std::optional<Kit> of(const std::string& name,const std::vector<scene::Object>& chosen,std::string* why=nullptr);
std::string encode(const Kit&);
std::optional<Kit> decode(const std::string& text,std::string* why=nullptr);
std::string idOf(const std::string& name);              // a-z, 0-9 and '-', "thing" when nothing is left
}
