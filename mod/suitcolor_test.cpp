// The suit colour the player chose (suitcolor.h): when it is put on, what comes back, and that a pick in the private room stays.
#include "suitcolor.h"
#define TEST_LABEL "suitcolor"
#include "../common/test_support.h"
using namespace mod::suitcolor;
namespace {
struct Game {   // the byte, and what the module wrote
    Keeper k;int byte=3;uint64_t now=1000,world=7;bool busy=false,room=false;int writes=0;
    explicit Game(Memory m=Memory{}):k(m){}
    void run(uint64_t ms,int want){for(const uint64_t end=now+ms;now<end;now+=100)if(auto w=k.step(now,world,busy,room,want,byte)){byte=*w;++writes;}}
};
}
int main(){
    CHECK(choice("game")==AsInGame&&choice("0")==0&&choice("16")==16&&!choice("17")&&!choice("")&&!choice("-1")&&!choice("01")&&!choice("x")&&!choice("100"));
    {Memory m;m.was=2;m.put=9;m.yielded=AsInGame;CHECK(decode(encode(m))==m&&decode("")==Memory{}&&decode("suit v1 2 99 -1")==Memory{}&&decode("suit v2 2 9 -1")==Memory{}&&decode("suit v1 2 9")==Memory{});}
    {Game g;g.run(20000,AsInGame);CHECK(g.writes==0&&g.byte==3);}                                   // not chosen: nothing is touched
    {   // chosen, changed, and back to the save's own
        Game g;g.run(4000,9);CHECK(g.writes==0);g.run(3000,9);CHECK(g.byte==9&&g.writes==1);
        g.run(20000,9);CHECK(g.writes==1);
        g.run(3000,16);CHECK(g.byte==16&&g.writes==2&&g.k.memory().was==3);
        g.run(3000,AsInGame);CHECK(g.byte==3&&g.k.memory()==Memory{});g.run(9000,AsInGame);CHECK(g.writes==3);
    }
    {   // the next start: the save holds the colour that was put on, and still knows its own
        Game g(decode("suit v1 3 9 -1"));g.byte=9;g.run(20000,9);CHECK(g.writes==0);g.run(3000,AsInGame);CHECK(g.byte==3);
        Game old(decode("suit v1 3 9 -1"));old.byte=4;old.run(9000,9);CHECK(old.byte==9&&old.k.memory().was==4);   // an older save, or a friend's: put on again
        Game gone(decode("suit v1 3 9 -1"));gone.byte=4;gone.run(9000,AsInGame);CHECK(gone.byte==4&&gone.writes==0&&gone.k.memory()==Memory{});
    }
    {   // the private room: the player's own pick stays, in the next world too, until another is chosen here
        Game g;g.run(9000,9);CHECK(g.byte==9);
        g.busy=true;g.room=true;g.run(5000,9);g.byte=5;g.room=false;g.world=8;g.run(2000,9);g.busy=false;g.run(30000,9);
        CHECK(g.byte==5&&g.writes==1&&g.k.memory().yielded==9);
        Game next(g.k.memory());next.byte=5;next.run(20000,9);CHECK(next.byte==5&&next.writes==0);
        next.run(9000,2);CHECK(next.byte==2&&next.k.memory().was==5);next.run(9000,9);CHECK(next.byte==9);   // and the first one again
        Game same;same.run(9000,9);same.busy=true;same.room=true;same.run(5000,9);same.room=false;same.world=8;same.busy=false;same.run(20000,9);CHECK(same.byte==9&&same.writes==1&&same.k.memory().yielded==AsInGame);
    }
    {   // nothing in a menu, an event or a load, and not at once after it
        Game g;g.busy=true;g.run(30000,9);CHECK(g.writes==0);g.busy=false;g.run(4000,9);CHECK(g.writes==0);g.run(3000,9);CHECK(g.writes==1);
        g.world=0;g.run(9000,2);CHECK(g.writes==1);}
    {   // a game that keeps setting it back is left alone
        Game g;for(int i=0;i<60;++i){g.run(1000,9);if(g.byte==9&&g.k.memory().put==9&&g.writes<9)g.byte=3;}CHECK(g.writes<=int(Keeper::Rounds));}
    {Game g;g.byte=200;g.run(20000,9);CHECK(g.writes==0);}                                           // a byte that is no colour: this is no inventory
    return failures?1:0;}
