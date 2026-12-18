#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace chibi {

// Sound UI dropdown indices:
// 0 = 关闭, 1 = 茶轴 (Tactile), 2 = 青轴 (Clicky), 3 = 红轴 (Linear), 4 = 气泡音 (Mahjong)
enum class SoundUiProfile : int {
    Off = 0,
    Tactile = 1,
    Clicky = 2,
    Linear = 3,
    Bubble = 4
};

struct ChibiConfig {
    bool hasSavedPos = false;
    int posX = 100;
    int posY = 100;
    double userScale = 1.0;

    bool mirrorX = false;
    int obsBgMode = 0; // 0=Transparent, 1=Green, 2=Blue, 3=Magenta

    int keySoundProfile = 0; // SoundUiProfile (0..4)
    int keySoundVolume = 60; // 0..100

    bool showKeyBubble = true;
    bool showKeyChar = true;
    bool showMouseHighlight = true;

    bool alwaysOnTop = true;
    bool autoHideFullscreen = false;
    bool clickThrough = false;

    bool enableShocked = true;
    bool enableDizzy = true;
    bool enablePet = true;

    std::map<std::string, bool> accessories;

    std::string statsDate;
    uint64_t todayKeys = 0;
    uint64_t todayClicks = 0;

    void clampValues() {
        userScale = std::max(0.45, std::min(2.50, userScale));
        obsBgMode = std::max(0, std::min(3, obsBgMode));
        keySoundProfile = std::max(0, std::min(4, keySoundProfile));
        keySoundVolume = std::max(0, std::min(100, keySoundVolume));
    }

    void ensureStatsDate(const std::string& currentDate) {
        if (!currentDate.empty() && statsDate != currentDate) {
            statsDate = currentDate;
            todayKeys = 0;
            todayClicks = 0;
        }
    }
};

namespace detail {

inline std::string trimAscii(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
    size_t end = s.size();
    while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
    return s.substr(start, end - start);
}

inline bool parseIniBool(const std::string& val, bool fallback) {
    if (val == "1" || val == "true" || val == "TRUE" || val == "yes") return true;
    if (val == "0" || val == "false" || val == "FALSE" || val == "no") return false;
    return fallback;
}

inline int parseIniInt(const std::string& val, int fallback) {
    if (val.empty()) return fallback;
    char* end = nullptr;
    long v = std::strtol(val.c_str(), &end, 10);
    if (end == val.c_str()) return fallback;
    return static_cast<int>(v);
}

inline uint64_t parseIniU64(const std::string& val, uint64_t fallback) {
    if (val.empty()) return fallback;
    char* end = nullptr;
    unsigned long long v = std::strtoull(val.c_str(), &end, 10);
    if (end == val.c_str()) return fallback;
    return static_cast<uint64_t>(v);
}

inline double parseIniDouble(const std::string& val, double fallback) {
    if (val.empty()) return fallback;
    char* end = nullptr;
    double v = std::strtod(val.c_str(), &end);
    if (end == val.c_str()) return fallback;
    return v;
}

} // namespace detail

inline std::string serializeConfigIni(const ChibiConfig& cfg) {
    std::ostringstream oss;
    oss << "[ChibiPet]\n";
    oss << "hasSavedPos=" << (cfg.hasSavedPos ? 1 : 0) << "\n";
    oss << "posX=" << cfg.posX << "\n";
    oss << "posY=" << cfg.posY << "\n";
    char scaleBuf[32];
    std::snprintf(scaleBuf, sizeof(scaleBuf), "%.4f", cfg.userScale);
    oss << "userScale=" << scaleBuf << "\n";
    oss << "mirrorX=" << (cfg.mirrorX ? 1 : 0) << "\n";
    oss << "obsBgMode=" << cfg.obsBgMode << "\n";
    oss << "keySoundProfile=" << cfg.keySoundProfile << "\n";
    oss << "keySoundVolume=" << cfg.keySoundVolume << "\n";
    oss << "showKeyBubble=" << (cfg.showKeyBubble ? 1 : 0) << "\n";
    oss << "showKeyChar=" << (cfg.showKeyChar ? 1 : 0) << "\n";
    oss << "showMouseHighlight=" << (cfg.showMouseHighlight ? 1 : 0) << "\n";
    oss << "alwaysOnTop=" << (cfg.alwaysOnTop ? 1 : 0) << "\n";
    oss << "autoHideFullscreen=" << (cfg.autoHideFullscreen ? 1 : 0) << "\n";
    oss << "clickThrough=" << (cfg.clickThrough ? 1 : 0) << "\n";
    oss << "enableShocked=" << (cfg.enableShocked ? 1 : 0) << "\n";
    oss << "enableDizzy=" << (cfg.enableDizzy ? 1 : 0) << "\n";
    oss << "enablePet=" << (cfg.enablePet ? 1 : 0) << "\n";
    oss << "statsDate=" << cfg.statsDate << "\n";
    oss << "todayKeys=" << cfg.todayKeys << "\n";
    oss << "todayClicks=" << cfg.todayClicks << "\n";
    for (const auto& kv : cfg.accessories) {
        oss << "acc_" << kv.first << "=" << (kv.second ? 1 : 0) << "\n";
    }
    return oss.str();
}

