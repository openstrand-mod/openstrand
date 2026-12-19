// The rep trace's build gate (reptrace.h unsupported) on fake images: installable on the pinned build, refused on the Xbox build.
#include "reptrace.h"
#include "image.h"
#include <iostream>
#include "../common/test_support.h"
int main(){try{
    static const mod::image::Run runs[]={{0x1000,0x1000,0x7ff0000}};static const mod::image::Map xmap{"xbox","00",runs,1};
    const auto rd=[](uint64_t,void*,size_t){return false;};
    mod::discovery::Sampler steam{rd,mod::image::Base(0x140000000ULL)},xbox{rd,mod::image::Base(0x140000000ULL,&xmap)};
    REQUIRE(mod::reptrace::unsupported(steam).empty());
    REQUIRE(!mod::reptrace::unsupported(xbox).empty());
    std::cout<<"reptrace: build gate passed\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
