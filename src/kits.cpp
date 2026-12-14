#include "kits.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <iterator>
#include <cctype>
#include <sstream>

#include "sample.h"

using namespace beat;

// ---------------------------------------------------------------------------
// Filesystem helpers
// ---------------------------------------------------------------------------
std::string JoinPath(const std::string& a, const std::string& b) {
    if (a.empty()) return b;
    char last = a.back();
    if (last == '/' || last == '\\') return a + b;
    return a + "/" + b;
}

std::string BaseName(const std::string& path) {
    size_t s = path.find_last_of("/\\");
    return s == std::string::npos ? path : path.substr(s + 1);
}

std::string StripExtension(const std::string& name) {
    size_t d = name.find_last_of('.');
    return d == std::string::npos || d == 0 ? name : name.substr(0, d);
}

static std::string Lower(std::string s) {
    for (auto& c : s) c = char(std::tolower((unsigned char)c));
    return s;
}

bool IsAudioFile(const std::string& name) {
    std::string l = Lower(name);
    for (const char* ext : {".wav", ".mp3", ".flac"}) {
        size_t n = SDL_strlen(ext);
        if (l.size() > n && l.compare(l.size() - n, n, ext) == 0) return true;
    }
    return false;
}

namespace {
struct DirList {
    std::vector<std::string> files, dirs;
};
SDL_EnumerationResult SDLCALL ListCb(void* user, const char* dirname, const char* fname) {
    auto* l = static_cast<DirList*>(user);
    std::string full = JoinPath(dirname, fname);
    SDL_PathInfo info;
    if (SDL_GetPathInfo(full.c_str(), &info)) {
        if (info.type == SDL_PATHTYPE_DIRECTORY) l->dirs.push_back(fname);
        else if (info.type == SDL_PATHTYPE_FILE) l->files.push_back(fname);
    }
    return SDL_ENUM_CONTINUE;
}
DirList List(const std::string& dir) {
    DirList l;
    SDL_EnumerateDirectory(dir.c_str(), ListCb, &l);
    std::sort(l.files.begin(), l.files.end());
    std::sort(l.dirs.begin(), l.dirs.end());
    return l;
}
} // namespace

bool CopyDirFlat(const std::string& from, const std::string& to, std::string& err) {
    if (!SDL_CreateDirectory(to.c_str())) { err = SDL_GetError(); return false; }
    for (auto& f : List(from).files) {
        if (!SDL_CopyFile(JoinPath(from, f).c_str(), JoinPath(to, f).c_str())) { err = SDL_GetError(); return false; }
    }
    return true;
}

bool RemoveDirRecursive(const std::string& dir) {
    DirList l = List(dir);
    for (auto& d : l.dirs) RemoveDirRecursive(JoinPath(dir, d));
    for (auto& f : l.files) SDL_RemovePath(JoinPath(dir, f).c_str());
    return SDL_RemovePath(dir.c_str());
}

// ---------------------------------------------------------------------------
// Guessing which drum a file is
// ---------------------------------------------------------------------------
int KitManager::GuessSlot(const std::string& relPath, int* scoreOut) {
    // Tokenize the whole relative path (folder names count: "Kicks/01.wav")
    std::string l = Lower(StripExtension(relPath));
    std::vector<std::string> tok;
    std::string cur;
    for (char c : l) {
        if (std::isalnum((unsigned char)c)) cur += c;
        else if (!cur.empty()) { tok.push_back(cur); cur.clear(); }
    }
    if (!cur.empty()) tok.push_back(cur);
    auto has = [&](std::initializer_list<const char*> words, bool prefix) {
        for (auto& t : tok)
            for (const char* w : words) {
                size_t n = SDL_strlen(w);
                if (t == w) return 3;
                if (prefix && t.size() > n && t.compare(0, n, w) == 0) return 2; // "kicks", "snare2"
            }
        return 0;
    };
    // Order matters: open hat before closed hat, rim/clap before snare, etc.
    struct Rule { int slot; std::initializer_list<const char*> words; bool prefix; };
    const Rule rules[] = {
        {HatOpen, {"open", "ohh", "oh", "openhat", "ohat"}, true},
        {Kick, {"kick", "kik", "bd", "bassdrum", "kck", "808kick"}, true},
        {Clap, {"clap", "clp", "cp", "handclap"}, true},
        {Rim, {"rim", "rimshot", "rs", "stick", "sidestick", "snap", "click"}, true},
        {Snare, {"snare", "snr", "sd", "sn"}, true},
        {HatClosed, {"hihat", "hh", "chh", "closed", "hat", "hats", "ch", "chat"}, true},
        {Tom, {"tom", "toms", "tm", "floortom", "lowtom", "hitom"}, true},
        {Perc, {"perc", "shaker", "shk", "cowbell", "conga", "bongo", "tamb", "tambourine", "block", "clave", "cabasa",
                "triangle", "guiro", "agogo", "timbale", "woodblock"}, true},
    };
    int best = -1, bestScore = 0;
    for (auto& r : rules) {
        int s = has(r.words, r.prefix);
        // "open" only means open hat if there's also a hat-ish word, or nothing else matched
        if (r.slot == HatOpen && s) {
            bool hatWord = has({"hat", "hh", "hihat", "hats", "oh", "ohh", "openhat"}, true) > 0;
            if (!hatWord && has({"kick", "snare", "clap", "tom"}, true)) s = 0;
        }
        if (s > bestScore) { best = r.slot; bestScore = s; }
    }
    // Cymbals and effects are only a last resort for the Perc track
    if (!bestScore && has({"cymbal", "crash", "ride", "china", "splash", "fx", "sfx"}, true)) { best = Perc; bestScore = 1; }
    if (scoreOut) *scoreOut = bestScore;
    return best;
}

