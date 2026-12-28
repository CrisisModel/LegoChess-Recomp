#pragma once

#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <algorithm>

namespace lc {

struct ResEntry {
    std::string path;
    uint32_t size = 0;
    uint32_t offset = 0;
};

class ResArchive {
public:
    bool open(const std::string& filePath) {
        m_filePath = filePath;
        std::ifstream f(filePath, std::ios::binary | std::ios::ate);
        if (!f) return false;
        std::streamsize totalSize = f.tellg();
        if (totalSize < 4) return false;
        f.seekg(0, std::ios::beg);

        uint32_t dirOffset = 0;
        f.read(reinterpret_cast<char*>(&dirOffset), 4);
        if (dirOffset >= static_cast<uint32_t>(totalSize)) return false;

        size_t tableSize = static_cast<size_t>(totalSize) - dirOffset;
        std::vector<uint8_t> table(tableSize);
        f.seekg(dirOffset, std::ios::beg);
        f.read(reinterpret_cast<char*>(table.data()), tableSize);

        m_entries.clear();
        m_byLowerPath.clear();
        walk(table, 0, "");
        return true;
    }

    const std::vector<ResEntry>& entries() const { return m_entries; }

    bool readFile(const std::string& virtualPath, std::vector<uint8_t>& out) const {
        std::string key = toLower(normalize(virtualPath));
        auto it = m_byLowerPath.find(key);
        if (it == m_byLowerPath.end()) return false;
        const ResEntry& e = m_entries[it->second];
        std::ifstream f(m_filePath, std::ios::binary);
        if (!f) return false;
        f.seekg(e.offset, std::ios::beg);
        out.resize(e.size);
        f.read(reinterpret_cast<char*>(out.data()), e.size);
        return static_cast<bool>(f);
    }

private:
    static std::string normalize(std::string s) {
        std::replace(s.begin(), s.end(), '\\', '/');
        return s;
    }

    static std::string toLower(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    }

    void walk(const std::vector<uint8_t>& table, uint32_t off, const std::string& prefix) {
        while (off != 0xFFFFFFFFu && off + 21 <= table.size()) {
            uint32_t child, sib, isDir, size, dataOff;
            std::memcpy(&child,   table.data() + off + 0,  4);
            std::memcpy(&sib,     table.data() + off + 4,  4);
            std::memcpy(&isDir,   table.data() + off + 8,  4);
            std::memcpy(&size,    table.data() + off + 12, 4);
            std::memcpy(&dataOff, table.data() + off + 16, 4);

            size_t nameStart = off + 20;
            size_t nameEnd = nameStart;
            while (nameEnd < table.size() && table[nameEnd] != 0) ++nameEnd;
            std::string name(reinterpret_cast<const char*>(table.data() + nameStart), nameEnd - nameStart);
            std::string full = prefix.empty() ? name : (prefix + "/" + name);

            if (isDir) {
                walk(table, child, full);
            } else {
                ResEntry e{full, size, dataOff};
                m_byLowerPath[toLower(normalize(full))] = m_entries.size();
                m_entries.push_back(std::move(e));
            }
            off = sib;
        }
    }

    std::string m_filePath;
    std::vector<ResEntry> m_entries;
    std::unordered_map<std::string, size_t> m_byLowerPath;
};

} // namespace lc
