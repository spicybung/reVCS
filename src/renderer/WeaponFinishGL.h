// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "WeaponFinish.h"
#include "WeaponFinishDraw.h"
#include "CompatShaderGL.h"
#include <map>
#include <tuple>

namespace VcsWeaponFinishDraw {

inline constexpr const char* vertexShader = R"GLSL(#version 120
varying vec3 positionEye;
varying vec3 normalEye;
varying float metal;
void main() {
    positionEye = (gl_ModelViewMatrix * gl_Vertex).xyz;
    normalEye = gl_NormalMatrix * gl_Normal;
    metal = gl_MultiTexCoord0.x;
    gl_Position = gl_ProjectionMatrix * vec4(positionEye,1.0);
}
)GLSL";

inline constexpr const char* fragmentShader = R"GLSL(#version 120
uniform vec3 horizon, zenith, ground, sun, lightDirection;
uniform vec3 rightWorld, upWorld, backWorld, settings;
uniform sampler2D environment;
varying vec3 positionEye;
varying vec3 normalEye;
varying float metal;

vec2 atlasUv(vec3 ray, float pixelSize) {
    vec3 a = abs(ray);
    vec2 uv;
    float face;
    if (a.x >= a.y && a.x >= a.z) {
        face = ray.x >= 0.0 ? 0.0 : 1.0;
        uv = vec2(ray.x >= 0.0 ? -ray.z : ray.z,-ray.y) / max(a.x,.00001);
    } else if (a.y >= a.z) {
        face = ray.y >= 0.0 ? 2.0 : 3.0;
        uv = vec2(ray.x,ray.y >= 0.0 ? ray.z : -ray.z) / max(a.y,.00001);
    } else {
        face = ray.z >= 0.0 ? 4.0 : 5.0;
        uv = vec2(ray.z >= 0.0 ? ray.x : -ray.x,-ray.y) / max(a.z,.00001);
    }
    float inset = .5 / max(pixelSize,1.0);
    uv = clamp(uv*.5+.5,vec2(inset),vec2(1.0-inset));
    return (vec2(mod(face,3.0),floor(face/3.0))+uv)/vec2(3.0,2.0);
}
void main() {
    if (metal <= .001) discard;
    vec3 n = normalize(normalEye), v = normalize(-positionEye);
    vec3 eyeRay = reflect(-v,n);
    vec3 ray = normalize(rightWorld*eyeRay.x + upWorld*eyeRay.y + backWorld*eyeRay.z);
    vec3 sky = mix(ground,horizon,smoothstep(-.45,.08,ray.z));
    sky = mix(sky,zenith,smoothstep(.08,.88,ray.z));
    vec3 radiance = sky;
    if(settings.y > 1.5)
        radiance = mix(sky,texture2D(environment,atlasUv(ray,settings.z)).rgb,.78);
    else if(settings.y > .5) {
        vec3 sampleColor = texture2D(environment,clamp(eyeRay.xy*.5+.5,0.0,1.0)).rgb;
        radiance = sky*.65 + sampleColor*(.13+.52*sky);
    }
    float facing = clamp(abs(dot(n,v)),0.0,1.0);
    float fresnel = .22+.65*pow(1.0-facing,4.0);
    float spec = pow(max(dot(ray,normalize(lightDirection)),0.0),mix(12.0,96.0,metal));
    gl_FragColor = vec4(radiance*fresnel + sun*spec*.9, clamp(metal*settings.x,0.0,1.0));
}
)GLSL";

struct Mesh {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
#ifndef _WIN32
    GLuint vbo=0, ibo=0;
#elif defined(REVCS_ENABLE_DIRECTX)
    VcsDx::WeaponFinishMesh* dx=nullptr;
#endif
};

inline std::array<float,3> faceNormal(const CModelPoint& a,const CModelPoint& b,
    const CModelPoint& c) {
    const float ax=b.x-a.x,ay=b.y-a.y,az=b.z-a.z;
    const float bx=c.x-a.x,by=c.y-a.y,bz=c.z-a.z;
    return {ay*bz-az*by,az*bx-ax*bz,ax*by-ay*bx};
}

inline bool unitNormal(std::array<float,3>& n) {
    const float length=std::hypot(n[0],n[1],n[2]);
    if(!std::isfinite(length)||length<1e-8f)return false;
    for(float& c:n)c/=length;
    return true;
}

