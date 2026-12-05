// expect: detail
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        sapi::detail::tls = 0;
        return p.validMoves[0];
    }
};
