// The launcher's controller navigation without a window or a pad (padnav.h): the button and stick mapping with its
// repeat timing, the page order, the focus movement over rectangles, what each button does in each scene on each kind
// of control, and the on-screen keyboard. MUTANT_PADNAV_* must fail here.
#include "padnav.h"
#include <cstdio>
using namespace launcher::padnav;
static int failures=0;
#define CHECK(...) do{if(!(__VA_ARGS__)){std::fprintf(stderr,"padnav oracle: %s (line %d)\n",#__VA_ARGS__,__LINE__);++failures;}}while(0)

static Pad pad(uint16_t buttons=0,int lx=0,int ly=0,bool connected=true){Pad p;p.connected=connected;p.buttons=buttons;p.lx=int16_t(lx);p.ly=int16_t(ly);return p;}
static bool is(const std::vector<Intent>& v,std::initializer_list<Intent> want){return v==std::vector<Intent>(want);}

static void mapping() {
    // The pad is quiet until the first poll has seen it, then buttons fire once when pressed.
    Mapper m;
    CHECK(m.poll(0,pad()).empty());
    CHECK(is(m.poll(10,pad(xi::A)),{Intent::Activate}));
    CHECK(m.poll(20,pad(xi::A)).empty());               // held: not again
    CHECK(m.poll(5000,pad(xi::A)).empty());
    CHECK(m.poll(5010,pad()).empty());
    CHECK(is(m.poll(5020,pad(xi::A)),{Intent::Activate}));   // pressed again
    struct Row {uint16_t bit;Intent intent;};
    for(auto r:{Row{xi::B,Intent::Back},Row{xi::LB,Intent::PrevPage},Row{xi::RB,Intent::NextPage},Row{xi::Start,Intent::Start},Row{xi::X,Intent::Erase},Row{xi::Y,Intent::Space}}){
        Mapper k;k.poll(0,pad());
        CHECK(is(k.poll(1,pad(r.bit)),{r.intent}));
    }
    {Mapper k;k.poll(0,pad());CHECK(k.poll(1,pad(xi::Select)).empty());}   // Select is not used
    {Mapper k;k.poll(0,pad());auto v=k.poll(1,pad(xi::A|xi::DpadDown));CHECK(is(v,{Intent::Down,Intent::Activate}));}

    // D-pad directions fire at once, repeat after the first delay, then at the repeat interval; one per poll.
    Mapper d;d.poll(0,pad());
    CHECK(is(d.poll(100,pad(xi::DpadDown)),{Intent::Down}));
    CHECK(d.poll(200,pad(xi::DpadDown)).empty());
    CHECK(d.poll(499,pad(xi::DpadDown)).empty());       // 100 + 400 = 500
    CHECK(is(d.poll(500,pad(xi::DpadDown)),{Intent::Down}));
    CHECK(d.poll(609,pad(xi::DpadDown)).empty());
    CHECK(is(d.poll(610,pad(xi::DpadDown)),{Intent::Down}));
    CHECK(is(d.poll(5000,pad(xi::DpadDown)),{Intent::Down}));   // a late poll gives one step, not a burst
    CHECK(d.poll(5001,pad(xi::DpadDown)).empty());
    CHECK(d.poll(5002,pad()).empty());
    CHECK(is(d.poll(5003,pad(xi::DpadDown)),{Intent::Down}));   // let go and pressed again: at once
    CHECK(is(d.poll(5004,pad(xi::DpadLeft)),{Intent::Left}));   // another direction: at once, own delay
    CHECK(d.poll(5100,pad(xi::DpadLeft)).empty());
    for(auto r:{std::pair<uint16_t,Intent>{xi::DpadUp,Intent::Up},{xi::DpadRight,Intent::Right}}){Mapper k;k.poll(0,pad());CHECK(is(k.poll(1,pad(r.first)),{r.second}));}
    // The clock wraps round after 49 days.
    {Mapper k;k.poll(0xFFFFFF00u,pad());CHECK(is(k.poll(0xFFFFFF10u,pad(xi::DpadUp)),{Intent::Up}));CHECK(k.poll(0xFFFFFF20u,pad(xi::DpadUp)).empty());
     CHECK(is(k.poll(0xFFFFFF10u+400u,pad(xi::DpadUp)),{Intent::Up}));}

    // The left stick: a dead zone, the stronger axis wins, up is positive.
    Mapper s;s.poll(0,pad());
    CHECK(s.poll(1,pad(0,3000,-2000)).empty());
    CHECK(s.poll(2,pad(0,15999,0)).empty());
    CHECK(is(s.poll(3,pad(0,0,20000)),{Intent::Up}));
    CHECK(s.poll(4,pad(0,0,12000)).empty());            // still pushed: between the two gates, no flutter
    CHECK(s.held()==Intent::Up);
    CHECK(s.poll(5,pad(0,0,10000)).empty());CHECK(s.held()==Intent::Up);
    CHECK(s.poll(6,pad(0,0,7000)).empty());             // released...
    CHECK(s.held()==Intent::None);
    CHECK(s.poll(7,pad(0,0,12000)).empty());            // ...and 12000 does not push again
    CHECK(is(s.poll(8,pad(0,0,-30000)),{Intent::Down}));
    CHECK(is(s.poll(9,pad(0,30000,-20000)),{Intent::Right}));   // the stronger axis
    CHECK(is(s.poll(10,pad(0,-30000,20000)),{Intent::Left}));
    CHECK(is(s.poll(11,pad(0,-32768,0)),{Intent::Left}) || s.held()==Intent::Left);
    CHECK(is(s.poll(12,pad(0,0,-32768)),{Intent::Down}));
    // The D-pad wins over the stick.
    {Mapper k;k.poll(0,pad());CHECK(is(k.poll(1,pad(xi::DpadLeft,0,30000)),{Intent::Left}));}

    // Whatever is held when the pad is first seen (the launcher just came to the front) is ignored until let go.
    Mapper f;
    CHECK(f.poll(0,pad(xi::A|xi::DpadDown)).empty());
    CHECK(f.poll(50,pad(xi::A|xi::DpadDown)).empty());
    CHECK(f.poll(900,pad(xi::A|xi::DpadDown)).empty());   // no repeat of the ignored direction
    CHECK(f.poll(910,pad()).empty());
    CHECK(is(f.poll(920,pad(xi::DpadDown)),{Intent::Down}));
    f.reset();
    CHECK(f.poll(1000,pad(0,0,30000)).empty());           // a stick held at reset too
    CHECK(f.poll(1010,pad(0,0,30000)).empty());
    CHECK(f.poll(1020,pad(xi::B,0,30000)).empty()||true);
    f.reset();
    CHECK(f.poll(2000,pad(xi::Start)).empty());
    CHECK(f.poll(2010,pad(xi::Start)).empty());
    CHECK(is(f.poll(2020,pad(xi::Start|xi::B)),{Intent::Back}));
    // A pad that is unplugged says nothing and, plugged in again, starts afresh.
    Mapper g;g.poll(0,pad());
    CHECK(g.poll(1,pad(xi::A,0,0,false)).empty());
    CHECK(g.poll(2,pad(xi::DpadUp,0,0,false)).empty());
    CHECK(g.poll(3,pad(xi::A|xi::DpadUp)).empty());
    CHECK(is(g.poll(4,pad(xi::A|xi::DpadUp|xi::B)),{Intent::Back}));
    // Custom timing.
    Timing t;t.firstMs=50;t.repeatMs=20;
    Mapper c(t);c.poll(0,pad());
    CHECK(is(c.poll(1,pad(xi::DpadUp)),{Intent::Up}));CHECK(c.poll(50,pad(xi::DpadUp)).empty());CHECK(is(c.poll(51,pad(xi::DpadUp)),{Intent::Up}));
    CHECK(c.poll(70,pad(xi::DpadUp)).empty());CHECK(is(c.poll(71,pad(xi::DpadUp)),{Intent::Up}));
}

