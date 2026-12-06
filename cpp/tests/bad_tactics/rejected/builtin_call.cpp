// expect: reserved
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        __builtin_trap();
        return p.validMoves[0];
    }
};