std::vector<KitCandidate> KitManager::ScanFolder(const std::string& folder, size_t maxFiles) {
    std::vector<KitCandidate> out;
    struct Item { std::string abs, rel; int depth; };
    std::vector<Item> stack{{folder, "", 0}};
    while (!stack.empty() && out.size() < maxFiles) {
        Item it = stack.back();
        stack.pop_back();
        DirList l = List(it.abs);
        for (auto& f : l.files) {
            if (!IsAudioFile(f)) continue;
            KitCandidate c;
            c.path = JoinPath(it.abs, f);
            c.rel = it.rel.empty() ? f : it.rel + "/" + f;
            c.slot = GuessSlot(c.rel, &c.score);
            out.push_back(c);
            if (out.size() >= maxFiles) break;
        }
        if (it.depth < 4)
            for (auto d = l.dirs.rbegin(); d != l.dirs.rend(); ++d)
                if ((*d)[0] != '.') stack.push_back({JoinPath(it.abs, *d), it.rel.empty() ? *d : it.rel + "/" + *d, it.depth + 1});
    }
    std::sort(out.begin(), out.end(), [](const KitCandidate& a, const KitCandidate& b) { return Lower(a.rel) < Lower(b.rel); });
    return out;
}

void KitManager::AutoMap(const std::vector<KitCandidate>& c, int picks[kDrumTracks]) {
    for (int s = 0; s < kDrumTracks; ++s) picks[s] = -1;
    // Best score wins; among equals the first in (sorted) order - usually "01", "1", "a"...
    for (int s = 0; s < kDrumTracks; ++s) {
        int bestScore = 0;
        for (size_t i = 0; i < c.size(); ++i)
            if (c[i].slot == s && c[i].score > bestScore) { bestScore = c[i].score; picks[s] = int(i); }
    }
    // Perc falls back to any leftover sound that matched nothing
    if (picks[Perc] < 0)
        for (size_t i = 0; i < c.size(); ++i)
            if (c[i].slot < 0) { picks[Perc] = int(i); break; }
    // Closed hat can borrow an open hat (and vice versa) rather than stay synthesized
    if (picks[HatClosed] < 0 && picks[HatOpen] >= 0) picks[HatClosed] = picks[HatOpen];
}

// ---------------------------------------------------------------------------
// Installed kits
// ---------------------------------------------------------------------------
std::string KitManager::SafeName(const std::string& name) {
    std::string s;
    for (char c : name) {
        unsigned char u = (unsigned char)c;
        if (std::isalnum(u) || c == ' ' || c == '-' || c == '_' || u >= 0x80) s += c;
    }
    while (!s.empty() && s.back() == ' ') s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    if (s.empty()) s = "My kit";
    return s.substr(0, 60);
}

