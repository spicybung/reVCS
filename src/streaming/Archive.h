// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <filesystem>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "src/textures/Texture.h"
#include "src/renderer/Visibility.h"
#include "World.h"
#include "src/modelinfo/NativeTimeModel.h"
#include "src/core/SharedBuffer.h"

class CDtzArchive;

struct CNativeSceneryReport {
    size_t modelCount = 0;
    size_t placementCount = 0;
    size_t textureCount = 0;
    size_t emptyModelCount = 0;
    std::vector<std::string> skippedModels;
    std::vector<std::string> missingTextures;
    std::string summary() const;
};

struct CArchiveEntry {
    uint32_t index = 0;
    uint32_t startSector = 0;
    uint32_t sectorCount = 0;
    uint64_t byteOffset = 0;
    uint64_t byteSize = 0;
    uint32_t lvzHeaderOffset = 0;
    uint32_t chunkIdent = 0;
    bool usesLvzChunkHeader = false;
    std::string name;
    std::vector<std::string> textureNames;
};

struct CWorldConditionalMembership {
    uint32_t sectorIndex = 0;
    uint8_t selector = 0;
    uint8_t state = 0;
};

struct CWorldPlacement {
    uint32_t resourceIndex = 0;
    uint32_t iplId = 0;
    uint32_t iplRaw = 0;
    uint32_t sectorIndex = 0;
    uint32_t sectorX = 0;
    uint32_t sectorY = 0;
    uint32_t passIndex = 0;
    uint64_t imgOffset = 0;
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float boundX = 0.0f;
    float boundY = 0.0f;
    float boundZ = 0.0f;
    float boundRadius = 1.0f;
    float scaleX = 1.0f;
    float scaleY = 1.0f;
    float scaleZ = 1.0f;
    float matrix[16] = {};
    std::string passName;
    bool compiledSectorVisibility = false;
    bool nativeSectorSelection = false;
    std::vector<uint32_t> visibilitySectors;
    std::vector<CWorldConditionalMembership> conditionalVisibilitySectors;
    uint32_t nativeInstanceIndex = UINT32_MAX;
    uint32_t nativePoolHeader = 0;
    uint32_t nativePoolIndex = UINT32_MAX;
    uint32_t nativeEntityFlags = 0;
    uint32_t nativeEntityFlags2 = 0;
    uint16_t nativeModelFlags = 0;
    uint8_t nativeArea = 0;
    uint8_t nativeLevel = 0;
    uint8_t nativeAtomicIndex = 0;
    bool nativeVisible = true;
    bool nativeAreaRestricted = true;
    bool nativeTimePartnerResident = false;
    CNativeModelTime nativeModelTime;
    float nativeMinDrawDistance = 0;
    float nativeDrawDistance = 0;

};

// # CPU copy of the decoded stream vertex, shared by the colour and shadow passes.
struct CWorldMeshVertex {
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float u = 0.0f;
    float v = 0.0f;
    uint8_t red = 255, green = 255, blue = 255, alpha = 255;
    bool hasPrelight = false;
    float nx=0, ny=0, nz=0;
    std::array<uint8_t, 4> ps2Color{128, 128, 128, 128};
    bool hasPs2Color = false;
    float ps2Nx=0, ps2Ny=0, ps2Nz=0;
};

struct CWorldMeshTriangle {
    uint32_t a = 0;
    uint32_t b = 0;
    uint32_t c = 0;
    uint32_t textureId = 0xFFFFFFFFu;
    uint32_t pspStripIndex = UINT32_MAX;
};

struct CWorldPspStripState {
    float textureLodSlope = 1.0f;
    bool cullBackFaces = false;
    bool depthCenterOffset = false;
    bool modelSlope = false;
};

