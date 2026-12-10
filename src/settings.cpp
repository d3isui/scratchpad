#include "settings.h"

#include <SDL3/SDL.h>
#include <cstdlib>
#include <string>

bool Settings::Load(const std::string& path) {
    size_t size = 0;
    char* text = static_cast<char*>(SDL_LoadFile(path.c_str(), &size));
    if (!text) return false;
    std::string all(text, size);
    SDL_free(text);
    size_t start = 0;
    while (start < all.size()) {
        size_t end = all.find('\n', start);
        if (end == std::string::npos) end = all.size();
        std::string line = all.substr(start, end - start);
        start = end + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        if (k == "sample") samplePaths.push_back(v);
        else if (k == "cue") {
            size_t bar = v.find('|');
            if (bar != std::string::npos) cues[v.substr(bar + 1)] = std::atof(v.substr(0, bar).c_str());
        }
        else kv_[k] = v;
    }
    return true;
}

bool Settings::Save(const std::string& path) const {
    std::string out = "# ScratchPad settings\n";
    for (auto& [k, v] : kv_) out += k + "=" + v + "\n";
    for (auto& p : samplePaths) out += "sample=" + p + "\n";
    for (auto& [key, secs] : cues) {
        char buf[48];
        SDL_snprintf(buf, sizeof(buf), "%.6f", secs);
        out += std::string("cue=") + buf + "|" + key + "\n";
    }
    return SDL_SaveFile(path.c_str(), out.data(), out.size());
}

float Settings::GetF(const std::string& k, float def) const {
    auto it = kv_.find(k);
    return it == kv_.end() ? def : float(std::atof(it->second.c_str()));
}
int Settings::GetI(const std::string& k, int def) const {
    auto it = kv_.find(k);
    return it == kv_.end() ? def : std::atoi(it->second.c_str());
}
std::string Settings::GetS(const std::string& k, const std::string& def) const {
    auto it = kv_.find(k);
    return it == kv_.end() ? def : it->second;
}
void Settings::SetF(const std::string& k, float v) {
    char buf[64];
    SDL_snprintf(buf, sizeof(buf), "%.5g", v);
    kv_[k] = buf;
}
void Settings::SetI(const std::string& k, int v) { kv_[k] = std::to_string(v); }