bool KitManager::ReadKitFile(const std::string& dir, KitInfo& k) {
    size_t size = 0;
    char* text = static_cast<char*>(SDL_LoadFile(JoinPath(dir, "kit.spkit").c_str(), &size));
    if (!text) return false;
    std::istringstream in(std::string(text, size));
    SDL_free(text);
    std::string line;
    if (!std::getline(in, line) || line.rfind("SPKIT", 0) != 0) return false;
    k = KitInfo();
    k.dir = dir;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.rfind("name ", 0) == 0) k.name = line.substr(5);
        else if (line.rfind("slot ", 0) == 0) {
            size_t sp = line.find(' ', 5);
            if (sp == std::string::npos) continue;
            int s = SDL_atoi(line.substr(5, sp - 5).c_str());
            if (s >= 0 && s < kDrumTracks) k.slots[s] = line.substr(sp + 1);
        }
    }
    for (auto& f : List(dir).files)
        if (IsAudioFile(f)) k.files.push_back(f);
    if (k.name.empty()) k.name = BaseName(dir);
    return true;
}

static bool WriteKitFile(const std::string& dir, const std::string& name, const std::string slots[kDrumTracks], std::string& err) {
    std::string t = "SPKIT 1\nname " + name + "\n";
    for (int s = 0; s < kDrumTracks; ++s)
        if (!slots[s].empty()) t += "slot " + std::to_string(s) + " " + slots[s] + "\n";
    if (!SDL_SaveFile(JoinPath(dir, "kit.spkit").c_str(), t.data(), t.size())) { err = SDL_GetError(); return false; }
    return true;
}

void KitManager::Scan(const std::string& kitsDir) {
    kitsDir_ = kitsDir;
    kits_.clear();
    SDL_CreateDirectory(kitsDir.c_str());
    for (auto& d : List(kitsDir).dirs) {
        KitInfo k;
        if (ReadKitFile(JoinPath(kitsDir, d), k)) kits_.push_back(k);
    }
    std::sort(kits_.begin(), kits_.end(), [](const KitInfo& a, const KitInfo& b) { return Lower(a.name) < Lower(b.name); });
}

const KitInfo* KitManager::Find(const std::string& name) const {
    for (auto& k : kits_)
        if (k.name == name) return &k;
    return nullptr;
}

const Sample* KitManager::GetSample(const std::string& path, uint32_t sr) {
    auto it = bank_.find(path);
    if (it != bank_.end()) return it->second.get();
    if (failed_.count(path)) return nullptr;
    std::string err;
    auto s = LoadSampleFile(path, sr, err);
    if (!s) {
        failed_[path] = true;
        return nullptr;
    }
    const Sample* p = s.get();
    bank_[path] = std::move(s);
    return p;
}

