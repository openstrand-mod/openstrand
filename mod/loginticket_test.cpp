// The Steam ticket guard (loginticket.h): the rule, game-free. The detour itself is the game's: see the live check in the docs.
#include "loginticket.h"
#include "../common/test_support.h"
using namespace mod::loginticket;
static Facts f(uint8_t login,uint32_t handle,uint32_t own){Facts x;x.readable=true;x.login=login;x.handle=handle;x.own=own;return x;}
int main(){
    // A game alone on its account: it asks (state 2, its handle stored) and the answer carries that handle: the game's own handler runs.
    CHECK(check(f(2,77,77))==Verdict::Pass);
    CHECK(check(f(2,1,1))==Verdict::Pass&&check(f(2,0xffffffffu,0xffffffffu))==Verdict::Pass);
    // Every sign-in it makes again (after a load, a failed one): the handle changes, the state is 2 again: still passes.
    for(uint32_t h=1;h<50;++h)CHECK(check(f(2,h,h))==Verdict::Pass);
    // Nothing known to be foreign is let through; nothing unreadable or not stored yet is ever refused.
    CHECK(check(Facts{})==Verdict::Pass);                       // unreadable
    {Facts u=f(7,78,77);u.readable=false;CHECK(check(u)==Verdict::Pass);}   // even when what was read looks foreign
    CHECK(check(f(2,5,0))==Verdict::Pass&&check(f(0,5,0))==Verdict::Pass);   // its own handle is not stored yet (the ask is running)
    // Another game's answer on the same account.
    CHECK(check(f(2,78,77))==Verdict::Foreign);                 // waiting, another game's ticket
    CHECK(check(f(7,78,77))==Verdict::NotWaiting);              // signed in: nothing is awaited (the stuck connecting icon)
    CHECK(check(f(7,77,77))==Verdict::NotWaiting);              // even a repeat of its own handle after the sign-in
    CHECK(check(f(3,77,77))==Verdict::NotWaiting&&check(f(8,77,77))==Verdict::NotWaiting&&check(f(0,77,77))==Verdict::NotWaiting);
    CHECK(std::string(name(Verdict::Foreign))=="not this game's ticket"&&std::string(name(Verdict::NotWaiting))=="this game is not waiting for a ticket");
    const std::string line=ignoredLine(Verdict::Foreign,78,77,2,3);
    CHECK(line.find("not this game's ticket")!=std::string::npos&&line.find("handle 78, ours 77, login state 2")!=std::string::npos&&line.find("#3")!=std::string::npos);
    // Off the game the hook is not installed.
    std::string why;CHECK(!installed()&&counts().ignored==0&&uninstall(why));
    return failures?1:0;
}
