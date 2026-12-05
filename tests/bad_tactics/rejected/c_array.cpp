// expect: C arrays
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int a[4] = {0, 1, 2, 3}; a[1] = 2;
        return p.validMoves[0];
    }
};
