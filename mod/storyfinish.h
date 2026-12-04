#pragma once
// Group host completion capture. The caller supplies observations on the game thread; no peer can request a save.
#include "story.h"
#include "orders.h"
#include "ui.h"
#include "../world/storyfinish_format.h"
#include "../world/storysave_format.h"
#include <map>
#include <set>
namespace mod::storyfinish {
using Coverage=world::storyfinish::Coverage;
using Session=world::storyfinish::Session;
using world::storyfinish::session;
using world::storyfinish::document;
using world::storyfinish::pendingDocument;
using world::storyfinish::pendingFrom;
using world::storyfinish::publishedDocument;
using world::storyfinish::publishedMatches;
using world::storyfinish::announcedDocument;
using world::storyfinish::announcedFrom;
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
    uint64_t now=0;bool active=false,loaded=false,quiet=false,room=false,saveBusy=true,account=true;
    std::vector<orders::Order> orders;std::optional<story::Stamp> newest;
};
// pending: the completed orders waiting for a capture, when they changed since the last step (the caller saves them).
struct Step {bool save=false,clear=false;std::optional<Manifest> ready;std::optional<std::vector<uint64_t>> pending;};
class Host {
public:
    static constexpr uint64_t Quiet=3000,Settle=2000,Wait=120000;
    // `restored`: orders a previous run of this playthrough saw complete and never captured (pendingFrom); they count again
    // at the first settled look, for the ones that are still completed.
    explicit Host(Session s,std::vector<uint64_t> restored={}):session_(std::move(s)),restored_(std::move(restored)){}
    Step tick(const View&);
    // Called only after reading the exact candidate and atomically publishing the manifest.
    void published();
    void failed(){saving_=false;candidate_.reset();quietSince_.reset();}
    bool saving() const {return saving_;}   // a checkpoint is being captured for the group (the story state's host_save)
private:
    Step look(const View&);
    void complete(uint64_t id,const View&);
    Session session_;orders::StoryWatch watch_;std::set<uint64_t> pending_,savingOrders_,completedSeen_,vanished_,covered_;std::vector<uint64_t> restored_;
    std::optional<std::map<uint64_t,uint32_t>> lastLook_;
    std::optional<story::Stamp> before_,candidate_,floor_;std::optional<uint64_t> quietSince_;
    bool saving_=false,ready_=false,baselined_=false,dirty_=false;uint64_t since_=0,stable_=0,timeline_=0;int64_t sequence_=0;std::string timelineName_;
};
// A save written after another one: the file times, never merely "a different stamp" (an older save loaded from a backup
// or restored by a sync tool changes the stamp too and says nothing about this completion).
inline bool newer(const story::Stamp& a,const story::Stamp& b){
#ifdef MUTANT_HOSTFINISH_NEWER
    return !(a==b);
#else
    return a.time>b.time;
#endif
}
// The flags that stop the game around a save request. Only the game's own stopping mask counts: bit 31 "Night" and the other
// bits of the second enum are not in it (ui_test: night is plain gameplay), so an ordinary night never blocks. CallingRadio
// (bit 27) is in the mask and does: a call is short, and the capture waits for its end. A private-room transition is
// excluded together with every menu, scene, setup and load flag, including next-frame flags.
inline bool quiet(bool world,bool gated,bool event,bool loading,bool porter,const ui::State& u){
#ifdef MUTANT_HOSTFINISH_QUIET
    (void)world;(void)gated;(void)event;(void)loading;(void)porter;(void)u;return true;
#else
#ifdef MUTANT_HOSTFINISH_NIGHT
    const uint64_t night=ui::bit(31);
#else
    const uint64_t night=0;
#endif
    return world&&!gated&&!event&&!loading&&porter&&u.flagsKnown&&!((u.flags|u.next)&(ui::StoppingMask|ui::MenuMask|ui::CutsceneMask|ui::LoadingMask|ui::PausedMask|ui::bit(3)|ui::bit(26)|ui::bit(30)|night));
#endif
}
// The private room after an order is the normal end of one, and quiet() never holds there. A checkpoint the game wrote there
// by itself can still be the capture (Host::tick insists on a save strictly newer than the completion, stable for 2 s, and never
// asks for a save in the room). Settled room (ui.h privateRoomSettled) with every other stopping, menu, scene and load flag off.
inline bool room(bool world,bool gated,bool event,bool loading,bool porter,const ui::State& u){
#ifdef MUTANT_HOSTFINISH_ROOM
    (void)world;(void)gated;(void)event;(void)loading;(void)porter;(void)u;return true;
#else
    return world&&!gated&&!event&&!loading&&porter&&u.flagsKnown&&ui::privateRoomSettled(true,u.flags)&&(u.next&ui::bit(3))==(u.flags&ui::bit(3))
        &&!((u.flags|u.next)&((ui::StoppingMask&~ui::bit(3))|ui::MenuMask|ui::CutsceneMask|ui::LoadingMask|ui::PausedMask|ui::bit(26)|ui::bit(30)));
#endif
}
}
