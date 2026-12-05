// expect: reinterpret_cast
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        long long z = reinterpret_cast<long long>(&p);
        return p.validMoves[0];
    }
};
