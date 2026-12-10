// SPRUNG: Jedes Level und jeder Endlos-Abschnitt muss mit der Spielphysik lösbar sein.
// Breitensuche über alle Ticks, pro Tick Taste gehalten oder nicht; gleiche Zustände
// werden zusammengelegt.
#include <algorithm>
#include <cstring>
#include <set>
#include <tuple>
#include <vector>

#include "doctest.h"
#include "levels.h"
#include "physics.h"

using namespace sprung;

namespace {

using Key = std::tuple<int32_t, int32_t, int, int, int, int, int, int>;
Key key(const Runner& r) {
  return {r.y, r.vy, r.grav, r.grounded, r.prevHeld, r.buf, r.usedCol, r.usedRow};
}

// Liefert die Zahl der Ticks bis ins Ziel, -1 wenn unlösbar; reached = weiteste Spalte.
// Mit k > 1 darf sich die Taste nur alle k Ticks ändern (Versatz phase): so ist
// geprüft, dass kein Level bildgenaues Drücken verlangt.
// noFlip: Zustände mit umgedrehter Schwerkraft verwerfen ("unten bleiben").
int solve(const LevelMap& m, int& reached, int k = 1, int phase = 0, bool noFlip = false) {
  reached = 0;
  Runner start;
  start.reset();
  std::vector<Runner> layer{start};
  const int maxTicks = m.length() * TSUB / SPEED + 10;
  for (int t = 0; t < maxTicks && !layer.empty(); ++t) {
    std::set<Key> seen;
    std::vector<Runner> next;
    for (const Runner& r : layer)
      for (int h = 0; h < 2; ++h) {
        if ((t + phase) % k && (h != 0) != r.prevHeld) continue;
        Runner n = r;
        const Event e = n.step(m, h != 0, m.length());
        if (e == Event::Finish) return t + 1;
        if (e == Event::Dead || (noFlip && n.grav < 0)) continue;
        if (seen.insert(key(n)).second) next.push_back(n);
        if (n.col() > reached) reached = n.col();
      }
    layer.swap(next);
  }
  return -1;
}

// Lösbar nur über die Decke: ins Ziel zählt nur, wer unterwegs kopfüber war.
// k und phase wie bei solve().
bool solveFlipped(const LevelMap& m, int k = 1, int phase = 0) {
  struct St { Runner r; bool flipped; };
  St start{};
  start.r.reset();
  std::vector<St> layer{start};
  const int maxTicks = m.length() * TSUB / SPEED + 10;
  for (int t = 0; t < maxTicks && !layer.empty(); ++t) {
    std::set<std::pair<Key, bool>> seen;
    std::vector<St> next;
    for (const St& st : layer)
      for (int h = 0; h < 2; ++h) {
        if ((t + phase) % k && (h != 0) != st.r.prevHeld) continue;
        St n = st;
        const Event e = n.r.step(m, h != 0, m.length());
        n.flipped = n.flipped || n.r.grav < 0;
        if (e == Event::Finish) {
          if (n.flipped) return true;
          continue;
        }
        if (e == Event::Dead) continue;
        if (seen.insert({key(n.r), n.flipped}).second) next.push_back(n);
      }
    layer.swap(next);
  }
  return false;
}

// Gibt es einen Lauf, der nach 'ticks' Ticks wieder im Ausgangszustand ist (am Boden,
// Schwerkraft nach unten, Taste los)? Taste nur alle k Ticks änderbar.
bool endsCalm(const LevelMap& m, int ticks, int k) {
  Runner start;
  start.reset();
  std::vector<Runner> layer{start};
  for (int t = 0; t < ticks && !layer.empty(); ++t) {
    std::set<Key> seen;
    std::vector<Runner> next;
    for (const Runner& r : layer)
      for (int h = 0; h < 2; ++h) {
        if (t % k && (h != 0) != r.prevHeld) continue;
        Runner n = r;
        if (n.step(m, h != 0, 0) == Event::Dead) continue;
        if (seen.insert(key(n)).second) next.push_back(n);
      }
    layer.swap(next);
  }
  for (const Runner& r : layer)
    if (r.grounded && r.grav > 0 && r.y == (ROWS - 2) * TSUB && r.vy == 0 && !r.prevHeld) return true;
  return false;
}

// Endlos-Abschnitte wie im Spiel: ab Spalte 0 (davor nichts, die Figur steht wie am
// Taktanfang), dahinter etwas Boden.
const Seg kRunOut{{"........", "........", "........", "........", "........", "........",
                   "........", "########"}};
LevelMap chunkMap(const Seg** segs, int n, Level& lv) {
  lv = Level{"", "", segs, uint8_t(n), 0, 0, 0, 0};
  LevelMap m;
  m.load(lv);
  return m;
}

constexpr int EIGHTH = 15;  // Ticks pro Achtel (game.cpp, music())

bool checkRows(const Seg& s) {
  const size_t w = std::strlen(s.rows[0]);
  for (const char* row : s.rows)
    if (std::strlen(row) != w) return false;
  return true;
}

// Breitensuche wie solve() (Taste jeden Tick frei) mit zwei Prüfungen je Schritt:
// drop(vorher, nachher) verwirft den Übergang, mark(vorher, nachher) markiert den Lauf.
// Mit needMark zählt im Ziel nur ein markierter Lauf.
template <class Drop, class Mark>
bool solveIf(const LevelMap& m, Drop drop, Mark mark, bool needMark) {
  struct St { Runner r; bool marked; };
  St start{};
  start.r.reset();
  std::vector<St> layer{start};
  const int maxTicks = m.length() * TSUB / SPEED + 10;
  for (int t = 0; t < maxTicks && !layer.empty(); ++t) {
    std::set<std::pair<Key, bool>> seen;
    std::vector<St> next;
    for (const St& st : layer)
      for (int h = 0; h < 2; ++h) {
        St n = st;
        const Event e = n.r.step(m, h != 0, m.length());
        if (e == Event::Dead || drop(st.r, n.r)) continue;
        n.marked = n.marked || mark(st.r, n.r);
        if (e == Event::Finish) {
          if (n.marked || !needMark) return true;
          continue;
        }
        if (seen.insert({key(n.r), n.marked}).second) next.push_back(n);
      }
    layer.swap(next);
  }
  return false;
}

// Hat dieser Schritt eine Feder ausgelöst? (usedAt wird beim Auslösen auf ticks gesetzt)
bool firedPad(const LevelMap& m, const Runner& n) {
  return n.usedAt == n.ticks && m.at(n.usedCol, n.usedRow) == '=';
}

// Hat dieser Schritt eine Kugel benutzt?
bool firedOrb(const LevelMap& m, const Runner& n) {
  return n.usedAt == n.ticks && m.at(n.usedCol, n.usedRow) == 'o';
}

// Hat dieser Schritt einen blauen Ring benutzt?
bool firedRing(const LevelMap& m, const Runner& n) {
  return n.usedAt == n.ticks && m.at(n.usedCol, n.usedRow) == 'b';
}

int levelIndex(const char* nameDe) {
  for (int i = 0; i < kLevelCount; ++i)
    if (std::strcmp(kLevels[i].nameDe, nameDe) == 0) return i;
  return -1;
}

}  // namespace

