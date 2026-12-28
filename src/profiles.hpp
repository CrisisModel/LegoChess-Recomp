#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "chess_engine.hpp"

namespace lc {

struct PlayerProfile {
    std::wstring name = L"Player";
    int age = 10;
    int pirateStage = 0;   // 0..3 (3 = all 3 Pirate levels beaten -> Pirate Cert!)
    int westernStage = 0;  // 0..3 (3 = all 3 Western levels beaten -> Western Cert!)
    bool stauntonWon = false;
    int puzzlesSolvedMask = 0;
    std::set<std::string> unlockedCutscenes; // e.g. "pirates/pawnvpawn"

    std::string narrowName() const {
        std::string s;
        for (wchar_t ch : name) {
            if (ch >= 32 && ch <= 126 && ch != '|' && ch != '=') s.push_back(static_cast<char>(ch));
        }
        if (s.empty()) s = "Player";
        return s;
    }

    int certCount() const {
        return (pirateStage >= 3 ? 1 : 0) + (westernStage >= 3 ? 1 : 0) + (stauntonWon ? 1 : 0);
    }
};

struct SaveGameMeta {
    std::string filePath;
    std::string label;
    std::string playerName;
    int theme = 0;
    int scene = 0;
    int vsAI = 1;
    int difficulty = 2;
    int campaignMode = 0;
    int campaignTheme = 1;
    int campaignStage = 0;
    int moveCount = 0;
    std::string timestamp;
};

class ProfileStore {
public:
    std::vector<PlayerProfile> profiles;
    int activeIdx = 0;

    std::string userDataDir  = "userdata";
    std::string profilesPath = "userdata\\profiles.ini";
    std::string savesDir     = "userdata\\saves";

    void setUserDataDir(const std::string& dir) {
        userDataDir  = dir;
        profilesPath = dir + "\\profiles.ini";
        savesDir     = dir + "\\saves";
    }

    PlayerProfile& current() {
        ensureNonEmpty();
        activeIdx = std::clamp(activeIdx, 0, static_cast<int>(profiles.size()) - 1);
        return profiles[activeIdx];
    }

    const PlayerProfile& current() const {
        return profiles[std::clamp(activeIdx, 0, static_cast<int>(profiles.size()) - 1)];
    }

    void ensureNonEmpty() {
        if (profiles.empty()) {
            PlayerProfile p;
            p.name = L"Player";
            profiles.push_back(p);
            activeIdx = 0;
        }
    }

    void load(const std::wstring& fallbackName = L"Player") {
        profiles.clear();
        activeIdx = 0;
        std::ifstream f(profilesPath);
        if (f) {
            std::string line;
            while (std::getline(f, line)) {
                while (!line.empty() && (line.back() == '\r' || line.back() == '\n')) line.pop_back();
                if (line.empty()) continue;
                if (line.rfind("active=", 0) == 0) {
                    activeIdx = std::atoi(line.c_str() + 7);
                    continue;
                }
                if (line.rfind("profile=", 0) == 0) {
                    std::string rest = line.substr(8);
                    std::vector<std::string> parts;
                    std::stringstream ss(rest);
                    std::string tok;
                    while (std::getline(ss, tok, '|')) parts.push_back(tok);
                    if (parts.empty() || parts[0].empty()) continue;
                    PlayerProfile p;
                    p.name.assign(parts[0].begin(), parts[0].end());
                    if (parts.size() > 1) p.age = std::clamp(std::atoi(parts[1].c_str()), 4, 99);
                    if (parts.size() > 2) p.pirateStage = std::clamp(std::atoi(parts[2].c_str()), 0, 3);
                    if (parts.size() > 3) p.westernStage = std::clamp(std::atoi(parts[3].c_str()), 0, 3);
                    if (parts.size() > 4) p.stauntonWon = (std::atoi(parts[4].c_str()) != 0);
                    if (parts.size() > 5) p.puzzlesSolvedMask = std::atoi(parts[5].c_str());
                    if (parts.size() > 6 && !parts[6].empty()) {
                        std::stringstream cs(parts[6]);
                        std::string item;
                        while (std::getline(cs, item, ',')) {
                            if (!item.empty()) p.unlockedCutscenes.insert(item);
                        }
                    }
                    profiles.push_back(std::move(p));
                }
            }
        }
        if (profiles.empty()) {
            PlayerProfile p;
            p.name = fallbackName.empty() ? L"Player" : fallbackName;
            profiles.push_back(p);
            activeIdx = 0;
        }
        activeIdx = std::clamp(activeIdx, 0, static_cast<int>(profiles.size()) - 1);
    }

