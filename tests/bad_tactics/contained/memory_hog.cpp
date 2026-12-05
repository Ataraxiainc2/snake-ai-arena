// expect: memory above the limit
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        Vec<int> v;
        v.resize(100000000);
        return p.validMoves[0];
    }
};
