// The questions of the mod on a card of the overlay (askbox.h): when one can be there, who has the keys meanwhile, and its place in the picture.
#include "runtime.h"
#include "askbox.h"
#include "cardhands.h"
namespace mod_runtime {
#ifndef _WIN32
#pragma GCC visibility push(hidden)
#endif
namespace {constexpr unsigned NoKey=0xff;constexpr uint64_t PaintedMs=600;}   // NoKey: none of the mod's own keys counts while he is asked
struct Runtime::AskCard {
    std::shared_ptr<mod::askbox::Box> box=std::make_shared<mod::askbox::Box>();mod::cardhands::Hands hands;uint64_t paintedAt=0;bool dirty=false,was=false,noted=false;unsigned board=0;
};
Runtime::AskCard& Runtime::askCard(){if(!askCardIs)askCardIs=std::make_shared<AskCard>();return *askCardIs;}
bool Runtime::askUp() const {return askCardIs&&askCardIs->box->up();}
bool Runtime::askFresh(){return askCardIs&&std::exchange(askCardIs->dirty,false);}
// In the world with the picture to himself; what he is asked meanwhile waits.
bool Runtime::askHere(){
    return inWorldNow()&&!inEvent&&!pauseOnlyNow&&!terminalNow&&!photoModeNow&&!vitalsSeen.dead&&!vitalsSeen.caught&&!talkView()&&!filmOn()&&!tourAt&&!spectating()&&!chatTyping.load()&&!flyWriting&&
        !groupMenuShown()&&!(finder&&finder->shown())&&!(quickWheel&&quickWheel->open())&&!(helpPage&&helpPage->shown())&&!(jobBoard&&jobBoard->shown())&&!(debugPanel&&debugPanel->isOpen())&&!(flyEditing&&(flyReturn!=FlyReturn::No||(flyHand&&flyHand->open())));}
mod::askbox::Way Runtime::askWay(){
    return {[this]{return config.overlay&&mod::overlay::trouble().empty();},[this]{return askHere();},[]{return mod::nowMs();}};}
mod::dialog::Api Runtime::askPages(mod::dialog::Api native){return mod::askbox::over(std::move(native),askCard().box,askWay());}
std::unique_ptr<mod::storydialog::Port> Runtime::askStory(std::unique_ptr<mod::storydialog::Port> native){return mod::askbox::over(std::move(native),askCard().box,askWay());}
void Runtime::askFrame(){if(askCardIs)askCardIs->hands.frame();}
void Runtime::askStop(){if(askCardIs){askCardIs->box->close();askCardIs->hands.release();if(listKey.load()==NoKey)listKey=0;}}
void Runtime::tickAskCard(uint64_t now){
    if(!askCardIs)return;
    auto& a=*askCardIs;auto& b=*a.box;auto& h=a.hands;const bool here=b.up()&&askHere();
    b.drawn(here,mod::overlay::drawing()&&now<a.paintedAt+PaintedMs,now);
    if(b.native(now)&&!a.noted){a.noted=true;note("ASK the overlay does not draw: the game's dialogue asks\n");}
    // In the editor the flight has the keys and the mouse already: his keys are read there.
    const bool take=here&&b.up()&&!flyEditing;
    if(take!=h.held()){
        if(take&&!h.locks()&&sampler)h.lock(mod::dialog::nativeLock(*sampler,0x4d41534b));   // 'MASK'
        h.hold(take,chatBox&&chatBox->typing());if(take)listKey=NoKey;else if(listKey.load()==NoKey)listKey=0;}
    using P=mod::cardhands::Press;using K=mod::askbox::Key;const auto pad=flyPad().buttons;auto did=h.look(pad,rawKeyDown);
    if(here&&flyEditing){
        constexpr std::pair<unsigned,P> Board[]={{0x26,P::Up},{0x28,P::Down},{0x0d,P::Enter},{0x1b,P::Back}};unsigned held=0;
        for(unsigned i=0;i<std::size(Board);++i)if(tapped(Board[i].first)){held|=1u<<i;if(!(a.board&1u<<i))did.keys.push_back({Board[i].second});}
        a.board=held;}
    if(b.up()&&here){
        const auto z=mod::overlay::size();const auto l=mod::overlay::QuestionLayout::of(float(z.first?z.first:1920),float(z.second?z.second:1080),b.rows());
        if(did.pointed){a.dirty=true;for(size_t i=0;i<b.rows();++i)if(l.row(i).has(did.x,did.y))b.over(i);}
        if(did.click)for(size_t i=0;i<b.rows();++i)if(l.row(i).has(did.x,did.y)){b.hands(false);a.dirty|=b.pick(i,now);break;}
        for(auto& k:did.keys){
            b.hands(k.pad);
            if(k.is==P::Digit)a.dirty|=b.pick(k.digit-1,now);
            else if(k.is==P::Up||k.is==P::Left)a.dirty|=b.key(K::Up,now);
            else if(k.is==P::Down||k.is==P::Right)a.dirty|=b.key(K::Down,now);
            else if(k.is==P::Enter)a.dirty|=b.key(K::Enter,now);
            else if(k.is==P::Back)a.dirty|=b.key(K::Back,now);}}
    if(b.up()!=a.was){a.was=b.up();a.dirty=true;
        if(b.up()){const auto q=b.picture();std::string t="ASK "+(q.head.empty()?q.text:q.head)+" |";for(auto& r:q.rows)t+=" <"+r+">";note((t+"\n").c_str());}
        else note(("ASK closed: "+(b.chosen()>=0?"answer "+std::to_string(b.chosen()+1):std::string(b.cancelled()?"put off":"taken back"))+"\n").c_str());}
    if(!b.up()&&h.held()){h.hold(false,chatBox&&chatBox->typing());if(listKey.load()==NoKey)listKey=0;}
    h.settle(pad,rawKeyDown,now);}
void Runtime::askPaint(mod::overlay::Scene& scene,std::string& key,uint64_t now){
    if(!askCardIs||!askCardIs->box->up()||!askHere())return;
    auto& a=*askCardIs;a.paintedAt=now;scene.question=a.box->picture();const auto& q=scene.question;
    if(!flyEditing){scene.play=true;scene.hint={};scene.cursor=a.hands.cursor();scene.cx=a.hands.x();scene.cy=a.hands.y();}
    key+=(key.empty()?"ask|":"+ask|")+std::to_string(q.row)+q.left+q.keys[0].first+q.text;}
#ifndef _WIN32
#pragma GCC visibility pop
#endif
}
