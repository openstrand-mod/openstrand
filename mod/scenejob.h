#pragma once
// A job (jobs.h) seen as a scene (scene.h) and back: its start, finish, checkpoints, areas and objects with their own ids.
// Everything else of the job (stages, triggers, rules, the line) stays in the job. Writing a scene back takes out what
// named a thing that is gone and says so, as the web editor does. Pure.
#include "jobs.h"
#include "scene.h"
#include <string>
#include <vector>
namespace mod::scenejob {
std::vector<scene::Object> objects(const jobs::Job&);
// The job with the scene's things in it. `removed`: what went with a deleted thing, one line each for the player.
// A group of enemies that no trigger places yet is there from the run's start (the trigger beginning()).
jobs::Job compose(const jobs::Job&,const std::vector<scene::Object>&,std::vector<std::string>* removed=nullptr);
// Takes out every objective, trigger and action that names something the job does not have.
void prune(jobs::Job&,std::vector<std::string>* removed=nullptr);
}
