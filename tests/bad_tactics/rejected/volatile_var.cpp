// expect: volatile
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        volatile int v = 0; v++;
        return p.validMoves[0];
    }
};
