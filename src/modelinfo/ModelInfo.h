// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <array>
#include <cmath>
#include <string>
#include <vector>
#include <utility>
#include "src/renderer/RwUvanim.h"
#include "src/animation/RslUvanim.h"

struct CModelLine {
    std::string text;
};

struct CModelField {
    std::string group;
    std::string name;
    uint32_t offset = 0;
    uint32_t value = 0;
    std::string note;
};

enum class eModelKind {
    Unknown,
    SimpleModel,
    PedModel,
    CutsceneModel,
    VehicleModel,
    WorldModel
};

bool NativeFrameMatrixRelativeToParent(const std::vector<uint8_t>& bytes,
    uint32_t frame, uint32_t referenceParent, std::array<float, 16>& output);

struct CModelPoint {
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float nx = 0.0f, ny = 0.0f, nz = 0.0f;
    bool hasNormal = false;
    float ps2Nx = 0.0f, ps2Ny = 0.0f, ps2Nz = 0.0f;
    bool hasPs2Normal = false;
    bool hasEnvironmentNormal = false;
};

inline void StorePs2ModelNormal(CModelPoint& point, int8_t x, int8_t y, int8_t z) {
    point.ps2Nx = float(x) / 128.0f;
    point.ps2Ny = float(y) / 128.0f;
    point.ps2Nz = float(z) / 128.0f;
    point.hasPs2Normal = true;
}

template<class Number>
inline void TransformPs2ModelNormal(CModelPoint& output,
    const CModelPoint& input, const Number* matrix, bool normalizeAxes = true) {
    const bool present = input.hasPs2Normal;
    const std::array<Number, 3> normal{Number(input.ps2Nx), Number(input.ps2Ny), Number(input.ps2Nz)};
    output.hasPs2Normal = false;
    if (!present) return;
    std::array<Number, 3> result{};
    for (size_t axis = 0; axis < 3; ++axis) {
        const Number x = matrix[axis * 4], y = matrix[axis * 4 + 1], z = matrix[axis * 4 + 2];
        const Number length = normalizeAxes ? std::sqrt(x*x + y*y + z*z) : Number(1);
        if (!std::isfinite(length) || length <= Number(1e-12)) return;
        const Number component = normal[axis] / length;
        result[0] += x * component;
        result[1] += y * component;
        result[2] += z * component;
    }
    if (!std::isfinite(result[0]) || !std::isfinite(result[1]) || !std::isfinite(result[2])) return;
    output.ps2Nx = float(result[0]);
    output.ps2Ny = float(result[1]);
    output.ps2Nz = float(result[2]);
    output.hasPs2Normal = true;
}

struct CModelTriangle {
    uint32_t a = 0;
    uint32_t b = 0;
    uint32_t c = 0;
    uint32_t materialIndex = 0xFFFFFFFFu;
    std::string vehiclePart;
    int8_t vehicleExtraIndex = -1;
    bool damagedPart = false;
    bool vehicleWheel = false,vehicleFrontWheel = false;
    CModelPoint vehiclePivot;
    float pspTextureLodSlope = -1.0f;
};

inline int NativeVehicleExtraCount(const std::vector<uint8_t>& bytes) {
    const auto word = [&](size_t offset) {
        return uint32_t(bytes[offset]) | (uint32_t(bytes[offset+1]) << 8) |
            (uint32_t(bytes[offset+2]) << 16) | (uint32_t(bytes[offset+3]) << 24);
    };
    if (bytes.size() < 0x2C || word(0) != 0x006D646Cu) return -1;
    const uint32_t count = word(0x24), table = word(0x28);
    if (count > 8 || (count && (!table || uint64_t(table) + uint64_t(count)*4 > bytes.size()))) return -1;
    return int(count);
}

inline bool VehicleExtraVisible(int8_t extraIndex, const std::array<int32_t, 2>& selected) {
    return extraIndex < 0 || selected[0] == extraIndex || selected[1] == extraIndex;
}

