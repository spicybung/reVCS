// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <type_traits>
#include <utility>

struct CAeroWorldMotion {
    bool enabled = false;
    std::array<float, 3> camera{};
    float time = 0.0f;
    float windX = 0.0f;
    float windY = 0.0f;
    float windStrength = 0.0f;
    float heatStrength = 0.0f;
    bool waveDeformation = false;
};

inline float AeroWorldMotionFade(float first, float last, float value) {
    const float amount = std::clamp((value - first) / (last - first), 0.0f, 1.0f);
    return amount * amount * (3.0f - 2.0f * amount);
}

inline float AeroWorldSmoothWave(float phase) {
    const float cycles=phase*.15915494309189535f+.25f;
    const float fraction=cycles-std::floor(cycles);
    const float triangle=1.0f-4.0f*std::abs(fraction-.5f);
    return triangle*(1.5f-.5f*triangle*triangle);
}

// # Convert a world-space displacement back into the mesh's local coordinates.
inline bool AeroWorldMotionInverse(const float* matrix, std::array<float, 9>& inverse) {
    if (!matrix) {
        inverse = {1,0,0, 0,1,0, 0,0,1};
        return true;
    }
    const float a=matrix[0], b=matrix[4], c=matrix[8];
    const float d=matrix[1], e=matrix[5], f=matrix[9];
    const float g=matrix[2], h=matrix[6], i=matrix[10];
    const float determinant=a*(e*i-f*h)-b*(d*i-f*g)+c*(d*h-e*g);
    if (!std::isfinite(determinant) || std::abs(determinant)<1.0e-8f) return false;
    const float scale=1.0f/determinant;
    inverse={(e*i-f*h)*scale,(c*h-b*i)*scale,(b*f-c*e)*scale,
             (f*g-d*i)*scale,(a*i-c*g)*scale,(c*d-a*f)*scale,
             (d*h-e*g)*scale,(b*g-a*h)*scale,(a*e-b*d)*scale};
    return true;
}

struct CAeroVegetationWave {
    std::array<float,3> displacement{};
    std::array<float,3> heightDerivative{};
};

