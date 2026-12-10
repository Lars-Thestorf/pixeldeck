# SPRUNG: taktfeste Endlos-Abschnitte erzeugen.
# Physik 1:1 aus games/sprung/physics.h (mit Schwerkraft-Portalen, blauen Ringen und Decken).
# Jeder Druck liegt auf einem Achtel (Tick-Index t % 15 == 0, ein Takt = 240 Ticks = 45 Spalten).
# Hindernisse werden so gesetzt, dass der Schlag möglichst mittig im erlaubten Zeitfenster liegt.
# Aufruf: python3 endlos.py [Name ...]  -> schreibt sprung_endlos_out.cpp ins Temp-Verzeichnis (Seg-Konstanten und kChunks)
import os
import sys
import tempfile

# Ergebnis (C++-Text zum Einsetzen in games/sprung/levels.cpp) landet im Temp-Verzeichnis
OUT_ENDLOS = os.path.join(tempfile.gettempdir(), 'sprung_endlos_out.cpp')

SUB, TILE, ROWS = 256, 4, 8
TSUB, PSIZE = TILE * SUB, 4 * SUB
SPEED, GRAV, JUMP, ORB, PAD, VMAX, ORB_BUFFER = 192, 20, 320, 330, 440, 600, 6
FLIP = 160        # blauer Ring: Schub in die neue Fallrichtung nach dem Umdrehen
BAR = 45          # Spalten pro Takt
BAR_T = 240       # Ticks pro Takt
HOLD = 15


def tdiv(a, b):  # C++-Division (Richtung null)
    q = abs(a) // abs(b)
    return q if (a >= 0) == (b > 0) else -q


class Map:
    def __init__(self, cols):
        self.cols = cols

    def at(self, c, r):
        if r < 0 or r >= ROWS:
            return '.'
        if c < 0 or c >= len(self.cols):
            return '#' if r == ROWS - 1 else '.'
        return self.cols[c][r]


