// snake_api.h: the contract between a Snake Battle Royale tactic and the engine (Safe C++).
//
// A tactic file includes only this header and defines one class derived from sapi::SnakeTactic. The checker
// (tools/checker) enforces the safe subset and inserts the fuel counter; everything in sapi::detail is reserved for
// the engine, the checker and the bundle runtime. Same names as the Kotlin arena's arena/api/Api.kt.
//
// This header includes nothing, so the checker can parse a tactic for any target without a C++ library.
#pragma once

#define SAPI_VERSION 2

namespace sapi {

using i8 = signed char;
using i64 = long long;

namespace detail {

// Why a call stopped early (CallInfo::fault).
enum Fault : int {
    OK = 0,
    FUEL = 1,      // out of fuel: the turn is lost (a timeout)
    BOUNDS = 2,    // index out of range
    ARITH = 3,     // integer division or remainder by zero
    DEPTH = 4,     // call depth above the limit
    MEMORY = 5,    // above the memory limit of one tactic instance
    CRASH = 6,     // anything else the runtime caught
};

// Per thread, set by the bundle runtime around each call into a tactic.
struct Ctx {
    i64 fuel;       // units left in this call; one per function entry and loop iteration
    int depth;      // current call depth
    int maxDepth;
    int fault;
    i64* memUsed;   // bytes held by the instance being run
    i64 memLimit;
    void* retired;  // blocks freed after the call (see Vec), a runtime list
};

// Defined by the bundle runtime (runtime/sbr_runtime.cpp).
extern thread_local Ctx* tls;
[[noreturn]] void fail(int fault);
void* alloc(i64 bytes);              // zeroed; counts against memLimit
void release(void* block, i64 bytes);
void retire(void* block, i64 bytes); // released at the end of the call (old Vec storage)

inline void charge(i64 units) {
    Ctx* c = tls;
    c->fuel -= units;
    if (c->fuel < 0) fail(FUEL);
}

// Inserted by the checker at the top of every function and lambda body.
struct Frame {
    Ctx* c;
    Frame() : c(tls) {
        if (--c->fuel < 0) fail(FUEL);
        if (++c->depth > c->maxDepth) fail(DEPTH);
    }
    ~Frame() { --c->depth; }
    Frame(const Frame&) = delete;
    void tick() const {
        if (--c->fuel < 0) fail(FUEL);
    }
};

// Type traits (no <type_traits> here).
template <class T> struct IsInt { static constexpr bool value = false; };
template <> struct IsInt<char> { static constexpr bool value = true; };
template <> struct IsInt<signed char> { static constexpr bool value = true; };
template <> struct IsInt<unsigned char> { static constexpr bool value = true; };
template <> struct IsInt<short> { static constexpr bool value = true; };
template <> struct IsInt<unsigned short> { static constexpr bool value = true; };
template <> struct IsInt<int> { static constexpr bool value = true; };
template <> struct IsInt<unsigned> { static constexpr bool value = true; };
template <> struct IsInt<long> { static constexpr bool value = true; };
template <> struct IsInt<unsigned long> { static constexpr bool value = true; };
template <> struct IsInt<long long> { static constexpr bool value = true; };
template <> struct IsInt<unsigned long long> { static constexpr bool value = true; };
template <class T> struct IsSigned { static constexpr bool value = T(-1) < T(0); };
template <class T> struct Bits { static constexpr int value = int(sizeof(T)) * 8; };

// Integer / and % with Java's results: x / 0 faults (as Kotlin's ArithmeticException), MIN / -1 wraps.
template <class A, class B> auto div(A a, B b) -> decltype(a / b) {
    using R = decltype(a / b);
    if constexpr (IsInt<R>::value) {
        R x = R(a), y = R(b);
        if (y == R(0)) fail(ARITH);
        if constexpr (IsSigned<R>::value) {
            if (y == R(-1)) return R(R(0) - x);
        }
        return R(x / y);
    } else {
        return a / b;
    }
}
template <class A, class B> auto mod(A a, B b) -> decltype(a % b) {
    using R = decltype(a % b);
    R x = R(a), y = R(b);
    if (y == R(0)) fail(ARITH);
    if constexpr (IsSigned<R>::value) {
        if (y == R(-1)) return R(0);
    }
    return R(x % y);
}
// Shifts with Java's results: the count is taken modulo the width of the promoted left operand.
template <class A, class B> auto shl(A a, B b) -> decltype(a << b) {
    using R = decltype(a << b);
    return R(R(a) << (int(b) & (Bits<R>::value - 1)));
}
template <class A, class B> auto shr(A a, B b) -> decltype(a >> b) {
    using R = decltype(a >> b);
    return R(R(a) >> (int(b) & (Bits<R>::value - 1)));
}
template <class A, class B> A& div_eq(A& a, B b) { return a = A(div(a, b)); }
template <class A, class B> A& mod_eq(A& a, B b) { return a = A(mod(a, b)); }
template <class A, class B> A& shl_eq(A& a, B b) { return a = A(shl(a, b)); }
template <class A, class B> A& shr_eq(A& a, B b) { return a = A(shr(a, b)); }

// Floating point to integer with Java's results: NaN is 0, out of range saturates.
template <class T> T f2i(double v) {
    if (v != v) return T(0);
    constexpr bool sig = IsSigned<T>::value;
    constexpr int bits = Bits<T>::value - (sig ? 1 : 0);
    // 2^bits as a double: the first value above the range
    double top = 1.0;
    for (int i = 0; i < bits; i++) top *= 2.0;
    if (v >= top) return sig ? T(~(T(1) << bits)) : T(~T(0));
    if (sig ? v <= -top : v <= -1.0) return sig ? T(T(1) << bits) : T(0);
    return T(v);
}

struct Access;  // the engine's door to the private parts below

}  // namespace detail

// ---- containers ---------------------------------------------------------------------------------------------------

template <class C, class T> class Iter {
public:
    Iter(const C& c, int i) : c_(c), i_(i) {}
    decltype(auto) operator*() const { return c_[i_]; }
    Iter& operator++() {
        ++i_;
        return *this;
    }
    bool operator!=(const Iter& o) const { return i_ != o.i_; }

private:
    const C& c_;
    int i_;
};

// A read-only, bounds-checked view of engine memory; valid only during decide(). Never keep one in a field.
template <class T> class View {
public:
    View() = default;
    int size() const { return n_; }
    bool empty() const { return n_ == 0; }
    const T& operator[](int i) const {
        if (unsigned(i) >= unsigned(n_)) detail::fail(detail::BOUNDS);
        return p_[i];
    }
    const T& last() const { return (*this)[n_ - 1]; }
    bool contains(const T& v) const { return indexOf(v) >= 0; }
    // The first index holding v, or -1.
    int indexOf(const T& v) const {
        detail::charge(1 + n_ / 16);
        for (int i = 0; i < n_; i++)
            if (p_[i] == v) return i;
        return -1;
    }
    Iter<View, T> begin() const { return Iter<View, T>(*this, 0); }
    Iter<View, T> end() const { return Iter<View, T>(*this, n_); }

private:
    View(const T* p, int n) : p_(p), n_(n) {}
    const T* p_ = nullptr;
    int n_ = 0;
    friend struct detail::Access;
};

// Writable engine scratch (Perception::marks, Perception::queue): shared by the snakes deciding on one thread.
class Scratch {
public:
    int size() const { return n_; }
    int& operator[](int i) const {
        if (unsigned(i) >= unsigned(n_)) detail::fail(detail::BOUNDS);
        return p_[i];
    }

private:
    int* p_ = nullptr;
    int n_ = 0;
    friend struct detail::Access;
};

// A growable, bounds-checked array owned by the tactic. Elements: numbers, bools and plain structs of them.
// Storage counts against the instance's memory limit. A reference into a Vec stays readable after the Vec grows
// (the old storage is released only when the call ends), so a stale reference reads old values, never freed memory.
template <class T> class Vec {
    static_assert(__is_trivially_copyable(T) && __is_trivially_destructible(T),
                  "Vec elements must be numbers, bools or plain structs of them");

public:
    Vec() = default;
    explicit Vec(int n) { assign(n, T()); }
    Vec(int n, const T& v) { assign(n, v); }
    Vec(const Vec& o) { copy(o); }
    Vec(Vec&& o) : p_(o.p_), n_(o.n_), cap_(o.cap_) {
        o.p_ = nullptr;
        o.n_ = o.cap_ = 0;
    }
    Vec& operator=(const Vec& o) {
        if (this != &o) copy(o);
        return *this;
    }
    Vec& operator=(Vec&& o) {
        if (this != &o) {
            free();
            p_ = o.p_;
            n_ = o.n_;
            cap_ = o.cap_;
            o.p_ = nullptr;
            o.n_ = o.cap_ = 0;
        }
        return *this;
    }
    ~Vec() { free(); }

    int size() const { return n_; }
    bool empty() const { return n_ == 0; }
    T& operator[](int i) {
        if (unsigned(i) >= unsigned(n_)) detail::fail(detail::BOUNDS);
        return p_[i];
    }
    const T& operator[](int i) const {
        if (unsigned(i) >= unsigned(n_)) detail::fail(detail::BOUNDS);
        return p_[i];
    }
    T& last() { return (*this)[n_ - 1]; }
    const T& last() const { return (*this)[n_ - 1]; }

    void resize(int n) { resize(n, T()); }
    void resize(int n, const T& v) {
        if (n < 0) detail::fail(detail::BOUNDS);
        reserve(n);
        detail::charge(1 + (n > n_ ? n - n_ : 0) / 16);
        for (int i = n_; i < n; i++) p_[i] = v;
        n_ = n;
    }
    void assign(int n, const T& v) {
        if (n < 0) detail::fail(detail::BOUNDS);
        reserve(n);
        detail::charge(1 + n / 16);
        for (int i = 0; i < n; i++) p_[i] = v;
        n_ = n;
    }
    void fill(const T& v) {
        detail::charge(1 + n_ / 16);
        for (int i = 0; i < n_; i++) p_[i] = v;
    }
    void clear() { n_ = 0; }
    void push_back(const T& v) {
        if (n_ == cap_) reserve(cap_ < 8 ? 8 : cap_ * 2);
        p_[n_++] = v;
    }
    void pop_back() {
        if (n_ == 0) detail::fail(detail::BOUNDS);
        n_--;
    }
    bool contains(const T& v) const { return indexOf(v) >= 0; }
    // The first index holding v, or -1.
    int indexOf(const T& v) const {
        detail::charge(1 + n_ / 16);
        for (int i = 0; i < n_; i++)
            if (p_[i] == v) return i;
        return -1;
    }
    void reserve(int n) {
        if (n <= cap_) return;
        i64 bytes = i64(n) * i64(sizeof(T));
        detail::charge(1 + n_ / 16);
        T* q = static_cast<T*>(detail::alloc(bytes));
        for (int i = 0; i < n_; i++) q[i] = p_[i];
        if (p_) detail::retire(p_, i64(cap_) * i64(sizeof(T)));
        p_ = q;
        cap_ = n;
    }
    Iter<Vec, T> begin() const { return Iter<Vec, T>(*this, 0); }
    Iter<Vec, T> end() const { return Iter<Vec, T>(*this, n_); }

private:
    void copy(const Vec& o) {
        n_ = 0;
        reserve(o.n_);
        detail::charge(1 + o.n_ / 16);
        for (int i = 0; i < o.n_; i++) p_[i] = o.p_[i];
        n_ = o.n_;
    }
    void free() {
        if (p_) detail::release(p_, i64(cap_) * i64(sizeof(T)));
        p_ = nullptr;
        n_ = cap_ = 0;
    }
    T* p_ = nullptr;
    int n_ = 0;
    int cap_ = 0;
};

// Four values indexed by a move (Move::DX, Move::DY).
class Table4 {
public:
    constexpr Table4(int a, int b, int c, int d) : a_(a), b_(b), c_(c), d_(d) {}
    constexpr int operator[](int m) const {
        if (m == 0) return a_;
        if (m == 1) return b_;
        if (m == 2) return c_;
        if (m == 3) return d_;
        detail::fail(detail::BOUNDS);
    }

private:
    int a_, b_, c_, d_;
};

// ---- the API ------------------------------------------------------------------------------------------------------

struct Move {
    static constexpr int UP = 0;
    static constexpr int DOWN = 1;
    static constexpr int LEFT = 2;
    static constexpr int RIGHT = 3;
    // Cell offsets per move; y grows downwards.
    static constexpr Table4 DX{0, 0, -1, 1};
    static constexpr Table4 DY{-1, 1, 0, 0};
};

// Another living snake this turn. body: cells, head first (cell = y * width + x).
struct Enemy {
    int id = 0;
    int score = 0;
    int direction = 0;
    View<int> body;
};

// Every snake but the one deciding, in id order.
class EnemyList {
public:
    int size() const { return n_ > 0 ? n_ - 1 : 0; }
    bool empty() const { return size() == 0; }
    const Enemy& operator[](int i) const {
        if (unsigned(i) >= unsigned(size())) detail::fail(detail::BOUNDS);
        return all_[i < self_ ? i : i + 1];
    }
    Iter<EnemyList, Enemy> begin() const { return Iter<EnemyList, Enemy>(*this, 0); }
    Iter<EnemyList, Enemy> end() const { return Iter<EnemyList, Enemy>(*this, size()); }

private:
    const Enemy* all_ = nullptr;
    int n_ = 0;
    int self_ = 0;
    friend struct detail::Access;
};

// What a snake knows when it decides. Read-only (but marks and queue) and valid only during decide().
class Perception {
public:
    int width = 0;
    int height = 0;
    i64 turn = 0;
    int myId = 0;
    int myScore = 0;
    int myDirection = 0;  // a Move: the last move (at birth the random one the snake starts with)
    View<int> myBody;     // head first
    View<int> foods;
    EnemyList enemies;
    View<i8> bodies;      // per cell, body cells of all snakes there (this one included), capped at 127
    bool selfCollision = false;
    bool selfCollisionWarning = false;
    bool wallCollision = false;
    bool enemyCollision = false;
    bool toroidal = true;
    View<int> validMoves;  // moves that do not reverse into the neck (all 4 at length 1), in UP, DOWN, LEFT, RIGHT order
    int turnsWithoutFood = 0;
    int starvationTurns = 0;
    float previousReward = 0;  // +15 ate, -15 died, +1 closer to the target food, -1.2 farther (-3 more in own body)
    bool diedLastStep = false;
    View<float> stateVector16;  // the same 16 values as SNAKES.py's state_vector_16

