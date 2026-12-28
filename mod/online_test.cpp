// A private server's address (online.h): only a numeric loopback or listed server address is accepted, and the game is
// asked to sign in only while its login task is idle, a bounded number of times.
#include "online.h"
#include <cstdio>
#include <cstring>
#include <vector>
#include "../common/test_support.h"
using namespace mod::online;
int main(){
    const uint32_t server=0xc0a80114;   // 192.168.1.20, the listed server
    CHECK(mod::onlineAddress("http://127.0.0.1:8089/auth/ds",server));
    CHECK(mod::onlineAddress("http://192.168.1.20:8089/auth/ds",server));
    CHECK(!mod::onlineAddress("http://192.168.1.21:8089/auth/ds",server));           // not the listed server
    CHECK(!mod::onlineAddress("http://8.8.8.8:80/auth",0x7f000001));
    CHECK(!mod::onlineAddress("https://127.0.0.1:8089/auth/ds",server));             // no TLS to a private server
    CHECK(!mod::onlineAddress("http://prod-pc-15.wws-gs2.com:80/auth/ds",server));   // names are refused
    CHECK(!mod::onlineAddress("http://127.0.0.1/auth/ds",server));                   // a port is required
    CHECK(!mod::onlineAddress("http://127.0.0.1:0/auth",server));
    CHECK(!mod::onlineAddress("http://127.0.0.1:65536/auth",server));
    CHECK(!mod::onlineAddress("http://127.0.0.1:8089",server));                      // a path is required
    CHECK(!mod::onlineAddress("http://127.0.0.1:8089/a@8.8.8.8/x",server));          // nothing that could redirect the host
    CHECK(!mod::onlineAddress("http://127.0.0.1:8089/a?b=c",server));
    CHECK(!mod::onlineAddress("http://127.0.0.1:8089/"+std::string(mod::OnlineAddressMax,'a'),server));
    State none;Requester r;CHECK(!r.tick(1000,none));CHECK(r.asks()==0);
    State idle;idle.present=true;
    CHECK(r.tick(1000,idle));CHECK(!r.tick(1000+Requester::Every-1,idle));CHECK(r.tick(1000+Requester::Every,idle));
    State busy=idle;busy.taskState=2;busy.step=3;Requester b;CHECK(!b.tick(5000,busy));
    State in=idle;in.taskState=2;in.step=7;CHECK(in.signedIn());CHECK(!b.tick(5000,in));
    State failed=idle;failed.taskState=2;failed.step=8;CHECK(b.tick(5000,failed));   // a failed sign-in is asked again
    Requester m;unsigned asked=0;for(uint64_t t=0;t<100*Requester::Every;t+=Requester::Every)asked+=m.tick(1000+t,idle);
    CHECK(asked==Requester::MaxAsks);
    // A signed-in game knocked back by a stray Steam ticket answer (state 3 step 3) is put back, once per knock.
    State signedIn=idle;signedIn.taskState=3;signedIn.step=7;State knocked=idle;knocked.taskState=3;knocked.step=3;
    CHECK(knocked.knocked()&&!knocked.signedIn()&&!knocked.busy());
    Resumer k;CHECK(!k.tick(knocked));                      // never signed in here: left alone
    State running=idle;running.taskState=2;running.step=3;CHECK(!running.knocked());
    CHECK(!k.tick(running));CHECK(!k.tick(signedIn));CHECK(k.resumes()==0);
    CHECK(k.tick(knocked));CHECK(k.resumes()==1);
    CHECK(!k.tick(knocked));                                // not again until it reads signed in
    CHECK(k.tick(signedIn)==false);CHECK(k.tick(knocked));CHECK(k.resumes()==2);
    Resumer f;f.tick(signedIn);CHECK(!f.tick(running));     // a sign-in the game runs again itself is left alone
    State failedDone=idle;failedDone.taskState=3;failedDone.step=8;CHECK(!f.tick(failedDone));
    CHECK(f.tick(knocked));
    Resumer cap;unsigned resumed=0;for(unsigned i=0;i<3*Resumer::MaxResumes;++i){cap.tick(signedIn);resumed+=cap.tick(knocked);}
    CHECK(resumed==Resumer::MaxResumes);
    // The Xbox build's token step done without a token: the settings byte, then the sign-in request's step; nothing else moves.
    std::vector<uint8_t> task(0x400,0xee),settings(0x60,0x11);settings[SettingsOffline]=1;task[TaskStep]=1;
    skipToken(task.data(),settings.data());CHECK(task[TaskStep]==3&&task[TaskOffline]==1);
    size_t moved=0;for(size_t i=0;i<task.size();++i)moved+=task[i]!=0xee;CHECK(moved==2);
    // The Steam build's ticket step done without Steam: the 20 bytes the server reads the account from, no token, waiting for the answer the mod gives.
    const uint64_t id=76561197960265728ull+4242;
    std::vector<uint8_t> steam(0x800,0xee);steam[TaskStep]=1;
    CHECK(ownTicket(steam.data(),settings.data(),id)&&steam[TaskStep]==2&&steam[TaskOffline]==1);
    uint32_t size=0,handle=0;uint64_t got=0,token=1;std::memcpy(&size,&steam[TaskTicketSize],4);std::memcpy(&handle,&steam[TaskTicketHandle],4);
    std::memcpy(&token,&steam[TaskTicket+4],8);std::memcpy(&got,&steam[TaskTicket+12],8);
    CHECK(size==20&&handle!=0&&steam[TaskTicket]==20&&steam[TaskTicket+1]==0&&token==0&&got==id&&steam[TaskTicket+20]==0xee);
    // No account, or not a player's: the task stays as it is and the game asks Steam itself.
    for(uint64_t none_:{uint64_t(0),uint64_t(1),uint64_t(0x01100001)<<32,(uint64_t(0x01400001)<<32)|5}){
        std::vector<uint8_t> left(0x800,0xee);CHECK(!ownTicket(left.data(),settings.data(),none_)&&left==std::vector<uint8_t>(0x800,0xee));}
    if(failures)return 1;
    std::puts("online tests passed");return 0;
}
