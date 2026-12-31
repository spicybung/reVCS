// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#include "HDWorldTextures.h"
#include "HDBc7.h"
#include <SDL.h>
#include <zlib.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <sstream>

namespace {
constexpr size_t maxFile=20u<<20;
uint32_t word(const uint8_t* p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
uint8_t paeth(int left,int above,int corner) {
    const int p=left+above-corner,a=std::abs(p-left),b=std::abs(p-above),c=std::abs(p-corner);
    return uint8_t(a<=b&&a<=c?left:b<=c?above:corner);
}
// Staged artwork is losslessly normalized to PNG RGBA8. Indexed and grayscale
// source rasters retain their decoded RGBA, including the palette's alpha.
bool decodePng(const std::vector<uint8_t>& bytes,RgbaImage& out) {
    static constexpr uint8_t signature[]={137,80,78,71,13,10,26,10};
    if(bytes.size()<45||std::memcmp(bytes.data(),signature,8))return false;
    std::vector<uint8_t> compressed;uint32_t w=0,h=0;bool ended=false;
    for(size_t offset=8;offset+12<=bytes.size();) {
        const auto* block=bytes.data()+offset;
        const size_t length=word(block);
        if(length>bytes.size()-offset-12||crc32(0,block+4,uInt(length+4))!=word(block+8+length))return false;
        const auto* data=block+8;
        if(!std::memcmp(block+4,"IHDR",4)) {
            if(offset!=8||length!=13||data[8]!=8||data[9]!=6||data[10]||data[11]||data[12])return false;
            w=word(data);h=word(data+4);
            if(!w||!h||w>4096||h>4096||uint64_t(w)*h>4194304)return false;
        }else if(!std::memcmp(block+4,"IDAT",4)){
            if(!w||!h)return false;
            compressed.insert(compressed.end(),data,data+length);
        }else if(!std::memcmp(block+4,"IEND",4)){ended=length==0;break;}
        else if((block[4]&0x20)==0)return false;
        offset+=length+12;
    }
    if(!ended||compressed.empty())return false;
    const size_t stride=size_t(w)*4;
    std::vector<uint8_t> rows(size_t(h)*(stride+1)),pixels(stride*h);uLongf count=rows.size();
    if(uncompress(rows.data(),&count,compressed.data(),compressed.size())!=Z_OK||count!=rows.size())return false;
    for(size_t y=0;y<h;++y) {
        const size_t src=y*(stride+1),dst=y*stride;const unsigned filter=rows[src];
        if(filter>4)return false;
        for(size_t i=0;i<stride;++i) {
            const uint8_t left=i>=4?pixels[dst+i-4]:0,up=y?pixels[dst+i-stride]:0,
                corner=y&&i>=4?pixels[dst+i-stride-4]:0;
            const unsigned prediction=filter==1?left:filter==2?up:filter==3?(unsigned(left)+up)/2:
                filter==4?paeth(left,up,corner):0;
            pixels[dst+i]=uint8_t(unsigned(rows[src+i+1])+prediction);
        }
    }
    out.width=int(w);out.height=int(h);out.rgba=std::move(pixels);return true;
}
bool safeRelative(const std::string& name) {
    if(name.empty()||name.find_first_of("\\:")!=name.npos)return false;
    const std::filesystem::path path(name);
    if(path.is_absolute()||path.has_root_name())return false;
    for(const auto& part:path)if(part=="."||part=="..")return false;
    return path.extension()==".png";
}
std::vector<uint8_t> readFile(const std::filesystem::path& path,size_t limit) {
    const auto name=path.u8string();
    std::unique_ptr<SDL_RWops,decltype(&SDL_RWclose)> file(SDL_RWFromFile(name.c_str(),"rb"),SDL_RWclose);
    if(!file)return {};
    const auto length=SDL_RWsize(file.get());
    if(length<=0||uint64_t(length)>limit)return {};
    std::vector<uint8_t> out(static_cast<size_t>(length));
    return SDL_RWread(file.get(),out.data(),1,out.size())==out.size()?std::move(out):std::vector<uint8_t>{};
}

RgbaMipLevel reduce(const uint8_t* rgba,const uint8_t* alpha,int width,int height) {
    RgbaMipLevel mip;mip.width=std::max(1,width/2);mip.height=std::max(1,height/2);
    const size_t size=size_t(mip.width)*mip.height;
    mip.rgba.resize(size*4);if(alpha)mip.ps2Alpha.resize(size);
    for(int y=0;y<mip.height;++y)for(int x=0;x<mip.width;++x) {
        unsigned weighted[3]={},plain[3]={},a=0,gs=0,samples=0;
        const size_t output=size_t(y)*mip.width+x;
        for(int sy=y*height/mip.height;sy<(y+1)*height/mip.height;++sy)
            for(int sx=x*width/mip.width;sx<(x+1)*width/mip.width;++sx) {
                const auto index=size_t(sy)*width+sx;const auto* pixel=rgba+index*4;
                for(int k=0;k<3;++k){weighted[k]+=unsigned(pixel[k])*pixel[3];plain[k]+=pixel[k];}
                a+=pixel[3];if(alpha)gs+=alpha[index];++samples;
            }
        for(int k=0;k<3;++k)mip.rgba[output*4+k]=uint8_t(a?(weighted[k]+a/2)/a:(plain[k]+samples/2)/samples);
        mip.rgba[output*4+3]=uint8_t((a+samples/2)/samples);
        if(alpha)mip.ps2Alpha[output]=uint8_t((gs+samples/2)/samples);
    }
    return mip;
}
std::unique_ptr<CDirectTextureResource> makeVariant(const CDirectTextureResource& native,
    RgbaImage&& image,bool psp) {
    const size_t nativePixels=size_t(native.width)*native.height;
    if(image.width<=0||image.height<=0||native.rgba.size()!=nativePixels*4)return {};
    bool nativeOpaque=true,artOpaque=true;
    for(size_t i=3;i<native.rgba.size();i+=4)nativeOpaque&=native.rgba[i]==255;
    for(size_t i=3;i<image.rgba.size();i+=4)artOpaque&=image.rgba[i]==255;
    auto result=std::make_unique<CDirectTextureResource>(native);
    result->width=image.width;result->height=image.height;result->bpp=32;result->ps2FiveBitColor=false;
    std::vector<uint8_t> rgba=std::move(image.rgba),gs;
    if(!psp)gs.resize(size_t(image.width)*image.height);
    for(int y=0;y<image.height;++y)for(int x=0;x<image.width;++x){
        const size_t old=size_t(y*native.height/image.height)*native.width+x*native.width/image.width;
        const size_t index=size_t(y)*image.width+x;
        auto& opacity=rgba[index*4+3];
        if(nativeOpaque)opacity=255;
        else if(artOpaque)opacity=native.rgba[old*4+3];
        if(!psp){
            unsigned full=128;
            if(native.ps2Alpha.size()==nativePixels)full=std::max<unsigned>(full,native.ps2Alpha[old]);
            gs[index]=uint8_t((unsigned(opacity)*full+127)/255);
        }
    }
    result->rgba=std::move(rgba);result->ps2Alpha=std::move(gs);
    const auto& chosen=std::as_const(*result);
    const uint8_t* pixels=chosen.rgba.data();const uint8_t* alpha=psp?nullptr:chosen.ps2Alpha.data();
    std::vector<RgbaMipLevel> mips;int w=image.width,h=image.height;
    while(w>1||h>1) {
        mips.push_back(reduce(pixels,alpha,w,h));
        const auto& mip=mips.back();pixels=mip.rgba.data();alpha=psp?nullptr:mip.ps2Alpha.data();w=mip.width;h=mip.height;
    }
    result->mipLevels=std::move(mips);result->storageBytes=uint32_t(DirectTextureDecodedBytes(*result));
    return result;
}
}

uint64_t HdNativeImageIdentity(const uint8_t* rgba,size_t count) {
    uint64_t digest=14695981039346656037ull;
    for(size_t i=0;i<count;++i)digest=(digest^rgba[i])*1099511628211ull;
    return digest;
}
CHdWorldTextures::CHdWorldTextures(std::filesystem::path root):directory(std::move(root)) {}
std::vector<uint8_t> CHdWorldTextures::readAsset(const std::string& name,size_t limit) const {
    if(!directory.empty())return readFile(directory/name,limit);
    const auto relative=std::filesystem::path("vcs")/"hd_world"/name;
    if(char* base=SDL_GetBasePath()){
        auto bytes=readFile(std::filesystem::u8path(base)/"assets"/relative,limit);SDL_free(base);if(!bytes.empty())return bytes;
    }
    auto bytes=readFile(std::filesystem::path("assets")/relative,limit);
#ifdef __ANDROID__
    if(bytes.empty())bytes=readFile(relative,limit);
#endif
    return bytes;
}
void CHdWorldTextures::loadPack() {
    constexpr const char* filename="HDTXTURS4VCS.pak";
    const auto open=[](const std::filesystem::path& path) {
        return std::shared_ptr<SDL_RWops>(SDL_RWFromFile(path.u8string().c_str(),"rb"),
            [](SDL_RWops* file){if(file)SDL_RWclose(file);});
    };
    const auto find=[&](const std::filesystem::path& root) {
        auto file=open(root/filename);
        return file?file:open(root/"assets"/"vcs"/"hd_world"/filename);
    };
    std::shared_ptr<SDL_RWops> file;
    if(!directory.empty())file=open(directory/filename);
    else {
        if(char* base=SDL_GetBasePath()) {
            file=find(std::filesystem::u8path(base));
            SDL_free(base);
        }
        if(!file)file=find({});
#ifdef __ANDROID__
        if(!file)file=open(std::filesystem::path("vcs")/"hd_world"/filename);
#endif
    }
    if(!file)return;
    const auto u16=[](const uint8_t* p){return unsigned(p[0])|(unsigned(p[1])<<8);};
    const auto u32=[&](const uint8_t* p){return uint32_t(u16(p))|(uint32_t(u16(p+2))<<16);};
    const auto size=SDL_RWsize(file.get());
    uint8_t header[16];
    if(size<16||SDL_RWread(file.get(),header,1,sizeof(header))!=sizeof(header)||
        std::memcmp(header,"SLHDVCS1",8))return;
    const auto count=u32(header+8);
    if(!count||count>65536||size<16+32*count)return;
    std::vector<uint8_t> index(32*count);
    if(SDL_RWread(file.get(),index.data(),1,index.size())!=index.size()||
        crc32(0,index.data(),uInt(index.size()))!=u32(header+12))return;
    for(size_t pos=0;pos<index.size();pos+=32) {
        const uint8_t* p=index.data()+pos;
        const uint64_t digest=u32(p)|(uint64_t(u32(p+4))<<32);
        const unsigned w=u16(p+8),h=u16(p+10),platform=u32(p+16);
        const PackedTexture texture{u16(p+12),u16(p+14),u32(p+20),u32(p+24),u32(p+28)};
        if(platform>1||!w||!h||w>4096||h>4096||texture.width<4||texture.height<4||
            texture.width>4096||texture.height>4096||texture.width*texture.height>4194304||
            texture.offset<16+index.size()||!texture.size||texture.size>compressBound(texture.bytes())||
            uint64_t(texture.offset)+texture.size>uint64_t(size))continue;
        const bool psp=platform==1;
        const auto entry=packed.emplace(Identity{psp,w,h,digest},texture);
        if(!entry.second)entry.first->second.size=0;
        shapes.emplace(psp,w,h);
    }
    if(!packed.empty())packFile=std::move(file);
}

bool CHdWorldTextures::loadArtwork(const Identity& identity,RgbaImage& image,std::string* name) const {
    const auto loose=replacements.find(identity);
    if(loose!=replacements.end()&&!loose->second.empty()&&
        decodePng(readAsset(loose->second,maxFile),image)) {
        if(name)*name=std::filesystem::path(loose->second).stem().string();
        return true;
    }
    const auto hit=packed.find(identity);
    if(hit==packed.end()||!hit->second.size||!packFile)return false;
    const auto& record=hit->second;
    if(SDL_RWseek(packFile.get(),record.offset,RW_SEEK_SET)!=record.offset)return false;
    std::vector<uint8_t> compressed(record.size),blocks(record.bytes());
    if(SDL_RWread(packFile.get(),compressed.data(),1,compressed.size())!=compressed.size())return false;
    uLongf size=uLongf(blocks.size());
    if(uncompress(blocks.data(),&size,compressed.data(),uLong(compressed.size()))!=Z_OK||
        size!=blocks.size()||crc32(0,blocks.data(),uInt(size))!=record.crc||
        !DecodeHdBc7(blocks.data(),blocks.size(),record.width,record.height,image.rgba))return false;
    image.width=int(record.width);
    image.height=int(record.height);
    // The PS2 pack uses GS alpha. Suppress BC7 quantization at the two coverage endpoints.
    for(size_t i=3;i<image.rgba.size();i+=4) {
        auto& a=image.rgba[i];
        a=a<=1?0:a>=127?255:uint8_t((unsigned(a)*255+64)/128);
    }
    return true;
}

void CHdWorldTextures::loadIndex() {
    loaded=true;
    loadPack();
    const auto bytes=readAsset("index.tsv",256u<<10);
    std::istringstream input(std::string(bytes.begin(),bytes.end()));
    std::string line;
    while(std::getline(input,line)) {
        if(line.empty()||line[0]=='#')continue;
        std::istringstream fields(line);std::string platform,path;int w=0,h=0;uint64_t image=0;
        if(!(fields>>platform>>w>>h>>std::hex>>image>>path)||(platform!="psp"&&platform!="ps2")||
            w<=0||h<=0||!safeRelative(path))continue;
        const bool psp=platform=="psp";shapes.emplace(psp,w,h);
        auto inserted=replacements.emplace(Identity{psp,w,h,image},path);
        if(!inserted.second&&inserted.first->second!=path)inserted.first->second.clear();
    }
}
void CHdWorldTextures::clearBindings() {
    bindings.clear();
    clearPropBindings();
    uniqueImages.clear();
}
const CDirectTextureResource* CHdWorldTextures::select(const CDirectTextureResource* native,
    bool vcs,bool psp,bool enabled) {
    if(!enabled||!native||native->rgba.empty())return native;
    if(!loaded)loadIndex();
    if(!shapes.count({psp,native->width,native->height}))return native;
    auto& binding=bindings[native];const auto owner=native->rgba.owner();
    if(binding.psp!=psp||binding.nativePixels.expired()||binding.nativePixels.owner_before(owner)||owner.owner_before(binding.nativePixels)){
        binding.nativePixels=owner;binding.psp=psp;binding.selected.reset();
        const auto id=HdNativeImageIdentity(native->rgba.data(),native->rgba.size());
        const Identity identity{psp,native->width,native->height,id};
        const auto hit=replacements.find(identity);
        if((hit!=replacements.end()&&!hit->second.empty())||packed.count(identity)) {
            const uint64_t gs=psp?0:HdNativeImageIdentity(native->ps2Alpha.data(),native->ps2Alpha.size());
            auto pooled=uniqueImages.emplace(std::make_pair(identity,gs),nullptr);
            if(pooled.second) {
                RgbaImage artwork;
                std::string name;
                if(loadArtwork(identity,artwork,&name)) {
                    auto variant=makeVariant(*native,std::move(artwork),psp);
                    if(variant)variant->name=std::move(name);
                    pooled.first->second=std::move(variant);
                }
            }
            if(const auto& image=pooled.first->second) {
                // Sector-local material metadata and handles stay independent;
                // identical native rasters share the large HD pixel and mip allocations.
                binding.selected=std::make_unique<CDirectTextureResource>(*native);
                auto& result=*binding.selected;
                result.width=image->width;result.height=image->height;result.bpp=32;
                result.rgba=image->rgba;result.ps2Alpha=image->ps2Alpha;result.ps2FiveBitColor=false;
                result.mipLevels=image->mipLevels;result.storageBytes=image->storageBytes;
                if(!image->name.empty()&&result.name.rfind("texture",0)==0)
                    result.name=image->name;
            }
        }
    }
    return binding.selected?binding.selected.get():native;
}

const RgbaImage* CHdWorldTextures::selectProp(const RgbaImage* native,bool vcs,bool psp,bool enabled) {
    if(!enabled||!native||native->rgba.empty())return native;
    if(!loaded)loadIndex();
    if(!shapes.count({psp,native->width,native->height}))return native;
    auto& known=propBindings[native];
    if(known.pixels==native->rgba.data()&&known.width==native->width&&known.height==native->height&&known.psp==psp)
        return known.image?known.image:native;
    known={native->rgba.data(),native->width,native->height,psp,nullptr};
    const auto digest=HdNativeImageIdentity(native->rgba.data(),native->rgba.size());
    const Identity identity{psp,native->width,native->height,digest};
    const auto replaced=replacements.find(identity);
    if((replaced==replacements.end()||replaced->second.empty())&&!packed.count(identity))return native;
    const uint64_t alpha=psp?0:HdNativeImageIdentity(native->ps2Alpha.data(),native->ps2Alpha.size());
    auto cached=propImages.emplace(std::make_pair(identity,alpha),RgbaImage{});
    if(cached.second) {
        RgbaImage artwork;
        if(loadArtwork(identity,artwork)) {
            CDirectTextureResource source;
            source.width=native->width;source.height=native->height;source.rgba=native->rgba;
            source.ps2Alpha=native->ps2Alpha;source.pspRaster=native->pspRaster;
            source.pspClampU=native->pspClampU;source.pspClampV=native->pspClampV;
            if(auto converted=makeVariant(source,std::move(artwork),psp)) {
                auto& image=cached.first->second;
                image.width=converted->width;image.height=converted->height;
                image.pspRaster=native->pspRaster;image.pspClampU=native->pspClampU;image.pspClampV=native->pspClampV;
                image.rgba=std::move(static_cast<std::vector<uint8_t>&>(converted->rgba));
                image.ps2Alpha=std::move(static_cast<std::vector<uint8_t>&>(converted->ps2Alpha));
                image.mipLevels=std::move(static_cast<std::vector<RgbaMipLevel>&>(converted->mipLevels));
            }
        }
    }
    if(!cached.first->second.rgba.empty())known.image=&cached.first->second;
    return known.image?known.image:native;
}