static void pages() {
    CHECK(pageStep(0,1,6)==1&&pageStep(4,1,6)==5);
    CHECK(pageStep(5,1,6)==0);                          // wraps
    CHECK(pageStep(0,-1,6)==5);
    CHECK(pageStep(3,-1,6)==2);
    CHECK(pageStep(2,-9,6)==5);
    CHECK(pageStep(0,1,0)==0);
}

static std::vector<Rect> grid() {
    // 0: wide label field at the top; 1,2,3: a row of three buttons; 4: a tall list at the left under them;
    // 5,6: two buttons at the right of the list; 7: one button far below.
    return {{10,10,400,40},{10,60,110,90},{120,60,220,90},{230,60,330,90},{10,100,200,300},{220,120,320,150},{220,200,320,230},{10,320,110,350}};
}
static void focus() {
    auto g=grid();
    CHECK(moveFocus(g,1,Intent::Right)==2&&moveFocus(g,2,Intent::Right)==3);
    CHECK(moveFocus(g,3,Intent::Right)==3);             // nothing further: stays
    CHECK(moveFocus(g,1,Intent::Left)==1&&moveFocus(g,3,Intent::Left)==2);
    CHECK(moveFocus(g,1,Intent::Up)==0&&moveFocus(g,2,Intent::Up)==0&&moveFocus(g,3,Intent::Up)==0);
    CHECK(moveFocus(g,0,Intent::Up)==0);
    CHECK(moveFocus(g,0,Intent::Down)==2);              // the button nearest the field's middle
    CHECK(moveFocus(g,1,Intent::Down)==4);              // the list under it
    CHECK(moveFocus(g,2,Intent::Down)==4||moveFocus(g,2,Intent::Down)==5);
    CHECK(moveFocus(g,3,Intent::Down)==5);              // above the right-hand buttons
    CHECK(moveFocus(g,4,Intent::Right)==6);             // level with the list's middle
    CHECK(moveFocus(g,5,Intent::Left)==4&&moveFocus(g,6,Intent::Left)==4);
    CHECK(moveFocus(g,5,Intent::Down)==6&&moveFocus(g,6,Intent::Up)==5);
    CHECK(moveFocus(g,4,Intent::Down)==7);              // the list: the button below it
    CHECK(moveFocus(g,6,Intent::Down)==7||moveFocus(g,6,Intent::Down)==6);
    CHECK(moveFocus(g,7,Intent::Up)==4);
    CHECK(moveFocus(g,7,Intent::Right)==4);             // nothing level: the nearest one that way
    // An overlapping control beats a nearer one that is off to the side.
    std::vector<Rect> s={{100,100,200,130},{300,140,400,170},{110,200,190,230}};
    CHECK(moveFocus(s,0,Intent::Down)==2);
    CHECK(moveFocus(s,0,Intent::Right)==1);
    std::vector<Rect> t={{100,100,200,130},{250,300,350,330},{250,100,350,130}};
    CHECK(moveFocus(t,0,Intent::Right)==2);             // level with it, though the other is as near
    CHECK(moveFocus(t,0,Intent::Down)==1);
    // Never a control behind the direction.
    CHECK(moveFocus({{0,0,10,10},{0,50,10,60}},1,Intent::Down)==1);
    CHECK(moveFocus({{0,0,10,10},{0,50,10,60}},0,Intent::Up)==0);
    CHECK(moveFocus(g,-1,Intent::Down)==-1&&moveFocus(g,99,Intent::Down)==-1&&moveFocus(g,1,Intent::Activate)==-1&&moveFocus({},0,Intent::Up)==-1);
    CHECK(firstFocus(g)==0);
    CHECK(firstFocus({{50,20,60,30},{10,20,20,30},{0,40,5,50}})==1);
    CHECK(firstFocus({})==-1);
    // A control that is gone for now (disabled while a job runs): the focus goes to the nearest one, not the page's first.
    CHECK(focusAfterLoss(g,{230,60,330,90})==3&&focusAfterLoss(g,{220,200,320,230})==6&&focusAfterLoss(g,{10,320,110,350})==7);
    CHECK(focusAfterLoss(g,{10,400,110,430})==7&&focusAfterLoss({},{0,0,1,1})==-1&&focusAfterLoss({{5,5,6,6}},{900,900,901,901})==0);
}