inline void parseConfigIni(const std::string& content, ChibiConfig& cfg) {
    std::istringstream iss(content);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::string trimmed = detail::trimAscii(line);
        if (trimmed.empty() || trimmed[0] == '#' || trimmed[0] == ';' || trimmed[0] == '[') continue;
        size_t eq = trimmed.find('=');
        if (eq == std::string::npos) continue;
        std::string key = detail::trimAscii(trimmed.substr(0, eq));
        std::string val = detail::trimAscii(trimmed.substr(eq + 1));

        if (key == "hasSavedPos") cfg.hasSavedPos = detail::parseIniBool(val, cfg.hasSavedPos);
        else if (key == "posX") cfg.posX = detail::parseIniInt(val, cfg.posX);
        else if (key == "posY") cfg.posY = detail::parseIniInt(val, cfg.posY);
        else if (key == "userScale") cfg.userScale = detail::parseIniDouble(val, cfg.userScale);
        else if (key == "mirrorX") cfg.mirrorX = detail::parseIniBool(val, cfg.mirrorX);
        else if (key == "obsBgMode") cfg.obsBgMode = detail::parseIniInt(val, cfg.obsBgMode);
        else if (key == "keySoundProfile") cfg.keySoundProfile = detail::parseIniInt(val, cfg.keySoundProfile);
        else if (key == "keySoundVolume") cfg.keySoundVolume = detail::parseIniInt(val, cfg.keySoundVolume);
        else if (key == "showKeyBubble") cfg.showKeyBubble = detail::parseIniBool(val, cfg.showKeyBubble);
        else if (key == "showKeyChar") cfg.showKeyChar = detail::parseIniBool(val, cfg.showKeyChar);
        else if (key == "showMouseHighlight") cfg.showMouseHighlight = detail::parseIniBool(val, cfg.showMouseHighlight);
        else if (key == "alwaysOnTop") cfg.alwaysOnTop = detail::parseIniBool(val, cfg.alwaysOnTop);
        else if (key == "autoHideFullscreen") cfg.autoHideFullscreen = detail::parseIniBool(val, cfg.autoHideFullscreen);
        else if (key == "clickThrough") cfg.clickThrough = detail::parseIniBool(val, cfg.clickThrough);
        else if (key == "enableShocked") cfg.enableShocked = detail::parseIniBool(val, cfg.enableShocked);
        else if (key == "enableDizzy") cfg.enableDizzy = detail::parseIniBool(val, cfg.enableDizzy);
        else if (key == "enablePet") cfg.enablePet = detail::parseIniBool(val, cfg.enablePet);
        else if (key == "statsDate") cfg.statsDate = val;
        else if (key == "todayKeys") cfg.todayKeys = detail::parseIniU64(val, cfg.todayKeys);
        else if (key == "todayClicks") cfg.todayClicks = detail::parseIniU64(val, cfg.todayClicks);
        else if (key.rfind("acc_", 0) == 0 && key.size() > 4) {
            cfg.accessories[key.substr(4)] = detail::parseIniBool(val, false);
        }
    }
    cfg.clampValues();
}

} // namespace chibi