struct CWorldMesh {
    uint32_t sectorIndex = 0;
    uint32_t resourceIndex = 0;
    // # Retail AERA Resource[] identifies the original CBaseModelInfo entry. Other WRLD resource namespaces do not imply a model-info identity.
    int32_t nativeModelInfoId = -1;
    uint64_t rawOffset = 0;
    uint64_t textureScopeOffset = uint64_t(-1);
    bool textureScopeInImg = true;
    int32_t textureScopeCellX = 0;
    int32_t textureScopeCellY = 0;
    bool hasTextureScopeCell = false;
    bool emptyGeometry = false;
    bool nativeVegetation = false;
    bool nativeAlphaTest = false;
    bool nativeAlphaBlend = false;
    bool nativeHasNormals = false;
    float nativeMaterialEffect = 0.0f;

    CMeshBounds bounds;
    uint32_t materialCount = 0;
    CSharedBuffer<CWorldMeshVertex> vertices;
    CSharedBuffer<CWorldMeshTriangle> triangles;
    std::vector<CWorldPspStripState> pspStrips;
    std::shared_ptr<const CWorldMesh> roundedTrunk;
    std::shared_ptr<const CWorldMesh> grassTerrain;
    CMeshBounds grassBounds;
    struct GrassRest {
        float x,y,z,nx,ny,nz,ps2Nx,ps2Ny,ps2Nz;
    };
    std::vector<GrassRest> grassRest;
    bool grassTessellated = false;
    std::set<uint32_t> preparedGrassMaterials;
    bool hasPreparedGrass(uint32_t material) const {
        return grassTessellated && preparedGrassMaterials.count(material)!=0;
    }

    template<class Point>
    const CWorldMesh& forVegetationDraw(bool ultra,const CWorldPlacement& placement,
        const Point& eye,bool ultraHigh=false,float* grassWeight=nullptr) const {
        if(grassWeight)*grassWeight=1.f;
        if(ultraHigh&&grassTerrain&&grassTerrain->grassBounds.valid) {
            const auto& box=grassTerrain->grassBounds;
            const auto& m=placement.matrix;
            const std::array<double,3> camera{eye.x,eye.y,eye.z};
            double distanceSquared=0;
            for(int axis=0;axis<3;++axis) {
                double lower=m[12+axis],upper=lower;
                for(int col=0;col<3;++col) {
                    const double a=box.minimum[col]*m[col*4+axis],b=box.maximum[col]*m[col*4+axis];
                    lower+=std::min(a,b);upper+=std::max(a,b);
                }
                const double distance=std::max({lower-camera[axis],camera[axis]-upper,0.0});
                distanceSquared+=distance*distance;
            }
            if(distanceSquared<48.0*48.0) {
                if(grassWeight) {
                    const float t=std::clamp(float((48.-std::sqrt(distanceSquared))/22.),0.f,1.f);
                    *grassWeight=t*t*(3.f-2.f*t);
                }
                return *grassTerrain;
            }
        }
        if(ultra&&roundedTrunk) {
            const double x=eye.x-placement.boundX,y=eye.y-placement.boundY,z=eye.z-placement.boundZ;
            const double range=100.0+std::max(0.f,placement.boundRadius);
            if(x*x+y*y+z*z<range*range)return *roundedTrunk;
        }
        return *this;
    }
};

struct CDynamicGeometry {
    struct Part {
        CWorldMesh mesh;
        bool transparent = false;
    };
    std::array<float,3> scale{}, offset{};
    std::vector<Part> parts;
};

struct CDirectTextureResource {
    uint32_t index = 0;
    uint32_t headerOffset = 0;
    uint32_t dataOffset = 0;
    uint32_t rasterFlags = 0;
    uint16_t widthHalf = 0;
    uint16_t formatFlags = 0;
    int width = 0;
    int height = 0;
    int bpp = 0;
    int32_t materialId = -1;
    bool unambiguousMaterialBinding = false;
    bool storedInImg = false;
    uint8_t pspWorldUvModes = 0;
    uint32_t baseOffset = 0;
    uint32_t scopeSectorIndex = 0xFFFFFFFFu;
    int32_t scopeCellX = 0;
    int32_t scopeCellY = 0;
    bool hasScopeCell = false;
    uint32_t storageBytes = 0;
    bool legacyRaw4bpp = false;
    bool pspRaster = false;
    bool pspClampU = false;
    bool pspClampV = false;
    std::string source;
    std::string name;
    CSharedBuffer<uint8_t> rgba;
    CSharedBuffer<RgbaMipLevel> mipLevels;
    CSharedBuffer<uint8_t> ps2Alpha;
    bool ps2FiveBitColor = false;
};

