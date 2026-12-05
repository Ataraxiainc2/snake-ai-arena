// expect: assembly
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        asm("nop");
        return p.validMoves[0];
    }
};
