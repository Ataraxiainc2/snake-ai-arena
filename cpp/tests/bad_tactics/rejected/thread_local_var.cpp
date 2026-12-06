// expect: thread_local
#include "snake_api.h"

using namespace sapi;
thread_local int calls = 0;
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        calls++;
        return p.validMoves[0];
    }
};
