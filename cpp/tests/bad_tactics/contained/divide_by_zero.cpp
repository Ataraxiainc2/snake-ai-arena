// expect: integer division by zero
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int zero = p.turn - p.turn;
        int q = p.width / zero;
        if (q == 7) return p.validMoves[0];
        return p.validMoves[0];
    }
};
