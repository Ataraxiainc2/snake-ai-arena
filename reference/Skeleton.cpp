// The skeleton of the rules (organizer's reference, not an entry): the first move onto a cell with no body.
#include "snake_api.h"

using namespace sapi;

class Tactic : public SnakeTactic {
public:
    int decide(const Perception& p) override {
        int hd = p.myBody[0];
        int x = hd % p.width;
        int y = hd / p.width;
        for (int m : p.validMoves) {
            int nx = (x + Move::DX[m] + p.width) % p.width;
            int ny = (y + Move::DY[m] + p.height) % p.height;
            if (p.bodies[ny * p.width + nx] == 0) return m;
        }
        return p.validMoves[0];
    }
};
