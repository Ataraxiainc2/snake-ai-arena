#include "updates.h"

#include <filesystem>

#include "json.h"
#include "sha256.h"
#include "text.h"

namespace fs = std::filesystem;

namespace game {

namespace {

constexpr const char* DEFAULT_BUNDLE = "tactics-android-arm64.so";

// key=value lines (# starts a comment).
std::string cfgValue(const std::string& text, const std::string& key) {
    size_t i = 0;
    while (i < text.size()) {
        size_t end = text.find('\n', i);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(i, end - i);
        i = end + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        size_t eq = line.find('=');
        if (eq != std::string::npos && line.substr(0, eq) == key) return line.substr(eq + 1);
    }
    return {};
}

std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    while (!s.empty() && s.front() == ' ') s.erase(s.begin());
    return s;
}

bool newer(const TacticsSource& a, const TacticsSource& b) {
    if (a.sha256 == b.sha256) return false;
    if (a.built.empty() || b.built.empty()) return !a.built.empty() || b.built.empty();
    return a.built > b.built;
}

}  // namespace

Updates::Updates(const gd_host* host) : host_(host) {
    std::string romDir = host->rom_dir;
    std::string cfg = readFile(romDir + "/game.cfg");
    bundleName_ = cfgValue(cfg, "bundle");
    if (bundleName_.empty()) bundleName_ = DEFAULT_BUNDLE;
    manifestUrl_ = cfgValue(cfg, "manifest_url");
    cacheDir_ = std::string(host->cache_dir) + "/tactics";
    std::string override = trim(readFile(std::string(host->cache_dir) + "/manifest_url.txt"));
    if (!override.empty()) manifestUrl_ = override;
    std::string url;
    readManifest(romDir + "/tactics/manifest.json", romDir + "/tactics", rom_, url);
    best_ = rom_;
    // a bundle verified on an earlier launch, newer than the ROM's: played offline too
    TacticsSource kept;
    if (readManifest(cacheDir_ + "/manifest.json", cacheDir_, kept, url) && newer(kept, rom_) &&
        sha256File(kept.path) == kept.sha256) {
        kept.updated = true;
        best_ = kept;
    }
    std::error_code ec;
    fs::create_directories(cacheDir_, ec);
    if (!manifestUrl_.empty()) {
        ticket_ = host_->fetch(manifestUrl_.c_str(), (cacheDir_ + "/manifest.new.json").c_str());
        if (ticket_ > 0) step_ = Step::MANIFEST;
    }
    if (step_ == Step::IDLE) step_ = Step::DONE;
}

bool Updates::readManifest(const std::string& path, const std::string& dir, TacticsSource& out, std::string& url) const {
    bool ok = false;
    Json m = Json::parse(readFile(path), &ok);
    if (!ok || m.type != Json::OBJECT) return false;
    const Json& b = m["bundles"][bundleName_];
    if (b.type != Json::OBJECT) return false;
    out.sha256 = b.str("sha256");
    out.built = m.str("built");
    out.commit = m.str("commit");
    const Json& t = b["tactics"]["tactics"];
    out.tactics = t.type == Json::ARRAY ? int(t.a.size()) : 0;
    out.path = dir + "/" + (out.sha256.empty() ? bundleName_ : "tactics-" + out.sha256.substr(0, 16) + ".so");
    url = b.str("url");
    // the ROM's copy keeps its plain name
    if (!fs::exists(out.path) && fs::exists(dir + "/" + bundleName_)) out.path = dir + "/" + bundleName_;
    return !out.sha256.empty();
}

void Updates::note(const std::string& s) {
    note_ = s;
    host_->log(("tactics: " + s).c_str());
}

void Updates::poll() {
    std::lock_guard<std::mutex> g(lock_);
    if (step_ == Step::MANIFEST) {
        int s = host_->fetch_status(ticket_);
        if (s < 0) {
            note("no manifest at " + manifestUrl_);
            step_ = Step::DONE;
        } else if (s > 0) {
            finishManifest();
        }
    } else if (step_ == Step::BUNDLE) {
        int s = host_->fetch_status(ticket_);
        if (s < 0) {
            note("bundle download failed");
            step_ = Step::DONE;
        } else if (s > 0) {
            finishBundle();
        }
    }
}

void Updates::finishManifest() {
    std::string url;
    TacticsSource remote;
    std::string fresh = cacheDir_ + "/manifest.new.json";
    if (!readManifest(fresh, cacheDir_, remote, url)) {
        note("the manifest does not list " + bundleName_);
        step_ = Step::DONE;
        return;
    }
    if (!newer(remote, best_)) {
        note("up to date");
        step_ = Step::DONE;
        return;
    }
    if (sha256File(remote.path) == remote.sha256) {  // downloaded before
        remote.updated = true;
        best_ = remote;
        std::error_code ec;
        fs::rename(fresh, cacheDir_ + "/manifest.json", ec);
        note("newer bundle already here");
        step_ = Step::DONE;
        return;
    }
    if (url.empty()) url = manifestUrl_.substr(0, manifestUrl_.find_last_of('/') + 1) + bundleName_;
    pending_ = remote;
    pendingPath_ = remote.path;
    ticket_ = host_->fetch(url.c_str(), pendingPath_.c_str());
    step_ = ticket_ > 0 ? Step::BUNDLE : Step::DONE;
    note("downloading " + url);
}

void Updates::finishBundle() {
    step_ = Step::DONE;
    std::error_code ec;
    if (sha256File(pendingPath_) != pending_.sha256) {
        fs::remove(pendingPath_, ec);
        note("downloaded bundle does not match its sha256: kept the old one");
        return;
    }
    // Android loads no writable native library
    fs::permissions(pendingPath_, fs::perms::owner_read | fs::perms::group_read | fs::perms::others_read, ec);
    fs::rename(cacheDir_ + "/manifest.new.json", cacheDir_ + "/manifest.json", ec);
    // older downloads go
    const fs::path kept = fs::path(pendingPath_).filename();  // by name: the separators differ on the PC
    for (auto& e : fs::directory_iterator(cacheDir_, ec)) {
        std::string n = e.path().filename().string();
        if (n.rfind("tactics-", 0) == 0 && e.path().filename() != kept) {
            fs::permissions(e.path(), fs::perms::owner_write, fs::perm_options::add, ec);
            fs::remove(e.path(), ec);
        }
    }
    pending_.updated = true;
    best_ = pending_;
    note("updated to " + best_.built);
}

TacticsSource Updates::current() const {
    std::lock_guard<std::mutex> g(lock_);
    return best_;
}

TacticsSource Updates::rom() const { return rom_; }

std::string Updates::status() const {
    std::lock_guard<std::mutex> g(lock_);
    std::string when = best_.built.size() >= 10 ? best_.built.substr(0, 10) : std::string("?");
    std::string which = best_.updated ? fmt(tr("%1 tácticas, actualizadas (%2)", "%1 tactics, updated (%2)", "%1 táticas, atualizadas (%2)"),
                                            {std::to_string(best_.tactics), when})
                                      : fmt(tr("%1 tácticas, copia de la ROM (%2)", "%1 tactics, the ROM's copy (%2)", "%1 táticas, cópia da ROM (%2)"),
                                            {std::to_string(best_.tactics), when});
    if (step_ == Step::MANIFEST || step_ == Step::BUNDLE)
        which += tr(" · buscando una versión nueva…", " · looking for a newer one…", " · procurando uma versão nova…");
    return which;
}

}  // namespace game
