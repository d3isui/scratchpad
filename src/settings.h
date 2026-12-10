#pragma once
#include <map>
#include <string>
#include <vector>

// Minimal key=value settings file stored in the user's app-data folder.
class Settings {
public:
    bool Load(const std::string& path);
    bool Save(const std::string& path) const;

    float GetF(const std::string& k, float def) const;
    int GetI(const std::string& k, int def) const;
    bool GetB(const std::string& k, bool def) const { return GetI(k, def ? 1 : 0) != 0; }
    std::string GetS(const std::string& k, const std::string& def) const;
    void SetF(const std::string& k, float v);
    void SetI(const std::string& k, int v);
    void SetB(const std::string& k, bool v) { SetI(k, v ? 1 : 0); }
    void SetS(const std::string& k, const std::string& v) { kv_[k] = v; }

    std::vector<std::string> samplePaths; // user-loaded samples to restore on launch
    std::map<std::string, double> cues;    // sample key (path or "builtin:name") -> cue seconds
    void Clear() { kv_.clear(); samplePaths.clear(); cues.clear(); }

private:
    std::map<std::string, std::string> kv_;
};