class Runner:
    __slots__ = ('x', 'y', 'vy', 'ticks', 'usedCol', 'usedRow', 'grav', 'buf', 'grounded', 'prevHeld')

    def __init__(self):
        self.x = 0; self.y = (ROWS - 2) * TSUB; self.vy = 0; self.ticks = 0
        self.usedCol = -1; self.usedRow = -1; self.grav = 1; self.buf = 0
        self.grounded = True; self.prevHeld = False

    def copy(self):
        r = Runner.__new__(Runner)
        for k in Runner.__slots__: setattr(r, k, getattr(self, k))
        return r

    def canonical(self):
        return (self.grounded and self.grav == 1 and self.y == (ROWS - 2) * TSUB
                and self.vy == 0 and not self.prevHeld)

    def supported(self, m):
        edge = self.y + PSIZE if self.grav > 0 else self.y
        if edge % TSUB:
            return False
        row = edge // TSUB if self.grav > 0 else edge // TSUB - 1
        for c in range(self.x // TSUB, (self.x + PSIZE - 1) // TSUB + 1):
            if m.at(c, row) == '#':
                return True
        return False

    def step(self, m, held):
        pressed = held and not self.prevHeld
        self.prevHeld = held
        if pressed: self.buf = ORB_BUFFER
        elif self.buf: self.buf -= 1
        self.ticks += 1
        self.x += SPEED
        g = self.grav
        if self.grounded and not self.supported(m): self.grounded = False
        if self.grounded and held:
            self.vy = -g * JUMP; self.grounded = False
        prevY = self.y
        if not self.grounded:
            self.vy += g * GRAV
            if self.vy > VMAX: self.vy = VMAX
            if self.vy < -VMAX: self.vy = -VMAX
            self.y += self.vy
        c0, c1 = self.x // TSUB, (self.x + PSIZE - 1) // TSUB
        r0, r1 = self.y // TSUB, (self.y + PSIZE - 1) // TSUB
        land = crash = False
        snap = (1 << 31) if g > 0 else -(1 << 31)
        for r in range(r0, r1 + 1):
            for c in range(c0, c1 + 1):
                if m.at(c, r) != '#': continue
                top = r * TSUB; bot = top + TSUB
                if g > 0 and self.vy >= 0 and prevY + PSIZE <= top:
                    land = True; snap = min(snap, top - PSIZE)
                elif g < 0 and self.vy <= 0 and prevY >= bot:
                    land = True; snap = max(snap, bot)
                else:
                    crash = True
        if crash: return 'dead'
        if land:
            self.y = snap; self.vy = 0; self.grounded = True
        r0, r1 = self.y // TSUB, (self.y + PSIZE - 1) // TSUB
        for r in range(r0, r1 + 1):
            for c in range(c0, c1 + 1):
                t = m.at(c, r)
                if t == '.' or t == '#': continue
                used = self.usedCol == c and self.usedRow == r
                if t == '^' or t == 'v':
                    sx = c * TSUB + SUB; sy = r * TSUB + (2 * SUB if t == '^' else 0)
                    if self.x < sx + 2 * SUB and self.x + PSIZE > sx and self.y < sy + 2 * SUB and self.y + PSIZE > sy:
                        return 'dead'
                elif t == 'o':
                    if self.buf and not used:
                        self.vy = -self.grav * ORB; self.grounded = False; self.buf = 0
                        self.usedCol, self.usedRow = c, r
                elif t == 'b':
                    if self.buf and not used:
                        self.grav = -self.grav
                        self.vy = self.grav * FLIP; self.grounded = False; self.buf = 0
                        self.usedCol, self.usedRow = c, r
                elif t == '=':
                    if not used:
                        self.vy = -self.grav * PAD; self.grounded = False
                        self.usedCol, self.usedRow = c, r
                elif t in 'GN':
                    ng = -1 if t == 'G' else 1
                    if self.grav != ng:
                        self.grav = ng
                        if self.vy * ng < 0: self.vy = 0
                        else: self.vy = tdiv(self.vy, 2)
                        self.grounded = False
        if self.y > ROWS * TSUB or self.y + PSIZE < 0: return 'dead'
        return None


def held_at(presses, t):
    for p, h in presses:
        if p <= t < p + h: return True
    return False


def run(cols, presses, until, start=None, trace=False, noflip=False):
    """presses: Liste (Tick, Haltedauer). Gibt (Ereignis, Tick, Runner, Spur)."""
    m = Map(cols)
    if start is None: t0, r = 0, Runner()
    else: t0, r = start[0], start[1].copy()
    tr = []
    for t in range(t0, until):
        e = r.step(m, held_at(presses, t))
        if noflip and r.grav < 0: e = 'dead'
        if trace: tr.append((t, r.x, r.y, r.grounded, r.grav))
        if e: return e, t, r, tr
    return 'alive', until, r, tr


def window(cols, presses, i, until, start=None, noflip=False, maxd=15, want=None):
    """Wie viele Ticks darf Druck i früher/später kommen, ohne vor 'until' zu sterben."""
    res = []
    for sgn in (-1, 1):
        n = 0
        for d in range(1, maxd + 1):
            p = list(presses); t, h = p[i]; t += sgn * d
            if start is not None and t < start[0]: break
            p[i] = (t, h)
            e, _, r, _ = run(cols, p, until, start, noflip=noflip)
            if e == 'dead' or (want and not want(r)): break
            n = d
        res.append(n)
    return tuple(res)


# ---------------------------------------------------------------- Aufbau
def env(h, c):
    return ''.join('#' if (r < c or r >= ROWS - h) else '.' for r in range(ROWS))


def put(col, row, ch):
    s = list(col); s[row] = ch; return ''.join(s)


class Builder:
    def __init__(self, name):
        self.name = name
        self.cols = [env(1, 0)]   # erste Spalte immer Boden
        self.presses = []
        self.h, self.c = 1, 0
        self.report = []

    def snapshot(self, T):
        """Zustand vor einem Tick, den die Kandidaten noch nicht beeinflussen."""
        lim = (len(self.cols) * TSUB - PSIZE) // SPEED - 1
        s = max(0, min(T - 16, lim))
        e, _, r, _ = run(self.cols + [env(self.h, self.c)] * 200, self.presses, s)
        assert e == 'alive', (self.name, 'tot vor Schnappschuss', s)
        return (s, r)

    def place(self, e8, pieces_fn, after_h, after_c, gaps, need=True, hz=70, hold=HOLD, want=None):
        """Lücke vor dem Stück suchen, sodass der Druck auf Achtel e8 mittig liegt."""
        T = 15 * e8
        snap = self.snapshot(T)
        best = None
        for g in gaps:
            pre = self.cols + [env(self.h, self.c)] * g
            piece = pieces_fn()
            trial = pre + piece + [env(after_h, after_c)] * 60
            ps = self.presses + [(T, hold)]
            e, _, r, _ = run(trial, ps, T + hz, snap)
            if e != 'alive' or (want and not want(r)): continue
            if need and run(trial, self.presses, T + hz, snap)[0] != 'dead': continue
            lo, hi = window(trial, ps, len(ps) - 1, T + hz, snap, want=want)
            sc = (min(lo, hi), -abs(lo - hi), -g)
            if best is None or sc > best[0]:
                best = (sc, pre + piece, (lo, hi), g)
        assert best, (self.name, 'kein Platz für Achtel', e8)
        self.cols = best[1]
        self.presses.append((T, hold))
        self.h, self.c = after_h, after_c
        self.report.append((e8, best[2]))

    # --- Hindernisse mit Druck
    def S(self, e8, n=1, gaps=range(0, 30)):  # Stacheln am Boden
        h, c = self.h, self.c
        self.place(e8, lambda: [put(env(h, c), ROWS - 1 - h, '^')] * n, h, c, gaps)

    def SPR(self, e8, n=1, gaps=range(0, 30)):  # Feder überspringen
        h, c = self.h, self.c
        self.place(e8, lambda: [put(env(h, c), ROWS - 1 - h, '=')] * n, h, c, gaps)

    def V(self, e8, n=1, gaps=range(0, 30)):  # Stacheln an der Decke (kopfüber springen)
        h, c = self.h, self.c
        self.place(e8, lambda: [put(env(h, c), c, 'v')] * n, h, c, gaps)

    def UP(self, e8, n=1, gaps=range(0, 30)):
        self.place(e8, lambda: [], self.h + n, self.c, gaps)

    def DS(self, e8, k, nh, gaps=range(0, 30)):  # hinab auf nh über k Stacheln
        c = self.c
        self.place(e8, lambda: [put(env(nh, c), ROWS - 1 - nh, '^')] * k, nh, c, gaps,
                   need=k > 0)

    def GAP(self, e8, n, col=None, gaps=range(0, 30)):  # Grube oder Stachelbett, gleiche Höhe danach
        col = col or env(0, self.c)
        self.place(e8, lambda: [col] * n, self.h, self.c, gaps)

    def GUP(self, e8, below=0, gaps=range(0, 30)):  # ins Portal G springen, danach Boden-Höhe below
        h, c = self.h, self.c
        def pc():
            col = put(put(env(h, c), ROWS - h - 3, 'G'), ROWS - h - 4, 'G')
            return [col]
        self.place(e8, pc, below, c, gaps, need=below == 0, hz=90, want=lambda r: r.grav < 0)

    def GN(self, e8, gaps=range(0, 30)):  # ins Portal N springen (kopfüber, nach unten)
        h, c = self.h, self.c
        def pc():
            return [put(put(env(h, c), c + 1, 'N'), c + 2, 'N')]
        self.place(e8, pc, h, c, gaps, need=False, hz=90, want=lambda r: r.grav > 0)

    # --- ohne Druck
    def FLAT(self, n):
        self.cols += [env(self.h, self.c)] * n

    def FLOOR(self, h):
        self.h = h

    def CEIL(self, c):
        self.c = c

    def NW(self, n=1):  # Rückweg-Portal N zum Durchlaufen (kopfüber an der Decke)
        self.cols.append(put(put(env(self.h, self.c), self.c, 'N'), self.c + 1, 'N'))

    def PAD(self, e8, n, gaps=range(2, 14)):
        """Feder, Berührung frühestens auf Achtel e8 (keine Taste), dann Turm der Höhe +n."""
        T = 15 * e8
        h, c = self.h, self.c
        pc = None
        for k in range(0, 40):
            spring = put(env(h, c), ROWS - 1 - h, '=')
            trial = self.cols + [env(h, c)] * k + [spring] + [env(h, c)] * 60
            _, _, _, tr = run(trial, self.presses, T + 40, trace=True)
            col = len(self.cols) + k
            first = next((t for (t, x, y, g, gr) in tr if x + PSIZE > col * TSUB), None)
            if first is not None and first >= T:
                pc = k; break
        assert pc is not None
        base = self.cols + [env(h, c)] * pc + [put(env(h, c), ROWS - 1 - h, '=')]
        for g in gaps:
            trial = base + [env(h, c)] * g + [env(h + n, c)] * 40
            if run(trial, self.presses, T + 90)[0] == 'alive':
                self.cols = base + [env(h, c)] * g
                self.h = h + n
                self.report.append((e8, 'Feder'))
                return
        raise AssertionError((self.name, 'Feder passt nicht'))

    def DROP(self, nh, n=1):  # n Spalten auf aktueller Höhe, dann tiefer (herunterlaufen)
        self.FLAT(n)
        self.h = nh

    def ORBS(self, e8, orbs):
        """Absprung auf e8 in eine Grube, Kugeln auf den Achteln in orbs, dann wieder Boden."""
        T = 15 * e8
        h, c = self.h, self.c
        snap = self.snapshot(T)
        bases = []
        for cc in range(0, 40):
            cur = self.cols + [env(h, c)] * cc + [env(0, c)] * 90
            _, _, r, _ = run(cur, self.presses, T, snap)
            if not r.grounded: continue
            ps = self.presses + [(T, HOLD)]
            if run(cur, ps, T + 20, snap)[0] != 'alive': continue
            lo, hi = window(cur, ps, len(ps) - 1, T + 20, snap)
            bases.append((min(lo, 4), hi, cc, cur, ps))
        bases.sort(key=lambda b: -min(b[0], b[1]))
        bases = bases[:3]
        best = None
        n0 = len(self.presses)

        def rec(cur, ps, k, pitc):
            nonlocal best
            if k == len(orbs):
                last = 15 * orbs[-1]
                _, _, _, tr = run(cur, ps, last + 200, snap, trace=True)
                lvl = (ROWS - h) * TSUB
                tc = next((tt for tt in tr if tt[0] > last and tt[2] + PSIZE > lvl), None)
                if tc is None: return
                e = (tc[1] + PSIZE) // TSUB - 2
                trial = cur[:e] + [env(h, c)] * 40
                hz = last + 70
                if run(trial, ps, hz, snap)[0] != 'alive': return
                if any(run(trial, ps[:q] + ps[q + 1:], hz, snap)[0] != 'dead' for q in range(n0, len(ps))):
                    return
                ws = [window(trial, ps, q, hz, snap) for q in range(n0, len(ps))]
                ws[0] = (min(ws[0][0], 4), ws[0][1])
                sc = min(min(w) for w in ws)
                if best is None or sc > best[0]:
                    best = (sc, cur[:e], ps, ws)
                return
            To = 15 * orbs[k]
            _, _, r, _ = run(cur, ps, To, snap)
            c0, r0 = round(r.x / TSUB), round(r.y / TSUB)
            cand = []
            for oc in (c0 - 1, c0, c0 + 1, c0 + 2):
                for orow in (r0 - 1, r0, r0 + 1):
                    if orow < c or orow > 6 or oc <= pitc: continue
                    trial = list(cur); trial[oc] = put(trial[oc], orow, 'o')
                    ps2 = ps + [(To, HOLD)]
                    if run(trial, ps2, To + 25, snap)[0] != 'alive': continue
                    lo, hi = window(trial, ps2, len(ps2) - 1, To + 25, snap, maxd=8)
                    cand.append((min(lo, hi), trial, ps2))
            cand.sort(key=lambda x: -x[0])
            for _, trial, ps2 in cand[:3]:
                rec(trial, ps2, k + 1, pitc)

        for _, _, cc, cur, ps in bases:
            rec(cur, ps, 0, len(self.cols) + cc)
        assert best, (self.name, 'Kugeln passen nicht')
        self.cols, self.presses = best[1], best[2]
        self.report.append((e8, 'Kugeln', best[3]))

    # --- Weggabelung: zweiter Weg mit eigenen Drücken auf denselben Spalten
    def overlay(self, events, lo_col, hi_col):
        """events: (Achtel, Zeichen, Anzahl), Zeichen am Boden (Reihe 7-h) für den unteren Weg."""
        main = list(self.presses)
        alt = []
        tail = [env(1, 0)] * 60
        for e8, ch, n in events:
            T = 15 * e8
            best = None
            for c0 in range(lo_col, hi_col - n):
                cols = list(self.cols)
                for k in range(n):
                    cols[c0 + k] = put(cols[c0 + k], ROWS - 2, ch)
                trial = cols + tail
                ps = alt + [(T, HOLD)]
                if run(trial, ps, T + 70, noflip=True)[0] != 'alive': continue
                if run(trial, alt, T + 70, noflip=True)[0] != 'dead': continue
                if run(trial, main, len(trial) * 16 // 3 - 50)[0] == 'dead': continue
                lo, hi = window(trial, ps, len(ps) - 1, T + 70, noflip=True)
                sc = (min(lo, hi), -abs(lo - hi), -c0)
                if best is None or sc > best[0]:
                    best = (sc, cols, (lo, hi))
            assert best, (self.name, 'unterer Weg: kein Platz für Achtel', e8)
            self.cols = best[1]
            alt.append((T, HOLD))
            self.report.append(('unten', e8, best[2]))
        self.alt = alt

    def finish(self, tail=3):
        assert self.h == 1 and self.c == 0, (self.name, 'Ende nicht auf Bodenhöhe')
        n = len(self.cols) + tail
        bars = (n + BAR - 1) // BAR
        self.cols += [env(1, 0)] * (bars * BAR - len(self.cols))
        return bars


def verify(name, cols, presses, noflip=False):
    """Ganzer Abschnitt: überleben, am Ende im Ausgangszustand, Fenster je Druck."""
    W = len(cols)
    end = W * 16 // 3
    trial = cols + [env(1, 0)] * 40
    e, t, r, _ = run(trial, presses, end, noflip=noflip)
    assert e == 'alive', (name, 'tot bei', t, r.x // TSUB)
    assert r.canonical(), (name, 'am Ende nicht sicher am Boden', r.y, r.vy, r.grav, r.prevHeld)
    ws = [window(trial, presses, i, end + 60, noflip=noflip) for i in range(len(presses))]
    return ws


# ---------------------------------------------------------------- Abschnitte
# Jede Funktion baut einen Abschnitt. Achtel sind relativ zum Abschnittsanfang (0..15 pro Takt).
def B(bar, step): return 16 * bar + step


CHUNKS = []


def chunk(tier, note, fork=False):
    def deco(f):
        CHUNKS.append((f.__name__, tier, note, fork, f))
        return f
    return deco


# Stufe 0
@chunk(0, 'Stacheln auf dem Kick')
def kF01(b):
    b.S(4, 1); b.S(8, 2); b.S(12, 1)


@chunk(0, 'Blockstufen hinauf und hinab')
def kF02(b):
    b.UP(2, 1); b.DROP(1, 6); b.UP(8, 1); b.UP(10, 1); b.DROP(1, 4)


@chunk(0, 'Stacheln zwischen zwei Podesten')
def kF03(b):
    b.UP(2, 1); b.GAP(4, 3, put(env(1, 0), 6, '^')); b.DROP(1, 2); b.S(12, 1)


@chunk(0, 'Kugel über der Grube')
def kF04(b):
    b.S(2, 1); b.ORBS(8, [10])


@chunk(0, 'Feder auf den Turm, hinab, Stachel')
def kF05(b):
    b.PAD(2, 4); b.DROP(1, 5); b.S(12, 1)


@chunk(0, 'Treppe hinauf, Sprung hinab über Stacheln')
def kF06(b):
    b.UP(2, 1); b.UP(4, 1); b.UP(6, 1); b.FLAT(2); b.DS(10, 4, 1)


# Stufe 1
@chunk(1, 'drei Stacheln, zweimal')
def kF11(b):
    b.S(4, 3); b.S(8, 1); b.S(12, 3)


@chunk(1, 'Podeste über Stachelfeldern')
def kF12(b):
    sp = put(env(1, 0), 6, '^')
    b.UP(2, 1); b.GAP(5, 4, sp); b.GAP(8, 4, sp); b.DROP(1, 2); b.S(12, 2)


@chunk(1, 'Gruben mit Stachel davor')
def kF13(b):
    b.S(2, 1); b.GAP(4, 3); b.GAP(8, 4); b.S(12, 2)


@chunk(1, 'Feder, Sprung über Stacheln zwischen zwei Türmen')
def kF14(b):
    b.PAD(1, 3); b.GAP(6, 5, put(env(1, 0), 6, '^')); b.DROP(1, 2); b.S(12, 1)


@chunk(1, 'Federn unter der Decke: drüberspringen, sonst Kopfstoß')
def kF15(b):
    b.FLAT(2); b.CEIL(3); b.SPR(4, 1); b.S(8, 1); b.SPR(12, 1); b.FLAT(2); b.CEIL(0)


@chunk(1, 'Feder auf die Mauer, Feder unter der Decke meiden')
def kF16(b):
    b.PAD(1, 3); b.DROP(1, 4); b.FLAT(2); b.CEIL(3); b.SPR(8, 1); b.FLAT(2); b.CEIL(0); b.S(12, 1)


# Stufe 2
@chunk(2, 'Kugelkette über der langen Grube')
def kF21(b):
    b.ORBS(2, [4, 6, 8]); b.S(12, 1)


@chunk(2, 'Stufen mit Stachel obenauf, Synkopen')
def kF22(b):
    b.UP(1, 1); b.S(4, 1); b.UP(6, 1); b.S(9, 2); b.DS(12, 3, 1)


@chunk(2, 'kopfüber über die Grube, Stacheln an der Decke')
def kF23(b):
    b.CEIL(1); b.FLAT(1); b.GUP(4, below=0); b.V(8, 1); b.V(12, 2); b.FLOOR(1)
    b.GN(B(1, 0)); b.FLAT(2); b.CEIL(0); b.S(B(1, 6), 1); b.S(B(1, 10), 2)


@chunk(2, 'Zickzack: Decke und Boden im Wechsel')
def kF24(b):
    b.CEIL(1); b.FLAT(1); b.GUP(2, below=0); b.V(6, 1); b.FLOOR(1); b.GN(10)
    b.S(14, 1); b.GUP(B(1, 2), below=0); b.V(B(1, 6), 2); b.FLOOR(1); b.GN(B(1, 10))
    b.FLAT(2); b.CEIL(0)


@chunk(2, 'Weggabelung: Portal zur Decke oder unten bleiben', fork=True)
def kF25(b):
    b.CEIL(1); b.FLAT(1); b.GUP(4, below=1); b.V(8, 1); b.V(12, 2); b.V(B(1, 0), 1)
    b.FLAT(3); b.NW(); b.FLAT(2); b.CEIL(0)
    return [(8, '^', 2), (12, '^', 1), (16, '^', 3)], lambda b: (b.S(B(1, 10), 1), b.S(B(1, 13), 2))


@chunk(2, 'Weggabelung mit dicker Decke, unten lauern Federn', fork=True)
def kF26(b):
    b.CEIL(2); b.FLAT(1); b.GUP(3, below=1); b.V(7, 1); b.V(11, 2); b.V(15, 1)
    b.FLAT(3); b.NW(); b.FLAT(2); b.CEIL(0)
    return [(7, '=', 1), (11, '^', 2), (15, '=', 1)], lambda b: (b.S(B(1, 9), 3),)


def build(name, f, fork):
    b = Builder(name)
    alt = f(b)
    if fork:
        # Bereich für den unteren Weg: zwischen Portal G und Portal N
        gcol = next(i for i, c in enumerate(b.cols) if 'G' in c)
        ncol = next(i for i, c in enumerate(b.cols) if 'N' in c)
        b.overlay(alt[0], gcol + 3, ncol - 1)
        n0 = len(b.presses)
        alt[1](b)  # gemeinsame Hindernisse hinter dem Treffpunkt
        b.alt += b.presses[n0:]
    bars = b.finish()
    ws = verify(name, b.cols, b.presses)
    wa = verify(name + ' unten', b.cols, b.alt, noflip=True) if fork else None
    return b, bars, ws, wa


def emit(name, note, cols, fork):
    rows = [''.join(c[r] for c in cols) for r in range(ROWS)]
    out = ['constexpr Seg %s{{  // %s' % (name, note)]
    out += ['  "%s",' % r for r in rows]
    out.append('}, true};' if fork else '}};')
    return '\n'.join(out)


if __name__ == '__main__':
    want = set(sys.argv[1:])
    segs, table = [], []
    for name, tier, note, fork, f in CHUNKS:
        if want and name not in want: continue
        b, bars, ws, wa = build(name, f, fork)
        print('%s Stufe %d, %d Takt(e), %d Spalten: %s' % (name, tier, bars, len(b.cols), note))
        print('   Drücke (Achtel):', [p // 15 for p, _ in b.presses], 'Fenster:', ws)
        if wa: print('   unten (Achtel):', [p // 15 for p, _ in b.alt], 'Fenster:', wa)
        for r in range(ROWS): print('   ' + ''.join(c[r] for c in b.cols))
        segs.append(emit(name, note, b.cols, fork))
        table.append((name, tier))
    if not want:
        print('geschrieben:', OUT_ENDLOS)
        with open(OUT_ENDLOS, 'w') as fh:
            fh.write('\n'.join(segs) + '\n')
            fh.write('\nconst Chunk kChunks[] = {\n')
            for t in range(3):
                fh.write('  ' + ' '.join('{&%s, %d},' % (n, tt) for n, tt in table if tt == t) + '\n')
            fh.write('};\n')
