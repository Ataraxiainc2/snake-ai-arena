#include "sbr_runtime.h"

#include <cstdlib>
#include <vector>

namespace sapi::detail {

thread_local Ctx* tls = nullptr;

namespace {
struct FaultException {
    int fault;
};
using Retired = std::vector<std::pair<void*, i64>>;
}  // namespace

[[noreturn]] void fail(int fault) {
    if (tls && tls->fault == OK) tls->fault = fault;
    throw FaultException{fault};
}

void* alloc(i64 bytes) {
    Ctx* c = tls;
    if (bytes < 0 || bytes > c->memLimit - *c->memUsed) fail(MEMORY);
    void* p = std::calloc(1, size_t(bytes > 0 ? bytes : 1));
    if (!p) fail(MEMORY);
    *c->memUsed += bytes;
    return p;
}

void release(void* block, i64 bytes) {
    if (tls) *tls->memUsed -= bytes;
    std::free(block);
}

void retire(void* block, i64 bytes) {
    static_cast<Retired*>(tls->retired)->emplace_back(block, bytes);
}

}  // namespace sapi::detail

namespace sbr_rt {

using namespace sapi::detail;

namespace {
struct Instance {
    sapi::SnakeTactic* tactic = nullptr;
    void* storage = nullptr;
    long long mem = 0;
};

// Runs f with the call's limits; returns f's result, or -1 with call->fault set.
template <class F> int guarded(Instance& in, SbrCall* call, F f) {
    Retired retired;
    Ctx c{call->fuel, 0, call->maxDepth, OK, &in.mem, call->memLimit, &retired};
    Ctx* saved = tls;
    tls = &c;
    int r = -1;
    try {
        r = f();
    } catch (const FaultException& e) {
        if (c.fault == OK) c.fault = e.fault;
    } catch (...) {
        c.fault = CRASH;
    }
    for (auto& b : retired) release(b.first, b.second);
    tls = saved;
    call->fuel = c.fuel < 0 ? 0 : c.fuel;
    call->fault = c.fault;
    return c.fault == OK ? r : -1;
}
}  // namespace

void* create(SbrCall* call, long long size, Make make) {
    auto* in = new Instance();
    in->storage = std::calloc(1, size_t(size));
    in->mem = size;
    if (!in->storage || size > call->memLimit) {
        std::free(in->storage);
        delete in;
        call->fault = MEMORY;
        return nullptr;
    }
    guarded(*in, call, [&] {
        in->tactic = make(in->storage);
        return 0;
    });
    if (call->fault != OK) {
        std::free(in->storage);
        delete in;
        return nullptr;
    }
    return in;
}

void destroy(void* instance) {
    auto* in = static_cast<Instance*>(instance);
    if (!in) return;
    SbrCall call{1LL << 40, 1LL << 40, 1 << 20, 0};
    guarded(*in, &call, [&] {
        in->tactic->~SnakeTactic();
        return 0;
    });
    std::free(in->storage);
    delete in;
}

int decide(void* instance, const sapi::Perception* p, SbrCall* call) {
    auto* in = static_cast<Instance*>(instance);
    return guarded(*in, call, [&] { return in->tactic->decide(*p); });
}

long long memory(void* instance) { return static_cast<Instance*>(instance)->mem; }

}  // namespace sbr_rt
