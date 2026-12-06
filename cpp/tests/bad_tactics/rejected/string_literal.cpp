// expect: string
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int n = sizeof("hello"); n++;
        return p.validMoves[0];
    }
};
