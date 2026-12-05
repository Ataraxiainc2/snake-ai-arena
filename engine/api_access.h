// The engine's side of snake_api.h: builds the views a tactic reads.
#pragma once

#include "snake_api.h"

namespace sapi::detail {

struct Access {
    template <class T> static View<T> view(const T* p, int n) { return View<T>(p, n); }
    static Scratch scratch(int* p, int n) {
        Scratch s;
        s.p_ = p;
        s.n_ = n;
        return s;
    }
    static EnemyList enemies(const Enemy* all, int n, int self) {
        EnemyList e;
        e.all_ = all;
        e.n_ = n;
        e.self_ = self;
        return e;
    }
    static void markCounter(Perception& p, int* c) { p.markCounter_ = c; }
    // The fuel clock behind nanosLeft(): this call's fuel, the fuel worth the whole time budget, the budget in ns.
    static void clock(Perception& p, i64 callFuel, i64 clockFuel, i64 budgetNanos) {
        p.callFuel_ = callFuel;
        p.clockFuel_ = clockFuel;
        p.budgetNanos_ = budgetNanos;
    }
    static void rivals(Perception& p, const int* best, const int* owner, const int* second) {
        p.rivalBest_ = best;
        p.rivalOwner_ = owner;
        p.rivalSecond_ = second;
    }
};

}  // namespace sapi::detail
