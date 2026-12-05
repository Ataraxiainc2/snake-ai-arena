// sbr_bundle.h: the plain C entry table of a tactics bundle (one shared library holding many checked tactics).
// The engine calls tactics only through these function pointers; nothing else crosses the library boundary.
#pragma once

#include "snake_api.h"

#define SBR_BUNDLE_ABI 1

extern "C" {

// One call into a tactic. In: fuel, maxDepth, memLimit. Out: fuel left, fault (sapi::detail::Fault).
struct SbrCall {
    long long fuel;
    long long memLimit;
    int maxDepth;
    int fault;
};

struct SbrTactic {
    const char* name;    // the file name without .cpp: the snake's name
    const char* sha256;  // of the source file as checked
    int chars;           // source size, for the code-size factor
    void* (*create)(SbrCall* call);                                // a new instance (null on failure)
    void (*destroy)(void* instance);
    int (*decide)(void* instance, const sapi::Perception* p, SbrCall* call);  // a move, or -1 with call->fault set
    long long (*memory)(void* instance);                           // bytes the instance holds now
};

struct SbrBundle {
    int abi;      // SBR_BUNDLE_ABI
    int api;      // SAPI_VERSION
    int count;
    const SbrTactic* tactics;
};

// Exported by every bundle.
typedef const SbrBundle* (*SbrBundleFn)(void);
}

#define SBR_BUNDLE_SYMBOL "sbr_bundle"
