// expect: goto
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        again: if (p.turn < 0) goto again;
        return p.validMoves[0];
    }
};
