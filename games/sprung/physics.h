#pragma once
// SPRUNG: Spielfeld und Physik, ohne Abhängigkeit vom OS, damit der Unit-Test
// (tests/test_sprung.cpp) die Level mit genau derselben Physik durchsuchen kann.
#include <cstdint>

#include "levels.h"

namespace sprung {

// Einheiten: 1 px = 256 Untereinheiten, ein Feld = 4 px, Spielfigur 4x4 px.
constexpr int32_t SUB = 256, TSUB = TILE * SUB, PSIZE = 4 * SUB;
constexpr int32_t SPEED = 192;  // 0,75 px pro Tick = 11,25 Felder/s
constexpr int32_t GRAV = 20;    // pro Tick
constexpr int32_t JUMP = 320;   // Sprung: 32 Ticks in der Luft, 10 px hoch
constexpr int32_t ORB = 330;    // gelbe Kugel, Sprung in der Luft
constexpr int32_t PAD = 440;    // Feder am Boden: ca. 19 px hoch
constexpr int32_t VMAX = 600;   // Fallgeschwindigkeit
constexpr int32_t FLIP = 160;   // blauer Ring: Schub in die neue Fallrichtung nach dem Umdrehen
constexpr uint8_t ORB_BUFFER = 6;  // so viele Ticks zählt ein Druck vor dem Erreichen der Kugel
constexpr int PLAYER_SX = 8;       // Bildschirmspalte der Spielfigur (56 px Vorschau)

// Feldarten in den Leveltexten:
//   .  leer        #  Block (fest; Seite oder Unterseite berühren ist tödlich)
//   ^  Stachel nach oben   v  Stachel nach unten
//   o  gelbe Kugel (A in der Luft springt)    =  Feder (springt von selbst)
//   G  Schwerkraft nach oben   N  Schwerkraft nach unten
//   b  blauer Ring (A beim Berühren dreht die Schwerkraft um, mitten in der Luft)
inline bool solid(char c) { return c == '#'; }

// Level aus Abschnitten, die Spalte für Spalte aneinanderhängen.
class LevelMap {
public:
  void load(const Level& lv) {
    lv_ = &lv;
    int x = 0;
    for (int i = 0; i < lv.count; ++i) {
      start_[i] = uint16_t(x);
      x += segWidth(*lv.segs[i]);
    }
    start_[lv.count] = uint16_t(x);
    len_ = x;
  }
  int length() const { return len_; }

