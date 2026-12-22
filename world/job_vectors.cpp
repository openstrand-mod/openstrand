// Test vectors for the dashboard's job editor (dashboard_editor.h): the answers of the C++ job code to what the editor's
// JavaScript port must answer the same way. Reads {"docs": [text], "routes": [[[x,y,z]]], "pastes": [text]} on standard
// input and writes the verdicts, the limits and the spawn kinds as JSON; job_vectors.py builds the cases and
// test_job_editor.js compares. Not part of the server.
#include "../common/json.h"
#include "../mod/jobs.h"
#include <iostream>
#include <iterator>
namespace j=mod::jobs;
using json::Value;
static Value verdict(const std::optional<j::Job>& job,const std::string& why){
    Value v=Value::object();v.set("ok",job.has_value());
    if(!job){v.set("why",why);return v;}
    v.set("canonical",j::canonical(*job));v.set("paste",j::encodePaste(*job));v.set("rules",j::rulesText(*job));v.set("digest",j::digestHex(*job));
    v.set("local_id",j::localId(*job));v.set("tier",j::tierName(j::tier(*job)));v.set("saves",j::writesSave(*job));v.set("fallback",j::usesFallback(*job));return v;
}
int main(){
    std::string in((std::istreambuf_iterator<char>(std::cin)),std::istreambuf_iterator<char>());
    const Value request=json::Parser::parse(in,16u*1024*1024);
    Value out=Value::object(),docs=Value::array(),routes=Value::array(),pastes=Value::array(),decodes=Value::array();
    for(const auto& d:request.get("docs").items()){std::string why;auto job=j::parse(d.string(),&why);docs.push(verdict(job,why));}
    for(const auto& r:request.get("routes").items()){
        mod::route::Route route;route.name="Job";
        for(const auto& p:r.items())route.points.push_back({p.items()[0].real(),p.items()[1].real(),p.items()[2].real()});
        Value v=Value::object();
        try{const std::string text=mod::route::encode(route);v.set("ok",true);v.set("dsr1",text);
            auto back=mod::route::decode(text);Value pts=Value::array();
            for(const auto& p:back->points){Value a=Value::array();a.push(p.x);a.push(p.y);a.push(p.z);pts.push(a);}v.set("points",pts);}
        catch(const std::exception& e){v.set("ok",false);v.set("why",e.what());}
        routes.push(v);}
    for(const auto& p:request.get("pastes").items()){std::string why;auto job=j::decodePaste(p.string(),&why);pastes.push(verdict(job,why));}
    for(const auto& p:request.get("decodes").items()){   // DSR1 strings: points, or why not
        std::string why;auto r=mod::route::decode(p.string(),&why);Value v=Value::object();v.set("ok",r.has_value());
        if(r){Value pts=Value::array();for(const auto& q:r->points){Value a=Value::array();a.push(q.x);a.push(q.y);a.push(q.z);pts.push(a);}v.set("points",pts);}else v.set("why",why);
        decodes.push(v);}
    out.set("docs",docs);out.set("routes",routes);out.set("pastes",pastes);out.set("decodes",decodes);
    Value meta=Value::object();
    auto limit=[&](const char* k,double x){meta.set(k,x);};
    limit("BytesMax",double(j::BytesMax));limit("CheckpointsMax",double(j::CheckpointsMax));limit("AreasMax",double(j::AreasMax));limit("StagesMax",double(j::StagesMax));
    limit("ObjectivesMax",double(j::ObjectivesMax));limit("RestrictionsMax",double(j::RestrictionsMax));limit("TriggersMax",double(j::TriggersMax));limit("NearMin",double(j::NearMin));limit("NearMax",double(j::NearMax));
    limit("ActionsMax",double(j::ActionsMax));limit("PathsMax",double(j::PathsMax));limit("GiveMax",double(j::GiveMax));limit("CornersMin",double(j::CornersMin));
    limit("CornersMax",double(j::CornersMax));limit("NameMax",double(j::NameMax));limit("TextMax",double(j::TextMax));limit("MessageMax",double(j::MessageMax));
    limit("IdMax",double(j::IdMax));limit("AuthorKeyMax",double(j::AuthorKeyMax));limit("AuthorNameMax",double(mod::route::AuthorMax));limit("VersionMax",double(j::VersionMax));
    limit("TeamMax",double(j::TeamMax));limit("ZoneMin",double(j::ZoneMin));limit("ZoneMax",double(j::ZoneMax));limit("CircleMax",double(j::CircleMax));
    limit("CasesMax",double(j::CasesMax));limit("SecondsMax",double(j::SecondsMax));limit("PenaltyMax",double(j::PenaltyMax));limit("EveryMin",double(j::EveryMin));
    limit("RainMin",double(j::RainMin));limit("RainMax",double(j::RainMax));limit("MarkerMin",double(j::MarkerMin));limit("MarkerMax",double(j::MarkerMax));
    limit("MulesEastMax",double(j::MulesEastMax));limit("MuleTrapMax",double(j::MuleTrapMax));limit("ReplayFirst",double(j::ReplayFirst));limit("ReplayLast",double(j::ReplayLast));
    limit("SpreadMax",double(mod::spawnkinds::SpreadMax));limit("CountMax",double(mod::spawnkinds::CountMax));limit("Quantum",j::Quantum);limit("WorldMax",j::WorldMax);
    limit("Format",double(j::Format));limit("RoutePointsMax",double(mod::route::PointsMax));limit("RouteBytesMax",double(mod::route::BytesMax));
    limit("WidthMin",double(mod::route::WidthMin));limit("WidthMax",double(mod::route::WidthMax));limit("GraceMax",double(mod::route::GraceMax));limit("RouteReachMax",mod::route::ReachMax);
    out.set("limits",meta);
    Value kinds=Value::array();
    for(size_t i=0;i<mod::spawnkinds::count();++i){const auto* k=mod::spawnkinds::at(i);Value v=Value::object();
        v.set("name",k->name);v.set("limit",double(k->limit));v.set("behaviours",int(k->behaviours));v.set("spread",k->spread);v.set("boss",k->boss);kinds.push(v);}
    out.set("spawn_kinds",kinds);
    Value rules=Value::array();for(unsigned i=0;i<8;++i)rules.push(j::ruleName(j::Rule(i)));out.set("rules",rules);
    Value bosses=Value::array();for(const char* b:{"catcher","octopus","quad","whale","titan","higgs","cliff"})bosses.push(b);out.set("bosses",bosses);
    std::cout<<out.dump()<<"\n";
    return 0;
}
