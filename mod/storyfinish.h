#pragma once
// Group host completion capture. The caller supplies observations on the game thread; no peer can request a save.
#include "story.h"
#include "orders.h"
#include "ui.h"
#include "../world/storyfinish_format.h"
#include "../world/storysave_format.h"
#include <set>
namespace mod::storyfinish {
using Coverage=world::storyfinish::Coverage;
using Session=world::storyfinish::Session;
using world::storyfinish::session;
using world::storyfinish::document;
struct Manifest {Coverage covered;story::Stamp file;std::string hash;int64_t time=0;};
inline json::Value document(const Manifest& m){auto v=world::storyfinish::document(m.covered);v.set("file",m.file.folder);v.set("stamp",m.file.time);v.set("size",m.file.size);v.set("sha256",m.hash);v.set("time",m.time);return v;}
inline Manifest manifest(const json::Value& v){Manifest m;m.covered=world::storyfinish::coverage(v);m.file={v.get("file").string(),v.get("stamp").integer(),uint64_t(v.get("size").integer())};m.hash=v.get("sha256").string();m.time=v.get("time").integer();
    if(!launcher::saves::saveFolder(m.file.folder)||!v.get("size").isInt()||!m.file.size||m.file.size>world::storysave::MaxBytes||!world::storysave::hashText(m.hash)||m.time<=0)throw std::runtime_error("invalid finished save");
    return m;}
inline bool offered(const Session& s,const json::Value& v,int64_t last){
    if(!s.shared||s.publisher)return false;
#ifndef MUTANT_HOSTFINISH_OFFER_INSTANCE
    if(v.get("instance").string()!=s.instance||v.get("playthrough").string()!=s.playthrough||v.get("server").string()!=s.server)return false;
#endif
    if(!v.get("generation").isInt()||v.get("generation").integer()<=last||!v.get("next_start").boolean()||!world::storysave::hashText(v.get("sha256").string()))return false;
    try{world::storyfinish::coverage(v);return true;}catch(const std::exception&){return false;}
}
struct View {
    uint64_t now=0;bool active=false,loaded=false,quiet=false,saveBusy=true;
    std::vector<orders::Order> orders;std::optional<story::Stamp> newest;
};
struct Step {bool save=false,clear=false;std::optional<Manifest> ready;};
class Host {
public:
    static constexpr uint64_t Quiet=3000,Settle=2000,Wait=120000;
    explicit Host(Session s):session_(std::move(s)){}
    Step tick(const View&);
    // Called only after reading the exact candidate and atomically publishing the manifest.
    void published();
    void failed(){saving_=false;candidate_.reset();quietSince_.reset();}
private:
    Session session_;orders::StoryWatch watch_;std::set<uint64_t> pending_,savingOrders_;
    std::set<uint64_t> completedSeen_;
    std::optional<story::Stamp> before_,candidate_;std::optional<uint64_t> quietSince_;
    bool saving_=false,ready_=false;uint64_t since_=0,stable_=0,timeline_=0;int64_t sequence_=0;
};
// A private-room transition is excluded together with every menu, scene, setup and load flag, including next-frame flags.
inline bool quiet(bool world,bool gated,bool event,bool loading,bool porter,const ui::State& u){
#ifdef MUTANT_HOSTFINISH_QUIET
    (void)world;(void)gated;(void)event;(void)loading;(void)porter;(void)u;return true;
#else
    return world&&!gated&&!event&&!loading&&porter&&u.flagsKnown&&!((u.flags|u.next)&(ui::StoppingMask|ui::MenuMask|ui::CutsceneMask|ui::LoadingMask|ui::PausedMask|ui::bit(3)|ui::bit(26)|ui::bit(30)));
#endif
}
}
