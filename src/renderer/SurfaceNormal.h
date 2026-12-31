// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/Archive.h"
#include "src/textures/Texture.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

inline void SurfaceMips(RgbaImage& out,std::vector<float> coverage,bool glass=false) {
    const auto encode=[](float value){return uint8_t(std::lround(std::clamp(value,0.f,1.f)*255.f));};
    const auto pack=[&](uint8_t* target,float x,float y,float z,float h) {
        const float inv=1.f/std::max(1.e-10f,std::sqrt(x*x+y*y+z*z));
        target[0]=encode(.5f+.5f*x*inv);target[1]=encode(.5f+.5f*y*inv);
        target[2]=encode(.5f+.5f*z*inv);target[3]=encode(h);
    };
    int w=out.width,h=out.height;
    while(w>1||h>1) {
        const int mw=std::max(1,w/2),mh=std::max(1,h/2);
        const auto& prev=out.mipLevels.empty()?out.rgba:out.mipLevels.back().rgba;
        RgbaMipLevel level;level.width=mw;level.height=mh;level.rgba.resize(size_t(mw)*mh*4);
        std::vector<float> nextCoverage(size_t(mw)*mh);
        for(int y=0;y<mh;++y)for(int x=0;x<mw;++x) {
            float nx=0,ny=0,nz=0,sum=0,weights=0,panes=0;
            const int x0=x*w/mw,x1=(x+1)*w/mw,y0=y*h/mh,y1=(y+1)*h/mh;
            for(int yy=y0;yy<y1;++yy)for(int xx=x0;xx<x1;++xx) {
                const size_t i=size_t(yy)*w+xx;
                const auto* p=prev.data()+i*4;
                const float a=coverage[i];weights+=a;
                nx+=(p[0]/127.5f-1.f)*a;ny+=(p[1]/127.5f-1.f)*a;
                if(glass)panes+=p[2]*a;
                else nz+=(p[2]/127.5f-1.f)*a;
                sum+=p[3]/255.f*a;
            }
            const size_t dest=size_t(y)*mw+x;
            nextCoverage[dest]=weights/float((x1-x0)*(y1-y0));
            if(glass&&weights>1.e-6f) {
                auto* pixel=level.rgba.data()+4*dest;
                pixel[0]=encode(.5f+.5f*nx/weights);
                pixel[1]=encode(.5f+.5f*ny/weights);
                pixel[2]=uint8_t(std::lround(panes/weights));
                pixel[3]=encode(sum/weights);
            } else if(weights>1.e-6f)pack(level.rgba.data()+4*dest,nx,ny,nz,sum/weights);
            else {
                pack(level.rgba.data()+4*dest,0,0,1,0);
                if(glass)level.rgba[4*dest+2]=0;
            }
        }
        out.mipLevels.push_back(std::move(level));coverage.swap(nextCoverage);w=mw;h=mh;
    }
}

inline RgbaImage VcsSurfaceNormal(const uint8_t* rgba,int width,int height,bool clampU,bool clampV) {
    RgbaImage out;
    if(!rgba||width<1||height<1||width>4096||height>4096)return out;
    out.width=width;out.height=height;out.pspRaster=true;out.pspClampU=clampU;out.pspClampV=clampV;
    const size_t count=size_t(width)*height;
    const static auto linear=[] {
        std::array<float,256> values{};
        for(size_t i=0;i<values.size();++i) {
            const float v=float(i)/255.f;
            values[i]=v<=.04045f?v/12.92f:std::pow((v+.055f)/1.055f,2.4f);
        }
        return values;
    }();
    const auto encode=[](float value){return uint8_t(std::lround(std::clamp(value,0.f,1.f)*255.f));};
    const auto pack=[&](uint8_t* target,float x,float y,float z,float h) {
        const float inv=1.f/std::max(1.e-10f,std::sqrt(x*x+y*y+z*z));
        target[0]=encode(.5f+.5f*x*inv);target[1]=encode(.5f+.5f*y*inv);
        target[2]=encode(.5f+.5f*z*inv);target[3]=encode(h);
    };
    const auto coordinate=[](int p,int extent,bool clamp) {
        if(clamp)return std::clamp(p,0,extent-1);
        return p<0?p+extent:(p>=extent?p-extent:p);
    };
    std::vector<float> heights(count),coverage(count);
    for(size_t i=0;i<count;++i) {
        const auto* pixel=rgba+4*i;
        heights[i]=.2126f*linear[pixel[0]]+.7152f*linear[pixel[1]]+.0722f*linear[pixel[2]];
        coverage[i]=pixel[3]/255.f;
    }
    out.rgba.resize(count*4);
    for(int y=0;y<height;++y)for(int x=0;x<width;++x) {
        const size_t center=size_t(y)*width+x;
        const float h=heights[center];
        const auto sample=[&](int dx,int dy) {
            const size_t i=size_t(coordinate(y+dy,height,clampV))*width+coordinate(x+dx,width,clampU);
            return h+(heights[i]-h)*coverage[i];
        };
        const float dx=(3*(sample(1,-1)-sample(-1,-1))+10*(sample(1,0)-sample(-1,0))+
            3*(sample(1,1)-sample(-1,1)))/32.f;
        const float dy=(3*(sample(-1,1)-sample(-1,-1))+10*(sample(0,1)-sample(0,-1))+
            3*(sample(1,1)-sample(1,-1)))/32.f;
        const float strength=3.0f*coverage[center];
        pack(out.rgba.data()+4*center,-strength*dx,-strength*dy,1.f,coverage[center]>0?h:0.f);
    }
    SurfaceMips(out,std::move(coverage));
    return out;
}

