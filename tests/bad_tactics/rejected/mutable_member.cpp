// expect: mutable
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
    mutable int calls = 0;
public:
    int decide(const Perception& p) override {
        calls++;
        return p.validMoves[0];
    }
};
