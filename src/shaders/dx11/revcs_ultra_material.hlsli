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

float3 aeroMaterialUnit(float3 value,float3 fallback) {
 float squared=dot(value,value);
 return squared>1.e-10&&squared<1.e20?value*rsqrt(max(squared,1.e-12)):fallback;
}
float aeroGroundRoughness(float materialClass,float waterFilm) {
 float film=clamp(waterFilm,0.0,1.0);
 return materialClass==6.0?lerp(.96,.88,film):lerp(.92,.78,film);
}
float aeroGroundSpecularGain(float materialClass,float waterFilm) {
 float film=clamp(waterFilm,0.0,1.0);
 return materialClass==6.0?lerp(.025,.06,film):lerp(.045,.16,film);
}
float aeroGroundReflectionLimit(float materialClass,float waterFilm) {
 float film=clamp(waterFilm,0.0,1.0);
 return materialClass==6.0?lerp(.002,.010,film):lerp(.006,.028,film);
}
float aeroMaterialFresnel(float cosine,float f0) {
 float grazing=1.0-clamp(cosine,0.0,1.0);
 float square=grazing*grazing;
 return f0+(1.0-f0)*square*square*grazing;
}
float3 aeroMaterialTangent(float3 normal,float3 tangent) {
 float3 projected=tangent-normal*dot(normal,tangent);
 float3 axis=abs(normal.z)<.9?float3(0.0,0.0,1.0):float3(0.0,1.0,0.0);
 return aeroMaterialUnit(projected,aeroMaterialUnit(cross(axis,normal),float3(1.0,0.0,0.0)));
}
float aeroMaterialGgx(float3 normal,float3 tangent,float3 view,float3 light,float roughness,float anisotropy) {
 float nl=dot(normal,light),nv=dot(normal,view);
 if(nl<=0.0||nv<=0.0)return 0.0;
 float3 halfVector=aeroMaterialUnit(light+view,normal);
 float3 bitangent=cross(normal,tangent);
 float alpha=max(roughness*roughness,.0064);
 float aspect=sqrt(max(1.0-.85*abs(anisotropy),.15));
 float ax=max(alpha/aspect,.0064),ay=max(alpha*aspect,.0064);
 if(anisotropy<0.0){float swap=ax;ax=ay;ay=swap;}
 float3 h=float3(dot(halfVector,tangent)/ax,dot(halfVector,bitangent)/ay,dot(halfVector,normal));
 float denominator=max(dot(h,h),1.e-6);
 float distribution=1.0/(3.14159265359*ax*ay*denominator*denominator);
 float viewSlope=pow(ax*dot(view,tangent),2.0)+pow(ay*dot(view,bitangent),2.0);
 float lightSlope=pow(ax*dot(light,tangent),2.0)+pow(ay*dot(light,bitangent),2.0);
 float masking=2.0/max(sqrt(1.0+viewSlope/(nv*nv))+sqrt(1.0+lightSlope/(nl*nl)),1.0);
 return distribution*masking/max(4.0*nv*nl,1.e-5);
}
float aeroMaterialSpecularOcclusion(float3 normal,float3 geometric,float3 view,float ao,float roughness) {
 float horizon=clamp(1.0+dot(reflect(-view,normal),geometric),0.0,1.0);
 horizon*=horizon;
 float facing=clamp(dot(normal,view),0.0,1.0);
 float aperture=clamp(pow(max(facing+ao,1.e-5),exp2(-16.0*roughness-1.0))-1.0+ao,0.0,1.0);
 return horizon*aperture;
}
float3 aeroUltraCharacterPhong(float3 albedo,float3 normal,float3 view,float3 light,
    float roughness,float coverage,float characterClass) {
 float signedLight=dot(normal,light),nl=clamp(signedLight,0.0,1.0),nv=clamp(dot(normal,view),0.0,1.0);
 if(nv<=0.0)return (0.0).xxx;
 if(characterClass==4.0) {
  float3 h=light+view;
  h*=rsqrt(max(dot(h,h),1.e-6));
  float nh=saturate(dot(normal,h));
  float fresnel=aeroMaterialFresnel(saturate(dot(view,h)),.025);
  float cornea=(pow(nh,230.0)*24.0+pow(nh,80.0)*5.0+pow(nh,32.0)*1.15)*fresnel;
  return nl*(max(albedo,(0.0).xxx)*(1.0-fresnel)+cornea*coverage);
 }
 float smoothness=1.0-clamp(roughness,0.0,1.0);
 float power=lerp(8.0,96.0,smoothness*smoothness);
 float angle=clamp(dot(reflect(-light,normal),view),0.0,1.0);
 bool skin=characterClass==1.0||characterClass==2.0;
 if(skin) {
  float broad=pow(angle,max(power*.42,4.0));
  float narrow=pow(angle,min(power*2.1,180.0));
  float highlight=(broad*lerp(.035,.075,smoothness)+narrow*lerp(.018,.085,smoothness))*nl*coverage;
  float wrapped=clamp((signedLight+.18)/1.18,0.0,1.0);
  float rim=aeroMaterialFresnel(nv,.028)*clamp((signedLight+.25)*.8,0.0,1.0)*.045*coverage;
  float thickness=characterClass==2.0?.28:1.1;
  float3 transmitted=exp(-float3(.7,2.4,4.2)*thickness/max(abs(signedLight),.22));
  float forward=pow(clamp(dot(view,-light),0.0,1.0),2.0);
  float back=clamp(-signedLight+.18,0.0,1.0)*(.35+.65*forward);
  float3 diffuse=max(albedo,(0.0).xxx)*wrapped;
  return diffuse+(highlight+rim).xxx+max(albedo,(0.0).xxx)*transmitted*(.22*back*coverage);
 }
 float highlight=pow(angle,power)*lerp(.05,.20,smoothness)*coverage*nl;
 if(characterClass==5.0)highlight*=.45;
 return max(albedo,(0.0).xxx)*nl+(highlight).xxx;
}
float3 aeroUltraMaterialResponse(float3 albedo,float3 normal,float3 geometricNormal,float3 tangent,
    float3 view,float3 light,float roughness,float coverage,float materialClass,float characterClass,float wetness) {
 coverage=clamp(coverage,0.0,1.0);
 albedo=max(albedo,(0.0).xxx);
 tangent=aeroMaterialTangent(normal,tangent);
 roughness=clamp(roughness,.08,1.0);
 float nl=clamp(dot(normal,light),0.0,1.0);
 float nv=clamp(dot(normal,view),0.0,1.0);
 if(nv<=0.0)return (0.0).xxx;
 if(characterClass==0.0)characterClass=materialClass==2.0?1.0:materialClass==9.0?2.0:
     materialClass==4.0?3.0:materialClass==10.0?4.0:materialClass==8.0?float(5.0):float(0.0);
 bool character=characterClass!=0.0;
 if(character&&materialClass!=4.0)return aeroUltraCharacterPhong(albedo,normal,view,light,roughness,coverage,characterClass);
 float3 halfVector=aeroMaterialUnit(view+light,normal);
 float vh=clamp(dot(view,halfVector),0.0,1.0);
 float fresnel=aeroMaterialFresnel(vh,.04);
 float anisotropy=materialClass==4.0?.72:materialClass==5.0?.65:0.0;
 float specular=aeroMaterialGgx(normal,tangent,view,light,roughness,anisotropy)*fresnel;
 float horizon=aeroMaterialSpecularOcclusion(normal,geometricNormal,view,1.0,roughness);
 float3 result=nl*(albedo*(1.0-fresnel*coverage)+(3.14159265359*specular*coverage*horizon).xxx);
 if(materialClass==1.0) {
  float coatRoughness=lerp(.22,.11,clamp(wetness,0.0,1.0));
  coatRoughness=max(coatRoughness,roughness*.35);
  float coatAmount=.85*coverage;
  float attenuation=(1.0-coatAmount*aeroMaterialFresnel(nv,.04))*(1.0-coatAmount*aeroMaterialFresnel(nl,.04));
  float coat=aeroMaterialGgx(normal,tangent,view,light,coatRoughness,0.0)*aeroMaterialFresnel(vh,.04);
  result=result*attenuation+(coatAmount*3.14159265359*coat*nl*horizon).xxx;
 }
 if(materialClass==3.0) {
  float luminance=dot(albedo,float3(.2126,.7152,.0722));
  float thickness=clamp(1.15-luminance,.22,1.0);
  float back=clamp(-dot(normal,light),0.0,1.0);
  float forward=.35+.65*pow(clamp(dot(view,-light),0.0,1.0),3.0);
  float3 transmission=exp(-float3(2.5,1.1,3.4)*thickness/max(back,.2));
  result+=albedo*transmission*back*forward*.65;
 }
 return result;
}
float3 aeroUltraLayeredAlbedo(float3 albedo,float3 worldNormal,float height,float materialClass,float4 weather) {
 float upward=clamp(worldNormal.z,0.0,1.0);
 float wet=clamp(weather.x,0.0,1.0);
 bool porous=materialClass==0.0||materialClass==6.0||materialClass==7.0||materialClass==8.0;
 float exposure=lerp(.28,1.0,upward);
 if(porous)albedo*=1.0-.14*wet*exposure;
 bool snowSurface=materialClass==0.0||materialClass==1.0||materialClass==3.0||materialClass==6.0||materialClass==7.0;
 if(snowSurface) {
  float coverage=clamp(weather.z,0.0,1.0)*smoothstep(.35,.85,upward)*smoothstep(.15,.7,height);
  albedo=lerp(albedo,float3(.83,.86,.88),coverage);
 }
 return albedo;
}
float3 aeroUltraProbeDirection(float3 position,float3 direction,float3 origin,float3 minimum,float3 maximum) {
 if(any(position<minimum)||any(position>maximum))return direction;
 float3 signDirection=float3(direction.x<0.0?-1.0:1.0,direction.y<0.0?-1.0:1.0,direction.z<0.0?-1.0:1.0);
 float3 safeDirection=signDirection*max(abs(direction),(1.e-6).xxx);
 float3 boundary=lerp(minimum,maximum,step((0.0).xxx,direction));
 float3 distances=(boundary-position)/safeDirection;
 float distance=min(distances.x,min(distances.y,distances.z));
 if(distance<=0.0||distance>1.e6)return direction;
 return aeroMaterialUnit(position+direction*distance-origin,direction);
}
