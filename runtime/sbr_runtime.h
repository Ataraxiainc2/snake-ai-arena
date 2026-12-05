// The bundle runtime: what every tactics bundle links besides its tactics. It runs each call with its fuel, depth and
// memory limits and turns any fault into a lost turn; no exception leaves the bundle.
#pragma once

#include "sbr_bundle.h"
#include "snake_api.h"

#if defined(_WIN32)
#define SBR_EXPORT extern "C" __declspec(dllexport)
#else
#define SBR_EXPORT extern "C" __attribute__((visibility("default")))
#endif

namespace sbr_rt {

using Make = sapi::SnakeTactic* (*)(void* storage);

void* create(SbrCall* call, long long size, Make make);
void destroy(void* instance);
int decide(void* instance, const sapi::Perception* p, SbrCall* call);
long long memory(void* instance);

}  // namespace sbr_rt