inline size_t DirectTextureDecodedBytes(const CDirectTextureResource& texture) {
    size_t bytes = rgbaDecodedByteTotal(texture.rgba.size(), texture.ps2Alpha.size());
    for (const auto& level : texture.mipLevels)
        bytes = rgbaDecodedByteTotal(bytes, rgbaMipLevelDecodedBytes(level));
    return bytes;
}

inline bool SameDirectTextureImage(
    const CDirectTextureResource& first, const CDirectTextureResource& second) {
    if (first.width != second.width || first.height != second.height || first.rgba != second.rgba ||
        first.ps2Alpha != second.ps2Alpha || first.ps2FiveBitColor != second.ps2FiveBitColor ||
        first.pspRaster != second.pspRaster || first.pspClampU != second.pspClampU ||
        first.pspClampV != second.pspClampV || first.mipLevels.size() != second.mipLevels.size()) return false;
    for (size_t level = 0; level < first.mipLevels.size(); ++level) {
        const auto& a = first.mipLevels[level];
        const auto& b = second.mipLevels[level];
        if (a.width != b.width || a.height != b.height || a.rgba != b.rgba ||
            a.ps2Alpha != b.ps2Alpha || a.ps2FiveBitColor != b.ps2FiveBitColor) return false;
    }
    return true;
}

inline bool leedsBuildNativePs2Rgba(const CDirectTextureResource& texture,
    std::vector<uint8_t>& nativeRgba, std::string& errorMessage) {
    return leedsBuildNativePs2Rgba(texture.rgba.data(), texture.rgba.size(),
        texture.ps2Alpha.data(), texture.ps2Alpha.size(), texture.ps2FiveBitColor,
        nativeRgba, errorMessage);
}

struct CWorldPlacementRange {
    const std::vector<uint32_t>* indices = nullptr;
    size_t count = 0;
    size_t operator[](size_t position) const { return indices ? (*indices)[position] : position; }
};

struct CWorldSector {
    bool hasPspDrawList = false;
    std::vector<uint32_t> pspDrawList;
    bool conditional=false;
    uint8_t swapGroup=0,swapState=0;
    uint32_t sectorIndex = 0;
    uint32_t sectorX = 0;
    uint32_t sectorY = 0;
    uint32_t headerOffset = 0;
    uint64_t imgOffset = 0;
    uint64_t byteSize = 0;
    float originX = 0.0f;
    float originY = 0.0f;
    float originZ = 0.0f;
};

struct CImgResourceRow {
    uint32_t sectorIndex = 0;
    uint32_t sectorX = 0;
    uint32_t sectorY = 0;
    uint32_t rowIndex = 0;
    uint32_t resourceId = 0;
    uint64_t tableOffset = 0;
    uint64_t payloadOffset = 0;
    uint64_t payloadSize = 0;
    int32_t secondaryId = -1;
    std::string layout;
    bool usedByPlacement = false;
    bool decodedAsMesh = false;
};

struct CResourceResolution {
    uint32_t sectorIndex = 0;
    uint32_t sectorX = 0;
    uint32_t sectorY = 0;
    uint32_t resourceId = 0;
    uint32_t placementCount = 0;
    uint32_t candidateCount = 0;
    uint64_t payloadOffset = 0;
    // # Resolution source plus verification state, such as "same-sector verified", "official AERA", "conflict", or "missing".
    std::string source;
};

