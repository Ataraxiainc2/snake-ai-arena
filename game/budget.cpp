#include "budget.h"

#include <algorithm>
#include <chrono>
#include <map>
#include <mutex>
#include <tuple>

#include "arena.h"
#include "text.h"

namespace game {

namespace {

constexpr double SHARE = 0.6;          // of a turn for the tactics; the rest draws, learns and moves
constexpr int WARM_TICKS = 15;
constexpr int64_t MEASURE_MS = 400;
constexpr int MIN_TICKS = 5;
constexpr int64_t SEED = 20261205;
constexpr int64_t FLOOR_DIV = 4;       // never under a quarter of the rules' fuel
constexpr int64_t CEIL_MUL = 32;       // nor over 32 times it

using Key = std::tuple<std::vector<const void*>, int, int, int, int, std::string>;
std::mutex cacheLock;
std::map<Key, double> cache;

int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

void readDevice(Budget& b, const gd_host* host) {
    b.thermal = host ? host->thermal_status() : -1;
    b.headroom = host ? host->thermal_headroom(10) : -1;
    int charging = 0;
    b.level = host ? host->battery(&charging) : -1;
    b.charging = charging != 0;
    // Android's thermal status: 2 moderate, 3 severe, 4+ critical and worse
    b.heat = b.thermal >= 4 ? 0.2 : b.thermal == 3 ? 0.35 : b.thermal == 2 ? 0.6 : 1.0;
    if (b.headroom > 0.9f) b.heat *= 0.7;  // about to throttle
    b.battery = 1.0;
    if (b.level >= 0 && !b.charging) b.battery = b.level < 15 ? 0.5 : b.level < 30 ? 0.75 : 1.0;
}

void apply(Budget& b) {
    if (b.locked || b.fuelPerMs <= 0 || b.tactics <= 0) {
        b.perCall = b.rule;
    } else {
        double total = b.fuelPerMs * b.turnMs * SHARE * b.heat * b.battery;
        int64_t per = int64_t(total / b.tactics);
        b.perCall = std::clamp<int64_t>(per, std::max<int64_t>(1, b.rule / FLOOR_DIV), b.rule * CEIL_MUL);
        // fuelPerMs is every thread together; one call runs on one thread
        double perThread = b.fuelPerMs / std::max(1, std::min(b.threads, b.tactics));
        b.callNanos = std::max<int64_t>(1, int64_t(double(b.perCall) / perThread * 1e6));
    }
    b.lowest = b.lowest ? std::min(b.lowest, b.perCall) : b.perCall;
    b.highest = std::max(b.highest, b.perCall);
}

}  // namespace

double measureFuelPerMs(const BudgetPlan& plan) {
    int n = int(plan.tactics.size());
    if (n == 0 || plan.locked) return 0;
    std::vector<const void*> ids;
    for (auto* t : plan.tactics) ids.push_back(t->impl);
    Key key{ids, plan.width, plan.height, plan.threads, plan.snakes, plan.bundleSha};
    {
        std::lock_guard<std::mutex> g(cacheLock);
        auto it = cache.find(key);
        if (it != cache.end()) return it->second;
    }
    sbr::ArenaConfig cfg;
    cfg.width = plan.width;
    cfg.height = plan.height;
    cfg.snakes = n;
    cfg.foods = sbr::Rules::defaultFoods(plan.snakes);
    cfg.seed = SEED;
    cfg.fuel = -1;  // unlimited: each call stops where the tactic's own clock (the rules' budget) says
    cfg.budgetNanos = sbr::Rules::budgetNanos(plan.snakes);
    cfg.threads = plan.threads;
    sbr::Arena arena(cfg, plan.tactics);
    for (int i = 0; i < WARM_TICKS; i++) arena.tick();
    double fuel = 0, ns = 0;
    int ticks = 0;
    int64_t start = nowMs();
    while (ticks < MIN_TICKS || nowMs() - start < MEASURE_MS) {
        arena.tick();
        for (auto& s : arena.snakes)
            if (s->kind == sbr::Kind::TACTIC) fuel += double(s->fuelUsed);
        ns += double(arena.lastDecideNanos);
        ticks++;
        if (ticks > 2000) break;
    }
    double rate = ns > 0 ? fuel / (ns / 1e6) : 0;
    std::lock_guard<std::mutex> g(cacheLock);
    cache[key] = rate;
    return rate;
}

Budget budgetFor(const BudgetPlan& plan, double fuelPerMs, const gd_host* host) {
    Budget b;
    b.locked = plan.locked;
    b.tactics = int(plan.tactics.size());
    b.rule = plan.locked && plan.lockedFuel > 0 ? plan.lockedFuel : sbr::Rules::budgetFuel(plan.snakes);
    b.fuelPerMs = fuelPerMs;
    b.turnMs = 1000.0 / std::max(1, plan.turnsPerSecond);
    b.threads = plan.threads;
    // the rules' clock unless the device's measure replaces it (apply)
    b.callNanos = plan.locked && plan.lockedFuel > 0 ? plan.lockedFuel * 1'000'000 / sbr::Rules::FUEL_PER_MS
                                                     : sbr::Rules::budgetNanos(plan.snakes);
    readDevice(b, host);
    apply(b);
    return b;
}

void refresh(Budget& b, const gd_host* host) {
    if (b.locked || b.fuelPerMs <= 0) return;
    readDevice(b, host);
    apply(b);
}

std::string Budget::describe() const {
    if (locked)
        return fmt(tr("%1 de combustible por jugada (fijo, igual en todo equipo)", "%1 fuel per move (fixed, the same on every device)",
                      "%1 de combustível por jogada (fixo, igual em todo aparelho)"),
                   {num(perCall)});
    if (fuelPerMs <= 0)
        return fmt(tr("%1 de combustible por jugada (las reglas)", "%1 fuel per move (the rules')", "%1 de combustível por jogada (as regras)"),
                   {num(perCall)});
    std::string s = fmt(tr("%1 de combustible por jugada · este equipo: %2/ms con %3 hilos · reglas: %4",
                           "%1 fuel per move · this device: %2/ms on %3 threads · rules: %4",
                           "%1 de combustível por jogada · este aparelho: %2/ms com %3 threads · regras: %4"),
                        {num(perCall), num((long long)fuelPerMs), std::to_string(threads), num(rule)});
    s += fmt(tr(" · %1 ms por jugada", " · %1 ms per move", " · %1 ms por jogada"), {game::fixed(callNanos / 1e6, 1)});
    if (heat < 1) s += fmt(tr(" · calor x%1", " · heat x%1", " · calor x%1"), {game::fixed(heat, 2)});
    if (battery < 1) s += fmt(tr(" · batería x%1", " · battery x%1", " · bateria x%1"), {game::fixed(battery, 2)});
    return s;
}

std::string Budget::brief() const {
    std::string s = num(perCall) + tr(" comb.", " fuel", " comb.");
    if (heat < 1) s += " " + std::string(tr("calor", "heat", "calor"));
    if (battery < 1) s += " " + std::string(tr("bat.", "batt.", "bat."));
    return s;
}

}  // namespace game
