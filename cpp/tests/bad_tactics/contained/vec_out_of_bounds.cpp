// expect: index out of bounds
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        Vec<int> v;
        v.resize(4);
        v[p.width] = 1;
        return p.validMoves[0];
    }
};
