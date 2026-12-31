// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "SurfaceNormal.h"
#include "TextureUpload.h"
#include <type_traits>
#include <unordered_map>

class CSurfaceNormalGl {
    struct Material {
        const uint8_t* diffuse=nullptr;
        const uint8_t* normal=nullptr;
        const uint8_t* bump=nullptr;
        const CDirectTextureResource* dictionary=nullptr;
        size_t dictionaryLength=0;
        bool glass=false;
        GLuint texture=0;
    };
    std::unordered_map<GLuint,Material> materials;
public:
    void releaseMaterial(GLuint diffuseTexture) {
        const auto found=materials.find(diffuseTexture);
        if(found==materials.end())return;
        if(found->second.texture)glDeleteTextures(1,&found->second.texture);
        materials.erase(found);
    }
    void release() {
        for(auto& entry:materials)if(entry.second.texture)glDeleteTextures(1,&entry.second.texture);
        materials.clear();
    }
    template<class Image>
    GLuint bind(GLuint diffuseTexture,const Image& diffuse,const std::vector<CDirectTextureResource>* dictionary=nullptr,
            const Image* normal=nullptr,const Image* bump=nullptr,bool glass=false) {
        if(!diffuseTexture||diffuse.width<=0||diffuse.height<=0||
            diffuse.rgba.size()!=size_t(diffuse.width)*diffuse.height*4u)return 0;
        auto& material=materials[diffuseTexture];
        const auto* normalPixels=normal?normal->rgba.data():nullptr;
        const auto* bumpPixels=bump?bump->rgba.data():nullptr;
        const auto* members=dictionary?dictionary->data():nullptr;
        const auto memberCount=dictionary?dictionary->size():0;
        if(material.texture&&material.glass==glass&&material.diffuse==diffuse.rgba.data()&&material.normal==normalPixels&&
            material.bump==bumpPixels&&material.dictionary==members&&material.dictionaryLength==memberCount)
            return material.texture;
        material.glass=glass;
        material.diffuse=diffuse.rgba.data();
        material.normal=normalPixels;material.bump=bumpPixels;
        material.dictionary=members;material.dictionaryLength=memberCount;
        if(!material.texture)glGenTextures(1,&material.texture);
        if(!material.texture)return 0;
        glBindTexture(GL_TEXTURE_2D,material.texture);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,diffuse.pspRaster&&diffuse.pspClampU?TextureClampToEdge:GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,diffuse.pspRaster&&diffuse.pspClampV?TextureClampToEdge:GL_REPEAT);
        if constexpr(std::is_same_v<Image,CDirectTextureResource>) {
            if(dictionary){
                normal=WorldAuthoredNormal(diffuse,*dictionary);
                bump=WorldAuthoredHeight(diffuse,*dictionary);
            }
        }
        const auto detail=SurfaceDetail(diffuse,normal,bump,glass);
        if(detail.rgba.empty()){glDeleteTextures(1,&material.texture);material.texture=0;return 0;}
        UploadRgbaTexture(detail);
        return material.texture;
    }
};
