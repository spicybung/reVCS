// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "AeroClusteredLights.h"
#include "CompatShaderGL.h"
#include <array>
#include <vector>

class CAeroClusterBufferGl {
public:
    const std::vector<CAeroClusterLight>& eyeLights() const {return grid.eyeLights;}
    bool hasLights() const {return ready;}
    template<class GetProc>
    bool prepare(const std::vector<CAeroClusterLight>& sources, const float* view,
        const float* projection, const void* context, GetProc getProc) {
        ready = false;
        if (!context || sources.empty()) return false;
        if (owner != context) {
            owner = context;
            textures = {};
            functions = CompatGlFunctions();
            bindBuffer = reinterpret_cast<BindBuffer>(getProc("glBindBuffer"));
        }
        GLint units = 0;
        glGetIntegerv(0x8872, &units);
        if (units < 12 || !functions.valid() || !functions.activeTexture || !functions.uniform3 || !bindBuffer)
            return false;
        glGetIntegerv(GL_VIEWPORT, viewport.data());
        grid = BuildAeroClusterGrid(sources, view, projection, viewport[2], viewport[3]);
        if (grid.eyeLights.empty()) return false;

        std::vector<float> cells(grid.cells.size() * 4);
        std::vector<float> indices;
        std::vector<float> lights(grid.eyeLights.size() * 16);
        for (std::size_t index = 0; index < grid.cells.size(); ++index) {
            const auto& cell = grid.cells[index];
            const std::size_t count = std::min(cell.lights.size(), CAeroClusterGrid::MaxCellLights);
            cells[index * 4] = float(indices.size() / 4);
            cells[index * 4 + 1] = float(count);
            for (std::size_t item = 0; item < count; ++item) {
                indices.push_back(float(cell.lights[item]));
                indices.insert(indices.end(), 3, 0.0f);
            }
        }
        for (std::size_t index = 0; index < grid.eyeLights.size(); ++index) {
            const auto& light = grid.eyeLights[index];
            for (unsigned axis = 0; axis < 3; ++axis) {
                lights[index * 16 + axis] = light.position[axis];
                lights[index * 16 + 4 + axis] = std::max(0.0f, light.color[axis]);
                lights[index * 16 + 8 + axis] = light.direction[axis];
            }
            lights[index * 16 + 3] = light.radius;
            lights[index * 16 + 7] = light.directional ? 1.0f : 0.0f;
            lights[index * 16 + 11] = light.coneCosine;
        }
        cellRows = std::max(1, int((grid.cells.size() + 1023) / 1024));
        indexRows = std::max(1, int((indices.size() / 4 + 1023) / 1024));
        cells.resize(std::size_t(cellRows) * 1024 * 4);
        indices.resize(std::size_t(indexRows) * 1024 * 4);
        GLint previousActive = 0, previousTexture = 0, previousBuffer = 0;
        glGetIntegerv(0x84E0, &previousActive);
        functions.activeTexture(0x84C0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
        glGetIntegerv(0x88EF, &previousBuffer);
        bindBuffer(0x88EC, 0);
        std::array<GLint, 4> pixelStore{};
        const std::array<GLenum, 4> pixelNames{GL_UNPACK_ALIGNMENT, GL_UNPACK_ROW_LENGTH,
            GL_UNPACK_SKIP_PIXELS, GL_UNPACK_SKIP_ROWS};
        for (unsigned index = 0; index < pixelNames.size(); ++index)
            glGetIntegerv(pixelNames[index], &pixelStore[index]);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glPixelStorei(GL_UNPACK_SKIP_PIXELS, 0);
        glPixelStorei(GL_UNPACK_SKIP_ROWS, 0);
        if (!textures[0]) glGenTextures(3, textures.data());
        const bool cellsReady = upload(textures[0], 1024, cellRows, cells.data());
        const bool indicesReady = upload(textures[1], 1024, indexRows, indices.data());
        const bool lightsReady = upload(textures[2], 4, int(grid.eyeLights.size()), lights.data());
        for (unsigned index = 0; index < pixelNames.size(); ++index)
            glPixelStorei(pixelNames[index], pixelStore[index]);
        bindBuffer(0x88EC, GLuint(previousBuffer));
        glBindTexture(GL_TEXTURE_2D, GLuint(previousTexture));
        functions.activeTexture(GLenum(previousActive));
        ready = cellsReady && indicesReady && lightsReady;
        return ready;
    }

    void bind(GLuint program, bool enabled) const {
        if (!functions.valid()) return;
        functions.uniformInteger(functions.getUniform(program, "uClusterEnabled"), enabled && ready ? 1 : 0);
        if (!enabled || !ready) return;
        GLint active = 0;
        glGetIntegerv(0x84E0, &active);
        const char* names[] = {"uClusterCells", "uClusterIndices", "uClusterLights"};
        for (unsigned index = 0; index < 3; ++index) {
            functions.activeTexture(0x84C0 + 9 + index);
            glBindTexture(GL_TEXTURE_2D, textures[index]);
            functions.uniformInteger(functions.getUniform(program, names[index]), GLint(9 + index));
        }
        functions.uniform3(functions.getUniform(program, "uClusterGrid"),
            float(grid.columns), float(grid.rows), grid.viewScale);
        GLint currentViewport[4]{};
        glGetIntegerv(GL_VIEWPORT, currentViewport);
        functions.uniform3(functions.getUniform(program, "uClusterViewport"),
            float(currentViewport[0]), float(currentViewport[1]), float(CAeroClusterGrid::TileSize));
        functions.uniform3(functions.getUniform(program, "uClusterDataSize"),
            float(cellRows), float(indexRows), float(grid.eyeLights.size()));
        functions.activeTexture(GLenum(active));
    }

    void disable() { ready = false; }
    bool available() const { return ready; }

    void release(const void* context) {
        if (context == owner && textures[0]) glDeleteTextures(3, textures.data());
        owner = nullptr;
        textures = {};
        ready = false;
        grid = {};
    }

private:
#ifdef _WIN32
    using BindBuffer = void (APIENTRY*)(GLenum, GLuint);
#else
    using BindBuffer = void (*)(GLenum, GLuint);
#endif
    const void* owner = nullptr;
    CCompatGlFunctions functions;
    BindBuffer bindBuffer = nullptr;
    std::array<GLuint, 3> textures{};
    std::array<GLint, 4> viewport{};
    CAeroClusterGrid grid;
    int cellRows = 0, indexRows = 0;
    bool ready = false;

    static bool upload(GLuint texture, int width, int height, const float* data) {
        if (!texture) return false;
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, 0x812F);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, 0x812F);
        glTexImage2D(GL_TEXTURE_2D, 0, 0x8814, width, height, 0, GL_RGBA, GL_FLOAT, data);
#ifdef __ANDROID__
        return glGetError() == GL_NO_ERROR;
#else
        GLint allocatedWidth = 0, allocatedHeight = 0;
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &allocatedWidth);
        glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &allocatedHeight);
        return allocatedWidth == width && allocatedHeight == height;
#endif
    }
};

inline CAeroClusterBufferGl UltraClusterBuffer;