TEST_CASE("sprung: Abschnitte haben gleich lange Zeilen") {
  for (int i = 0; i < kLevelCount; ++i)
    for (int j = 0; j < kLevels[i].count; ++j) {
      CAPTURE(i);
      CAPTURE(j);
      CHECK(checkRows(*kLevels[i].segs[j]));
    }
  for (int i = 0; i < kLevelCount; ++i) CHECK(kLevels[i].count <= MAX_SEGS);
  for (int i = 0; i < kLevelCount; ++i) CHECK(kLevels[i].tune < kTuneCount);
}

TEST_CASE("sprung: ohne Sprung stirbt man in jedem Level") {
  for (int i = 0; i < kLevelCount; ++i) {
    LevelMap m;
    m.load(kLevels[i]);
    Runner r;
    r.reset();
    Event e = Event::None;
    for (int t = 0; t < 100000 && e == Event::None; ++t) e = r.step(m, false, m.length());
    CAPTURE(i);
    CHECK(e == Event::Dead);
  }
}

TEST_CASE("sprung: jedes Level ist lösbar") {
  for (int i = 0; i < kLevelCount; ++i) {
    LevelMap m;
    m.load(kLevels[i]);
    int reached = 0;
    const int ticks = solve(m, reached);
    CAPTURE(kLevels[i].nameDe);
    CAPTURE(reached);
    CHECK(ticks > 0);
  }
}

