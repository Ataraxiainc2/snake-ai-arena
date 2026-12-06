// expect: reference
#include "snake_api.h"

using namespace sapi;
int& pick(Vec<int>& v) { return v[0]; }
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        
        return p.validMoves[0];
    }
};
