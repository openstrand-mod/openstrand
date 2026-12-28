#pragma once
// The game's own HUD, out of the way while the mod's building view is drawn over the picture. Everything the game draws there hangs from one
// element, the root of the normal layer; its own call hides it with all that is under it, and shows it again as it was. Only inside a HUD
// update (uinative::hudTapOn), as the game itself changes its HUD. Pure: the caller reads and calls.
#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
namespace mod::hudcover {
// A line of the game's info log as plain UTF-8: its markup left out, a broken character as "?".
inline std::string plain(const std::u16string& t){
    std::string o;bool tag=false;
    for(size_t i=0;i<t.size();++i){uint32_t c=t[i];
        if(c=='<'&&t.find(u'>',i)!=std::u16string::npos){tag=true;continue;}
        if(tag){if(c=='>')tag=false;continue;}
        if(c>=0xd800&&c<0xdc00&&i+1<t.size()&&t[i+1]>=0xdc00&&t[i+1]<0xe000)c=0x10000+((c-0xd800)<<10)+(t[++i]-0xdc00);
        else if(c>=0xd800&&c<0xe000)c='?';
        if(c<0x20)c=' ';
        if(c<0x80)o+=char(c);
        else if(c<0x800){o+=char(0xc0|c>>6);o+=char(0x80|(c&63));}
        else if(c<0x10000){o+=char(0xe0|c>>12);o+=char(0x80|((c>>6)&63));o+=char(0x80|(c&63));}
        else{o+=char(0xf0|c>>18);o+=char(0x80|((c>>12)&63));o+=char(0x80|((c>>6)&63));o+=char(0x80|(c&63));}}
    return o;}
// The same for a text of several lines: they stay apart.
inline std::string plainLines(const std::u16string& t){
    std::string o;for(size_t at=0;at<=t.size();){const size_t e=std::min(t.find(u'\n',at),t.size());o+=(at?"\n":"")+plain(t.substr(at,e-at));at=e+1;}
    return o;}
class Cover {
public:
    // One HUD update. canvas and root: this HUD's; shown: whether the root is visible now; show: the game's own call.
    // What the game has hidden itself is left alone, also afterwards. A new canvas (a load) begins with its own state.
    void step(uint64_t canvas,uint64_t root,bool shown,bool want,const std::function<void(uint64_t,bool)>& show){
        if(canvas!=canvas_||root!=root_){canvas_=canvas;root_=root;ours_=false;}
        if(!root)return;
        if(want){if(shown){show(root,false);ours_=true;}return;}   // also when the game shows it in the meantime
#ifndef MUTANT_HUDCOVER_STAYS
        if(ours_&&!shown)show(root,true);
#endif
        ours_=false;}
    bool covered() const {return ours_;}
private:
    uint64_t canvas_=0,root_=0;bool ours_=false;
};
}