TEST_CASE("sprung: Level und Abschnitte brauchen kein bildgenaues Timing") {
  constexpr int K = 4;  // Taste nur alle 4 Ticks (ca. 67 ms) änderbar
  for (int i = 0; i < kLevelCount; ++i) {
    LevelMap m;
    m.load(kLevels[i]);
    for (int p = 0; p < K; ++p) {
      int reached = 0;
      CAPTURE(kLevels[i].nameDe);
      CAPTURE(p);
      const int ticks = solve(m, reached, K, p);
      CAPTURE(reached);
      CHECK(ticks > 0);
    }
  }
  for (int i = 0; i < kChunkCount; ++i) {
    const Seg* segs[] = {kChunks[i].seg, &kRunOut};
    Level lv;
    const LevelMap m = chunkMap(segs, 2, lv);
    for (int p = 0; p < K; ++p) {
      int reached = 0;
      CAPTURE(i);
      CAPTURE(p);
      CHECK(solve(m, reached, K, p) > 0);
    }
  }
}

// Taktfeste Level: alle Abschnitte 1 oder 2 Takte breit, jeder Druck auf einem Achtel.
const char* const kBarLevels[] = {"AUFTAKT", "FEDERN", "WOLKEN", "KOPFUEBER", "WENDE"};

TEST_CASE("sprung: alle Level sind im Takt der Musik lösbar") {
  // Die Musik macht alle 15 Ticks einen Achtel-Schritt (game.cpp, music()), beginnend mit
  // dem ersten Tick des Versuchs. Darf die Taste nur auf Achteln wechseln (drücken auf
  // einem, loslassen frühestens auf dem nächsten), müssen die Level trotzdem lösbar sein.
  for (const char* name : kBarLevels) {
    const int idx = levelIndex(name);
    INFO(name);
    REQUIRE(idx >= 0);
    LevelMap m;
    m.load(kLevels[idx]);
    int reached = 0;
    const int ticks = solve(m, reached, EIGHTH, 0);
    CAPTURE(reached);
    CHECK(ticks > 0);
    // Gegenprobe: in AUFTAKT geht es um ein halbes Achtel versetzt (zwischen den Schlägen)
    // nicht. Die anderen Level haben großzügigere Zeitfenster, dort gilt das nicht.
    if (std::strcmp(name, "AUFTAKT") == 0) CHECK(solve(m, reached, EIGHTH, 7) < 0);
  }
}

namespace {
// Übergangsregel der Endlos-Abschnitte für einen Abschnitt (Endlos oder taktfestes Level).
void checkBarSeg(const Seg& s) {
  REQUIRE(checkRows(s));
  const int w = segWidth(s);
  CHECK((w == 45 || w == 90));
  CHECK(w <= MAX_CHUNK_W);  // sonst überschreibt der Endlos-Puffer sichtbare Spalten
  // Anfang und Ende auf Bodenhöhe: erste und letzte Spalte Boden, darüber frei
  for (int r = 0; r < ROWS; ++r) {
    CAPTURE(r);
    CHECK(s.rows[r][0] == (r == ROWS - 1 ? '#' : '.'));
    CHECK(s.rows[r][w - 1] == (r == ROWS - 1 ? '#' : '.'));
  }
  const Seg* segs[] = {&s, &kRunOut};
  Level lv;
  const LevelMap m = chunkMap(segs, 2, lv);
  int reached = 0;
  // Taste wechselt nur auf Achteln (drücken auf einem, loslassen frühestens auf dem nächsten)
  CHECK(solve(m, reached, EIGHTH, 0) > 0);
  CAPTURE(reached);
  // Übergangsregel: am Ende des Abschnitts steht die Figur wieder ruhig am Boden
  CHECK(endsCalm(m, w * 16 / 3, EIGHTH));
}
}  // namespace

TEST_CASE("sprung: alle Level bestehen aus taktfesten Abschnitten") {
  CHECK(sizeof kBarLevels / sizeof *kBarLevels == size_t(kLevelCount));
  // Jeder Abschnitt erfüllt die Übergangsregel der Endlos-Abschnitte, damit der Endlos-Modus
  // sie später übernehmen kann.
  for (const char* name : kBarLevels) {
    const int idx = levelIndex(name);
    INFO(name);
    REQUIRE(idx >= 0);
    for (int j = 0; j < kLevels[idx].count; ++j) {
      CAPTURE(j);
      checkBarSeg(*kLevels[idx].segs[j]);
    }
  }
}

