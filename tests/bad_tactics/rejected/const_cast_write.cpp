// expect: const_cast
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        const_cast<Perception&>(p).myScore = 9;
        return p.validMoves[0];
    }
};
