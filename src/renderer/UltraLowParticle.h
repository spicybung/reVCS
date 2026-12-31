// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ParticleRender.h"

enum class eUltraLowParticleMaterial {
    None, Fire, BloodSpray, BloodPool, WaterSpray, SurfaceWake, SwimSplash
};

inline eUltraLowParticleMaterial UltraLowParticleMaterial(const CParticle& p) {
    using Material=eUltraLowParticleMaterial;
    if(NativeParticleScreenSpace(p))return Material::None;
    switch(p.kind) {
    case eParticleKind::Flame:return Material::Fire;
    case eParticleKind::Blood:return Material::BloodSpray;
    case eParticleKind::BloodPool:return Material::BloodPool;
    case eParticleKind::Water:
        if(p.waterSurface||(p.nativePhysics&&(p.nativeType==76||p.nativeType==77)))
            return Material::SurfaceWake;
        if(p.waterAnchoredSplash)return Material::SwimSplash;
        // Preserve the retail rain, lens drops, boat masks and hydrant marker.
        if(p.nativePhysics&&!p.swimmingParticle&&p.nativeType!=12&&p.nativeType!=26&&
            p.nativeType!=44&&p.nativeType!=45&&p.nativeType!=46&&p.nativeType!=48&&
            !(p.nativeType==75))return Material::None;
        return Material::WaterSpray;
    default:return Material::None;
    }
}

struct CUltraLowParticleQuad {
    std::array<CVector,4> vertices{};
    std::array<float,4> tint{};
    std::array<float,3> parameters{};
};

inline bool BuildUltraLowParticle(const CParticle& p,
    const CVector& right,const CVector& up,const float* view,
    const float* projection,float nativeFieldOfView,const CNativeParticleRenderContext& context,
    CUltraLowParticleQuad& quad,bool nativeRasterAvailable=true) {
    using Material=eUltraLowParticleMaterial;
    const auto material=UltraLowParticleMaterial(p);
    if(material==Material::None||!std::isfinite(p.remaining)||p.remaining<=0||
        !std::isfinite(p.lifetime)||p.lifetime<=0||!std::isfinite(p.size)||p.size<=0||
        !std::isfinite(p.position.x)||!std::isfinite(p.position.y)||!std::isfinite(p.position.z))return false;
    const float age=1.0f-std::clamp(p.remaining/p.lifetime,0.0f,1.0f);
    const bool pool=material==Material::BloodPool,wake=material==Material::SurfaceWake;
    // Spatial phase is continuous so nearby moving particles advect without popping.
    const float phase=p.position.x*.073f+p.position.y*.109f+p.lifetime*3.71f+
        p.waterHeading*1.6f+p.bloodSurfaceRotation+float(p.nativeFirstFrame)*.53f;
    quad.parameters={float(material),age,phase};
    float opacity=1.0f;
    float intensity=1.0f;
    if(p.nativePresentation.enabled) {
        opacity=float(p.nativePresentation.alpha)/255.0f;
        intensity=float(p.nativePresentation.intensity)/255.0f;
    } else if(p.nativePhysics)opacity=float(p.nativeColor[3])/255.0f;
    quad.tint={intensity,intensity,intensity,opacity};
    if((pool||material==Material::BloodSpray)&&VcsInfectedBloodColor(p.nativeColor)) {
        quad.tint[0]=intensity*InfectedBloodColor[0]/255.f;
        quad.tint[2]=intensity*InfectedBloodColor[2]/255.f;
    }
    if(material==Material::Fire&&p.pumpkinFlame)
        for(size_t channel=0;channel<3;++channel)quad.tint[channel]=intensity*p.nativeColor[channel]/255.f;
    const auto bendFlameTip=[&]() {
        if(material!=Material::Fire)return;
        const float along=p.size*.048f;
        const auto lean=[&](float wind,float velocity) {
            const float relative=wind-velocity;
            return std::isfinite(relative)?along*std::clamp(relative,-14.0f,14.0f):0.0f;
        };
        const float x=lean(context.windVelocity.x,p.fireSourceVelocity.x);
        const float y=lean(context.windVelocity.y,p.fireSourceVelocity.y);
        for(size_t i=2;i<4;++i){quad.vertices[i].x+=x;quad.vertices[i].y+=y;}
    };
    float width=p.size,height=p.size;
    if(p.nativePresentation.enabled&&nativeRasterAvailable) {
        if(!view||!projection)return false;
        CNativeParticleQuad native;
        if(!NativeParticleQuad(p,view,projection,nativeFieldOfView,native,context))return false;
        if(!pool&&!wake) {
            quad.vertices={native.vertices[1],native.vertices[2],native.vertices[3],native.vertices[0]};
            bendFlameTip();
            return true;
        }
    }
    if(material==Material::Fire) {
        width*=1.1f-.5f*age;
        height=width*2.3f;
    }
    auto horizontalAxis=right,verticalAxis=up;
    if(material==Material::BloodSpray||material==Material::WaterSpray) {
        const float vx=p.velocity.x*right.x+p.velocity.y*right.y+p.velocity.z*right.z;
        const float vy=p.velocity.x*up.x+p.velocity.y*up.y+p.velocity.z*up.z;
        const float speed=std::hypot(vx,vy);
        if(std::isfinite(speed)&&speed>.05f) {
            const float x=vx/speed,y=vy/speed;
            horizontalAxis={right.x*y-up.x*x,right.y*y-up.y*x,right.z*y-up.z*x};
            verticalAxis={right.x*x+up.x*y,right.y*x+up.y*y,right.z*x+up.z*y};
            height*=1.0f+std::min(speed*.064f,.8f);
        }
    }
    constexpr std::array<std::array<int,2>,4> corners{{{-1,-1},{1,-1},{1,1},{-1,1}}};
    for(size_t i=0;i<corners.size();++i) {
        const float x=width*float(corners[i][0]),y=height*float(corners[i][1]);
        if(pool)quad.vertices[i]=BloodPoolVertex(p,x,y);
        else if(wake)quad.vertices[i]=SwimmingSurfaceVertex(p,x,y);
        else quad.vertices[i]={p.position.x+horizontalAxis.x*x+verticalAxis.x*y,
            p.position.y+horizontalAxis.y*x+verticalAxis.y*y,p.position.z+horizontalAxis.z*x+verticalAxis.z*y};
    }
    bendFlameTip();
    return true;
}

