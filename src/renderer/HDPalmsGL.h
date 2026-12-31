// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "Canopy.h"

#include "src/core/HDPalmPlacement.h"
#include "TrunkGeometry.h"
#include "AeroWorldMotion.h"
#include "src/shaders/PalmDetail.h"
#include "CompatShaderGL.h"
#include "SurfaceNormal.h"
#include "TextureUpload.h"
#include "src/core/Sky.h"
#include "src/events/winter/ChristmasSnow.h"
#include "PSPLighting.h"
#include "PS2Lighting.h"
#include "Visibility.h"
#include "src/modelinfo/ModelInfo.h"
#include "src/textures/Texture.h"
#include <SDL.h>
#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <filesystem>
#include <memory>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace HdPalmGraphics {

inline constexpr std::array<const char*,5> names{"b01","g01","r01","y01","y02"};
inline constexpr std::array<const char*,4> surfaces{
    "nxg_prop_tree_palm2_dm_l","nxg_im_plam_02","nxg_im_plam_04","vgsn_rope"
};
inline constexpr size_t treeCount = names.size()+HdPalm::christmasModels.size();

struct Dictionary {
    bool attempted = false, ready = false;
    std::array<GLuint,4> textures{},winterTextures{};
    bool detailAttempted=false;
    std::array<GLuint,3> details{};
    std::array<std::array<float,2>,3> texels{};
    std::array<std::string,4> materialNames{};
    int slot(const std::string& material) const {
        const auto it=std::find(materialNames.begin(),materialNames.end(),material);
        return material.empty()||it==materialNames.end()?-1:int(it-materialNames.begin());
    }
};
struct Vertex {
    float x, y, z, u, v;
    std::array<uint8_t,4> color;
};
struct Tree {
    bool attempted = false;
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;
    std::array<size_t,5> ranges{};
    CMeshBounds bounds;
#if defined(_WIN32) && defined(REVCS_ENABLE_DIRECTX)
    VcsDx::IndexedTextureMesh* dxMesh = nullptr;
#elif !defined(_WIN32)
    GLuint vertexBuffer = 0, indexBuffer = 0;
#endif
};
inline void roundSeasonalTrunk(Tree& tree,std::array<std::vector<uint32_t>,4>& batches,
    const Dictionary& dictionary,const std::string& modelName) {
    const size_t ropeSlot=3;
    for(size_t slot=0;slot<ropeSlot;++slot) {
        auto& indices=batches[slot];
        if(indices.empty()||!TrunkMaterial(modelName,dictionary.materialNames[slot]))continue;
        CWorldMesh bark;
        std::vector<uint32_t> remap(tree.vertices.size(),UINT32_MAX);
        for(size_t i=0;i<indices.size();i+=3) {
            std::array<uint32_t,3> corners{};
            for(size_t k=0;k<3;++k) {
                const auto index=indices[i+k];
                if(remap[index]==UINT32_MAX) {
                    const auto& v=tree.vertices[index];
                    CWorldMeshVertex point;
                    point.x=v.x;point.y=v.y;point.z=v.z;point.u=v.u;point.v=v.v;
                    point.hasPrelight=true;
                    point.red=v.color[0];point.green=v.color[1];point.blue=v.color[2];point.alpha=v.color[3];
                    remap[index]=uint32_t(bark.vertices.size());
                    bark.vertices.push_back(point);
                }
                corners[k]=remap[index];
            }
            bark.triangles.push_back({corners[0],corners[1],corners[2],uint32_t(slot)});
        }
        const auto rounded=RoundTrunk(bark);
        if(!rounded)continue;
        std::vector<uint32_t> rope=batches[ropeSlot];
        std::sort(rope.begin(),rope.end());
        rope.erase(std::unique(rope.begin(),rope.end()),rope.end());
        std::vector<CWorldMeshVertex> binding;
        binding.reserve(rope.size());
        for(const auto index:rope) {
            const auto& v=tree.vertices[index];
            binding.push_back({v.x,v.y,v.z});
        }
        FitTrunkBinding(bark,*rounded,binding);
        for(size_t i=0;i<rope.size();++i) {
            auto& v=tree.vertices[rope[i]];
            v.x=binding[i].x;v.y=binding[i].y;v.z=binding[i].z;
        }
        const uint32_t base=uint32_t(tree.vertices.size());
        for(const auto& p:rounded->vertices)
            tree.vertices.push_back({p.x,p.y,p.z,p.u,p.v,{p.red,p.green,p.blue,p.alpha}});
        indices.clear();
        indices.reserve(rounded->triangles.size()*3);
        for(const auto& t:rounded->triangles)
            indices.insert(indices.end(),{base+t.a,base+t.b,base+t.c});
    }
}

inline size_t treeGeometryIndex(size_t variant,bool ultra) {
    return ultra&&variant>=names.size()?treeCount+variant-names.size():variant;
}

