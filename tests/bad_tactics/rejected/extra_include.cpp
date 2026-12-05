// expect: include
#include "snake_api.h"
#include <vector>

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override { return p.validMoves[0]; }
};
