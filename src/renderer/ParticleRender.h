// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/textures/Texture.h"
#include "src/weapons/WeaponTypes.h"
#include "src/renderer/effects/BloodFootprint.h"
#include "src/core/NativeRandom.h"
#include <algorithm>
#include <cmath>
#include <functional>
#include <string>

struct CNativeParticleRenderContext {
    std::function<uint32_t()> nextRandom;
    uint32_t milliseconds=1;
    uint8_t lookDirection=0;
    bool psp=false;
    CVector windVelocity{};
    std::array<float,2> viewport{};
};

struct CNativeParticleRenderRandom {
    const CNativeParticleRenderContext& context;
    uint32_t fallback=180371;
    float between(float low,float high) {
        const uint32_t value=context.nextRandom?context.nextRandom():VcsNativeRandom(fallback);
        return low+(high-low)*(float(value)/2147483648.0f);
    }
};

inline std::vector<size_t> ParticleDrawOrder(
    const std::vector<CParticle>& particles,const float* view) {
    std::vector<size_t> order(particles.size());
    for(size_t index=0;index<order.size();++index)order[index]=index;
    const auto depth=[&](size_t index) {
        if(!view)return 0.0f;
        const auto& point=particles[index].position;
        const float value=view[2]*point.x+view[6]*point.y+view[10]*point.z+view[14];
        return std::isfinite(value)?value:0.0f;
    };
    std::sort(order.begin(),order.end(),[&](size_t first,size_t second) {
        const auto& a=particles[first];const auto& b=particles[second];
        const bool nativeA=a.nativePhysics&&a.nativeType>=0;
        const bool nativeB=b.nativePhysics&&b.nativeType>=0;
        if(nativeA!=nativeB)return nativeA;
        if(nativeA)return a.nativeType!=b.nativeType?a.nativeType<b.nativeType:first>second;
        const float aDepth=depth(first),bDepth=depth(second);
        return aDepth!=bDepth?aDepth<bDepth:first<second;
    });
    return order;
}

inline bool ParticleUsesSurfaceDepthOffset(const CParticle& particle) {
    if(particle.kind==eParticleKind::Spark)return true;
    if(particle.nativePresentation.enabled)return false;
    return particle.waterSurface || particle.kind == eParticleKind::BloodPool ||
        (particle.nativePhysics &&
            (particle.nativeType == 76 || particle.nativeType == 77));
}

// # Ghostrider Vic - Inflate a small dome, then leave a spreading ring where it burst.
template<class Emit>
inline void VcsDrawBoilingBubble(const CParticle& bubble,bool lava,Emit emit) {
    const float age=1.f-std::clamp(bubble.remaining/std::max(.001f,bubble.lifetime),0.f,1.f);
    const float swell=std::min(1.f,age/.64f);
    const float burst=std::clamp((age-.64f)/.36f,0.f,1.f);
    const float radius=bubble.size*(.36f+.30f*swell+.23f*burst);
    const float height=radius*(.35f+.60f*swell)*std::max(0.f,1.f-5.f*burst);
    const float opacity=std::min(1.f,age*12.f)*(1.f-burst);
    const auto& p=bubble.position;
    using Color=std::array<float,4>;
    const Color edge=lava?Color{1.f,.32f,.03f,.87f*opacity}:Color{.69f,.92f,1.f,.80f*opacity};
    const Color fill=lava?Color{.72f,.07f,.01f,.60f*opacity}:Color{.12f,.33f,.39f,.42f*opacity};
    const Color shine=lava?Color{1.f,.9f,.44f,.92f*opacity}:Color{.96f,1.f,1.f,.93f*opacity};
    constexpr std::array<float,12> circle{1,.8660254f,.5f,0,-.5f,-.8660254f,-1,-.8660254f,-.5f,0,.5f,.8660254f};
    const auto point=[&](unsigned i,float scale,float lift) {
        return CVector{p.x+radius*scale*circle[i%12],p.y+radius*scale*circle[(i+9)%12],
            p.z+height*lift};
    };
    const CVector top{p.x,p.y,p.z+height};
    const float inner=.72f+.22f*burst;
    for(unsigned i=0;i<12;++i) {
        const auto a=point(i,1,0),b=point(i+1,1,0);
        const auto c=point(i+1,inner,.69f),d=point(i,inner,.69f);
        const auto& rim=(i==3||i==4)?shine:edge;
        emit(a,edge);emit(b,edge);emit(c,rim);
        emit(c,rim);emit(d,rim);emit(a,edge);
        if(height>0) {
            emit(d,fill);emit(c,fill);emit(top,i==4?shine:fill);
        }
    }
}