inline void buildMesh(const CModelFile& model,const VcsWeaponFinish::Profile& profile,Mesh& mesh) {
    const auto& points=model.previewPoints();
    const auto& uv=model.previewTexcoords();
    const auto& triangles=model.previewTriangles();
    std::vector<std::array<float,3>> normals(points.size());
    for(const auto& t:triangles) {
        if(t.a>=points.size()||t.b>=points.size()||t.c>=points.size())continue;
        const auto n=faceNormal(points[t.a],points[t.b],points[t.c]);
        for(auto index:{t.a,t.b,t.c})for(int j=0;j<3;++j)normals[index][j]+=n[j];
    }
    for(size_t i=0;i<points.size();++i) {
        const auto& p=points[i];
        std::array<float,3> n{};
        if(p.hasPs2Normal)n={p.ps2Nx,p.ps2Ny,p.ps2Nz};
        else if(p.hasNormal)n={p.nx,p.ny,p.nz};
        if(!unitNormal(n)){n=normals[i];if(!unitNormal(n))n={0,0,1};}
        normals[i]=n;
    }
    std::map<std::pair<uint32_t,uint32_t>,uint32_t> corners;
    for(const auto& t:triangles) {
        if(t.damagedPart||t.a>=points.size()||t.b>=points.size()||t.c>=points.size())continue;
        const std::array<uint32_t,3> ids{t.a,t.b,t.c};
        std::array<float,3> masks{};
        for(size_t j=0;j<3;++j) {
            const auto index=ids[j];
            const auto st=index<uv.size()?uv[index]:CModelTexcoord{};
            masks[j]=VcsWeaponFinish::strength(profile,t.materialIndex,points[index],st.u,st.v);
        }
        if(*std::max_element(masks.begin(),masks.end())<=.001f)continue;
        for(size_t j=0;j<3;++j) {
            const auto index=ids[j];
            const auto added=corners.try_emplace({t.materialIndex,index},uint32_t(mesh.vertices.size()));
            if(added.second) {
                const auto& p=points[index];const auto& n=normals[index];
                mesh.vertices.push_back({p.x,p.y,p.z,n[0],n[1],n[2],masks[j]});
            }
            mesh.indices.push_back(added.first->second);
        }
    }
}

class Resources {
    using Key=std::tuple<std::wstring,size_t,size_t,size_t>;
    std::map<Key,Mesh> meshes;
    CCompatGlFunctions gl{};
    GLuint program=0;
    bool shaderAttempted=false;
    GLint uniforms[9]{};
#ifdef __ANDROID__
    GLuint vao=0;
    GLint projectionLocation=-1,modelViewLocation=-1,normalLocation=-1;
#endif

    bool prepareProgram() {
        if(shaderAttempted)return program!=0;
        shaderAttempted=true;
        gl=CompatGlFunctions();
        if(!gl.uniform3)return false;
        program=LinkCompatProgram(gl,vertexShader,fragmentShader);
        if(!program)return false;
        const char* names[]={"horizon","zenith","ground","sun","lightDirection","rightWorld","upWorld","backWorld","settings"};
        for(size_t i=0;i<9;++i)uniforms[i]=gl.getUniform(program,names[i]);
#ifdef __ANDROID__
        projectionLocation=gl.getUniform(program,"storyProjection");
        modelViewLocation=gl.getUniform(program,"storyModelView");
        normalLocation=gl.getUniform(program,"storyNormal");
        glGenVertexArrays(1,&vao);
#endif
        return true;
    }

    Mesh& geometry(const CModelFile& model) {
        auto result=meshes.try_emplace({model.sourcePath(),model.previewPoints().size(),
            model.previewTriangles().size(),model.rawBytes().size()});
        auto& mesh=result.first->second;
        if(!result.second)return mesh;
        const auto profile=VcsWeaponFinish::classify(model);
        if(!profile)return mesh;
        buildMesh(model,profile,mesh);
        if(mesh.indices.empty())return mesh;
#if defined(_WIN32) && defined(REVCS_ENABLE_DIRECTX)
        if(VcsDx::active())mesh.dx=VcsDx::createWeaponFinishMesh(mesh.vertices,mesh.indices);
#elif !defined(_WIN32)
        GLint oldVbo=0,oldIbo=0;
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&oldVbo);
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&oldIbo);
        glGenBuffers(1,&mesh.vbo);
        glGenBuffers(1,&mesh.ibo);
        glBindBuffer(GL_ARRAY_BUFFER,mesh.vbo);
        glBufferData(GL_ARRAY_BUFFER,mesh.vertices.size()*sizeof(Vertex),mesh.vertices.data(),GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,mesh.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,mesh.indices.size()*sizeof(uint32_t),mesh.indices.data(),GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER,GLuint(oldVbo));
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,GLuint(oldIbo));
#endif
        return mesh;
    }