inline std::string lower(std::string text) {
    for (char& c : text) c = char(std::tolower(static_cast<unsigned char>(c)));
    return text;
}
inline bool readAsset(bool psp, const std::string& name, std::vector<uint8_t>& bytes,bool christmas=false) {
    const std::string relative = std::string(christmas?"christmas/vegetation/":"hd_trees/") + (psp ? "psp/" : "ps2/") + name;
    SDL_RWops* source = nullptr;
#ifdef __ANDROID__
    source = SDL_RWFromFile(relative.c_str(),"rb");
#else
    const auto path = std::filesystem::path("assets") / relative;
    if (char* base = SDL_GetBasePath()) {
        const auto absolute = std::filesystem::u8path(base) / path;
        SDL_free(base);
        source = SDL_RWFromFile(absolute.u8string().c_str(),"rb");
    }
    if (!source) source = SDL_RWFromFile(path.u8string().c_str(),"rb");
#endif
    std::unique_ptr<SDL_RWops,decltype(&SDL_RWclose)> stream(source,SDL_RWclose);
    const Sint64 size = source ? SDL_RWsize(source) : 0;
    if (size<=0 || size>32*1024*1024) return false;
    bytes.resize(size_t(size));
    return SDL_RWread(source,bytes.data(),1,bytes.size())==bytes.size();
}
inline int surface(const std::string& name) {
    const auto normalized=lower(name);
    const auto it=std::find(surfaces.begin(),surfaces.end(),normalized);
    return it==surfaces.end() ? -1 : int(it-surfaces.begin());
}

