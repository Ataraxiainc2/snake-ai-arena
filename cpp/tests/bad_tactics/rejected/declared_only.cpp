// expect: defined
#include "snake_api.h"

using namespace sapi;
int helper(int x);
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int n = helper(1); n++;
        return p.validMoves[0];
    }
};
