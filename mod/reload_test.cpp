#include "reload.h"
#include <cstdlib>
#include <iostream>
#define CHECK(x) do {if(!(x)){std::cerr<<"reload profile oracle: "<<__LINE__<<'\n';std::exit(1);}} while(0)
int main(){
    mod::Config c;c.provider="game";c.gameThread=true;
    CHECK(!mod::reload::unsupported(c));
    c.puppetProbe=true;CHECK(mod::reload::unsupported(c));c.puppetProbe=false;
    c.onlineServer="http://127.0.0.1:49100/auth/ds";CHECK(mod::reload::unsupported(c));c.onlineServer.clear();
    c.autoContinue=true;CHECK(mod::reload::unsupported(c));c.autoContinue=false;
    c.joinAtHost=true;CHECK(mod::reload::unsupported(c));c.joinAtHost=false;
    c.shareEnvironment="host";CHECK(mod::reload::unsupported(c));c.shareEnvironment="off";
    c.storyResync="auto";CHECK(mod::reload::unsupported(c));c.storyResync="off";
    c.testMode.on=true;CHECK(mod::reload::unsupported(c));c.testMode.on=false;
    c.gameThread=false;CHECK(mod::reload::unsupported(c));c.gameThread=true;
    c.discovery=true;CHECK(mod::reload::unsupported(c));
    std::cout<<"native reload profile exclusions passed\n";
}