inline const CDirectTextureResource* WorldDetailTexture(
    const CDirectTextureResource& source,const std::vector<CDirectTextureResource>& dictionary,const char* suffix) {
    if(source.name.empty())return nullptr;
    const auto baseName=[](std::string text) {
        for(char& c:text)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
        const auto dot=text.rfind('.');
        if(dot!=std::string::npos){
            const auto ext=text.substr(dot);
            if(ext==".xtx"||ext==".chk"||ext==".png"||ext==".dds"||ext==".tga"||ext==".bmp")text.resize(dot);
        }
        return text;
    };
    const auto wanted=baseName(source.name)+suffix;
    for(const auto& texture:dictionary) {
        if(texture.name.size()!=wanted.size()&&texture.name.size()!=wanted.size()+4)continue;
        if(texture.source==source.source&&texture.baseOffset==source.baseOffset&&
            texture.scopeSectorIndex==source.scopeSectorIndex&&texture.width>0&&texture.height>0&&
            !texture.rgba.empty()&&baseName(texture.name)==wanted)return &texture;
    }
    return nullptr;
}

enum class eSurfaceOwner { Other, Prop, Vegetation };
inline eSurfaceOwner SurfaceModelName(std::string name) {
    for(char& ch:name)if(ch>='A'&&ch<='Z')ch=char(ch-'A'+'a');
    if(name.rfind("lod_veg_",0)==0||name.rfind("slod_veg_",0)==0||
        name.find("palwee")!=std::string::npos||name.find("frond")!=std::string::npos||
        name.rfind("veg_",0)==0||name.rfind("vgsn_nitree",0)==0||name.find("palm")!=std::string::npos||
        (name.find("tree")!=std::string::npos&&name.find("street")==std::string::npos))
        return eSurfaceOwner::Vegetation;
    if(name.rfind("prop_",0)==0||name.rfind("dyn_",0)==0)return eSurfaceOwner::Prop;
    return eSurfaceOwner::Other;
}