struct Resources {
    HdPalm::Models originals;
    int platform = -1;
    Dictionary hdDictionary;
    std::array<Dictionary,HdPalm::christmasModels.size()> seasonalDictionaries;
    std::array<Tree,treeCount+HdPalm::christmasModels.size()> trees;
    Dictionary& dictionary(size_t variant) {
        return variant<names.size()?hdDictionary:seasonalDictionaries.at(variant-names.size());
    }
    CCompatGlFunctions gl;
    GLuint program=0,motionVertexBuffer=0;
#ifdef _WIN32
    using BindBuffer=void(APIENTRY*)(GLenum,GLuint);
    using GenBuffers=void(APIENTRY*)(GLsizei,GLuint*);
    using DeleteBuffers=void(APIENTRY*)(GLsizei,const GLuint*);
    using BufferData=void(APIENTRY*)(GLenum,std::ptrdiff_t,const void*,GLenum);
#else
    using BindBuffer=void(*)(GLenum,GLuint);
    using GenBuffers=void(*)(GLsizei,GLuint*);
    using DeleteBuffers=void(*)(GLsizei,const GLuint*);
    using BufferData=void(*)(GLenum,std::ptrdiff_t,const void*,GLenum);
#endif
    BindBuffer bindMotionBuffer=nullptr;
    GenBuffers genMotionBuffers=nullptr;
    DeleteBuffers deleteMotionBuffers=nullptr;
    BufferData motionBufferData=nullptr;
    bool prepareMotionBuffers() {
        if(bindMotionBuffer&&genMotionBuffers&&deleteMotionBuffers&&motionBufferData)return true;
#ifdef _WIN32
        const auto address=[](const char* name) {
            const PROC result=wglGetProcAddress(name);
            const auto value=reinterpret_cast<uintptr_t>(result);
            return value>3&&value!=uintptr_t(-1)?result:nullptr;
        };
        bindMotionBuffer=reinterpret_cast<BindBuffer>(address("glBindBuffer"));
        genMotionBuffers=reinterpret_cast<GenBuffers>(address("glGenBuffers"));
        deleteMotionBuffers=reinterpret_cast<DeleteBuffers>(address("glDeleteBuffers"));
        motionBufferData=reinterpret_cast<BufferData>(address("glBufferData"));
#else
        bindMotionBuffer=glBindBuffer;genMotionBuffers=glGenBuffers;
        deleteMotionBuffers=glDeleteBuffers;motionBufferData=glBufferData;
#endif
        return bindMotionBuffer&&genMotionBuffers&&deleteMotionBuffers&&motionBufferData;
    }
    bool streamMotionVertices(const std::vector<Vertex>& vertices) {
        if(vertices.empty()||!prepareMotionBuffers())return false;
        if(!motionVertexBuffer)genMotionBuffers(1,&motionVertexBuffer);
        if(!motionVertexBuffer)return false;
        bindMotionBuffer(0x8892,motionVertexBuffer);
        motionBufferData(0x8892,std::ptrdiff_t(vertices.size()*sizeof(Vertex)),vertices.data(),0x88E0);
        return glGetError()==GL_NO_ERROR;
    }
    bool programAttempted=false;
    GLint detailLocation=-1,pomLocation=-1,sunLocation=-1,fogRangeLocation=-1,fogColorLocation=-1;
#ifdef __ANDROID__
    GLuint vao=0;
    GLint projectionLocation=-1,modelViewLocation=-1,lightLocation=-1;
#endif
    bool prepareProgram() {
        if(programAttempted)return program!=0;
        programAttempted=true;
        gl=CompatGlFunctions();
        if(!gl.valid()||!gl.uniform3||!gl.activeTexture)return false;
#ifdef __ANDROID__
        // # The palm GLES program has explicit attributes shared by its VAO.
        const auto compile=[&](GLenum type,const char* source) {
            const auto shader=glCreateShader(type);
            glShaderSource(shader,1,&source,nullptr);glCompileShader(shader);return shader;
        };
        const auto v=compile(GL_VERTEX_SHADER,VcsPalmDetail::glesVertex);
        const auto f=compile(GL_FRAGMENT_SHADER,VcsPalmDetail::glesFragment.c_str());
        program=glCreateProgram();glAttachShader(program,v);glAttachShader(program,f);glLinkProgram(program);
        glDeleteShader(v);glDeleteShader(f);
        GLint linked=0;glGetProgramiv(program,GL_LINK_STATUS,&linked);
        if(!linked){glDeleteProgram(program);program=0;return false;}
        glGenVertexArrays(1,&vao);
        if(!vao){glDeleteProgram(program);program=0;return false;}
        projectionLocation=gl.getUniform(program,"projection");
        modelViewLocation=gl.getUniform(program,"modelView");
        lightLocation=gl.getUniform(program,"light");
#else
        program=LinkCompatProgram(gl,VcsPalmDetail::vertex,VcsPalmDetail::fragment.c_str());
        if(!program)return false;
#endif
        detailLocation=gl.getUniform(program,"detailSettings");
        pomLocation=gl.getUniform(program,"pomSettings");
        sunLocation=gl.getUniform(program,"sunEye");
        fogRangeLocation=gl.getUniform(program,"palmFog");
        fogColorLocation=gl.getUniform(program,"fogColor");
        GLint previous=0;glGetIntegerv(0x8B8D,&previous);
        gl.useProgram(program);
        gl.uniformInteger(gl.getUniform(program,"albedo"),0);
        gl.uniformInteger(gl.getUniform(program,"palmDetail"),1);
        gl.useProgram(GLuint(previous));
        return true;
    }
    void release() {
        const auto clearDictionary=[](Dictionary& dict) {
            for(auto id:dict.textures)if(id)glDeleteTextures(1,&id);
            for(auto id:dict.winterTextures)if(id)glDeleteTextures(1,&id);
            for(auto id:dict.details)if(id)glDeleteTextures(1,&id);
            dict={};
        };
        clearDictionary(hdDictionary);
        for(auto& dict:seasonalDictionaries)clearDictionary(dict);
#if defined(_WIN32) && defined(REVCS_ENABLE_DIRECTX)
        for(auto& tree:trees)VcsDx::releaseIndexedTextureMesh(tree.dxMesh);
#elif !defined(_WIN32)
        for(auto& tree:trees) {
            if(tree.vertexBuffer)glDeleteBuffers(1,&tree.vertexBuffer);
            if(tree.indexBuffer)glDeleteBuffers(1,&tree.indexBuffer);
        }
#endif
#ifdef __ANDROID__
        if(vao)glDeleteVertexArrays(1,&vao);
        vao=0;
#endif
        if(program&&gl.deleteProgram)gl.deleteProgram(program);
        if(motionVertexBuffer&&deleteMotionBuffers)deleteMotionBuffers(1,&motionVertexBuffer);
        motionVertexBuffer=0;bindMotionBuffer=nullptr;genMotionBuffers=nullptr;
        deleteMotionBuffers=nullptr;motionBufferData=nullptr;
        program=0;programAttempted=false;
        trees={};platform=-1;
    }
    void update(const CDtzArchive& archive,bool enabled) {
        const int desired=enabled?int(archive.isPsp()):-1;
        if(platform!=desired){release();platform=desired;}
        originals.update(archive,enabled);
    }
    bool loadDictionary(size_t variant,bool wantDetail=false) {
        auto& dict=dictionary(variant);
        if(dict.attempted&&(!dict.ready||!wantDetail||dict.detailAttempted))return dict.ready;
        const bool addBase=!dict.attempted;
        if(wantDetail)dict.detailAttempted=true;
        dict.attempted=true;
        const bool christmas=variant>=names.size();
        const std::string stem=christmas?HdPalm::christmasModels.at(variant-names.size()):"vgsn_nitree";
        const std::string filename=stem+".xtx";
        std::vector<uint8_t> bytes;std::string error;LeedsTextureArchive archive;
        if(!readAsset(platform==1,filename,bytes,christmas)||
            !archive.loadFromMemory(bytes,platform==1?LeedsPlatform::Psp:LeedsPlatform::Ps2,error,
                std::filesystem::u8path(filename).wstring()))return false;
        std::array<RgbaImage,4> images;
        std::map<std::string,size_t> companions;
        size_t baseSlot=0;
        for(size_t i=0;i<archive.textures().size();++i) {
            const auto name=lower(archive.textures()[i].name);
            const auto suffix=name.rfind('_');
            if(suffix!=std::string::npos) {
                const auto ending=name.substr(suffix);
                if(ending=="_n"||ending=="_normal"||ending=="_bump"||ending=="_height") {
                    companions.emplace(name,i);continue;
                }
            }
            int slot=surface(name);
            if(christmas) {
                if(name=="vgsn_rope")slot=3;
                else if(baseSlot<3)slot=int(baseSlot++);
                else return false;
            }
            if(slot<0)continue;
            if((addBase&&!dict.materialNames[slot].empty())||(!addBase&&dict.materialNames[slot]!=name)||
                !archive.decodeTexture(i,images[slot],error))return dict.ready;
            dict.materialNames[slot]=name;
        }
        if(dict.materialNames[3].empty())return false;
        for(size_t i=0;i<images.size();++i) {
            if(christmas&&dict.materialNames[i].empty())continue;
            const auto& im=images[i];
            if(im.width<=0||im.height<=0||im.rgba.size()!=size_t(im.width)*size_t(im.height)*4)return false;
        }
#ifdef __ANDROID__
        if(!program&&!prepareProgram())return false;
#endif
        GLint previous=0;glGetIntegerv(GL_TEXTURE_BINDING_2D,&previous);
        const auto upload=[](GLuint& id,const RgbaImage& im) {
            glGenTextures(1,&id);
            if(!id)return;
            glBindTexture(GL_TEXTURE_2D,id);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,im.width,im.height,0,GL_RGBA,GL_UNSIGNED_BYTE,im.rgba.data());
        };
        for(size_t i=0;i<images.size();++i) {
            if(dict.materialNames[i].empty())continue;
            auto& im=images[i];
            if(wantDetail&&i<dict.details.size()) {
                const auto companion=[&](const char* preferred,const char* alternate,RgbaImage& result)->const RgbaImage* {
                    auto it=companions.find(dict.materialNames[i]+preferred);
                    if(it==companions.end())it=companions.find(dict.materialNames[i]+alternate);
                    return it!=companions.end()&&archive.decodeTexture(it->second,result,error)?&result:nullptr;
                };
                RgbaImage normal,bump;
                const auto detail=SurfaceDetail(im,companion("_n","_normal",normal),companion("_height","_bump",bump));
                if(!detail.rgba.empty()) {
                    glGenTextures(1,&dict.details[i]);
                    if(dict.details[i]) {
                        glBindTexture(GL_TEXTURE_2D,dict.details[i]);
                        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
                        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
                        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_REPEAT);
                        UploadRgbaTexture(detail);
                        dict.texels[i]={1.f/float(detail.width),1.f/float(detail.height)};
                    }
                }
            }
            if(!addBase)continue;
            upload(dict.textures[i],im);
            const auto& material=dict.materialNames[i];
            const bool bark=material=="kbtree3_test"||material=="nxg_prop_tree_palm2_dm_l";
            if(i!=3&&!bark&&SnowTintVegetationPixels(im.rgba))
                upload(dict.winterTextures[i],im);
        }
        glBindTexture(GL_TEXTURE_2D,GLuint(previous));
        for(size_t i=0;i<dict.materialNames.size();++i)
            if(!dict.materialNames[i].empty()&&!dict.textures[i])return false;
        dict.ready=true;return true;
    }
    const Tree* loadTree(size_t variant,bool ultra) {
        auto& tree=trees.at(treeGeometryIndex(variant,ultra));
        if(!loadDictionary(variant,ultra))return nullptr;
        if(tree.attempted)return tree.bounds.valid?&tree:nullptr;
        tree.attempted=true;
        const bool christmas=variant>=names.size();
        const auto& dict=dictionary(variant);
        const std::string stem=christmas?HdPalm::christmasModels.at(variant-names.size()):
            std::string("vgsn_nitree_")+names[variant];
        const std::string name=stem+".mdl";
        std::vector<uint8_t> bytes;std::string error;CModelFile model;
        if(!readAsset(platform==1,name,bytes,christmas)||!model.loadFromMemory(bytes,std::filesystem::u8path(name).wstring(),error))return nullptr;
        const auto& points=model.previewPoints();
        const auto& uvs=model.previewTexcoords();
        const auto& lights=model.previewPrelights();
        const auto& materialNames=model.previewMaterialTextureNames();
        if(points.empty()||points.size()!=uvs.size())return nullptr;
        std::vector<int> slots;
        for(const auto& material:materialNames)slots.push_back(dict.slot(lower(material)));
        std::array<std::vector<uint32_t>,4> batches;
        for(const auto& face:model.previewTriangles()) {
            if(face.a>=points.size()||face.b>=points.size()||face.c>=points.size()||
                face.materialIndex>=slots.size()||slots[face.materialIndex]<0)return nullptr;
            auto& batch=batches[size_t(slots[face.materialIndex])];
            batch.insert(batch.end(),{face.a,face.b,face.c});
        }
        for(size_t i=0;i<batches.size();++i)
            if(!dict.materialNames[i].empty()&&batches[i].empty())return nullptr;
        tree.vertices.reserve(points.size());
        for(size_t i=0;i<points.size();++i) {
            const auto& p=points[i];const auto& uv=uvs[i];
            const auto color=i<lights.size()&&lights[i].valid?
                std::array<uint8_t,4>{lights[i].red,lights[i].green,lights[i].blue,255}:
                std::array<uint8_t,4>{255,255,255,255};
            tree.vertices.push_back({p.x,p.y,p.z,uv.u,uv.v,color});
        }
        if(christmas&&ultra)roundSeasonalTrunk(tree,batches,dict,stem);
        for(size_t i=0;i<batches.size();++i) {
            tree.ranges[i]=tree.indices.size();
            tree.indices.insert(tree.indices.end(),batches[i].begin(),batches[i].end());
        }
        tree.ranges.back()=tree.indices.size();
#if defined(_WIN32) && defined(REVCS_ENABLE_DIRECTX)
        if(VcsDx::active()) {
            std::vector<VcsDx::IndexedTextureVertex> input;
            input.reserve(tree.vertices.size());
            for(const auto& v:tree.vertices) {
                const auto& c=v.color;
                const uint32_t argb=0xff000000u|(uint32_t(c[0])<<16)|(uint32_t(c[1])<<8)|uint32_t(c[2]);
                input.push_back({v.x,v.y,v.z,argb,v.u,v.v});
            }
            tree.dxMesh=VcsDx::createIndexedTextureMesh(input,tree.indices);
            if(!tree.dxMesh)return nullptr;
        }
#elif !defined(_WIN32)
        GLint oldVertices=0,oldIndices=0;
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING,&oldVertices);glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING,&oldIndices);
        glGenBuffers(1,&tree.vertexBuffer);glGenBuffers(1,&tree.indexBuffer);
        if(!tree.vertexBuffer||!tree.indexBuffer)return nullptr;
        glBindBuffer(GL_ARRAY_BUFFER,tree.vertexBuffer);
        glBufferData(GL_ARRAY_BUFFER,tree.vertices.size()*sizeof(Vertex),tree.vertices.data(),GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,tree.indexBuffer);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER,tree.indices.size()*sizeof(uint32_t),tree.indices.data(),GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER,GLuint(oldVertices));glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,GLuint(oldIndices));
