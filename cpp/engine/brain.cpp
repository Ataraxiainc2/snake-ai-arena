#include "brain.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

#include "det_math.h"
#include "names.h"

namespace sbr {

Brain::Brain(int64_t seed, int hidden)
    : hidden(hidden), random_(seed) {
    online = std::make_unique<Net>(Rules::STATE_SIZE, hidden, 4, random_);
    target = std::make_unique<Net>(Rules::STATE_SIZE, hidden, 4, random_);
    target->copyFrom(*online);
    m_.assign(online->p.size(), 0.f);
    v_.assign(online->p.size(), 0.f);
    grads_.assign(online->p.size(), 0.f);
    bufS_.assign(size_t(CAPACITY) * Rules::STATE_SIZE, 0.f);
    bufN_.assign(size_t(CAPACITY) * Rules::STATE_SIZE, 0.f);
    bufR_.assign(CAPACITY, 0.f);
    bufA_.assign(CAPACITY, 0);
    bufD_.assign(CAPACITY, 0);
    a1_.assign(size_t(hidden), 0.f);
    a2_.assign(size_t(hidden), 0.f);
}

void Brain::writeState(StateWriter& w) const {
    w.pod(int32_t(hidden));
    w.vec(online->p);
    w.vec(target->p);
    w.vec(m_);
    w.vec(v_);
    w.raw(&random_, sizeof random_);
    w.pod(adamSteps_);
    w.pod(lossCount);
    w.pod(lastLoss);
    w.pod(lossSum);
}

bool Brain::readState(StateReader& r, Learning& out) {
    constexpr size_t MAX = 1 << 22;
    out.hidden = r.pod<int32_t>();
    out.online = r.vec<float>(MAX);
    out.target = r.vec<float>(MAX);
    out.m = r.vec<float>(MAX);
    out.v = r.vec<float>(MAX);
    out.random.resize(sizeof(KotlinRandom));
    r.raw(out.random.data(), out.random.size());
    out.adamSteps = r.pod<int64_t>();
    out.lossCount = r.pod<int64_t>();
    out.lastLoss = r.pod<float>();
    out.lossSum = r.pod<double>();
    size_t n = out.online.size();
    return r.ok && out.hidden > 0 && n > 0 && out.target.size() == n && out.m.size() == n && out.v.size() == n;
}

bool Brain::applyState(const Learning& s) {
    if (s.hidden != hidden || s.online.size() != online->p.size() || s.random.size() != sizeof random_) return false;
    online->p = s.online;
    target->p = s.target;
    m_ = s.m;
    v_ = s.v;
    std::memcpy(static_cast<void*>(&random_), s.random.data(), sizeof random_);
    adamSteps_ = s.adamSteps;
    lossCount = s.lossCount;
    lastLoss = s.lastLoss;
    lossSum = s.lossSum;
    size = 0;
    head_ = 0;
    return true;
}

int Brain::choose(Snake& s, const std::vector<int>& valid) {
    int n = 0;
    int move = explore(s, valid, allowed_, n);
    if (move >= 0) return move;
    if (chooseScratch_.size() < size_t(2 * hidden)) chooseScratch_.resize(size_t(2 * hidden));
    return exploit(s, allowed_, n, chooseScratch_.data());
}

int Brain::explore(const Snake& s, const std::vector<int>& valid, int allowed[4], int& n) {
    const float* st = s.prevState;
    int toward[4] = {};
    n = 0;
    for (int a : valid)
        if (st[6 + a] < 1.f && st[16 + a] >= 1.f) allowed[n++] = a;
    if (n == 0)
        for (int a : valid)
            if (st[6 + a] < 1.f) allowed[n++] = a;
    if (n == 0)
        for (int a : valid) allowed[n++] = a;
    if (st[22] >= 0.33f) {
        int t = 0;
        for (int i = 0; i < n; i++)
            if (st[2 + allowed[i]] > 0.f) toward[t++] = allowed[i];
        if (t > 0) {
            std::copy(toward, toward + t, allowed);
            n = t;
        }
    }
    if (random_.nextDouble() < s.epsilon) return allowed[random_.nextInt(n)];
    return -1;
}

int Brain::exploit(const Snake& s, const int allowed[4], int n, float* scratch) const {
    float q[4];
    online->forward(s.prevState, q, scratch, scratch + hidden);
    // argmax over the masked values: the first move (in ACTIONS order) with the highest value
    int best = -1;
    for (int a = 0; a < 4; a++) {
        bool ok = false;
        for (int i = 0; i < n; i++)
            if (allowed[i] == a) ok = true;
        if (ok && (best < 0 || q[a] > q[best])) best = a;
    }
    return best;
}

void Brain::remember(Snake& s, double reward, bool died) {
    std::memcpy(&bufS_[size_t(head_) * Rules::STATE_SIZE], s.prevState, sizeof(float) * Rules::STATE_SIZE);
    std::memcpy(&bufN_[size_t(head_) * Rules::STATE_SIZE], s.nextState, sizeof(float) * Rules::STATE_SIZE);
    bufA_[size_t(head_)] = s.prevAction;
    bufR_[size_t(head_)] = float(reward);
    bufD_[size_t(head_)] = died;
    head_ = (head_ + 1) % CAPACITY;
    if (size < CAPACITY) size++;
    if (s.kind == Kind::DQN) {
        s.steps++;
        s.epsilon = std::max(EPS_MIN, EPS_MIN + (1.0 - EPS_MIN) * det::exp(-double(s.steps) / EPS_DECAY_STEPS));
    }
}

void Brain::trainStep() {
    if (size < BATCH) return;
    for (int i = 0; i < BATCH; i++) {
        int k;
        bool dup;
        do {
            k = random_.nextInt(size);
            dup = false;
            for (int j = 0; j < i; j++)
                if (batch_[j] == k) { dup = true; break; }
        } while (dup);
        batch_[i] = k;
    }
    std::fill(grads_.begin(), grads_.end(), 0.f);
    double loss = 0;
    const int S = Rules::STATE_SIZE;
    for (int k : batch_) {
        const float* sN = &bufN_[size_t(k) * S];
        const float* sS = &bufS_[size_t(k) * S];
        online->forward(sN, qn_);
        int bestNext = 0;
        for (int a = 1; a < 4; a++)
            if (qn_[a] > qn_[bestNext]) bestNext = a;
        target->forward(sN, qt_);
        float y = bufR_[size_t(k)] + (bufD_[size_t(k)] ? 0.f : GAMMA * qt_[bestNext]);
        online->forward(sS, q_, a1_.data(), a2_.data());
        float diff = q_[bufA_[size_t(k)]] - y;
        float ad = std::fabs(diff);
        loss += ad < 1.f ? 0.5 * diff * diff : ad - 0.5;
        online->backward(sS, a1_.data(), a2_.data(), bufA_[size_t(k)], std::clamp(diff, -1.f, 1.f) / float(BATCH),
                         grads_);
    }
    double sq = 0;
    for (float g : grads_) sq += double(g) * g;
    double norm = std::sqrt(sq);
    if (norm > CLIP) {
        float c = float(CLIP / (norm + 1e-6));
        for (float& g : grads_) g *= c;
    }
    adamSteps_++;
    double bc1 = 1.0 - det::powInt(B1, adamSteps_);
    double bc2 = std::sqrt(1.0 - det::powInt(B2, adamSteps_));
    float stepSize = float(LR / bc1);
    std::vector<float>& p = online->p;
    for (size_t i = 0; i < p.size(); i++) {
        float g = grads_[i];
        m_[i] = float(B1 * m_[i] + (1 - B1) * g);
        v_[i] = float(B2 * v_[i] + (1 - B2) * g * g);
        p[i] -= stepSize * m_[i] / float(std::sqrt(double(v_[i])) / bc2 + EPS);
    }
    std::vector<float>& tp = target->p;
    for (size_t i = 0; i < tp.size(); i++) tp[i] = TAU * p[i] + (1 - TAU) * tp[i];
    lastLoss = float(loss / BATCH);
    lossSum += lastLoss;
    lossCount++;
}

// ---- the network ---------------------------------------------------------------------------------------------------

Brain::Net::Net(int inputs, int h, int outputs, KotlinRandom& random)
    : inputs_(inputs), h_(h), outputs_(outputs) {
    w1_ = 0;
    b1_ = w1_ + inputs * h;
    w2_ = b1_ + h;
    b2_ = w2_ + h * h;
    w3_ = b2_ + h;
    b3_ = w3_ + h * outputs;
    p.assign(size_t(b3_ + outputs), 0.f);
    t1_.assign(size_t(h), 0.f);
    t2_.assign(size_t(h), 0.f);
    d1_.assign(size_t(h), 0.f);
    d2_.assign(size_t(h), 0.f);
    // PyTorch's nn.Linear: weights and biases uniform in +-1/sqrt(fan_in)
    auto init = [&](int from, int count, int fanIn) {
        double bound = 1.0 / std::sqrt(double(fanIn));
        for (int k = from; k < from + count; k++) p[size_t(k)] = float((random.nextDouble() * 2 - 1) * bound);
    };
    init(w1_, inputs * h, inputs);
    init(b1_, h, inputs);
    init(w2_, h * h, h);
    init(b2_, h, h);
    init(w3_, h * outputs, h);
    init(b3_, outputs, h);
}

void Brain::Net::forward(const float* x, float* out, float* a1, float* a2) {
    if (!a1) a1 = t1_.data();
    if (!a2) a2 = t2_.data();
    const float* P = p.data();
    for (int o = 0; o < h_; o++) {
        float s = P[b1_ + o];
        int row = w1_ + o * inputs_;
        for (int k = 0; k < inputs_; k++) s += P[row + k] * x[k];
        a1[o] = s > 0.f ? s : 0.f;
    }
    for (int o = 0; o < h_; o++) {
        float s = P[b2_ + o];
        int row = w2_ + o * h_;
        for (int k = 0; k < h_; k++) s += P[row + k] * a1[k];
        a2[o] = s > 0.f ? s : 0.f;
    }
    for (int o = 0; o < outputs_; o++) {
        float s = P[b3_ + o];
        int row = w3_ + o * h_;
        for (int k = 0; k < h_; k++) s += P[row + k] * a2[k];
        out[o] = s;
    }
}

void Brain::Net::backward(const float* x, const float* a1, const float* a2, int a, float go, std::vector<float>& g) {
    const float* P = p.data();
    g[size_t(b3_ + a)] += go;
    int row3 = w3_ + a * h_;
    for (int k = 0; k < h_; k++) {
        g[size_t(row3 + k)] += go * a2[k];
        d2_[size_t(k)] = a2[k] > 0.f ? go * P[row3 + k] : 0.f;
    }
    std::fill(d1_.begin(), d1_.end(), 0.f);
    for (int o = 0; o < h_; o++) {
        float d = d2_[size_t(o)];
        if (d == 0.f) continue;
        g[size_t(b2_ + o)] += d;
        int row = w2_ + o * h_;
        for (int k = 0; k < h_; k++) {
            g[size_t(row + k)] += d * a1[k];
            if (a1[k] > 0.f) d1_[size_t(k)] += d * P[row + k];
        }
    }
    for (int o = 0; o < h_; o++) {
        float d = d1_[size_t(o)];
        if (d == 0.f) continue;
        g[size_t(b1_ + o)] += d;
        int row = w1_ + o * inputs_;
        for (int k = 0; k < inputs_; k++) g[size_t(row + k)] += d * x[k];
    }
}

// ---- q_tables file (Java DataOutputStream layout: big-endian) -------------------------------------------------------

namespace {
constexpr int32_t MAGIC = 0x534e4b32;

struct Record {
    double epsilon;
    int64_t steps;
    int32_t best;
};
using Records = std::vector<std::pair<std::string, Record>>;

struct Saved {
    int32_t hidden = 0;
    int32_t episode = 0;
    std::vector<float> weights;  // empty: none
    Records records;
};

int netSize(int h) { return Rules::STATE_SIZE * h + h + h * h + h + h * 4 + 4; }

Record* find(Records& r, const std::string& name) {
    for (auto& e : r)
        if (e.first == name) return &e.second;
    return nullptr;
}

class In {
public:
    explicit In(std::FILE* f) : f_(f) {}
    bool ok = true;
    uint64_t bytes(int n) {
        uint64_t v = 0;
        for (int i = 0; i < n; i++) {
            int c = std::fgetc(f_);
            if (c == EOF) { ok = false; return 0; }
            v = (v << 8) | uint64_t(c);
        }
        return v;
    }
    int32_t i32() { return int32_t(uint32_t(bytes(4))); }
    int64_t i64() { return int64_t(bytes(8)); }
    float f32() { uint32_t b = uint32_t(bytes(4)); float v; std::memcpy(&v, &b, 4); return v; }
    double f64() { uint64_t b = bytes(8); double v; std::memcpy(&v, &b, 8); return v; }
    std::string utf() {
        int n = int(bytes(2));
        std::string s;
        for (int i = 0; i < n && ok; i++) s.push_back(char(bytes(1)));
        return s;
    }

private:
    std::FILE* f_;
};

class Out {
public:
    explicit Out(std::FILE* f) : f_(f) {}
    void bytes(uint64_t v, int n) {
        for (int i = n - 1; i >= 0; i--) std::fputc(int((v >> (8 * i)) & 0xff), f_);
    }
    void i32(int32_t v) { bytes(uint32_t(v), 4); }
    void i64(int64_t v) { bytes(uint64_t(v), 8); }
    void f32(float v) { uint32_t b; std::memcpy(&b, &v, 4); bytes(b, 4); }
    void f64(double v) { uint64_t b; std::memcpy(&b, &v, 8); bytes(b, 8); }
    // names are ASCII by the naming rule; other UTF-8 is written as is
    void utf(const std::string& s) {
        bytes(s.size(), 2);
        std::fwrite(s.data(), 1, s.size(), f_);
    }

private:
    std::FILE* f_;
};

bool read(const std::string& file, Saved& out) {
    std::FILE* f = std::fopen(file.c_str(), "rb");
    if (!f) return false;
    In in(f);
    bool good = in.i32() == MAGIC;
    if (good) {
        out.hidden = in.i32();
        out.episode = in.i32();
        if (out.hidden > 0) {
            out.weights.resize(size_t(2 * netSize(out.hidden)));
            for (float& w : out.weights) w = in.f32();
        }
        int n = in.i32();
        for (int i = 0; i < n && in.ok; i++) {
            std::string name = in.utf();
            Record r;
            r.epsilon = in.f64();
            r.steps = in.i64();
            r.best = in.i32();
            out.records.emplace_back(name, r);
        }
        good = in.ok;
    }
    std::fclose(f);
    return good;
}

bool write(const std::string& file, const Saved& s, const std::vector<float>* online,
           const std::vector<float>* target) {
    std::string tmp = file + ".tmp";
    std::FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) return false;
    Out o(f);
    o.i32(MAGIC);
    o.i32(s.hidden);
    o.i32(s.episode);
    if (online) {
        for (float x : *online) o.f32(x);
        for (float x : *target) o.f32(x);
    } else {
        for (float x : s.weights) o.f32(x);
    }
    o.i32(int32_t(s.records.size()));
    for (auto& [name, r] : s.records) {
        o.utf(name);
        o.f64(r.epsilon);
        o.i64(r.steps);
        o.i32(r.best);
    }
    bool ok = std::fclose(f) == 0;
    if (!ok) return false;
    std::remove(file.c_str());
    return std::rename(tmp.c_str(), file.c_str()) == 0;
}
}  // namespace

