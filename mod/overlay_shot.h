#pragma once
// Draws Dear ImGui's output into memory, without a graphics card: the editor's screens as pictures (overlay_shot.cpp), so that
// their look is worked on, and compared, without the game. Not part of mod.dll.
#include "../vendor/imgui/imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
namespace shot {
struct Picture { int w=0,h=0;std::vector<uint8_t> rgb;
    bool readPpm(const char* path){FILE* f=std::fopen(path,"rb");if(!f)return false;int m=0;bool ok=std::fscanf(f,"P6 %d %d %d",&w,&h,&m)==3&&m==255;std::fgetc(f);rgb.resize(size_t(w)*size_t(h)*3);ok=ok&&std::fread(rgb.data(),1,rgb.size(),f)==rgb.size();std::fclose(f);return ok;}
    bool writePpm(const char* path) const {FILE* f=std::fopen(path,"wb");if(!f)return false;std::fprintf(f,"P6\n%d %d\n255\n",w,h);std::fwrite(rgb.data(),1,rgb.size(),f);std::fclose(f);return true;}
    Picture scaled(int W,int H) const {Picture o;o.w=W;o.h=H;o.rgb.resize(size_t(W)*size_t(H)*3);
        for(int y=0;y<H;++y)for(int x=0;x<W;++x){const float u=(float(x)+.5f)*float(w)/float(W)-.5f,v=(float(y)+.5f)*float(h)/float(H)-.5f;const int x0=std::clamp(int(u),0,w-1),y0=std::clamp(int(v),0,h-1),x1=std::min(x0+1,w-1),y1=std::min(y0+1,h-1);const float a=std::clamp(u-float(x0),0.f,1.f),b=std::clamp(v-float(y0),0.f,1.f);
            for(int c=0;c<3;++c){auto p=[&](int X,int Y){return float(rgb[(size_t(Y)*size_t(w)+size_t(X))*3+size_t(c)]);};o.rgb[(size_t(y)*size_t(W)+size_t(x))*3+size_t(c)]=uint8_t((p(x0,y0)*(1-a)+p(x1,y0)*a)*(1-b)+(p(x0,y1)*(1-a)+p(x1,y1)*a)*b);}}
        return o;}
};
inline void textures(ImDrawData* d){if(d->Textures)for(ImTextureData* t:*d->Textures)if(t->Status!=ImTextureStatus_OK){if(t->Status==ImTextureStatus_WantDestroy){t->SetTexID(ImTextureID_Invalid);t->SetStatus(ImTextureStatus_Destroyed);continue;}t->SetTexID(ImTextureID(reinterpret_cast<uintptr_t>(t)));t->SetStatus(ImTextureStatus_OK);}}
inline void draw(ImDrawData* data,Picture& out){
    textures(data);
    for(const ImDrawList* l:data->CmdLists)for(const ImDrawCmd& cmd:l->CmdBuffer){
        const auto* t=reinterpret_cast<ImTextureData*>(uintptr_t(cmd.GetTexID()));if(!t)continue;
        const int cx0=std::max(0,int(cmd.ClipRect.x)),cy0=std::max(0,int(cmd.ClipRect.y)),cx1=std::min(out.w,int(cmd.ClipRect.z)),cy1=std::min(out.h,int(cmd.ClipRect.w));
        for(unsigned i=0;i+2<cmd.ElemCount;i+=3){
            const ImDrawVert* v[3];for(unsigned k=0;k<3;++k)v[k]=&l->VtxBuffer[int(l->IdxBuffer[int(cmd.IdxOffset+i+k)]+cmd.VtxOffset)];
            const float area=(v[1]->pos.x-v[0]->pos.x)*(v[2]->pos.y-v[0]->pos.y)-(v[2]->pos.x-v[0]->pos.x)*(v[1]->pos.y-v[0]->pos.y);if(std::fabs(area)<1e-6f)continue;
            const int x0=std::max(cx0,int(std::floor(std::min({v[0]->pos.x,v[1]->pos.x,v[2]->pos.x})))),x1=std::min(cx1-1,int(std::ceil(std::max({v[0]->pos.x,v[1]->pos.x,v[2]->pos.x}))));
            const int y0=std::max(cy0,int(std::floor(std::min({v[0]->pos.y,v[1]->pos.y,v[2]->pos.y})))),y1=std::min(cy1-1,int(std::ceil(std::max({v[0]->pos.y,v[1]->pos.y,v[2]->pos.y}))));
            // The top-left rule, so that two triangles that share an edge never draw a pixel twice.
            auto edge=[&](const ImDrawVert* a,const ImDrawVert* b){const float dx=(b->pos.x-a->pos.x)*(area>0?1.f:-1.f),dy=(b->pos.y-a->pos.y)*(area>0?1.f:-1.f);return dy<0||(dy==0&&dx>0);};
            const bool own[3]={edge(v[1],v[2]),edge(v[2],v[0]),edge(v[0],v[1])};
            for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){const float px=float(x)+.5f,py=float(y)+.5f;float b[3];bool in=true;
                for(int k=0;k<3&&in;++k){const auto *p=v[(k+1)%3],*q=v[(k+2)%3];b[k]=((p->pos.x-px)*(q->pos.y-py)-(q->pos.x-px)*(p->pos.y-py))/area;in=b[k]>0||(b[k]==0&&own[k]);}
                if(!in)continue;
                float c[4]={0,0,0,0},u=0,w=0;for(int k=0;k<3;++k){u+=b[k]*v[k]->uv.x;w+=b[k]*v[k]->uv.y;for(int n=0;n<4;++n)c[n]+=b[k]*float((v[k]->col>>(8*n))&255);}
                const float tx=u*float(t->Width)-.5f,ty=w*float(t->Height)-.5f;const int X=int(std::floor(tx)),Y=int(std::floor(ty));const float fx=tx-float(X),fy=ty-float(Y);
                auto a=[&](int n,int m){n=std::clamp(n,0,t->Width-1);m=std::clamp(m,0,t->Height-1);const uint8_t* s=static_cast<const uint8_t*>(const_cast<ImTextureData*>(t)->GetPixelsAt(n,m));return float(s[t->BytesPerPixel-1]);};
                const float alpha=(a(X,Y)*(1-fx)*(1-fy)+a(X+1,Y)*fx*(1-fy)+a(X,Y+1)*(1-fx)*fy+a(X+1,Y+1)*fx*fy)/255.f*c[3]/255.f;if(alpha<=0)continue;
                uint8_t* o=&out.rgb[(size_t(y)*size_t(out.w)+size_t(x))*3];for(int n=0;n<3;++n)o[n]=uint8_t(std::clamp(float(o[n])*(1-alpha)+c[n]*alpha,0.f,255.f));}}}
}
}