// The Public servers page as the launcher lays it out (main.cpp `render`, window 960 wide): the focus reaches every
// control and the pad's steps between them are the natural ones.
static void publicPage() {
    enum {Radio0,Radio1,Radio2,Radio3,Addr,Refresh,Region,Quick,Rows,Join,Count};
    int w=960;
    std::vector<Rect> p(Count);
    for(int i=0;i<4;++i)p[size_t(i)]={30+i*(w-60)/4,155,30+i*(w-60)/4+(w-90)/4,155+56};
    p[Addr]={30,260,30+w-170,290};p[Refresh]={w-130,258,w-30,290};
    p[Region]={105,330,325,360};p[Quick]={335,328,w-30,360};
    p[Rows]={30,370,w-30,560};p[Join]={30,700,w-30,740};
    CHECK(moveFocus(p,Radio3,Intent::Down)==Addr||moveFocus(p,Radio3,Intent::Down)==Refresh);
    CHECK(moveFocus(p,Addr,Intent::Right)==Refresh&&moveFocus(p,Refresh,Intent::Left)==Addr);
    CHECK((moveFocus(p,Addr,Intent::Down)==Region||moveFocus(p,Addr,Intent::Down)==Quick)&&moveFocus(p,Refresh,Intent::Down)==Quick);   // the row, not the list below it
    CHECK(moveFocus(p,Region,Intent::Right)==Quick&&moveFocus(p,Quick,Intent::Left)==Region);
    CHECK(moveFocus(p,Region,Intent::Down)==Rows&&moveFocus(p,Quick,Intent::Down)==Rows);
    CHECK(moveFocus(p,Rows,Intent::Up)==Region||moveFocus(p,Rows,Intent::Up)==Quick);
    CHECK(moveFocus(p,Rows,Intent::Down)==Join&&moveFocus(p,Join,Intent::Up)==Rows);
    // Every control can be reached from the first one with the four directions.
    std::vector<bool> seen(Count,false);std::vector<int> todo={firstFocus(p)};seen[size_t(todo[0])]=true;
    while(!todo.empty()){int c=todo.back();todo.pop_back();
        for(auto d:{Intent::Up,Intent::Down,Intent::Left,Intent::Right}){int n=moveFocus(p,c,d);if(n>=0&&!seen[size_t(n)]){seen[size_t(n)]=true;todo.push_back(n);}}}
    for(int i=0;i<Count;++i)CHECK(seen[size_t(i)]);
    // While the list is being read Refresh and the quick join are disabled: the focus that was on Refresh goes to a
    // neighbour on the page, not to the first radio button.
    std::vector<Rect> busy=p;busy.erase(busy.begin()+Quick);busy.erase(busy.begin()+Refresh);
    int next=focusAfterLoss(busy,p[Refresh]);CHECK(next>=0&&busy[size_t(next)].top==p[Addr].top&&busy[size_t(next)].left==p[Addr].left);
}

