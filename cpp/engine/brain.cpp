#include "brain.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <utility>

#include "det_math.h"
#include "names.h"
#include "workers.h"

namespace sbr {

Brain::Brain(int64_t seed, int hidden)
    : hidden(hidden), random_(seed) {
    online = std::make_unique<Net>(Rules::STATE_SIZE, hidden, 4, random_);
    target = std::make_unique<Net>(Rules::STATE_SIZE, hidden, 4, random_);
    target->copyFrom(*online);
    m_.assign(online->p.size(), 0.f);
    v_.assign(online->p.size(), 0.f);
    grads_.assign(online->p.size(), 0.f);
    bufS_.assign(size_t(CAPACITY) * Rules::STATE_SIZE, 0);
    bufN_.assign(size_t(CAPACITY) * Rules::STATE_SIZE, 0);
    bufR_.assign(CAPACITY, 0.f);
    bufA_.assign(CAPACITY, 0);
    bufD_.assign(CAPACITY, 0);
    parts_.resize(PARTS);
    for (Part& pt : parts_) {
        pt.g.assign(online->p.size(), 0.f);
        pt.xs.assign(Rules::STATE_SIZE, 0.f);
        pt.xn.assign(Rules::STATE_SIZE, 0.f);
        for (auto* v : {&pt.a1, &pt.a2, &pt.d1, &pt.d2}) v->assign(size_t(hidden), 0.f);
    }
}

std::vector<float> Brain::widen(const std::vector<float>& p, int from, int to, int h) {
    std::vector<float> out(size_t(netSize(to, h)), 0.f);
    for (int o = 0; o < h; o++)
        for (int k = 0; k < from; k++) out[size_t(o * to + k)] = p[size_t(o * from + k)];
    std::copy(p.begin() + long(from) * h, p.end(), out.begin() + long(to) * h);
    return out;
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
    if (s.hidden != hidden || s.random.size() != sizeof random_) return false;
    if (s.online.size() == online->p.size()) {
        online->p = s.online;
        target->p = s.target;
        m_ = s.m;
        v_ = s.v;
    } else if (s.online.size() == size_t(netSize(Rules::BASE_STATE, hidden))) {
        online->p = widen(s.online, Rules::BASE_STATE, Rules::STATE_SIZE, hidden);
        target->p = widen(s.target, Rules::BASE_STATE, Rules::STATE_SIZE, hidden);
        m_ = widen(s.m, Rules::BASE_STATE, Rules::STATE_SIZE, hidden);
        v_ = widen(s.v, Rules::BASE_STATE, Rules::STATE_SIZE, hidden);
    } else {
        return false;
    }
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

namespace {
void pack(int16_t* to, const float* x) {
    for (int k = 0; k < Rules::STATE_SIZE; k++) {
        float q = std::clamp(x[k] * Brain::SCALE, -32768.f, 32767.f);
        to[k] = int16_t(q >= 0.f ? int(q + 0.5f) : -int(-q + 0.5f));
    }
}
void unpack(float* to, const int16_t* q) {
    for (int k = 0; k < Rules::STATE_SIZE; k++) to[k] = float(q[k]) / Brain::SCALE;
}
}  // namespace

void Brain::remember(Snake& s, double reward, bool died) {
    pack(&bufS_[size_t(head_) * Rules::STATE_SIZE], s.prevState);
    pack(&bufN_[size_t(head_) * Rules::STATE_SIZE], s.nextState);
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
    // Each part's samples in order into its own gradient; the parts are summed in order below.
    const int S = Rules::STATE_SIZE;
    std::function<void(int, int)> part = [&](int, int c) {
        Part& pt = parts_[size_t(c)];
        std::fill(pt.g.begin(), pt.g.end(), 0.f);
        pt.loss = 0;
        float q[4], qn[4], qt[4];
        for (int i = c * (BATCH / PARTS); i < (c + 1) * (BATCH / PARTS); i++) {
            int k = batch_[i];
            unpack(pt.xn.data(), &bufN_[size_t(k) * S]);
            unpack(pt.xs.data(), &bufS_[size_t(k) * S]);
            online->forward(pt.xn.data(), qn, pt.a1.data(), pt.a2.data());
            // The next move among those the snake can take: never back into its neck, and a lethal one (danger 1)
            // only when every other is. A move never taken is never corrected, and bootstrapping from it ran away.
            int taken = bufA_[size_t(k)];
            int bestNext = -1;
            for (int pass = 0; pass < 2 && bestNext < 0; pass++)
                for (int a = 0; a < 4; a++) {
                    if (a == Rules::OPPOSITE[taken] || (pass == 0 && pt.xn[size_t(6 + a)] >= 1.f)) continue;
                    if (bestNext < 0 || qn[a] > qn[bestNext]) bestNext = a;
                }
            target->forward(pt.xn.data(), qt, pt.a1.data(), pt.a2.data());
            float y = bufR_[size_t(k)] + (bufD_[size_t(k)] ? 0.f : GAMMA * qt[bestNext]);
            y = std::clamp(y, Q_MIN, Q_MAX);
            online->forward(pt.xs.data(), q, pt.a1.data(), pt.a2.data());
            float diff = q[bufA_[size_t(k)]] - y;
            float ad = std::fabs(diff);
            pt.loss += ad < 1.f ? 0.5 * diff * diff : ad - 0.5;
            online->backward(pt.xs.data(), pt.a1.data(), pt.a2.data(), bufA_[size_t(k)],
                             std::clamp(diff, -1.f, 1.f) / float(BATCH), pt.g.data(), pt.d1.data(), pt.d2.data());
        }
    };
    if (pool_) pool_->run(PARTS, part);
    else for (int c = 0; c < PARTS; c++) part(0, c);
    std::fill(grads_.begin(), grads_.end(), 0.f);
    double loss = 0;
    for (const Part& pt : parts_) {
        for (size_t i = 0; i < grads_.size(); i++) grads_[i] += pt.g[i];
        loss += pt.loss;
    }
    double sq = 0;
    for (float g : grads_) sq += double(g) * g;
    double norm = std::sqrt(sq);
    if (!std::isfinite(norm) || !std::isfinite(loss)) return;  // a broken sample never reaches the weights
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
    : inputs_(std::min(inputs, MAX_INPUTS)), h_(h), outputs_(outputs) {
    w1_ = 0;
    b1_ = w1_ + inputs * h;
    w2_ = b1_ + h;
    b2_ = w2_ + h * h;
    w3_ = b2_ + h;
    b3_ = w3_ + h * outputs;
    p.assign(size_t(b3_ + outputs), 0.f);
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

// The input layer skips the inputs at zero (most of the view): adding w * 0 leaves every sum as it was, so the
// result is the same as the full loop's, in the same order.
void Brain::Net::forward(const float* x, float* out, float* a1, float* a2) const {
    const float* P = p.data();
    int nz[MAX_INPUTS];
    int n = 0;
    for (int k = 0; k < inputs_; k++)
        if (x[k] != 0.f) nz[n++] = k;
    for (int o = 0; o < h_; o++) {
        float s = P[b1_ + o];
        int row = w1_ + o * inputs_;
        for (int i = 0; i < n; i++) s += P[row + nz[i]] * x[nz[i]];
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

void Brain::Net::backward(const float* x, const float* a1, const float* a2, int a, float go, float* g, float* d1,
                          float* d2) const {
    const float* P = p.data();
    g[b3_ + a] += go;
    int row3 = w3_ + a * h_;
    for (int k = 0; k < h_; k++) {
        g[row3 + k] += go * a2[k];
        d2[k] = a2[k] > 0.f ? go * P[row3 + k] : 0.f;
    }
    std::fill(d1, d1 + h_, 0.f);
    for (int o = 0; o < h_; o++) {
        float d = d2[o];
        if (d == 0.f) continue;
        g[b2_ + o] += d;
        int row = w2_ + o * h_;
        for (int k = 0; k < h_; k++) {
            g[row + k] += d * a1[k];
            if (a1[k] > 0.f) d1[k] += d * P[row + k];
        }
    }
    int nz[MAX_INPUTS];
    int n = 0;
    for (int k = 0; k < inputs_; k++)
        if (x[k] != 0.f) nz[n++] = k;
    for (int o = 0; o < h_; o++) {
        float d = d1[o];
        if (d == 0.f) continue;
        g[b1_ + o] += d;
        int row = w1_ + o * inputs_;
        for (int i = 0; i < n; i++) g[row + nz[i]] += d * x[nz[i]];
    }
}

// ---- q_tables file (Java DataOutputStream layout: big-endian) -------------------------------------------------------

namespace {
// SNK2: the 23-value state's network, without the inputs' count; SNK3 writes it after the magic.
constexpr int32_t MAGIC_23 = 0x534e4b32;
constexpr int32_t MAGIC = 0x534e4b33;

struct Record {
    double epsilon;
    int64_t steps;
    int32_t best;
};
using Records = std::vector<std::pair<std::string, Record>>;

struct Saved {
    int32_t inputs = Rules::STATE_SIZE;
    int32_t hidden = 0;
    int32_t episode = 0;
    std::vector<float> weights;  // empty: none
    Records records;
};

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
    int32_t magic = in.i32();
    bool good = magic == MAGIC || magic == MAGIC_23;
    if (good) {
        out.inputs = magic == MAGIC ? in.i32() : Rules::BASE_STATE;
        out.hidden = in.i32();
        out.episode = in.i32();
        good = out.inputs > 0 && out.inputs <= 4096 && out.hidden >= 0 && out.hidden <= 4096;
    }
    if (good) {
        if (out.hidden > 0) {
            out.weights.resize(size_t(2 * Brain::netSize(out.inputs, out.hidden)));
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
    o.i32(s.inputs);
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
        s.inputs = old.inputs;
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
    bool withNet = brain && !saved.weights.empty() && saved.hidden == brain->hidden &&
                   saved.inputs <= Rules::STATE_SIZE;
    if (withNet) {
        size_t n = size_t(netSize(saved.inputs, saved.hidden));
        std::vector<float> on(saved.weights.begin(), saved.weights.begin() + long(n));
        std::vector<float> tg(saved.weights.begin() + long(n), saved.weights.begin() + long(2 * n));
        if (saved.inputs < Rules::STATE_SIZE) {
            on = widen(on, saved.inputs, Rules::STATE_SIZE, saved.hidden);
            tg = widen(tg, saved.inputs, Rules::STATE_SIZE, saved.hidden);
        }
        brain->online->p = on;
        brain->target->p = tg;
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
