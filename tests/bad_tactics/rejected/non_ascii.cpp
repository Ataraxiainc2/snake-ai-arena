// expect: ASCII
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int café = 0;
        return p.validMoves[café];
    }
};
