// Gear on character bodies (chargear.h; docs/design/character-choice.md stage 7): where each of Sam's gear pieces hangs on a
// character body (its own helper, the joint Sam's helper is on with Sam's matrix, or nowhere), the read of a model's helpers
// and joints from fake memory laid out as the game's (build 13300582), which body wears a player's gear, the check of where a
// copy stands in its joint's frame, and gear.h's Mirrors making the copies at those places, following the body that is shown
// and taking them off a body that goes.
#define TEST_LABEL "chargear"
#include "chargear.h"
#include "../common/test_support.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
using namespace mod;
using chargear::Mat44;
namespace {
constexpr uint64_t Image=0x140000000;
Mat44 at(float x,float y,float z){Mat44 m=chargear::identity();m[12]=x;m[13]=y;m[14]=z;return m;}
// A turn about the up axis (rows: right, forward, up), then a translation.
Mat44 turned(float degrees,float x,float y,float z){
    const float r=degrees*3.14159265f/180.f,c=std::cos(r),s=std::sin(r);
    Mat44 m=chargear::identity();m[0]=c;m[1]=s;m[4]=-s;m[5]=c;m[12]=x;m[13]=y;m[14]=z;return m;}
bool near(const Mat44& a,const Mat44& b,float eps=1e-4f){for(unsigned i=0;i<16;++i)if(std::fabs(a[i]-b[i])>eps)return false;return true;}
std::vector<std::string> samJoints(){
    std::vector<std::string> j;for(unsigned i=0;i<77;++i)j.push_back("joint_"+std::to_string(i));
    j[4]="spine_4";j[5]="spine_5";j[35]="l_shoulder";j[60]="pelvis_r";return j;}
// Sam: the backpack on spine 4 (turned and 15 cm behind), the pod on spine 5, the cuff on the left forearm (joint 20).
chargear::Model sam(){
    chargear::Model m;m.joints=samJoints();
    m.helpers.push_back({"HLP_Backpack",4,turned(90,0.02f,-0.15f,0.05f)});
    m.helpers.push_back({"HLP_Bbp",5,at(0,0.12f,0)});
    m.helpers.push_back({"HLP_Hcuf",20,at(0.01f,0,0)});
    m.helpers.push_back({"HLP_Bad",-1,at(0,0,0)});
    return m;}
// Fake memory with the game's layout for readModel and jointModel.
struct Mem : testsup::FlatMemory {
    uint64_t next=0x1000;
    Mem():FlatMemory(0x10000000,0x200000){}
    uint64_t alloc(size_t n){uint64_t a=base+next;next+=(n+15)&~size_t(15);return a;}
    discovery::Sampler sampler{reader(),Image};
    uint64_t str(const std::string& s){uint64_t a=alloc(s.size()+1);put_bytes(a,s.c_str(),s.size()+1);return a;}
    uint64_t object(uint64_t vtable,size_t n){uint64_t a=alloc(n);put(a,Image+vtable);return a;}
    uint64_t helperSet(const std::vector<chargear::Helper>& hs){
        uint64_t set=object(chargear::SkeletonHelpersVtable,0x50),data=alloc(chargear::HelperStride*hs.size()+8);
        put<int32_t>(set+chargear::HelpersArray,int32_t(hs.size()));put(set+chargear::HelpersArray+8,data);
        for(size_t i=0;i<hs.size();++i){uint64_t h=data+chargear::HelperStride*i;put_bytes(h,hs[i].matrix.data(),64);put(h+chargear::HelperName,str(hs[i].name));put<int32_t>(h+chargear::HelperIndex,hs[i].joint);}
        return set;}
    // An entity whose SkinnedModel resolves helpers through ArtParts (component at +0x180 when `component`, else the model
    // resource's ArtPartsDataResource), or through the model resource's own Helpers (`art` false).
    struct Body {uint64_t entity=0,model=0,resource=0,art=0,set=0,skeleton=0,matrices=0;};
    Body body(const chargear::Model& m,bool art=true,bool component=true){
        Body b;b.entity=alloc(0x200);b.model=object(chargear::SkinnedModelVtable,0x300);put(b.entity+game::Entity::Model,b.model);
        b.resource=object(chargear::SkinnedModelResourceVtable,0xc0);put(b.model+chargear::ModelResource,b.resource);
        b.set=helperSet(m.helpers);uint64_t refs=alloc(16);put(refs,b.set);
        if(art){b.art=object(chargear::ArtPartsDataResourceVtable,0x130);put<int32_t>(b.art+chargear::ArtOrientationHelpers,1);put(b.art+chargear::ArtOrientationHelpers+8,refs);
            if(component){uint64_t c=object(chargear::ArtPartsDataVtable,0x138);put(c+game::EntityComponent::Resource,b.art);put(b.entity+chargear::EntityArtParts,c);}
            else put(b.resource+chargear::ResourceArtParts,b.art);}
        else{put<int32_t>(b.resource+chargear::ResourceHelpers,1);put(b.resource+chargear::ResourceHelpers+8,refs);}
        b.skeleton=alloc(0x88);uint64_t list=alloc(0x10*m.joints.size());
        put<int32_t>(b.skeleton+game::Skeleton::JointCount,int32_t(m.joints.size()));put(b.skeleton+game::Skeleton::Joints,list);
        for(size_t j=0;j<m.joints.size();++j)put(list+0x10*j,str(m.joints[j]));
        put<int32_t>(b.model+game::SkinnedModel::PoseIndex,1);put(b.model+game::SkinnedModel::skeletonOf(1),b.skeleton);
        b.matrices=alloc(0x40*m.joints.size());put(b.model+game::SkinnedModel::Poses+game::SkinnedModel::PoseBytes+chargear::PoseModelMatrices,b.matrices);
        return b;}
};
// The fake engine of gear.h: what it made, the attach name and the matrices given.
constexpr uint64_t BackpackPiece=0x9100,CuffPiece=0x9200,PodPiece=0x9300;
struct World {
    struct E{uint64_t parent=0;std::string helper;bool removed=false,visible=false;std::optional<Mat44> raw,local;};
    std::map<uint64_t,E> made;uint64_t next=0x70000000;unsigned creates=0,removes=0;std::vector<std::string> calls;
    gear::Api api(){gear::Api a;
        a.resource=[](uint64_t e){return e^0x5000;};
        a.create=[this](uint64_t,const puppet::Transform&){++creates;return next+=0x400;};
        a.attach=[this](uint64_t e,uint64_t p,const std::string& h){auto& x=made[e];x.parent=p;x.helper=h;};
        a.visible=[this](uint64_t e,bool on){if(!made.at(e).removed)made.at(e).visible=on;else calls.push_back("visible on a removed copy");};
        a.localMatrix=[this](uint64_t e,const Mat44& m){made.at(e).local=m;};
        a.rawLocal=[this](uint64_t e,const Mat44& m){made.at(e).raw=m;};
        a.remove=[this](uint64_t e){++removes;if(made.at(e).removed)calls.push_back("removed twice");made.at(e).removed=true;};
        a.alive=[this](uint64_t e){auto it=made.find(e);return it!=made.end()&&!it->second.removed;};
        return a;}
    unsigned on(uint64_t body){unsigned n=0;for(auto& [k,v]:made)n+=!v.removed&&v.parent==body;return n;}
    const E* piece(uint64_t body,const std::string& helper){for(auto& [k,v]:made)if(!v.removed&&v.parent==body&&v.helper==helper)return &v;return nullptr;}
};
// The porter's gear as gear.h snapshots it: a backpack, a cuff and the pod, each on its helper.
std::vector<gear::Node> porterGear(){
    std::vector<gear::Node> n(3);
    n[0].entity=BackpackPiece;n[0].vtable=Image+gear::BackpackVtable;n[0].moverVtable=Image+gear::BackpackMoverVtable;n[0].helper="HLP_Backpack";
    n[1].entity=CuffPiece;n[1].vtable=Image+gear::EntityVtable;n[1].moverVtable=Image+gear::HelperMoverVtable;n[1].helper="HLP_Hcuf";
    n[2].entity=PodPiece;n[2].vtable=Image+gear::EntityVtable;n[2].moverVtable=Image+gear::HelperMoverVtable;n[2].helper="HLP_Bbp";
    for(auto& x:n)x.flags=gear::FlagVisible;
    return n;}
}
int main(){
    // ---- where a piece hangs
    {
        const auto s=sam();const characters::GearFit none{};
        // A body with Sam's joints and no helpers of its own: every piece on the joint Sam's helper is on, with Sam's matrix.
        chargear::Model actor;actor.joints=samJoints();
        auto a=chargear::anchorFor("HLP_Backpack",s,actor,none);
        CHECK(a.route==chargear::Route::Joint&&a.at=="spine_4"&&a.joint==4&&near(a.local,turned(90,0.02f,-0.15f,0.05f)));
        CHECK(chargear::anchorFor("HLP_Hcuf",s,actor,none).at=="joint_20");
        // Its own helper of that name on the same joint: hung by that name (the body's own fit), no matrix of ours.
        actor.helpers.push_back({"HLP_Bbp",5,at(0,0.2f,0)});
        auto own=chargear::anchorFor("HLP_Bbp",s,actor,none);
        CHECK(own.route==chargear::Route::Own&&own.at=="HLP_Bbp"&&own.joint==5);
        // Its own helper of that name on ANOTHER joint (a cutscene prop's hand helper): Sam's joint and matrix win.
        actor.helpers.push_back({"HLP_Backpack",35,at(0,0,0)});
        a=chargear::anchorFor("HLP_Backpack",s,actor,none);
        CHECK(a.route==chargear::Route::Joint&&a.at=="spine_4");
        // Sam has no such helper, or it names no joint: nowhere (not drawn).
        CHECK(chargear::anchorFor("HLP_Nothing",s,actor,none).route==chargear::Route::None);
        CHECK(chargear::anchorFor("HLP_Bad",s,actor,none).route==chargear::Route::None);
        // The joint is found by its NAME (what the game's lookup takes), not Sam's index: a body whose joints come in
        // another order still gets the right joint, and a body without that joint gets nothing.
        chargear::Model shifted;shifted.joints=samJoints();std::rotate(shifted.joints.begin(),shifted.joints.begin()+1,shifted.joints.end());
        a=chargear::anchorFor("HLP_Backpack",s,shifted,none);
        CHECK(a.route==chargear::Route::Joint&&a.at=="spine_4"&&a.joint==3);
        chargear::Model fewer;fewer.joints={"root","spine_5"};
        CHECK(chargear::anchorFor("HLP_Backpack",s,fewer,none).route==chargear::Route::None);
        CHECK(chargear::anchorFor("HLP_Bbp",s,fewer,none).joint==1);
        // The body's gear fit: Sam's offset scaled, then moved along the joint's axes; the rotation untouched.
        characters::GearFit f;f.scale=0.5f;f.offset[0]=0.01f;f.offset[2]=-0.02f;
        a=chargear::anchorFor("HLP_Backpack",s,chargear::Model{{},samJoints()},f);
        CHECK(near(a.local,turned(90,0.02f,-0.075f,0.005f)));
        CHECK(a.scale==0.5f&&chargear::anchorFor("HLP_Bbp",s,chargear::Model{{{"HLP_Bbp",5,at(0,0.2f,0)}},samJoints()},f).scale==0.5f);   // the Own route too
        // The table: Sam's child carries the gear three quarters out; a body without a row takes Sam's offsets as they are.
        CHECK(characters::gearFitFor(24).scale==0.75f&&characters::gearFitFor(3).scale==1.0f&&characters::gearFitFor(3).offset[0]==0.f);
        CHECK(characters::gearFitFor(0).scale==1.0f);
        CHECK(chargear::anchorFor("HLP_Backpack",s,actor,none).samJoint==4&&chargear::anchorFor("HLP_Backpack",s,shifted,none).samJoint==4);
        // A helper Sam's model does not list (the cuff): this porter's own piece measured on each joint, the nearest taken,
        // and hung on the body's joint of that name.
        std::vector<std::optional<Mat44>> locals(77);
        locals[2]=at(0.4f,0,0);locals[20]=at(0.01f,0.02f,0);locals[21]=at(0.03f,0,0);locals[60]=at(0,0,0.5f);
        CHECK(chargear::nearestJoint(locals)==20);
        CHECK(chargear::nearestJoint(std::vector<std::optional<Mat44>>(5))==-1);
        auto m=chargear::measuredAnchor(4,at(0.1f,0,0),s,shifted,f);
        CHECK(m.route==chargear::Route::Measured&&m.at=="spine_4"&&m.joint==3&&m.samJoint==4&&near(m.local,at(0.06f,0,-0.02f)));
        CHECK(m.scale==0.5f);
        CHECK(chargear::measuredAnchor(4,at(0,0,0),s,fewer,none).route==chargear::Route::None);
        CHECK(chargear::measuredAnchor(-1,at(0,0,0),s,actor,none).route==chargear::Route::None);
    }
    // ---- which body wears a player's gear
    {
        CHECK(chargear::gearBody(0x100,0x200,false)==0x200);   // the character body while it is shown
        CHECK(chargear::gearBody(0x100,0x200,true)==0x200);
        CHECK(chargear::gearBody(0x100,0,true)==0);            // nothing while one is being made (no copy made and removed again)
        CHECK(chargear::gearBody(0x100,0,false)==0x100);       // else the Sam body
    }
    // ---- matrices
    {
        const Mat44 a=turned(30,1,2,3),b=turned(60,-1,0,2);
        CHECK(near(chargear::multiply(a,chargear::identity()),a)&&near(chargear::multiply(chargear::identity(),b),b));
        CHECK(near(chargear::multiply(a,b),turned(90,1*std::cos(1.0471976f)-2*std::sin(1.0471976f)-1,1*std::sin(1.0471976f)+2*std::cos(1.0471976f),5),1e-3f));
        // A piece with its own offset on a copy hung on a joint: the offset (as the setter takes it on a helper) in front.
        const Mat44 off=at(0.1f,0,0),joint=turned(90,0,0.2f,0);
        CHECK(near(gear::jointLocal(off,joint),chargear::multiply(off,joint)));
        CHECK(near(gear::jointLocal(chargear::identity(),joint),joint));
        CHECK(std::fabs(chargear::offMm(at(0,0,0),at(0.003f,0.004f,0))-5.0)<1e-3);
        CHECK(near(chargear::multiply(a,chargear::rigidInverse(a)),chargear::identity(),1e-4f)&&near(chargear::rigidInverse(at(1,2,3)),at(-1,-2,-3)));
    }
    // ---- where a copy stands in its joint's frame, from the body's pose, the joint's model matrix and the copy's pose
    {
        gear::Node body;body.posed=true;body.position={10,20,30};body.rotation={0,1,0,-1,0,0,0,0,1};   // turned 90 degrees
        const Mat44 joint=at(0,0,1.2f);                     // 1.2 m up in model space
        const Mat44 local=turned(90,0,-0.15f,0);           // the anchor's matrix
        // The copy where the game would put it: local x joint x body.
        Mat44 bodyM=chargear::identity();for(unsigned i=0;i<9;++i)bodyM[4*(i/3)+i%3]=body.rotation[i];
        const Mat44 w=chargear::multiply(chargear::multiply(local,joint),bodyM);
        gear::Node copy;copy.posed=true;for(unsigned i=0;i<3;++i){copy.position[i]=body.position[i]+w[12+i];for(unsigned j=0;j<3;++j)copy.rotation[3*i+j]=w[4*i+j];}
        auto m=chargear::measured(body,joint,copy);
        CHECK(m&&near(*m,local,1e-3f)&&chargear::offMm(*m,local)<1);
        copy.position[2]+=0.05;m=chargear::measured(body,joint,copy);
        CHECK(m&&std::fabs(chargear::offMm(*m,local)-50)<1);
        copy.posed=false;CHECK(!chargear::measured(body,joint,copy));
    }
    // ---- the model read from memory laid out as the game's
    {
        Mem mem;const auto s=sam();
        for(int route=0;route<3;++route){
            auto b=mem.body(s,route<2,route==0);
            auto m=chargear::readModel(mem.sampler,b.entity);
            CHECK(m&&m->helpers.size()==4&&m->joints.size()==77&&m->joints[4]=="spine_4");
            CHECK(m&&m->helper("HLP_Backpack")&&m->helper("HLP_Backpack")->joint==4&&near(m->helper("HLP_Backpack")->matrix,turned(90,0.02f,-0.15f,0.05f)));
        }
        // Every link is checked: a SkeletonHelpers that is not one, a model that is not a SkinnedModel, a count out of bounds.
        auto b=mem.body(s);mem.put(b.set,Image+0x1234);CHECK(!chargear::readModel(mem.sampler,b.entity));
        b=mem.body(s);mem.put(b.model,Image+0x1234);CHECK(!chargear::readModel(mem.sampler,b.entity));
        b=mem.body(s);mem.put<int32_t>(b.art+chargear::ArtOrientationHelpers,int32_t(chargear::MaxHelperSets+1));CHECK(!chargear::readModel(mem.sampler,b.entity));
        b=mem.body(s);mem.put<int32_t>(b.skeleton+game::Skeleton::JointCount,0);CHECK(!chargear::readModel(mem.sampler,b.entity));
        CHECK(!chargear::readModel(mem.sampler,0));
        // The joint's model matrix of the current pose.
        b=mem.body(s);mem.put_bytes(b.matrices+0x40*4,at(0,0.1f,1.3f).data(),64);
        auto j=chargear::jointModel(mem.sampler,b.entity,4);CHECK(j&&near(*j,at(0,0.1f,1.3f)));
        CHECK(!chargear::jointModel(mem.sampler,b.entity,-1));
        mem.put<int32_t>(b.model+game::SkinnedModel::PoseIndex,2);CHECK(!chargear::jointModel(mem.sampler,b.entity,4));
    }
    // ---- the copies follow the body that is shown (gear.h Mirrors with a character body's places)
    {
        World w;std::vector<std::string> lines;std::map<uint64_t,gear::Site> sites;
        const uint64_t world=0x5000,samBody=0x61000000,character=0x62000000,other=0x63000000;
        gear::Mirrors set(w.api(),[&](uint64_t b)->std::optional<gear::Site>{auto it=sites.find(b);if(it==sites.end())return std::nullopt;return it->second;},
                          []{return porterGear();},Image,[&](const std::string& l){lines.push_back(l);});
        sites[samBody]={true,{}};sites[character]={true,{}};sites[other]={true,{}};
        const auto s=sam();chargear::Model actor;actor.joints=samJoints();actor.helpers.push_back({"HLP_Bbp",5,at(0,0.2f,0)});
        auto places=[&](const chargear::Model& body){return gear::Places([&s,body](const std::string& h)->std::optional<gear::Place>{
            auto a=chargear::anchorFor(h,s,body,{});if(a.route==chargear::Route::None)return std::nullopt;
            gear::Place p;p.at=a.at;if(a.route==chargear::Route::Joint)p.local=a.local;return p;});};
        auto run=[&](const std::vector<gear::Wearer>& ws,unsigned n){for(unsigned i=0;i<n;++i)set.tick(world,ws);};
        const unsigned settle=gear::Mirror::CheckEvery*gear::Mirror::StableChecks+10;
        // The player as Sam: the three pieces at Sam's helpers.
        run({{7,samBody,std::nullopt,true,{}}},settle);
        CHECK(w.on(samBody)==3&&w.piece(samBody,"HLP_Backpack")&&w.piece(samBody,"HLP_Hcuf"));
        // Shown as a character (no helpers of its own but the pod's, no cuff joint): the Sam body's copies come off, the
        // backpack hangs on spine 4 with Sam's matrix, the pod on the body's own HLP_Bbp, the cuff on Sam's forearm joint.
        actor.joints[20]="";   // this body has no joint of the cuff's name
        run({{7,character,std::nullopt,true,places(actor)}},settle);
        CHECK(w.on(samBody)==0&&w.on(character)==2);
        {auto* p=w.piece(character,"spine_4");CHECK(p&&p->raw&&near(*p->raw,turned(90,0.02f,-0.15f,0.05f)));}
        {auto* p=w.piece(character,"HLP_Bbp");CHECK(p&&!p->raw);}
        CHECK(!w.piece(character,"HLP_Backpack")&&!w.piece(character,"HLP_Hcuf"));
        {unsigned told=0;for(auto& l:lines)told+=l.find("HLP_Hcuf: this body has no place for it")!=std::string::npos;CHECK(told==1);}
        CHECK(w.creates==5);   // the cuff was never made on the character body
        // The pieces keep their identity (Sam's helper): the cases find the backpack copy on the character body.
        CHECK(set.copyAt(7,"HLP_Backpack")&&w.made.at(set.copyAt(7,"HLP_Backpack")).parent==character);
        // The body goes (a cutscene, a pick changed): its copies come off before it, and nothing is called on them after.
        const unsigned removes=w.removes;
        set.removeBody(character,world);
        CHECK(w.on(character)==0&&w.removes==removes+2);
        set.removeBody(other,world);CHECK(w.removes==removes+2);   // another body: nothing
        // Back as Sam: made again on the Sam body.
        run({{7,samBody,std::nullopt,true,{}}},settle);
        CHECK(w.on(samBody)==3&&w.on(character)==0);
        // No body for now (a character is being made): every copy off, none made.
        run({{7,0,std::nullopt,true,{}}},settle);
        CHECK(w.on(samBody)==0&&set.made(7)==0);
        for(auto& c:w.calls)CHECK(c.empty());
        CHECK(w.calls.empty());
        // A new world forgets the copies on a character body without touching them.
        run({{7,character,std::nullopt,true,places(actor)}},settle);
        CHECK(w.on(character)==2);
        const unsigned before=w.removes;set.tick(world+1,{});CHECK(w.removes==before);
    }
    // ---- the player's own gear on the self body: the pieces with a copy are hidden once, shown again when it stops
    {
        // selfWorn: without cases drawn the backpack stays the porter's own.
        const gear::WornSet worn={{gear::helperHash("HLP_Backpack"),0},{gear::helperHash("HLP_Bbp"),0},{gear::helperHash("HLP_Hcuf"),0}};
        CHECK(chargear::selfWorn(worn,true)==worn);
        const auto noCases=chargear::selfWorn(worn,false);
        CHECK(noCases.size()==2&&noCases[0].helper==gear::helperHash("HLP_Bbp")&&noCases[1].helper==gear::helperHash("HLP_Hcuf"));
        CHECK(chargear::SelfGearKey!=0);
        CHECK(chargear::podFollowsMask("HLP_Bbp")&&!chargear::podFollowsMask("HLP_Backpack")&&!chargear::podFollowsMask(""));
        // The hider against a table of the porter's pieces: entity -> shown (absent: not worn gear).
        std::map<uint64_t,bool> table={{1,true},{2,true},{3,false},{4,true}};std::set<uint64_t> away;   // away: the cargo menu moved it off the porter
        std::vector<std::pair<uint64_t,bool>> writes;
        chargear::SourceHider::Api api;
        api.state=[&](uint64_t e)->std::optional<chargear::SourceHider::State>{auto it=table.find(e);if(it==table.end())return std::nullopt;return chargear::SourceHider::State{it->second,!away.count(e)};};
        api.show=[&](uint64_t e,bool on){writes.push_back({e,on});table[e]=on;};
        chargear::SourceHider h;
        // Standing in: the pieces with a copy (1, 2) and one that is not worn (9) and one already hidden by the game (3).
        h.tick({1,2,3,9},true,api);
        CHECK(!table[1]&&!table[2]&&!table[3]&&table[4]);   // 4 has no copy: it keeps drawing
        CHECK(writes.size()==2&&h.hidden()==2&&h.hides()==2);
        // Nothing is written again while it stays hidden.
        writes.clear();h.tick({1,2,3,9},true,api);CHECK(writes.empty());
        // The game shows one again: hidden again.
        table[2]=true;h.tick({1,2,3,9},true,api);
        CHECK(!table[2]&&writes.size()==1&&h.rehides()==1);
        // A piece that lost its copy is shown again; the one the game hid itself (3) is left alone.
        writes.clear();h.tick({1,3},true,api);
        CHECK(table[2]&&!table[1]&&!table[3]&&writes.size()==1&&h.hidden()==1);
        // The body stops standing in: every piece we hid is back, the game's own hidden one (3) stays hidden.
        writes.clear();h.tick({1,3},false,api);
        CHECK(table[1]&&!table[3]&&writes.size()==1&&h.hidden()==0&&h.restores()==2);
        // The cargo menu moves a piece we hid onto the double: shown again at once, while it is still a source; hidden again when back.
        table[1]=true;h.tick({1},true,api);CHECK(!table[1]);
        away.insert(1);writes.clear();h.tick({1},true,api);CHECK(table[1]&&writes.size()==1&&h.hidden()==0);
        writes.clear();h.tick({1},true,api);CHECK(writes.empty()&&table[1]);   // away: not hidden while it is not his
        away.clear();h.tick({1},true,api);CHECK(!table[1]&&h.hidden()==1);h.tick({1},false,api);CHECK(table[1]);
        // A piece we hid that the game replaced (not readable any more) is never written.
        h.tick({1},true,api);CHECK(!table[1]);table.erase(1);writes.clear();h.tick({1},false,api);CHECK(writes.empty()&&h.hidden()==0);
        // One the game showed again by itself before the restore is not written.
        table[1]=true;h.tick({1},true,api);CHECK(!table[1]);table[1]=true;writes.clear();h.tick({1},false,api);CHECK(writes.empty());
        // A new world: nothing is touched.
        table[1]=true;h.tick({1},true,api);writes.clear();h.forget();h.tick({},false,api);CHECK(writes.empty()&&!table[1]);
    }
    // ---- the own gear on the self body is never solid: each piece that reads solid is switched off, again when it is solid again
    {
        std::map<uint64_t,bool> solid={{11,true},{12,false},{13,true}};   // absent: its class has a switch of its own (unread)
        std::vector<std::pair<uint64_t,bool>> writes;
        chargear::SelfUnsolid::Api api;
        api.solid=[&](uint64_t e)->std::optional<bool>{auto it=solid.find(e);if(it==solid.end())return std::nullopt;return it->second;};
        api.set=[&](uint64_t e,bool on){writes.push_back({e,on});solid[e]=on;};
        chargear::SelfUnsolid u;
        CHECK(u.tick({11,12,13,14,0},api)==2);
        CHECK((writes==std::vector<std::pair<uint64_t,bool>>{{11,false},{13,false}}));   // only the solid ones, only switched off
        CHECK(u.off()==2&&u.switched()==2&&u.unread()==1);
        writes.clear();CHECK(u.tick({11,12,13,14},api)==0&&writes.empty());   // nothing solid: nothing written
        solid[13]=true;   // the game made one solid again (a respawned volume): switched off again
        CHECK(u.tick({11,12,13},api)==1&&(writes==std::vector<std::pair<uint64_t,bool>>{{13,false}}));
        writes.clear();solid[11]=true;CHECK(u.tick({13},api)==0&&writes.empty()&&u.off()==1);   // 11 is no longer worn: forgotten, never written
        chargear::SelfUnsolid::Api none;CHECK(u.tick({11},none)==0&&writes.empty());   // no switch in this build: nothing
    }
    // ---- the own gear on the self body through Mirrors: copies under SelfGearKey follow the body, none on a Sam body
    {
        World w;std::map<uint64_t,gear::Site> sites;const uint64_t world=0x5000,selfBody=0x64000000;
        gear::Mirrors set(w.api(),[&](uint64_t b)->std::optional<gear::Site>{auto it=sites.find(b);if(it==sites.end())return std::nullopt;return it->second;},
                          []{return porterGear();},Image,[&](const std::string&){});
        sites[selfBody]={true,{}};
        const unsigned settle=gear::Mirror::CheckEvery*gear::Mirror::StableChecks+10;
        for(unsigned i=0;i<settle;++i)set.tick(world,{{chargear::SelfGearKey,selfBody,std::nullopt,true,{}}});
        CHECK(w.on(selfBody)==3&&set.made(chargear::SelfGearKey)==3);
        CHECK(set.copyAt(chargear::SelfGearKey,"HLP_Backpack")!=0&&set.copies(chargear::SelfGearKey).size()==3&&set.helpers(chargear::SelfGearKey).size()==3);
        // Listed while only hidden (the clothes change, the game hiding Sam): the copies stay and are hidden with the body; shown
        // again, the same copies show at once, none is made again (live 2026-12-17: remade about 4 s after the body stood in again).
        const unsigned creates=w.creates;
        sites[selfBody]={false,{}};
        for(unsigned i=0;i<settle;++i)set.tick(world,{{chargear::SelfGearKey,selfBody,std::nullopt,true,{}}});
        CHECK(w.on(selfBody)==3&&w.piece(selfBody,"HLP_Backpack")&&!w.piece(selfBody,"HLP_Backpack")->visible&&w.removes==0);
        sites[selfBody]={true,{}};
        set.tick(world,{{chargear::SelfGearKey,selfBody,std::nullopt,true,{}}});
        CHECK(w.on(selfBody)==3&&w.piece(selfBody,"HLP_Backpack")->visible&&w.creates==creates&&w.removes==0);
        CHECK(set.of(chargear::SelfGearKey)&&set.of(chargear::SelfGearKey)->planned()&&set.of(chargear::SelfGearKey)->done());
        // Not listed any more (the body was taken away): the copies come off.
        set.tick(world,{});CHECK(w.on(selfBody)==0&&set.made()==0);
        // A mirror with no plan yet is done() but not planned(): the self body's wait asks for both.
        gear::Mirrors fresh(w.api(),[&](uint64_t b)->std::optional<gear::Site>{auto it=sites.find(b);if(it==sites.end())return std::nullopt;return it->second;},
                            []{return porterGear();},Image,[&](const std::string&){});
        fresh.tick(world,{{chargear::SelfGearKey,selfBody,std::nullopt,true,{}}});
        CHECK(fresh.of(chargear::SelfGearKey)&&fresh.of(chargear::SelfGearKey)->done()&&!fresh.of(chargear::SelfGearKey)->planned());
        fresh.clear();
    }
    // ---- which body the own copies are on: the live self body, standing in or not
    {
        const uint64_t body=0x64000000;
        CHECK(chargear::selfGearBody(true,body,body)==body);
        CHECK(chargear::selfGearBody(true,body,0)==body);          // latching, waiting, the camera inside it, or only hidden: the copies stay
        CHECK(chargear::selfGearBody(false,body,body)==0);         // a setting off: none
        CHECK(chargear::selfGearBody(true,0,0)==0);
    }
    // ---- a new self body's first stand-in waits for its copies, at most WaitMs; never again for that body
    {
        using chargear::SelfWait;const uint64_t a=0x64000000,b=0x65000000;
        SelfWait w;
        CHECK(w.ready(0,true,true,false,0));                       // no body: nothing to wait for
        CHECK(w.ready(a,false,true,false,100));                    // it would not stand in now: the gate decides
        CHECK(!w.ready(a,true,true,false,1000)&&w.waits()==1);     // the porter shows gear, the copies are not made: it waits
        CHECK(!w.ready(a,true,true,false,1000+SelfWait::WaitMs-1)&&w.waits()==1);
        CHECK(w.ready(a,true,true,true,1500)&&w.stood(a)&&w.timeouts()==0&&w.waitedMs()==500);   // made: it stands in
        CHECK(w.ready(a,true,true,false,1600));                    // a gear change in play: it stays (no second wait for that body)
        CHECK(w.ready(a,false,true,false,1700)&&w.ready(a,true,true,false,1800));   // hidden and back (a clothes change): no wait
        // A new body (a load) waits again; nothing worn: no wait.
        CHECK(!w.ready(b,true,true,false,5000)&&!w.stood(b));
        SelfWait none;CHECK(none.ready(a,true,false,false,0)&&none.waits()==0&&none.stood(a));
        // Never made (a refused copy): it stands in after WaitMs, counted.
        CHECK(!w.ready(b,true,true,false,5000+SelfWait::WaitMs-1));
        CHECK(w.ready(b,true,true,false,5000+SelfWait::WaitMs)&&w.timeouts()==1&&w.waits()==2&&w.waitedMs()==SelfWait::WaitMs);
    }
    // ---- a piece with an offset of its own from its helper (the baby in the pod) on a body with a helper of that name: the offset goes
    // to the copy as it is (live 2026-12-16 on a body with helpers of its own: the negated one put it 322 mm from the porter's), scaled by the fit
    {
        constexpr uint64_t BabyPiece=0x9400;
        double shift=0;
        auto nodes=[&shift]{auto n=porterGear();
            n[2].posed=true;n[2].position={10,20,30};n[2].rotation={1,0,0, 0,1,0, 0,0,1};
            gear::Node b=n[2];b.entity=BabyPiece;b.moverVtable=Image+gear::BackpackMoverVtable;b.position={10.10,20.15+shift,29.95};n.push_back(b);return n;};
        for(float scale:{1.0f,0.5f}){
            World w;std::map<uint64_t,gear::Site> sites;const uint64_t world=0x5000,character=0x62000000;
            gear::Mirrors set(w.api(),[&](uint64_t b)->std::optional<gear::Site>{auto it=sites.find(b);if(it==sites.end())return std::nullopt;return it->second;},
                              nodes,Image,[](const std::string&){});
            sites[character]={true,{}};
            const auto s=sam();chargear::Model body;body.joints=samJoints();body.helpers.push_back({"HLP_Bbp",5,at(0,0.2f,0)});
            characters::GearFit fit;fit.scale=scale;
            gear::Places places=[&](const std::string& h)->std::optional<gear::Place>{
                auto a=chargear::anchorFor(h,s,body,fit);if(a.route==chargear::Route::None)return std::nullopt;
                gear::Place p;p.at=a.at;if(a.route==chargear::Route::Joint)p.local=a.local;p.ownHelper=a.route==chargear::Route::Own;p.scale=a.scale;return p;};
            for(unsigned i=0;i<gear::Mirror::CheckEvery*gear::Mirror::StableChecks+10;++i)set.tick(world,{{7,character,std::nullopt,true,places}});
            // Both pieces on HLP_Bbp are on the body's own helper: the pod with no matrix, the baby with its offset as it is.
            unsigned babies=0;
            for(auto& [e,m]:w.made)if(!m.removed&&m.parent==character&&m.helper=="HLP_Bbp"&&m.raw){
                ++babies;
                CHECK(near(*m.raw,at(0.10f*scale,0.15f*scale,-0.05f*scale),1e-4f)&&!m.local);}
            CHECK(babies==1);
            // The offset the porter's baby moves to is followed the same way (a move over 5 mm).
            shift=0.05;
            for(unsigned i=0;i<gear::Mirror::CheckEvery*2;++i)set.tick(world,{{7,character,std::nullopt,true,places}});
            for(auto& [e,m]:w.made)if(!m.removed&&m.parent==character&&m.helper=="HLP_Bbp"&&m.raw)
                CHECK(near(*m.raw,at(0.10f*scale,0.20f*scale,-0.05f*scale),1e-4f)&&!m.local);
            shift=0;
        }
    }
    {   // The porter's own pieces that go: those with a copy, not what hangs on another piece, and his boots.
        std::vector<gear::Piece> plan(4);
        plan[0].source=0x100;plan[0].helper="HLP_Back";plan[0].parent=-1;
        plan[1].source=0x200;plan[1].helper="HLP_Bbp";plan[1].parent=-1;
        plan[2].source=0x300;plan[2].helper="HLP_Back";plan[2].parent=0;
        plan[3].source=0;plan[3].helper="HLP_Back";plan[3].parent=-1;
        CHECK((chargear::ownPieces(plan,{"HLP_Back"},0x900)==std::vector<uint64_t>{0x100,0x900}));
        CHECK((chargear::ownPieces(plan,{"HLP_Back"},0)==std::vector<uint64_t>{0x100}));
        // No copy stands yet: the boots go all the same, the body has shoes of its own.
        CHECK((chargear::ownPieces(plan,{},0x900)==std::vector<uint64_t>{0x900}));
    }
    {   // The load on the back: a case at a hip (4, 5), an arm (2, 3) or in a hand (6, 7) is not part of it; the order stays.
        struct P{uint8_t slot;int n;};
        std::vector<P> load{{1,10},{4,11},{1,12},{2,13},{7,14},{1,15}};
        chargear::keepOnBack(load);
        CHECK(load.size()==3&&load[0].n==10&&load[1].n==12&&load[2].n==15);
        std::vector<P> hips{{4,1},{5,2}};chargear::keepOnBack(hips);CHECK(hips.empty());
    }
    return failures?1:0;
}
