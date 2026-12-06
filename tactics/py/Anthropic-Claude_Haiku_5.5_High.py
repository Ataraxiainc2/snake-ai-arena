# Claude Haiku 5.5 (High): a food race below 100; from 100 each move keeps 2 x length + 20 free cells (my body is
# a wall); from 300 enemy bodies and the cells next to enemy heads are walls too.
import time

MODEL_NAME = "Anthropic-Claude_Haiku_5.5_High"
MOVES = {'UP': (0, -1), 'DOWN': (0, 1), 'LEFT': (-1, 0), 'RIGHT': (1, 0)}
FAR = 1 << 30


class Tactic:
    def decide_action(self, p):
        t0 = time.perf_counter()
        bs = p['block_size']
        W = p['width'] // bs
        H = p['height'] // bs
        tor = p['active_rules']['toroidal_world']
        v = p['my_score']
        body = [(x // bs, y // bs) for x, y in p['my_body']]
        head = body[0]
        foods = [(x // bs, y // bs) for x, y in p['foods']]
        rivals = [(e['head'][0] // bs, e['head'][1] // bs) for e in p['enemies']]
        starve = p['turns_without_food'] > p['starvation_turns'] - 150
        hungry = p['turns_without_food'] > 800
        need = 1 if starve else 2 * len(body) + 20

        def step(c, d):
            x = c[0] + MOVES[d][0]
            y = c[1] + MOVES[d][1]
            if tor:
                return (x % W, y % H)
            if 0 <= x < W and 0 <= y < H:
                return (x, y)
            return None

        def dist(a, b):
            dx = abs(a[0] - b[0])
            dy = abs(a[1] - b[1])
            if tor:
                dx = min(dx, W - dx)
                dy = min(dy, H - dy)
            return dx + dy

        # The nearest food I reach before every rival (hungry: the nearest food at all).
        tg = body[-1]
        bk = FAR
        for f in foods:
            d = dist(head, f)
            r = min([dist(f, q) for q in rivals] or [FAR])
            k = d if hungry else d + (8 + 2 * (d - r) if r < d else (2 if r == d else 0))
            if k < bk:
                bk = k
                tg = f

        # Cells that kill me from 300 on: enemy bodies and the cells next to enemy heads.
        kill = set()
        if v > 298:
            for e in p['enemies']:
                kill.update((x // bs, y // bs) for x, y in e['body'])
                for d in MOVES:
                    n = step((e['head'][0] // bs, e['head'][1] // bs), d)
                    if n is not None:
                        kill.add(n)
        wall = kill | set(body)

        def room(c, cap):
            if c in wall:
                return 0
            seen = {c}
            queue = [c]
            i = 0
            while i < len(queue) and len(queue) < cap:
                cur = queue[i]
                i += 1
                for d in MOVES:
                    n = step(cur, d)
                    if n is not None and n not in seen and n not in wall:
                        seen.add(n)
                        queue.append(n)
            return min(len(queue), cap)

        food_set = set(foods)
        best = None
        bk = None
        for d in p['valid_actions']:
            c = step(head, d)
            if c is None:
                continue
            if best is not None and time.perf_counter() - t0 > 0.009:
                break
            r = room(c, need) if v > 98 else need
            key = (r, 1 if c in food_set else 0, -dist(c, tg))
            if bk is None or key > bk:
                bk = key
                best = d
        return best if best is not None else p['valid_actions'][0]


def create_agent():
    return Tactic()
