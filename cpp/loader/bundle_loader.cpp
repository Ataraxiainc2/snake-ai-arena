#include "bundle_loader.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

namespace sbr {

namespace {
void* openLibrary(const std::string& path, std::string& error) {
#if defined(_WIN32)
    int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring w(size_t(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, w.data(), n);
    HMODULE h = LoadLibraryW(w.c_str());
    if (!h) error = "cannot load " + path + " (error " + std::to_string(GetLastError()) + ")";
    return h;
#else
    void* h = dlopen(path.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!h) error = std::string("cannot load ") + path + ": " + dlerror();
    return h;
#endif
}

void* symbol(void* h, const char* name) {
#if defined(_WIN32)
    return reinterpret_cast<void*>(GetProcAddress(static_cast<HMODULE>(h), name));
#else
    return dlsym(h, name);
#endif
}

void closeLibrary(void* h) {
#if defined(_WIN32)
    FreeLibrary(static_cast<HMODULE>(h));
#else
    dlclose(h);
#endif
}
}  // namespace

std::string bundleFile(const std::string& name) {
#if defined(_WIN32)
    return name + ".dll";
#else
    return name + ".so";
#endif
}

std::unique_ptr<Bundle> Bundle::open(const std::string& path, std::string& error) {
    void* h = openLibrary(path, error);
    if (!h) return nullptr;
    auto fn = reinterpret_cast<SbrBundleFn>(symbol(h, SBR_BUNDLE_SYMBOL));
    const SbrBundle* t = fn ? fn() : nullptr;
    if (!t) {
        error = path + " is not a tactics bundle";
    } else if (t->abi != SBR_BUNDLE_ABI || t->api != SAPI_VERSION) {
        error = path + " was built for another API (abi " + std::to_string(t->abi) + ", api " +
                std::to_string(t->api) + ")";
        t = nullptr;
    }
    if (!t) {
        closeLibrary(h);
        return nullptr;
    }
    std::unique_ptr<Bundle> b(new Bundle());
    b->handle_ = h;
    b->table_ = t;
    b->path_ = path;
    return b;
}

Bundle::~Bundle() {
    if (handle_) closeLibrary(handle_);
}

std::vector<std::unique_ptr<TacticEntry>> Bundle::entries(const std::string& prefix, bool reference) const {
    std::vector<std::unique_ptr<TacticEntry>> out;
    for (int i = 0; i < table_->count; i++) {
        const SbrTactic& t = table_->tactics[i];
        auto e = std::make_unique<TacticEntry>();
        e->name = prefix + t.name;
        e->file = std::string(t.name) + ".cpp";
        e->chars = t.chars;
        e->impl = &t;
        e->reference = reference;
        out.push_back(std::move(e));
    }
    return out;
}

}  // namespace sbr
