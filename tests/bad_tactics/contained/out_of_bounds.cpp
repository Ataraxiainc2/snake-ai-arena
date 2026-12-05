// expect: index out of bounds
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int far = p.bodies[p.width * p.height + 5];
        if (far > 0) return p.validMoves[0];
        return p.validMoves[0];
    }
};
