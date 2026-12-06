// expect: PASS
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        Vec<int> v;
        v.push_back(1);
        int& first = v[0];
        v.resize(50000);
        first = 3;
        if (v[0] == 99) return p.validMoves[0];
        return p.validMoves[0];
    }
};