bool Brain::save(const std::string& file, const Brain* brain, const std::vector<std::unique_ptr<Snake>>& snakes,
                 int episode) {
    Saved old;
    bool had = read(file, old);
    Saved s;
    s.records = had ? old.records : Records();
    for (auto& sp : snakes) {
        const Snake& sn = *sp;
        if (sn.kind == Kind::HUMAN) continue;
        // a renamed entry's record moves to its new name
        int before = 0;
        if (const char* b = Names::before(sn.name)) {
            for (auto it = s.records.begin(); it != s.records.end(); ++it)
                if (it->first == b) {
                    before = it->second.best;
                    s.records.erase(it);
                    break;
                }
        }
        Record* cur = find(s.records, sn.name);
        Record r{sn.epsilon, sn.steps, std::max({sn.bestScore(), cur ? cur->best : 0, before})};
        if (cur) *cur = r; else s.records.emplace_back(sn.name, r);
    }
    s.episode = episode;
    if (brain) {
        s.hidden = brain->hidden;
        return write(file, s, &brain->online->p, &brain->target->p);
    }
    if (had && !old.weights.empty()) {
        s.hidden = old.hidden;
        s.weights = old.weights;
    }
    return write(file, s, nullptr, nullptr);
}

std::vector<std::pair<std::string, int>> Brain::bests(const std::string& file) {
    Saved saved;
    std::vector<std::pair<std::string, int>> v;
    if (!read(file, saved)) return v;
    for (auto& r : saved.records) v.emplace_back(r.first, int(r.second.best));
    return v;
}