void KitManager::ForgetDir(const std::string& dir) {
    // Drop decoded sounds from a kit folder so changed files reload. The Samples stay alive (the audio
    // thread may still be playing them) until the app exits.
    static std::vector<std::unique_ptr<Sample>> graveyard;
    for (auto it = bank_.begin(); it != bank_.end();) {
        if (it->first.rfind(dir, 0) == 0) {
            graveyard.push_back(std::move(it->second));
            it = bank_.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = failed_.begin(); it != failed_.end();) it = it->first.rfind(dir, 0) == 0 ? failed_.erase(it) : std::next(it);
}

bool KitManager::Install(const std::string& rawName, const std::string slotPaths[kDrumTracks],
                         const std::vector<std::string>& extraFiles, std::string& err) {
    std::string name = SafeName(rawName);
    std::string dir = JoinPath(kitsDir_, name);
    SDL_PathInfo info;
    ForgetDir(dir);
    if (SDL_GetPathInfo(dir.c_str(), &info)) RemoveDirRecursive(dir);
    if (!SDL_CreateDirectory(dir.c_str())) { err = SDL_GetError(); return false; }
    // Copy files with unique flat names; the same source file is copied only once.
    std::map<std::string, std::string> copied; // source -> name in kit
    auto copy = [&](const std::string& src) -> std::string {
        auto it = copied.find(src);
        if (it != copied.end()) return it->second;
        std::string base = BaseName(src), nm = base;
        for (int n = 2; ; ++n) {
            bool clash = false;
            for (auto& kv : copied) clash = clash || kv.second == nm;
            if (!clash) break;
            nm = StripExtension(base) + "-" + std::to_string(n) + base.substr(StripExtension(base).size());
        }
        if (!SDL_CopyFile(src.c_str(), JoinPath(dir, nm).c_str())) return std::string();
        copied[src] = nm;
        return nm;
    };
    std::string slots[kDrumTracks];
    for (int s = 0; s < kDrumTracks; ++s) {
        if (slotPaths[s].empty()) continue;
        slots[s] = copy(slotPaths[s]);
        if (slots[s].empty()) { err = "Could not copy " + BaseName(slotPaths[s]) + ": " + SDL_GetError(); return false; }
    }
    for (auto& f : extraFiles) copy(f); // best effort
    if (!WriteKitFile(dir, name, slots, err)) return false;
    Scan(kitsDir_);
    return true;
}

bool KitManager::SaveSlots(const std::string& name, const std::string slots[kDrumTracks], std::string& err) {
    const KitInfo* k = Find(name);
    if (!k) { err = "Kit not found"; return false; }
    std::string dir = k->dir;
    if (!WriteKitFile(dir, name, slots, err)) return false;
    Scan(kitsDir_);
    return true;
}

bool KitManager::Remove(const std::string& name, std::string& err) {
    const KitInfo* k = Find(name);
    if (!k) { err = "Kit not found"; return false; }
    std::string dir = k->dir;
    ForgetDir(dir);
    if (!RemoveDirRecursive(dir)) { err = SDL_GetError(); Scan(kitsDir_); return false; }
    Scan(kitsDir_);
    return true;
}

bool KitManager::InstallFromFolder(const std::string& folder, std::string& name, std::string& err) {
    KitInfo k;
    if (!ReadKitFile(folder, k)) { err = "No kit.spkit in " + folder; return false; }
    name = SafeName(k.name);
    std::string dir = JoinPath(kitsDir_, name);
    SDL_PathInfo info;
    ForgetDir(dir);
    if (SDL_GetPathInfo(dir.c_str(), &info)) RemoveDirRecursive(dir);
    if (!CopyDirFlat(folder, dir, err)) return false;
    Scan(kitsDir_);
    return true;
}

// ---------------------------------------------------------------------------
// Portable beats
// ---------------------------------------------------------------------------
std::string KitManager::BundleDirFor(const std::string& beatFile) {
    std::string base = beatFile;
    if (base.size() > 7 && base.compare(base.size() - 7, 7, ".spbeat") == 0) base.resize(base.size() - 7);
    return base + " sounds";
}

// Sound keys that name a file on disk ("file:<path>" or a scratch-library path)
static bool KeyFilePath(const std::string& key, std::string& path) {
    if (key.empty() || key == "synth" || key.rfind("builtin:", 0) == 0 || key.rfind("kitfile:", 0) == 0) return false;
    path = key.rfind("file:", 0) == 0 ? key.substr(5) : key;
    return true;
}

bool KitManager::WriteBundle(const beat::Project& p, const std::string& dir, std::string& err) const {
    std::vector<std::string> files;
    std::string path;
    for (auto& d : p.drums)
        if (KeyFilePath(d.sample, path)) files.push_back(path);
    const KitInfo* k = p.kit.empty() ? nullptr : Find(p.kit);
    if (!k && files.empty()) return true; // nothing to bundle
    if (!SDL_CreateDirectory(dir.c_str())) { err = SDL_GetError(); return false; }
    if (k && !CopyDirFlat(k->dir, dir, err)) return false;
    for (auto& f : files)
        if (!SDL_CopyFile(f.c_str(), JoinPath(dir, BaseName(f)).c_str())) { err = "Couldn't copy " + BaseName(f); return false; }
    return true;
}

std::string KitManager::ResolveBundle(beat::Project& p, const std::string& dir, const std::function<bool(const std::string&)>& isLibraryKey) {
    std::string msg;
    SDL_PathInfo info;
    if (!p.kit.empty() && !Find(p.kit)) {
        std::string name, err;
        KitInfo bundled;
        if (ReadKitFile(dir, bundled) && InstallFromFolder(dir, name, err)) {
            p.kit = name;
            msg = "Installed kit \"" + name + "\" from the beat's sounds folder";
        } else {
            msg = "Kit \"" + p.kit + "\" isn't installed - using synth drums";
        }
    }
    int relinked = 0, missing = 0;
    for (auto& d : p.drums) {
        std::string path;
        if (!KeyFilePath(d.sample, path)) continue;
        if (d.sample.rfind("file:", 0) != 0 && isLibraryKey && isLibraryKey(d.sample)) continue; // loaded already
        if (SDL_GetPathInfo(path.c_str(), &info)) { d.sample = "file:" + path; continue; }
        std::string local = JoinPath(dir, BaseName(path));
        if (SDL_GetPathInfo(local.c_str(), &info)) { d.sample = "file:" + local; ++relinked; }
        else ++missing;
    }
    if (missing) {
        if (!msg.empty()) msg += ". ";
        msg += std::to_string(missing) + " drum sound file(s) not found";
    }
    (void)relinked;
    return msg;
}
