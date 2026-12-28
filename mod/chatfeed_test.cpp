// The chat on the overlay (chatfeed.h): how long a line stays, what is there while he types, and that nothing is lost where the picture has no room.
#include "chatfeed.h"
#define TEST_LABEL "chatfeed"
#include "../common/test_support.h"
using mod::chat::Feed;using mod::overlay::ChatSeconds;
int main(){
    Feed f;CHECK(!f.any(0)&&!f.picture(false,"",0,0).on);
    f.add("Bea","one",1);CHECK(f.any(0)&&!f.picture(false,"",0,0).on);                          // a menu is open: it waits
    f.look(false,5);f.look(true,100);auto p=f.picture(false,"",0,100.1);CHECK(p.on&&!p.typing&&p.lines.size()==1&&p.lines[0].at==100&&p.keys.empty());
    f.look(true,110);CHECK(f.picture(false,"",0,110).lines[0].at==100);                         // seen once is seen
    f.add("Cid","two",2);f.look(true,112);CHECK(f.picture(false,"",0,100+ChatSeconds).lines.size()==1&&f.any(100+ChatSeconds)&&!f.any(112+ChatSeconds)&&!f.picture(false,"",0,112+ChatSeconds).on);
    // While he types the last ones are back, however old, in their order.
    p=f.picture(true,"hey",150,500);CHECK(p.on&&p.typing&&p.text=="hey"&&p.left==150&&p.lines.size()==2&&p.lines[0].name=="Bea"&&p.lines[1].text=="two"&&p.keys.size()==2);
    for(int i=0;i<60;++i)f.add("Dan",std::to_string(i),3);
    f.look(true,600);p=f.picture(false,"",0,600);CHECK(p.lines.size()==Feed::Short&&p.lines.back().text=="59"&&p.lines[0].text=="55");p=f.picture(true,"",0,600);CHECK(p.lines.size()==Feed::Long&&p.lines[0].text=="51");
    // The picture does not come: what nobody saw goes elsewhere, once.
    f.add("Eve","late",4);const auto u=f.unseen();CHECK(u.size()==1&&u[0].name=="Eve"&&f.unseen().empty()&&f.picture(true,"",0,600).lines.back().text=="59");
    if(failures)return 1;
    std::puts("chat feed tests: ok");return 0;}