inline CVector SwimmingSurfaceVertex(const CParticle& particle,
    float horizontal,float vertical) {
    const float cosine=std::cos(particle.waterHeading),sine=std::sin(particle.waterHeading);
    return {particle.position.x-sine*horizontal+cosine*vertical,
        particle.position.y+cosine*horizontal+sine*vertical,particle.position.z};
}

template<class Vertex>
inline void AlexiaBloodDrop(const CParticle& drop,const CVector& right,
    const CVector& up,Vertex vertex) {
    const auto dot=[&](const CVector& v) {
        return drop.velocity.x*v.x+drop.velocity.y*v.y+drop.velocity.z*v.z;
    };
    float x=dot(right),y=dot(up);
    const float speed=std::hypot(x,y);
    if(speed>.01f){x/=speed;y/=speed;}else{x=0;y=-1;}
    const float length=drop.size*(1.f+std::min(speed,5.f)*.16f);
    const float width=drop.size*.65f;
    const auto point=[&](float along,float across,float alpha) {
        const float u=x*along*length-y*across*width;
        const float v=y*along*length+x*across*width;
        vertex(drop.position.x+right.x*u+up.x*v,drop.position.y+right.y*u+up.y*v,
            drop.position.z+right.z*u+up.z*v,alpha);
    };
    point(.20f,0,1);
    point(1,0,.82f);point(.73f,.72f,.78f);point(.10f,1,.65f);
    point(-1.35f,0,.19f);point(.10f,-1,.65f);point(.73f,-.72f,.78f);point(1,0,.82f);
}

inline CVector BloodPoolVertex(const CParticle& particle,
    float horizontal,float vertical) {
    return VcsBloodFootprint::vertex(particle,horizontal,vertical);
}

inline bool ParticleSmokeTexture(const std::string& name) {
    return name=="smoke1"||name=="smoke2"||name=="smoke3"||
        name=="smoke4"||name=="smoke5"||name=="smokeii_3";
}

inline bool BloodTexture(const std::string& name) {
    return name=="blood"||name=="bloodsplat2"||name=="bloodpool_64";
}

inline RgbaImage InfectedBloodMask(const RgbaImage& source) {
    RgbaImage mask;
    if(source.width<=0||source.height<=0||
        source.rgba.size()!=size_t(source.width)*size_t(source.height)*4)return mask;
    mask.width=source.width;mask.height=source.height;mask.rgba=source.rgba;
    unsigned peak=0;
    bool hasAlpha=false;
    for(size_t i=0;i<mask.rgba.size();i+=4) {
        if(mask.rgba[i+3]!=255)hasAlpha=true;
        if(mask.rgba[i+3])peak=std::max<unsigned>(peak,std::max({mask.rgba[i],mask.rgba[i+1],mask.rgba[i+2]}));
    }
    for(size_t i=0;i<mask.rgba.size();i+=4) {
        const unsigned brightest=std::max({mask.rgba[i],mask.rgba[i+1],mask.rgba[i+2]});
        const unsigned normalized=peak?std::min(255u,255u*brightest/peak):0u;
        const unsigned alpha=hasAlpha?mask.rgba[i+3]:normalized;
        const uint8_t intensity=uint8_t(hasAlpha?(128u+normalized/2u)*alpha/255u:normalized);
        mask.rgba[i]=mask.rgba[i+1]=mask.rgba[i+2]=intensity;
        mask.rgba[i+3]=uint8_t(alpha);
    }
    return mask;
}

inline bool FlameTexture(const std::string& name) {
    return name.size()==6&&name.compare(0,5,"flame")==0&&name[5]>='1'&&name[5]<='5';
}

inline bool FireMaskTexture(const std::string& name) {
    return FlameTexture(name)||name=="muzzleflash"||
        (name.size()==9&&name.compare(0,8,"gunflash")==0&&name[8]>='1'&&name[8]<='4');
}

inline RgbaImage TintableFlameMask(const RgbaImage& source) {
    auto mask=source;
    const auto neutralize=[](auto& pixels) {
        for(size_t i=0;i+3<pixels.size();i+=4) {
            const auto value=std::max({pixels[i],pixels[i+1],pixels[i+2]});
            pixels[i]=pixels[i+1]=pixels[i+2]=value;
        }
    };
    neutralize(mask.rgba);
    for(auto& level:mask.mipLevels)neutralize(level.rgba);
    return mask;
}