#endif
        tree.bounds=MeshBounds(tree.vertices);
        return tree.bounds.valid?&tree:nullptr;
    }
};

struct Frame {
    Resources& resources;
    const CDtzArchive& archive;
    const CViewFrustum& frustum;
    bool active,hd,neon,winter,ultra;
    std::set<const CNativeCollisionInstance*> submitted;
    std::array<std::vector<std::array<float,16>>,treeCount> matrices;

    Frame(Resources& assets,const CDtzArchive& game,const CViewFrustum& view,bool hdTrees,bool neonTrees=false,bool christmas=false,bool ultraVegetation=false)
        :resources(assets),archive(game),frustum(view),active((hdTrees||neonTrees)&&game.gameVariant()==eDtzGameVariant::Vcs),
            hd(hdTrees),neon(neonTrees),winter(christmas),ultra(ultraVegetation) {
        resources.update(game,active||((winter||ultraVegetation)&&game.gameVariant()==eDtzGameVariant::Vcs));
    }
    bool knownTree(int32_t modelId) const {
        return resources.originals.contains(modelId);
    }
    bool winterTree(int32_t modelId) const {
        return winter&&resources.originals.contains(modelId);
    }
    bool replace(const CWorldPlacement& placement,int32_t modelId) {
        if(!active)return false;
        const auto* inst=resources.originals.instance(archive,placement,modelId);
        if(!inst)return false;
        // # A second placement can point at the same tree. We only want to draw it once.
        if(submitted.count(inst))return true;
        const auto* original=resources.originals.find(int32_t(inst->modelId));
        if(!original)return false;
        size_t variant=0;
        const Tree* tree=nullptr;
        auto matrix=inst->matrix;
        if(neon&&original->christmasVariant>=0) {
            variant=names.size()+size_t(original->christmasVariant);
            tree=resources.loadTree(variant,ultra);
        }
        if(!tree) {
            if(!hd)return false;
            variant=HdPalm::variant(*inst);
            tree=resources.loadTree(variant,ultra);
            if(!tree)return false;
            const float height=float(tree->bounds.maximum[2]-tree->bounds.minimum[2]);
            const CVector root{0,0,float(tree->bounds.minimum[2])};
            matrix=HdPalm::fit(*original,inst->matrix,root,height);
        }
        submitted.insert(inst);
        if(frustum.visible(tree->bounds,matrix.data()))matrices[variant].push_back(matrix);
        return true;
    }
    size_t visibleCount() const {
        size_t count=0;
        for(const auto& group:matrices)count+=group.size();
        return count;
    }
    size_t triangleCount() const {
        size_t count=0;
        for(size_t i=0;i<matrices.size();++i) {
            const auto& tree=resources.trees[treeGeometryIndex(i,ultra)];
            count+=matrices[i].size()*((neon?tree.indices.size():tree.ranges[3])/3);
        }
        return count;
    }
    bool empty() const {
        return std::all_of(matrices.begin(),matrices.end(),[](const auto& batch){return batch.empty();});
    }
    void draw(const CSkyState& sky,int profile=-1,bool ultraHigh=false,
        const CAeroWorldMotion* motion=nullptr) {
        if(empty())return;
        GLbitfield state=GL_ENABLE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_TEXTURE_BIT|GL_DEPTH_BUFFER_BIT;
#ifndef __ANDROID__
        state|=GL_FOG_BIT;
#endif
        glPushAttrib(state);
        glPushClientAttrib(GL_CLIENT_VERTEX_ARRAY_BIT);
        bool directx=false;
#if defined(_WIN32) && defined(REVCS_ENABLE_DIRECTX)
        directx=VcsDx::active();
#endif
        const bool bufferFunctions=!directx&&resources.prepareMotionBuffers();
        GLint previousVertices=0,previousIndices=0;
        if(bufferFunctions) {
            glGetIntegerv(0x8894,&previousVertices);glGetIntegerv(0x8895,&previousIndices);
        }
#ifndef _WIN32
        GLint entryUnit=0;glGetIntegerv(0x84E0,&entryUnit);
        glActiveTexture(GL_TEXTURE0);
        glClientActiveTexture(GL_TEXTURE0);
#endif
        glDisable(GL_LIGHTING);glDisable(GL_CULL_FACE);glDisable(GL_BLEND);
        glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glEnable(GL_TEXTURE_2D);glEnable(GL_ALPHA_TEST);
        #ifdef REVCS_ENABLE_DIRECTX
        if(ultraHigh&&VcsDx::direct3D11())glAlphaFunc(GL_GEQUAL,32.f/255.f);
        else
#endif
            glAlphaFunc(GL_GREATER,.32f);
        glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
        const float red=std::clamp(sky.objectAmbient.r+.55f*sky.directional.r,.07f,1.f);
        const float green=std::clamp(sky.objectAmbient.g+.55f*sky.directional.g,.07f,1.f);
        const float blue=std::clamp(sky.objectAmbient.b+.55f*sky.directional.b,.07f,1.f);
        const std::array<float,3> top{sky.zenith.r,sky.zenith.g,sky.zenith.b};
        const std::array<float,3> horizon{sky.horizon.r,sky.horizon.g,sky.horizon.b};
        const auto fog=profile==3?PspFogColor(top,horizon):
            (profile==0||profile==2)?Ps2FogColor(top,horizon):std::array<float,3>{sky.fog.r,sky.fog.g,sky.fog.b};
        const float fogEnd=std::max(sky.worldFarClip,sky.worldFogStart+.01f);
        bool useGl=ultra;
#if defined(_WIN32) && defined(REVCS_ENABLE_DIRECTX)
        useGl=useGl&&!VcsDx::active();
#elif defined(__ANDROID__)
        useGl=true;
#endif
        useGl=useGl&&resources.prepareProgram();
        GLint previousProgram=0,previousUnit=0,previousDetail=0;
        std::array<float,16> camera{};
        glGetFloatv(GL_MODELVIEW_MATRIX,camera.data());
        const float worldPerEye=1.f/std::max(1.e-6f,std::hypot(camera[0],camera[1],camera[2]));
        const bool moon=sky.sunDirectionZ<0.f&&sky.moonDirectionZ>0.f;
        const std::array<float,3> direction=moon?std::array<float,3>{sky.moonDirectionX,sky.moonDirectionY,sky.moonDirectionZ}:
            std::array<float,3>{sky.sunDirectionX,sky.sunDirectionY,sky.sunDirectionZ};
        std::array<float,3> lightEye{};
        for(size_t j=0;j<3;++j)lightEye[j]=camera[j]*direction[0]+camera[4+j]*direction[1]+camera[8+j]*direction[2];
        const float length=std::max(1.e-6f,std::hypot(lightEye[0],lightEye[1],lightEye[2]));
        for(float& c:lightEye)c/=length;
        const auto radiance=moon?sky.moon:sky.directional;
        const float strength=std::clamp(std::max({radiance.r,radiance.g,radiance.b})*
            (moon?.40f:1.4f)*std::clamp(direction[2]*5.f,0.f,1.f),0.f,1.15f);
        if(useGl) {
            glGetIntegerv(0x8B8D,&previousProgram);glGetIntegerv(0x84E0,&previousUnit);
            resources.gl.activeTexture(0x84C1);glGetIntegerv(GL_TEXTURE_BINDING_2D,&previousDetail);
            resources.gl.activeTexture(0x84C0);resources.gl.useProgram(resources.program);
            resources.gl.uniform3(resources.fogRangeLocation,sky.worldFogStart,fogEnd,0.f);
            resources.gl.uniform3(resources.fogColorLocation,fog[0],fog[1],fog[2]);
            resources.gl.uniform3(resources.sunLocation,lightEye[0],lightEye[1],lightEye[2]);
        }
#ifdef __ANDROID__
        GLint previousVao=0;glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&previousVao);
        glBindVertexArray(resources.vao);
        std::array<float,16> projection{};
        glGetFloatv(GL_PROJECTION_MATRIX,projection.data());
        glUniformMatrix4fv(resources.projectionLocation,1,GL_FALSE,projection.data());
#else
        const GLfloat fogColor[4]={fog[0],fog[1],fog[2],1.f};
        glEnable(GL_FOG);glFogi(GL_FOG_MODE,GL_LINEAR);
        glFogf(GL_FOG_START,sky.worldFogStart);glFogf(GL_FOG_END,fogEnd);glFogfv(GL_FOG_COLOR,fogColor);
        glEnableClientState(GL_VERTEX_ARRAY);glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_NORMAL_ARRAY);