int Brain::forgetBests(const std::string& file) {
    Saved old;
    if (!read(file, old)) return 0;
    for (auto& r : old.records) r.second.best = 0;
    if (old.weights.empty()) old.hidden = 0;
    write(file, old, nullptr, nullptr);
    return int(old.records.size());
}

int Brain::load(const std::string& file, Brain* brain, const std::vector<std::unique_ptr<Snake>>& snakes) {
    Saved saved;
    if (!read(file, saved)) return -1;
    bool withNet = brain && !saved.weights.empty() && saved.hidden == brain->hidden;
    if (withNet) {
        size_t n = brain->online->p.size();
        std::copy(saved.weights.begin(), saved.weights.begin() + long(n), brain->online->p.begin());
        std::copy(saved.weights.begin() + long(n), saved.weights.begin() + long(2 * n), brain->target->p.begin());
    }
    for (auto& sp : snakes) {
        Snake& s = *sp;
        if (s.kind == Kind::HUMAN) continue;
        Record* r = find(saved.records, s.name);
        if (!r) {
            if (const char* b = Names::before(s.name)) r = find(saved.records, b);
        }
        if (!r) continue;
        if (s.kind == Kind::DQN && withNet) {
            s.epsilon = r->epsilon;
            s.steps = r->steps;
        }
        s.maxScore = std::max(s.maxScore, int(r->best));
    }
    return saved.episode;
}

}  // namespace sbr
