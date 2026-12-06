// Opens a tactics bundle (a shared library built by tools/sbr_build.py) and lists its tactics as TacticEntry rows.
// The only platform-specific code between the engine and the tactics: LoadLibrary on Windows, dlopen elsewhere.
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "sbr_bundle.h"
#include "snake.h"

namespace sbr {

class Bundle {
public:
    // null with error set when the file is missing, not a bundle, or built for another API.
    static std::unique_ptr<Bundle> open(const std::string& path, std::string& error);
    ~Bundle();
    Bundle(const Bundle&) = delete;

    const SbrBundle& table() const { return *table_; }
    const std::string& path() const { return path_; }

    // One entry per tactic: name = prefix + tactic name; reference entries take no part in the code-size factor.
    std::vector<std::unique_ptr<TacticEntry>> entries(const std::string& prefix = "", bool reference = false) const;

private:
    Bundle() = default;
    void* handle_ = nullptr;
    const SbrBundle* table_ = nullptr;
    std::string path_;
};

// The file name of a bundle on this platform: name + ".dll" or ".so".
std::string bundleFile(const std::string& name);

}  // namespace sbr
