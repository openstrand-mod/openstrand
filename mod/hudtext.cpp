#include "hudtext.h"
#include <algorithm>
#include <array>
#include <cstring>
namespace mod::hudtext {
Item itemFor(const Place& p,size_t row){
    Item i;i.anchor=p.anchor;i.x=p.x;
#ifndef MUTANT_HUDTEXT_ROWPOS
    i.y=p.y+p.rowHeight*float(row);
#else
    i.y=p.y;
#endif
    i.width=p.width;i.height=p.rowHeight;i.fontSize=p.fontSize;i.layer=p.layer;return i;}

Item blockItem(const Place& p,size_t block,bool multi){
    Item i;i.anchor=p.anchor;i.x=p.x;
    const size_t L=p.linesPerBlock?p.linesPerBlock:1;
    i.y=multi?p.y+p.rowHeight*float(L*block):p.y;
    i.width=p.width;i.height=p.rowHeight*float(block==0?std::max(L,FallbackLines):L);i.fontSize=p.fontSize;i.layer=p.layer;return i;}

std::vector<uiprobe::Write> textWrites(const Item& it){
    using namespace uiprobe;
    std::vector<Write> w;
    auto put=[&](uint64_t at,auto v){std::vector<uint8_t> b(sizeof v);std::memcpy(b.data(),&v,sizeof v);w.push_back({at,b});};
    put(TrRefs,RefCount);
    put(TrSnap,uint32_t(it.anchor));
    put(TrPosition,std::array<float,3>{it.x,it.y,0.f});
    put(TrSize,std::array<int32_t,2>{int32_t(it.width),int32_t(it.height)});
    put(TrFontSize,int32_t(it.fontSize>0&&it.fontSize<200?it.fontSize:26));
    put(TrMode,uint32_t(2));                                                     // WordWrap
#ifndef MUTANT_HUDTEXT_ALIGN
    put(TrAlign,uint8_t(1));                                                     // Left
#else
    put(TrAlign,uint8_t(2));
#endif
    return w;}

std::u16string withoutColour(const std::u16string& t){
    std::u16string out;
    for(size_t i=0;i<t.size();){
        if(t.compare(i,7,u"<color ")==0||t.compare(i,8,u"</color>")==0){const size_t e=t.find(u'>',i);if(e!=std::u16string::npos){i=e+1;continue;}}
        out+=t[i++];}
    return out;}
std::u16string escape(const std::u16string& in){
    std::u16string out;out.reserve(in.size());
    for(size_t i=0;i<in.size();++i){
        const char16_t c=in[i];
        if(c>=0xd800&&c<0xdc00){if(i+1<in.size()&&in[i+1]>=0xdc00&&in[i+1]<0xe000){out+=c;out+=in[++i];}continue;}   // a pair, or a lone high half
        if(c>=0xdc00&&c<0xe000)continue;                                                                             // a lone low half
#ifndef MUTANT_HUDTEXT_ESCAPE
        if(c==u'<'){out+=u"&lt;";continue;}
#endif
        if(c<0x20||c==0x7f){out+=u' ';continue;}
        out+=c;}
    return out;}
std::u16string escape(const std::string& s){
    std::u16string u;
    for(size_t i=0;i<s.size();){
        const unsigned char c=static_cast<unsigned char>(s[i]);
        uint32_t cp=0;size_t n=0;
        if(c<0x80){cp=c;n=1;}
        else if(c>=0xc2&&c<0xe0){cp=c&0x1f;n=2;}
        else if(c>=0xe0&&c<0xf0){cp=c&0x0f;n=3;}
        else if(c>=0xf0&&c<0xf5){cp=c&0x07;n=4;}
        else{++i;continue;}
        if(i+n>s.size()){++i;continue;}
        bool ok=true;for(size_t k=1;k<n;++k){const unsigned char d=static_cast<unsigned char>(s[i+k]);if((d&0xc0)!=0x80){ok=false;break;}cp=(cp<<6)|(d&0x3f);}
        if(!ok||(n==3&&cp<0x800)||(n==4&&(cp<0x10000||cp>0x10ffff))||(cp>=0xd800&&cp<0xe000)){++i;continue;}
        i+=n;
        if(cp<0x10000)u+=char16_t(cp);else{cp-=0x10000;u+=char16_t(0xd800+(cp>>10));u+=char16_t(0xdc00+(cp&0x3ff));}}
    return escape(u);}
bool validName(const std::string& n){
    if(n.empty()||n.size()>40)return false;
    for(char c:n)if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'))return false;
    return true;}

// A part: raw is what goes into the string, visible what a reader counts. plain: a text that may be cut (no tags in it).
void Line::put(const std::u16string& raw,size_t visible,bool plain){
    if(out_.size()+raw.size()<=maxRaw_&&visible_+visible<=maxVisible_){out_+=raw;visible_+=visible;return;}
    truncated_=true;
    if(!plain)return;
    // Cut, never in the middle of an entity (&lt;), and end with two dots.
    const size_t room=std::min(maxVisible_>visible_?maxVisible_-visible_:0,maxRaw_>out_.size()?maxRaw_-out_.size():0);
    if(room<3)return;
    std::u16string cut;size_t seen=0;
    for(size_t i=0;i<raw.size()&&seen+2<room;){
        size_t n=1;if(raw.compare(i,4,u"&lt;")==0)n=4;
        else if(raw[i]>=0xd800&&raw[i]<0xdc00&&i+1<raw.size())n=2;
        if(cut.size()+n+2>room&&n>1)break;
        cut.append(raw,i,n);i+=n;++seen;}
    out_+=cut;out_+=u"..";visible_+=seen+2;}
Line& Line::text(const std::u16string& t){
    if(truncated_||t.empty())return *this;
    // Visible characters: an entity counts one, a surrogate pair one.
    size_t v=0;for(size_t i=0;i<t.size();++i){if(t.compare(i,4,u"&lt;")==0)i+=3;else if(t[i]>=0xd800&&t[i]<0xdc00&&i+1<t.size())++i;++v;}
    put(t,v,true);return *this;}
Line& Line::text(const std::string& utf8){return text(escape(utf8));}
Line& Line::colour(const std::string& name,const std::string& utf8){
    const std::u16string body=escape(utf8);
    if(!validName(name)){return text(body);}
    if(truncated_||body.empty())return *this;
    size_t v=0;for(size_t i=0;i<body.size();++i){if(body.compare(i,4,u"&lt;")==0)i+=3;else if(body[i]>=0xd800&&body[i]<0xdc00&&i+1<body.size())++i;++v;}
    std::u16string raw=u"<color name=";for(char c:name)raw+=char16_t(c);raw+=u">";raw+=body;raw+=u"</color>";
    if(out_.size()+raw.size()<=maxRaw_&&visible_+v<=maxVisible_){out_+=raw;visible_+=v;return *this;}
    return text(body);}   // too long with its tags: the text alone, cut if need be
Line& Line::glyph(const std::string& name){
    if(!validName(name)||truncated_)return *this;
    std::u16string raw=u"<ds-ficon name=";for(char c:name)raw+=char16_t(c);raw+=u">";
    put(raw,2,false);return *this;}
Line& Line::icon(const std::string& name){
    if(!validName(name)||truncated_)return *this;
    std::u16string raw=u"<icon name=";for(char c:name)raw+=char16_t(c);raw+=u">";
    put(raw,2,false);return *this;}

namespace {
// A row over the cap: its tags removed, then cut (a half tag is never left in).
std::u16string cap(const std::u16string& t){
    if(t.size()<=MaxRawChars)return t;
    std::u16string plain;bool in=false;
    for(char16_t c:t){if(c==u'<'){in=true;continue;}if(c==u'>'&&in){in=false;continue;}if(!in)plain+=c;}
    if(plain.size()>MaxRawChars){plain.resize(MaxRawChars-2);plain+=u"..";}
    return plain;}
}
Panel::Panel(Place place,size_t rows,Backend backend):place_(place),be_(std::move(backend)){
    if(place_.blocks){
        if(!place_.linesPerBlock)place_.linesPerBlock=1;
        maxRows_=place_.blocks*place_.linesPerBlock;if(maxRows_>rows)maxRows_=rows;   // rows beyond the blocks are not drawn
        rows_.resize(std::min(place_.blocks,MaxRows));}
    else{rows_.resize(std::min(rows,MaxRows));maxRows_=rows_.size();}}
void Panel::want(std::vector<std::u16string> rows){
    if(rows.size()>maxRows_)rows.resize(maxRows_);
#ifndef MUTANT_HUDTEXT_CUT
    for(auto& r:rows)r=cap(r);
#endif
    std::lock_guard<std::mutex> g(m_);wanted_=std::move(rows);}
Stats Panel::stats() const {std::lock_guard<std::mutex> g(m_);return stats_;}
uint64_t Panel::canvas() const {std::lock_guard<std::mutex> g(m_);return canvas_;}
std::vector<std::u16string> Panel::shown() const {
    std::lock_guard<std::mutex> g(m_);std::vector<std::u16string> out;
    for(auto& r:rows_)out.push_back(r.el&&r.shown?r.text:std::u16string());
    return out;}
namespace {
std::u16string join(const std::vector<std::u16string>& rows,size_t from,size_t to){
    std::u16string out;
    for(size_t i=from;i<to;++i){if(i>from)out+=u"<br>";out+=rows[i];}
    return out;}
}
// Block mode: the text of each block now. Before the layout is proven, one block takes as many whole rows as fit; after, block b
// is rows [b*L, (b+1)*L), the last lines dropped until it fits. A block is never cut inside a tag.
std::vector<std::u16string> Panel::blocksLocked() const {
    std::vector<std::u16string> out(rows_.size());
    size_t n=wanted_.size();while(n&&wanted_[n-1].empty())--n;   // trailing empty rows are nothing
    if(!n)return out;
    if(!multi_){
        size_t k=1;
        while(k<n&&k<FallbackLines&&join(wanted_,0,k+1).size()<=MaxBlockChars)++k;
        out[0]=join(wanted_,0,k);   // a row is at most MaxRawChars (want), so the first always fits
        return out;}
    const size_t L=place_.linesPerBlock;
    for(size_t b=0;b<out.size();++b){
        const size_t from=b*L;if(from>=n)break;
        size_t to=std::min(from+L,n);
        while(to>from+1&&join(wanted_,from,to).size()>MaxBlockChars)--to;
        out[b]=join(wanted_,from,to);}
    return out;}
void Panel::apply(uint64_t canvas){
    std::lock_guard<std::mutex> g(m_);++stats_.applies;
    if(!canvas)return;
#ifndef MUTANT_HUDTEXT_REBUILD
    if(canvas!=canvas_){
        // A new HUD canvas: the old elements went with the old one. Dropped without a call, made again when wanted.
        if(canvas_)++stats_.rebuilds;
        for(auto& r:rows_)r=Row{};
        multi_=false;canvas_=canvas;}
#else
    canvas_=canvas;
#endif
    std::vector<std::u16string> blocks;if(place_.blocks)blocks=blocksLocked();
    for(size_t i=0;i<rows_.size();++i){
        Row& r=rows_[i];
        const std::u16string empty;const std::u16string& text=place_.blocks?blocks[i]:(i<wanted_.size()?wanted_[i]:empty);
#ifndef MUTANT_HUDTEXT_GONE
        if(r.el&&!be_.alive(r.el,place_.layer)){++stats_.gone;r=Row{};}
#endif
        if(text.empty()){
#ifndef MUTANT_HUDTEXT_HIDE
            if(r.el&&r.shown){be_.show(r.el,false);r.shown=false;++stats_.hides;}
#endif
            continue;}
        if(!r.el){
#ifndef MUTANT_HUDTEXT_CAP
            if(stats_.made>=MaxMade){++stats_.refused;continue;}
#endif
            r.el=be_.make(place_.blocks?blockItem(place_,i,multi_):itemFor(place_,i));
            if(!r.el){++stats_.refused;continue;}
            ++stats_.made;r.shown=true;r.text.clear();}
#ifndef MUTANT_HUDTEXT_DIFF
        const bool changed=text!=r.text;
#else
        const bool changed=true;
#endif
        // Text first, then the row appears: a row shown again never flashes what it said before.
#ifndef MUTANT_HUDTEXT_ORDER
        if(changed){be_.setText(r.el,text);r.text=text;++stats_.sets;}
        if(!r.shown){be_.show(r.el,true);r.shown=true;++stats_.shows;}
#else
        if(!r.shown){be_.show(r.el,true);r.shown=true;++stats_.shows;}
        if(changed){be_.setText(r.el,text);r.text=text;++stats_.sets;}
#endif
        if(place_.blocks&&r.el)++r.age;
    }
    // The first block drawn a few frames and moved off the identity transform: positions work, the other blocks may be made.
#ifndef MUTANT_HUDTEXT_PLACED
    if(place_.blocks>1&&!multi_&&be_.placed&&rows_[0].el&&rows_[0].shown&&rows_[0].age>=3&&be_.placed(rows_[0].el)){multi_=true;++stats_.multi;}}
#else
    if(place_.blocks>1&&!multi_&&rows_[0].el&&rows_[0].shown&&rows_[0].age>=3){multi_=true;++stats_.multi;}}
#endif
void Panel::clear(){
    std::lock_guard<std::mutex> g(m_);wanted_.clear();multi_=false;
    for(auto& r:rows_){if(r.el&&be_.alive(r.el,place_.layer))be_.destroy(r.el,place_.layer);r=Row{};}}
}
