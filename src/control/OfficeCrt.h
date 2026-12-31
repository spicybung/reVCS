// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "CutsceneDetails.h"

struct COfficeCrt {
    CModelFile model;
    std::vector<RgbaImage> images;
    std::vector<std::string> names{"baxter_glass","chromeenv"};
    std::vector<uint32_t> colors{0xffffffffu};
    float x=-1609.0279f,y=-126.0992f,z=15.5001f;
    bool ready=false;

    explicit COfficeCrt(const std::filesystem::path& assets) {
        LeedsTextureArchive env;
        std::string error;
        if(!env.loadFromFile((assets/L"hd_cutscenes"/L"office"/L"chromeenv.xtx").wstring(),
                              LeedsPlatform::Ps2,error))return;
        images.resize(2);
        for(size_t i=0;i<env.textures().size();++i) {
            if(ActorTextureName(env.textures()[i].name)=="chromeenv"&&
               env.decodeTexture(i,images[1],error))break;
        }
        if(images[1].rgba.empty())return;
        auto& raster=images[0];
        raster.width=raster.height=256;
        raster.rgba.resize(256*256*4);
        for(int j=0;j<256;++j)for(int i=0;i<256;++i) {
            const float u=(i-127.5f)/128,v=(j-127.5f)/128;
            const float light=std::max(0.f,1.f-.52f*(u*u+v*v)-.36f*v);
            auto* pixel=&raster.rgba[(j*256+i)*4];
            pixel[0]=uint8_t(6+10*light);pixel[1]=uint8_t(11+23*light);
            pixel[2]=uint8_t(10+18*light);pixel[3]=255;
        }
        std::vector<CModelPoint> points;
        std::vector<CModelTriangle> faces;
        std::vector<CModelTexcoord> uv;
        constexpr int cols=40,rows=36;
        constexpr float radius=.61f;
        for(int j=0;j<=rows;++j)for(int i=0;i<=cols;++i) {
            const float u=float(i)/cols,v=float(j)/rows;
            const float t=(v-.5f)*.219f;
            const float round=std::max(0.f,std::abs(t)-.086f);
            const float s=(2*u-1)*(.0845f+std::sqrt(std::max(0.f,.0235f*.0235f-round*round)));
            const float depth=std::sqrt(radius*radius-s*s-t*t);
            const float bow=depth-radius+.026f;
            const float outward=.9962f*bow-.0872f*t;
            const float normal=.9962f*depth-.0872f*t;
            CModelPoint p;
            p.x=.65f*s-.759934f*outward;
            p.y=-.759934f*s-.65f*outward;
            p.z=.9962f*t+.0872f*bow;
            p.nx=(.65f*s-.759934f*normal)/radius;
            p.ny=(-.759934f*s-.65f*normal)/radius;
            p.nz=(.9962f*t+.0872f*depth)/radius;
            p.hasNormal=p.hasEnvironmentNormal=true;
            p.ps2Nx=p.nx;p.ps2Ny=p.ny;p.ps2Nz=p.nz;p.hasPs2Normal=true;
            points.push_back(p);
            uv.push_back({u,1-v});
            if(i&&j) {
                const auto k=uint32_t(points.size()-1);
                faces.push_back({k-cols-2,k-cols-1,k,0});
                faces.push_back({k-cols-2,k,k-1,0});
            }
        }
        model=CModelFile::fromStaticMesh(std::move(points),std::move(faces),std::move(uv),{}, {names[0]});
        ready=model.setPreviewMaterialEnvironment(0,names[1],.27f);
    }
};
