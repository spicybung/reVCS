// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "DmaValidator.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class CModelFile;

// # Archive context takes precedence over a damaged model's own platform clues.
enum class eNativeModelTarget { Auto, Psp, Ps2, VcsPsp, VcsPs2 };
eNativeModelTarget DetectNativeModelTarget(const std::vector<uint8_t>& bytes);
const char* NativeModelTargetName(eNativeModelTarget target);
bool NativeModelTargetIsPsp(eNativeModelTarget target);
bool NativeModelTargetIsPs2(eNativeModelTarget target);

struct CPspCheckCategory {
    uint64_t checked = 0;
    uint32_t warnings = 0;
    uint32_t fatals = 0;
    uint32_t unsupported = 0;
    bool examined = false;

    bool complete() const { return examined && unsupported == 0; }
    const char* status() const;
};

struct CPspGeometryCheck {
    uint32_t offset = 0;
    uint32_t vertexType = 0;
    uint32_t stride = 0;
    uint32_t strips = 0;
    uint64_t vertices = 0;
    uint64_t bytes = 0;
};

struct CPspDmaReport {
    std::string label;
    size_t byteSize = 0;
    uint32_t geometryBlocks = 0;
    uint32_t meshStreams = 0;
    uint32_t vertexStreams = 0;
    uint64_t sourceVertices = 0;
    uint64_t sourceTriangles = 0;
    uint64_t vertexBytes = 0;
    uint64_t weightedVertices = 0;
    uint64_t skinInfluences = 0;
    uint32_t atomics = 0;
    uint32_t frames = 0;
    uint32_t rootFrames = 0;
    uint32_t hierarchies = 0;
    uint32_t boneEntries = 0;
    uint32_t inverseBindMatrices = 0;
    uint32_t relocationFields = 0;
    uint32_t requiredPointers = 0;
    uint32_t missingRelocations = 0;
    uint32_t localPointers = 0;
    uint32_t nullPointers = 0;
    uint32_t omittedIssues = 0;
    bool recognized = false;
    eNativeModelTarget target = eNativeModelTarget::Auto;
    std::string modelFamily;
    uint32_t extraAtomics = 0;
    uint32_t runtimeBacklinks = 0;
    CPspCheckCategory vertexArrays;
    CPspCheckCategory hierarchy;
    CPspCheckCategory pointers;
    std::vector<CPspGeometryCheck> geometries;
    std::vector<CPs2DmaRegion> ps2DmaRegions;
    uint32_t warnings = 0;
    uint32_t fatals = 0;
    std::vector<CDmaIssue> issues;

    bool complete() const {
        return recognized && vertexArrays.complete() && hierarchy.complete() && pointers.complete();
    }
    bool safe() const { return fatals == 0 && complete(); }
    std::string text(bool includeIssues = true) const;
};

bool ModelUsesPspMdl(const std::vector<uint8_t>& bytes);

CPspDmaReport ValidatePspDmaGe(
    const CModelFile& model,
    const std::vector<uint8_t>& bytes,
    const std::string& label,
    eNativeModelTarget target = eNativeModelTarget::Auto
);

