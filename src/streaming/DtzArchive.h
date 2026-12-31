// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include "World.h"
#include "ModelInfo.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <map>
#include <memory>
#include <unordered_map>

enum class eDtzGameVariant { Unknown, Vcs = 2 };

struct CDtzHeaderField {
    std::string name;
    uint32_t offset = 0;
    uint32_t value = 0;
    std::string note;
};

struct CDtzSectorRecord {
    uint32_t recordOffset = 0;
    uint32_t startOffset = 0;
    uint32_t countOffset = 0;
    uint32_t startSector = 0;
    uint32_t sectorCount = 0;
    std::string source;
    std::string resourceName;
    std::string note;
};

struct CDtzResourceHint {
    std::string name;
    uint32_t offset = 0;
    uint32_t size = 0;
    std::string note;
};

struct CDtzDirEntry {
    uint32_t dirIndex = 0;
    uint32_t streamingIndex = 0xFFFFFFFFu;
    uint32_t startSector = 0;
    uint32_t sectorCount = 0;
    uint32_t matchedDtzSectorCount = 0;
    uint64_t byteOffset = 0;
    uint64_t byteLength = 0;
    uint64_t availableBytes = 0;
    bool countDiffersFromCompanionDir = false;
    bool fullyBackedByImg = false;
    // # Native table type and physical read range are independent of the saved DTZ allocation. A verified companion recovery never rewrites that table.
    bool imageRangeMismatch = false;
    std::string expectedExtension;
    std::string detectedExtension;
    std::string name;
    uint32_t startStorageOffset = 0xFFFFFFFFu;
    uint32_t countStorageOffset = 0xFFFFFFFFu;
    uint32_t nameStorageOffset = 0xFFFFFFFFu;
    uint32_t nameStorageLength = 0u;
    bool nameStoredAsHash = false;
    bool nameStoredAsSplitExtension = false;
    std::vector<size_t> matchingRecordIndices;
};

struct CDtz2dfxEffect {
    uint32_t index = 0;
    uint32_t rowOffset = 0;
    float localX = 0.0f;
    float localY = 0.0f;
    float localZ = 0.0f;
    float positionW = 0.0f;
    uint8_t red = 255;
    uint8_t green = 255;
    uint8_t blue = 255;
    uint8_t alpha = 255;
    uint8_t effectType = 0;

    // # Corona draw distance and lamp range are separate values in the DTZ.
    float coronaFarClip = 0.0f;
    float pointLightRange = 0.0f;
    float coronaSize = 0.0f;
    float shadowSize = 0.0f;
    uint8_t lightType = 0;
    uint8_t roadReflection = 0;
    uint8_t flareType = 0;
    uint8_t shadowIntensity = 0;
    uint8_t flags = 0;
    uint32_t coronaTexturePointer = 0;
    uint32_t shadowTexturePointer = 0;
    std::string coronaTextureName;
    std::string shadowTextureName;

    int32_t particleSubtype = 0;
    float directionX = 0.0f;
    float directionY = 0.0f;
    float directionZ = 0.0f;
    float particleScale = 0.0f;
    uint8_t attractorSubtype = 0;
    uint8_t attractorProbability = 0;
    float pedRotationX = 0.0f;
    float pedRotationY = 0.0f;
    float pedRotationZ = 0.0f;
    uint8_t pedSubtype = 0;

    int32_t modelIndex = -1;
    uint32_t modelHash = 0;
    uint32_t modelInfoOffset = 0;
    uint8_t modelType = 0;
    uint32_t modelEffectIndex = 0;
    std::string modelName;
    bool hasModelAssociation = false;
    bool isLight = false;
    bool valid = false;
};

struct CDtz2dfxWorldInstance {
    uint32_t index = 0;
    uint32_t effectIndex = 0;
    uint32_t entityOffset = 0;
    uint32_t poolIndex = 0;
    std::string poolName;
    uint8_t poolFlag = 0;
    int32_t modelIndex = -1;
    int32_t secondaryModelIndex = -1;
    uint8_t level = 0;
    uint8_t area = 0;
    uint32_t poolHeader = 0;
    uint16_t lightPhase = 0;
    bool nativeProcessLights = true;

    float rightX = 1.0f;
    float rightY = 0.0f;
    float rightZ = 0.0f;
    float upX = 0.0f;
    float upY = 1.0f;
    float upZ = 0.0f;
    float atX = 0.0f;
    float atY = 0.0f;
    float atZ = 1.0f;
    float entityX = 0.0f;
    float entityY = 0.0f;
    float entityZ = 0.0f;
    float worldX = 0.0f;
    float worldY = 0.0f;
    float worldZ = 0.0f;
    bool valid = false;
};

struct CDtzDataBlock {
    std::string name;
    std::string parser;
    uint32_t headerOffset = 0;
    uint32_t offset = 0;
    uint32_t inferredEnd = 0;
    uint32_t size = 0;
    uint32_t rowSize = 0;
    uint32_t rowCount = 0;
    bool editable = false;
    std::string note;
};

struct CDtzDataField {
    bool hasLimits = false;
    double minimum = 0, maximum = 0;
    size_t blockIndex = 0;
    uint32_t rowIndex = 0;
    uint32_t absoluteOffset = 0;
    uint32_t relativeOffset = 0;
    uint32_t size = 0;
    std::string blockName;
    std::string rowLabel;
    std::string name;
    std::string type;
    std::string valueText;
    std::string note;
    bool editable = false;
};

