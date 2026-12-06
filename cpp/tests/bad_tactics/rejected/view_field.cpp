// expect: field
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
    View<int> last;  // keeps the engine's memory past the call
public:
    int decide(const Perception& p) override {
        last = p.myBody;
        return p.validMoves[0];
    }
};
