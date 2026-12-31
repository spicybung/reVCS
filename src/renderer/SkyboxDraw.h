// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

unsigned UploadSkybox(const char* filename,float exposure) {
    const std::filesystem::path relative=std::filesystem::path("skybox")/filename;
    std::vector<std::filesystem::path> candidates;
    if(char* base=SDL_GetBasePath()) {
        candidates.push_back(std::filesystem::u8path(base)/"assets"/relative);
        SDL_free(base);
    }
    candidates.push_back(std::filesystem::path("assets")/relative);
#ifdef __ANDROID__
    candidates.push_back(relative);
#endif
    std::vector<uint8_t> bytes;
    for(const auto& path:candidates) {
        SDL_RWops* file=SDL_RWFromFile(path.u8string().c_str(),"rb");
        if(!file)continue;
        const Sint64 size=SDL_RWsize(file);
        if(size>0 && size<=64*1024*1024) {
            bytes.resize(size_t(size));
            if(SDL_RWread(file,bytes.data(),1,bytes.size())!=bytes.size())bytes.clear();
        }
        SDL_RWclose(file);
        if(!bytes.empty())break;
    }
    CSkyboxRaster image;
    if(!DecodeSkyboxRaster(bytes,exposure,image))return 0;
    GLint limit=0;glGetIntegerv(GL_MAX_TEXTURE_SIZE,&limit);
    if(limit<=0)return 0;
    while(image.width>unsigned(limit))ReduceSkyboxRaster(image);
    GLuint texture=0;glGenTextures(1,&texture);glBindTexture(GL_TEXTURE_2D,texture);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,0x812Fu);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    unsigned lastLevel=0;
    for(unsigned span=std::max(image.width,image.height);span>1;span>>=1)++lastLevel;
    glTexParameteri(GL_TEXTURE_2D,0x813Du,int(lastLevel)); // GL_TEXTURE_MAX_LEVEL
    GLint unpackAlignment=4,unpackRowLength=0;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&unpackAlignment);glGetIntegerv(GL_UNPACK_ROW_LENGTH,&unpackRowLength);
    glPixelStorei(GL_UNPACK_ALIGNMENT,4);glPixelStorei(GL_UNPACK_ROW_LENGTH,0);
    for(int level=0;;++level) {
        glTexImage2D(GL_TEXTURE_2D,level,GL_RGBA,int(image.width),int(image.height),0,
            GL_RGBA,GL_UNSIGNED_BYTE,image.rgba.data());
        if(image.width==1 && image.height==1)break;
        ReduceSkyboxRaster(image);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT,unpackAlignment);glPixelStorei(GL_UNPACK_ROW_LENGTH,unpackRowLength);
    return texture;
}

bool VcsDrawSkybox(std::array<uint32_t,2>& textures,std::array<bool,2>& attempted,
    const CSkyState& sky,float radius) {
    const float night=1.f-smoothStep(-.15f,.16f,sky.sunDirectionZ);
    const float weather=1.f-.80f*std::clamp(sky.rainIntensity,0.f,1.f);
    const std::array<float,2> opacity{(1.f-night)*(.58f+.24f*sky.cloudOpacity),night*.94f*weather};
    constexpr std::array<const char*,2> files{"kloofendal_overcast_puresky_4k.hdr","moonless_golf_4k.hdr"};
    constexpr std::array<float,2> exposures{1.f,.40f};
    bool photoStars=false;
    for(unsigned layer=0;layer<2;++layer) {
        if(opacity[layer]<.002f)continue;
        if(textures[layer] && !glIsTexture(textures[layer])){textures[layer]=0;attempted[layer]=false;}
        if(!textures[layer] && !attempted[layer]){attempted[layer]=true;textures[layer]=UploadSkybox(files[layer],exposures[layer]);}
        if(!textures[layer])continue;
        glEnable(GL_TEXTURE_2D);glBindTexture(GL_TEXTURE_2D,textures[layer]);glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
        const auto vertex=[&](unsigned longitude,unsigned latitude) {
            constexpr unsigned columns=64,rows=24;
            const float u=float(longitude)/columns,elevation=float(latitude)/rows*(Pi*.5f),azimuth=u*2.f*Pi;
            const float directionZ=std::sin(elevation);
            // # Fade out the photographed horizon and ground before the game skyline.
            const float edge=layer?smoothStep(.28f,.47f,directionZ):smoothStep(.015f,.20f,directionZ);
            const auto tint=mixColor(sky.horizon,sky.zenith,directionZ);
            glColor4f(layer?.80f:.48f+.52f*tint.r,layer?.86f:.48f+.52f*tint.g,
                layer?1.f:.48f+.52f*tint.b,edge*opacity[layer]);
            glTexCoord2f(u,1.f-float(latitude)/rows);
            const float r=radius*std::cos(elevation);
            glVertex3f(r*std::cos(azimuth),r*std::sin(azimuth),radius*directionZ);
        };
        for(unsigned row=0;row<24;++row) {
            glBegin(GL_TRIANGLE_STRIP);
            for(unsigned col=0;col<=64;++col){vertex(col,row);vertex(col,row+1);}
            glEnd();
        }
        if(layer==1)photoStars=true;
    }
    glDisable(GL_TEXTURE_2D);
    return photoStars;
}