public:
    void release() {
        for(auto& entry:meshes) {
#if defined(_WIN32) && defined(REVCS_ENABLE_DIRECTX)
            VcsDx::releaseWeaponFinishMesh(entry.second.dx);
#elif !defined(_WIN32)
            if(entry.second.vbo)glDeleteBuffers(1,&entry.second.vbo);
            if(entry.second.ibo)glDeleteBuffers(1,&entry.second.ibo);
#endif
        }
        meshes.clear();
        if(program&&gl.deleteProgram)gl.deleteProgram(program);
        program=0;shaderAttempted=false;
#ifdef __ANDROID__
        if(vao)glDeleteVertexArrays(1,&vao);
        vao=0;
#endif
    }

    void draw(const CModelFile& model,const Light& light) {
        if(light.alpha<=0.f)return;
        const auto& mesh=geometry(model);
        if(mesh.indices.empty())return;
        glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_TEXTURE_BIT|GL_POLYGON_BIT);
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);glDepthMask(GL_FALSE);
        glEnable(GL_POLYGON_OFFSET_FILL);glPolygonOffset(-1.f,-1.f);
        glDisable(GL_ALPHA_TEST);
        glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE);
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_FALSE);
#if defined(_WIN32) && defined(REVCS_ENABLE_DIRECTX)
        if(VcsDx::active()) {
            if(mesh.dx)VcsDx::drawWeaponFinishMesh(*mesh.dx,light);
            glPopAttrib();
            return;
        }
#endif
        if(!prepareProgram()){glPopAttrib();return;}
        GLint previous=0;glGetIntegerv(0x8B8D,&previous);
        gl.useProgram(program);
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
#ifndef _WIN32
        glActiveTexture(GL_TEXTURE0);glClientActiveTexture(GL_TEXTURE0);
#endif
        glBindTexture(GL_TEXTURE_2D,light.environment);
        const std::array<float,3>* colors[]={&light.horizon,&light.zenith,&light.ground,&light.sun,
            &light.lightDirection,&light.eyeToWorld[0],&light.eyeToWorld[1],&light.eyeToWorld[2]};
        for(size_t i=0;i<8;++i) {
            const auto& value=*colors[i];gl.uniform3(uniforms[i],value[0],value[1],value[2]);
        }
        gl.uniform3(uniforms[8],light.alpha,float(light.mapMode),float(light.faceSize));
#ifdef __ANDROID__
        glBindVertexArray(vao);
#endif
#ifndef _WIN32
        glBindBuffer(GL_ARRAY_BUFFER,mesh.vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,mesh.ibo);
        const auto pointer=[](size_t offset){return reinterpret_cast<const void*>(offset);};
        const void* indices=nullptr;
#else
        const auto pointer=[&](size_t offset){return reinterpret_cast<const uint8_t*>(mesh.vertices.data())+offset;};
        const void* indices=mesh.indices.data();
#endif
#ifdef __ANDROID__
        std::array<float,16> projection{},mv{};
        glGetFloatv(GL_MODELVIEW_MATRIX,mv.data());glGetFloatv(GL_PROJECTION_MATRIX,projection.data());
        glUniformMatrix4fv(modelViewLocation,1,GL_FALSE,mv.data());
        glUniformMatrix4fv(projectionLocation,1,GL_FALSE,projection.data());
        const auto inverse=EnvironmentEyeToWorld(mv.data());
        float normal[9];
        for(int c=0;c<3;++c)for(int r=0;r<3;++r)normal[c*3+r]=inverse[r][c];
        glUniformMatrix3fv(normalLocation,1,GL_FALSE,normal);
        glEnableVertexAttribArray(0);glEnableVertexAttribArray(2);glEnableVertexAttribArray(4);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),pointer(offsetof(Vertex,x)));
        glVertexAttribPointer(2,1,GL_FLOAT,GL_FALSE,sizeof(Vertex),pointer(offsetof(Vertex,mask)));
        glVertexAttribPointer(4,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),pointer(offsetof(Vertex,nx)));
        glDrawRangeElements(GL_TRIANGLES,0,GLuint(mesh.vertices.size()-1),GLsizei(mesh.indices.size()),GL_UNSIGNED_INT,indices);
#else
        glEnableClientState(GL_VERTEX_ARRAY);glEnableClientState(GL_NORMAL_ARRAY);glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_COLOR_ARRAY);
        glVertexPointer(3,GL_FLOAT,sizeof(Vertex),pointer(offsetof(Vertex,x)));
        glNormalPointer(GL_FLOAT,sizeof(Vertex),pointer(offsetof(Vertex,nx)));
        glTexCoordPointer(1,GL_FLOAT,sizeof(Vertex),pointer(offsetof(Vertex,mask)));
        glDrawElements(GL_TRIANGLES,GLsizei(mesh.indices.size()),GL_UNSIGNED_INT,indices);
#endif
        glPopClientAttrib();
        gl.useProgram(GLuint(previous));
        glPopAttrib();
    }
};

}
