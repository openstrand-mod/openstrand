#pragma once
// Two or more players building one job at the same time (docs/reference/features/strandbox.md "Building together"): three versions of its document,
// the one both began from, his and theirs, put together thing by thing. What only one of them touched is as he left it; what both changed is
// merged field by field and, where they said different things about the same field, as he has it; what one took away and the other changed stays.
// The result may name what is gone: the reader (jobs::parse as a draft) allows that and the scene takes it out. Pure.
#include "jobs.h"
#include <optional>
#include <string>
namespace mod::buildmerge {
std::string merge(const std::string& base,const std::string& mine,const std::string& theirs);   // JSON texts; the result is not checked
// The merged draft, whole again: what names a thing that is gone goes, whom nothing brings comes when a runner is near. nullopt with why.
std::optional<jobs::Job> together(const std::string& base,const std::string& mine,const std::string& theirs,std::string* why=nullptr);
}
