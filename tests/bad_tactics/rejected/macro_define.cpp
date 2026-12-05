// expect: preprocessor
#include "snake_api.h"

using namespace sapi;
#define private public
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        
        return p.validMoves[0];
    }
};