#endif
        std::vector<Vertex> movingVertices;
        CAeroWorldMotion vegetationMotion;
        const bool animate=ultraHigh&&motion&&motion->enabled;
        if(animate) {vegetationMotion=*motion;vegetationMotion.heatStrength=0.f;}
        for(size_t v=0;v<matrices.size();++v) {
            if(matrices[v].empty())continue;
            const auto& tree=resources.trees[treeGeometryIndex(v,ultra)];
            const std::array<float,6> bounds{float(tree.bounds.minimum[0]),float(tree.bounds.minimum[1]),
                float(tree.bounds.minimum[2]),float(tree.bounds.maximum[0]),float(tree.bounds.maximum[1]),
                float(tree.bounds.maximum[2])};
            for(const auto& matrix:matrices[v]) {
#ifdef REVCS_ENABLE_DIRECTX
                if(ultraHigh&&VcsDx::direct3D11()) {
                    float distanceSquared=0.f;
                    for(int j=0;j<3;++j) {
                        float eye=camera[j]*matrix[12]+camera[4+j]*matrix[13]+camera[8+j]*matrix[14]+camera[12+j];
                        distanceSquared+=eye*eye;
                    }
                    glAlphaFunc(GL_GEQUAL,CanopyReference(distanceSquared*worldPerEye*worldPerEye)/255.f);
                }
#endif
                CAeroWorldMotionPlan motionPlan;
                if(animate) {
                    size_t seed=v+1;
                    for(unsigned axis=0;axis<3;++axis) {
                        uint32_t bits=0;std::memcpy(&bits,&matrix[12+axis],sizeof(bits));
                        seed=(seed^bits)*size_t(16777619);
                    }
                    motionPlan=PlanAeroWorldMotion(vegetationMotion,bounds,true,matrix.data(),seed);
                }
                const std::vector<Vertex>* vertices=&tree.vertices;
                if(motionPlan.enabled) {
                    movingVertices.clear();movingVertices.reserve(tree.vertices.size());
                    for(const auto& vertex:tree.vertices)
                        movingVertices.push_back(AeroWorldMotionVertex(motionPlan,vertex));
                    vertices=&movingVertices;
                }
                bool streamed=false;
                if(motionPlan.enabled&&!directx)streamed=resources.streamMotionVertices(*vertices);
#ifndef _WIN32
                if(!streamed)glBindBuffer(GL_ARRAY_BUFFER,tree.vertexBuffer);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER,tree.indexBuffer);
                const auto pointer=[](size_t offset){return reinterpret_cast<const void*>(offset);};
#else
                if(bufferFunctions) {
                    if(!streamed)resources.bindMotionBuffer(0x8892,0);
                    resources.bindMotionBuffer(0x8893,0);
                }
                const auto pointer=[&](size_t offset)->const void* {
                    return streamed?reinterpret_cast<const void*>(offset):
                        reinterpret_cast<const uint8_t*>(vertices->data())+offset;
                };
#endif
#ifdef __ANDROID__
                glEnableVertexAttribArray(0);glEnableVertexAttribArray(1);glEnableVertexAttribArray(2);
                glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,sizeof(Vertex),pointer(offsetof(Vertex,x)));
                glVertexAttribPointer(1,2,GL_FLOAT,GL_FALSE,sizeof(Vertex),pointer(offsetof(Vertex,u)));
                glVertexAttribPointer(2,4,GL_UNSIGNED_BYTE,GL_TRUE,sizeof(Vertex),pointer(offsetof(Vertex,color)));
