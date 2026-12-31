// # spicybung 2025-2027
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once
#include <cstdint>
#include <string>
#include <vector>

enum class eGxtFormat { Stories, ChinatownWars };
enum class eGxtEncoding { Windows1252 = 1, Unicode, Windows1251, RussianStories };
struct CGxtEntry {
    std::string key;
    size_t table = 0;
    std::u16string units;
    size_t offsetField = 0;
    bool edited = false;
};
struct CGxtTable {
    std::string name;
    size_t offset = 0;
    size_t end = 0;
    size_t directoryField = 0;
    size_t dataStart = 0;
    size_t dataSize = 0;
    size_t sizeField = 0;
    std::vector<size_t> entries;
};
class CGxtFile {
public:
    bool loadFromFile(const std::wstring& path, std::string& error);
    bool load(const std::vector<uint8_t>& bytes, std::string& error);
    bool serialize(std::vector<uint8_t>& bytes, std::string& error) const;
    bool saveToFile(const std::wstring& path, std::string& error) const;
    bool setText(size_t entry, const std::u16string& text, std::string& error);
    std::u16string text(size_t entry) const;
    bool lookup(const std::string& key, const std::string& preferredTable, std::u16string& value) const;
    std::string summary() const;
    const std::vector<CGxtEntry>& entries() const { return entries_; }
    const std::vector<CGxtTable>& tables() const { return tables_; }
    const std::wstring& sourcePath() const { return path_; }
    eGxtFormat format() const { return format_; }
    eGxtEncoding encoding() const { return encoding_; }
    void setEncoding(eGxtEncoding value) { encoding_ = value; }
    bool dirty() const;
    const std::string& family() const { return family_; }
private:
    bool parse(std::string& error);
    std::vector<uint8_t> raw_;
    std::vector<CGxtEntry> entries_;
    std::vector<CGxtTable> tables_;
    std::wstring path_;
    std::string family_ = "VCS";
    eGxtFormat format_ = eGxtFormat::Stories;
    eGxtEncoding encoding_ = eGxtEncoding::Windows1252;
};
