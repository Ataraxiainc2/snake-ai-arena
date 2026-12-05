// expect: reserved
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int __x = 0; __x++;
        return p.validMoves[0];
    }
};