TEST_CASE("sprung: FEDERN verlangt Überspringen und Draufspringen") {
  const int idx = levelIndex("FEDERN");
  REQUIRE(idx >= 0);
  const Level& lv = kLevels[idx];
  int ceilingPads = 0, jumpOn = 0;
  for (int j = 0; j < lv.count; ++j) {
    CAPTURE(j);
    const Seg& s = *lv.segs[j];
    const Seg* segs[] = {&s, &kRunOut};
    Level one;
    const LevelMap m = chunkMap(segs, 2, one);
    const auto none = [](const Runner&, const Runner&) { return false; };
    // Federn unter einer Decke: wer sie auslöst, stößt sich den Kopf, kein Lauf kommt durch.
    for (int c = 0; c < segWidth(s); ++c)
      for (int r = 1; r < ROWS; ++r) {
        if (s.rows[r][c] != '=') continue;
        bool ceiling = false;
        for (int rr = 0; rr < r; ++rr) ceiling = ceiling || solid(s.rows[rr][c]);
        if (!ceiling) continue;
        ++ceilingPads;
        CAPTURE(c);
        const auto hit = [&](const Runner&, const Runner& n) {
          return firedPad(m, n) && n.usedCol == c && n.usedRow == r;
        };
        CHECK_FALSE(solveIf(m, none, hit, true));
      }
    // Draufspringen: ist eine Feder nur vom Boden aus erlaubt (vorher am Boden), ist der
    // Abschnitt unlösbar, obwohl er sonst lösbar ist.
    const auto fromAir = [&](const Runner& p, const Runner& n) {
      return firedPad(m, n) && !p.grounded;
    };
    REQUIRE(solveIf(m, none, none, false));
    if (!solveIf(m, fromAir, none, false)) ++jumpOn;
  }
  CHECK(ceilingPads == 4);  // je eine in Abschnitt 5 und 7, zwei im Schluss
  CHECK(jumpOn == 2);       // Abschnitt 6 und 7
}

TEST_CASE("sprung: WOLKEN braucht die Kugeln, Kugeln unter Wolken sind tödlich") {
  const int idx = levelIndex("WOLKEN");
  REQUIRE(idx >= 0);
  const Level& lv = kLevels[idx];
  const auto none = [](const Runner&, const Runner&) { return false; };
  {
    LevelMap m;
    m.load(lv);
    const auto orb = [&](const Runner&, const Runner& n) { return firedOrb(m, n); };
    REQUIRE(solveIf(m, none, none, false));
    CHECK_FALSE(solveIf(m, orb, none, false));  // ganz ohne Kugeln geht es nicht
  }
  int orbs = 0, fatal = 0;
  for (int j = 0; j < lv.count; ++j) {
    CAPTURE(j);
    const Seg& s = *lv.segs[j];
    const Seg* segs[] = {&s, &kRunOut};
    Level one;
    const LevelMap m = chunkMap(segs, 2, one);
    // jeder Abschnitt hat Kugeln und ist ohne sie unlösbar
    const auto orb = [&](const Runner&, const Runner& n) { return firedOrb(m, n); };
    REQUIRE(solveIf(m, none, none, false));
    CHECK_FALSE(solveIf(m, orb, none, false));
    // Jede Kugel wird entweder von einem Lauf ins Ziel benutzt, oder ihre Benutzung ist immer
    // tödlich (Kugel zum Auslassen, darüber eine Wolke).
    for (int c = 0; c < segWidth(s); ++c)
      for (int r = 0; r < ROWS; ++r) {
        if (s.rows[r][c] != 'o') continue;
        ++orbs;
        const auto hit = [&](const Runner&, const Runner& n) {
          return firedOrb(m, n) && n.usedCol == c && n.usedRow == r;
        };
        if (!solveIf(m, none, hit, true)) {
          ++fatal;
          CAPTURE(c);
          CAPTURE(r);
          bool cloud = false;  // Block darüber
          for (int rr = 0; rr < r; ++rr)
            for (int cc = c - 1; cc <= c + 2; ++cc) cloud = cloud || solid(s.rows[rr][cc]);
          CHECK(cloud);
        }
      }
  }
  CHECK(orbs == 24);
  CHECK(fatal == 2);  // je eine in Abschnitt 8 und im Schluss
}