inline std::string ParticleTextureKey(const char* name,bool nativePixels=false,bool infected=false) {
    if(!name)return {};
    if(infected&&BloodTexture(name))return "infected:"+std::string(name);
    if(infected&&FireMaskTexture(name))return "tinted:"+std::string(name);
    return nativePixels&&ParticleSmokeTexture(name)?"native:"+std::string(name):std::string(name);
}

inline bool PrepareSmokeTexture(const std::string& name, RgbaImage& image) {
    if(!ParticleSmokeTexture(name)||image.width<=0||image.height<=0||
        image.rgba.size()!=size_t(image.width)*size_t(image.height)*4)return false;
    for(size_t offset=3;offset<image.rgba.size();offset+=4)
        if(image.rgba[offset]!=255)return false;
    for(size_t offset=0;offset<image.rgba.size();offset+=4) {
        const unsigned coverage=std::max({image.rgba[offset],image.rgba[offset+1],image.rgba[offset+2]});
        for(size_t channel=0;channel<3;++channel)
            image.rgba[offset+channel]=coverage?uint8_t(unsigned(image.rgba[offset+channel])*255u/coverage):255;
        image.rgba[offset+3]=uint8_t(coverage);
    }
    return true;
}

inline bool ParticleBillboardAxes(const float* view,float* right,float* up) {
    float rightLength=0.0f;
    for(int axis=0;axis<3;++axis) {
        right[axis]=view[axis*4];
        up[axis]=view[axis*4+1];
        rightLength+=right[axis]*right[axis];
    }
    if(!std::isfinite(rightLength)||rightLength<1e-12f)return false;
    rightLength=std::sqrt(rightLength);
    float projection=0.0f;
    for(int axis=0;axis<3;++axis) {
        right[axis]/=rightLength;
        projection+=right[axis]*up[axis];
    }
    float upLength=0.0f;
    for(int axis=0;axis<3;++axis) {
        up[axis]-=right[axis]*projection;
        upLength+=up[axis]*up[axis];
    }
    if(!std::isfinite(upLength)||upLength<1e-12f)return false;
    upLength=std::sqrt(upLength);
    for(int axis=0;axis<3;++axis)up[axis]/=upLength;
    return true;
}

enum class eNativeParticleBlend { Additive, AlphaAdditive, Alpha };

inline eNativeParticleBlend NativeParticleBlend(const CParticle& particle) {
    if(particle.nativePresentation.flags&0x04u)return eNativeParticleBlend::Alpha;
    if(particle.nativePresentation.flags&0x80u)return eNativeParticleBlend::AlphaAdditive;
    return eNativeParticleBlend::Additive;
}

inline std::array<uint8_t,4> NativeParticleColor(const CParticle& particle) {
    std::array<uint8_t,4> color;
    for(size_t channel=0;channel<3;++channel)
        color[channel]=uint8_t((unsigned(particle.nativeColor[channel])*particle.nativePresentation.intensity)>>8);
    color[3]=particle.nativePresentation.alpha;
    return color;
}

inline bool NativeParticleScreenSpace(const CParticle& particle) {
    return particle.nativePresentation.enabled && (particle.nativePresentation.flags & 0x400u) != 0;
}

struct CScreenParticleQuad {
    std::array<std::array<float,2>,4> vertices{};
    std::array<std::array<float,2>,4> uv{{{0,0},{0,1},{1,1},{1,0}}};
};

