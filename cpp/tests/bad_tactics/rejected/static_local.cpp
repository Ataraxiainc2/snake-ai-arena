// expect: constexpr
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        static int calls = 0; calls++;
        return p.validMoves[0];
    }
};
