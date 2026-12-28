#include "askbox.h"
#include "hudcover.h"
#include <algorithm>
namespace mod::askbox {
namespace {
std::string trimmed(std::string s){
    while(!s.empty()&&(s.back()==' '||s.back()=='\n'))s.pop_back();
    size_t at=0;while(at<s.size()&&(s[at]==' '||s[at]=='\n'))++at;
    return s.substr(at);}
std::string plain(const std::u16string& t){   // line by line: a page has several
    std::string o;for(size_t at=0;at<=t.size();){const size_t e=std::min(t.find(u'\n',at),t.size());o+=(at?"\n":"")+hudcover::plain(t.substr(at,e-at));at=e+1;}
    return o;}
bool ends(const std::string& s,const std::string& e){return s.size()>=e.size()&&s.compare(s.size()-e.size(),e.size(),e)==0;}
}
Parts parts(const std::string& all){
    Parts p;std::string t=trimmed(all);
    // The brackets a language writes: ( ) or the wide ones of Chinese and Japanese.
    for(const auto& [open,shut]:{std::pair<std::string,std::string>{"(",")"},{"\xEF\xBC\x88","\xEF\xBC\x89"}}){
        if(!ends(t,shut))continue;
        const auto at=t.rfind(open);if(at==std::string::npos)continue;
        const auto in=t.substr(at+open.size(),t.size()-shut.size()-at-open.size());
#ifndef MUTANT_ASKBOX_ANY_BRACKET
        if(in.empty()||in[0]<'0'||in[0]>'9'||in.size()>16)continue;      // "(at Lake Knot City)" belongs to the sentence
#endif
        p.left=in;t=trimmed(t.substr(0,at));break;}
    const auto line=t.find('\n');
    if(line!=std::string::npos){p.head=trimmed(t.substr(0,line));t=trimmed(t.substr(line));}
    p.text=t;return p;}
void Box::ask(Whose w,std::string text,std::vector<std::string> rows,size_t start,uint64_t now){
    whose_=w;text_=std::move(text);rows_=std::move(rows);row_=rows_.empty()?0:std::min(start,rows_.size()-1);askedAt_=now;
    up_=true;seen_=cancelled_=given_=false;chosen_=-1;}
bool Box::key(Key k,uint64_t now){
    if(!up_)return false;
#ifndef MUTANT_ASKBOX_NO_QUIET
    if((k==Key::Enter||k==Key::Back)&&now<askedAt_+QuietMs)return false;
#endif
    const size_t n=std::max<size_t>(1,rows_.size());
    if(k==Key::Up){row_=(row_+n-1)%n;return true;}
    if(k==Key::Down){row_=(row_+1)%n;return true;}
    if(k==Key::Back){cancelled_=true;up_=false;return true;}
    chosen_=int(row_);up_=false;return true;}
bool Box::pick(size_t row,uint64_t now){
    if(!up_||row>=rows_.size()||now<askedAt_+QuietMs)return false;
    row_=row;return key(Key::Enter,now);}
bool Box::over(size_t row){if(!up_||row>=rows_.size()||row==row_)return false;row_=row;return true;}
void Box::drawn(bool here,bool yes,uint64_t now){
    if(!up_||seen_)return;
    if(!here)askedAt_=now;
    else if(yes)seen_=true;
#ifndef MUTANT_ASKBOX_UNSEEN
    else if(now>=askedAt_+UnseenMs){up_=false;nativeTill_=now+NativeMs;}   // whoever asked asks again, and gets the game's
#endif
}
unsigned Box::take(){
    if(up_||given_||whose_==Whose::None)return dialog::NoAnswer;
    given_=true;return chosen_>=0?unsigned(chosen_):dialog::Dismissed;}
overlay::Question Box::picture() const {
    overlay::Question q;if(!up_)return q;
    q.on=true;auto p=parts(text_);q.head=std::move(p.head);q.text=std::move(p.text);q.left=std::move(p.left);q.rows=rows_;q.row=row_;
    q.keys={{pad_?"A":"Enter","Choose"},{pad_?"B":"Esc","Not now"}};
    if(rows_.size()<2)q.keys={{pad_?"A":"Enter","Close"}};
    return q;}
dialog::Api over(dialog::Api native,std::shared_ptr<Box> box,Way way){
    dialog::Api a=native;const auto mine=[box,way]{return way.able()&&!box->native(way.now());};
    a.free=[box,mine,way,free=native.free]{return !box->up()&&(!mine()||way.here())&&(free?free():mine());};
    a.open=[box,mine,way,open=native.open](const dialog::Request& r){
        if(!mine())return open&&open(r);
        if(box->up()||r.rows.empty()||!way.here())return false;
        std::vector<std::string> rows;for(auto& x:r.rows)rows.push_back(plain(x));
        box->ask(Whose::Page,plain(r.body),std::move(rows),r.start,way.now());return true;};
    a.showing=[box,showing=native.showing]{return (box->up()&&box->of(Whose::Page))||(showing&&showing());};
    a.take=[box,take=native.take]{
        if(box->of(Whose::Page))if(const auto v=box->take();v!=dialog::NoAnswer)return v;
        return take?take():dialog::NoAnswer;};
    return a;}
namespace {
class Either final : public storydialog::Port {
public:
    Either(std::unique_ptr<storydialog::Port> native,std::shared_ptr<Box> box,Way way):native_(std::move(native)),box_(std::move(box)),way_(std::move(way)){}
    std::string open(const std::vector<std::u16string>& rows,const std::u16string& title,bool overMenu) override {
        mine_=way_.able()&&!box_->native(way_.now());
        if(!mine_)return native_?native_->open(rows,title,overMenu):"no card can be drawn here now";
        if(box_->up()||!way_.here()){const bool up=box_->up();mine_=false;return up?"another question is up":"he has something else before him";}
        std::vector<std::string> names;for(auto& r:rows)names.push_back(plain(r));
        const size_t last=names.empty()?0:names.size()-1;                // the safe answer stands last (storydialog.h)
        box_->ask(Whose::Story,plain(title),std::move(names),last,way_.now());return {};}
    bool retitle(const std::u16string& title) override {
        if(!mine_)return native_&&native_->retitle(title);
        if(!has())return false;
        box_->retext(plain(title));return true;}
    void close() override {if(!mine_){if(native_)native_->close();}else if(has())box_->close();}
    void restore() override {if(native_)native_->restore();}
    storydialog::Seen seen() override {
        if(!mine_)return native_?native_->seen():storydialog::Seen{};
        storydialog::Seen s;if(!box_->of(Whose::Story))return s;
        s.up=box_->up();s.current=s.up&&box_->seen();s.chosen=box_->chosen();s.cancelled=box_->cancelled();return s;}
    // The card has a hold of its own on the player's controls.
    bool lockControls() override {return locked_=!mine_&&native_&&native_->lockControls();}
    void unlockControls() override {if(locked_&&native_)native_->unlockControls();locked_=false;}
private:
    bool has() const {return box_->up()&&box_->of(Whose::Story);}
    std::unique_ptr<storydialog::Port> native_;std::shared_ptr<Box> box_;Way way_;bool mine_=false,locked_=false;
};
}
std::unique_ptr<storydialog::Port> over(std::unique_ptr<storydialog::Port> native,std::shared_ptr<Box> box,Way way){
    return std::make_unique<Either>(std::move(native),std::move(box),std::move(way));}
}
