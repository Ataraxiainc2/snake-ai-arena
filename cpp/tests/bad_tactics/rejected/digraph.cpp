// expect: digraph
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int a<:1:> = {0};
        return p.validMoves[0];
    }
};
