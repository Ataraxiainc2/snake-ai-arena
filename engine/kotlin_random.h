// kotlin.random.Random(seed: Long): the XorWow generator the Kotlin arena's DQN (Brain) and check battery use, with
// the same nextInt(until) and nextDouble(), so both draw the same numbers from the same seed.
#pragma once

#include <cstdint>

namespace sbr {

class KotlinRandom {
public:
    explicit KotlinRandom(int64_t seed) : KotlinRandom(int32_t(seed), int32_t(seed >> 32)) {}

    int32_t nextInt() {
        uint32_t t = x_;
        t ^= t >> 2;
        x_ = y_;
        y_ = z_;
        z_ = w_;
        uint32_t v0 = v_;
        w_ = v0;
        t = (t ^ (t << 1)) ^ v0 ^ (v0 << 4);
        v_ = t;
        addend_ += 362437u;
        return int32_t(t + addend_);
    }

    // nextBits(n): the upper n bits of nextInt() (0 when n is 0).
    int32_t nextBits(int n) {
        uint32_t r = uint32_t(nextInt());
        return n == 0 ? 0 : int32_t(r >> (32 - n));
    }

    // nextInt(until): uniform in [0, until), until > 0.
    int32_t nextInt(int32_t until) {
        int32_t n = until;
        if ((n & -n) == n) return nextBits(31 - __builtin_clz(uint32_t(n)));
        int32_t bits, v;
        do {
            bits = int32_t(uint32_t(nextInt()) >> 1);
            v = bits % n;
        } while (int32_t(uint32_t(bits) - uint32_t(v) + uint32_t(n - 1)) < 0);
        return v;
    }

    // nextDouble(): 53 bits in [0, 1).
    double nextDouble() {
        int64_t hi = nextBits(26);
        int64_t lo = nextBits(27);
        return double((hi << 27) + lo) / double(int64_t(1) << 53);
    }

private:
    KotlinRandom(int32_t s1, int32_t s2)
        : x_(uint32_t(s1)), y_(uint32_t(s2)), z_(0), w_(0), v_(~uint32_t(s1)),
          addend_((uint32_t(s1) << 10) ^ (uint32_t(s2) >> 4)) {
        for (int i = 0; i < 64; i++) nextInt();
    }
    uint32_t x_, y_, z_, w_, v_, addend_;
};

}  // namespace sbr
