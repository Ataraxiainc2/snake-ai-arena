// expect: destructor
#include "snake_api.h"

using namespace sapi;
struct D { ~D() {} };
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        
        return p.validMoves[0];
    }
};
