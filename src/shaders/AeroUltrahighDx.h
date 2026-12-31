// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ShaderText.h"

// Shader model 3 fallback for the Direct3D 9 renderer. Direct3D 9 does not
// provide hull/domain shaders, so geometry subdivision is handled by the host.
inline const std::string AeroUltraHighHlslStorage=VcsShaderText({
R"HLSL(
row_major float4x4 modelView : register(c0);
row_major float4x4 modelViewProjection : register(c4);
float4 ambientColor : register(c8);
float4 directionalColor : register(c9);
float4 fogColor : register(c10);
float4 frameParameters : register(c11);
float4 surfaceParameters : register(c12);
float4 sunDirection : register(c13);
float4 dualParameters : register(c14);
float4 dualCoordinates : register(c15);
float4 environmentRight : register(c16);
float4 environmentUp : register(c17);
float4 environmentBack : register(c18);
row_major float4x4 ultraEyeToWorld : register(c58);
float4 ultraProbeOrigin : register(c62);
float4 ultraProbeMinimum : register(c63);
float4 ultraProbeMaximum : register(c64);
float4 ultraProbeIrradiance[4] : register(c65);
float4 ultraProbeParameters : register(c69);
float4 ultraWeather : register(c70);
float4 uUltraGiOrigin : register(c71);
float4 uUltraGiParameters : register(c72);
float4 ultraCloudOrigin : register(c73);
float4 ultraCloudProjection : register(c74);
sampler2D ultraCloudSampler : register(s8);
sampler2D secondarySampler : register(s1);
sampler2D ultraDiffuseSampler : register(s7);
float4 characterParameters : register(c33);
float4 christmasParameters : register(c34);
sampler2D diffuseSampler : register(s0);
sampler2D worldShadowSampler : register(s2);
sampler2D actorShadowSampler : register(s6);
row_major float4x4 cascadeMatrix[3] : register(c40);
float4 shadowSplits : register(c52);
float4 shadowParameters : register(c53);
row_major float4x4 actorShadowMatrix : register(c54);
float aeroShadowDepth(float2 uv,bool actor) {
    float3 encoded=actor?tex2Dlod(actorShadowSampler,float4(uv,0,0)).rgb:
        tex2Dlod(worldShadowSampler,float4(uv,0,0)).rgb;
    return dot(encoded,float3(1.0,1.0/255.0,1.0/65025.0));
}
#define SL_SHADOW_FETCH(uv,actor) aeroShadowDepth(uv,actor)
)HLSL",
#include "revcs_shadow_filter_literal.inc"
R"HLSL(
#undef SL_SHADOW_FETCH

#if !REVCS_ULTRA_COMPACT
)HLSL",
#include "revcs_ultra_material_literal.inc"
R"HLSL(
float4 aeroUltraGiTexel(float probe,float column) {
    return tex2Dlod(ultraDiffuseSampler,float4((column+.5)*uUltraGiParameters.y,(probe+.5)*uUltraGiParameters.z,0,0));
}
)HLSL",
#include "revcs_ultra_probe_literal.inc"
R"HLSL(
#endif