inline const char* UltraLowParticleVertexSource() {
    return R"GLSL(#version 120
varying vec2 particleUv;
varying vec4 particleTint;
void main() {
    particleUv=gl_MultiTexCoord0.xy;
    particleTint=gl_Color;
    gl_Position=gl_ModelViewProjectionMatrix*gl_Vertex;
}
)GLSL";
}

inline std::string UltraLowParticleFragmentSource(bool directX) {
    std::string shader=directX?R"FX(
#define vec2 float2
#define vec3 float3
#define vec4 float4
#define mix lerp
#define fract frac
float3 particleParams : register(c0);
)FX":R"FX(#version 120
uniform vec3 particleParams;
varying vec2 particleUv;
varying vec4 particleTint;
)FX";
    shader+=R"FX(
float particleHash(vec2 p) {
    vec3 v=fract(vec3(p.x,p.y,p.x)*vec3(.1031,.1030,.0973));
    v+=dot(v,v.yzx+33.33);
    return fract((v.x+v.y)*v.z);
}
float particleNoise(vec2 p) {
    vec2 cell=floor(p);
    vec2 f=fract(p);
    f=f*f*(3.0-2.0*f);
    return mix(mix(particleHash(cell),particleHash(cell+vec2(1.,0.)),f.x),
               mix(particleHash(cell+vec2(0.,1.)),particleHash(cell+vec2(1.,1.)),f.x),f.y);
}
float particleMask(float distanceToEdge,float feather) {
    return 1.0-smoothstep(-feather,feather,distanceToEdge);
}
vec4 particleFire(vec2 uv,float age,float phase) {
    float y=uv.y;
    float time=age*3.8;
    vec2 stream=vec2(uv.x*3.4+phase,y*3.2-time);
    float billow=particleNoise(stream);
    float curl=particleNoise(stream*1.96+vec2(billow*1.5,2.3-time*.35));
    float x=(uv.x-.5)*2.0+(billow-.5)*(.20+.72*y);
    float width=(.12+.73*sin(3.14159*pow(y,.61)))*(1.0-.43*y);
    float edge=width-abs(x)+(curl-.5)*(.16+.53*y)-age*age*.13;
    float toe=smoothstep(.018,.13,y);
    float tip=1.0-smoothstep(.82,.994,y+.12*(.5-curl));
    float coverage=smoothstep(-.07,.16,edge)*toe*tip;
    float heat=clamp(edge*1.42+(1.-y)*.45+(billow-.5)*.43-age*.26,0.,1.);
    vec3 color=mix(vec3(.48,.055,.016),vec3(1.0,.34,.035),smoothstep(.04,.57,heat));
    color=mix(color,vec3(1.0,.86,.43),smoothstep(.49,.90,heat));
    color=mix(color,vec3(1.0,.97,.80),smoothstep(.90,1.,heat));
    return vec4(color,coverage*(1.-smoothstep(.63,1.,age)));
}
vec4 particleBloodDrop(vec2 p,float age,float phase) {
    p.x+=.10*sin(phase)*p.y;
    vec2 axis=(p-vec2(-.14,-.08))*vec2(2.25+.44*p.y,1.47);
    vec2 beadAxis=(p-vec2(.49,.46))*vec2(1.14,.90);
    vec2 fineAxis=(p-vec2(-.55,.56))*vec2(1.,.83);
    float body=length(axis)-.74;
    float satellite=length(beadAxis)-.173;
    float bead=length(fineAxis)-.115;
    float d=min(body,min(satellite,bead));
    float coverage=particleMask(d,.045);
    vec2 nxy=d==body?axis/.74:(d==satellite?beadAxis/.173:fineAxis/.115);
    float nz=sqrt(max(0.,1.-dot(nxy,nxy)));
    vec3 normal=vec3(nxy,nz);
    float facing=clamp(dot(normal,vec3(-.44,.49,.75)),0.,1.);
    float fresnel=pow(1.-nz,4.);
    float gloss=pow(clamp(dot(normal,vec3(-.27,.34,.901)),0.,1.),40.);
    vec3 color=mix(vec3(.12,.008,.015),vec3(.55,.035,.042),facing);
    color+=vec3(.10,.068,.074)*fresnel+vec3(.78,.62,.58)*gloss*(1.-.68*age);
    return vec4(color,coverage*.95*(1.-smoothstep(.69,1.,age)));
}
vec4 particleBloodPool(vec2 p,float age,float phase) {
    vec2 q=p*vec2(1.05,1.19);
    float irregular=particleNoise(q*4.3+vec2(phase,1.4))-.5;
    float edge=length(q)-.79-irregular*.24;
    float drop=length((p-vec2(.72,.48))*vec2(.91,1.18))-.10;
    float d=min(edge,drop);
    float film=1.-smoothstep(-.40,-.02,d);
    vec3 color=mix(vec3(.41,.037,.037),vec3(.235,.014,.026),film);
    float meniscus=(1.-smoothstep(.018,.08,abs(d+.077)))*smoothstep(.18,.86,-p.x+p.y);
    float reflection=1.-smoothstep(.015,.15,abs(p.y-.29+.09*sin(p.x*5.+phase)));
    reflection*=1.-smoothstep(.14,.61,abs(p.x+.22));
    color+=vec3(.48,.32,.30)*(meniscus*.69+reflection*.37*film)*(1.-smoothstep(.12,.87,age));
    return vec4(color,particleMask(d,.026)*.92*(1.-smoothstep(.82,1.,age)));
}
vec4 particleWaterDrop(vec2 p,float age,float phase) {
    p.x+=.12*p.y*sin(phase);
    float body=length((p-vec2(-.17,-.04))*vec2(1.9,1.20))-.65;
    float bead=length((p-vec2(.46,.46))*vec2(1.12,.87))-.22;
    float mist=length(p-vec2(.59,-.35))-.107;
    float d=min(body,min(bead,mist));
    float rim=smoothstep(-.26,-.025,d);
    float glint=1.-smoothstep(.025,.18,length((p-vec2(-.26,.15))*vec2(1.3,.68)));
    vec3 color=mix(vec3(.30,.57,.69),vec3(.78,.90,.95),rim);
    return vec4(mix(color,vec3(.98,.99,1.),glint),particleMask(d,.047)*(.31+.42*rim+.27*glint)*(1.-smoothstep(.61,1.,age)));
}
vec4 particleWake(vec2 p,float age,float phase) {
    vec2 q=p*vec2(1.05,1.14);
    float r=length(q);
    float grain=particleNoise(q*5.+vec2(phase,age*.8));
    float wave=r+.073*(grain-.5);
    float ridge=1.-smoothstep(.016,.095,abs(wave-(.37+.45*age)));
    float ripple=1.-smoothstep(.009,.046,abs(wave-(.20+.31*age)));
    float foam=smoothstep(.20,.72,grain+.14*p.y);
    return vec4(mix(vec3(.37,.64,.73),vec3(.92,.98,1.),foam),
                (.78*ridge+.29*ripple)*(.20+.78*foam)*(1.-smoothstep(.36,1.,age)));
}
vec4 particleSplash(vec2 p,float age,float phase) {
    float y=p.y*.5+.5;
    float x=abs(p.x);
    float grain=particleNoise(vec2(x*7.+phase,y*4.-age*2.));
    float arc=.12+.57*y*y+.15*(grain-.5);
    float sheet=1.-smoothstep(.028,.20-.10*y,abs(x-arc));
    float breakup=(1.-smoothstep(.64,.98,y+.25*(.5-grain)))*smoothstep(.01,.18,y);
    return vec4(mix(vec3(.39,.65,.77),vec3(.92,.97,1.),grain),
                sheet*breakup*(.33+.51*grain)*(1.-smoothstep(.47,1.,age)));
}
vec4 shadeParticle(vec2 uv,vec4 tint,vec3 params) {
#ifdef REVCS_PARTICLE_MATERIAL
    params.x=float(REVCS_PARTICLE_MATERIAL);
#endif
    vec2 p=uv*2.-1.;
    vec4 material;
    if(params.x<1.5)material=particleFire(uv,params.y,params.z);
    else if(params.x<2.5)material=particleBloodDrop(p,params.y,params.z);
    else if(params.x<3.5)material=particleBloodPool(p,params.y,params.z);
    else if(params.x<4.5)material=particleWaterDrop(p,params.y,params.z);
    else if(params.x<5.5)material=particleWake(p,params.y,params.z);
    else material=particleSplash(p,params.y,params.z);
    if(params.x<1.5 && (tint.r!=tint.g || tint.g!=tint.b)) {
        return vec4(tint.rgb*max(material.r,max(material.g,material.b)),material.a*tint.a);
    }
    if(params.x>1.5 && params.x<3.5 && tint.g>tint.r) {
        float pigment=clamp(.30+1.5*material.r,0.,1.);
        float shine=min(material.g,material.b);
        material.rgb=vec3(pigment*tint.r+shine*tint.g,pigment*tint.g,pigment*tint.b+shine*tint.g);
        return vec4(material.rgb,material.a*tint.a);
    }
    return material*tint;
}
)FX";
    shader+=directX?R"FX(
float4 main(float4 tint:COLOR0,float2 uv:TEXCOORD0):COLOR0 {
    return shadeParticle(uv,tint,particleParams);
}
)FX":R"FX(
void main() { gl_FragColor=shadeParticle(particleUv,particleTint,particleParams); }
)FX";
    return shader;
}
