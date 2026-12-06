// expect: pointer
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int v = 1; int* q = &v; *q = 2;
        return p.validMoves[0];
    }
};