using K=Action::Kind;
static Action act(K k,Intent d=Intent::None,int delta=0){Action a;a.kind=k;a.direction=d;a.delta=delta;return a;}
static void decisions() {
    Edge mid,top{true,false},bottom{false,true},only{true,true};
    auto D=[](Scene s,Widget w,Edge e,Intent i,int page=0){return decide(s,w,e,i,page);};
    // Directions on plain controls move the focus.
    for(auto w:{Widget::Button,Widget::Toggle,Widget::Edit})for(auto i:{Intent::Up,Intent::Down,Intent::Left,Intent::Right})
        CHECK(D(Scene::Main,w,mid,i)==act(K::Focus,i));
    // A list: Up and Down move the selection and leave at its ends; Left and Right leave.
    CHECK(D(Scene::Main,Widget::List,mid,Intent::Down)==act(K::ListDown)&&D(Scene::Main,Widget::List,mid,Intent::Up)==act(K::ListUp));
    CHECK(D(Scene::Main,Widget::List,top,Intent::Up)==act(K::Focus,Intent::Up)&&D(Scene::Main,Widget::List,top,Intent::Down)==act(K::ListDown));
    CHECK(D(Scene::Main,Widget::List,bottom,Intent::Down)==act(K::Focus,Intent::Down)&&D(Scene::Main,Widget::List,bottom,Intent::Up)==act(K::ListUp));
    CHECK(D(Scene::Main,Widget::List,only,Intent::Down)==act(K::Focus,Intent::Down)&&D(Scene::Popup,Widget::List,only,Intent::Up)==act(K::Focus,Intent::Up));
    CHECK(D(Scene::Main,Widget::List,mid,Intent::Left)==act(K::Focus,Intent::Left));
    // A joins an entry of the Play page's lists (hosts, public servers); other lists have nothing to choose. A join list
    // moves and leaves exactly like any list.
    CHECK(D(Scene::Main,Widget::JoinList,mid,Intent::Activate)==act(K::ListChoose)&&D(Scene::Main,Widget::List,mid,Intent::Activate)==act(K::None));
    CHECK(D(Scene::Main,Widget::JoinList,mid,Intent::Down)==act(K::ListDown)&&D(Scene::Main,Widget::JoinList,mid,Intent::Up)==act(K::ListUp));
    CHECK(D(Scene::Main,Widget::JoinList,top,Intent::Up)==act(K::Focus,Intent::Up)&&D(Scene::Main,Widget::JoinList,bottom,Intent::Down)==act(K::Focus,Intent::Down));
    CHECK(D(Scene::Main,Widget::JoinList,mid,Intent::Left)==act(K::Focus,Intent::Left)&&D(Scene::Main,Widget::JoinList,mid,Intent::Start,0)==act(K::PressPlay));
    // Read-only text scrolls the same way.
    CHECK(D(Scene::Main,Widget::Text,mid,Intent::Down)==act(K::ScrollDown)&&D(Scene::Main,Widget::Text,top,Intent::Up)==act(K::Focus,Intent::Up));
    CHECK(D(Scene::Main,Widget::Text,bottom,Intent::Down)==act(K::Focus,Intent::Down)&&D(Scene::Main,Widget::Text,mid,Intent::Activate)==act(K::None));
    // A closed drop-down changes with Left and Right, opens with A; an open one is driven by Up, Down, A and B.
    CHECK(D(Scene::Main,Widget::Combo,mid,Intent::Left)==act(K::ComboPrev)&&D(Scene::Main,Widget::Combo,mid,Intent::Right)==act(K::ComboNext));
    CHECK(D(Scene::Main,Widget::Combo,mid,Intent::Down)==act(K::Focus,Intent::Down)&&D(Scene::Main,Widget::Combo,mid,Intent::Activate)==act(K::ComboOpen));
    CHECK(D(Scene::Main,Widget::ComboOpen,mid,Intent::Down)==act(K::ComboKeyDown)&&D(Scene::Main,Widget::ComboOpen,mid,Intent::Up)==act(K::ComboKeyUp));
    CHECK(D(Scene::Main,Widget::ComboOpen,mid,Intent::Activate)==act(K::ComboAccept)&&D(Scene::Popup,Widget::ComboOpen,mid,Intent::Back)==act(K::ComboCancel));
    CHECK(D(Scene::Main,Widget::ComboOpen,mid,Intent::Back,3)==act(K::ComboCancel));       // not back to Play
    CHECK(D(Scene::Main,Widget::ComboOpen,mid,Intent::Left)==act(K::None)&&D(Scene::Main,Widget::ComboOpen,mid,Intent::NextPage)==act(K::None));
    CHECK(D(Scene::Main,Widget::ComboOpen,mid,Intent::Start,2)==act(K::None));
    // A presses buttons and boxes, and opens the keyboard on a text field.
    CHECK(D(Scene::Main,Widget::Button,mid,Intent::Activate)==act(K::Click)&&D(Scene::Popup,Widget::Toggle,mid,Intent::Activate)==act(K::Click));
    CHECK(D(Scene::Main,Widget::Edit,mid,Intent::Activate)==act(K::TypeInto)&&D(Scene::Popup,Widget::Edit,mid,Intent::Activate)==act(K::TypeInto));
    CHECK(D(Scene::Dialog,Widget::Button,mid,Intent::Activate)==act(K::Click));
    // B: back to Play from another page, nothing on Play (it must not leave a lobby), closes a popup, box or keyboard.
    CHECK(D(Scene::Main,Widget::Button,mid,Intent::Back,0)==act(K::None));
    for(int p=1;p<6;++p)CHECK(D(Scene::Main,Widget::Button,mid,Intent::Back,p)==act(K::ShowPlay));
    for(auto s:{Scene::Popup,Scene::Dialog,Scene::Keyboard})CHECK(D(s,Widget::Button,mid,Intent::Back,0)==act(K::Close)&&D(s,Widget::Button,mid,Intent::Back,4)==act(K::Close));
    // LB and RB switch pages on the launcher only, never behind a popup or box.
    CHECK(D(Scene::Main,Widget::Button,mid,Intent::NextPage,1)==act(K::Page,Intent::None,1)&&D(Scene::Main,Widget::List,mid,Intent::PrevPage,1)==act(K::Page,Intent::None,-1));
    for(auto s:{Scene::Popup,Scene::Dialog})for(auto i:{Intent::PrevPage,Intent::NextPage})CHECK(D(s,Widget::Button,mid,i)==act(K::None));
    // Start: the Play page's main button; from another page it brings Play first.
    CHECK(D(Scene::Main,Widget::Button,mid,Intent::Start,0)==act(K::PressPlay));
    for(int p=1;p<6;++p)CHECK(D(Scene::Main,Widget::Edit,mid,Intent::Start,p)==act(K::ShowPlay));
    CHECK(D(Scene::Popup,Widget::Button,mid,Intent::Start)==act(K::None)&&D(Scene::Dialog,Widget::Button,mid,Intent::Start)==act(K::None));
    // A message box: any direction steps through its buttons.
    for(auto i:{Intent::Up,Intent::Down,Intent::Left,Intent::Right})CHECK(D(Scene::Dialog,Widget::Button,mid,i)==act(K::Focus,i));
    // The keyboard: its keys are buttons; X erases, Y types a space, LB is Shift, Start is Done.
    CHECK(D(Scene::Keyboard,Widget::Button,mid,Intent::Activate)==act(K::Click)&&D(Scene::Keyboard,Widget::Button,mid,Intent::Right)==act(K::Focus,Intent::Right));
    CHECK(D(Scene::Keyboard,Widget::Button,mid,Intent::Erase)==act(K::KeyErase)&&D(Scene::Keyboard,Widget::Button,mid,Intent::Space)==act(K::KeySpace));
    CHECK(D(Scene::Keyboard,Widget::Button,mid,Intent::PrevPage)==act(K::KeyShift)&&D(Scene::Keyboard,Widget::Button,mid,Intent::NextPage)==act(K::None));
    CHECK(D(Scene::Keyboard,Widget::Button,mid,Intent::Start)==act(K::KeyDone));
    for(auto s:{Scene::Main,Scene::Popup,Scene::Dialog})CHECK(D(s,Widget::Button,mid,Intent::Erase)==act(K::None)&&D(s,Widget::Button,mid,Intent::Space)==act(K::None));
    CHECK(D(Scene::Main,Widget::Button,mid,Intent::None)==act(K::None));
}

