// The server's side of the shared job core (../mod/jobs.h): a document read, its digest and tier, the track replayed.
#include "jobs.h"
#include "../common/lands.h"
#include "../mod/jobs.h"   // the shared core: the document, the digest, the track and its replay
#include <set>
namespace world::jobdoc {
namespace j=mod::jobs;
Document parse(const json::Value& in){
    std::string why;std::optional<j::Job> job;
    if(in.isString()){
        if(in.string().compare(0,5,"DSR1-")==0)job=j::importRoute(in.string(),&why);
        else if(in.string().compare(0,5,"DSJ1-")==0)job=j::decodePaste(in.string(),&why);
        else throw Refused(400,"job is a JSON document, a DSR1 line or a DSJ1 paste string");
    }else if(in.isObject())job=j::parse(in.dump(),&why);
    if(!job)throw Refused(400,why.empty()?"invalid job document":why);
    Document out;out.canonical=j::canonical(*job);out.value=json::parse(out.canonical);out.digest=j::digestHex(*job);
    if(job->line)out.rules="corridor "+std::to_string(job->line->width)+" m";
    for(const auto& r:job->restrictions){
        std::string text=j::ruleName(r.rule);for(auto& c:text)if(c=='_')c=' ';
        if(r.seconds)text+=" "+std::to_string(r.seconds)+" s";
        if(r.cases)text+=" "+std::to_string(r.cases)+" cases";
        text+=r.on==j::On::Warn?" (warning)":r.on==j::On::Penalty?" (penalty)":" (fail)";
        out.rules+=(out.rules.empty()?"":", ")+text;
    }
    if(out.rules.empty())out.rules="No extra restrictions";
    out.tier=j::tierName(j::tier(*job));out.saves=j::writesSave(*job);out.fallback=j::usesFallback(*job);out.swift=j::swift(*job);out.shoot=j::shoots(*job);out.work=j::workOf(*job);out.land=lands::at(job->start.region,job->start.at.x,job->start.at.z);out.grows=j::grows(*job)&&job->has(j::Mode::Coop);
    std::set<std::string> traps;
    for(const auto& t:job->triggers)for(const auto& a:t.actions){
        if(a.kind==j::ActionKind::BossTrap)traps.insert("boss_trap");
        if(a.kind==j::ActionKind::Alarm||a.kind==j::ActionKind::MulesTo)traps.insert("mule_trap");
        if(a.kind==j::ActionKind::Arena)traps.insert("arena");
        if(a.kind==j::ActionKind::Catcher)traps.insert("catcher");
        if(a.kind==j::ActionKind::Spawn)traps.insert("spawn");}   // format 2: any spawn registry kind (../mod/spawnkinds.h)
    out.traps=json::Value::array();for(const auto& t:traps)out.traps.push(t);
    if(job->line)out.length=mod::route::length(job->line->decoded);
    else if(job->finish)out.length=mod::route::ground(job->start.at,job->finish->at);
    return out;
}
std::string paste(const Document& d){auto job=j::parse(d.canonical);return job?j::encodePaste(*job):std::string();}
int64_t pointsMost(const Document& d,int64_t ms){const auto job=j::parse(d.canonical);return job?int64_t(j::pointsMost(*job,uint64_t(std::max<int64_t>(ms,0)))):0;}
Replay replay(const Document& doc,const json::Value& in,int64_t claimed,const std::string& mode,bool together){
    if(!in.isString()||in.string().size()>64*1024)throw Refused(400,"track is a DJT1 string, at most 64 KB");
    std::string why;auto job=j::parse(doc.canonical,&why);if(!job)throw Refused(403,"stored job is damaged");
    auto track=j::decodeTrack(in.string(),job->start.at,&why);if(!track)throw Refused(403,"track refused: "+why);
    if(track->claimedMs!=uint64_t(claimed))throw Refused(403,"claimed ms differs from the track");
#ifndef MUTANT_JOB_VERIFY
    why=j::verify(*job,*track,mode=="hostile"?j::Mode::Hostile:mode=="race"?j::Mode::Race:j::Mode::Coop,together);
    if(!why.empty())throw Refused(403,"run refused: "+why);
#endif
    // A suspended stretch: verify's Runner takes it only where one of the job's arena triggers fires (none without the
    // fallback) or as a story job's Boss Battle replay, within the trip's bounds (mod/jobs.h ArenaMaxMs, ArenaBackMetres).
    Replay out;out.ms=claimed;
    j::Runner runner(*job,0,mode=="hostile"?j::Mode::Hostile:mode=="race"?j::Mode::Race:j::Mode::Coop);runner.quiet(true);runner.trustUnseen(true);
    if(together)runner.hold(1000+track->points.front().ms,j::Runner::teamId(0,track->digest32));
    for(const auto& p:track->points){j::Sample s;s.ms=1000+p.ms;s.at=p.at;s.vehicle=p.vehicle;s.suspended=p.suspended;s.story=p.story;s.inWorld=!p.suspended;
        j::Out ignored;runner.feed(s,ignored);if(runner.state()==j::State::Finished){if(!j::endsUnseen(*job))out.finishMs=int64_t(p.ms);out.penaltyMs=int64_t(runner.penalty()+j::unseenPenalty(*job,uint64_t(claimed),runner.result()));break;}}

    for(const auto& p:track->points)out.samples.push_back({int64_t(p.ms),{p.at.x,p.at.y,p.at.z}});
    return out;
}
}
