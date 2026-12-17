#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace pulse {
struct Key {
    int vk = 1;                    // Windows virtual key; mouse buttons use 1..6.
    int scan = 0;
    bool extended = false;
    bool operator==(const Key& b) const { return vk == b.vk; }
    bool mouse() const { return vk == 1 || vk == 2 || vk == 4 || vk == 5 || vk == 6; }
};
struct Profile {
    std::string id, name = "Profil 1";
    bool enabled = true;
    Key output {1,0,false}, trigger {0x75,0,false}; // Left mouse / F6.
    bool hold = false, consume = true;
    double cps = 20.0, intervalMs = 50.0, variation = 10.0, duty = 0.0;
    bool intervalMode = false;
    bool unlimited = false, random = false;
    std::uint64_t clickLimit = 0;
    double duration = 0.0, delay = 0.0;
    bool fixed = false;
    int x = 0, y = 0;
    std::string apps;              // Semicolon separated executable basenames.
};
struct Settings {
    std::vector<Profile> profiles;
    bool english = false, autostart = false, tray = true;
    bool pauseInEditor = true;
};
inline bool validKey(int vk) { return vk > 0 && vk < 256 && vk != 3 && vk != 7 && vk != 255; }
inline void normalize(Profile& p) {
    if (!validKey(p.output.vk)) p.output = {1,0,false};
    if (!validKey(p.trigger.vk) || p.trigger.vk == 0x7b || p.trigger.vk == 27) p.trigger = {0x75,0,false};
    auto finiteClamp = [](double v, double lo, double hi, double fallback) {
        return std::isfinite(v) ? std::clamp(v,lo,hi) : fallback;
    };
    p.cps = finiteClamp(p.cps,0.1,10000.0,20.0);
    p.intervalMs = finiteClamp(p.intervalMs,0.1,3600000.0,50.0);
    p.variation = finiteClamp(p.variation,0.0,90.0,10.0);
    p.duty = finiteClamp(p.duty,0.0,90.0,0.0);
    p.duration = finiteClamp(p.duration,0.0,604800.0,0.0);
    p.delay = finiteClamp(p.delay,0.0,3600.0,0.0);
    p.x = std::clamp(p.x,-100000,100000);
    p.y = std::clamp(p.y,-100000,100000);
    if (p.name.empty()) p.name = "Profil";
    if (p.name.size() > 320) {
        std::size_t cut=320;
        while(cut>0 && (static_cast<unsigned char>(p.name[cut])&0xc0)==0x80) --cut;
        p.name.resize(cut);
    }
    if (p.apps.size() > 4096) p.apps.resize(4096);
    p.clickLimit = std::min<std::uint64_t>(p.clickLimit,1000000000000ULL);
}
inline double effectiveIntervalMs(const Profile& p) {
    return p.intervalMode ? p.intervalMs : (1000.0 / p.cps);
}
inline double effectiveCps(const Profile& p) {
    return p.intervalMode ? (1000.0 / p.intervalMs) : p.cps;
}
inline void applyCps(Profile& p, double cps) {
    p.intervalMode = false;
    p.cps = std::isfinite(cps) ? std::clamp(cps, 0.1, 10000.0) : 20.0;
    p.intervalMs = std::clamp(1000.0 / p.cps, 0.1, 3600000.0);
}
inline void applyIntervalMs(Profile& p, double ms) {
    p.intervalMode = true;
    p.intervalMs = std::isfinite(ms) ? std::clamp(ms, 0.1, 3600000.0) : 50.0;
    p.cps = std::clamp(1000.0 / p.intervalMs, 0.1, 10000.0);
}
inline std::string lower(std::string v) {
    for (auto& c : v) if (c >= 'A' && c <= 'Z') c += 'a'-'A';
    return v;
}
inline std::vector<std::string> parseAppFilter(const std::string& filter) {
    std::vector<std::string> out;
    if (filter.empty()) return out;
    std::size_t at = 0;
    while (at <= filter.size()) {
        auto end = filter.find(';', at);
        if (end == std::string::npos) end = filter.size();
        auto first = filter.find_first_not_of(" \t\r\n", at);
        if (first != std::string::npos && first < end) {
            auto last = filter.find_last_not_of(" \t\r\n", end - 1);
            if (last != std::string::npos && last >= first) {
                out.push_back(lower(filter.substr(first, last - first + 1)));
            }
        }
        if (end == filter.size()) break;
        at = end + 1;
    }
    return out;
}
inline bool appAllowedParsed(const std::vector<std::string>& allowed, const std::string& lowerExe) {
    if (allowed.empty()) return true;
    if (lowerExe.empty()) return false;
    for (const auto& name : allowed) {
        if (name == lowerExe) return true;
    }
    return false;
}
inline bool appAllowed(const std::string& filter, const std::string& exe) {
    if (filter.empty()) return true;
    auto wanted = lower(exe);
    std::size_t at = 0;
    while (at <= filter.size()) {
        auto end = filter.find(';',at);
        if (end == std::string::npos) end = filter.size();
        auto name = filter.substr(at,end-at);
        auto first = name.find_first_not_of(" \t\r\n");
        auto last = name.find_last_not_of(" \t\r\n");
        if (first != std::string::npos && lower(name.substr(first,last-first+1)) == wanted) return true;
        if (end == filter.size()) break;
        at = end+1;
    }
    return false;
}
inline double intervalSeconds(const Profile& p, double random01) {
    // Unlimited has no user selected frequency; duty uses a nominal 1000 Hz cycle.
    double period = p.unlimited ? 0.001 : (p.intervalMode ? p.intervalMs/1000.0 : 1.0/p.cps);
    if (p.random && !p.unlimited)
        period /= 1.0 + (std::clamp(random01,0.0,1.0)*2.0-1.0)*(p.variation/100.0);
    return period;
}
struct Activation {
    bool down = false, active = false, exhausted = false;
    void edge(bool pressed, bool hold) {
        if (pressed == down) return; // OS key repeat must never toggle twice.
        down = pressed;
        if (hold) {
            if (!pressed) { active = false; exhausted = false; }
            else if (!exhausted) active = true;
        } else if (pressed) { active = !active; exhausted = false; }
    }
    void finish(bool hold) { active = false; exhausted = hold && down; }
    void stop(bool hold) { finish(hold); }
};
} // namespace pulse