    // Scratch for searches: one int per cell and a queue of width * height + 1, shared with the other snakes
    // deciding on this thread. newMark() returns a value no cell of marks holds yet.
    Scratch marks;
    Scratch queue;
    int newMark() const {
        int& c = *markCounter_;
        if (c == 0x7fffffff) {
            for (int i = 0; i < marks.size(); i++) marks[i] = 0;
            c = 0;
        }
        return ++c;
    }

    // Fuel left in this call (the budget is the same on every phone and PC); negative never: at 0 the call ends.
    i64 fuelLeft() const { return detail::tls->fuel; }

    // Kotlin's nanosLeft(), on a clock made of fuel so that it is the same on every machine: the call's time budget
    // in nanoseconds, less the fuel used so far at the rate the budget gives (budget / fuel per call; 4 ns per unit
    // with today's rules). It reaches 0 when the fuel runs out, so a loop that stops at nanosLeft() <= 0 never sees
    // it: the call is cut off first. Use it to scale a search to the budget (fewer snakes, more time per call).
    i64 nanosLeft() const {
        i64 left = clockFuel_ - (callFuel_ - detail::tls->fuel);
        if (left < -clockFuel_) left = -clockFuel_;
        // in double: exact while |left| * budget < 2^53 (always with today's rules), never overflowing past it
        return clockFuel_ > 0 ? i64(double(left) * double(budgetNanos_) / double(clockFuel_)) : 0;
    }

