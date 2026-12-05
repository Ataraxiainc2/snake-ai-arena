// CPython's random module (Mersenne Twister MT19937) for the calls SNAKES.py's engine makes: seed(int), randint,
// choice and random(). Same seed, same calls: the same numbers as Python and as the Kotlin arena's PyRandom.
#pragma once

#include <cstdint>
#include <vector>

namespace sbr {

class PyRandom {
public:
    explicit PyRandom(int64_t seed) { this->seed(seed); }

    // random.seed(n) for an int n: init_by_array over the 32-bit words of |n|.
    void seed(int64_t seed) {
        uint64_t n = seed < 0 ? uint64_t(-seed) : uint64_t(seed);
        std::vector<uint32_t> key;
        do {
            key.push_back(uint32_t(n & 0xffffffffu));
            n >>= 32;
        } while (n != 0);
        initByArray(key);
    }

    // genrand_uint32()
    uint32_t nextU32() {
        if (index_ >= N) twist();
        uint32_t y = mt_[index_++];
        y ^= y >> 11;
        y ^= (y << 7) & 0x9d2c5680u;
        y ^= (y << 15) & 0xefc60000u;
        y ^= y >> 18;
        return y;
    }

    // getrandbits(k) for 0 <= k <= 32.
    uint32_t getrandbits(int k) { return k == 0 ? 0u : uint32_t(nextU32() >> (32 - k)); }

    // _randbelow(n): uniform in [0, n), n >= 1 (rejection sampling on bit_length(n) bits, as CPython 3.10+).
    int randbelow(int n) {
        int k = 32 - __builtin_clz(uint32_t(n));
        uint32_t r = getrandbits(k);
        while (r >= uint32_t(n)) r = getrandbits(k);
        return int(r);
    }

    int randint(int a, int b) { return a + randbelow(b - a + 1); }
    int choiceIndex(int size) { return randbelow(size); }

    // random(): a double in [0, 1) with 53 random bits.
    double random() {
        uint32_t a = nextU32() >> 5;
        uint32_t b = nextU32() >> 6;
        return (a * 67108864.0 + b) * (1.0 / 9007199254740992.0);
    }

private:
    static constexpr int N = 624;
    static constexpr int M = 397;
    static constexpr uint32_t MATRIX_A = 0x9908b0dfu;
    static constexpr uint32_t UPPER = 0x80000000u;
    static constexpr uint32_t LOWER = 0x7fffffffu;

    void initGenrand(uint32_t s) {
        mt_[0] = s;
        for (int i = 1; i < N; i++) {
            uint32_t prev = mt_[i - 1];
            mt_[i] = 1812433253u * (prev ^ (prev >> 30)) + uint32_t(i);
        }
        index_ = N;
    }

    void initByArray(const std::vector<uint32_t>& key) {
        initGenrand(19650218u);
        int i = 1, j = 0;
        int k = N > int(key.size()) ? N : int(key.size());
        for (; k > 0; k--) {
            uint32_t prev = mt_[i - 1];
            mt_[i] = (mt_[i] ^ ((prev ^ (prev >> 30)) * 1664525u)) + key[j] + uint32_t(j);
            i++;
            j++;
            if (i >= N) { mt_[0] = mt_[N - 1]; i = 1; }
            if (j >= int(key.size())) j = 0;
        }
        for (k = N - 1; k > 0; k--) {
            uint32_t prev = mt_[i - 1];
            mt_[i] = (mt_[i] ^ ((prev ^ (prev >> 30)) * 1566083941u)) - uint32_t(i);
            i++;
            if (i >= N) { mt_[0] = mt_[N - 1]; i = 1; }
        }
        mt_[0] = 0x80000000u;
        index_ = N;
    }

    void twist() {
        for (int kk = 0; kk < N; kk++) {
            uint32_t y = (mt_[kk] & UPPER) | (mt_[(kk + 1) % N] & LOWER);
            mt_[kk] = mt_[(kk + M) % N] ^ (y >> 1) ^ ((y & 1u) ? MATRIX_A : 0u);
        }
        index_ = 0;
    }

    uint32_t mt_[N] = {};
    int index_ = N + 1;
};

}  // namespace sbr
