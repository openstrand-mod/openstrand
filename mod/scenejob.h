#pragma once
// A job (jobs.h) seen as a scene (scene.h) and back: its start, finish, checkpoints, areas and objects with their own ids.
// Everything else of the job (stages, triggers, rules, the line) stays in the job. Writing a scene back takes out what
// named a thing that is gone and says so, as the web editor does. Pure.
#include "jobs.h"
#include "scene.h"
#include <optional>
#include <string>
#include <utility>
#include <vector>
namespace mod::scenejob {
std::vector<scene::Object> objects(const jobs::Job&);
// The job with the scene's things in it. `removed`: what went with a deleted thing, one line each for the player.
// A group of enemies that no trigger places yet gets one of its own: it comes when a runner is near.
jobs::Job compose(const jobs::Job&,const std::vector<scene::Object>&,std::vector<std::string>* removed=nullptr);
// What sets off what: an enemy comes when someone enters this area or reaches this checkpoint. link: from now on (true) or no more
// (false: then it comes when a runner is near again); nullopt when these two cannot be linked. links: every pair {area or
// checkpoint, enemy} of the job.
std::optional<bool> link(jobs::Job&,const std::string& source,const std::string& enemy);
std::vector<std::pair<std::string,std::string>> links(const jobs::Job&);
// Takes out every objective, trigger and action that names something the job does not have.
void prune(jobs::Job&,std::vector<std::string>* removed=nullptr);
}
