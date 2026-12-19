// Game-free tests of the weather call's per-build shape (weather.h): the core's arguments for rain and clear, and the pins of
// the pinned build and the Xbox app's build (fakexbox.h).
#include "weather.h"
#include "fakexbox.h"
#include <iostream>
#include <memory>
#include "../common/test_support.h"
using namespace mod::weather;
int main(){
    try{
        auto r=coreArgs(Mode::Rain),c=coreArgs(Mode::Clear),n=coreArgs(Mode::None);
        REQUIRE(r.ok&&r.target==-1.f&&r.type==2);
        REQUIRE(c.ok&&c.target==1.f&&c.type==0);
        REQUIRE(!n.ok);
        REQUIRE(pinTable("").size()==2&&pinTable("epic").size()==2&&pinTable("xbox").size()==1&&pinTable("xbox")[0].rva==Core);
        {auto img=std::make_unique<mod::fakexbox::Image>();img->put(pinTable("xbox"));REQUIRE(mod::codepins::check(img->sampler,pinTable("xbox")).empty());}
        {auto img=std::make_unique<mod::fakexbox::Image>();for(auto p:pinTable("xbox")){p.builds.clear();img->put(p);}   // the pinned core's bytes
         REQUIRE(!mod::codepins::check(img->sampler,pinTable("xbox")).empty());}
    }catch(const std::exception& e){std::cerr<<"FAIL "<<e.what()<<"\n";return 1;}
    std::cout<<"weather ok\n";return 0;
}
