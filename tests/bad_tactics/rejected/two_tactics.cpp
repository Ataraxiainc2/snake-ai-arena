// expect: SnakeTactic
#include "snake_api.h"

using namespace sapi;

class A : public SnakeTactic {
public:
    int decide(const Perception& p) override { return p.validMoves[0]; }
};
class B : public SnakeTactic {
public:
    int decide(const Perception& p) override { return p.validMoves[0]; }
};
