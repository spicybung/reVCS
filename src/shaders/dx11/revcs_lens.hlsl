/*
# # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # #
#       ▄▄▄      ▄▄▄▄          ▄▄▄     ▄   ▄▄▄      ▄   ▐▄▄   ▄            ▄▄▄      ▄▄▄▄  ▄▄▄           ▄▄▄
#     ▄▒▀▀█▄▄▄   ▐███        ▄▀▀▀█▄▄   ▐▄■▀▀▀█▄▄  ▄▄▌   ▐█▀▀ ▓▄▄         ▄▀▀▀█▄▄    ▐███■▀▀██▄▄         ▀██▄▄
#   ▄▄█▌  ▐█▀▀█ ▀▄██▄ ▄▄▄  ▄▄▌   ▐█▀▀  ██    ▀▀   █▓    ▓▓▌   ▀█▄▄     ▄▄▌   ▐█▀▀    ██▌   ▐██▌        ▄ ▐██▌
#  ▐███  ▐▓▓█▀   ▀▓█▀▀▀▀   █▓    ▓▓▌  ▐█▓        ▀▀█▌  █▄█▌    ▐█▀▀    █▓    ▓▓▌     ▓█    ███       ▄▀▀▄███
#  ▄  ▀██▄▄        ▓▓      ▐█▓   ▐▓█   ▐▐▓▌         ▀░▄▀▐██▌    ▓▓▌    ▐█▓   ▐▓█      ▓▓   ▐██▓     ▄▄▌  ▐██▓
#  ▄▓▌  ▐██▓▌      ▐▓▓   ▄  ▀▀█▌  ▐▀▀   ░■██           ▄▄ ▓██▌  ▐▓█     ▀▀█▌  ▐▀█░▄▄▄ ▐▓▓   ▐██▓▌    █▓   ▐██▓▌
#  ▓█▌  ▄████      ▐▐▓▌  ▐▌   ▀░▄▄▀      ▀▀▀▀       ▄█▀  ▐▓██▌  ▐▀█░▄▄▄   ▀░▄▄▀ ▀▀▀▀  ▐▐▓▌  ▐░█▓▓   ▐█▓   ▐░█▓▓
# ▀█▄▄▄███▀       ░■█▓░▄▀                          █    ▓▓█░▌    ▀▀▀▀                ░■█▓   █░▀▀▓▄ ▀▀█▌   █░▀▀▓▄
#  ▀▀▀░▀▀▀         ▀▀▀▀                             ▀▄▄▓▀▀░█                          ▀▀▀▀   ▀▀      ▀░▄▄▀ ▀▀
#                                                     ▀▀▀▀
# # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # # #
# Author: spicybung
# From: 2025-2027
# SPDX-License-Identifier: GPL-3.0-or-later

# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.

# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.

# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.
*/

