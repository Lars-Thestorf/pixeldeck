# SPRUNG: taktfeste Level 1 (AUFTAKT, ehemals TAKT), 2 (FEDERN), 3 (WOLKEN), 4 (KOPFUEBER) und
# 5 (WENDE) erzeugen.
# Nutzt Physik und Builder aus bausteine.py. Jeder Abschnitt ist 1 oder 2 Takte breit und erfüllt
# die Übergangsregel der Endlos-Abschnitte (Start und Ende ruhig am Boden).
# Aufruf: python3 levels.py [Name ...]  -> schreibt sprung_levels_out.cpp ins Temp-Verzeichnis
import os
import sys
import tempfile

# Ergebnis (C++-Text zum Einsetzen in games/sprung/levels.cpp) landet im Temp-Verzeichnis
OUT_LEVELS = os.path.join(tempfile.gettempdir(), 'sprung_levels_out.cpp')
import bausteine as E
from bausteine import Builder, env, put, run, window, verify, ROWS, TSUB, PSIZE, HOLD, B


class LB(Builder):
    def snapshot(self, T):
        # am Abschnittsanfang darf der Druck auch etwas früher kommen (Ende des vorigen Abschnitts)
        return None if T - 16 <= 0 else Builder.snapshot(self, T)

    def PADOVER(self, e8, n, gaps=range(0, 14)):
        """Feder (Berührung frühestens auf Achtel e8, keine Taste), darunter n Stacheln im Bogen."""
        T = 15 * e8
        h, c = self.h, self.c
        spring = put(env(h, c), ROWS - 1 - h, '=')
        spike = put(env(h, c), ROWS - 1 - h, '^')
        pc = None
        for k in range(0, 40):
            trial = self.cols + [env(h, c)] * k + [spring] + [env(h, c)] * 60
            _, _, _, tr = run(trial, self.presses, T + 40, trace=True)
            col = len(self.cols) + k
            first = next((t for (t, x, y, g, gr) in tr if x + PSIZE > col * TSUB), None)
            if first is not None and first >= T:
                pc = k; break
        assert pc is not None
        base = self.cols + [env(h, c)] * pc + [spring]
        ok = []
        for g in gaps:
            trial = base + [env(h, c)] * g + [spike] * n + [env(h, c)] * 40
            if run(trial, self.presses, T + 90)[0] == 'alive':
                ok.append(g)
        assert ok, (self.name, 'Stacheln passen nicht unter die Feder')
        g = ok[len(ok) // 2]
        self.cols = base + [env(h, c)] * g + [spike] * n
        self.report.append((e8, 'Feder über %d Stacheln' % n, ok))

    def JUMPON(self, e8, n, hz=120):
        """Absprung auf Achtel e8 auf eine Feder, die von oben getroffen höher trägt: Turm +n."""
        T = 15 * e8
        h, c = self.h, self.c
        nh = h + n
        snap = self.snapshot(T)
        spring = put(env(h, c), ROWS - 1 - h, '=')
        top = (ROWS - nh) * TSUB - PSIZE
        want = lambda r: r.grounded and r.y == top
        best = None
        for a in range(0, 24):
            for b in range(0, 14):
                pre = self.cols + [env(h, c)] * a + [spring] + [env(h, c)] * b
                trial = pre + [env(nh, c)] * 60
                ps = self.presses + [(T, HOLD)]
                e, _, r, _ = run(trial, ps, T + hz, snap)
                if e != 'alive' or not want(r): continue
                if run(trial, self.presses, T + hz, snap)[0] != 'dead': continue
                lo, hi = window(trial, ps, len(ps) - 1, T + hz, snap, want=want)
                sc = (min(lo, hi), -abs(lo - hi), -a - b)
                if best is None or sc > best[0]:
                    best = (sc, pre, (lo, hi), (a, b))
        assert best, (self.name, 'Feder zum Draufspringen passt nicht', e8)
        self.cols = best[1]
        self.presses.append((T, HOLD))
        self.h = nh
        self.report.append((e8, 'draufspringen', best[2], best[3]))


def fcol(h, c=0):
    """Inselspalte: ein schwebender Block in Reihe ROWS-h (h=1 ist der Boden), h=0 ist Grube."""
    col = env(0, c)
    return put(col, ROWS - h, '#') if h else col


def trace_y(cols, presses, until, start):
    """Spur (Tick, x, y) eines Laufs, für die Suche nach der Landestelle."""
    _, _, _, tr = run(cols, presses, until, start, trace=True)
    return [(t, x, y) for (t, x, y, g, gr) in tr]


class AB(LB):
    """Bausteine für WOLKEN: schwebende Inseln (Blöcke ohne Unterbau), Gruben, Kugeln."""

    def g(self, h=None):
        return fcol(self.h if h is None else h, self.c)

    def snapshot(self, T):
        if T - 16 <= 0:
            return None
        lim = (len(self.cols) * TSUB - PSIZE) // E.SPEED - 1
        s = max(0, min(T - 16, lim))
        e, _, r, _ = run(self.cols + [self.g()] * 200, self.presses, s)
        assert e == 'alive', (self.name, 'tot vor Schnappschuss', s)
        return (s, r)

    def FLAT(self, n):
        self.cols += [self.g()] * n

    def DROP(self, nh, n=1):  # n Spalten auf der Insel, dann tiefer (herunterlaufen)
        self.FLAT(n)
        self.h = nh

    def place(self, e8, pieces_fn, after_h, after_c, gaps, need=True, hz=70, hold=HOLD, want=None):
        T = 15 * e8
        snap = self.snapshot(T)
        best = None
        for g in gaps:
            pre = self.cols + [self.g()] * g
            trial = pre + pieces_fn() + [fcol(after_h, after_c)] * 60
            ps = self.presses + [(T, hold)]
            e, _, r, _ = run(trial, ps, T + hz, snap)
            if e != 'alive' or (want and not want(r)): continue
            if need and run(trial, self.presses, T + hz, snap)[0] != 'dead': continue
            lo, hi = window(trial, ps, len(ps) - 1, T + hz, snap, want=want)
            sc = (min(lo, hi), -abs(lo - hi), -g)
            if best is None or sc > best[0]:
                best = (sc, pre + pieces_fn(), (lo, hi), g)
        assert best, (self.name, 'kein Platz für Achtel', e8)
        self.cols = best[1]
        self.presses.append((T, hold))
        self.h, self.c = after_h, after_c
        self.report.append((e8, best[2]))

    def S(self, e8, n=1, gaps=range(0, 30)):  # Stacheln auf der Insel
        h, c = self.h, self.c
        spike = put(self.g(), ROWS - 1 - h, '^')
        self.place(e8, lambda: [spike] * n, h, c, gaps)

    def orb_fatal(self, cols, oc, orow, until):
        """Breitensuche ab Abschnittsanfang, Taste jeden Tick frei: wer die Kugel (oc, orow)
        benutzt, ist 25 Ticks später tot (Kugel zum Auslassen)."""
        m = E.Map(cols)
        r0 = E.Runner()
        layer = [(r0, -1)]
        for t in range(until):
            nxt = {}
            for r, ut in layer:
                for h in (False, True):
                    n = r.copy()
                    if n.step(m, h) == 'dead': continue
                    u = ut
                    if u < 0 and (n.usedCol, n.usedRow) == (oc, orow): u = t
                    if u >= 0 and t - u >= 25: return False
                    k = (n.y, n.vy, n.grounded, n.prevHeld, n.buf, n.usedCol, n.usedRow, u)
                    if k not in nxt: nxt[k] = (n, u)
            layer = list(nxt.values())
        return True

    def AIR(self, e8, events, land=1, take='jump', nb=3, nc=3):
        """Flug über eine Grube auf eine Insel der Höhe land.
        take: 'jump' Absprung auf Achtel e8, 'pad' Feder (Berührung um Achtel e8, keine Taste),
        'walk' von der Kante fallen (Kante um Achtel e8).
        events: Achtel mit Kugel (Druck), ('x', Achtel) Kugel zum Auslassen: darüber eine Wolke
        (Block), an die stößt, wer die Kugel nimmt. Jeder Druck muss nötig sein."""
        T = 15 * e8
        h, c = self.h, self.c
        snap = self.snapshot(T)
        pit = fcol(0, c)
        n0 = len(self.presses)
        ev = sorted(((x[1], 'x') if isinstance(x, tuple) else (x, 'o')) for x in events)
        # Absprung: Insel mit cc Spalten, dann Grube
        bases = []
        for cc in range(0, 40):
            if take == 'pad':
                spring = put(self.g(), ROWS - 1 - h, '=')
                cur = self.cols + [self.g()] * cc + [spring] + [pit] * 120
                ps = list(self.presses)
                _, _, _, tr = run(cur, ps, T + 40, snap, trace=True)
                col = len(self.cols) + cc
                first = next((t for (t, x, y, gg, gr) in tr if x + PSIZE > col * TSUB), None)
                if first is None or abs(first - T) > 6: continue
                if run(cur, ps, T + 20, snap)[0] != 'alive': continue
                bases.append((-abs(first - T), cc, cur, ps))
            elif take == 'walk':
                cur = self.cols + [self.g()] * cc + [pit] * 120
                ps = list(self.presses)
                edge = (len(self.cols) + cc) * TSUB
                # Kante: Figur verlässt die Insel ungefähr auf Achtel e8
                _, _, r, _ = run(cur, ps, T, snap)
                if abs(r.x - edge) > 2 * TSUB: continue
                if run(cur, ps, T + 10, snap)[0] != 'alive': continue
                bases.append((-abs(r.x - edge), cc, cur, ps))
            else:
                cur = self.cols + [self.g()] * cc + [pit] * 120
                _, _, r, _ = run(cur, self.presses, T, snap)
                if not r.grounded: continue
                ps = self.presses + [(T, HOLD)]
                if run(cur, ps, T + 20, snap)[0] != 'alive': continue
                lo, hi = window(cur, ps, len(ps) - 1, T + 20, snap)
                bases.append((min(lo, hi, 4), cc, cur, ps))
        bases.sort(key=lambda b: -b[0])
        bases = bases[:nb]
        assert bases, (self.name, 'kein Absprung', e8)
        best = None
        lvl = (ROWS - land) * TSUB
        why = {}

        def leaf(cur, ps, pitc):
            nonlocal best
            last = max([T] + [15 * e for e, _ in ev])
            tr = trace_y(cur, ps, last + 200, snap)
            tc = None
            for a, b in zip(tr, tr[1:]):
                if b[0] > last and a[2] + PSIZE <= lvl < b[2] + PSIZE:
                    tc = b; break
            if tc is None:
                why['keine Landung'] = why.get('keine Landung', 0) + 1; return
            hz = last + 70
            for off in (0, 1, 2, 3):
                e = (tc[1] + PSIZE - 1) // TSUB - off
                if e <= pitc: continue
                # Insel ab Spalte e, Kugeln und Wolken darüber bleiben
                isl = [put(col, ROWS - land, '#') if land else col for col in cur[e:e + 40]]
                if any(cur[j][ROWS - land] != '.' for j in range(e, e + 40)): continue
                ext = max([j + 1 for j in range(e, len(cur)) if cur[j] != pit] + [e])
                trial = cur[:e] + isl
                if run(trial, ps, hz, snap)[0] != 'alive':
                    why['Landung tot'] = why.get('Landung tot', 0) + 1; continue
                if any(run(trial, ps[:q] + ps[q + 1:], hz, snap)[0] != 'dead' for q in range(n0, len(ps))):
                    why['Druck unnötig'] = why.get('Druck unnötig', 0) + 1; continue
                ws = [window(trial, ps, q, hz, snap) for q in range(n0, len(ps))]
                if take == 'jump': ws[0] = (min(ws[0][0], 4), ws[0][1])
                sc = (min([min(w) for w in ws] + [99]), -max([abs(a - b) for a, b in ws] + [0]))
                if best is None or sc > best[0]:
                    best = (sc, trial[:ext], ps, ws)

        def rec(cur, ps, k, pitc):
            if k == len(ev):
                leaf(cur, ps, pitc); return
            e8k, kind = ev[k]
            To = 15 * e8k
            _, _, r, _ = run(cur, ps, To, snap)
            c0, r0 = round(r.x / TSUB), round(r.y / TSUB)
            cand = []
            for oc in (c0 - 1, c0, c0 + 1, c0 + 2):
                for orow in (r0 - 1, r0, r0 + 1):
                    if orow < c or orow > 6 or oc <= pitc: continue
                    if cur[oc][orow] != '.': continue
                    base = list(cur); base[oc] = put(base[oc], orow, 'o')
                    if kind == 'o':
                        ps2 = ps + [(To, HOLD)]
                        if run(base, ps2, To + 25, snap)[0] != 'alive': continue
                        lo, hi = window(base, ps2, len(ps2) - 1, To + 25, snap, maxd=8)
                        cand.append((min(lo, hi), base, ps2, None))
                        continue
                    # Kugel zum Auslassen: Wolke darüber, Druck an der Kugel tödlich
                    for cr in (orow - 2, orow - 3):
                        if cr < 0: continue
                        for cx0 in (oc - 1, oc, oc + 1, oc + 2):
                            for w in (2, 3):
                                trial = list(base)
                                for cx in range(cx0, cx0 + w):
                                    trial[cx] = put(trial[cx], cr, '#')
                                # ohne Druck kein Zusammenstoß (in die Grube fallen entscheidet erst die Landung)
                                e1, _, r1, _ = run(trial, ps, To + 30, snap)
                                if e1 == 'dead' and r1.y <= ROWS * TSUB: continue
                                # Druck auf dem Achtel tödlich, kein Druck nahebei nutzt sie gefahrlos
                                bad = False
                                for d in range(-8, 9):
                                    if ps and To + d <= ps[-1][0] + ps[-1][1]: continue
                                    for hold in (1, HOLD):
                                        e2, _, r2, _ = run(trial, ps + [(To + d, hold)], To + 30, snap)
                                        if e2 == 'dead' and r2.y <= ROWS * TSUB: continue
                                        if d == 0 or (r2.usedCol, r2.usedRow) == (oc, orow):
                                            bad = True
                                    if bad: break
                                if bad: continue
                                sc = 0
                                if len(ps) > n0:
                                    lo, hi = window(trial, ps, len(ps) - 1, To, snap, maxd=8)
                                    sc = min(lo, hi)
                                # Wolke nah über der Kugel und schmal bevorzugt
                                cand.append((sc - (cr == orow - 3) * 0.5 - (w == 3) * 0.25, trial, ps,
                                             (oc, orow, To + 40)))
            if not cand: why['keine Kugel %d' % e8k] = why.get('keine Kugel %d' % e8k, 0) + 1
            cand.sort(key=lambda x: -x[0])
            n = 0
            for _, trial, ps2, chk in cand:
                if n == nc: break
                # aufwendig, daher erst hier: auch mit anderem Takt davor ist die Kugel tödlich
                if chk and not self.orb_fatal(trial, *chk): continue
                n += 1
                rec(trial, ps2, k + 1, pitc)

        for _, cc, cur, ps in bases:
            rec(cur, ps, 0, len(self.cols) + cc)
        assert best, (self.name, 'Flug passt nicht', e8, events, why)
        assert best[0][0] >= 3, (self.name, 'Zeitfenster zu eng', e8, best[3])
        self.cols, self.presses = best[1], best[2]
        self.h = land
        self.report.append((e8, take, 'Insel %d' % land, best[3]))


SECTIONS = []


def sec(level, bars, note):
    def deco(f):
        SECTIONS.append((f.__name__, level, bars, note, f))
        return f
    return deco


# ---------------------------------------------------------------- Level 1 (ehemals TAKT)
# kE1 und kE2 bleiben wie sie sind (auch Endlos-Abschnitte), hier nur zur Prüfung nachgebaut.
@sec(1, 1, 'Takt 3: Treppe auf Vierteln, oben Stacheln, Sprung hinab')
def kE3(b):
    b.UP(0, 1); b.UP(2, 1); b.UP(4, 1); b.S(7, 2); b.DS(10, 5, 1)


@sec(1, 1, 'Takt 4: Stacheln, Feder auf den Turm, Sprung hinab über Stacheln')
def kE4(b):
    b.S(0, 2); b.PAD(5, 3); b.DS(10, 4, 1)


@sec(1, 1, 'Takt 5: Stacheln, zwei Gruben auf Vierteln')
def kE5(b):
    b.S(4, 2); b.GAP(8, 3); b.GAP(12, 3)


@sec(1, 1, 'Takt 6: Synkopen 3-3-2')
def kE6(b):
    b.S(0, 1); b.S(3, 2); b.UP(6, 1); b.S(8, 1); b.S(11, 2); b.DROP(1, 1)


@sec(1, 1, 'Takt 7: Synkopen mit Grube und Stufen')
def kE7(b):
    b.GAP(1, 4); b.S(4, 3); b.UP(7, 1); b.UP(9, 1); b.DS(12, 4, 1)


@sec(1, 1, 'Takt 8: Gruben auf den Achteln dazwischen')
def kE8(b):
    b.GAP(3, 3); b.GAP(7, 4); b.S(12, 2)


@sec(1, 1, 'Schluss: drei Stacheln auf dem Kick, Auslauf')
def kE9(b):
    b.S(0, 3)


# ---------------------------------------------------------------- Level 2 FEDERN
@sec(2, 1, 'Feder einfach mitnehmen, sie trägt über die Stacheln')
def kG1(b):
    b.S(4, 1); b.PADOVER(8, 3)


@sec(2, 1, 'Feder auf den Turm, hinab, Stacheln')
def kG2(b):
    b.PAD(2, 3); b.DROP(1, 6); b.S(12, 2)


@sec(2, 1, 'Federn in Folge über Stachelfelder')
def kG3(b):
    b.PADOVER(2, 2); b.PADOVER(6, 3); b.PADOVER(10, 3)


@sec(2, 1, 'Feder auf die Mauer, oben Stachel, Sprung hinab über Stacheln')
def kG4(b):
    b.PAD(1, 2); b.S(5, 1); b.DS(9, 3, 1)


@sec(2, 1, 'Feder unter der Decke: drüberspringen, sonst Kopfstoß')
def kG5(b):
    b.S(2, 1); b.FLAT(2); b.CEIL(3); b.SPR(6, 1); b.FLAT(2); b.CEIL(0); b.S(11, 2)


@sec(2, 1, 'auf die Feder springen, nur so kommt man auf den hohen Turm')
def kG6(b):
    b.S(1, 1); b.JUMPON(5, 5); b.DROP(1, 4); b.S(12, 1)


@sec(2, 1, 'Feder unter der Decke, dann wieder auf die Feder springen')
def kG7(b):
    b.FLAT(2); b.CEIL(3); b.SPR(2, 1); b.FLAT(2); b.CEIL(0); b.JUMPON(7, 5); b.DROP(1, 3)


@sec(2, 1, 'Schluss: Feder auf die Mauer, Federn unter der Decke')
def kG8(b):
    b.PAD(1, 3); b.DROP(1, 4); b.FLAT(2); b.CEIL(3); b.SPR(8, 1); b.SPR(12, 1); b.FLAT(2); b.CEIL(0)


# ---------------------------------------------------------------- Level 3 WOLKEN
# Führt die gelben Kugeln ein, Thema Luftschloss: kaum Boden, schwebende Inseln, lange Gruben.
# Drücke liegen mindestens zwei Achtel auseinander (im Takt wird die Taste auf einem Achtel
# gedrückt und frühestens auf dem nächsten losgelassen). Höhen der Kugeln: zwei Achtel nach
# einem Absprung liegt sie etwa auf Absprunghöhe, eine Kette steigt dann leicht an; nach einer
# Feder liegt sie hoch, wer von einer Kante fällt, trifft sie tief.
@sec(3, 1, 'erste Kugel über einer kurzen Grube, zweimal')
def kH1(b):
    b.AIR(4, [6]); b.AIR(10, [12])


@sec(3, 1, 'längere Grube mit zwei Kugeln, dann wieder eine')
def kH2(b):
    b.AIR(2, [4, 6]); b.AIR(10, [12])


@sec(3, 1, 'Kugelkette hinauf auf eine Insel, Sprung hinab')
def kH3(b):
    b.AIR(0, [2, 4, 6, 8], land=3); b.AIR(12, [], land=1)


@sec(3, 1, 'Inseln: mit Kugel auf die erste, höher auf die zweite, hinab')
def kH4(b):
    b.AIR(0, [2], land=2); b.AIR(6, [8], land=3); b.AIR(12, [], land=1)


@sec(3, 1, 'Feder, dann Kugel hoch oben')
def kH5(b):
    b.AIR(2, [4], take='pad'); b.AIR(10, [12])


@sec(3, 1, 'hoch und tief: Feder und Kugel auf die Insel, über die Kante zur tiefen Kugel')
def kH6(b):
    b.AIR(1, [3], take='pad', land=3); b.AIR(8, [9], take='walk', land=1)


@sec(3, 1, 'Stacheln auf den Inseln')
def kH7(b):
    b.AIR(0, [2], land=2); b.S(5, 1); b.AIR(8, [10], land=1); b.S(13, 1)


@sec(3, 1, 'Kugel unter der Wolke auslassen, sonst Kopfstoß')
def kH8(b):
    b.AIR(0, [2, 4, ('x', 6)]); b.AIR(10, [12])


@sec(3, 1, 'Schluss: Feder, Kugel, Stachel auf der Insel, Kugel, Wolken-Kugel auslassen')
def kH9(b):
    b.AIR(1, [3], take='pad', land=2); b.S(6, 1); b.AIR(9, [11, ('x', 13)])


class KB(LB):
    """Bausteine für KOPFUEBER: Rückweg-Portale über der Grube, Loch in der Decke."""

    def GNP(self, e8, gaps=range(0, 30)):
        """Von der Decke ins Portal N springen (Reihe c+1, c+2), bis dorthin Grube, danach Boden."""
        # Zur Prüfung endet die Decke hinter dem Portal: ohne Druck fällt man hinaus, der Druck
        # ist also nötig (sonst läge N womöglich direkt hinter G im Steigflug).
        c = self.c
        self.place(e8, lambda: [put(put(env(0, c), c + 1, 'N'), c + 2, 'N')], 1, 0, gaps,
                   hz=90, want=lambda r: r.grav > 0)
        self.c = c

    def NWP(self):
        """Portal N an der Decke zum Durchlaufen (keine Taste), bis dorthin Grube, danach Boden."""
        c = self.c
        self.cols.append(put(put(env(0, c), c, 'N'), c + 1, 'N'))
        self.h = 1

    def HOLE(self, e8, n, gaps=range(0, 30)):
        """Loch in der Decke (kopfüber): Absprung auf Achtel e8, sonst fällt man hinaus."""
        h = self.h
        self.place(e8, lambda: [env(h, 0)] * n, h, self.c, gaps)


# ---------------------------------------------------------------- Level 4 KOPFUEBER
# Führt die Schwerkraft-Portale ein. Man springt in die Portale hinein: G (nach oben) liegt in
# Reihe 3-4 und ist nur per Sprung erreichbar, N (zurück) in Reihe 2-3, von der Decke aus per
# Sprung "nach unten". Unter jeder Kopfüber-Strecke liegt eine lange Grube bis zum Rückweg-Portal,
# Unten-Bleiben scheitert also. Erst ein Portal mit langer, ruhiger Decke und einem Rückweg zum
# Durchlaufen, dann Stacheln an der Decke, Rückweg per Sprung, Wechsel Boden/Decke, Zickzack,
# Loch in der Decke; keine Weggabelungen.
@sec(4, 1, 'erstes Portal: hineinspringen, lange Decke, zurück durchs Portal an der Decke')
def kK1(b):
    b.CEIL(1); b.FLAT(1); b.GUP(2, below=0); b.FLAT(20); b.NWP(); b.FLAT(2); b.CEIL(0)


@sec(4, 1, 'Stacheln an der Decke: kopfüber darüber springen')
def kK2(b):
    b.CEIL(1); b.FLAT(1); b.GUP(2, below=0); b.V(6, 1); b.V(10, 2); b.FLAT(3); b.NWP(); b.FLAT(2)
    b.CEIL(0)


@sec(4, 1, 'Rückweg-Portal: von der Decke nach unten hineinspringen')
def kK3(b):
    b.CEIL(1); b.FLAT(1); b.GUP(2, below=0); b.V(6, 1); b.GNP(10); b.FLAT(2); b.CEIL(0); b.S(13, 1)


@sec(4, 2, 'Decke und Boden im Wechsel')
def kK4(b):
    b.CEIL(1); b.FLAT(1); b.GUP(2, below=0); b.V(6, 1); b.V(10, 2); b.GNP(14)
    b.S(B(1, 2), 1); b.GUP(B(1, 5), below=0); b.V(B(1, 9), 1); b.GNP(B(1, 12)); b.FLAT(2); b.CEIL(0)


@sec(4, 1, 'Zickzack: schnell hinauf und hinab')
def kK5(b):
    b.CEIL(1); b.FLAT(1); b.GUP(1, below=0); b.GNP(5); b.GUP(9, below=0); b.GNP(13); b.FLAT(2)
    b.CEIL(0)


@sec(4, 1, 'Loch in der Decke: abspringen, sonst fällt man hinaus')
def kK6(b):
    b.CEIL(1); b.FLAT(1); b.GUP(2, below=0); b.HOLE(6, 3); b.V(10, 1); b.GNP(13); b.FLAT(2); b.CEIL(0)


@sec(4, 2, 'Schluss: Stacheln und Löcher an der Decke, Wechsel Boden/Decke')
def kK7(b):
    b.CEIL(1); b.FLAT(1); b.GUP(1, below=0); b.V(4, 2); b.HOLE(7, 3); b.V(10, 1); b.GNP(13)
    b.S(B(1, 1), 2); b.GUP(B(1, 4), below=0); b.HOLE(B(1, 7), 2); b.V(B(1, 10), 2); b.GNP(B(1, 13))
    b.FLAT(2); b.CEIL(0)


class WB(KB):
    """Bausteine für WENDE: blaue Ringe (b) drehen die Schwerkraft mitten in der Luft um."""

    def RING(self, e8, events, take='ground', mid=(0, 1), after=None, hz=70, nb=4, nc=3):
        """Ringe auf den Achteln in events ((Achtel, 'b' oder 'o')), danach Landung.
        take: 'ground' der erste Ring wird am Boden (oder an der Decke) laufend berührt, der
        Boden endet kurz dahinter; 'jump' Absprung auf Achtel e8 vom Boden oder der Decke.
        mid: (Boden, Decke) unter dem Flug, after: (Boden, Decke) ab der Landung."""
        T = 15 * e8
        after = after or mid
        cur0, midc, aft = env(self.h, self.c), env(*mid), env(*after)
        snap = self.snapshot(T)
        n0 = len(self.presses)
        ev = sorted(events)
        bases = []
        if take == 'ground':
            _, _, r, _ = run(self.cols + [cur0] * 200, self.presses, T, snap)
            pc = (r.x + PSIZE - 1) // TSUB
            for cc in range(0, 40):
                edge = len(self.cols) + cc
                if pc <= edge <= pc + 4:
                    bases.append((0, cc, self.cols + [cur0] * cc + [midc] * 150, list(self.presses),
                                  len(self.cols) - 1))
        else:
            for cc in range(0, 40):
                cur = self.cols + [cur0] * cc + [midc] * 150
                _, _, r, _ = run(cur, self.presses, T, snap)
                if not r.grounded: continue
                ps = self.presses + [(T, HOLD)]
                if run(cur, ps, T + 20, snap)[0] != 'alive': continue
                lo, hi = window(cur, ps, len(ps) - 1, T + 20, snap)
                bases.append((min(lo, hi, 4), cc, cur, ps, len(self.cols) + cc))
            bases.sort(key=lambda b: -b[0])
            bases = bases[:nb]
        assert bases, (self.name, 'kein Absprung', e8)
        best = None
        why = {}

        def leaf(cur, ps, rcols):
            nonlocal best
            last = 15 * ev[-1][0]
            _, _, _, tr = run(cur, ps, last + 200, snap, trace=True)
            g = next((gr for (t, x, y, gd, gr) in tr if t >= last + E.ORB_BUFFER), None)
            if g is None:
                why['tot'] = why.get('tot', 0) + 1; return
            if g > 0:
                if not after[0]: return
                lvl = (ROWS - after[0]) * TSUB
                tc = next((tt for tt in tr if tt[0] > last and tt[2] + PSIZE >= lvl), None)
                same = mid[0] == after[0]
            else:
                if not after[1]: return
                lvl = after[1] * TSUB
                tc = next((tt for tt in tr if tt[0] > last and tt[2] <= lvl), None)
                same = mid[1] == after[1]
            if tc is None:
                why['keine Landung'] = why.get('keine Landung', 0) + 1; return
            hz2 = last + hz
            offs = (0,) if same and mid == after else (0, 1, 2, 3)
            for off in offs:
                e = (tc[1] + PSIZE - 1) // TSUB - off
                if any(c >= e for c in rcols): continue
                trial = cur[:e] + [aft] * 60
                e1, _, r1, _ = run(trial, ps, hz2, snap)
                if e1 != 'alive' or not r1.grounded or r1.grav != g:
                    why['Landung tot'] = why.get('Landung tot', 0) + 1; continue
                if any(run(trial, ps[:q] + ps[q + 1:], hz2, snap)[0] != 'dead' for q in range(n0, len(ps))):
                    why['Druck unnötig'] = why.get('Druck unnötig', 0) + 1; continue
                ws = [window(trial, ps, q, hz2, snap) for q in range(n0, len(ps))]
                if take == 'jump': ws[0] = (min(ws[0][0], 4), ws[0][1])
                sc = (min(min(w) for w in ws), -max(abs(a - b) for a, b in ws), -e)
                if best is None or sc > best[0]:
                    best = (sc, trial[:e], ps, ws, g)

        def rec(cur, ps, k, pitc, rcols):
            if k == len(ev):
                leaf(cur, ps, rcols); return
            e8k, kind = ev[k]
            To = 15 * e8k
            _, _, r, _ = run(cur, ps, To, snap)
            c0, r0 = round(r.x / TSUB), round(r.y / TSUB)
            cand = []
            for oc in (c0 - 1, c0, c0 + 1, c0 + 2):
                for orow in (r0 - 1, r0, r0 + 1):
                    if orow < 1 or orow > 6 or oc <= pitc: continue
                    if cur[oc][orow] != '.': continue
                    trial = list(cur); trial[oc] = put(trial[oc], orow, kind)
                    ps2 = ps + [(To, HOLD)]
                    # vorläufig ab dem Ring schon die Umgebung nach der Landung (sonst fiele
                    # man nach dem Umdrehen ohne Boden aus dem Bild)
                    loc = [aft if j > pitc and col == midc else col for j, col in enumerate(trial)]
                    if run(loc, ps2, To + 25, snap)[0] != 'alive': continue
                    lo, hi = window(loc, ps2, len(ps2) - 1, To + 25, snap, maxd=8)
                    cand.append((min(lo, hi), trial, ps2, oc))
            if not cand: why['kein Ring %d' % e8k] = why.get('kein Ring %d' % e8k, 0) + 1
            cand.sort(key=lambda x: -x[0])
            for _, trial, ps2, oc in cand[:nc]:
                rec(trial, ps2, k + 1, pitc, rcols + [oc])

        for _, cc, cur, ps, pitc in bases:
            rec(cur, ps, 0, pitc, [])
        assert best, (self.name, 'Ringe passen nicht', e8, events, why)
        self.cols, self.presses = best[1], best[2]
        self.h, self.c = after
        self.report.append((e8, take, events, best[3]))

    def UPR(self, e8, c=1):
        """Blauer Ring am Boden: im Laufen drücken, hinauf an die Decke, darunter Grube."""
        self.RING(e8, [(e8, 'b')], 'ground', mid=(0, c))

    def DNR(self, e8):
        """Blauer Ring an der Decke: kopfüber im Laufen drücken, hinab auf den Boden."""
        self.RING(e8, [(e8, 'b')], 'ground', mid=(0, 0), after=(1, 0))


# ---------------------------------------------------------------- Level 5 WENDE
# Führt die blauen Ringe ein: Druck beim Berühren dreht die Schwerkraft um, mitten in der Luft,
# ohne Portal. Unter jeder Strecke an der Decke liegt eine Grube, über jeder Strecke am Boden
# nach einem Ring hinab fehlt die Decke: Unten- oder Oben-Bleiben scheitert. Steigerung: erster
# Ring am Boden mit Decke darüber (zurück durchs Portal), Ring hinauf und wieder hinab, Ringe
# über Gruben (abspringen, im Flug drücken), gelb und blau im Wechsel, Deckenstacheln zwischen
# den Ringen, Ping-Pong zwischen Boden und Decke, zum Schluss alles dicht im Abstand von zwei
# Achteln. Drücke mindestens zwei Achtel auseinander.
@sec(5, 1, 'erster blauer Ring: hinauf an die Decke, zurück durchs Portal')
def kW1(b):
    b.CEIL(1); b.FLAT(1); b.UPR(4); b.FLAT(18); b.NWP(); b.FLAT(2); b.CEIL(0)


@sec(5, 1, 'blauer Ring hinauf, blauer Ring zurück nach unten')
def kW2(b):
    b.CEIL(1); b.FLAT(1); b.UPR(2); b.DNR(8); b.S(12, 1)


@sec(5, 1, 'blaue Ringe über Gruben: abspringen, im Flug drücken')
def kW3(b):
    b.CEIL(1); b.FLAT(1); b.RING(1, [(3, 'b')], 'jump', mid=(0, 1))
    b.RING(7, [(9, 'b')], 'jump', mid=(0, 0), after=(1, 0)); b.S(13, 1)


@sec(5, 1, 'gelb und blau im Wechsel')
def kW4(b):
    b.CEIL(1); b.FLAT(1); b.RING(0, [(2, 'o'), (4, 'b')], 'jump', mid=(0, 1))
    b.RING(7, [(9, 'o'), (11, 'b')], 'jump', mid=(0, 0), after=(1, 0))


@sec(5, 1, 'Deckenstacheln zwischen den Ringen')
def kW5(b):
    b.CEIL(1); b.FLAT(1); b.UPR(1); b.V(5, 1); b.V(8, 2); b.DNR(11)


@sec(5, 2, 'Ping-Pong: blaue Ringe im Wechsel an Boden und Decke')
def kW6(b):
    b.UPR(2); b.DNR(5); b.UPR(8); b.DNR(11); b.UPR(14); b.DNR(B(1, 1)); b.S(B(1, 5), 1)
    b.UPR(B(1, 8)); b.V(B(1, 11), 1); b.DNR(B(1, 13))


@sec(5, 2, 'Schluss: Sprung und Ring, gelb und blau, dichtes Ping-Pong mit Stacheln')
def kW7(b):
    b.CEIL(1); b.FLAT(1); b.RING(0, [(2, 'b')], 'jump', mid=(0, 1)); b.V(4, 1)
    b.RING(7, [(9, 'o'), (11, 'b')], 'jump', mid=(0, 0), after=(1, 0)); b.S(14, 1)
    b.UPR(B(1, 0)); b.DNR(B(1, 2)); b.UPR(B(1, 4)); b.V(B(1, 6), 2); b.DNR(B(1, 9))
    b.UPR(B(1, 11)); b.DNR(B(1, 13))


def build(name, f, lvl=0):
    b = {3: AB, 4: KB, 5: WB}.get(lvl, LB)(name)
    f(b)
    bars = b.finish()
    ws = verify(name, b.cols, b.presses)
    return b, bars, ws


if __name__ == '__main__':
    want = set(sys.argv[1:])
    out = []
    for name, lvl, nbars, note, f in SECTIONS:
        if want and name not in want: continue
        try:
            b, bars, ws = build(name, f, lvl)
        except AssertionError as e:
            print(name, 'FEHLER', e); continue
        print('%s Level %d, %d Takt(e) (soll %d), %d Spalten: %s' % (name, lvl, bars, nbars, len(b.cols), note))
        print('   Drücke (Achtel):', [p // 15 for p, _ in b.presses], 'Fenster:', ws)
        print('   ', b.report)
        for r in range(ROWS): print('   ' + ''.join(c[r] for c in b.cols))
        out.append(E.emit(name, note, b.cols))
    if not want:
        print('geschrieben:', OUT_LEVELS)
        with open(OUT_LEVELS, 'w') as fh:
            fh.write('\n'.join(out) + '\n')