struct VertexInput {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
    float2 secondaryUv : TEXCOORD1;
};
struct VertexOutput {
    float4 position : POSITION;
    float4 color : COLOR0;
    float2 uv : TEXCOORD0;
    float3 eye : TEXCOORD1;
    float3 normal : TEXCOORD2;
    float2 secondaryUv : TEXCOORD7;
#if REVCS_ULTRA_COMPACT
    float3 nearShadow : TEXCOORD3;
    float3 middleShadow : TEXCOORD4;
    float3 farShadow : TEXCOORD5;
    float3 actorShadow : TEXCOORD6;
#endif
};
float3 safeNormal(float3 value, float3 fallback) {
    float lengthSquared = dot(value, value);
    return lengthSquared > 0.00000001 && lengthSquared < 1.0e20 ?
        value * rsqrt(lengthSquared) : fallback;
}
VertexOutput VSMain(VertexInput input) {
    VertexOutput output;
    float4 position = float4(input.position, 1.0);
    output.position = mul(position, modelViewProjection);
    output.eye = mul(position, modelView).xyz;
#if REVCS_ULTRA_COMPACT
    float4 eye=float4(output.eye,1);
    output.nearShadow=mul(eye,cascadeMatrix[0]).xyz*float3(.5,-.5,.5)+.5;
    output.middleShadow=mul(eye,cascadeMatrix[1]).xyz*float3(.5,-.5,.5)+.5;
    output.farShadow=mul(eye,cascadeMatrix[2]).xyz*float3(.5,-.5,.5)+.5;
    output.actorShadow=mul(eye,actorShadowMatrix).xyz*float3(.5,-.5,.5)+.5;
#endif
    output.normal = mul(float4(input.normal, 0.0), modelView).xyz;
    output.color = input.color;
    output.uv = input.uv;
    output.secondaryUv = input.secondaryUv;
    return output;
}
float3 ultraDirect(float3 albedo,float3 normal,float3 tangent,float3 view,float3 light,
    float roughness,float coverage) {
#if REVCS_ULTRA_COMPACT
    float nl=saturate(dot(normal,light)),nv=max(saturate(dot(normal,view)),.001);
    float3 halfVector=safeNormal(view+light,normal);
    float nh=saturate(dot(normal,halfVector)),vh=saturate(dot(view,halfVector));
    float grazing=1-vh,grazing2=grazing*grazing;
    float fresnel=.04+.96*grazing2*grazing2*grazing;
    float alpha=roughness*roughness,a2=alpha*alpha;
    float denominator=nh*nh*(a2-1)+1;
    float k=(roughness+1)*(roughness+1)*.125;
    float visibility=.25/max((nl*(1-k)+k)*(nv*(1-k)+k),.001);
    float specular=a2/max(denominator*denominator,.0001)*visibility*fresnel;
    float3 response=nl*(albedo*(1-fresnel*coverage)+specular*coverage);
    if(characterParameters.x>.5) {
        float smoothness=1-roughness,power=lerp(8,96,smoothness*smoothness);
        float angle=saturate(dot(reflect(-light,normal),view));
        bool skin=characterParameters.y==1||characterParameters.y==2;
        float diffuse=skin?saturate((dot(normal,light)+.18)/1.18):nl;
        float highlight=skin?(pow(angle,max(power*.42,4))*lerp(.035,.075,smoothness)+
            pow(angle,min(power*2.1,180))*lerp(.018,.085,smoothness)):
            pow(angle,power)*lerp(.05,.20,smoothness)*(characterParameters.y==5?.45:1);
        response=albedo*diffuse+highlight*nl*coverage;
    } else if(characterParameters.z==1) {
        float coat2=lerp(.00234256,.00014641,characterParameters.w);
        float coatDenominator=nh*nh*(coat2-1)+1;
        float coat=coat2/max(coatDenominator*coatDenominator,.00001)*visibility*fresnel;
        response=response*.935+coat*nl*coverage*.85;
    }
    return response;
#else
    float character=characterParameters.x>.5?(characterParameters.y==0?-1:characterParameters.y):0;
    float3 result=0;
    result=aeroUltraMaterialResponse(albedo,normal,normal,tangent,view,light,roughness,coverage,
        characterParameters.z,character,characterParameters.w);
    return result;
#endif
}
#if !REVCS_ULTRA_COMPACT
float ultraCloudVisibility(float3 eye) {
    if(ultraCloudOrigin.w<.5)return 1;
    float3 position=mul(float4(eye,1),ultraEyeToWorld).xyz;
    if(position.z>=ultraCloudProjection.z)return 1;
    float2 coordinate=(position.xy-position.z*ultraCloudProjection.xy-ultraCloudOrigin.xy)*ultraCloudOrigin.z;
    float2 edge=min(coordinate,1-coordinate);
    float fade=smoothstep(.015625,.0625,min(edge.x,edge.y));
    if(fade<=0)return 1;
    float4 cloud=tex2Dlod(ultraCloudSampler,float4(coordinate,0,0));
    return lerp(1,cloud.r,fade*cloud.a);
}
#endif
float2 ultraEnvironmentUv(float3 d) {
    float3 a=abs(d);float face;float2 uv;
    if(a.x>=a.y&&a.x>=a.z){face=d.x>=0?0:1;uv=float2(d.x>=0?-d.z:d.z,-d.y)/max(a.x,1.e-5);}
    else if(a.y>=a.z){face=d.y>=0?2:3;uv=float2(d.x,d.y>=0?d.z:-d.z)/max(a.y,1.e-5);}
    else{face=d.z>=0?4:5;uv=float2(d.z>=0?d.x:-d.x,-d.y)/max(a.z,1.e-5);}
    float inset=.5/max(dualCoordinates.y,1);
    float2 atlas=(float2(fmod(face,3),floor(face/3))+clamp(uv*.5+.5,inset,1-inset))/float2(3,2);
    return float2(atlas.x,1-atlas.y);
}
float4 PSMain(VertexOutput input) : COLOR0 {
    float3 normal = safeNormal(input.normal, float3(0.0, 0.0, 1.0));
    float3 eyeDx=ddx(input.eye),eyeDy=ddy(input.eye);
    float3 normalDx = ddx(normal);
    float3 normalDy = ddy(normal);
    float variance=min(.5*(dot(normalDx,normalDx)+dot(normalDy,normalDy)),.25);
    float roughness=sqrt(saturate(.72*.72+variance));
    float2 uvDx=ddx(input.uv),uvDy=ddy(input.uv);
    float determinant=uvDx.x*uvDy.y-uvDx.y*uvDy.x;
    float3 tangent=abs(determinant)>1.e-10?(eyeDx*uvDy.y-eyeDy*uvDx.y)/determinant:float3(0,0,0);
    float4 texel = frameParameters.z != 0.0 ? tex2D(diffuseSampler, input.uv) : float4(1, 1, 1, 1);
    float alpha = texel.a * saturate(input.color.a);
    if (surfaceParameters.w != 0.0 && alpha <= surfaceParameters.z) discard;
    float3 view=safeNormal(-input.eye,float3(0,0,1));
    float3 reflected=reflect(-view,normal),reflection=0;
    if(dualParameters.x>.5&&dualParameters.y>0) {
        float2 uv=dualCoordinates.x>.5?input.secondaryUv:input.uv;
        if(dualParameters.x==2)uv=saturate(.5+reflected.xy/max(2*length(reflected+float3(0,0,1)),.00001));
        if(dualParameters.x==4) {
            float3 direction=environmentRight.xyz*reflected.x+environmentUp.xyz*reflected.y+environmentBack.xyz*reflected.z;
#if !REVCS_ULTRA_COMPACT
            if(ultraProbeParameters.x>.5)direction=aeroUltraProbeDirection(mul(float4(input.eye,1),ultraEyeToWorld).xyz,
                direction,ultraProbeOrigin.xyz,ultraProbeMinimum.xyz,ultraProbeMaximum.xyz);
#endif
            uv=ultraEnvironmentUv(direction);
        } else uv*=dualParameters.zw;
        float4 secondary=tex2Dlod(secondarySampler,float4(uv,0,0));
        if(dualParameters.x==1)texel.rgb*=lerp(float3(1,1,1),secondary.rgb,saturate(dualParameters.y));
        if(dualParameters.x==3)texel.rgb=lerp(texel.rgb,secondary.rgb,saturate(dualParameters.y*secondary.a));
        if(dualParameters.x==2||dualParameters.x==4)reflection=secondary.rgb*secondary.a*dualParameters.y;
    }
    float3 vertexColor = saturate(input.color.rgb);
    float3 lit = texel.rgb;
    [flatten] if (surfaceParameters.x == 1.0) {
        lit *= vertexColor;
    } else if (surfaceParameters.x == 2.0) {
        lit = texel.rgb;
    } else if (frameParameters.w == 0.0 || frameParameters.w == 2.0) {
        float3 light = safeNormal(sunDirection.xyz, float3(0.0, 0.0, 1.0));
        float coverage = alpha >= 0.985 ? 1.0 : 0.0;
        float3 albedo = texel.rgb * saturate(input.color.rgb * surfaceParameters.y);
#if !REVCS_ULTRA_COMPACT
        float3 worldNormal=safeNormal(mul(normal,(float3x3)ultraEyeToWorld),float3(0,0,1));
        albedo=aeroUltraLayeredAlbedo(albedo,worldNormal,.5,characterParameters.z,ultraWeather);
#endif
        float3 direct=ultraDirect(albedo,normal,tangent,view,light,roughness,coverage);
#if REVCS_ULTRA_COMPACT
        float shadow=aeroCompactVisibility(input.nearShadow,input.middleShadow,input.farShadow,
            input.actorShadow,-input.eye.z,saturate(dot(normal,light)));
#else
        float shadow=aeroGeometryVisibility(input.eye,eyeDx,eyeDy,normal,light);
        shadow*=ultraCloudVisibility(input.eye);
#endif
        lit = albedo * (max(ambientColor.rgb, 0.018) + directionalColor.rgb * 0.10) +
            directionalColor.rgb * direct * (0.82*shadow);
#if !REVCS_ULTRA_COMPACT
        float3 position=mul(float4(input.eye,1),ultraEyeToWorld).xyz;
        float4 volume=aeroUltraDiffuseVolume(position,worldNormal);
        float3 fallback=max(ultraProbeIrradiance[0].rgb+ultraProbeIrradiance[1].rgb*worldNormal.x+
            ultraProbeIrradiance[2].rgb*worldNormal.y+ultraProbeIrradiance[3].rgb*worldNormal.z,0)*ultraProbeParameters.x;
        lit+=albedo*lerp(fallback,volume.rgb,volume.a)*.28;
        reflection*=aeroMaterialSpecularOcclusion(normal,normal,view,1,roughness);
#endif
    } else {
        lit *= vertexColor;
    }
    lit+=reflection*(1-.18*variance);
    if (surfaceParameters.x != 1.0) {
        float distanceFromCamera = length(input.eye);
        float fog = saturate((distanceFromCamera - frameParameters.x) /
            max(frameParameters.y - frameParameters.x, 0.001));
        fog = fog * fog * (3.0 - 2.0 * fog);
        lit = lerp(lit, fogColor.rgb, fog);
    }
    if (christmasParameters.z > 0.0 && surfaceParameters.x == 0.0 &&
        (frameParameters.w == 0.0 || frameParameters.w == 2.0)) {
        float luminance = dot(saturate(lit), float3(0.2126, 0.7152, 0.0722));
        lit = lerp(saturate(lit), luminance.xxx, saturate(christmasParameters.z));
    }
    return float4(max(lit,0), alpha);
}
)HLSL",
});
inline const char* const AeroUltraHighHlsl=AeroUltraHighHlslStorage.c_str();
