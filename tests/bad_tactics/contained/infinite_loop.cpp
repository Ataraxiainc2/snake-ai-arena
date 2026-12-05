// expect: runs out of fuel
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int n = 0;
        while (true) {
            n++;
        }
        return p.validMoves[0];
    }
};
