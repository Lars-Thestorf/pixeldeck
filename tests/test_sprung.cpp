// SPRUNG: Jedes Level und jeder Endlos-Abschnitt muss mit der Spielphysik lösbar sein.
// Breitensuche über alle Ticks, pro Tick Taste gehalten oder nicht; gleiche Zustände
// werden zusammengelegt.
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
int solve(const LevelMap& m, int& reached, int k = 1, int phase = 0) {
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
        if (e == Event::Dead) continue;
        if (seen.insert(key(n)).second) next.push_back(n);
        if (n.col() > reached) reached = n.col();
      }
    layer.swap(next);
  }
  return -1;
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
  }
}