struct CAeroWorldMotionPlan {
    bool enabled = false;
    bool vegetation = false;
    bool waveDeformation = false;
    float waveMagnitude = 0.0f;
    float wavePhase = 0.0f;
    std::array<float,4> waveTime{};
    std::array<CAeroVegetationWave,36> waveSamples{};
    float time = 0.0f;
    float windX = 1.0f;
    float windY = 0.0f;
    float minX = 0.0f;
    float minY = 0.0f;
    float inverseWidth = 0.0f;
    float inverseDepth = 0.0f;
    float minHeight = 0.0f;
    float inverseHeight = 0.0f;
    float heatAmount = 0.0f;
    std::array<std::array<float,3>,8> vegetationCorners{};
    std::array<float,3> camera{};
    std::array<float,9> inverse{};
    std::array<float,16> placement{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
};

inline CAeroVegetationWave AeroVegetationWave(
    const CAeroWorldMotionPlan& plan,float x,float y,float z,bool normalDerivative=true);

inline CAeroWorldMotionPlan PlanAeroWorldMotion(const CAeroWorldMotion& settings,
    const std::array<float,6>& bounds, bool vegetation, const float* matrix, size_t seed = 0) {
    CAeroWorldMotionPlan plan;
    if ((!settings.enabled && !(settings.heatStrength>0)) || !std::isfinite(settings.time)) return plan;
    for (float value : settings.camera) if (!std::isfinite(value)) return plan;
    for (float value : bounds) if (!std::isfinite(value)) return plan;
    if (matrix) {
        for (unsigned index=0;index<16;++index) {
            if (!std::isfinite(matrix[index])) return plan;
            plan.placement[index]=matrix[index];
        }
    }
    if (!AeroWorldMotionInverse(matrix,plan.inverse)) return plan;
    const auto& m=plan.placement;
    const float cx=(bounds[0]+bounds[3])*.5f, cy=(bounds[1]+bounds[4])*.5f, cz=(bounds[2]+bounds[5])*.5f;
    const float x=m[0]*cx+m[4]*cy+m[8]*cz+m[12]-settings.camera[0];
    const float y=m[1]*cx+m[5]*cy+m[9]*cz+m[13]-settings.camera[1];
    const float z=m[2]*cx+m[6]*cy+m[10]*cz+m[14]-settings.camera[2];
    const float sx=std::hypot(m[0],m[1],m[2]);
    const float sy=std::hypot(m[4],m[5],m[6]);
    const float sz=std::hypot(m[8],m[9],m[10]);
    const float radius=.5f*std::hypot((bounds[3]-bounds[0])*sx,(bounds[4]-bounds[1])*sy,(bounds[5]-bounds[2])*sz);
    const float distance=std::hypot(x,y,z);
    if(!std::isfinite(radius)||!std::isfinite(distance)||!std::isfinite(sx)||!std::isfinite(sy)||!std::isfinite(sz))return {};
    const float width=bounds[3]-bounds[0],depth=bounds[4]-bounds[1],height=bounds[5]-bounds[2];
    const float wind=std::isfinite(settings.windStrength)?std::clamp(settings.windStrength,0.0f,1.0f):0.0f;
    const float windAmount=settings.waveDeformation?
        wind*AeroWorldMotionFade(0.0f,.12f,wind):AeroWorldMotionFade(.05f,.30f,wind);
    const bool horizontalSpan=settings.waveDeformation?std::max(width,depth)>.00001f:
        width>.00001f&&depth>.00001f;
    plan.vegetation=settings.enabled && vegetation && windAmount>0.0f && horizontalSpan &&
        height>.02f && distance-radius<650.0f;
    plan.waveDeformation=plan.vegetation&&settings.waveDeformation;
    if (!vegetation && distance+radius>55.0f && std::isfinite(settings.heatStrength))
        plan.heatAmount=std::clamp(settings.heatStrength,0.f,1.f);
    if (!plan.vegetation && plan.heatAmount<=0.0f) return plan;
    plan.enabled=true;
    plan.time=settings.time;
    plan.camera=settings.camera;
    plan.minX=bounds[0];
    plan.minY=bounds[1];
    plan.inverseWidth=width>.00001f?1.0f/width:0.0f;
    plan.inverseDepth=depth>.00001f?1.0f/depth:0.0f;
    plan.minHeight=bounds[2];
    plan.inverseHeight=height>.02f?1.0f/height:0.0f;
    const float direction=std::hypot(settings.windX,settings.windY);
    if (std::isfinite(direction) && direction>1.0e-5f) {
        plan.windX=settings.windX/direction;
        plan.windY=settings.windY/direction;
    }
    if (plan.waveDeformation) {
        const float distanceFade=1.0f-AeroWorldMotionFade(350.0f,650.0f,std::max(0.0f,distance-radius));
        plan.waveMagnitude=windAmount*std::clamp(height*sz*.055f,.008f,.70f)*distanceFade;
        plan.wavePhase=float(seed%1009)*.081f;
        const std::array<double,4> frequencies{1.55,2.71,1.17,6.4};
        for(unsigned index=0;index<frequencies.size();++index)
            plan.waveTime[index]=float(std::fmod(double(settings.time)*frequencies[index],6.283185307179586));
        for(unsigned layer=0;layer<9;++layer)for(unsigned corner=0;corner<4;++corner) {
            const float px=corner&1?bounds[3]:bounds[0];
            const float py=corner&2?bounds[4]:bounds[1];
            const float pz=bounds[2]+height*float(layer)/8.0f;
            plan.waveSamples[layer*4+corner]=AeroVegetationWave(plan,px,py,pz);
        }
    } else if (plan.vegetation) {
        const float maximumScale=std::max({sx,sy,sz});
        const float span=maximumScale*std::max({width,depth,height});
        const float magnitude=.65f*windAmount*std::min(1.0f,8.0f/span)*
            std::min({width,depth,height,5.0f})*.18f;
        const float phase=float(seed%1009)*.081f;
        for (unsigned corner=0;corner<8;++corner) {
            const float cornerIndex=float(corner);
            const float t=settings.time*2.1f+phase+cornerIndex*1.71f;
            const float localX=magnitude*(std::sin(t)+.34f*std::sin(t*1.97f+cornerIndex));
            const float localY=magnitude*(std::cos(t*.83f)+.27f*std::sin(t*2.24f));
            const float localZ=corner>=4?magnitude*(std::sin(t*1.31f)+.25f*std::cos(t*2.49f)):0.0f;
            const float worldX=m[0]*localX+m[4]*localY+m[8]*localZ;
            const float worldY=m[1]*localX+m[5]*localY+m[9]*localZ;
            plan.vegetationCorners[corner]={plan.windX*worldX-plan.windY*worldY,
                plan.windY*worldX+plan.windX*worldY,m[2]*localX+m[6]*localY+m[10]*localZ};
        }
    }
    return plan;
}

inline float AeroWorldSmoothWaveSlope(float phase) {
    const float cycles=phase*.15915494309189535f+.25f;
    const float fraction=cycles-std::floor(cycles);
    const float triangle=1.0f-4.0f*std::abs(fraction-.5f);
    return (1.5f-1.5f*triangle*triangle)*(fraction<.5f?1.0f:-1.0f)*.6366197723675813f;
}

inline CAeroVegetationWave AeroVegetationWave(
    const CAeroWorldMotionPlan& plan,float x,float y,float z,bool normalDerivative) {
    CAeroVegetationWave result;
    const float height=std::clamp((z-plan.minHeight)*plan.inverseHeight,0.0f,1.0f);
    if(!plan.waveDeformation||height<=0.0f)return result;
    const auto& matrix=plan.placement;
    const float worldX=matrix[0]*x+matrix[4]*y+matrix[8]*z+matrix[12];
    const float worldY=matrix[1]*x+matrix[5]*y+matrix[9]*z+matrix[13];
    const float phase=plan.wavePhase;
    const float mainPhase=worldX*.075f+worldY*.061f-plan.waveTime[0]+phase+height*3.4f;
    const float branchPhase=worldX*.19f-worldY*.13f-plan.waveTime[1]+phase*1.7f+height*6.1f;
    const float crossPhase=-worldX*.08f+worldY*.10f-plan.waveTime[2]+phase*.7f+height*2.8f;
    const float tipPhase=worldX*.8f+worldY*.61f-plan.waveTime[3]+phase+height*10.2f;
    const float mainWave=AeroWorldSmoothWave(mainPhase);
    const float branchWave=AeroWorldSmoothWave(branchPhase);
    const float crossWave=AeroWorldSmoothWave(crossPhase);
    const float tipWave=AeroWorldSmoothWave(tipPhase);
    const float bend=height*height*(.3f+.7f*height);
    const float bendSlope=height*(.6f+2.1f*height);
    const float tip=height*height*height*height;
    const float tipSlope=4.0f*height*height*height;
    const float sway=.28f+.72f*mainWave+.22f*branchWave;
    const float across=.20f*crossWave;
    const float along=plan.waveMagnitude*(bend*sway+.08f*tip*tipWave);
    const float sideways=plan.waveMagnitude*(bend*across+.035f*tip*tipWave);
    result.displacement={plan.windX*along-plan.windY*sideways,
        plan.windY*along+plan.windX*sideways,-plan.waveMagnitude*.08f*bend*sway*sway};
    if(!normalDerivative)return result;
    const float localHeight=1.0f/plan.inverseHeight;
    const float mainSlope=AeroWorldSmoothWaveSlope(mainPhase)*
        (3.4f+localHeight*(matrix[8]*.075f+matrix[9]*.061f));
    const float branchSlope=AeroWorldSmoothWaveSlope(branchPhase)*
        (6.1f+localHeight*(matrix[8]*.19f-matrix[9]*.13f));
    const float crossSlope=AeroWorldSmoothWaveSlope(crossPhase)*
        (2.8f+localHeight*(-matrix[8]*.08f+matrix[9]*.10f));
    const float tipWaveSlope=AeroWorldSmoothWaveSlope(tipPhase)*
        (10.2f+localHeight*(matrix[8]*.8f+matrix[9]*.61f));
    const float swaySlope=.72f*mainSlope+.22f*branchSlope;
    const float alongSlope=plan.waveMagnitude*(bendSlope*sway+bend*swaySlope+
        .08f*(tipSlope*tipWave+tip*tipWaveSlope));
    const float sidewaysSlope=plan.waveMagnitude*(bendSlope*across+bend*.20f*crossSlope+
        .035f*(tipSlope*tipWave+tip*tipWaveSlope));
    result.heightDerivative={plan.windX*alongSlope-plan.windY*sidewaysSlope,
        plan.windY*alongSlope+plan.windX*sidewaysSlope,
        -plan.waveMagnitude*.08f*(bendSlope*sway*sway+2.0f*bend*sway*swaySlope)};
    return result;
}

inline CAeroVegetationWave SampleAeroVegetationWave(
    const CAeroWorldMotionPlan& plan,float x,float y,float z,bool normalDerivative) {
    CAeroVegetationWave result;
    const float height=std::clamp((z-plan.minHeight)*plan.inverseHeight,0.0f,1.0f);
    if(height<=0.0f)return result;
    const float u=std::clamp((x-plan.minX)*plan.inverseWidth,0.0f,1.0f);
    const float v=std::clamp((y-plan.minY)*plan.inverseDepth,0.0f,1.0f);
    const unsigned layer=std::min(7u,unsigned(height*8.0f));
    const float fraction=height*8.0f-float(layer);
    const float squared=fraction*fraction,cubed=squared*fraction;
    const float position0=2*cubed-3*squared+1,position1=-2*cubed+3*squared;
    const float tangent0=(cubed-2*squared+fraction)*.125f,tangent1=(cubed-squared)*.125f;
    for(unsigned axis=0;axis<3;++axis) {
        const auto interpolate=[&](unsigned level,bool derivative) {
            const auto& a=plan.waveSamples[level*4];const auto& b=plan.waveSamples[level*4+1];
            const auto& c=plan.waveSamples[level*4+2];const auto& d=plan.waveSamples[level*4+3];
            const float av=derivative?a.heightDerivative[axis]:a.displacement[axis];
            const float bv=derivative?b.heightDerivative[axis]:b.displacement[axis];
            const float cv=derivative?c.heightDerivative[axis]:c.displacement[axis];
            const float dv=derivative?d.heightDerivative[axis]:d.displacement[axis];
            return (av+(bv-av)*u)*(1-v)+(cv+(dv-cv)*u)*v;
        };
        const float low=interpolate(layer,false),high=interpolate(layer+1,false);
        const float lowSlope=interpolate(layer,true),highSlope=interpolate(layer+1,true);
        result.displacement[axis]=position0*low+position1*high+tangent0*lowSlope+tangent1*highSlope;
        if(normalDerivative)result.heightDerivative[axis]=(6*squared-6*fraction)*8*(low-high)+
            (3*squared-4*fraction+1)*lowSlope+(3*squared-2*fraction)*highSlope;
    }
    return result;
}

template<class Point,class=void>
struct CAeroMotionHasNormal:std::false_type {};
template<class Point>
struct CAeroMotionHasNormal<Point,std::void_t<decltype(std::declval<Point>().nx),
    decltype(std::declval<Point>().ny),decltype(std::declval<Point>().nz)>>:std::true_type {};

template<class Point,class=void>
struct CAeroMotionHasPs2Normal:std::false_type {};
template<class Point>
struct CAeroMotionHasPs2Normal<Point,std::void_t<decltype(std::declval<Point>().ps2Nx),
    decltype(std::declval<Point>().ps2Ny),decltype(std::declval<Point>().ps2Nz)>>:std::true_type {};

template<class Point>
Point AeroWorldMotionVertex(const CAeroWorldMotionPlan& plan, Point point) {
    if (!plan.enabled) return point;
    const float height=plan.inverseHeight>0.0f?
        std::clamp((point.z-plan.minHeight)*plan.inverseHeight,0.0f,1.0f):.5f;
    float dx=0,dy=0,dz=0;
    if(plan.heatAmount>0) {
        // # Adjacent tiles must give their shared vertices the same displacement.
        const auto& m=plan.placement;
        const float x=m[0]*point.x+m[4]*point.y+m[8]*point.z+m[12];
        const float y=m[1]*point.x+m[5]*point.y+m[9]*point.z+m[13];
        const float z=m[2]*point.x+m[6]*point.y+m[10]*point.z+m[14];
        const float rx=x-plan.camera[0],ry=y-plan.camera[1],rz=z-plan.camera[2];
        const float distanceSquared=rx*rx+ry*ry+rz*rz;
        if(!(distanceSquared>55.f*55.f)||!std::isfinite(distanceSquared))return point;
        const float distance=std::sqrt(distanceSquared);
        const float gain=plan.heatAmount*AeroWorldMotionFade(55.f,145.f,distance)*
            (1.f-AeroWorldMotionFade(.065f,.24f,std::abs(rz)/distance));
        if(gain<=0)return point;
        const float a=AeroWorldSmoothWave(.112f*x+.053f*y+.51f*z-2.45f*plan.time);
        const float b=AeroWorldSmoothWave(.073f*x-.174f*y-.92f*z+3.62f*plan.time+.65f*a);
        dx=gain*(.061f*a+.018f*b);
        dy=gain*(.056f*b-.023f*a);
        dz=gain*(.082f*a+.044f*b);
    }
    if(plan.waveDeformation) {
        constexpr bool hasNormals=CAeroMotionHasNormal<Point>::value||
            CAeroMotionHasPs2Normal<Point>::value;
        const auto waveMotion=SampleAeroVegetationWave(plan,point.x,point.y,point.z,hasNormals);
        dx+=waveMotion.displacement[0];dy+=waveMotion.displacement[1];dz+=waveMotion.displacement[2];
        if constexpr(hasNormals) {
            const auto& derivative=waveMotion.heightDerivative;
            const auto& inverse=plan.inverse;
            const float slopeX=(inverse[0]*derivative[0]+inverse[1]*derivative[1]+inverse[2]*derivative[2])*plan.inverseHeight;
            const float slopeY=(inverse[3]*derivative[0]+inverse[4]*derivative[1]+inverse[5]*derivative[2])*plan.inverseHeight;
            const float slopeZ=(inverse[6]*derivative[0]+inverse[7]*derivative[1]+inverse[8]*derivative[2])*plan.inverseHeight;
            const auto deformNormal=[&](float& nx,float& ny,float& nz) {
                const float originalLength=nx*nx+ny*ny+nz*nz;
                if(!std::isfinite(originalLength)||originalLength<=.0000000001f)return;
                nz=(nz-slopeX*nx-slopeY*ny)/std::max(.25f,1.0f+slopeZ);
                const float length=std::sqrt(nx*nx+ny*ny+nz*nz);
                nx/=length;ny/=length;nz/=length;
            };
            if constexpr(CAeroMotionHasNormal<Point>::value)
                deformNormal(point.nx,point.ny,point.nz);
            if constexpr(CAeroMotionHasPs2Normal<Point>::value)
                deformNormal(point.ps2Nx,point.ps2Ny,point.ps2Nz);
        }
    } else if (plan.vegetation) {
        const float u=std::clamp((point.x-plan.minX)*plan.inverseWidth,0.0f,1.0f);
        const float v=std::clamp((point.y-plan.minY)*plan.inverseDepth,0.0f,1.0f);
        const auto interpolate=[&](size_t axis) {
            const auto& c=plan.vegetationCorners;
            const float low0=c[0][axis]+u*(c[1][axis]-c[0][axis]);
            const float low1=c[2][axis]+u*(c[3][axis]-c[2][axis]);
            const float high0=c[4][axis]+u*(c[5][axis]-c[4][axis]);
            const float high1=c[6][axis]+u*(c[7][axis]-c[6][axis]);
            const float low=low0+v*(low1-low0);
            const float high=high0+v*(high1-high0);
            return (low+height*(high-low))*height;
        };
        dx+=interpolate(0);
        dy+=interpolate(1);
        dz+=interpolate(2);
    }
    const auto& inverse=plan.inverse;
    point.x+=inverse[0]*dx+inverse[1]*dy+inverse[2]*dz;
    point.y+=inverse[3]*dx+inverse[4]*dy+inverse[5]*dz;
    point.z+=inverse[6]*dx+inverse[7]*dy+inverse[8]*dz;
    return point;
}