struct CModelTexcoord {
    float u = 0.0f;
    float v = 0.0f;
    float secondaryU = 0.0f;
    float secondaryV = 0.0f;
    bool hasSecondary = false;
};

enum class ePrelightEncoding {
    None,
    Rgba8888,
    Ps2Vif5551,
    Psp5551,
    Ps2VifRgba8888
};

struct CModelPrelight {
    uint8_t red = 255;
    uint8_t green = 255;
    uint8_t blue = 255;
    uint8_t alpha = 255;
    uint32_t fileOffset = 0xFFFFFFFFu;
    ePrelightEncoding encoding = ePrelightEncoding::None;
    bool valid = false;
};

inline std::array<uint8_t, 4> Ps2ModelPrelightColor(const CModelPrelight& color) {
    if (color.encoding == ePrelightEncoding::Ps2Vif5551)
        return {uint8_t(color.red & 0xF8u), uint8_t(color.green & 0xF8u),
            uint8_t(color.blue & 0xF8u), uint8_t(color.alpha ? 128u : 0u)};
    return {color.red, color.green, color.blue, color.alpha};
}

struct CModelSkinInfluence {
    uint32_t boneIndex = 0xFFFFFFFFu;
    uint32_t rawMatrixIndex = 0xFFFFFFFFu;
    uint32_t rawPackedWord = 0;
    float weight = 0.0f;
};

struct CModelSkinWeights {
    bool valid = false;
    uint32_t influenceCount = 0;
    static constexpr uint32_t MaxInfluences = 8u;
    CModelSkinInfluence influences[MaxInfluences];
};

struct CModelLight2dfx {
    CModelPoint position;
    uint8_t red = 255;
    uint8_t green = 255;
    uint8_t blue = 255;
    uint8_t alpha = 255;
    float coronaFarClip = 0.0f;
    float pointLightRange = 0.0f;
    float coronaSize = 1.0f;
    float shadowSize = 0.0f;
    uint8_t coronaShowMode = 0;
    uint8_t coronaEnableReflection = 0;
    uint8_t coronaFlareType = 0;
    uint8_t shadowColorMultiplier = 0;
    uint8_t flags1 = 0;
    uint8_t flags2 = 0;
    int8_t lookDirectionX = 0;
    int8_t lookDirectionY = 0;
    int8_t lookDirectionZ = 0;
    bool hasLookDirection = false;
    std::string coronaTextureName;
    std::string shadowTextureName;
};

