import kotlin.math.*

// Claude Haiku 5.5 (High): a food race below 100; from 100 each move keeps 2 x length + 20 free cells (my body is
// a wall); from 300 enemy bodies and the cells next to enemy heads are walls too.
class Tactic : SnakeTactic {
    private var w = 0
    private var h = 0
    private var t = true
    private var hd = 0

    // Off the board (walls on) returns the head cell, which is my body, so it is never free.
    private fun nx(c: Int, d: Int): Int {
        val x = c % w + Move.DX[d]
        val y = c / w + Move.DY[d]
        return if (t) (y + h) % h * w + (x + w) % w else if (x in 0 until w && y in 0 until h) y * w + x else hd
    }

    private fun dist(a: Int, c: Int): Int {
        val i = abs(a % w - c % w)
        val j = abs(a / w - c / w)
        return if (t) min(i, w - i) + min(j, h - j) else i + j
    }

    // Free cells reachable from c, counted up to cap; my body (mark bs) and the kill cells (mark g) are walls.
    private fun flood(p: Perception, c: Int, cap: Int, g: Int, bs: Int): Int {
        val mk = p.marks
        val q = p.queue
        val s = p.newMark()
        if (mk[c] == g || mk[c] == bs) return 0
        mk[c] = s
        q[0] = c
        var n = 1
        var k = 0
        while (k < n && n < cap) {
            val a = q[k++]
            for (d in 0..3) {
                val x = nx(a, d)
                if (mk[x] != s && mk[x] != g && mk[x] != bs) {
                    mk[x] = s
                    q[n++] = x
                }
            }
        }
        return min(n, cap)
    }

    override fun decide(p: Perception): Int {
        w = p.width
        h = p.height
        t = p.toroidal
        val mk = p.marks
        val b = p.myBody
        hd = b[0]
        val v = p.myScore
        val len = b.size
        val tl = b[len - 1]
        val g = p.newMark()
        val bs = p.newMark()
        if (p.newMark() < bs) return decide(p)
        for (i in 0 until len) mk[b[i]] = bs
        if (v > 298) for (e in p.enemies) {
            for (c in e.body) mk[c] = g
            for (d in 0..3) mk[nx(e.body[0], d)] = g
        }
        // The nearest food I reach before every rival (hungry: the nearest food at all).
        val tw = p.turnsWithoutFood
        val hungry = tw > 800
        val starving = tw > p.starvationTurns - 150
        var tg = tl
        var bk = Int.MAX_VALUE
        for (i in p.foods.indices) {
            val f = p.foods[i]
            val d = dist(hd, f)
            val r = p.foodRivalDistance(i)
            val k = if (hungry) d else d + (if (r < d) 8 + 2 * (d - r) else if (r == d) 2 else 0)
            if (k < bk) {
                bk = k
                tg = f
            }
        }
        val need = if (starving) 1 else 2 * len + 20
        var best = p.validMoves[0]
        var bRoom = -1
        var bEat = 0
        var bNear = 0
        for (d in p.validMoves) {
            if (bRoom >= 0 && p.nanosLeft() <= 0) break
            val c = nx(hd, d)
            val room = if (v > 98) flood(p, c, need, g, bs) else need
            val eat = if (c in p.foods) 1 else 0
            val near = -dist(c, tg)
            if (room > bRoom || (room == bRoom && (eat > bEat || (eat == bEat && near > bNear)))) {
                best = d
                bRoom = room
                bEat = eat
                bNear = near
            }
        }
        return best
    }
}
