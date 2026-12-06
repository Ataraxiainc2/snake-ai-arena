// expect: constexpr
#include "snake_api.h"

using namespace sapi;
int calls = 0;
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        calls++;
        return p.validMoves[0];
    }
};
