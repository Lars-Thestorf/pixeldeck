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
bool solveFlipped(const LevelMap& m) {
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

bool checkRows(const Seg& s) {
  const size_t w = std::strlen(s.rows[0]);
  for (const char* row : s.rows)
    if (std::strlen(row) != w) return false;
  return true;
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
  static Seg flat{{"....", "....", "....", "....", "....", "....", "....", "####"}};
  for (int i = 0; i < kChunkCount; ++i) {
    const Seg* segs[] = {&flat, kChunks[i].seg, &flat};
    Level lv{"", "", segs, 3, 0, 0, 0, 0};
    LevelMap m;
    m.load(lv);
    for (int p = 0; p < K; ++p) {
      int reached = 0;
      CAPTURE(i);
      CAPTURE(p);
      CHECK(solve(m, reached, K, p) > 0);
    }
  }
}

TEST_CASE("sprung: TAKT ist im Takt der Musik lösbar") {
  // Die Musik macht alle 15 Ticks einen Achtel-Schritt (game.cpp, music()), beginnend mit
  // dem ersten Tick des Versuchs. Darf die Taste nur auf Achteln wechseln (drücken auf
  // einem, loslassen frühestens auf dem nächsten), muss TAKT trotzdem lösbar sein.
  int idx = -1;
  for (int i = 0; i < kLevelCount; ++i)
    if (std::strcmp(kLevels[i].nameDe, "TAKT") == 0) idx = i;
  REQUIRE(idx >= 0);
  LevelMap m;
  m.load(kLevels[idx]);
  int reached = 0;
  const int ticks = solve(m, reached, 15, 0);
  CAPTURE(reached);
  CHECK(ticks > 0);
  // Gegenprobe: um ein halbes Achtel versetzt (zwischen den Schlägen) geht es nicht.
  CHECK(solve(m, reached, 15, 7) < 0);
}

TEST_CASE("sprung: jeder Endlos-Abschnitt ist lösbar") {
  for (int i = 0; i < kChunkCount; ++i) {
    CAPTURE(i);
    REQUIRE(checkRows(*kChunks[i].seg));
    // Wie im Spiel: Anlauf, Abschnitt, kurzer Auslauf
    static Seg flat{{"....", "....", "....", "....", "....", "....", "....", "####"}};
    const Seg* segs[] = {&flat, kChunks[i].seg, &flat};
    Level lv{"", "", segs, 3, 0, 0, 0, 0};
    LevelMap m;
    m.load(lv);
    int reached = 0;
    const int ticks = solve(m, reached);
    CAPTURE(reached);
    CHECK(ticks > 0);
    // Ende auf Bodenhöhe: letzte Spalte Boden, darüber frei
    const Seg& s = *kChunks[i].seg;
    const int w = segWidth(s);
    CHECK(s.rows[ROWS - 1][w - 1] == '#');
    CHECK(s.rows[ROWS - 1][0] == '#');
    CHECK(w <= MAX_CHUNK_W);  // sonst überschreibt der Endlos-Puffer sichtbare Spalten
  }
}

TEST_CASE("sprung: Schwerkraft-Portale sind nicht zu umgehen, Gabelungen haben zwei Wege") {
  // Jeder Abschnitt mit Portal muss ohne Umdrehen unlösbar sein, sonst kann man unten
  // bleiben. Ausnahme Gabelung (Seg::fork): dort muss jeder Weg für sich lösbar sein.
  static Seg flat{{"....", "....", "....", "....", "....", "....", "....", "####"}};
  for (int i = 0; i < kLevelCount; ++i)
    for (int j = 0; j < kLevels[i].count; ++j) {
      const Seg& s = *kLevels[i].segs[j];
      bool portal = false;
      for (const char* row : s.rows) portal = portal || std::strchr(row, 'G');
      if (!portal) continue;
      const Seg* segs[] = {&flat, &s, &flat};
      Level lv{"", "", segs, 3, 0, 0, 0, 0};
      LevelMap m;
      m.load(lv);
      int reached = 0;
      CAPTURE(kLevels[i].nameDe);
      CAPTURE(j);
      CHECK(solve(m, reached) > 0);
      if (s.fork) {
        CHECK(solve(m, reached, 1, 0, true) > 0);  // unten
        CHECK(solveFlipped(m));                    // oben
      } else {
        CHECK(solve(m, reached, 1, 0, true) < 0);
      }
    }
}

TEST_CASE("sprung: kein Tod direkt nach dem Umdrehen der Schwerkraft") {
  // Wer knapp im Fallen ins Portal kam, zerschellte früher am alten Boden (jetzt Decke).
  // Alle erreichbaren Zustände durchgehen: in den 8 Ticks nach einem Umdrehen stirbt niemand.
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
