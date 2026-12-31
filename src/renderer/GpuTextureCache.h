// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "src/streaming/Archive.h"
#include <windows.h>
#include <GL/gl.h>
#include "DirectX.h"
#include "TextureUpload.h"
#include "PS2TextureUpload.h"
#include "TextureUploadKey.h"
#include <algorithm>
#include <map>

class CGpuTextureCache {
    struct Entry {
        GLuint handle = 0;
        size_t bytes = 0;
        uint64_t lastFrame = 0;
        CSharedBuffer<uint8_t> pixels;
        CSharedBuffer<uint8_t> alpha;
        CSharedBuffer<RgbaMipLevel> mipLevels;
    };
    std::map<CTextureUploadKey, Entry> entries;
    HGLRC context = nullptr;
    size_t residentBytes = 0, uploadedBytes = 0;
    bool frameUploadDeferred = false;
    uint64_t frame = 0;
    bool nativePs2 = false;
    float anisotropy = 0.0f;
    void (*releaseMaterialDetail)(GLuint)=nullptr;
    void releaseTexture(GLuint handle) {
        if(releaseMaterialDetail)releaseMaterialDetail(handle);
        glDeleteTextures(1,&handle);
    }
    size_t capacity = 96u * 1024u * 1024u;
    size_t frameBudget = 4u * 1024u * 1024u;
public:
    explicit CGpuTextureCache(size_t maxResidentBytes = 96u * 1024u * 1024u,
        size_t maxUploadBytesPerFrame = 4u * 1024u * 1024u,void (*releaseDetail)(GLuint)=nullptr)
        : releaseMaterialDetail(releaseDetail),capacity(maxResidentBytes), frameBudget(maxUploadBytesPerFrame) {}
    void reset() {
        // # A null context does not make OpenGL deletion safe. A switched or destroyed context owns its GPU objects; release our CPU owners here.
        if (context != nullptr && context == wglGetCurrentContext()) {
            for (const auto& item : entries) {
                if (item.second.handle != 0)
                    releaseTexture(item.second.handle);
            }
        }
        entries.clear();
        residentBytes = 0;
        uploadedBytes = 0;
        frameUploadDeferred = false;
        context = nullptr;
    }
    void beginFrame(bool ps2 = false, float requestedAnisotropy = 0.0f) {
        if(nativePs2!=ps2) {reset();nativePs2=ps2;}
        const HGLRC current = wglGetCurrentContext();
        if (context != current) { reset(); context = current; }
        // # Filtering belongs to the texture. Only touch resident textures when the user changes profile or filtering, never for each draw range.
        if (current && requestedAnisotropy >= 1.0f && requestedAnisotropy != anisotropy && !entries.empty()) {
            GLint previous = 0;
            glGetIntegerv(GL_TEXTURE_BINDING_2D, &previous);
            for (const auto& item : entries) {
                glBindTexture(GL_TEXTURE_2D, item.second.handle);
                glTexParameterf(GL_TEXTURE_2D, 0x84FE, requestedAnisotropy);
            }
            glBindTexture(GL_TEXTURE_2D, GLuint(previous));
        }
        anisotropy = requestedAnisotropy;
        uploadedBytes = 0; frameUploadDeferred = false; ++frame;
    }
    bool hasDeferredUpload() const { return frameUploadDeferred; }
    GLuint get(const CDirectTextureResource* texture,bool immediate=false) {
        if (!texture || texture->width <= 0 || texture->height <= 0 || texture->rgba.empty()) return 0;
        const auto key = VcsTextureUploadKey(*texture);
        const auto found = entries.find(key);
        if (found != entries.end()) { found->second.lastFrame = frame; return found->second.handle; }
        size_t bytes = texture->rgba.size();
        const size_t mipCount=AuthoredMipCount(texture->width,texture->height,texture->mipLevels);
        for(size_t level=0;level<mipCount;++level)bytes+=texture->mipLevels[level].rgba.size();
        if (bytes > capacity) return 0;
        if (!immediate && uploadedBytes && bytes > frameBudget - std::min(uploadedBytes, frameBudget)) {
            frameUploadDeferred = true;
            return 0;
        }
        // # A mesh drawn again this frame needs the same texture handle.
        while (residentBytes + bytes > capacity) {
            auto oldest = entries.end();
            for (auto item = entries.begin(); item != entries.end(); ++item)
                if (item->second.lastFrame != frame &&
                    (oldest == entries.end() || item->second.lastFrame < oldest->second.lastFrame)) oldest = item;
            if (oldest == entries.end()) return 0;
            releaseTexture(oldest->second.handle);
            residentBytes -= oldest->second.bytes;
            entries.erase(oldest);
        }
        GLuint handle = 0;
        glGenTextures(1, &handle);
        if (!handle) return 0;
        GLint previousTexture = 0;
        GLint previousAlignment = 4;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
        glGetIntegerv(GL_UNPACK_ALIGNMENT, &previousAlignment);
        glBindTexture(GL_TEXTURE_2D, handle);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        UploadStoriesTexture(*texture,nativePs2);
        if (anisotropy > 1.0f) glTexParameterf(GL_TEXTURE_2D, 0x84FE, anisotropy);
        glPixelStorei(GL_UNPACK_ALIGNMENT, previousAlignment);
        glBindTexture(GL_TEXTURE_2D, GLuint(previousTexture));
        entries.emplace(key, Entry{handle, bytes, frame, texture->rgba, texture->ps2Alpha, texture->mipLevels});
        residentBytes += bytes; uploadedBytes += bytes;
        return handle;
    }
};