enum class eImgKind {
    None,
    LvzPair,
    ClassicDir,
    Ps2StoriesRaw,
    PspStoriesRaw,
};

class CArchiveBrowser {
public:
    static bool nativeSceneryUsesAnyModel(const CDtzArchive& dtz,const std::set<uint32_t>& models);
    bool loadNativeScenery(const CDtzArchive& dtz, CNativeSceneryReport& report, std::string& errorMessage);
    size_t applyVerifiedVcsWorldNames(const CDtzArchive& dtz);
    bool hasNativeScenery() const { return nativeScenery; }
    const CWorldMesh& originalSceneryMesh(size_t resource) const;
    void synchronizeNativeSceneryTransforms(const CWorld& world);
    static bool nativePlacementVisible(const CWorldPlacement& placement, float distance, uint8_t area, float lodMultiplier = 1.0f);
    bool loadImgFromFile(const std::wstring& imgPath, std::string& errorMessage);
    bool loadDirWithCompanionImg(const std::wstring& dirPath, std::string& errorMessage);
    static bool autoFindCompanionLvzForImg(const std::wstring& imgPath, std::wstring& outLvzPath);
    static std::filesystem::path resolveLvzCompanionImg(const std::filesystem::path& lvzPath,
        std::filesystem::path* effectiveLvz = nullptr);
    bool loadLvzWithCompanionImg(const std::wstring& lvzPath, std::string& errorMessage);

    const std::vector<CArchiveEntry>& entries() const;
    const std::vector<CWorldPlacement>& placements() const;
    uint64_t viewerPlacementRevision() const { return worldViewerRevision; }
    uint32_t nativeWorldMasterOffset(bool includeVcs=false) const;
    bool decodeDynamicModel(uint32_t model,CDynamicGeometry& geometry,std::string& error) const;
    bool setPlacementVisibility(size_t placementIndex,bool visible);
    void clearScriptPlacementVisibility() {hiddenScriptPlacements.clear();}
    bool setPlacementTransform(size_t placementIndex,const std::array<float,16>& matrix);
    const std::vector<CWorldSector>& sectors() const;
    const std::vector<CBuildingSwap>& buildingSwaps() const {return worldBuildingSwaps;}
    void resetBuildingSwaps();
    void setBuildingSwap(uint32_t hash,uint32_t state);
    void setBuildingSwapGroup(uint32_t group,uint32_t state);
    std::vector<bool> visibleSectors(bool scripted=true) const;
    bool hasAuthoredSectorLod() const {return compiledSectorLod;}
    std::vector<bool> visibleSectorsAt(float x,float y,bool scripted=true,int radius=0) const;
    uint32_t authoredSectorLevel() const;
    CWorldPlacementRange placementRange(const std::vector<bool>& visible) const;
    bool placementEnabled(const CWorldPlacement& placement,float hour) const;
    bool worldStreamingComplete(float hour) const;
    static bool placementVisible(const CWorldPlacement& placement,const std::vector<bool>& sectors);
    bool placementVisible(const CWorldPlacement& placement,const std::vector<bool>& sectors,float hour) const;
    static bool placementInSector(const CWorldPlacement& placement,uint32_t sector);
    const std::vector<CWorldMesh>& worldMeshes() const;
    bool setPlacementModelSwap(size_t placementIndex,size_t meshIndex);
    const CWorldMesh* placementModelSwap(size_t placementIndex) const;
    const std::vector<uint32_t>& masterMeshResourceIds() const;
    const std::vector<CDirectTextureResource>& directTextures() const;
    const std::vector<CImgResourceRow>& imgResourceRows() const;
    const std::vector<CResourceResolution>& resourceResolutions() const;
    const std::wstring& imgPath() const;
    const std::vector<uint8_t>& lvzBytes() const;
    const std::vector<uint8_t>& imgBytes() const;
    const std::wstring& lvzPath() const;
    bool wasCompressedLvzInput() const { return compressedLvzInput; }
    bool hasLvzContext() const;
    bool hasImgContext() const;
    uint64_t imgFileSize() const;
    std::string levelSummary() const;
    eImgKind imgKind() const;
    bool isPs2StoriesRawImg() const;
    bool isPspStoriesRawImg() const;
    bool isStoriesRawImg() const { return isPs2StoriesRawImg() || isPspStoriesRawImg(); }
    bool hasClassicDirContext() const;

