#include "flyedit.h"
#include "shotkinds.h"
#include "signkinds.h"
#include "../common/utf8.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
namespace mod::flyedit {
namespace {
std::string num(double v){char b[32];std::snprintf(b,sizeof b,"%.2f",v);return b;}
std::string place(const Point& p){return num(p.x)+" "+num(p.y)+" "+num(p.z);}
std::string low(const std::string& s){return unicode::small(s);}
bool ownFile(const std::string& id){return id.rfind("kit:",0)==0||id.rfind("do:open draft-",0)==0;}   // a card of the player's own, which he can delete
bool Buttons::* const Every[]={&Buttons::act,&Buttons::remove,&Buttons::copy,&Buttons::left,&Buttons::right,&Buttons::next,&Buttons::prev,&Buttons::more,&Buttons::fewer,&Buttons::open,&Buttons::write,
    &Buttons::undo,&Buttons::redo,&Buttons::play,&Buttons::leave,&Buttons::home,&Buttons::add,&Buttons::around,&Buttons::join,&Buttons::keep,&Buttons::map,&Buttons::after,&Buttons::before,&Buttons::share,&Buttons::help,&Buttons::larger,&Buttons::smaller};
}
Wish::Step Wish::step(bool keeps,uint64_t now,uint64_t most){
    if(keeps){if(!since)since=now?now:1;kept=now;}
    else if(!since||now>=kept+SettleMs){since=0;return Step::Open;}
#ifndef MUTANT_FLYEDIT_WISH_STAYS
    if(now>=since+most){since=0;return Step::Over;}
#endif
    return Step::Wait;
}
Hand::Hand(std::vector<Item> items,std::vector<std::string> bar):items_(std::move(items)){
    for(auto& i:items_)if(std::find(shelves_.begin(),shelves_.end(),i.shelf)==shelves_.end())shelves_.push_back(i.shelf);
    for(auto& b:bar)if(itemOf(b)&&bar_.size()<BarSlots)bar_.push_back(b);
    for(auto& i:items_)if(bar_.size()<BarSlots&&std::find(bar_.begin(),bar_.end(),i.id)==bar_.end())bar_.push_back(i.id);}
void Hand::mine(std::vector<Item> mine){
    const std::string on=shelf_<shelves_.size()?shelves_[shelf_]:std::string();
    items_.erase(std::remove_if(items_.begin(),items_.end(),[](const Item& i){return i.shelf==Mine;}),items_.end());shelves_.erase(std::remove(shelves_.begin(),shelves_.end(),std::string(Mine)),shelves_.end());
    if(!mine.empty()&&!shelves_.empty()){for(auto& i:mine)i.shelf=Mine;items_.insert(items_.end(),mine.begin(),mine.end());shelves_.insert(shelves_.begin()+1,Mine);}
    for(auto& b:bar_)if(!itemOf(b)&&!items_.empty()){b=items_.front().id;for(auto& i:items_)if(i.id.find(':')==std::string::npos&&std::find(bar_.begin(),bar_.end(),i.id)==bar_.end()){b=i.id;break;}}   // one that is gone
    shelf_=0;for(size_t i=0;i<shelves_.size();++i)if(shelves_[i]==on)shelf_=i;
    const size_t n=cards().size();if(card_>=n)card_=n?n-1:0;}
void Hand::share(std::vector<Item> v){
    const std::string on=shelf_<shelves_.size()?shelves_[shelf_]:std::string();
    items_.erase(std::remove_if(items_.begin(),items_.end(),[](const Item& i){return i.shelf==Share||i.shelf==Placed;}),items_.end());for(const char* n:{Share,Placed})shelves_.erase(std::remove(shelves_.begin(),shelves_.end(),std::string(n)),shelves_.end());
    bool placed=false,share=false;for(auto& i:v){const bool p=i.id.rfind("do:see ",0)==0;i.shelf=p?Placed:Share;(p?placed:share)=true;}
    items_.insert(items_.end(),v.begin(),v.end());if(placed)shelves_.push_back(Placed);if(share)shelves_.push_back(Share);
    shelf_=0;for(size_t i=0;i<shelves_.size();++i)if(shelves_[i]==on)shelf_=i;
    const size_t n=cards().size();if(card_>=n)card_=n?n-1:0;}
const Item* Hand::itemOf(const std::string& id) const {for(auto& i:items_)if(i.id==id)return &i;return nullptr;}
size_t Hand::look() const {
    const auto* i=itemOf(item());if(!i||i->looks.empty())return 0;
    const auto l=look_.find(i->id);return std::min(l==look_.end()?i->shown:l->second,i->looks.size()-1);}
std::string Hand::held() const {const auto* i=itemOf(item());return i&&!i->looks.empty()?i->looks[look()]:item();}
int Hand::facing(const Aim& a){
    const double x=a.from.x-a.at.x,z=a.from.z-a.at.z;if(std::hypot(x,z)<0.5)return 0;   // from right above: north
    const int d=int(std::lround(std::atan2(x,z)*180/3.14159265358979/TurnDegrees))*int(TurnDegrees);return (d+360)%360;}
// Placed once, and what was at hand before is back: a whole job, and a camera, which stands where he looks from.
bool Hand::once(const std::string& id){return id.rfind("start:",0)==0||id==shotkinds::Asset;}
std::string Hand::view(const Aim& a){
    const double x=a.at.x-a.from.x,y=a.at.y-a.from.y,z=a.at.z-a.from.z;const int yaw=(int(std::lround(std::atan2(x,z)*180/3.14159265358979))%360+360)%360,up=int(std::lround(std::atan2(y,std::hypot(x,z))*180/3.14159265358979));
    return place(a.from)+" "+std::to_string(yaw)+" "+std::to_string(up);}
void Hand::hold(const std::string& id){
    if(!itemOf(id))return;
    for(size_t i=0;i<bar_.size();++i)if(bar_[i]==id){slot_=i;return;}
    if(bar_.empty()){bar_.push_back(id);slot_=0;return;}
    if(once(id)){if(!once(bar_[slot_]))before_=bar_[slot_];}
    bar_[slot_]=id;}
void Hand::lend(const std::string& id){if(!itemOf(id)||item()==id||bar_.empty())return;if(std::find(bar_.begin(),bar_.end(),id)!=bar_.end()){hold(id);return;}back();lentFor_=item();lent_=id;bar_[slot_]=id;}
void Hand::back(){if(!lent_.empty())for(auto& b:bar_)if(b==lent_){b=lentFor_;break;}lent_.clear();}
// A press, and while it is held again and again after a moment.
bool Hand::pressed(bool now,bool was,Repeat& r,uint64_t t) const {
    if(!now)return false;
    if(!was){r.since=r.at=t;return true;}
    if(t<r.since+RepeatFirstMs||t<r.at+RepeatMs)return false;
    r.at=t;return true;
}
std::vector<std::string> Hand::stop(){
    std::vector<std::string> l;if(dragging_)l.push_back("drag end");
    holding_=dragging_=help_=false;copyAt_=0;was_=Buttons();held_=all();return l;}
Buttons Hand::all(){Buttons b;for(auto k:Every)b.*k=true;return b;}
// ---- The catalogue ----
std::vector<const Item*> Hand::cards() const {
    std::vector<const Item*> v;const auto s=low(search_);
    if(s.empty()){for(auto& i:items_)if(shelf_<shelves_.size()&&i.shelf==shelves_[shelf_])v.push_back(&i);return v;}
    // Names that begin with it first, then those that have it somewhere, then what only its shelf or its line speaks of.
    auto in=[&](const std::string& t){return low(t).find(s)!=std::string::npos||(words_&&low(words_(t)).find(s)!=std::string::npos);};   // as he reads it, or in English
    auto first=[&](const std::string& t){return low(t).rfind(s,0)==0||(words_&&low(words_(t)).rfind(s,0)==0);};
    std::vector<const Item*> named,rest;
    for(auto& i:items_)if(first(i.name))v.push_back(&i);else if(in(i.name))named.push_back(&i);else if(in(i.shelf)||in(i.text))rest.push_back(&i);
    v.insert(v.end(),named.begin(),named.end());v.insert(v.end(),rest.begin(),rest.end());
    return v;}
void Hand::open(bool on){
    if(on==open_)return;
    open_=on;search_.clear();
    if(!on)return;
    // Where the thing in the hand is.
    if(const auto* i=itemOf(item()))for(size_t s=0;s<shelves_.size();++s)if(shelves_[s]==i->shelf)shelf_=s;
    card_=0;const auto l=cards();for(size_t i=0;i<l.size();++i)if(l[i]->id==item())card_=i;}
void Hand::key(Key k){
    if(!open_)return;
    const size_t n=cards().size(),c=CatalogueColumns;
    auto shelf=[&](size_t to){search_.clear();shelf_=to%shelves_.size();card_=0;};
    switch(k){
    case Key::Close:if(!search_.empty()){search_.clear();card_=0;}else open(false);return;
    case Key::Erase:if(!search_.empty()){search_=unicode::cut(search_,search_.size()-1);card_=0;}return;   // a whole last character
    case Key::ShelfNext:if(!shelves_.empty())shelf(shelf_+1);return;
    case Key::ShelfBefore:if(!shelves_.empty())shelf(shelf_+shelves_.size()-1);return;
    case Key::Take:{const auto l=cards();if(card_<l.size()){if(l[card_]->id.rfind("do:",0)==0)taken_=l[card_]->id;else hold(l[card_]->id);open(false);}return;}
    case Key::Left:if(card_)--card_;return;
    case Key::Right:if(card_+1<n)++card_;return;
    case Key::Up:if(card_>=c)card_-=c;return;
    case Key::Down:if(card_+c<n)card_+=c;else if(n&&card_/c<(n-1)/c)card_=n-1;return;}   // into a short last row
}
void Hand::type(char32_t c){if(open_&&unicode::shows(c)&&unicode::characters(search_)<24&&!(search_.empty()&&c==' ')){unicode::append(search_,c);card_=0;}}
void Hand::point(size_t shelf,size_t card){
    if(!open_)return;
    if(shelf<shelves_.size()&&(shelf!=shelf_||!search_.empty())){search_.clear();shelf_=shelf;card_=0;}
    if(card<cards().size())card_=card;}
namespace {
Point hangs(const Air& a){return {a.at.x,a.at.y+a.up,a.at.z};}
double apart(const Point& a,const Point& b){return std::sqrt((a.x-b.x)*(a.x-b.x)+(a.y-b.y)*(a.y-b.y)+(a.z-b.z)*(a.z-b.z));}
}
Out Hand::begin(const Aim& aim){
    Out out;if(!aim.found){out.say="Point at the ground to play from there.";return out;}
    out.lines=stop();out.leave=Leave::PlayWhole;return out;}
// ---- The buttons ----
Out Hand::step(const Buttons& given,const Aim& aim,const Seen& seen,uint64_t now){
    Buttons b=given;
#ifndef MUTANT_FLYEDIT_HELD_COUNTS
    for(auto k:Every){held_.*k=held_.*k&&given.*k;if(held_.*k)b.*k=false;}
#endif
    Out out;const Buttons w=was_;was_=b;
    if(open_){   // the catalogue has the buttons: the same ones, as its keys
        if(b.home&&!w.home){open(false);out.lines=stop();out.leave=Leave::ToSam;return out;}
        const bool x=b.next!=b.prev,wx=w.next!=w.prev,y=b.more!=b.fewer,wy=w.more!=w.fewer;
        if(pressed(x,wx,moveX_,now))key(b.next?Key::Right:Key::Left);
        if(pressed(y,wy,moveY_,now))key(b.more?Key::Up:Key::Down);
        if(b.right&&!w.right)key(Key::ShelfNext);
        if(b.left&&!w.left)key(Key::ShelfBefore);
        {const auto l=cards();if(card_>=l.size()||l[card_]->id!=doomed_)doomed_.clear();}
        if(b.act&&!w.act)key(Key::Take);
        else if(b.play&&!w.play&&card_<cards().size()&&cards()[card_]->id.rfind("start:",0)==0){key(Key::Take);return begin(aim);}
        else if(b.remove&&!w.remove){const auto l=cards();if(card_<l.size()&&ownFile(l[card_]->id)){const std::string id=l[card_]->id;if(doomed_==id){doomed_.clear();out.lines.push_back("forget "+id);}else doomed_=id;}}   // twice: the first press asks
        else if((b.leave&&!w.leave)||(b.open&&!w.open))open(false);
        if(!open_)stop();
        return out;}
    if(seen.first!=rowOf_){rowOf_=seen.first;row_=0;if(seen.chosen)job_=false;}
    if(row_>=seen.settings.size())row_=seen.settings.empty()?0:seen.settings.size()-1;
    if(b.home&&!w.home){out.lines=stop();out.leave=Leave::ToSam;return out;}
    if(b.help&&!w.help)help_=!help_;
    if(b.larger&&!w.larger)out.size=1;else if(b.smaller&&!w.smaller)out.size=-1;
    if((b.leave&&!w.leave)||(b.play&&!w.play))copyAt_=0;   // a copy button still down: nothing comes of it any more
    if(b.leave&&!w.leave){   // one step back
        if(help_){help_=false;return out;}
        if(dragging_||holding_){out.lines=stop();return out;}
        if(job_){job_=false;return out;}
        if(seen.chosen){out.lines.push_back("sel none");return out;}
        out.lines=stop();out.leave=Leave::ToSam;return out;}
    if(b.play&&!w.play){
        if(b.add&&seen.enemies){out.lines=stop();out.leave=Leave::PlayChosen;return out;}
        if(b.add&&!aim.found){out.say="Point at the ground to play from there.";return out;}
#ifndef MUTANT_FLYEDIT_WHOLE_WAITS
        if(whole()&&(b.add||seen.blank))return begin(aim);
#endif
        out.lines=stop();out.leave=b.add?Leave::PlayHere:Leave::Play;return out;}
    // ---- The one button: place, or pick up and drag ----
    if(b.act&&!w.act){
        if(b.add){if(!aim.thing.empty())out.lines.push_back("seladd "+aim.thing);else if(seen.row&&aim.found)out.lines.push_back("row "+place(aim.at));else out.say=seen.chosen>1?"Point at a thing to choose it as well.":"Choose a thing first: Ctrl and click makes a row from it to there.";}
        else if(item()==shotkinds::Asset){out.lines.push_back("put "+item()+" "+view(aim));if(!before_.empty())bar_[slot_]=before_;}   // whatever he points at: that is what it shows
        else if(!aim.thing.empty()){out.lines.push_back("sel "+aim.thing);holding_=!aim.stays;floats_=aim.air.on;grabbed_=last_=floats_?hangs(aim.air):aim.at;}
        else if(aim.air.on&&!item().empty())out.lines.push_back("put "+held()+" "+place(aim.air.at)+" "+std::to_string(aim.air.yaw)+" "+std::to_string(aim.air.tilt)+" "+std::to_string(aim.air.up));   // before him, in the air
        else if(!aim.found)out.say="Point at the ground to place it.";
        else if(!item().empty()){const auto* i=itemOf(item());out.lines.push_back("put "+held()+" "+place(aim.at)+((i&&!i->looks.empty())||item()==signkinds::Asset?" "+std::to_string(facing(aim)):std::string()));
            if(once(item()))placed();   // a whole job: placed once, and not dragged
            else if(item().rfind("scene:",0)!=0){holding_=true;floats_=false;grabbed_=last_=aim.at;}}   // held on: it follows the aim
    }else if(b.act&&holding_&&(floats_?aim.air.on:aim.found)){
        const Point to=floats_?hangs(aim.air):aim.at;const double from=floats_?apart(to,dragging_?last_:grabbed_):route::ground(to,dragging_?last_:grabbed_);
        // A press is not a drag: the hand has to move first, or a click would shift the thing under it.
#ifndef MUTANT_FLYEDIT_CLICK_DRAGS
        if(!dragging_&&from>=DragMetres){dragging_=true;out.lines.push_back("drag begin");dragAt_=0;}
#else
        if(!dragging_){dragging_=true;out.lines.push_back("drag begin");dragAt_=0;}
#endif
        if(dragging_&&now>=dragAt_+DragEveryMs&&(!dragAt_||from>0.05)){out.lines.push_back(floats_?"airto "+place(aim.air.at)+" "+std::to_string(aim.air.up):"moveto "+place(aim.at));last_=to;dragAt_=now;}
    }else if(!b.act&&holding_){
#ifndef MUTANT_FLYEDIT_DRAG_OPEN
        if(dragging_)out.lines.push_back("drag end");
#endif
        holding_=dragging_=false;}
    if(dragging_)return out;   // one thing at a time
    // ---- The others ----
    if(b.open&&!w.open){open(true);stop();return out;}
    if(b.share&&!w.share&&!shelves_.empty()&&shelves_.back()==Share){open(true);shelf_=shelves_.size()-1;card_=0;stop();return out;}
    if(b.remove&&!w.remove){
        if(!aim.thing.empty())out.lines.push_back("sel "+aim.thing);
        if(!aim.thing.empty()||seen.chosen)out.lines.push_back("del");else out.say="Point at something to delete it.";}
    // On a controller the copy button held makes a row; let go before that, it is a copy.
    const bool canRow=b.slow&&seen.row&&aim.link==Link::No;bool copy=b.copy&&!w.copy;
    if(copy&&canRow){copyAt_=now;copy=false;}
    if(copyAt_&&b.copy&&now>=copyAt_+RowHeldMs){copyAt_=0;if(aim.found&&aim.thing.empty())out.lines.push_back("row "+place(aim.at));else out.say="Point at the ground where the row should end.";}
    else if(copyAt_&&!b.copy){copyAt_=0;copy=true;}
    if(copy){
        if(aim.link!=Link::No&&!aim.thing.empty())out.lines.push_back("link "+aim.thing);
        else if(!seen.chosen)out.say="Choose something to copy first.";
        else if(!aim.found)out.say="Point at the ground to place the copy.";
        else out.lines.push_back("dup "+place(aim.at));}
    if(b.write&&!w.write){out.write=true;if(seen.chosen&&row_<seen.settings.size()&&!seen.settings[row_].write.empty())out.lines.push_back("set field "+seen.settings[row_].write);}   // the words of this row
    if(b.around&&!w.around){
        if(!aim.found)out.say="Point at the ground: everything around it is chosen.";
        else{around_=now<aroundAt_+2500&&around_>0&&around_<160?around_*2:20;aroundAt_=now;out.lines.push_back("selnear "+place(aim.at)+" "+num(around_));}}
    if(b.join&&!w.join){if(seen.chosen<2)out.say="Choose two things or more first: hold Ctrl and click.";else out.lines.push_back(seen.grouped?"ungroup":"group");}
    if(b.map&&!w.map)out.look=Out::Look::Map;
    if((b.after&&!w.after)||(b.before&&!w.before)){out.lines.push_back(b.after?"sel next":"sel prev");out.look=Out::Look::Chosen;}
    if(b.keep&&!w.keep){if(!seen.chosen)out.say="Choose what to keep first.";else out.keep=true;}
    if(b.undo&&!w.undo)out.lines.push_back("undo");
    if(b.redo&&!w.redo)out.lines.push_back("redo");
    const bool settings=seen.chosen||job_;const size_t bar=bar_.size();
    auto along=[&](bool on){if(bar)slot_=(slot_+(on?1:bar-1))%bar;};
    if(pressed(b.left!=b.right,w.left!=w.right,turn_,now)){if(seen.chosen)out.lines.push_back(std::string("turn ")+(b.left?"-":"")+num(TurnDegrees));else along(b.right);}
    if(pressed(b.next!=b.prev,w.next!=w.prev,value_,now)){
        if(const auto* i=itemOf(item());!settings&&i&&i->looks.size()>1)look_[i->id]=(look()+(b.next?1:i->looks.size()-1))%i->looks.size();
        else if(!settings)along(b.next);
        else if(row_<seen.settings.size()&&!seen.settings[row_].write.empty()){out.lines.push_back("set field "+seen.settings[row_].write);out.write=true;return out;}
        else if(row_<seen.settings.size()){const auto& l=b.next?seen.settings[row_].more:seen.settings[row_].less;if(!l.empty())out.lines.push_back(l);}}
    if(pressed(b.more!=b.fewer,w.more!=w.fewer,rows_,now)){
        const size_t n=seen.settings.size();
        if(!settings){job_=true;row_=0;}                                   // nothing chosen: the job's own settings
        else if(n)row_=(row_+(b.fewer?1:n-1))%n;}
    return out;
}
Hand::Hints Hand::hints(const Aim& aim,const Seen& seen,bool pad) const {
    Hints h;auto key=[&](const char* p,const char* k,const std::string& what){if(*(pad?p:k))h.keys.push_back({pad?p:k,what});};
    if(open_){{const auto l=cards();if(card_<l.size()&&ownFile(l[card_]->id)){key("A","Enter","take it");key("X","Delete",doomed_==l[card_]->id?"once more: it is deleted":"delete it");if(l[card_]->shelf==Share)key("LB RB","Tab","shelf");key("B","Esc","close");return h;}
        key("A","Enter","take it");if(card_<l.size()&&l[card_]->id.rfind("start:",0)==0)key("Start","Ctrl Enter","play it");}key("LB RB","Tab","shelf");key("","A-Z","search");key("B","Esc","close");return h;}
    const auto* i=itemOf(item());
    if(dragging_){h.action="Let go to leave it here";h.able=true;return h;}
    if(i&&i->id==shotkinds::Asset){h.action="Place it here: it sees what you see";h.able=true;}
    else if(!aim.thing.empty()){h.action=aim.stays?"Choose":"Pick up";h.able=true;}
    else if(!aim.found&&!aim.air.on)h.action="No ground here";
    else if(i){h.action="Place "+i->name+(i->looks.size()>1?", "+std::to_string(look()+1)+" of "+std::to_string(i->looks.size()):std::string());h.able=true;}
    if(seen.chosen){
        key("D-pad","Arrows","settings");key("LB RB","Z X","turn");
        key("Y","C",aim.films&&aim.link==Link::On?aim.beaten?"shown once they are beaten":"shown when that happens":aim.films&&aim.link==Link::Off?"no longer shown then":aim.moves&&aim.link==Link::On?aim.beaten?"moves once they are beaten":"moves when someone gets there":aim.moves&&aim.link==Link::Off?"no longer told from there":aim.link==Link::On?aim.beaten?"comes once the chosen are beaten":"comes when someone gets there":aim.link==Link::Off?"no longer comes from there":"copy");
        key("X","Right click","delete");if(seen.words!="name")key("","N",seen.words);if(seen.enemies)key("","Ctrl Enter",seen.enemies>1?"try only these":"try only this");if(seen.chosen>1)key("","J",seen.grouped?"take apart":"join");if(seen.row&&aim.thing.empty())key("Y held","Ctrl click","a row to here");key("L3","","undo");key("","H","all keys");key("B","Esc","done");return h;}
    if(job_){key("D-pad","Arrows","change the rules");key("B","Esc","done");return h;}
    if(i&&i->looks.size()>1)key("D-pad","Arrows","another one");
    if(whole())key(seen.blank?"Start":"","Ctrl Enter","play it");
    key("Back","Tab","catalogue");key("LB RB","1-9","at hand");key("D-pad up","","rules");key("R3","","from above");key("L3","Backspace","undo");if(!whole()||!seen.blank)key("Start","Enter","play");key("","P","publish, save");key("","H","all keys");key("B","Esc","back to Sam");
    return h;
}
std::vector<Hand::Sheet> Hand::sheets(){
    return {
        {"Fly",{{"W A S D","fly; with Shift faster, with Ctrl slower"},{"E  Q","up, down"},{"M","the whole job from above, and back"},{"PgDn PgUp","to the next thing, the one before"},{"+  -","larger or smaller words on the screen"}}},
        {"Build",{{"Left click","place; pick up, held: drag"},{"Tab","the catalogue, type to search"},{"1 - 9","take from the bar"},{"Arrows","the rules, or another look of the piece"},{"Backspace","undo"},{"Ctrl Y","redo"}}},
        {"What you have chosen",{{"Arrows","its settings"},{"Z  X","turn"},{"C","copy; on an enemy: when it comes"},{"Right click","delete"},{"N","its name or its message"},{"Ctrl click","choose one more; on the ground: a row to there"},{"V","choose all around, again: further"},{"J","join, take apart"},{"K","keep as a thing of your own"}}},
        {"The job",{{"Enter","play it"},{"Ctrl Enter","play from here, or only the chosen enemies"},{"P","publish, save, open, build together"},{"Esc","one step back, at last to Sam"}}}};
}
std::string Hand::text(const Aim& aim,const Seen& seen,bool pad) const {
    const auto h=hints(aim,seen,pad);std::string s;
    if(open_){const auto l=cards();s=(search_.empty()?shelf_<shelves_.size()?shelves_[shelf_]:std::string():"Search: "+search_)+"\n"+(card_<l.size()?l[card_]->name+": "+l[card_]->text:std::string("nothing found"))+"\n";}
    else{const auto* i=itemOf(item());s="In your hand: "+(i?i->name:std::string("nothing"))+"\n"+(pad?"A":"Click")+": "+h.action+"\n";}
    for(size_t k=0;k<h.keys.size();++k)s+=(k?"   ":"")+h.keys[k].first+" "+h.keys[k].second;
    return s;
}
}