inline bool NativeScreenParticleQuad(const CParticle& particle,
    CScreenParticleQuad& quad,const CNativeParticleRenderContext& context={}) {
    const auto& presentation=particle.nativePresentation;
    if(!NativeParticleScreenSpace(particle)||presentation.alpha==0||
        !std::isfinite(particle.remaining)||particle.remaining<=0||
        !std::isfinite(particle.size)||particle.size<=0||
        !std::isfinite(particle.position.x)||!std::isfinite(particle.position.y)||
        !std::isfinite(presentation.textureStretch[0])||!std::isfinite(presentation.textureStretch[1]))
        return false;
    // # Native DRAWTOP2D uses screen-pixel coordinates and a 63-pixel base; its rain stretch scales by the current raster frame.
    const bool rain=particle.nativePhysics&&
        ((particle.nativeType==85)||
         particle.nativeType==34||particle.nativeType==35);
    const float stretchScale=rain?float(particle.nativeFrame):1.0f;
    CNativeParticleRenderRandom random{context};
    const float halfWidth=particle.size*std::max(0.0f,
        63.0f+random.between(.1f,1.0f)*presentation.textureStretch[0]*stretchScale);
    const float halfHeight=particle.size*std::max(0.0f,
        63.0f+random.between(.1f,1.0f)*presentation.textureStretch[1]*stretchScale);
    if(!std::isfinite(halfWidth)||!std::isfinite(halfHeight)||halfWidth<=0||halfHeight<=0)return false;
    const float radians=float(presentation.rotation)*0.017453292519943295f;
    const float cosine=std::cos(radians),sine=std::sin(radians);
    const std::array<std::array<float,2>,4> corners{{{-1,-1},{-1,1},{1,1},{1,-1}}};
    for(size_t index=0;index<corners.size();++index) {
        const float x=corners[index][0]*halfWidth,y=corners[index][1]*halfHeight;
        quad.vertices[index]={particle.position.x+cosine*x-sine*y,
            particle.position.y+sine*x+cosine*y};
    }
    return true;
}

struct CNativeParticleQuad {
    std::array<CVector,4> vertices{};
    std::array<std::array<float,2>,4> uv{{{0,0},{0,1},{1,1},{1,0}}};
};