    void save() const {
        std::error_code ec;
        std::filesystem::create_directories(userDataDir, ec);
        std::ofstream f(profilesPath);
        if (!f) return;
        f << "active=" << activeIdx << "\n";
        for (const auto& p : profiles) {
            f << "profile=" << p.narrowName() << "|" << p.age << "|"
              << p.pirateStage << "|" << p.westernStage << "|"
              << (p.stauntonWon ? 1 : 0) << "|" << p.puzzlesSolvedMask << "|";
            bool first = true;
            for (const auto& c : p.unlockedCutscenes) {
                if (!first) f << ",";
                f << c;
                first = false;
            }
            f << "\n";
        }
    }

    int addOrSelectProfile(const std::wstring& newName) {
        std::wstring clean;
        for (wchar_t ch : newName) {
            if (ch >= 32 && ch <= 126 && ch != L'|' && ch != L'=') clean.push_back(ch);
        }
        while (!clean.empty() && clean.front() == L' ') clean.erase(clean.begin());
        while (!clean.empty() && clean.back() == L' ') clean.pop_back();
        if (clean.empty()) clean = L"Player";

        for (size_t i = 0; i < profiles.size(); ++i) {
            if (profiles[i].name == clean) {
                activeIdx = static_cast<int>(i);
                save();
                return activeIdx;
            }
        }
        PlayerProfile p;
        p.name = clean;
        profiles.push_back(std::move(p));
        activeIdx = static_cast<int>(profiles.size()) - 1;
        save();
        return activeIdx;
    }

    bool deleteProfile(int idx) {
        if (idx < 0 || idx >= static_cast<int>(profiles.size())) return false;
        profiles.erase(profiles.begin() + idx);
        ensureNonEmpty();
        activeIdx = std::clamp(activeIdx, 0, static_cast<int>(profiles.size()) - 1);
        save();
        return true;
    }

    // ---------- Save / Load Game Slots ----------
    bool saveGame(
        const chess::Engine& eng,
        const std::string& playerName,
        int theme, int scene, bool vsAI, int difficulty,
        bool campaignMode, int campaignTheme, int campaignStage,
        std::string& outFilePath) const
    {
        namespace fs = std::filesystem;
        std::error_code ec;
        fs::create_directories(savesDir, ec);

        std::time_t now = std::time(nullptr);
        std::tm tmv{};
        localtime_s(&tmv, &now);
        char tsFile[64], tsNice[64];
        std::snprintf(tsFile, sizeof(tsFile), "%04d%02d%02d_%02d%02d%02d",
                      tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                      tmv.tm_hour, tmv.tm_min, tmv.tm_sec);
        std::snprintf(tsNice, sizeof(tsNice), "%04d-%02d-%02d %02d:%02d",
                      tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday,
                      tmv.tm_hour, tmv.tm_min);

        std::string safeName;
        for (char c : playerName) {
            if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) safeName.push_back(c);
        }
        if (safeName.empty()) safeName = "Player";

        outFilePath = savesDir + "\\" + safeName + "_" + tsFile + ".lcsave";
        std::ofstream f(outFilePath);
        if (!f) return false;

        static const char* tNames[3] = {"Staunton", "Pirates", "Western"};
        const char* tName = (theme >= 0 && theme < 3) ? tNames[theme] : "Staunton";
        f << "player=" << playerName << "\n";
        f << "timestamp=" << tsNice << "\n";
        f << "label=" << playerName << " - " << tName << (campaignMode ? " Story" : "")
          << " (Move " << (eng.history.size() / 2 + 1) << ")\n";
        f << "theme=" << theme << "\n";
        f << "scene=" << scene << "\n";
        f << "vsAI=" << (vsAI ? 1 : 0) << "\n";
        f << "difficulty=" << difficulty << "\n";
        f << "campaignMode=" << (campaignMode ? 1 : 0) << "\n";
        f << "campaignTheme=" << campaignTheme << "\n";
        f << "campaignStage=" << campaignStage << "\n";
        f << "moves=" << eng.history.size() << "\n";
        f << "turn=" << static_cast<int>(eng.turn) << "\n";
        f << "castle=" << static_cast<int>(eng.castle) << "\n";
        f << "ep=" << eng.epSquare << "\n";
        f << "halfmove=" << eng.halfMoveClock << "\n";
        f << "board=";
        for (int s = 0; s < 64; ++s) {
            const auto& p = eng.board[s];
            int code = p.isEmpty() ? 0 : (static_cast<int>(p.type) + (p.color == chess::BLACK ? 8 : 0));
            if (s > 0) f << ",";
            f << code;
        }
        f << "\n";
        return true;
    }

