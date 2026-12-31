// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

class CGxtFile;

enum class eScmDialect { Unknown, Vcs = 2 };

struct CScmHeader {
    bool valid = false;
    char targetGame = 0;
    eScmDialect dialect = eScmDialect::Unknown;
    uint32_t mainScriptSize = 0;
    uint32_t largestMissionScriptSize = 0;
    uint32_t mainScriptOffset = 0;
    uint32_t globalVariableBytes = 0;
    uint32_t saveVariableCount = 0;
    uint32_t objectCount = 0;
    uint16_t trueGlobalCount = 0;
    uint16_t mostGlobalCount = 0;
    uint16_t missionCount = 0;
    uint16_t exclusiveMissionCount = 0;
    uint32_t missionTableOffset = 0;
};

struct CScmMission {
    int id = -1;
    std::string label;
    std::string name;
    std::string scriptName, textTable, category;
    size_t sourceBegin = 0;
    size_t sourceEnd = 0;
    std::string source;
    uint32_t binaryOffset = 0;
    uint32_t binarySize = 0;
    bool hasBinaryRange = false;
};

class CScriptFile {
public:
    bool loadFromFile(const std::wstring& filePath, std::string& errorMessage, bool loadNearbyText = true);
    bool setDecompiledSource(const std::string& text, const std::string& mode, std::string& errorMessage);
    bool replaceMissionSource(size_t missionIndex, const std::string& text, std::string& errorMessage);
    bool applyMissionNamesFile(const std::wstring& filePath, std::string& errorMessage);

    void applyRetailMissionTitles(const CGxtFile& text);

    const std::wstring& sourcePath() const;
    const std::vector<uint8_t>& rawBytes() const;
    const std::string& sourceText() const;
    const std::string& modeId() const;
    const CScmHeader& header() const;
    const std::vector<CScmMission>& missions() const;

    std::string scriptObjectName(int32_t reference) const {
        if(reference>=0)return {};
        const auto index=uint64_t(-int64_t(reference));
        return index<objectNames.size()?objectNames[size_t(index)]:std::string{};
    }
    bool hasNativeMissionTable() const;
    bool hasDecompiledSource() const;
    std::string missionSource(size_t missionIndex) const;
    std::vector<uint8_t> missionBinary(size_t missionIndex) const;
    std::string summaryLine() const;

private:
    std::wstring path;
    std::vector<uint8_t> data;
    std::string decompiledSource;
    std::string activeMode;
    CScmHeader nativeHeader;
    std::vector<std::string> objectNames;
    std::vector<CScmMission> nativeMissionRows;
    std::vector<CScmMission> missionRows;

    void parseNativeHeader();
    void parseMissions();
};
