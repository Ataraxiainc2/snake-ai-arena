// The tactics the game plays: the newest verified bundle. At launch the game reads the tactics manifest (its URL in
// the ROM's game.cfg, or in <cache>/manifest_url.txt, which a test can push), and when it lists a bundle newer than
// the ROM's copy, downloads it, checks its sha256 and keeps it (read-only) in the cache; offline, or when anything
// fails, the newest bundle already verified is played, else the ROM's copy.
#pragma once

#include <mutex>
#include <string>

#include "gamdroid.h"

namespace game {

struct TacticsSource {
    std::string path;    // the bundle to open
    std::string sha256;
    std::string built;   // when it was built (UTC, ISO 8601); empty when unknown
    std::string commit;  // the tactics repository's commit, when the manifest says
    int tactics = 0;
    bool updated = false;  // downloaded, not the ROM's copy
};

class Updates {
public:
    explicit Updates(const gd_host* host);
    // Called every frame: moves the download along. Never blocks.
    void poll();
    TacticsSource current() const;
    // The ROM's own copy: what a match falls back to when a downloaded bundle will not load.
    TacticsSource rom() const;
    // What the setup shows: which bundle and whether a newer one is being looked for.
    std::string status() const;

private:
    enum class Step { IDLE, MANIFEST, BUNDLE, DONE };
    bool readManifest(const std::string& path, const std::string& dir, TacticsSource& out, std::string& url) const;
    void finishManifest();
    void finishBundle();
    void note(const std::string& s);

    const gd_host* host_;
    std::string bundleName_, manifestUrl_, cacheDir_;
    TacticsSource rom_, best_;
    Step step_ = Step::IDLE;
    int ticket_ = 0;
    TacticsSource pending_;
    std::string pendingPath_;
    std::string note_;
    mutable std::mutex lock_;
};

}  // namespace game
