// Product prompt selection, checked presentation and lifecycle, without a game client.
#include "../common/ownkeys.h"
#include "handprompt.h"
#include "codepatch_fake.h"
#include "config.h"
#include "fakexbox.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <limits>
#include <stdexcept>
#include "../common/test_support.h"
using namespace mod;
using namespace handover;
using namespace handprompt;
using namespace hudrow;
namespace {
bool has(const std::vector<std::string>& lines,const std::string& text){for(const auto& l:lines)if(l.find(text)!=std::string::npos)return true;return false;}
std::u16string text(const RowText& t){return {t.begin(),std::find(t.begin(),t.end(),0)};}
cargo::Record record(){cargo::Record r;r.index=5;r.hash=7;r.state=uint32_t(cargo::OnPorter)<<8|cargo::SharedKind;return r;}
const std::array<double,3> here{};
const std::vector<Near> near={{2,{3,0,0},true,"Alex"},{3,{4,0,0},true,"Blair"}};
Choice good(){return choose(std::nullopt,{record()});}
Choice empty(){return choose(std::nullopt,{});}
Entry offer(const std::string& id,const std::string& from,uint64_t to){Entry e;e.id=id;e.state="open";e.from=from;e.to=to;e.hash=7;e.at=here;e.area=1;return e;}
void readOffers(Desk& d,const std::vector<Entry>& entries,uint64_t now){Answer a;a.read=true;a.forme=entries;d.read(a,now);d.step({record()},here,1,now);}
struct Memory : testsup::Memory {
    static constexpr uint64_t B=0x140000000;
    discovery::Sampler sampler(){return discovery::Sampler(reader(),B);}
};
constexpr uint64_t B=Memory::B,U=0x20000000,A=0x21000000,L=0x22000000,P=0x23000000,D=0x24000000,Device=0x25000000,M=0x26000000,H=0x27000000;
struct Hud {
    Memory mem;discovery::Sampler s=mem.sampler();RowNative rows;RowRenderNative native;RowGlyphs glyphs;RowShow producer;RowBoard board;
    unsigned refreshes=0,images=0,texts=0;bool loaded=true,writable=true;
    uint64_t source(int i){return A+RowsAt+RowStride*uint64_t(i);}
    uint64_t item(int i){return L+RenderStride*uint64_t(i);}
    uint64_t glyph(int i,int j){return 0x30000000+0x1000*uint64_t(2*i+j);}
    Hud(){
        mem.put(B+HudGlobal,U);mem.put(U+HudActionSource,A);mem.put(A+ActSpecialMode,int32_t(0));
        mem.put(L,B+RowLogicVtable);mem.put(L+RenderSource,A);mem.put(L+0xc0,int32_t(0));
        mem.put(P+PadInput,D);mem.put(D+PlayByte,uint8_t(1));mem.put(D+InputDevice,Device);mem.put(Device+InputSourceAt,uint8_t(1));
        for(unsigned k=0;k<235;++k)mem.put(P+0x173f4+4*k,k);
        mem.put(U+0x3c8,M);mem.put(M+0x20,M+0x100);mem.put(M+0x2c,uint32_t(16));
        mem.put(H+8,int32_t(2));
        for(int i=0;i<RowCount;++i){
            mem.put(source(i)+RowToken,uint32_t(i<2?0:100+i));mem.put(source(i)+RowActive,uint8_t(i>=2));
            mem.put(item(i)+RenderToken,uint32_t(i<2?0:100+i));mem.put(item(i)+RenderActive,uint8_t(1));
            for(int j=0;j<2;++j){
                const uint64_t e=0x40000000+0x1000*uint64_t(2*i+j);
                mem.put(item(i)+(j?RenderCaution:RenderText),e);mem.put(e,B+TextVtable);mem.put(e+TextString,H);
                const uint64_t g=glyph(i,j);mem.put(item(i)+RenderGlyph+0x90*j,g);mem.put(g,B+ImageVtable);
                mem.put(g+8,uint64_t(i*2+j));mem.put(g+16,uint64_t(17));mem.put(g+0x28,uint64_t(0x50000000));
                mem.put(g+FadeAt,j?0.0f:1.0f);mem.put(g+FadeAt+4,0.0f);
            }
            mem.put(item(i)+RenderString,H);
        }
        rows.add=[this](uint64_t a,int i,const Header& h){CHECK(a==A&&i>=0&&i<RowCount);for(size_t k=0;k<h.size();++k)mem.put(source(i)+k,h[k]);mem.put(source(i)+RowActive,uint8_t(1));};
        rows.remove=[this](uint64_t a,int i){CHECK(a==A&&i>=0&&i<RowCount);mem.put(source(i)+RowActive,uint8_t(0));};
        rows.available=[this](uint64_t,int i,uint8_t b){CHECK(b==0);mem.put(source(i)+RowAvailable,b);};
        rows.executed=rows.feedback=[](uint64_t,int,uint8_t){};rows.progress=[](uint64_t,int,float){};
        native.text=[this](uint64_t,const RowText& t){CHECK(t[0]);++texts;};native.nativeText=[](uint64_t,uint64_t){};
        native.key=[this](uint64_t,const std::array<uint32_t,4>& binding){CHECK(binding==keyboardBinding(0x6b));return loaded?uint64_t(0x60000000):0;};
        native.image=[this](uint64_t e,uint64_t){CHECK(e==glyph(0,0));++images;};
        native.hideGlyph=[this](uint64_t e){if(!writable)return false;mem.put(e+FadeAt,0.0f);mem.put(e+FadeAt+4,0.0f);return true;};
        native.restoreFade=[this](uint64_t e,const Fade& f){mem.put(e+FadeAt,f[0]);mem.put(e+FadeAt+4,f[1]);return true;};
    }
    RowPicture picture(){RowPicture p;p.play=true;p.world=1;return p;}
    void produce(const RowRequest& q){producer.step(s,B,P,q,picture(),rows,board);}
    void cache(){for(int i=0;i<RowCount;++i)mem.put(item(i)+RenderToken,mem.get<uint32_t>(source(i)+RowToken));}
    std::string render(const RowRequest& q){glyphs.restore(s,B,native);return renderPair(s,B,L,q,picture(),native,glyphs,rows,[this]{++refreshes;});}
    bool active(int i){return mem.get<uint8_t>(source(i)+RowActive);}
};
}
int main(){
    // Exact text, distance in game axes, eligible cargo, fresh nearest selection and keyboard-only H.
    Desk desk(1,"a");auto d=decide(desk,good(),near,here,1);
    CHECK(d.kind==Kind::Giver&&d.heading==u"Alex"&&d.action==u"Hand Over Cargo");
    CHECK(decide(desk,empty(),near,here,1).kind==Kind::None);
    CHECK(decide(desk,good(),{},here,1).kind==Kind::None);
    for(uint8_t src:{0,3,4,5,6,7})CHECK(decide(desk,good(),near,here,src).kind==Kind::None);
    CHECK(decide(desk,good(),near,here,1,false).kind==Kind::None);
    CHECK(decide(desk,good(),{{2,{0,0,4},true,"Z"}},here,1).heading==u"Z");
    CHECK(decide(desk,good(),{{2,{0,0,4.01},true,"Z"}},here,1).kind==Kind::None);
    CHECK(decide(desk,good(),{{2,{0,0,1},false,"Z"}},here,1).kind==Kind::None);
    CHECK(decide(desk,good(),{{2,{std::numeric_limits<double>::quiet_NaN(),0,0},true,"Z"}},here,1).kind==Kind::None);
    CHECK(decide(desk,good(),{{2,{1,0,0},true,"Zo\xc3\xab"}},here,1).heading==u"Zoë");
    CHECK(decide(desk,good(),{{2,{1,0,0},true,"Alex",3}},here,1).heading==u"Alex · 3 cases");
    CHECK(decide(desk,good(),{{2,{1,0,0},true,"Alex",1}},here,1).heading==u"Alex · 1 case");
    CHECK(decide(desk,good(),{{2,{1,0,0},true,"Alex",0}},here,1).heading==u"Alex · 0 cases");
    CHECK(!caseCount(std::nullopt));CHECK(caseCount(carry::Summary{})==0);
    carry::Summary cases(2);cases[0].count=3;cases[1].count=2;CHECK(caseCount(cases)==5);
    cases.resize(carry::MaxEntries);CHECK(!caseCount(cases));
    auto q=request(d,17);CHECK(q.on&&q.gen==17&&q.details&&q.vk==0x48&&q.keyboardOnly&&q.strict);
    CHECK(!q.glyphOff&&q.detail.glyphOff&&text(q.text)==u"Hand Over Cargo"&&text(q.detail.text)==u"Alex");
    CHECK(!request(Decision{},18).on);
    {using namespace common;ownkeys::use(ownkeys::parse("hand_over=6"));CHECK(request(d,17).vk=='6');ownkeys::use(ownkeys::usual());CHECK(request(d,17).vk==0x48);}   // the key chosen in the launcher is the one drawn
    auto offered=desk.press(good(),nearest(here,near),here,1,100);
    CHECK(offered.say.size()==1&&offered.say[0].op==Op::Offer&&offered.say[0].to==2);
    CHECK(decide(desk,good(),near,here,1).kind==Kind::None); // Asking does not withdraw yet.
    desk.answered(reply(offered.say[0],200,"{\"id\":\"o1\",\"state\":\"open\"}"),101);
    d=decide(desk,empty(),{},here,1);CHECK(d.kind==Kind::Withdraw&&d.heading==u"Offered to Alex"&&d.action==u"Take Back");
    // A told offer wins over an own open offer; named-to-me wins over a newer general offer.
    const auto directed=offer("in1","Blair",1),general=offer("in2","Casey",0);
    readOffers(desk,{directed},200);readOffers(desk,{directed,general},300);
    d=decide(desk,empty(),{},here,1);CHECK(d.kind==Kind::Taker&&d.heading==u"Cargo from Blair"&&d.action==u"Take Cargo");
    CHECK(decide(desk,empty(),{},here,3).kind==Kind::None);
    // EDSInputDeviceType: 1 QWERTY and 2 AZERTY are keyboards; 0 (none) is not.
    CHECK(decide(desk,empty(),{},here,2).kind==Kind::Taker&&decide(desk,empty(),{},here,0).kind==Kind::None);
    auto accepted=desk.press(empty(),std::nullopt,here,1,301);CHECK(accepted.say.size()==1&&accepted.say[0].op==Op::Accept&&accepted.say[0].id=="in1");
    // The next general offer is selected, then his own withdrawal, using the same press selection.
    CHECK(decide(desk,empty(),{},here,1).heading==u"Cargo from Casey");
    desk.press(empty(),std::nullopt,here,1,302);
    auto withdrawn=desk.press(empty(),std::nullopt,here,1,303);CHECK(withdrawn.say.size()==1&&withdrawn.say[0].op==Op::Withdraw&&withdrawn.say[0].id=="o1");
    Desk newest(1,"b");readOffers(newest,{offer("a","Older",0)},10);readOffers(newest,{offer("a","Older",0),offer("b","Newer",0)},11);
    CHECK(decide(newest,good(),near,here,1).heading==u"Cargo from Newer");
    CHECK(newest.press(good(),nearest(here,near),here,1,12).say.front().id=="b");
    Desk untold(1,"u");Answer ans;ans.read=true;ans.forme={offer("a","Not told",1)};untold.read(ans,100);
    CHECK(decide(untold,empty(),{},here,1).kind==Kind::None);
    // Refreshed input can select another player when H is actually pressed.
    Desk fresh(1,"f");CHECK(decide(fresh,good(),near,here,1).name=="Alex");
    CHECK(fresh.press(good(),nearest({4,0,0},near),{4,0,0},1,100).say.front().to==3);
    // Native producer suppresses controller requests independently of the tick's decision.
    {Hud h;h.produce(q);CHECK(h.active(0)&&h.active(1)&&h.active(2));
     h.mem.put(Device+InputSourceAt,uint8_t(3));h.produce(q);CHECK(!h.active(0)&&!h.active(1)&&h.active(2));}
    // Success, missing H, a missing member and a glyph failure: pair rollback preserves every native row.
    {Hud h;h.produce(q);h.cache();CHECK(h.render(q).empty()&&h.images==1&&h.texts==4);
     CHECK(h.mem.get<float>(h.glyph(1,0)+FadeAt)==0&&h.mem.get<float>(h.glyph(0,0)+FadeAt)==1);
     h.loaded=false;CHECK(!h.render(q).empty()&&!h.active(0)&&!h.active(1)&&h.active(2)&&h.refreshes==1);
     CHECK(h.mem.get<float>(h.glyph(1,0)+FadeAt)==1);}
    {Hud h;h.produce(q);h.cache();h.mem.put(h.item(0)+RenderToken,uint32_t(100));
     CHECK(!h.render(q).empty()&&!h.active(0)&&!h.active(1)&&h.active(2));}
    {Hud h;h.produce(q);h.cache();h.writable=false;CHECK(!h.render(q).empty()&&!h.active(0)&&!h.active(1)&&h.active(2));}
    // A bounded, typed read of the same input source as the native producer.
    {Memory m;auto s=m.sampler();constexpr uint64_t porter=0x60000000,ctl=0x61000000,st=0x62000000,act=0x63000000;
     CHECK(inputSource(s,B,porter)==SourceNone);
     m.put(porter+0x5460,ctl);m.put(ctl,B+0x3d6f488);m.put(ctl+0x54a0,st);m.put(st,B+0x3d82348);
     m.put(st+0x828,act);m.put(act,B+0x3d82080);m.put(act+0x60,P);m.put(P+PadInput,D);m.put(D+InputDevice,Device);m.put(Device+InputSourceAt,uint8_t(1));
     CHECK(inputSource(s,B,porter)==1);m.put(Device+InputSourceAt,uint8_t(3));CHECK(inputSource(s,B,porter)==3);
     m.put(st,B+0x3d82349);CHECK(inputSource(s,B,porter)==SourceNone);}
    // The Xbox build: the player-action object's vtable is its own (0x4484c98), not the pinned one's place; the rest of the chain is shared.
    {auto img=std::make_unique<fakexbox::Image>();const uint64_t at=img->at_;const auto& b=img->sampler.base;
     auto W=[&](uint64_t a,uint64_t v){for(unsigned i=0;i<8;++i)img->mem[a-at+i]=uint8_t(v>>(8*i));};
     constexpr uint64_t porter=0x6000000,ctl=0x6100000,st=0x6200000,act=0x6300000,pad=0x6400000,inp=0x6500000,dev=0x6600000;
     W(at+porter+0x5460,at+ctl);W(at+ctl,b+game::DSPlayerController::Vtable);W(at+ctl+0x54a0,at+st);W(at+st,b+game::DSPlayerState::Vtable);
     W(at+st+0x828,at+act);W(at+act+0x60,at+pad);W(at+pad+PadInput,at+inp);W(at+inp+InputDevice,at+dev);img->mem[dev+InputSourceAt]=3;
     W(at+act,at+0x4484c98);CHECK(inputSource(img->sampler,b,at+porter)==3);
     W(at+act,b+ActionVtableRva);CHECK(inputSource(img->sampler,b,at+porter)==SourceNone);}
    // Controller lifecycle uses injected installation/teardown; logs only changes and minute reminders.
    {Prompt p;unsigned installs=0,stops=0;RowHook hook;hook.install=[&](RowBoard&){++installs;return std::string();};hook.uninstall=[&]{++stops;};p.bind(hook);
     Desk clean(1,"x");auto wanted=decide(clean,good(),near,here,1);RowPicture pic;pic.play=true;pic.world=1;
     CHECK(has(p.tick(true,wanted,pic,100),"none: waiting"));auto rq=p.board().request();CHECK(rq.on&&rq.details);
     RowEvent stale;stale.kind=RowEvent::Refused;stale.why="older producer refusal";p.board().push(stale);
     p.board().appearance({rq.gen,true,{}});CHECK(has(p.tick(true,wanted,pic,101),"shows giver Alex")&&p.showing());
     CHECK(p.tick(true,wanted,pic,102).empty()&&installs==1);
     p.board().appearance({rq.gen,false,"H unavailable"});CHECK(has(p.tick(true,wanted,pic,103),"none: H unavailable")&&!p.showing());
     CHECK(p.tick(true,wanted,pic,104).empty());CHECK(has(p.tick(true,wanted,pic,60103),"still not drawn: H unavailable"));
     CHECK(has(p.tick(false,wanted,pic,60104),"none: disabled")&&stops==1&&!p.board().request().on);
     CHECK(!has(p.tick(false,wanted,pic,120104),"still"));
     p.tick(true,wanted,pic,120105);CHECK(installs==2);pic.world=2;
     CHECK(has(p.tick(true,wanted,pic,120106),"none: world changed")&&stops==2&&!p.board().request().on);
     p.tick(true,wanted,pic,120107);CHECK(installs==3);pic.play=false;p.tick(true,wanted,pic,120108);CHECK(stops==3);
     pic.play=true;p.tick(true,wanted,pic,120109);p.tick(true,Decision{},pic,120110);CHECK(stops==4);
     p.tick(true,wanted,pic,120111);p.stop("shutdown",120112);CHECK(stops==5&&!p.showing());}
    {Prompt p;RowHook h;h.install=[](RowBoard&){return "pin mismatch";};p.bind(h);RowPicture pic;pic.play=true;pic.world=1;
     Desk clean(1,"x");auto wanted=decide(clean,good(),near,here,1);
     CHECK(has(p.tick(true,wanted,pic,1),"none: pin mismatch")&&!p.showing()&&!p.board().request().on);
     CHECK(p.tick(true,wanted,pic,2).empty());CHECK(has(p.tick(true,wanted,pic,60001),"still not drawn: pin mismatch"));}
    {Prompt p;unsigned stops=0;RowHook h;h.install=[](RowBoard&){return std::string();};
     h.uninstall=[&]{if(++stops==1)throw std::runtime_error("write denied");};p.bind(h);
     RowPicture pic;pic.play=true;pic.world=1;Desk clean(1,"c");auto wanted=decide(clean,good(),near,here,1);
     p.tick(true,wanted,pic,1);CHECK(has(p.stop("off",2),"HUD cleanup refused: write denied")&&!p.showing()&&!p.board().request().on);
     CHECK(has(p.tick(true,wanted,pic,3),"cleanup completed")&&stops==2);
     p.tick(true,wanted,pic,4);CHECK(p.board().request().on);p.stop("off",5);CHECK(stops==3);}
    // Every patch write can refuse: restore the producer call, vtable and stub, including a partial installation.
    for(unsigned fail=0;fail<=3;++fail){Memory m;auto s=m.sampler();
        auto put=[&](uint64_t at,const uint8_t* b,size_t n){for(size_t i=0;i<n;++i)m.put(at+i,b[i]);};
        put(B+RowSite-7,RowSiteBytes,sizeof RowSiteBytes);
        for(size_t i=0;i<12;++i)m.put(B+RowStub+i,uint8_t(0xcc));
        put(B+RowProducer,RowProducerBytes,sizeof RowProducerBytes);put(B+RowAdd,RowAddBytes,sizeof RowAddBytes);
        put(B+RowAvail,RowAvailBytes,sizeof RowAvailBytes);put(B+RowExec,RowExecBytes,sizeof RowExecBytes);
        put(B+RowFeedback,RowFeedbackBytes,sizeof RowFeedbackBytes);put(B+RowProgress,RowProgressBytes,sizeof RowProgressBytes);
        put(B+RowRemove,RowRemoveBytes,sizeof RowRemoveBytes);
        for(const auto& p:RenderPins)put(B+p.rva,p.bytes.data(),p.bytes.size());
        m.put(B+RowUpdateSlot,B+RowUpdate);
        mod::codepatch::MapMemory code(m.bytes);code.failAt=int(fail)-1;mod::hotload::PatchTable table;mod::codepatch::Group group("hudrow",code,table);
        if(!fail){m.put(B+RowSite,uint8_t(0));CHECK(!patchHooks(s,B,123,456,group).empty()&&code.writes==0);m.put(B+RowSite,uint8_t(0xe8));}
        const auto why=patchHooks(s,B,123,456,group);
        if(fail){CHECK(why.find("write at")!=std::string::npos);CHECK(checkRowSite(s,B).empty()&&checkRowRenderer(s,B).empty()&&table.all().empty());}
        else CHECK(why.empty()&&m.get<uint64_t>(B+RowUpdateSlot)==456&&m.get<uint8_t>(B+RowStub)==0x48);
    }
    // Config defaults follow group_handover; a custom hand-over key never changes the H glyph.
    {const std::string cfg=R"({"server":"127.0.0.1","provider":"game","session":123,"required":true,"nickname":"test","player_id":7,"discovery_sha256":"9d5306d7eb2f5d3135c63accc3e74b8f9b029f9d76112a6aae4a38fdbb4edd2b","slot":0,"relay":"127.0.0.1:49100","relay_key":"room","relay_mode":"broadcast","others":2,"online_server":"http://127.0.0.1:49100/a/auth/ds","strand_token":"abcDEF123","strand_notices":true,"game_thread":true,"puppet_probe":true,"group_handover":true)";
     CHECK(parseConfig(cfg+"}").handoverPrompt);CHECK(!parseConfig(cfg+",\"handover_prompt\":false}").handoverPrompt);
     CHECK(parseConfig(cfg+",\"handover_prompt\":true}").handoverPrompt);}
    std::puts(failures?"handprompt FAILED":"handprompt tests ok");return failures?1:0;
}