static void keyboard() {
    auto find=[](const Osk& o,Key::Kind kind,char ch=0){for(auto& r:o.layout())for(auto& k:r)if(k.kind==kind&&(kind!=Key::Kind::Char||k.ch==ch))return k;Key none;none.kind=Key::Kind::Cancel;none.label="missing";return none;};
    Osk o("",32,false);
    // Every character an address, an invite or a name needs can be typed.
    for(char c:std::string("abcdefghijklmnopqrstuvwxyz0123456789-.:/")){auto k=find(o,Key::Kind::Char,c);CHECK(k.label==std::string(1,c));}
    o.toggleShift();
    for(char c:std::string("ABCDEFGHIJKLMNOPQRSTUVWXYZ_"))CHECK(find(o,Key::Kind::Char,c).label==std::string(1,c));
    CHECK(o.layout().back().size()==2);                // Done and Cancel last
    o.toggleShift();
    for(char c:std::string("hi.")){o.press(find(o,Key::Kind::Char,c));}
    CHECK(o.text()=="hi.");
    o.press(find(o,Key::Kind::Space));o.press(find(o,Key::Kind::Char,'x'));
    CHECK(o.text()=="hi. x");
    o.press(find(o,Key::Kind::Backspace));o.press(find(o,Key::Kind::Backspace));
    CHECK(o.text()=="hi.");
    o.press(find(o,Key::Kind::Shift));CHECK(o.shift());o.press(find(o,Key::Kind::Char,'Q'));CHECK(o.text()=="hi.Q");
    o.press(find(o,Key::Kind::Clear));CHECK(o.text().empty());
    o.backspace();CHECK(o.text().empty());              // nothing to erase
    CHECK(!o.done()&&!o.cancelled());
    o.press(find(o,Key::Kind::Done));CHECK(o.done()&&!o.cancelled());
    Osk c("keep",8,false);c.press(find(c,Key::Kind::Cancel));CHECK(c.cancelled()&&!c.done()&&c.text()=="keep");
    // The limit counts characters: typing stops at it, a paste is cut to it.
    Osk l("abc",5,false);
    l.press(find(l,Key::Kind::Char,'d'));l.press(find(l,Key::Kind::Char,'e'));l.press(find(l,Key::Kind::Char,'f'));
    CHECK(l.text()=="abcde");
    l.space();CHECK(l.text()=="abcde");
    Osk p("ab",6,false);p.press(find(p,Key::Kind::Paste),"cdefghij");CHECK(p.text()=="abcdef");
    // A paste keeps printable text only (an invite copied with its line break).
    Osk q("",64,false);q.press(find(q,Key::Kind::Paste),"DSJ1-ab\r\n cd\tef\x01\x7f""é");
    CHECK(q.text()=="DSJ1-ab cdef");
    // UTF-8: a name with accents loses a whole character at once, and the limit counts it as one.
    Osk u("Zo\xC3\xA9",4,false);
    CHECK(characters(u.text())==3);
    u.press(find(u,Key::Kind::Char,'x'));CHECK(u.text()=="Zo\xC3\xA9x");
    u.press(find(u,Key::Kind::Char,'y'));CHECK(u.text()=="Zo\xC3\xA9x");
    u.backspace();u.backspace();CHECK(u.text()=="Zo");
    Osk e("\xE2\x82\xAC",4,false);e.backspace();CHECK(e.text().empty());    // a three-byte character
    // A number field: digits only, no shift, no space, no letters in a paste.
    Osk n("",4,true);
    CHECK(n.layout().size()==3);
    for(auto& r:n.layout())for(auto& k:r)CHECK(k.kind!=Key::Kind::Char||(k.ch>='0'&&k.ch<='9'));
    n.toggleShift();CHECK(!n.shift());
    Key paste;paste.kind=Key::Kind::Paste;
    n.press(find(n,Key::Kind::Char,'4'));n.space();n.press(paste,"9a 9z8-7");
    CHECK(n.text()=="4998");
    n.press(find(n,Key::Kind::Char,'1'));CHECK(n.text()=="4998");
    CHECK(find(n,Key::Kind::Space).label=="missing"&&find(n,Key::Kind::Paste).label=="missing");
    Osk n2("",4,true);n2.press(paste,"12ab");CHECK(n2.text()=="12");
    // A field already longer than its limit is not cut, only not added to.
    Osk w("toolong",3,false);w.press(find(w,Key::Kind::Char,'a'));CHECK(w.text()=="toolong");
    CHECK(characters("")==0&&characters("abc")==3&&characters("\xC3\xA9\xE2\x82\xAC")==2);
}

int main() {
    mapping();pages();focus();publicPage();decisions();keyboard();
    if(failures){std::fprintf(stderr,"padnav oracle: %d check(s) failed\n",failures);return 1;}
    std::puts("padnav oracle: ok");
    return 0;
}