struct CVehicleWheelFrame {
    std::string name;
    CModelPoint pivot;
    bool front=false;
    std::array<float,16> matrix{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
};
struct CModelBone {
    uint32_t index = 0;
    uint32_t offset = 0;
    uint32_t parentIndex = 0xFFFFFFFFu;
    uint32_t parentOffset = 0;
    uint32_t nodeId = 0xFFFFFFFFu;
    uint32_t boneId = 0xFFFFFFFFu;
    uint32_t retailHierarchyId = 0xFFFFFFFFu;
    uint32_t retailHierarchyOrdinal = 0xFFFFFFFFu;
    uint32_t nameOffset = 0xFFFFFFFFu;
    std::string name;
    std::string sectionKind;
    bool hasLocalPosition = false;
    bool hasLocalRotation = false;
    bool hasWorldPosition = false;
    bool hasWorldRotation = false;
    bool hasComposedPosition = false;
    bool hasPreviewPosition = false;
    CModelPoint localPosition;
    float localRotationX = 0.0f;
    float localRotationY = 0.0f;
    float localRotationZ = 0.0f;
    float localRotationW = 1.0f;
    float worldRotationX = 0.0f;
    float worldRotationY = 0.0f;
    float worldRotationZ = 0.0f;
    float worldRotationW = 1.0f;
    CModelPoint worldPosition;
    CModelPoint composedPosition;
    CModelPoint previewPosition;
    std::string previewPositionSource;
};

class CModelFile {
public:
    // # Inspect only the geometry needed to validate a recovered native allocation.
    static bool hasNativePs2PreviewGeometry(const std::vector<uint8_t>& bytes);
    bool loadFromFile(const std::wstring& filePath, std::string& errorMessage);
    bool loadFromMemory(const std::vector<uint8_t>& bytes, const std::wstring& displayPath, std::string& errorMessage);
    // # The caller must establish the vehicle class from native model-info metadata.
    bool loadGameplayPedestrian(const std::wstring& filePath,std::string& error) {
        if(!loadFromFile(filePath,error))return false;
        // # Some skinned characters also have material names containing "boot".
        if(kind==eModelKind::VehicleModel&&previewUsesPspNativeSkinPalette&&!skinWeights.empty())
            parse(eModelKind::PedModel);
        return kind==eModelKind::PedModel;
    }
    bool loadNativeVehicleFromMemory(const std::vector<uint8_t>& bytes,
        const std::wstring& displayPath, std::string& errorMessage);
    const std::vector<CModelLine>& lines() const;
    const std::vector<CModelPoint>& previewPoints() const;
    const std::vector<CModelTriangle>& previewTriangles() const;
    const std::vector<CModelTexcoord>& previewTexcoords() const;
    const std::vector<CModelPrelight>& previewPrelights() const;
    bool splitPreviewTextureChart(float u, float v, float width, float height, const std::string& name);
    bool setPreviewPrelightColor(size_t vertexIndex, uint8_t red, uint8_t green, uint8_t blue, uint8_t alpha, std::string& errorMessage);
    const std::vector<CModelSkinWeights>& previewSkinWeights() const;
    const std::vector<uint32_t>& previewFrameIndices() const;
    const std::vector<uint32_t>& previewNativeFrameOffsets() const { return nativePointFrames; }
    bool previewPointsUseNativeFrames() const { return nativePointFramesApplied; }
    bool skinWeightsUseBoneIndices() const;
    bool hasNativePspSkinPalette() const { return previewUsesPspNativeSkinPalette; }
    const std::vector<CModelBone>& armatureBones() const;
    const std::string& pspBindPoseError() const { return nativePspBindPoseError; }
    const std::vector<CModelLight2dfx>& preview2dfxLights() const;
    const std::vector<std::string>& previewMaterialTextureNames() const;
    std::vector<uint32_t> previewMaterialColors() const;
    const std::vector<float>& previewMaterialEffects() const;
    const std::vector<std::string>& previewMaterialEnvironmentNames() const;
    const std::vector<CUVMaterialAnimation>& previewMaterialUVAnimations() const;
    const std::vector<RslUV::Material>& previewRslUVAnimations() const;
    bool bindRslUVAnimation(size_t materialIndex,size_t channel,const RslUV::Track& animation,std::string& error);
    const std::vector<std::string>& textureNameHints() const;
    const std::vector<CModelField>& fields() const;
    eModelKind modelKind() const;
    std::string modelKindName() const;
    const std::wstring& sourcePath() const;
    size_t fileSize() const;
    const std::vector<uint8_t>& rawBytes() const;
    std::array<float,16> vehiclePreviewRootMatrix() const;
    // Only a caller with authoritative native boat metadata may override a
    // standalone SimpleModel classification; ordinary previews retain their guard.
    std::array<float,16> vehiclePreviewRootMatrix(bool authoritativeNativeBoat) const;
    std::vector<CVehicleWheelFrame> vehicleWheelFrames(bool includeEmbedded=false) const;
    bool vehicleComponentFrame(uint32_t componentId, std::array<float,16>& localMatrix,
        std::string& name, std::array<float,16>* previewParent=nullptr,
        std::vector<uint8_t>* pointMask=nullptr, bool vcs=true) const;
    std::vector<int8_t> vehicleMaterialPaintSlots(bool vcs) const;
    bool isGtaSaDff() const;
    bool isDesktopRwDff() const;
    bool saveToFile(const std::wstring& outputPath, std::string& errorMessage) const;
    bool setPreviewMaterialEnvironment(size_t slot, const std::string& name, float strength) {
        if (slot >= materialTextureNames.size() || name.empty() ||
            !std::isfinite(strength) || strength <= 0.0f || strength > 1.0f) return false;
        materialEffects.resize(materialTextureNames.size());
        materialEnvironmentNames.resize(materialTextureNames.size());
        materialEffects[slot] = strength;
        materialEnvironmentNames[slot] = name;
        return true;
    }
    static CModelFile fromStaticMesh(std::vector<CModelPoint> vertices,
        std::vector<CModelTriangle> faces, std::vector<CModelTexcoord> coordinates,
        std::vector<CModelPrelight> colors, std::vector<std::string> textures,
        const CModelFile* materialSource=nullptr) {
        CModelFile model;
        model.kind = eModelKind::SimpleModel;
        model.points = std::move(vertices);
        model.triangles = std::move(faces);
        model.texcoords = std::move(coordinates);
        model.prelights = std::move(colors);
        model.materialTextureNames = std::move(textures);
        if (materialSource) {
            model.residentMaterialColors=materialSource->previewMaterialColors();
            model.materialEffects=materialSource->materialEffects;
            model.materialEnvironmentNames=materialSource->materialEnvironmentNames;
            model.materialUVAnimations=materialSource->materialUVAnimations;
            model.rslMaterialUVAnimations=materialSource->rslMaterialUVAnimations;
        } else model.residentMaterialColors.assign(model.materialTextureNames.size(), 0xFFFFFFFFu);
        return model;
    }
    bool isEmptyDraft() const;

