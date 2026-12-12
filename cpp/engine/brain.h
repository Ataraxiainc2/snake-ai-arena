// The built-in learners: one Double DQN
// (72 -> 64 -> 64 -> 4, ReLU) shared by every DQN snake, trained once per tick on 64 samples of a 100,000-step replay
// buffer that every snake (tactics too) feeds, in 8 fixed parts on the worker threads. Huber loss, gradient norm
// clipped to 2, Adam (lr 5e-4), Polyak target update (tau 0.01), gamma 0.97, epsilon from 1.0 to 0.02 over ~1500
// steps per snake; the next move's value counts only moves the snake can take, and targets stay in the range the
// rewards allow. Moves are shielded: never a lethal move or a pocket smaller than the snake while another move
// exists; after half the starvation limit, toward the target food. Float arithmetic in a fixed order, the same on any
// number of threads; build with -ffp-contract=off. A network saved with the 23-value state loads with the view's
// weights at zero, so it plays as before and learns to use the view.
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "kotlin_random.h"
#include "rules.h"
#include "snake.h"
#include "state_io.h"

namespace sbr {

class Workers;

class Brain {
public:
    explicit Brain(int64_t seed, int hidden = 64);
    void setPool(Workers* pool) { pool_ = pool; }  // trainStep's threads; none: the calling thread alone

    int choose(Snake& s, const std::vector<int>& valid);
    // choose in two halves, so the network runs on several threads while every draw keeps its order. explore, in list
    // order: the shielded moves (into allowed/n) and the exploration draw; a move, or -1 when the network decides.
    int explore(const Snake& s, const std::vector<int>& valid, int allowed[4], int& n);
    // The network's best allowed move. Reads only the weights, so several threads may call it at once; scratch holds
    // 2 * hidden floats of the caller's.
    int exploit(const Snake& s, const int allowed[4], int n, float* scratch) const;
    void remember(Snake& s, double reward, bool died);
    void trainStep();

    // A small MLP: in -> h (ReLU) -> h (ReLU) -> out, weights in one array (W1, b1, W2, b2, W3, b3; W row-major).
    class Net {
    public:
        Net(int inputs, int h, int outputs, KotlinRandom& random);
        void copyFrom(const Net& o) { p = o.p; }
        // a1, a2: h floats each of the caller's, the hidden layers' activations; d1, d2 the same for backward.
        void forward(const float* x, float* out, float* a1, float* a2) const;
        void backward(const float* x, const float* a1, const float* a2, int a, float go, float* g, float* d1,
                      float* d2) const;
        std::vector<float> p;

    private:
        int inputs_, h_, outputs_, w1_, b1_, w2_, b2_, w3_, b3_;
    };
    // The parameters' count of a network with these inputs and h hidden units (4 outputs).
    static int netSize(int inputs, int h) { return inputs * h + h + h * h + h + h * 4 + 4; }
    // A network's parameters (or Adam's moments) for more inputs: the new inputs' weights are zero.
    static std::vector<float> widen(const std::vector<float>& p, int from, int to, int h);

    // q_tables: the network and, per name, epsilon, steps and best.
    static bool save(const std::string& file, const Brain* brain, const std::vector<std::unique_ptr<Snake>>& snakes,
                     int episode);
    static int load(const std::string& file, Brain* brain, const std::vector<std::unique_ptr<Snake>>& snakes);  // -1: none
    // Each name's best score in that file (the tactics' and the learners'), in no order; empty without one.
    static std::vector<std::pair<std::string, int>> bests(const std::string& file);
    static int forgetBests(const std::string& file);

    // A save state's learning: both networks, the optimizer and the random stream. The replay buffer is not kept: it
    // fills again in a few seconds of play. readState checks a state without touching the brain; applyState puts it
    // back (false when its network is not this one's size;
    // one saved with the 23-value state is widened).
    struct Learning {
        int hidden = 0;
        std::vector<float> online, target, m, v;
        std::vector<uint8_t> random;
        int64_t adamSteps = 0, lossCount = 0;
        float lastLoss = 0;
        double lossSum = 0;
    };
    void writeState(StateWriter& w) const;
    static bool readState(StateReader& r, Learning& out);
    bool applyState(const Learning& s);

    const int hidden;
    std::unique_ptr<Net> online, target;
    float lastLoss = 0;
    double lossSum = 0;
    int64_t lossCount = 0;
    int size = 0;

    static constexpr int CAPACITY = 100000;
    static constexpr int BATCH = 64;
    static constexpr int MAX_INPUTS = 256;
    static constexpr int PARTS = 8;  // the batch's parts, summed in order: the result does not depend on the threads
    static constexpr float GAMMA = 0.97f;
    // The values the rewards allow: every turn a food at best; a death and every turn's worst shaping at worst. The
    // learning targets stay inside them, so an error can never feed on itself without end.
    static constexpr float Q_MAX = float(Rules::REWARD_EAT) / (1.f - GAMMA);
    static constexpr float Q_MIN = float(Rules::REWARD_DIE - Rules::DEATH_COST_MAX) - 4.2f / (1.f - GAMMA);
    static constexpr float SCALE = 8192.f;  // the replay buffer keeps each state value as int16 in 1/SCALE steps
    static constexpr double LR = 5e-4;
    static constexpr double B1 = 0.9;
    static constexpr double B2 = 0.999;
    static constexpr double EPS = 1e-8;
    static constexpr float TAU = 0.01f;
    static constexpr double CLIP = 2.0;
    static constexpr double EPS_MIN = 0.02;
    static constexpr double EPS_DECAY_STEPS = 1500.0;

private:
    KotlinRandom random_;
    std::vector<float> m_, v_, grads_;
    int64_t adamSteps_ = 0;
    struct Part {
        std::vector<float> g, xs, xn, a1, a2, d1, d2;
        double loss = 0;
    };
    Workers* pool_ = nullptr;
    std::vector<Part> parts_;
    std::vector<int16_t> bufS_, bufN_;
    std::vector<float> bufR_;
    std::vector<int> bufA_;
    std::vector<char> bufD_;
    int head_ = 0;
    int allowed_[4] = {};
    std::vector<float> chooseScratch_;
    int batch_[BATCH] = {};
};

}  // namespace sbr
