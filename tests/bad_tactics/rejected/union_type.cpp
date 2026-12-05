// expect: union
#include "snake_api.h"

using namespace sapi;
union U { int a; float b; };
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        
        return p.validMoves[0];
    }
};
