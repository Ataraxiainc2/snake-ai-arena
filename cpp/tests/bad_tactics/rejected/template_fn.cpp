// expect: template
#include "snake_api.h"

using namespace sapi;
template <class T> T twice(T x) { return x + x; }
class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int n = twice(2); n++;
        return p.validMoves[0];
    }
};
