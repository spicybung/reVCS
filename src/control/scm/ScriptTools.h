// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "ScriptFile.h"
#include "src/control/OpcodePlatform.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

enum class eScmOperandKind {
    Integer, Float, Text, Local, Global, LocalArray, GlobalArray, FunctionHeader
};

enum class eScmValueFormat { Automatic, Integer, Float, Text, Reference, Target };

struct CScmOperandView {
    size_t offset = 0;
    size_t size = 0;
    uint8_t encoding = 0;
    eScmOperandKind kind = eScmOperandKind::Integer;
    int32_t bits = 0;
    uint16_t variable = 0;
    uint8_t indexVariable = 0;
    uint8_t arrayCount = 0;
    bool branch = false;
    bool hasTarget = false;
    size_t target = 0;
    bool editable = true;
    std::string text;
    std::string value;
    std::string description;
};

struct CScmInstructionView {
    size_t offset = 0;
    size_t end = 0;
    uint16_t opcode = 0;
    bool inverted = false;
    bool valid = false;
    std::string definition;
    std::string text;
    std::string hex;
    std::string diagnostic;
    std::vector<CScmOperandView> operands;
};

struct CScmScope {
    int mission = -1;
    size_t begin = 0;
    size_t end = 0;
    std::string name;
    std::string scriptName;
    std::string category;
};

struct CScmReference {
    size_t scope = 0;
    size_t instruction = 0;
    size_t operand = 0;
    std::string text;
};

struct CScmChange {
    size_t offset = 0;
    std::vector<uint8_t> before;
    std::vector<uint8_t> after;
};

class CScriptReader {
public:
    bool load(const std::filesystem::path& path, std::string& error,
        eVcsOpcodePlatform platform = eVcsOpcodePlatform::Ps2);
    bool load(const CScriptFile& source, std::string& error,
        eVcsOpcodePlatform platform = eVcsOpcodePlatform::Ps2);
    bool loadFragment(const std::vector<uint8_t>& bytes, eScmDialect dialect,
        const std::string& name, std::string& error,
        eVcsOpcodePlatform platform = eVcsOpcodePlatform::Ps2);
    void clear();

    bool loaded() const { return !original.empty(); }
    bool dirty() const;
    eScmDialect dialect() const { return gameDialect; }
    eVcsOpcodePlatform vcsOpcodePlatform() const { return gameVcsOpcodePlatform; }
    const CScmHeader& header() const { return nativeHeader; }
    const std::filesystem::path& sourcePath() const { return openedPath; }
    const std::string& originalSha256() const { return sourceFingerprint; }
    const std::vector<uint8_t>& originalBytes() const { return original; }
    const std::vector<uint8_t>& bytes() const { return working; }
    const std::vector<CScmScope>& scopes() const { return scriptScopes; }
    size_t selectedScope() const { return currentScope; }
    const std::vector<CScmInstructionView>& instructions() const { return decoded; }
    const std::vector<std::string>& diagnostics() const { return scopeDiagnostics; }
    bool selectScope(size_t index, std::string& error);
    bool selectOffset(size_t offset, std::string& error);
    std::vector<size_t> find(const std::string& query) const;
    std::vector<CScmReference> referencesTo(size_t target) const;
    std::vector<CScmReference> variableReferences(bool global, uint16_t slot,
        bool allScopes = true) const;

    bool editOperand(size_t instructionOffset, size_t operandIndex,
        const std::string& value, eScmValueFormat format, std::string& error);
    bool canUndo() const { return !undoHistory.empty(); }
    bool canRedo() const { return !redoHistory.empty(); }
    bool undo(std::string& error);
    bool redo(std::string& error);
    void revert();
    std::vector<CScmChange> changes() const;
    bool validate(std::vector<std::string>& issues) const;

    std::string disassembly(bool allScopes = false) const;
    bool exportDisassembly(const std::filesystem::path& path, bool allScopes,
        std::string& error) const;
    bool saveCopy(const std::filesystem::path& path, std::string& error) const;
    std::string patchText() const;
    bool applyPatchText(const std::string& text, std::string& error);
    bool exportPatch(const std::filesystem::path& path, std::string& error) const;
    bool importPatch(const std::filesystem::path& path, std::string& error);

private:
    struct Edit {
        size_t scope = 0;
        std::vector<CScmChange> changes;
    };
    std::filesystem::path openedPath;
    CScmHeader nativeHeader;
    eScmDialect gameDialect = eScmDialect::Unknown;
    eVcsOpcodePlatform gameVcsOpcodePlatform = eVcsOpcodePlatform::Ps2;
    std::string sourceFingerprint;
    std::vector<uint8_t> original, working;
    std::vector<CScmScope> scriptScopes;
    size_t currentScope = 0;
    size_t modifiedBytes = 0;
    std::vector<CScmInstructionView> decoded;
    std::vector<std::string> scopeDiagnostics;
    std::vector<Edit> undoHistory, redoHistory;

    void decodeSelected();
    bool commit(Edit edit, std::string& error);
    bool checkChanges(const std::vector<CScmChange>& edits, std::string& error) const;
};