class CDtzArchive {
public:
    bool extractNativeAnimationBank(const std::vector<std::string>& names,std::vector<uint8_t>& bytes,std::string& error) const;

    bool loadFromFile(const std::wstring& filePath, std::string& errorMessage, bool loadCompanion = true);
    bool loadCompanionDir(const std::wstring& filePath, std::string& errorMessage);
    bool loadCompanionImg(const std::wstring& filePath, std::string& errorMessage);
    // # Valid until the companion IMG or its allocation is modified.
    bool viewDirEntryBytes(size_t dirEntryIndex, std::string_view& bytes, std::string& errorMessage) const;
    bool extractDirEntryBytes(size_t dirEntryIndex, std::vector<uint8_t>& bytes, std::string& errorMessage) const;
    bool findModelDirEntryByModelId(uint32_t modelId, size_t& outIndex, std::string& outName) const;
    bool findModelIdByName(const std::string& name, uint32_t& modelId) const;
    eNativeModelInfoType nativeModelInfoType(uint32_t modelId) const {
        return ReadDtzModelInfoType(unpackedBytes(), modelId);
    }
    std::vector<int32_t> findModelIdsByNames(const std::vector<std::string>& names) const;
    bool findDirEntryByStemAndExtension(const std::wstring& stem, const std::vector<std::wstring>& extensions, size_t& outIndex) const;

    const std::vector<CDtzHeaderField>& headerFields() const;
    const std::vector<CDtzSectorRecord>& sectorRecords() const;
    const std::vector<CDtzResourceHint>& resourceHints() const;
    const std::vector<CDtzDirEntry>& dirEntries() const;
    const std::vector<CDtzDataBlock>& dataBlocks() const;
    const std::vector<CDtzDataField>& dataFields() const;
    const std::vector<CDtz2dfxEffect>& leeds2dfxEffects() const;
    const std::vector<CDtz2dfxWorldInstance>& leeds2dfxWorldInstances() const;
    const std::vector<uint8_t>& unpackedBytes() const;
    CWorld& nativeWorld();
    const CWorld& nativeWorld() const;
    void bindScriptCollisionWorld(const CScriptWorld* environment);
    bool ensureNativeCollision(const CVector& point,std::string& error);
    void resetBuildingSwaps();
    bool replaceBuildingModel(uint64_t worldKey,uint32_t model);
    bool setNativeInstanceTransform(uint64_t worldKey,const std::array<float,16>& matrix);
    size_t applyBuildingSwaps(const std::vector<CBuildingSwap>& swaps,
        const std::map<uint32_t,int32_t>& states,std::set<uint32_t>* changedModelIds=nullptr);
    const std::wstring& sourcePath() const;
    const std::wstring& companionDirPath() const;
    const std::wstring& companionImgPath() const;
    uint64_t companionImgSize() const;
    const std::string& companionStatus() const { return companionImageStatus; }
    bool companionMatches() const { return hasCompanionImg() && !companionImageMismatch; }
    uint64_t contentRevision() const {return contentGeneration;}
    std::filesystem::path resolveGameFile(const std::string& retailName,
        const std::filesystem::path& fallback = {}) const;
    bool wasCompressedInput() const;
    bool hasCompanionDir() const;
    bool hasCompanionImg() const;
    eDtzGameVariant gameVariant() const;
    bool isPsp() const { return nativePsp; }
    size_t unbackedStreamCount() const;

private:
    struct OriginalUnbackedRange {
        uint32_t streamingIndex, startOffset, countOffset, count;
        int64_t relativeToImgEnd;
    };
    std::vector<OriginalUnbackedRange> originalUnbackedRanges;
    void rememberOriginalUnbackedRanges();
    CWorld nativeWorldData;
    void rebuildNativeWorld();
    std::wstring path;
    std::wstring dirPath;
    std::wstring imgPath;
    std::vector<uint8_t> unpackedData;
    std::vector<CDtzHeaderField> headers;
    std::vector<CDtzSectorRecord> records;
    std::vector<CDtzResourceHint> hints;
    std::vector<CDtzDirEntry> dirMap;
    std::vector<CDtzDirEntry> externalDirMap;
    std::vector<CDtzDataBlock> dataBlocksCache;
    std::vector<CDtzDataField> dataFieldsCache;
    std::vector<CDtz2dfxEffect> leeds2dfxEffectsCache;
    std::vector<CDtz2dfxWorldInstance> leeds2dfxWorldInstancesCache;
    std::vector<uint8_t> dirRawData;
    std::vector<uint8_t> imgRawData;
    std::string companionImageStatus;
    bool companionImageMismatch = false;
    bool companionDirStale = false;
    bool compressedInput = false;
    eDtzGameVariant detectedGameVariant = eDtzGameVariant::Unknown;
    bool nativePsp = false;
    std::map<uint32_t, std::string> explicitStreamNames;

    bool parse(std::string& errorMessage, bool rebuildDirectory = true);
    void rebuildSectorRecords();
    void rebuildDirMatches(bool initialLoad = false);
    void validateCompanionImageRanges();
    void rebuildDataBlocksAndFields();
    void rebuildLeeds2dfxEffects();
    void rebuildLeeds2dfxWorldInstances();
    void tryAutoLoadCompanionImg();
    uint64_t contentGeneration=0;
    std::unordered_map<uint32_t, size_t> modelDirectoryByStreamingId;
    std::unordered_map<uint32_t, size_t> modelDirectoryByNameHash;
};
