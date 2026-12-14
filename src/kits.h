// User drum kits for Beat Lab: import from any folder of samples, auto-assign sounds to the
// eight drum tracks by name, and keep them as self-contained folders in the app's data dir.
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "beat/beat.h"

struct Sample;

struct KitInfo {
    std::string name;
    std::string dir;                        // folder holding kit.spkit and the sound files
    std::string slots[beat::kDrumTracks];   // file names relative to dir ("" = use the synth sound)
    std::vector<std::string> files;         // every audio file in the kit (relative)
};

struct KitCandidate {
    std::string path; // absolute
    std::string rel;  // relative to the scanned folder
    int slot = -1;    // best guess, -1 = unknown
    int score = 0;    // match strength
};

class KitManager {
public:
    // Installed kits
    void Scan(const std::string& kitsDir);
    const std::vector<KitInfo>& Kits() const { return kits_; }
    const KitInfo* Find(const std::string& name) const;
    std::string KitsDir() const { return kitsDir_; }

    // Decoded drum samples (separate from the scratch library; kept for the whole session)
    const Sample* GetSample(const std::string& absPath, uint32_t sampleRate);

    // Import
    static std::vector<KitCandidate> ScanFolder(const std::string& folder, size_t maxFiles = 3000);
    static int GuessSlot(const std::string& relPath, int* score = nullptr);
    static void AutoMap(const std::vector<KitCandidate>& c, int picks[beat::kDrumTracks]); // indices into c, -1 = none

    // Creates (or replaces) a kit named `name` from absolute file paths. Copies the eight chosen sounds,
    // plus `extraFiles` (more sounds to swap in later), into the kit folder.
    bool Install(const std::string& name, const std::string slotPaths[beat::kDrumTracks],
                 const std::vector<std::string>& extraFiles, std::string& err);
    // Rewrites an installed kit's slot assignments (files must already be inside the kit folder).
    bool SaveSlots(const std::string& name, const std::string slots[beat::kDrumTracks], std::string& err);
    bool Remove(const std::string& name, std::string& err);
    // Copies a kit folder (e.g. one bundled next to a beat file) into the kits dir. Returns the kit name.
    bool InstallFromFolder(const std::string& folder, std::string& name, std::string& err);

    // Portable beats: a "<beat> sounds" folder next to a beat file holds its kit and any other sound files.
    static std::string BundleDirFor(const std::string& beatFile);
    bool WriteBundle(const beat::Project& p, const std::string& dir, std::string& err) const;
    // Installs the bundled kit if it's missing here and repoints missing files at the bundled copies.
    // isLibraryKey(key) says whether a sample key is already loaded in the scratch library.
    // Returns a message for the user ("" if nothing happened).
    std::string ResolveBundle(beat::Project& p, const std::string& dir, const std::function<bool(const std::string&)>& isLibraryKey);

    static bool ReadKitFile(const std::string& dir, KitInfo& out);
    static std::string SafeName(const std::string& name);

private:
    void ForgetDir(const std::string& dir);
    std::string kitsDir_;
    std::vector<KitInfo> kits_;
    std::map<std::string, std::unique_ptr<Sample>> bank_;
    std::map<std::string, bool> failed_;
};

// Small filesystem helpers built on SDL (UTF-8 paths on every platform)
std::string JoinPath(const std::string& a, const std::string& b);
std::string BaseName(const std::string& path);          // file name with extension
std::string StripExtension(const std::string& name);
bool IsAudioFile(const std::string& name);
bool CopyDirFlat(const std::string& from, const std::string& to, std::string& err); // files only
bool RemoveDirRecursive(const std::string& dir);