  // Vor dem Start und hinter dem Ziel: ebener Boden.
  char at(int col, int row) const {
    if (row < 0 || row >= ROWS) return '.';
    if (col < 0 || col >= len_) return row == ROWS - 1 ? '#' : '.';
    int lo = 0, hi = lv_->count - 1;  // letzter Abschnitt mit start <= col
    while (lo < hi) {
      const int mid = (lo + hi + 1) / 2;
      if (start_[mid] <= col) lo = mid; else hi = mid - 1;
    }
    return lv_->segs[lo]->rows[row][col - start_[lo]];
  }

private:
  const Level* lv_ = nullptr;
  uint16_t start_[MAX_SEGS + 1] = {};
  int len_ = 0;
};

enum class Event : uint8_t { None, Dead, Finish };

inline int32_t floorDiv(int32_t a, int32_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

// Zustand der Spielfigur. Reines POD, damit Übungs-Checkpoints Kopien sind.
struct Runner {
  int32_t x = 0, y = 0, vy = 0;  // x, y = linke obere Ecke
  uint32_t ticks = 0;            // seit Versuchsbeginn
  uint16_t airTicks = 0;
  uint32_t usedAt = 0;           // ticks beim Auslösen, für die Animation
  int16_t usedCol = -1;          // zuletzt benutzte Kugel, Ring oder Feder
  int8_t usedRow = -1;
  int8_t grav = 1;               // 1 = nach unten, -1 = nach oben
  uint8_t buf = 0;
  bool grounded = true, prevHeld = false;

  void reset() { *this = Runner{}; y = (ROWS - 2) * TSUB; }
  int col() const { return x / TSUB; }

  template <class Map>
  bool supported(const Map& m) const {
    const int32_t edge = grav > 0 ? y + PSIZE : y;
    if (edge % TSUB) return false;
    const int row = grav > 0 ? edge / TSUB : edge / TSUB - 1;
    const int c0 = x / TSUB, c1 = (x + PSIZE - 1) / TSUB;
    for (int c = c0; c <= c1; ++c)
      if (solid(m.at(c, row))) return true;
    return false;
  }

  // Ein Tick. held = Sprungtaste gehalten; finishCol = Zielspalte, 0 = endlos.
  template <class Map>
  Event step(const Map& m, bool held, int finishCol) {
    const bool pressed = held && !prevHeld;
    prevHeld = held;
    if (pressed) buf = ORB_BUFFER;
    else if (buf) --buf;
    ++ticks;

    x += SPEED;
    if (grounded && !supported(m)) grounded = false;
    if (grounded && held) {  // Halten springt bei jeder Landung erneut
      vy = -grav * JUMP;
      grounded = false;
    }
    const int32_t prevY = y;
    if (!grounded) {
      vy += grav * GRAV;
      if (vy > VMAX) vy = VMAX;
      if (vy < -VMAX) vy = -VMAX;
      y += vy;
      ++airTicks;
    } else {
      airTicks = 0;
    }

    // Blöcke: von oben (in Schwerkraftrichtung) landen, sonst zerschellen.
    const int c0 = x / TSUB, c1 = (x + PSIZE - 1) / TSUB;
    {
      const int r0 = floorDiv(y, TSUB), r1 = floorDiv(y + PSIZE - 1, TSUB);
      bool land = false, crash = false;
      int32_t snap = grav > 0 ? INT32_MAX : INT32_MIN;
      for (int r = r0; r <= r1; ++r)
        for (int c = c0; c <= c1; ++c) {
          if (!solid(m.at(c, r))) continue;
          const int32_t top = r * TSUB, bot = top + TSUB;
          if (grav > 0 && vy >= 0 && prevY + PSIZE <= top) {
            land = true;
            if (top - PSIZE < snap) snap = top - PSIZE;
          } else if (grav < 0 && vy <= 0 && prevY >= bot) {
            land = true;
            if (bot > snap) snap = bot;
          } else {
            crash = true;
          }
        }
      if (crash) return Event::Dead;
      if (land) {
        y = snap;
        vy = 0;
        grounded = true;
      }
    }

    // Stacheln, Kugeln, Ringe, Federn, Portale
    const int r0 = floorDiv(y, TSUB), r1 = floorDiv(y + PSIZE - 1, TSUB);
    for (int r = r0; r <= r1; ++r)
      for (int c = c0; c <= c1; ++c) {
        const char t = m.at(c, r);
        const bool used = usedCol == c && usedRow == r;
        switch (t) {
          case '^':
          case 'v': {  // Trefferfläche: mittlere 2 px, 2 px von der Spitze weg
            const int32_t sx = c * TSUB + SUB, sy = r * TSUB + (t == '^' ? 2 * SUB : 0);
            if (x < sx + 2 * SUB && x + PSIZE > sx && y < sy + 2 * SUB && y + PSIZE > sy)
              return Event::Dead;
            break;
          }
          case 'o':
            if (buf && !used) {
              vy = -grav * ORB;
              grounded = false;
              buf = 0;
              usedAt = ticks;
              usedCol = int16_t(c);
              usedRow = int8_t(r);
            }
            break;
          case 'b':
            // Blauer Ring: Schwerkraft umdrehen, dazu ein kleiner Schub in die neue
            // Fallrichtung. Die Figur bewegt sich sofort vom alten Boden weg und kann dort
            // nicht zerschellen, auch wenn sie im Fallen oder am Boden drückt.
            if (buf && !used) {
              grav = int8_t(-grav);
              vy = grav * FLIP;
              grounded = false;
              buf = 0;
              usedAt = ticks;
              usedCol = int16_t(c);
              usedRow = int8_t(r);
            }
            break;
          case '=':
            if (!used) {
              vy = -grav * PAD;
              grounded = false;
              usedAt = ticks;
              usedCol = int16_t(c);
              usedRow = int8_t(r);
            }
            break;
          case 'G':
          case 'N': {
            const int8_t g = t == 'G' ? -1 : 1;
            if (grav != g) {
              grav = g;
              // Bewegung gegen die neue Schwerkraft (knapp im Fallen ins Portal) verfällt,
              // sonst trüge sie die Figur noch in die neue Decke und sie zerschellte.
              if (vy * g < 0) vy = 0;
              else vy /= 2;
              grounded = false;
            }
            break;
          }
          default: break;
        }
      }

    if (y > ROWS * TSUB || y + PSIZE < 0) return Event::Dead;  // aus dem Bild gefallen
    if (finishCol > 0 && x >= finishCol * TSUB) return Event::Finish;
    return Event::None;
  }
};

}  // namespace sprung