cbuffer LensState : register(b0) {
    float4 sceneBounds;
    int hasAtlas;
    float3 padding;
};
Texture2D<float4> lensAtlas : register(t0);
Texture2D<float4> sceneImage : register(t1);
SamplerState linearClamp : register(s0);
struct LensVertex {
    float2 clip : POSITION; float2 mask : TEXCOORD0; float2 scene : TEXCOORD1; float4 optics : COLOR0;
};
struct LensFragment {
    float4 position : SV_Position; float2 mask : TEXCOORD0; float2 scene : TEXCOORD1; float4 optics : COLOR0;
};
LensFragment VSLens(LensVertex input) {
    LensFragment o;
    o.position=float4(input.clip,0,1);o.mask=input.mask;o.scene=input.scene;o.optics=input.optics;
    return o;
}
float sampleHeight(float2 uv){return lensAtlas.SampleLevel(linearClamp,uv,0).a;}
float3 sampleScene(float2 uv){return sceneImage.SampleLevel(linearClamp,clamp(uv,sceneBounds.xy,sceneBounds.zw),0).rgb;}
float lensHeight(float2 uv,float seed,float age,float kind) {
 if(kind==2.0||kind==3.0){
  float offset=sin(uv.y*6.283+seed*19.0)*.042;
  float halfWidth=lerp(.30,.46,seed)*(1.0-.38*age)*lerp(.72,1.0,uv.y);
  float crossSection=max(0.0,1.0-pow(abs(uv.x-.5-offset)/halfWidth,2.0));
  return crossSection*smoothstep(0.0,.13,uv.y)*(1.0-smoothstep(.87,1.0,uv.y))*.72;
 }
 float2 warp=float2(sin(uv.y*8.0+seed*16.0+age*3.0),cos(uv.x*6.0+seed*23.0-age*2.7));
 float2 localUv=uv+warp*(.009+.015*(1.0-age));
 if(kind==0.0) {
  // Local +Y follows the slide. Narrow the neck and round the leading edge.
  float2 p=uv*2.0-1.0;
  float taper=1.0+(.19+.17*seed)*max(0.0,-p.y);
  float wobble=(.045+.06*seed)*sin(p.y*4.2+seed*17.0+age*4.0);
  p.x=p.x*taper+wobble*(1.0-p.y*p.y);
  p.y+=.115*p.x*p.x-.05*(1.0-p.y*p.y);
  localUv=.5+.5*p+warp*.025;
 }
 if(hasAtlas!=0){
  float tile=min(floor(seed*14.0),13.0);
  float2 origin=float2(fmod(tile,4.0),floor(tile*.25));
  return sampleHeight((origin+clamp(localUv,(float2).008,(float2).992))*.25);
 }
 float2 p=localUv*2.0-1.0;
 p.x+=.13*sin(3.0*p.y+seed*12.0)*(1.0-p.y*p.y);
 p.y+=.11*p.x*p.x; p.x*=1.0+.19*p.y;
 return sqrt(max(0.0,1.0-dot(p,p)*1.28));
}

float4 lensColor(float2 localUv,float2 sceneUv,float4 optics) {
 float kind=floor(optics.r*8.0+.5);
 float seed=optics.g,age=optics.b;
 float h=lensHeight(localUv,seed,age,kind);
 float stepUv=1.0/64.0;
 float2 grad=float2(lensHeight(localUv+float2(stepUv,0.0),seed,age,kind)-lensHeight(localUv-float2(stepUv,0.0),seed,age,kind),
     lensHeight(localUv+float2(0.0,stepUv),seed,age,kind)-lensHeight(localUv-float2(0.0,stepUv),seed,age,kind))*4.5;
 float2 ux=ddx(localUv),uy=ddy(localUv),sx=ddx(sceneUv),sy=ddy(sceneUv);
 float det=ux.x*uy.y-ux.y*uy.x;
 float2 basisU=(float2)0.0,basisV=(float2)0.0;
 if(abs(det)>1.e-12) {
  basisU=(sx*uy.y-sy*ux.y)/det;
  basisV=(sy*ux.x-sx*uy.x)/det;
 }
 float coverage=smoothstep(.012,.15,h);
 if(coverage<=0.0)discard;
 bool blood=kind==1.0||kind==3.0;
 float2 bend=(basisU*grad.x+basisV*grad.y)*(.13+.15*h);
 float3 scene=sampleScene(sceneUv+bend*(blood?.44:1.0));
 float slope=min(length(grad),1.0),rim=slope*slope;
 float2 screenSlope=grad.x*basisU*rsqrt(max(dot(basisU,basisU),1.e-10))
                   +grad.y*basisV*rsqrt(max(dot(basisV,basisV),1.e-10));
 float glint=pow(saturate(dot(normalize(float3(screenSlope,1.0)),normalize(float3(-.57,-.72,.65)))),12.0)*slope;
 float3 color;
 if(kind>=4.0)color=(kind>4.5?float3(1.0,.27,.02):float3(.12,.95,.12))*(.35+h);
 else if(blood){
  float thickness=h*(2.1+.9*seed)*(1.0+.28*age);
  float3 transmittance=exp(-float3(1.05,4.3,5.8)*thickness);
  float3 pigment=lerp(float3(.21,.012,.009),float3(.079,.008,.005),age);
  color=scene*transmittance+pigment*((float3)1.0-transmittance)+float3(.25,.19,.16)*glint*(1.0-age*.8);
 }else{
  color=scene*(1.0-rim*.16)+float3(.51,.54,.57)*glint+float3(.025,.031,.034)*rim;
 }
 return float4(clamp(color,0.0,1.0),optics.a*coverage);
}

float4 PSLens(LensFragment input) : SV_Target {return lensColor(input.mask,input.scene,input.optics);}