    bool loadNativeSimpleModel(const std::vector<uint8_t>& source,uint32_t modelId,std::string& error,
                               bool vcs=true);
    bool selectSimpleModelAtomic(size_t index,std::string& errorMessage);
    bool loadNativeClump(const std::vector<uint8_t>& source, uint32_t clumpOffset,
        bool vcs, std::string& errorMessage);
    bool loadNativeMarker(const std::vector<uint8_t>& source, bool vcs, uint8_t type,
        std::string& errorMessage);

private:
    std::wstring path;
    std::vector<uint8_t> data;
    std::vector<CModelLine> outputLines;
    std::vector<CModelPoint> points;
    std::vector<CModelTriangle> triangles;
    std::vector<CModelTexcoord> texcoords;
    std::vector<CModelPrelight> prelights;
    std::vector<CModelSkinWeights> skinWeights;
    std::vector<CModelBone> bones;
    std::vector<uint32_t> pointFrameIndices;
    std::vector<uint32_t> nativePointFrames;
    bool nativePointFramesApplied = false;
    std::vector<CModelLight2dfx> lights2dfx;
    std::vector<std::string> materialTextureNames;
    std::vector<float> materialEffects;
    std::vector<std::string> materialEnvironmentNames;
    std::vector<CUVMaterialAnimation> materialUVAnimations;
    std::vector<RslUV::Material> rslMaterialUVAnimations;
    std::vector<uint32_t> residentMaterialColors;
    std::vector<std::string> textureHints;
    std::vector<CModelField> fieldRows;
    eModelKind kind = eModelKind::Unknown;
    std::string nativePspBindPoseError;
    bool previewUsesPspNativeSkinPalette = false;
    bool desktopRwDff = false;
    bool emptyDraft = false;

    void parse(eModelKind nativeKind = eModelKind::Unknown);
    void parseContents(eModelKind nativeKind);
    bool parseDesktopRwDff();
    void collectRenderWare2dfxLights();
    void collectPreviewPoints();
    void collectPreviewPrelights();
    void collectArmatureBones();
    void collectTextureNameHints();
    void detectModelKind();
};
