// expect: variadic
#include "snake_api.h"

using namespace sapi;
int sum(int n, ...) { return n; }
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        
        return p.validMoves[0];
    }
};