inline bool NativeParticleQuad(const CParticle& particle,
    const float* view,const float* projection,float nativeFieldOfView,CNativeParticleQuad& quad,
    const CNativeParticleRenderContext& context={}) {
    const auto& presentation=particle.nativePresentation;
    if(!presentation.enabled||!presentation.alpha||!std::isfinite(particle.size)||particle.size<=0||
        !std::isfinite(nativeFieldOfView)||nativeFieldOfView<=0||nativeFieldOfView>=180||
        !std::isfinite(projection[0])||!std::isfinite(projection[5])||
        std::fabs(projection[0])<.000001f||projection[5]<=0)return false;
    float right[3],up[3];
    if(!ParticleBillboardAxes(view,right,up))return false;
    const auto project=[&](const CVector& point,std::array<float,3>& screen) {
        const float x=view[0]*point.x+view[4]*point.y+view[8]*point.z+view[12];
        const float y=view[1]*point.x+view[5]*point.y+view[9]*point.z+view[13];
        const float z=view[2]*point.x+view[6]*point.y+view[10]*point.z+view[14];
        const float w=projection[3]*x+projection[7]*y+projection[11]*z+projection[15];
        if(!std::isfinite(w)||w<=.000001f)return false;
        const float clipZ=projection[2]*x+projection[6]*y+projection[10]*z+projection[14];
        if(clipZ<-w||clipZ>w)return false;
        screen={(projection[0]*x+projection[4]*y+projection[8]*z+projection[12])/w*320.0f,
            -(projection[1]*x+projection[5]*y+projection[9]*z+projection[13])/w*224.0f,-z};
        return std::isfinite(screen[0])&&std::isfinite(screen[1])&&screen[2]>.000001f;
    };
    // # The hydrant uses the water spray instead of its own sprite.
    if(particle.nativeType==47)return false;
    CVector center=particle.position;
    if(particle.nativeType==89)center.z+=particle.size;
    std::array<float,3> screen;
    if(!project(center,screen))return false;
    const float aspect=std::fabs(projection[5]/projection[0]);
    float width=640.0f/(aspect*screen[2]),height=448.0f/screen[2];
    if(presentation.flags&0x4000u) {
        const CVector eye{
            -(view[0]*view[12]+view[1]*view[13]+view[2]*view[14]),
            -(view[4]*view[12]+view[5]*view[13]+view[6]*view[14]),
            -(view[8]*view[12]+view[9]*view[13]+view[10]*view[14])};
        const float dx=particle.position.x-eye.x,dy=particle.position.y-eye.y,dz=particle.position.z-eye.z;
        const float length=std::hypot(dx,dy,dz);
        const float horizontal=length>.000001f?std::hypot(dx,dy)/length:0;
        if(horizontal>.001f) {
            // # PS2 narrows the sprite. PSP shortens it.
            const float scale=std::max(0.0f,
                std::cos(float(unsigned(horizontal*256.0f))*(6.283185307179586f/1024.0f)));
            if(!context.psp)width*=scale;
            else height*=scale;
        }
    }
    if(particle.nativeType==11) {
        width=std::max(12.0f,width+presentation.textureStretch[0]);
        height=std::max(12.0f,height+presentation.textureStretch[1]);
    } else {
        const bool smoke=particle.nativeType==33||particle.nativeType==55||particle.nativeType==56||
            particle.nativeType==57||particle.nativeType==61||particle.nativeType==65||
            particle.nativeType==66||particle.nativeType==67;
        const bool side=smoke&&(context.lookDirection==1||context.lookDirection==2);
        CNativeParticleRenderRandom random{context};
        width+=random.between(side?1.0f:.1f,side?7.5f:1.0f)*presentation.textureStretch[0];
        height+=random.between(.1f,1.0f)*presentation.textureStretch[1];
    }
    // # BEASTIE uses rotation to steer its motion, but its native sprite is upright.
    const bool beastie=particle.nativePhysics&&
        ((particle.nativeType==84));
    const int16_t spriteRotation=beastie?0:presentation.rotation;
    if(particle.nativeType==74&&spriteRotation!=0&&presentation.alpha==255)return false;
    float rotation=float(spriteRotation)*.017453292519943295f;
    float halfWidth=particle.size*width,halfHeight=particle.size*height;
    if(spriteRotation==0&&(presentation.flags&0x08u)) {
        if(presentation.screenTrailValid) {
            const float dx=screen[0]-presentation.previousScreen[0];
            const float dy=screen[1]-presentation.previousScreen[1];
            const float length=std::hypot(dx,dy);
            const float maximumLength=std::hypot(particle.velocity.x,particle.velocity.y,particle.velocity.z)*
                presentation.updateSeconds*width*2;
            if(length>.000001f&&std::isfinite(maximumLength)) {
                rotation=std::atan2(dx,dy);
                halfHeight+=std::min(length,std::max(0.0f,maximumLength))*presentation.trailLength;
            }
        }
        presentation.previousScreen={screen[0],screen[1]};
        presentation.screenTrailValid=true;
    } else if(spriteRotation==0&&(presentation.flags&0x10u)) {
        const CVector previous{particle.position.x-particle.velocity.x*.02f,
            particle.position.y-particle.velocity.y*.02f,particle.position.z-particle.velocity.z*.02f};
        std::array<float,3> previousScreen;
        if(project(previous,previousScreen)) {
            const float dx=screen[0]-previousScreen[0],dy=screen[1]-previousScreen[1];
            const float length=std::hypot(dx,dy);
            if(length>.000001f) {
                rotation=std::atan2(dx,dy);
                halfHeight+=length*presentation.trailLength;
            }
        }
    } else if(spriteRotation==0&&(presentation.flags&0x100u))
        halfHeight=(particle.size+std::fabs(particle.velocity.z*.2f)*presentation.trailLength)*height;
    else if(spriteRotation==0&&particle.nativeType==35)halfWidth*=.05f;
    else if(spriteRotation==0&&particle.nativeType==89)halfWidth=width*.01f;
    const float cameraScale=(.7002065181732178f/std::tan(nativeFieldOfView*.008726646259971648f));
    halfWidth*=cameraScale;halfHeight*=cameraScale;
    if(!std::isfinite(halfWidth)||!std::isfinite(halfHeight)||halfWidth<=0||halfHeight<=0)return false;
    const float cosine=std::cos(rotation),sine=std::sin(rotation);
    if (particle.kind == eParticleKind::Spark && context.viewport[0] > 0 && context.viewport[1] > 0) {
        // # A spark can be thinner than one pixel before it reaches its draw distance.
        const float x = context.viewport[0] / 640.0f;
        const float y = context.viewport[1] / 448.0f;
        halfWidth = std::max(halfWidth, .5f / std::hypot(cosine * x, sine * y));
        halfHeight = std::max(halfHeight, .5f / std::hypot(sine * x, cosine * y));
    }
    const float horizontalScale=screen[2]/(320.0f*projection[0]);
    const float verticalScale=-screen[2]/(224.0f*projection[5]);
    const std::array<std::array<float,2>,4> corners{{{-1,-1},{-1,1},{1,1},{1,-1}}};
    for(size_t index=0;index<corners.size();++index) {
        const float x=corners[index][0]*halfWidth,y=corners[index][1]*halfHeight;
        const float horizontal=(cosine*x+sine*y)*horizontalScale;
        const float vertical=(-sine*x+cosine*y)*verticalScale;
        quad.vertices[index]={center.x+right[0]*horizontal+up[0]*vertical,
            center.y+right[1]*horizontal+up[1]*vertical,
            center.z+right[2]*horizontal+up[2]*vertical};
    }
    return true;
}