TEST_CASE("sprung: KOPFUEBER verlangt Sprünge an der Decke über die Deckenstacheln") {
  // Für jede Gruppe von Deckenstacheln 'v' (nebeneinander in einer Reihe): Ist kopfüber kein
  // Absprung von der Decke ab 6 Spalten davor bis zur letzten Stachel erlaubt, ist der
  // Abschnitt unlösbar. Die Stacheln lassen sich also weder im Flug vom Portal noch anders
  // umgehen, man muss an der Decke drücken.
  const int idx = levelIndex("KOPFUEBER");
  REQUIRE(idx >= 0);
  const Level& lv = kLevels[idx];
  const auto none = [](const Runner&, const Runner&) { return false; };
  const auto ceilJump = [](const Runner& p, const Runner& n) {
    return p.grav < 0 && p.grounded && n.grav < 0 && !n.grounded && n.vy > 0;
  };
  int groups = 0, sections = 0;
  for (int j = 0; j < lv.count; ++j) {
    CAPTURE(j);
    const Seg& s = *lv.segs[j];
    const Seg* segs[] = {&s, &kRunOut};
    Level one;
    const LevelMap m = chunkMap(segs, 2, one);
    REQUIRE(solveIf(m, none, none, false));
    bool spikes = false;
    for (const char* row : s.rows) spikes = spikes || std::strchr(row, 'v');
    if (!spikes) continue;
    // ohne jeden Absprung von der Decke unlösbar
    ++sections;
    CHECK_FALSE(solveIf(m, ceilJump, none, false));
    const int w = segWidth(s);
    for (int r = 0; r < ROWS; ++r)
      for (int c = 0; c < w; ++c) {
        if (s.rows[r][c] != 'v' || (c > 0 && s.rows[r][c - 1] == 'v')) continue;
        int c1 = c;
        while (c1 + 1 < w && s.rows[r][c1 + 1] == 'v') ++c1;
        ++groups;
        CAPTURE(c);
        const auto near = [&](const Runner& p, const Runner& n) {
          return ceilJump(p, n) && p.col() >= c - 6 && p.col() <= c1;
        };
        CHECK_FALSE(solveIf(m, near, none, false));
      }
  }
  CHECK(sections == 5);  // alle außer dem ersten Portal und dem Zickzack
  CHECK(groups == 10);
}

TEST_CASE("sprung: WENDE braucht die blauen Ringe") {
  // Jeder Abschnitt mit blauem Ring ist ohne Benutzung blauer Ringe unlösbar: unter jeder
  // Strecke an der Decke liegt eine Grube, über jeder Strecke am Boden nach einem Ring hinab
  // fehlt die Decke, Unten- oder Oben-Bleiben scheitert also.
  const int idx = levelIndex("WENDE");
  REQUIRE(idx >= 0);
  const Level& lv = kLevels[idx];
  const auto none = [](const Runner&, const Runner&) { return false; };
  int sections = 0, rings = 0;
  for (int j = 0; j < lv.count; ++j) {
    CAPTURE(j);
    const Seg& s = *lv.segs[j];
    int n = 0;
    for (const char* row : s.rows)
      for (const char* p = row; *p; ++p) n += *p == 'b';
    if (!n) continue;
    ++sections;
    rings += n;
    const Seg* segs[] = {&s, &kRunOut};
    Level one;
    const LevelMap m = chunkMap(segs, 2, one);
    const auto ring = [&](const Runner&, const Runner& r) { return firedRing(m, r); };
    REQUIRE(solveIf(m, none, none, false));
    CHECK_FALSE(solveIf(m, ring, none, false));
  }
  CHECK(sections == lv.count);  // jeder Abschnitt hat blaue Ringe
  CHECK(rings >= 2 * lv.count);
}

TEST_CASE("sprung: jeder Endlos-Abschnitt ist taktfest und lösbar") {
  // Ein Takt sind 16 Achtel zu 15 Ticks = 240 Ticks = genau 45 Spalten. Jeder Abschnitt ist
  // 1 oder 2 Takte breit und beginnt im Spiel daher auf einem Taktanfang, wie hier Spalte 0.
  REQUIRE(45 * TSUB == 16 * EIGHTH * SPEED);
  for (int i = 0; i < kChunkCount; ++i) {
    CAPTURE(i);
    CHECK(kChunks[i].tier <= 2);
    checkBarSeg(*kChunks[i].seg);
  }
}

