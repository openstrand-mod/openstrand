#pragma once
// Tests only: a feature's pin table on the fake Xbox image (fakexbox.h). The table's own bytes for the build must pass; every pin
// that names Xbox bytes must differ from its pinned bytes and must refuse the pinned bytes standing in the Xbox image (a build
// that takes the pinned bytes for the Xbox build's would patch a place that is not the function).
#include "codepins.h"
#include "fakexbox.h"
#include <memory>
#include <string>
namespace mod::xboxpins {
// "" when the table behaves as above, else what does not.
inline std::string problems(const codepins::Table& t){
    std::string out;
    {
        auto img=std::make_unique<fakexbox::Image>();img->put(t);
        const std::string why=codepins::check(img->sampler,t);
        if(!why.empty())out+="the Xbox bytes are refused: "+why+"; ";
    }
    for(const auto& p:t) {
        if(p.builds.empty())continue;
        if(p.builds.size()!=1||std::string(p.builds[0].build)!="xbox"||p.builds[0].bytes.empty()){out+=std::string(p.name)+": not one non-empty xbox entry; ";continue;}
        if(p.builds[0].bytes==p.bytes)out+=std::string(p.name)+": the Xbox bytes are the pinned bytes (no entry needed); ";
        auto img=std::make_unique<fakexbox::Image>();img->put(t);
        auto pinned=p;pinned.builds.clear();img->put(pinned);   // this pin's pinned bytes where the Xbox bytes belong
        if(codepins::check(img->sampler,t).empty())out+=std::string(p.name)+": the pinned bytes pass on the Xbox build; ";
    }
    return out;
}
// How many pins of the table name Xbox bytes.
inline size_t withXbox(const codepins::Table& t){size_t n=0;for(const auto& p:t)n+=p.builds.empty()?0:1;return n;}
}