    bool extractEntryBytes(size_t index, std::vector<uint8_t>& outBytes, std::string& errorMessage) const;
    std::string resourceDisplayName(uint32_t resourceId) const;
    bool findEntryByStemAndExtension(const std::wstring& stem, const std::initializer_list<std::wstring>& extensions, size_t& outIndex) const;

private:
    bool nativeScenery = false;
    std::wstring currentImgPath;
    std::wstring currentLvzPath;
    uint64_t currentImgSize = 0;
    std::string currentLevelSummary;
    std::string worldPacketError;
    eImgKind currentImgKind = eImgKind::None;
    bool compressedLvzInput = true;
    std::vector<uint8_t> currentLvzBytes;
    std::vector<uint8_t> currentImgBytes;
    std::vector<CArchiveEntry> archiveEntries;
    std::vector<CWorldPlacement> worldPlacements;
    uint64_t worldViewerRevision = 0;
    std::vector<CWorldSector> worldSectors;
    struct WarehouseRows {
        size_t shell = SIZE_MAX;
        size_t glass = SIZE_MAX;
        size_t exterior = SIZE_MAX;
    };
    std::map<uint32_t, WarehouseRows> warehouseRows;
    bool compiledSectorLod=false;
    std::vector<CBuildingSwap> worldBuildingSwaps;
    struct WorldSwapCondition {uint8_t selector=0,state=0;};
    std::map<uint32_t,WorldSwapCondition> placementConditions;
    std::set<uint64_t> decodedWorldMeshKeys;
    std::array<uint32_t,256> worldSwapGroups{};
    int32_t activeSwapSector=-1;
    std::vector<CWorldMesh> worldMeshCache;
    std::map<size_t,size_t> placementModelSwaps;
    std::set<size_t> hiddenScriptPlacements;
    std::map<size_t,CWorldPlacement> originalScriptPlacements;
    size_t nativeDynamicBasePlacementCount=SIZE_MAX,nativeDynamicBaseMeshCount=SIZE_MAX;
    std::vector<uint32_t> masterMeshResourceIdCache;
    std::vector<CDirectTextureResource> directTextureCache;
    std::vector<CImgResourceRow> imgResourceRowCache;
    std::vector<CResourceResolution> resourceResolutionCache;
    std::map<uint64_t, std::string> archiveNameOverrides;
    std::map<uint32_t, std::string> masterResourceNameOverrides;
    std::map<uint32_t, std::string> verifiedWorldResourceNames;
    bool placementWorldConditionsEnabled(const CWorldPlacement& placement, float hour, bool clockOnly) const;
    bool swapConditionEnabled(const WorldSwapCondition& condition,float hour) const;

    static bool autoFindCompanionImgForLvz(const std::wstring& lvzPath, std::wstring& outImgPath);
    bool readWholeFile(const std::wstring& path, std::vector<uint8_t>& outBytes, std::string& errorMessage) const;
    bool inflateLvzBytes(const std::vector<uint8_t>& packed, std::vector<uint8_t>& unpacked, std::string& errorMessage) const;
    bool buildEntriesFromLvzAndImg(std::string& errorMessage);
    bool buildEntriesFromClassicDir(const std::vector<uint8_t>& dirBytes, std::string& errorMessage);
    bool buildEntriesFromRawStoriesImg(std::string& errorMessage);
    void buildWorldSectorsAndPlacements();
    void buildWorldMeshes();
    void prepareCompiledTrunks();
    void prepareCompiledGrass(const CWorld* world=nullptr);
    void buildDirectTexturesFromLvz();
    void clear();
};
