// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "src/streaming/World.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

namespace DistantBoats {
constexpr int width = 128;
constexpr int height = 64;
using Image = std::vector<uint8_t>;

inline void rectangle(Image& image, int left, int bottom, int right, int top,
                      std::array<uint8_t, 4> color) {
    for (int y = std::max(0, bottom); y < std::min(height, top); ++y) {
        for (int x = std::max(0, left); x < std::min(width, right); ++x) {
            const size_t offset = (size_t(y) * width + size_t(x)) * 4u;
            std::copy(color.begin(), color.end(), image.begin() + offset);
        }
    }
}

inline Image makeTexture(bool yacht) {
    Image image(size_t(width) * height * 4u, 0u);
    const std::array<uint8_t, 4> hull{55, 65, 80, 235};
    const std::array<uint8_t, 4> deck{98, 108, 119, 240};
    for (int y = 7; y < 17; ++y) {
        const int inset = (16 - y) * 2;
        rectangle(image, 12 + inset, y, 118 - inset, y + 1, hull);
    }
    rectangle(image, 23, 17, 109, 19, deck);
    if (yacht) {
        rectangle(image, 35, 19, 89, 29, deck);
        rectangle(image, 44, 29, 80, 34, deck);
        rectangle(image, 61, 34, 63, 42, deck);
    } else {
        rectangle(image, 43, 19, 78, 27, deck);
        rectangle(image, 49, 27, 70, 31, deck);
        rectangle(image, 59, 31, 61, 39, deck);
    }
    return image;
}

struct Sprite {
    int width = 0;
    int height = 0;
    Image pixels;
    bool original = false;
};

inline Sprite originalSprite(const std::filesystem::path& applicationDirectory, unsigned slot) {
    constexpr int side = 64;
    if (slot >= 8u) return {};
    const std::string filename = "boats_0" + std::to_string(slot + 1u) + ".rgba";
    auto directory = applicationDirectory;
    for (unsigned level = 0; level < 5u && !directory.empty(); ++level) {
        const auto path = directory / "assets" / "extended_sa" / "boats" / filename;
        std::ifstream source(path, std::ios::binary | std::ios::ate);
        if (source && source.tellg() == std::streamoff(side * side * 4)) {
            Image pixels(size_t(side) * side * 4u);
            source.seekg(0);
            if (source.read(reinterpret_cast<char*>(pixels.data()), std::streamsize(pixels.size())))
                return {side, side, std::move(pixels), true};
        }
        const auto parent = directory.parent_path();
        if (parent == directory) break;
        directory = parent;
    }
    return {};
}

inline Sprite lightSprite(const Sprite& hull, bool yacht) {
    Sprite result{hull.width, hull.height, Image(hull.pixels.size(), 0u), hull.original};
    int left=0,right=0,deck=0,top=0,mast=0;
    for(int y=0;y<hull.height;++y) {
        int first=hull.width,last=-1;
        for(int x=0;x<hull.width;++x) {
            if(hull.pixels[(size_t(y)*hull.width+x)*4+3]<96)continue;
            first=std::min(first,x);
            last=x;
        }
        if(last<first)continue;
        top=y;
        mast=(first+last)/2;
        if(last-first>=right-left) {
            left=first;
            right=last;
            deck=y;
        }
    }
    if(right-left<8)return result;
    // # Store premultiplied radiance. A subpixel bulb still contributes when the horizon occupies only a handful of screen pixels.
    const auto lamp=[&](int cx,int cy,std::array<int,3> color,float radius) {
        for(int y=std::max(0,cy-6);y<=std::min(hull.height-1,cy+6);++y)
            for(int x=std::max(0,cx-6);x<=std::min(hull.width-1,cx+6);++x) {
                const float d2=float((x-cx)*(x-cx)+(y-cy)*(y-cy))/(radius*radius);
                const float power=0.78f*std::exp(-d2*1.6f)+0.22f*std::exp(-d2*0.24f);
                const size_t offset=(size_t(y)*hull.width+x)*4;
                for(int c=0;c<3;++c)result.pixels[offset+c]=uint8_t(std::min(255,
                    int(result.pixels[offset+c])+int(color[c]*power+0.5f)));
                result.pixels[offset+3]=std::max(result.pixels[offset+3],uint8_t(power*255));
            }
    };
    const int cabin=std::min(top,deck+1);
    for(int x=left+8;x<right-6;x+=7) {
        if(hull.pixels[(size_t(cabin)*hull.width+x)*4+3]>=96)
            lamp(x,cabin,{255,190,99},1.65f);
    }
    if(yacht)for(int x=left+12;x<right-10;x+=6)
        if(deck+5<=top&&hull.pixels[(size_t(deck+5)*hull.width+x)*4+3]>=96)
            lamp(x,deck+5,{255,210,149},1.35f);
    lamp(left+2,deck,{45,255,144},2.35f);
    lamp(right-2,deck,{255,38,22},2.35f);
    lamp(mast,top,{235,243,255},2.0f);
    return result;
}

inline float nightAmount(float hour) {
    if (!std::isfinite(hour)) return 0.0f;
    hour = std::fmod(hour, 24.0f);
    if (hour < 0) hour += 24.0f;
    if (hour >= 20 || hour < 5) return 1.0f;
    if (hour >= 19) return hour - 19;
    if (hour < 6) return 6 - hour;
    return 0.0f;
}

struct Boat {
    bool present = false;
    bool yacht = false;
    float x = 0.0f;
    float y = 0.0f;
    float water = 0.0f;
    float directionX = 0.0f;
    float directionY = 0.0f;
    float distanceError = 0.0f;
    unsigned sprite = 0u;
};

inline std::array<Boat, 8> collectBoats(const CWorld& world,
                                        const CVector& eye, float farClip) {
    std::array<Boat, 8> result{};
    if (!world.waterEnabled || !std::isfinite(eye.x) || !std::isfinite(eye.y) ||
        !std::isfinite(eye.z) || !std::isfinite(farClip) || farClip < 80.0f) return result;
    constexpr float spacing = 250.0f;
    constexpr float pi = 3.14159265358979323846f;
    const float minimumDistance = std::min(farClip * .72f, 850.0f) * .6f;
    const float maximumDistance = std::min(farClip * .9f, 1000.0f);
    const float preferredDistance = (minimumDistance + maximumDistance) * .5f;
    const int centerX = int(std::floor(eye.x / spacing));
    const int centerY = int(std::floor(eye.y / spacing));
    for (int cellY = centerY - 4; cellY <= centerY + 4; ++cellY) {
        for (int cellX = centerX - 4; cellX <= centerX + 4; ++cellX) {
            const uint32_t hash = uint32_t(cellX) * 0x8da6b343u ^ uint32_t(cellY) * 0xd8163841u;
            const float x = (float(cellX) + .2f + float(hash & 255u) / 425.0f) * spacing;
            const float y = (float(cellY) + .2f + float((hash >> 8) & 255u) / 425.0f) * spacing;
            const float offsetX = x - eye.x;
            const float offsetY = y - eye.y;
            const float actualDistance = std::hypot(offsetX, offsetY);
            if (actualDistance < minimumDistance || actualDistance > maximumDistance) continue;
            const float error = std::fabs(actualDistance - preferredDistance);
            const float bearing = std::atan2(offsetY, offsetX);
            const int sector = std::clamp(int((bearing + pi) * (4.0f / pi)), 0, 7);
            Boat& selected = result[size_t(sector)];
            if (selected.present && selected.distanceError <= error) continue;
            float water = 0.0f;
            if (!NativeWaterHeight(world, x, y, water) || eye.z < water - .1f) continue;
            selected = {true, hash % 8u == 0u, x, y, water,
                        offsetX / actualDistance, offsetY / actualDistance, error, hash % 8u};
        }
    }
    return result;
}

inline void draw(const CWorld& world, const CVector& eye,
                 float farClip, float hour, float elapsedSeconds,
                 const std::filesystem::path& applicationDirectory) {
    const auto boats = collectBoats(world, eye, farClip);
    if (std::none_of(boats.begin(), boats.end(), [](const Boat& boat) { return boat.present; })) return;
    glPushAttrib(GL_ENABLE_BIT | GL_COLOR_BUFFER_BIT | GL_CURRENT_BIT | GL_DEPTH_BUFFER_BIT | GL_TEXTURE_BIT);
    static GLuint textures[16]{};
    if (!textures[0] || !glIsTexture(textures[0])) {
        glGenTextures(16, textures);
        for (size_t index = 0; index < 8; ++index) {
            Sprite image = originalSprite(applicationDirectory, unsigned(index));
            if (!image.original) image = {width, height, makeTexture(index == 0u), false};
            const bool yacht = index == 0u;
            const Sprite lights = lightSprite(image, yacht);
            for (size_t layer = 0; layer < 2; ++layer) {
                const Sprite& sprite = layer ? lights : image;
                glBindTexture(GL_TEXTURE_2D, textures[index + layer * 8u]);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, sprite.width, sprite.height, 0,
                             GL_RGBA, GL_UNSIGNED_BYTE, sprite.pixels.data());
            }
        }
    }
    const float night = nightAmount(hour);
    const bool fogEnabled=glIsEnabled(GL_FOG)!=0;
    glEnable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_LIGHTING); glDisable(GL_ALPHA_TEST); glDisable(GL_CULL_FACE); glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    for (const Boat& boat : boats) {
        if (!boat.present) continue;
        const float halfWidth = boat.yacht ? 14.0f : 10.0f;
        const float spriteHeight = halfWidth * 2.0f;
        const float bottom = boat.water - spriteHeight * (3.0f / 64.0f);
        const auto quad = [&]() {
            glBegin(GL_QUADS);
            glTexCoord2f(0,0); glVertex3f(boat.x - boat.directionY*halfWidth, boat.y + boat.directionX*halfWidth, bottom);
            glTexCoord2f(1,0); glVertex3f(boat.x + boat.directionY*halfWidth, boat.y - boat.directionX*halfWidth, bottom);
            glTexCoord2f(1,1); glVertex3f(boat.x + boat.directionY*halfWidth, boat.y - boat.directionX*halfWidth, bottom + spriteHeight);
            glTexCoord2f(0,1); glVertex3f(boat.x - boat.directionY*halfWidth, boat.y + boat.directionX*halfWidth, bottom + spriteHeight);
            glEnd();
        };
        glBindTexture(GL_TEXTURE_2D, textures[boat.sprite]);
        if(night<1.0f) {
            glColor4f(1,1,1,.88f*(1.0f-night)); quad();
        }
        if(night>0) {
            if(fogEnabled)glDisable(GL_FOG);
            glColor4f(.12f,.18f,.28f,.96f*night); quad();
            glBindTexture(GL_TEXTURE_2D,textures[boat.sprite+8u]);
            glBlendFunc(GL_ONE,GL_ONE);
            const float intensity=night*(.96f+.04f*std::sin(elapsedSeconds*1.7f+float(boat.sprite)));
            glColor4f(intensity,intensity,intensity,0.0f); quad();
            glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
            if(fogEnabled)glEnable(GL_FOG);
        }
    }
    glPopAttrib();
}
}

inline void VcsDrawDistantBoats(const CWorld& world,
    const CVector& eye, float farClip, float hour, float elapsedSeconds,
    const std::filesystem::path& applicationDirectory) {
    DistantBoats::draw(world, eye, farClip, hour, elapsedSeconds, applicationDirectory);
}