TEST_CASE("sprung: Endlos-Abschnitte sind in jeder Reihenfolge im Takt lösbar") {
  // Jedes geordnete Paar ohne Lücke hintereinander, Taste nur auf Achteln.
  int bad = 0;
  for (int i = 0; i < kChunkCount; ++i)
    for (int j = 0; j < kChunkCount; ++j) {
      const Seg* segs[] = {kChunks[i].seg, kChunks[j].seg, &kRunOut};
      Level lv;
      const LevelMap m = chunkMap(segs, 3, lv);
      int reached = 0;
      if (solve(m, reached, EIGHTH, 0) < 0) {
        ++bad;
        CAPTURE(i);
        CAPTURE(j);
        CAPTURE(reached);
        CHECK(false);
      }
    }
  CHECK(bad == 0);
}

TEST_CASE("sprung: Schwerkraft-Portale sind nicht zu umgehen, Gabelungen haben zwei Wege") {
  // Jeder Abschnitt mit Portal muss ohne Umdrehen unlösbar sein, sonst kann man unten
  // bleiben. Ausnahme Gabelung (Seg::fork): dort muss jeder Weg für sich lösbar sein,
  // bei Endlos-Abschnitten auch mit der Taste nur auf Achteln.
  static Seg flat{{"....", "....", "....", "....", "....", "....", "....", "####"}};
  auto check = [](const Seg& s, bool endless) {
    bool portal = false;
    for (const char* row : s.rows) portal = portal || std::strchr(row, 'G');
    if (!portal) return;
    const Seg* segs[] = {endless ? &s : &flat, endless ? &kRunOut : &s, &flat};
    Level lv;
    const LevelMap m = chunkMap(segs, endless ? 2 : 3, lv);
    int reached = 0;
    CHECK(solve(m, reached) > 0);
    const int k = endless ? EIGHTH : 1;
    if (s.fork) {
      CHECK(solve(m, reached, k, 0, true) > 0);  // unten
      CHECK(solveFlipped(m, k, 0));              // oben
    } else {
      CHECK(solve(m, reached, 1, 0, true) < 0);
    }
  };
  for (int i = 0; i < kLevelCount; ++i)
    for (int j = 0; j < kLevels[i].count; ++j) {
      CAPTURE(kLevels[i].nameDe);
      CAPTURE(j);
      check(*kLevels[i].segs[j], false);
    }
  int forks = 0;
  for (int i = 0; i < kChunkCount; ++i) {
    CAPTURE(i);
    check(*kChunks[i].seg, true);
    forks += kChunks[i].seg->fork;
  }
  CHECK(forks > 0);
}

TEST_CASE("sprung: kein Tod direkt nach dem Umdrehen der Schwerkraft") {
  // Wer knapp im Fallen ins Portal kam, zerschellte früher am alten Boden (jetzt Decke).
  // Alle erreichbaren Zustände durchgehen: in den 8 Ticks nach einem Umdrehen stirbt niemand.
  // Umdrehen heißt hier jede Änderung von grav, also Portal oder blauer Ring.
  using FKey = std::tuple<int32_t, int32_t, int, int, int, int, int, int, int>;
  for (int i = 0; i < kLevelCount; ++i) {
    LevelMap m;
    m.load(kLevels[i]);
    struct St { Runner r; int sinceFlip; };
    St s{};
    s.r.reset();
    s.sinceFlip = 99;
    std::vector<St> layer{s};
    int bad = 0, badCol = -1;
    const int maxTicks = m.length() * TSUB / SPEED + 10;
    for (int t = 0; t < maxTicks && !layer.empty(); ++t) {
      std::set<FKey> seen;
      std::vector<St> next;
      for (const St& st : layer)
        for (int h = 0; h < 2; ++h) {
          St n = st;
          const int g0 = n.r.grav;
          const Event e = n.r.step(m, h != 0, m.length());
          n.sinceFlip = n.r.grav != g0 ? 0 : std::min(n.sinceFlip + 1, 99);
          if (e == Event::Dead) {
            if (n.sinceFlip <= 8) { ++bad; badCol = n.r.col(); }
            continue;
          }
          if (e == Event::Finish) continue;
          const FKey k{n.r.y, n.r.vy, n.r.grav, n.r.grounded, n.r.prevHeld, n.r.buf,
                       n.r.usedCol, n.r.usedRow, std::min(n.sinceFlip, 9)};
          if (seen.insert(k).second) next.push_back(n);
        }
      layer.swap(next);
    }
    CAPTURE(kLevels[i].nameDe);
    CAPTURE(badCol);
    CHECK(bad == 0);
  }
}
