// The bytes of a save state: plain values as they are in memory (a state goes back only into the same game on the
// same kind of phone), strings and arrays with their length first. The reader checks every length against what is
// left, so a damaged state is refused instead of read past its end.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

namespace sbr {

class StateWriter {
public:
    template <class T>
    void pod(const T& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        raw(&v, sizeof v);
    }
    void str(const std::string& s) {
        pod(uint32_t(s.size()));
        raw(s.data(), s.size());
    }
    template <class T>
    void vec(const std::vector<T>& v) {
        static_assert(std::is_trivially_copyable_v<T>);
        pod(uint32_t(v.size()));
        raw(v.data(), v.size() * sizeof(T));
    }
    void raw(const void* p, size_t n) {
        if (n) out.insert(out.end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n);
    }
    std::vector<uint8_t> out;
};

class StateReader {
public:
    StateReader(const void* data, size_t size) : p_(static_cast<const uint8_t*>(data)), left_(size) {}

    template <class T>
    T pod() {
        static_assert(std::is_trivially_copyable_v<T>);
        T v{};
        raw(&v, sizeof v);
        return v;
    }
    std::string str(size_t max = 1 << 20) {
        auto n = pod<uint32_t>();
        if (!ok || n > max || n > left_) return fail(), std::string();
        std::string s(reinterpret_cast<const char*>(p_), n);
        skip(n);
        return s;
    }
    template <class T>
    std::vector<T> vec(size_t max) {
        static_assert(std::is_trivially_copyable_v<T>);
        auto n = pod<uint32_t>();
        if (!ok || n > max || size_t(n) * sizeof(T) > left_) return fail(), std::vector<T>();
        std::vector<T> v(n);
        raw(v.data(), size_t(n) * sizeof(T));
        return v;
    }
    void raw(void* to, size_t n) {
        if (!ok || n > left_) return fail();
        if (n) std::memcpy(to, p_, n);
        skip(n);
    }
    bool done() const { return ok && left_ == 0; }
    bool ok = true;

private:
    void skip(size_t n) {
        p_ += n;
        left_ -= n;
    }
    void fail() { ok = false; }
    const uint8_t* p_;
    size_t left_;
};

}  // namespace sbr