#else
                glVertexPointer(3,GL_FLOAT,sizeof(Vertex),pointer(offsetof(Vertex,x)));
                glTexCoordPointer(2,GL_FLOAT,sizeof(Vertex),pointer(offsetof(Vertex,u)));
                glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(Vertex),pointer(offsetof(Vertex,color)));
#endif
                glPushMatrix();glMultMatrixf(matrix.data());
#ifdef __ANDROID__
                std::array<float,16> view{};
                glGetFloatv(GL_MODELVIEW_MATRIX,view.data());glUniformMatrix4fv(resources.modelViewLocation,1,GL_FALSE,view.data());
#endif
                for(size_t m=0;m<surfaces.size();++m) {
                    const bool rope=m==3;
                    if((rope&&!neon)||tree.ranges[m]==tree.ranges[m+1])continue;
                    const auto& dict=resources.dictionary(v);
                    const GLuint detail=ultra&&!rope?dict.details[m]:0;
                    const float pomDepth=ultraHigh&&detail&&TrunkMaterial("veg_palm",dict.materialNames[m])?.015f:0.f;
                    if(useGl) {
                        resources.gl.uniform3(resources.pomLocation,pomDepth,worldPerEye,0.f);
                        resources.gl.activeTexture(0x84C1);glBindTexture(GL_TEXTURE_2D,detail);
                        resources.gl.activeTexture(0x84C0);
                        const auto texel=detail?dict.texels[m]:std::array<float,2>{};
                        resources.gl.uniform3(resources.detailLocation,texel[0],texel[1],detail?strength:0.f);
                    }
#if defined(_WIN32) && defined(REVCS_ENABLE_DIRECTX)
                    if(VcsDx::direct3D11()) {
                        VcsDx::worldCutout11(ultraHigh&&!rope);
                        VcsDx::aeroPalmDetail11(detail,lightEye[0],lightEye[1],lightEye[2],detail?strength:0.f,pomDepth);
                    }
#endif
                    glBindTexture(GL_TEXTURE_2D,winter&&dict.winterTextures[m]?dict.winterTextures[m]:dict.textures[m]);
#ifdef __ANDROID__
                    glUniform4f(resources.lightLocation,red,green,blue,rope?1.f:0.f);
#else
                    if(rope)glEnableClientState(GL_COLOR_ARRAY);
                    else {glDisableClientState(GL_COLOR_ARRAY);glColor4f(red,green,blue,1);}
#endif
                    const auto count=GLsizei(tree.ranges[m+1]-tree.ranges[m]);
#ifdef __ANDROID__
                    glDrawRangeElements(GL_TRIANGLES,0,GLuint(tree.vertices.size()-1),count,GL_UNSIGNED_INT,
                        reinterpret_cast<const void*>(tree.ranges[m]*sizeof(uint32_t)));
#elif defined(_WIN32)
#ifdef REVCS_ENABLE_DIRECTX
                    if(tree.dxMesh&&!motionPlan.enabled)
                        VcsDx::drawIndexedTextureMesh(*tree.dxMesh,unsigned(tree.ranges[m]),unsigned(count),rope);
                    else
#endif
                    glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_INT,tree.indices.data()+tree.ranges[m]);
#else
                    glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_INT,reinterpret_cast<const void*>(tree.ranges[m]*sizeof(uint32_t)));
#endif
                }
                glPopMatrix();
            }
        }
#if defined(_WIN32) && defined(REVCS_ENABLE_DIRECTX)
        if(VcsDx::direct3D11())VcsDx::aeroPalmDetail11(0,0.f,0.f,1.f,0.f,0.f);
#elif defined(__ANDROID__)
        glBindVertexArray(GLuint(previousVao));
#endif
        if(useGl) {
            resources.gl.activeTexture(0x84C1);glBindTexture(GL_TEXTURE_2D,GLuint(previousDetail));
            resources.gl.activeTexture(GLenum(previousUnit));resources.gl.useProgram(GLuint(previousProgram));
        }
        if(bufferFunctions) {
            resources.bindMotionBuffer(0x8892,GLuint(previousVertices));
            resources.bindMotionBuffer(0x8893,GLuint(previousIndices));
        }
        glPopClientAttrib();glPopAttrib();
#ifndef _WIN32
        glActiveTexture(GLenum(entryUnit));
#endif
    }
};
}
