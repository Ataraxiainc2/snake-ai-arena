// expect: long double
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        long double d = 1; d += 1;
        return p.validMoves[0];
    }
};
