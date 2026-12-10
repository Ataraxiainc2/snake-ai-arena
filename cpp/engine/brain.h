// SNAKES.py's built-in learners in "unified" mode (as the Kotlin arena's Brain.kt): one Double DQN
// (23 -> 64 -> 64 -> 4, ReLU) shared by every DQN snake, trained once per tick on 64 samples of a 30,000-step replay
// buffer that every snake (tactics too) feeds. Huber loss, gradient norm clipped to 2, Adam (lr 5e-4), Polyak target
// update (tau 0.01), gamma 0.92, epsilon from 1.0 to 0.02 over ~1500 steps per snake. Moves are shielded: never a
// lethal move or a pocket smaller than the snake while another move exists; after half the starvation limit, toward
// the target food. Float arithmetic in the Kotlin order; build with -ffp-contract=off.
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

class Brain {
public:
    explicit Brain(int64_t seed, int hidden = 64);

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
        void forward(const float* x, float* out, float* a1 = nullptr, float* a2 = nullptr);
        void backward(const float* x, const float* a1, const float* a2, int a, float go, std::vector<float>& g);
        std::vector<float> p;

    private:
        int inputs_, h_, outputs_, w1_, b1_, w2_, b2_, w3_, b3_;
        std::vector<float> t1_, t2_, d1_, d2_;
    };

    // q_tables (the Kotlin arena's q_tables_kotlin.bin layout): the network and, per name, epsilon, steps and best.
    static bool save(const std::string& file, const Brain* brain, const std::vector<std::unique_ptr<Snake>>& snakes,
                     int episode);
    static int load(const std::string& file, Brain* brain, const std::vector<std::unique_ptr<Snake>>& snakes);  // -1: none
    // Each name's best score in that file (the tactics' and the learners'), in no order; empty without one.
    static std::vector<std::pair<std::string, int>> bests(const std::string& file);
    static int forgetBests(const std::string& file);

    // A save state's learning: both networks, the optimizer and the random stream. The replay buffer is not kept: it
    // fills again in a few seconds of play. readState checks a state without touching the brain; applyState puts it
    // back (false when its network is not this one's size).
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

    static constexpr int CAPACITY = 30000;
    static constexpr int BATCH = 64;
    static constexpr float GAMMA = 0.92f;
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
    std::vector<float> bufS_, bufN_, bufR_;
    std::vector<int> bufA_;
    std::vector<char> bufD_;
    int head_ = 0;
    float q_[4] = {}, qn_[4] = {}, qt_[4] = {};
    int allowed_[4] = {};
    std::vector<float> chooseScratch_;
    int batch_[BATCH] = {};
    std::vector<float> a1_, a2_;
};

}  // namespace sbr
