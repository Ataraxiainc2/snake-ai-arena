// expect: call depth above the limit
#include "snake_api.h"

using namespace sapi;
int down(int n) { return n <= 0 ? 0 : 1 + down(n - 1); }
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        if (down(100000) < 0) return p.validMoves[0];
        return p.validMoves[0];
    }
};