    std::vector<SaveGameMeta> listSaves() const {
        namespace fs = std::filesystem;
        std::vector<SaveGameMeta> out;
        std::error_code ec;
        if (!fs::exists(savesDir, ec)) return out;
        for (const auto& entry : fs::directory_iterator(savesDir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            if (entry.path().extension() != ".lcsave") continue;
            std::ifstream f(entry.path());
            if (!f) continue;
            SaveGameMeta m;
            m.filePath = entry.path().string();
            m.label = entry.path().stem().string();
            std::string line;
            while (std::getline(f, line)) {
                auto eq = line.find('=');
                if (eq == std::string::npos) continue;
                std::string k = line.substr(0, eq);
                std::string v = line.substr(eq + 1);
                while (!v.empty() && (v.back() == '\r' || v.back() == '\n')) v.pop_back();
                if (k == "player") m.playerName = v;
                else if (k == "timestamp") m.timestamp = v;
                else if (k == "label") m.label = v;
                else if (k == "theme") m.theme = std::atoi(v.c_str());
                else if (k == "scene") m.scene = std::atoi(v.c_str());
                else if (k == "vsAI") m.vsAI = std::atoi(v.c_str());
                else if (k == "difficulty") m.difficulty = std::atoi(v.c_str());
                else if (k == "campaignMode") m.campaignMode = std::atoi(v.c_str());
                else if (k == "campaignTheme") m.campaignTheme = std::atoi(v.c_str());
                else if (k == "campaignStage") m.campaignStage = std::atoi(v.c_str());
                else if (k == "moves") m.moveCount = std::atoi(v.c_str());
            }
            out.push_back(std::move(m));
        }
        std::sort(out.begin(), out.end(), [](const SaveGameMeta& a, const SaveGameMeta& b) {
            return a.filePath > b.filePath; // newest first
        });
        return out;
    }

    bool loadGame(const std::string& path, chess::Engine& eng, SaveGameMeta& outMeta) const {
        std::ifstream f(path);
        if (!f) return false;
        eng.reset();
        outMeta = {};
        outMeta.filePath = path;
        std::string line;
        bool gotBoard = false;
        while (std::getline(f, line)) {
            auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string k = line.substr(0, eq);
            std::string v = line.substr(eq + 1);
            while (!v.empty() && (v.back() == '\r' || v.back() == '\n')) v.pop_back();
            if (k == "player") outMeta.playerName = v;
            else if (k == "timestamp") outMeta.timestamp = v;
            else if (k == "label") outMeta.label = v;
            else if (k == "theme") outMeta.theme = std::atoi(v.c_str());
            else if (k == "scene") outMeta.scene = std::atoi(v.c_str());
            else if (k == "vsAI") outMeta.vsAI = std::atoi(v.c_str());
            else if (k == "difficulty") outMeta.difficulty = std::clamp(std::atoi(v.c_str()), 1, 4);
            else if (k == "campaignMode") outMeta.campaignMode = std::atoi(v.c_str());
            else if (k == "campaignTheme") outMeta.campaignTheme = std::atoi(v.c_str());
            else if (k == "campaignStage") outMeta.campaignStage = std::atoi(v.c_str());
            else if (k == "turn") eng.turn = (std::atoi(v.c_str()) != 0) ? chess::BLACK : chess::WHITE;
            else if (k == "castle") eng.castle = static_cast<uint8_t>(std::atoi(v.c_str()) & 0x0F);
            else if (k == "ep") eng.epSquare = std::atoi(v.c_str());
            else if (k == "halfmove") eng.halfMoveClock = std::atoi(v.c_str());
            else if (k == "board") {
                std::stringstream ss(v);
                std::string tok;
                int s = 0;
                while (std::getline(ss, tok, ',') && s < 64) {
                    int code = std::atoi(tok.c_str());
                    if (code <= 0) {
                        eng.board[s] = {chess::EMPTY, chess::WHITE};
                    } else {
                        chess::Color col = (code >= 8) ? chess::BLACK : chess::WHITE;
                        int pt = (code >= 8) ? (code - 8) : code;
                        eng.board[s] = {static_cast<chess::PieceType>(std::clamp(pt, 1, 6)), col};
                    }
                    ++s;
                }
                gotBoard = (s == 64);
            }
        }
        return gotBoard;
    }

    bool deleteSave(const std::string& path) const {
        std::error_code ec;
        return std::filesystem::remove(path, ec);
    }
};

} // namespace lc
