// expect: new
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        Vec<int>* v = new Vec<int>();
        return p.validMoves[0];
    }
};
