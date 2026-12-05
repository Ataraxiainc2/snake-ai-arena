// expect: braces
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int n = 0; for (int i = 0; i < 3; i++) n++;
        return p.validMoves[0];
    }
};
