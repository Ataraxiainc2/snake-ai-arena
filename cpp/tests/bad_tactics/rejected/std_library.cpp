// expect: standard library
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        std::size_t n = 0; n++;
        return p.validMoves[0];
    }
};
