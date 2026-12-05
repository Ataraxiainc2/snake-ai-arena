// exp and integer powers computed with +, -, *, / only (in double-double precision, then rounded), so they give the
// same bits on every IEEE machine whatever its C library. The JVM's Math.exp / Math.pow are within 1 ulp; these are
// correctly rounded in all but very rare cases, so they agree with the Kotlin arena almost always (see HANDOFF.md).
#pragma once

#include <cmath>
#include <cstdint>

namespace sbr::det {

struct DD {
    double hi, lo;
};

inline DD twoSum(double a, double b) {
    double s = a + b;
    double bb = s - a;
    double e = (a - (s - bb)) + (b - bb);
    return {s, e};
}
inline DD quickTwoSum(double a, double b) {
    double s = a + b;
    return {s, b - (s - a)};
}
inline void split(double a, double& hi, double& lo) {
    double t = 134217729.0 * a;  // 2^27 + 1
    hi = t - (t - a);
    lo = a - hi;
}
inline DD twoProd(double a, double b) {
    double p = a * b;
    double ah, al, bh, bl;
    split(a, ah, al);
    split(b, bh, bl);
    double e = ((ah * bh - p) + ah * bl + al * bh) + al * bl;
    return {p, e};
}
inline DD mul(DD a, DD b) {
    DD p = twoProd(a.hi, b.hi);
    p.lo += a.hi * b.lo + a.lo * b.hi;
    return quickTwoSum(p.hi, p.lo);
}
inline DD add(DD a, DD b) {
    DD s = twoSum(a.hi, b.hi);
    s.lo += a.lo + b.lo;
    return quickTwoSum(s.hi, s.lo);
}
inline DD mulD(DD a, double b) {
    DD p = twoProd(a.hi, b);
    p.lo += a.lo * b;
    return quickTwoSum(p.hi, p.lo);
}
inline DD divD(DD a, double b) {
    double q1 = a.hi / b;
    DD p = twoProd(q1, b);
    DD r = twoSum(a.hi, -p.hi);
    r.lo += a.lo - p.lo;
    double q2 = (r.hi + r.lo) / b;
    return quickTwoSum(q1, q2);
}

// b^n for n >= 0.
inline double powInt(double b, int64_t n) {
    DD r{1.0, 0.0}, x{b, 0.0};
    while (n > 0) {
        if (n & 1) r = mul(r, x);
        x = mul(x, x);
        n >>= 1;
    }
    return r.hi + r.lo;
}

// e^x.
inline double exp(double x) {
    if (x != x) return x;
    if (x > 709.8) return INFINITY;
    if (x < -745.2) return 0.0;
    // x = k ln2 + r, |r| <= ln2 / 2; ln2 in two parts
    const DD LN2{0.6931471805599453, 2.3190468138462996e-17};
    double kd = std::nearbyint(x / LN2.hi);
    int k = int(kd);
    DD r = add(DD{x, 0.0}, mulD(LN2, -kd));
    // e^r = (e^(r / 256))^256; Taylor series for the small part
    r = divD(r, 256.0);
    DD term{1.0, 0.0}, sum{1.0, 0.0};
    for (int i = 1; i <= 12; i++) {
        term = divD(mul(term, r), double(i));
        sum = add(sum, term);
    }
    for (int i = 0; i < 8; i++) sum = mul(sum, sum);
    // scale by 2^k exactly (two steps keep the intermediate in range)
    int k1 = k / 2, k2 = k - k1;
    double v = sum.hi + sum.lo;
    return std::ldexp(std::ldexp(v, k1), k2);
}

}  // namespace sbr::det