inline const CDirectTextureResource* WorldAuthoredNormal(const CDirectTextureResource& source,
        const std::vector<CDirectTextureResource>& dictionary) {
    const auto* normal=WorldDetailTexture(source,dictionary,"_n");
    return normal?normal:WorldDetailTexture(source,dictionary,"_normal");
}
inline const CDirectTextureResource* WorldAuthoredHeight(const CDirectTextureResource& source,
        const std::vector<CDirectTextureResource>& dictionary) {
    const auto* height=WorldDetailTexture(source,dictionary,"_height");
    return height?height:WorldDetailTexture(source,dictionary,"_bump");
}
template<class Image>
RgbaImage SurfaceDetail(const Image& diffuse,const Image* normal,const Image* bump,bool glass=false) {
    if(diffuse.width<=0||diffuse.height<=0||diffuse.rgba.size()!=size_t(diffuse.width)*diffuse.height*4u)return {};
    auto detail=VcsSurfaceNormal(diffuse.rgba.data(),diffuse.width,diffuse.height,
        diffuse.pspRaster&&diffuse.pspClampU,diffuse.pspRaster&&diffuse.pspClampV);
    if(detail.rgba.empty()||(!glass&&!normal&&!bump))return detail;
    const auto valid=[](const Image* image){
        return image&&image->width>0&&image->height>0&&image->rgba.size()==size_t(image->width)*image->height*4;
    };
    const auto sample=[&](const Image& image,int x,int y) {
        const float fx=(float(x)+.5f)*image.width/detail.width-.5f;
        const float fy=(float(y)+.5f)*image.height/detail.height-.5f;
        const int x0=int(std::floor(fx)),y0=int(std::floor(fy));
        std::array<float,3> result{};
        for(int j=0;j<2;++j)for(int i=0;i<2;++i){
            const int ix=diffuse.pspRaster&&diffuse.pspClampU?std::clamp(x0+i,0,image.width-1):
                (x0+i+image.width)%image.width;
            const int iy=diffuse.pspRaster&&diffuse.pspClampV?std::clamp(y0+j,0,image.height-1):
                (y0+j+image.height)%image.height;
            const float w=(i?fx-x0:1-fx+x0)*(j?fy-y0:1-fy+y0);
            const uint8_t* p=image.rgba.data()+(size_t(iy)*image.width+ix)*4;
            for(int c=0;c<3;++c)result[c]+=p[c]*w;
        }
        return result;
    };
    const bool useNormal=valid(normal),useBump=valid(bump);
    std::vector<float> coverage(size_t(detail.width)*detail.height);
    for(int y=0;y<detail.height;++y)for(int x=0;x<detail.width;++x){
        const size_t i=size_t(y)*detail.width+x;
        uint8_t* pixel=detail.rgba.data()+4*i;
        coverage[i]=diffuse.rgba[i*4+3]/255.f;
        if(useNormal&&coverage[i]>0){
            auto n=sample(*normal,x,y);
            for(float& c:n)c=c/127.5f-1.f;
            const float length=std::hypot(n[0],n[1],n[2]);
            if(length>.01f)for(int c=0;c<3;++c)pixel[c]=uint8_t(std::lround(std::clamp(n[c]/length*.5f+.5f,0.f,1.f)*255.f));
        }
        if(useBump){
            const auto b=sample(*bump,x,y);
            pixel[3]=uint8_t(std::lround(std::clamp(.2126f*b[0]+.7152f*b[1]+.0722f*b[2],0.f,255.f)));
        }
    }
    if(glass) {
        // # Window sheets often include the facade. Use the mortar and trim # as the raised surface. B stores pane coverage through every mip.
        const int w=detail.width,h=detail.height;
        const auto index=[&](int x,int y) {
            x=detail.pspClampU?std::clamp(x,0,w-1):(x+w)%w;
            y=detail.pspClampV?std::clamp(y,0,h-1):(y+h)%h;
            return size_t(y)*w+x;
        };
        const auto unit=[](float v){return std::clamp(v,0.f,1.f);};
        const auto luminance=[&](size_t i) {
            const auto* p=diffuse.rgba.data()+4*i;
            return (.2126f*p[0]+.7152f*p[1]+.0722f*p[2])/255.f;
        };
        float mean=0,weight=0;
        for(size_t i=0;i<coverage.size();++i) {
            mean+=coverage[i]*luminance(i);
            weight+=coverage[i];
        }
        mean/=std::max(.0001f,weight);
        for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
            const size_t i=index(x,y);
            const auto* p=diffuse.rgba.data()+4*i;
            auto* dest=detail.rgba.data()+4*i;
            const float l=luminance(i);
            const float tint=unit((float(p[2])-p[0])/44.f);
            const float recess=unit(.48f+3.8f*(mean-l));
            const float glassTone=unit(.82f-1.45f*l+.58f*tint);
            const float translucent=unit((.97f-coverage[i])*3.f);
            const auto contrast=[&](int dx,int dy) {
                const auto j=index(x+dx,y+dy);
                return std::abs(luminance(j)-l)*coverage[j];
            };
            const float edge=std::max(contrast(-1,0)+contrast(1,0),contrast(0,-1)+contrast(0,1));
            const float pane=std::max(translucent,unit(.68f*recess+.72f*glassTone))*
                (1.f-.76f*unit((edge-.035f)*3.5f));
            dest[2]=uint8_t(std::lround(pane*255.f));
            if(!useBump)dest[3]=uint8_t(std::lround(232.f-150.f*pane));
        }
        if(!useNormal)for(int y=0;y<h;++y)for(int x=0;x<w;++x) {
            const size_t i=index(x,y);
            auto* dest=detail.rgba.data()+4*i;
            const auto height=[&](int dx,int dy) {
                const size_t j=index(x+dx,y+dy);
                return (float(detail.rgba[j*4+3])-dest[3])*coverage[j]/255.f;
            };
            const float sx=height(-1,0)-height(1,0),sy=height(0,-1)-height(0,1);
            const float gain=112.f/std::sqrt(1.f+sx*sx+sy*sy);
            dest[0]=uint8_t(std::lround(127.5f+sx*gain));
            dest[1]=uint8_t(std::lround(127.5f+sy*gain));
        }
    }
    detail.mipLevels.clear();SurfaceMips(detail,std::move(coverage),glass);return detail;
}

inline bool SurfacePomEligible(std::string name,float reflection,bool authoredEnvironment) {
    for(char& c:name)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
    const auto has=[&](const char* token){return name.find(token)!=std::string::npos;};
    if(authoredEnvironment||has("glass")||has("chrome")||has("mirror")||has("windscreen")||
        has("window")||has("headlight")||has("lighton")||has("lightoff"))return false;
    if(has("tyre")||has("tire")||has("rubber")||has("tread")||has("sidewall"))return true;
    (void)reflection;
    return !has("rim")&&!has("hubcap")&&!has("polished")&&!has("reflect")&&!has("lens");
}