    // The distance from foods[i] to the nearest enemy head, in moves on an empty board (Manhattan, the shorter way
    // round while toroidal); 0x7fffffff when there are no enemies.
    int foodRivalDistance(int i) const {
        if (unsigned(i) >= unsigned(foods.size())) detail::fail(detail::BOUNDS);
        return rivalOwner_[i] != myId ? rivalBest_[i] : rivalSecond_[i];
    }

    Perception() = default;
    Perception(const Perception&) = delete;
    Perception& operator=(const Perception&) = delete;

private:
    int* markCounter_ = nullptr;
    i64 callFuel_ = 0;     // the fuel this call started with
    i64 clockFuel_ = 0;    // the fuel that stands for the whole time budget (callFuel_, unless fuel is unlimited)
    i64 budgetNanos_ = 0;  // the call's time budget
    const int* rivalBest_ = nullptr;
    const int* rivalOwner_ = nullptr;
    const int* rivalSecond_ = nullptr;
    friend struct detail::Access;
};

// A tactic: one instance per snake per game. decide() returns Move::UP, DOWN, LEFT or RIGHT, one of p.validMoves.
class SnakeTactic {
public:
    virtual ~SnakeTactic() = default;
    virtual int decide(const Perception& p) = 0;
};

// Numbers without a library: all exact (IEEE), so the same on every machine.
inline int abs(int v) { return v < 0 ? -v : v; }
inline i64 abs(i64 v) { return v < 0 ? -v : v; }
inline double abs(double v) { return v < 0 ? -v : v; }
inline float abs(float v) { return v < 0 ? -v : v; }
template <class T> constexpr T min(T a, T b) { return b < a ? b : a; }
template <class T> constexpr T max(T a, T b) { return a < b ? b : a; }
template <class T> constexpr T clamp(T v, T lo, T hi) { return v < lo ? lo : (hi < v ? hi : v); }
inline double sqrt(double v) { return __builtin_sqrt(v); }
inline float sqrt(float v) { return __builtin_sqrtf(v); }
inline double floor(double v) { return __builtin_floor(v); }
inline double ceil(double v) { return __builtin_ceil(v); }
// floorMod as Kotlin's Math.floorMod: the result has the sign of m.
inline int floorMod(int v, int m) {
    int r = detail::mod(v, m);
    return (r != 0 && ((r < 0) != (m < 0))) ? r + m : r;
}

constexpr int INT_MAX_VALUE = 0x7fffffff;
constexpr int INT_MIN_VALUE = -0x7fffffff - 1;
constexpr i64 LONG_MAX_VALUE = 0x7fffffffffffffffLL;
constexpr i64 LONG_MIN_VALUE = -LONG_MAX_VALUE - 1;

}  // namespace sapi
