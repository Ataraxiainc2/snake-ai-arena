// expect: exception
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        throw 1;
        return p.validMoves[0];
    }
};
