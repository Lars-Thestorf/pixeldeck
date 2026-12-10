// SPRUNG: Auto-Runner, 1 Spieler. Die Figur läuft von selbst nach rechts,
// A (oder B, Hoch) springt; Halten springt bei jeder Landung erneut.
// Fünf feste Level mit Fortschritt in Prozent und Versuchszähler, Übungsmodus mit
// Checkpoints und ein Endlos-Modus aus zufälligen Abschnitten (Highscore = Strecke).
// X führt zurück zur Auswahl.
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "levels.h"
#include "pd/pd.h"
#include "physics.h"
#include "sprung_assets.h"

using namespace pd;
using namespace sprung;

namespace {

constexpr uint16_t SPIKE = rgb(230, 230, 230), SPIKE_DARK = rgb(120, 120, 120);
constexpr uint16_t ORB_COL = rgb(255, 220, 0), PAD_COL = rgb(255, 60, 200);
constexpr uint16_t RING_COL = rgb(60, 110, 255);  // blauer Ring, kräftiger als PORTAL_UP
constexpr uint16_t PORTAL_UP = rgb(0, 200, 255), PORTAL_DOWN = rgb(255, 170, 0);
constexpr uint16_t LABEL = rgb(110, 110, 110);

constexpr int ENDLESS = kLevelCount;  // Auswahlindex des Endlos-Modus
// Endlos-Modus taktfest: ein Takt (16 Achtel zu 15 Ticks = 240 Ticks) sind genau 45 Spalten.
// Die Strecke beginnt mit einem ruhigen Takt Boden, danach folgen zufällige Abschnitte aus den
// Leveln (1 oder 2 Takte) ohne Lücke, jeder beginnt also auf einer Spalte, die ein Vielfaches
// von 45 ist. Alle ENDLESS_STAGE Spalten kommt das nächste Level hinzu, Farben und Musik
// wechseln mit und gehen danach reihum weiter.
// Endlos-Puffer: vor der Figur wird bis AHEAD Spalten nachgefüllt, jeweils ein Abschnitt (bis
// MAX_CHUNK_W). Hinter der Figur müssen die Spalten bis zum linken Bildrand gültig bleiben,
// sonst verschwinden Teile der Strecke.
constexpr int BAR_COLS = 45;                  // Spalten pro Takt
constexpr int ENDLESS_STAGE = 4 * BAR_COLS;   // alle 4 Takte ein Level mehr, neue Farbe und Musik
constexpr int AHEAD = 24;
constexpr int BEHIND = PLAYER_SX / TILE + 2;
constexpr int RING = 128;
static_assert(TSUB * BAR_COLS == SPEED * 240, "ein Takt muss genau 45 Spalten sein");
static_assert((RING & (RING - 1)) == 0, "RING muss eine Zweierpotenz sein");
static_assert(RING >= AHEAD + MAX_CHUNK_W + BEHIND, "Endlos-Puffer zu klein");
constexpr int CP_MAX = 3, CP_EVERY = 100, NPART = 12;

constexpr Sfx kKick{Wave::Triangle, 160, 40, 90, 170, 0, 0, 30};
constexpr Sfx kHat{Wave::Noise, 9000, 9000, 25, 40, 0, 0, 15};
constexpr Sfx kDeath{Wave::Noise, 3000, 200, 450, 220, 0, 0, 250};
constexpr Sfx kWin{Wave::Square, 400, 1200, 600, 140, 64, 0, 200};
constexpr Sfx kClick{Wave::Square, 700, 700, 20, 90, 128, 0, 8};

struct SaveData {
  uint8_t best[8];   // bester Fortschritt je Level in Prozent (100 = geschafft)
  uint16_t attempts[8];
  uint32_t endlessBest;
  uint8_t sel, practice;
};
static_assert(sizeof(SaveData::best) >= size_t(kLevelCount), "SaveData zu klein");

// Endlos-Modus: Ringpuffer aus Spalten, wird vor der Figur mit Abschnitten gefüllt.
struct EndlessMap {
  char cols[RING][ROWS];
  int filled = 0;  // gültig sind die Spalten [filled - RING, filled)
  char at(int c, int r) const {
    if (r < 0 || r >= ROWS) return '.';
    if (c < 0 || c < filled - RING || c >= filled) return r == ROWS - 1 ? '#' : '.';
    return cols[c & (RING - 1)][r];
  }
  void put(const Seg& s) {
    const int w = segWidth(s);
    for (int x = 0; x < w; ++x, ++filled)
      for (int r = 0; r < ROWS; ++r) cols[filled & (RING - 1)][r] = s.rows[r][x];
  }
  void flat(int n) {
    for (int i = 0; i < n; ++i, ++filled)
      for (int r = 0; r < ROWS; ++r) cols[filled & (RING - 1)][r] = r == ROWS - 1 ? '#' : '.';
  }
};

struct Map {
  LevelMap level;
  EndlessMap endless;
  bool isEndless = false;
  char at(int c, int r) const { return isEndless ? endless.at(c, r) : level.at(c, r); }
};

struct Particle {
  int16_t x, y, vx, vy;  // 1/16 px
};

uint16_t dim(uint16_t c, int shift) {
  const unsigned r = ((c >> 11) & 31) >> shift, g = ((c >> 5) & 63) >> shift, b = (c & 31) >> shift;
  return uint16_t((r << 11) | (g << 5) | b);
}

// Mischfarbe a + (b - a) * num / den, je Kanal in RGB565
uint16_t mix(uint16_t a, uint16_t b, int num, int den) {
  const auto ch = [&](int shift, int mask) {
    const int ca = (a >> shift) & mask, cb = (b >> shift) & mask;
    return unsigned(ca + (cb - ca) * num / den) << shift;
  };
  return uint16_t(ch(11, 31) | ch(5, 63) | ch(0, 31));
}

class Sprung : public Game {
public:
  void init(Context& ctx) override {
    std::memset(&save_, 0, sizeof save_);
    if (!ctx.storage.load(&save_, sizeof save_)) std::memset(&save_, 0, sizeof save_);
    if (save_.sel > ENDLESS) save_.sel = 0;
    save_.practice = save_.practice ? 1 : 0;
  }

  void onShutdown(Context& ctx) override { store(ctx); }

  void tick(Context& ctx) override {
    ++timer_;
    switch (state_) {
      case State::Menu: menu(ctx); break;
      case State::Play: play(ctx); break;
      case State::Dying: dying(ctx); break;
      case State::Done:
        if (timer_ > 60 && (ctx.input.pressed(Button::A) || timer_ > 400)) toMenu(ctx);
        break;
    }
    draw(ctx);
  }

private:
  enum class State : uint8_t { Menu, Play, Dying, Done };

  bool endless() const { return save_.sel == ENDLESS; }
  bool practice() const { return save_.practice && !endless(); }
  // Endlos: Farben und Musik wechseln alle ENDLESS_STAGE Spalten reihum durch alle Level.
  const Level& level() const {
    if (!endless()) return kLevels[save_.sel];
    const int c = run_.col() < 0 ? 0 : run_.col();
    return kLevels[(c / ENDLESS_STAGE) % kLevelCount];
  }

  void store(Context& ctx) {
    if (!ctx.storage.save(&save_, sizeof save_)) ctx.log("Spielstand konnte nicht gespeichert werden");
  }

  // ------------------------------------------------------------------ Auswahl
  void menu(Context& ctx) {
    Input& in = ctx.input;
    int d = 0;
    if (in.pressed(Button::Left)) d = -1;
    if (in.pressed(Button::Right)) d = 1;
    if (d) {
      save_.sel = uint8_t((save_.sel + d + ENDLESS + 1) % (ENDLESS + 1));
      ctx.audio.play(kClick);
    }
    if (!endless() && (in.pressed(Button::Up) || in.pressed(Button::Down))) {
      save_.practice ^= 1;
      ctx.audio.play(kClick);
    }
    if (in.pressed(Button::A) && timer_ > 10) start(ctx);
  }

  void start(Context& ctx) {
    map_.isEndless = endless();
    if (endless()) {
      lastSeg_ = nullptr;
      map_.endless.filled = 0;
      map_.endless.flat(BAR_COLS);  // ruhiger erster Takt
      dist_ = 0;
    } else {
      map_.level.load(kLevels[save_.sel]);
    }
    attempts_ = 0;
    cpCount_ = 0;
    newAttempt(ctx);
    state_ = State::Play;
  }

  void newAttempt(Context& ctx) {
    run_.reset();
    ++attempts_;
    if (!endless() && !practice() && save_.attempts[save_.sel] < 65535) ++save_.attempts[save_.sel];
    if (endless()) {
      lastSeg_ = nullptr;
      map_.endless.filled = 0;
      map_.endless.flat(BAR_COLS);  // ruhiger erster Takt
    }
    cpCount_ = 0;
    sinceRestore_ = 0;
    attemptX_ = 0;
    lastCp_ = 0;
    trailLen_ = 0;
    timer_ = 0;
    (void)ctx;
  }

  void toMenu(Context& ctx) {
    ctx.audio.stop(Audio::ANY);
    store(ctx);
    state_ = State::Menu;
    timer_ = 0;
  }

  // ------------------------------------------------------------------ Spiel
  void fillEndless(Context& ctx) {
    EndlessMap& e = map_.endless;
    while (e.filled < run_.col() + AHEAD) {
      // Level bis zur Stufe, in der der Abschnitt beginnt; das neueste Level kommt in der
      // Hälfte der Fälle, sonst ein beliebiges freigeschaltetes. Nie zweimal derselbe Abschnitt.
      const int stage = std::min(e.filled / ENDLESS_STAGE, kLevelCount - 1);
      const Seg* seg;
      do {
        const int lv = ctx.random(2) ? stage : int(ctx.random(uint32_t(stage + 1)));
        seg = kLevels[lv].segs[ctx.random(kLevels[lv].count)];
      } while (seg == lastSeg_);
      lastSeg_ = seg;
      e.put(*seg);
    }
  }

  void play(Context& ctx) {
    Input& in = ctx.input;
    if (in.pressed(Button::X)) {
      toMenu(ctx);
      return;
    }
    if (endless()) fillEndless(ctx);
    const bool held = in.held(Button::A) || in.held(Button::B) || in.held(Button::Up);
    const int finishCol = endless() ? 0 : map_.level.length();
    const Event e = run_.step(map_, held, finishCol);
    ++sinceRestore_;

    trail_[trailHead_] = int8_t(run_.y / SUB);
    trailHead_ = (trailHead_ + 1) % 8;
    if (trailLen_ < 8) ++trailLen_;

    music(ctx);

    if (practice() && run_.grounded && run_.ticks >= lastCp_ + CP_EVERY) {
      if (cpCount_ == CP_MAX) {
        std::memmove(cp_, cp_ + 1, sizeof(Runner) * (CP_MAX - 1));
        --cpCount_;
      }
      cp_[cpCount_++] = run_;
      lastCp_ = run_.ticks;
    }

    if (e == Event::Dead) die(ctx);
    else if (e == Event::Finish) finish(ctx);
  }

  void music(Context& ctx) {
    const uint32_t t = run_.ticks - 1;
    if (t % 15) return;
    const int step = int((t / 15) % 16);
    const Tune& tune = kTunes[level().tune];
    if (step % 4 == 0) ctx.audio.play(kKick, 2);
    if (step % 2 == 1) ctx.audio.play(kHat, 3);
    if (tune.bass[step]) {
      const Sfx s{Wave::Square, tune.bass[step], tune.bass[step], 120, 80, 128, 0, 40};
      ctx.audio.play(s, 0);
    }
    if (tune.lead[step]) {
      const Sfx s{Wave::Square, tune.lead[step], tune.lead[step], 100, 40, 32, 0, 40};
      ctx.audio.play(s, 1);
    }
  }

  int percent() const {
    if (endless()) return 0;
    const int p = int(int64_t(run_.x) * 100 / (int64_t(map_.level.length()) * TSUB));
    return p < 0 ? 0 : p > 100 ? 100 : p;
  }

  void die(Context& ctx) {
    ctx.audio.stop(Audio::ANY);
    ctx.audio.play(kDeath, 3);
    ctx.input.player(0).rumble(150);
    deathPct_ = percent();
    newBest_ = false;
    if (endless()) {
      dist_ = uint32_t(run_.col());
      ctx.scores.submit(0, int32_t(dist_));
      if (dist_ > save_.endlessBest) {
        save_.endlessBest = dist_;
        newBest_ = true;
        store(ctx);
      }
    } else if (!practice() && deathPct_ > save_.best[save_.sel]) {
      save_.best[save_.sel] = uint8_t(deathPct_);
      newBest_ = true;
      store(ctx);
    }
    // Explosion an der Figur
    const int px = PLAYER_SX * 16 + 32, py = run_.y / 16 + 32;
    for (int i = 0; i < NPART; ++i) {
      part_[i].x = int16_t(px);
      part_[i].y = int16_t(py);
      part_[i].vx = int16_t(int(ctx.random(41)) - 20);
      part_[i].vy = int16_t(int(ctx.random(41)) - 26);
    }
    state_ = State::Dying;
    timer_ = 0;
  }

  void dying(Context& ctx) {
    for (Particle& p : part_) {
      p.x = int16_t(p.x + p.vx);
      p.y = int16_t(p.y + p.vy);
      p.vy = int16_t(p.vy + 2);
    }
    if (ctx.input.pressed(Button::X)) {
      toMenu(ctx);
      return;
    }
    if (timer_ < (practice() ? 30 : 50)) return;
    if (practice() && cpCount_ > 0) {
      // Wer gleich nach dem Checkpoint wieder stirbt, fängt einen früher an.
      if (sinceRestore_ < 45 && cpCount_ > 1) --cpCount_;
      run_ = cp_[cpCount_ - 1];
      run_.prevHeld = true;  // ein noch gehaltener Knopf springt nicht sofort
      lastCp_ = run_.ticks;
      sinceRestore_ = 0;
      trailLen_ = 0;
      ++attempts_;
      state_ = State::Play;
      timer_ = 0;
      return;
    }
    newAttempt(ctx);
    run_.prevHeld = true;
    state_ = State::Play;
  }

  void finish(Context& ctx) {
    ctx.audio.stop(Audio::ANY);
    ctx.audio.play(kWin, 0);
    ctx.input.player(0).rumble(300);
    if (!practice() && save_.best[save_.sel] < 100) {
      save_.best[save_.sel] = 100;
      store(ctx);
    }
    state_ = State::Done;
    timer_ = 0;
  }

  // ------------------------------------------------------------------ Zeichnen
  void draw(Context& ctx) {
    if (state_ == State::Menu) {
      drawMenu(ctx);
      return;
    }
    Gfx& g = ctx.gfx;
    const Level& lv = level();
    g.clear(lv.bg);
    const int camX = run_.x / SUB - PLAYER_SX;

    drawBackground(g, lv, camX);

    const int c0 = camX >= 0 ? camX / TILE : -((-camX + TILE - 1) / TILE);
    for (int c = c0; c <= c0 + Gfx::W / TILE + 1; ++c)
      for (int r = 0; r < ROWS; ++r) drawTile(g, lv, c, r, c * TILE - camX, r * TILE);

    if (practice())
      for (int i = 0; i < cpCount_; ++i) {
        const int sx = cp_[i].x / SUB - camX + 1, sy = cp_[i].y / SUB + 1;
        g.fillRect(sx, sy, 2, 2, rgb(0, 255, 80));
      }

    // Versuch als Schild am Startpunkt, scrollt mit
    if (!practice() || attempts_ == 1) {
      char buf[24];
      std::snprintf(buf, sizeof buf, "%s %d", ctx.tr("ATTEMPT", "VERSUCH"), attempts_);
      g.text(attemptX_ + 20 - camX, 6, buf, color::WHITE);
    }

    const uint16_t pc = ctx.input.player(0).color();
    if (state_ != State::Dying) drawPlayer(g, pc);
    if (state_ == State::Dying)
      for (const Particle& p : part_) g.fillRect(p.x / 16, p.y / 16, (timer_ < 20) ? 2 : 1, (timer_ < 20) ? 2 : 1, pc);

    // Fortschritt in der obersten Zeile
    if (!endless()) {
      g.hline(0, 0, Gfx::W, dim(lv.edge, 3));
      // Breite direkt aus der Position, nicht aus den gerundeten Prozent: 100 % auf 64 px
      // ließe die Leiste abwechselnd nach 1 und 2 Prozent wachsen.
      const int64_t len = int64_t(map_.level.length()) * TSUB;
      const int bar = int(std::clamp<int64_t>(int64_t(run_.x) * Gfx::W / len, 0, Gfx::W));
      g.hline(0, 0, bar, practice() ? rgb(0, 255, 80) : color::WHITE);
    } else {
      char buf[12];
      std::snprintf(buf, sizeof buf, "%d", run_.col());
      g.text(Gfx::W - g.textWidth(buf) - 1, 1, buf, color::WHITE);
    }

    char buf[24];
    if (state_ == State::Dying) {
      if (endless()) std::snprintf(buf, sizeof buf, "%lu", (unsigned long)dist_);
      else std::snprintf(buf, sizeof buf, "%d%%", deathPct_);
      const int w = g.textWidth(buf, Font::Large);
      g.fillRect(32 - w / 2 - 2, 9, w + 4, 11, color::BLACK);
      g.text(32 - w / 2, 11, buf, newBest_ ? color::YELLOW : color::WHITE, Font::Large);
      if (newBest_) {
        const char* nb = ctx.tr("NEW BEST", "REKORD");
        g.fillRect(32 - g.textWidth(nb) / 2 - 1, 20, g.textWidth(nb) + 2, 7, color::BLACK);
        g.text(32 - g.textWidth(nb) / 2, 21, nb, color::YELLOW);
      }
    } else if (state_ == State::Done) {
      g.fillRect(0, 6, Gfx::W, 21, color::BLACK);
      const char* t = ctx.tr("COMPLETE!", "GESCHAFFT!");
      const uint16_t c = (timer_ / 8) % 2 ? color::YELLOW : lv.edge;
      g.text(32 - g.textWidth(t, Font::Large) / 2, 8, t, c, Font::Large);
      std::snprintf(buf, sizeof buf, "%d %s", attempts_,
                    attempts_ == 1 ? ctx.tr("ATTEMPT", "VERSUCH") : ctx.tr("ATTEMPTS", "VERSUCHE"));
      g.text(32 - g.textWidth(buf) / 2, 19, buf, color::WHITE);
    }
  }

  // Hintergrund: Muster aus Rechteck-Umrissen, 64 px breit, zieht mit einem Viertel
  // der Geschwindigkeit vorbei. Zwei versetzte Windrad-Anordnungen, ein Rechteck ragt in
  // die nächste Kachel; so läuft keine Linie über die ganze Breite oder Höhe. Um 4 px
  // nach oben versetzt, damit die oberste Kante außerhalb liegt; die unteren Rechtecke
  // reichen bis unter den Bildrand (in Gruben ohne Boden sähe man sonst Zeile 28 durchgehend). Eine Linienfarbe,
  // mittig zwischen Hintergrund und Block, damit es in jedem Level sichtbar bleibt.
  void drawBackground(Gfx& g, const Level& lv, int camX) {
    struct R { int8_t x, y, w, h; };
    static constexpr R kPattern[] = {
      {0, 0, 22, 13},  {22, 0, 14, 21}, {6, 13, 8, 23},  {14, 13, 8, 8},  {14, 21, 40, 15},
      {36, 0, 10, 21}, {46, 0, 18, 13}, {46, 13, 8, 8},  {54, 13, 16, 23},
    };
    constexpr int TW = 64, DY = -4;
    const uint16_t line = mix(lv.bg, lv.fill, 1, 2);
    const int off = ((camX >> 2) % TW + TW) % TW;
    for (int tx = -off - TW; tx < Gfx::W; tx += TW)  // eine Kachel davor wegen des Überhangs
      for (const R& r : kPattern) g.rect(tx + r.x, r.y + DY, r.w + 1, r.h + 1, line);  // Nachbarn teilen sich die Kante
  }

  void drawTile(Gfx& g, const Level& lv, int c, int r, int sx, int sy) {
    const char t = map_.at(c, r);
    switch (t) {
      case '#': {
        g.fillRect(sx, sy, TILE, TILE, lv.fill);
        if (!solid(map_.at(c, r - 1))) g.hline(sx, sy, TILE, lv.edge);
        if (!solid(map_.at(c, r + 1))) g.hline(sx, sy + TILE - 1, TILE, lv.edge);
        if (!solid(map_.at(c - 1, r))) g.vline(sx, sy, TILE, lv.edge);
        if (!solid(map_.at(c + 1, r))) g.vline(sx + TILE - 1, sy, TILE, lv.edge);
        break;
      }
      case '^':
        g.fillRect(sx + 1, sy + 1, 2, 2, SPIKE);
        g.hline(sx, sy + 3, TILE, SPIKE_DARK);
        g.pixel(sx + 1, sy + 3, SPIKE);
        g.pixel(sx + 2, sy + 3, SPIKE);
        break;
      case 'v':
        g.fillRect(sx + 1, sy + 1, 2, 2, SPIKE);
        g.hline(sx, sy, TILE, SPIKE_DARK);
        g.pixel(sx + 1, sy, SPIKE);
        g.pixel(sx + 2, sy, SPIKE);
        break;
      case 'o':
      case 'b': {  // gelbe Kugel, blauer Ring: gleiche Form, benutzt gedimmt
        const uint16_t col = t == 'o' ? ORB_COL : RING_COL;
        const bool used = run_.usedCol == c && run_.usedRow == r;
        const uint16_t oc = used ? dim(col, 2) : col;
        g.hline(sx + 1, sy, 2, oc);
        g.hline(sx + 1, sy + 3, 2, oc);
        g.vline(sx, sy + 1, 2, oc);
        g.vline(sx + 3, sy + 1, 2, oc);
        if (!used && (timer_ / 8) % 2) g.fillRect(sx + 1, sy + 1, 2, 2, dim(col, 1));
        break;
      }
      case '=': {
        // Sprungfeder: Fuß am Block, Spirale im Zickzack, Platte obenauf.
        // Kurz nach dem Abschuss ist sie ausgefahren (2 px länger).
        const bool top = solid(map_.at(c, r - 1)) && !solid(map_.at(c, r + 1));
        const auto at = [&](int i) { return top ? sy + i : sy + TILE - 1 - i; };  // i = Abstand zum Fuß
        const bool sprung = run_.usedCol == c && run_.usedRow == r && run_.ticks - run_.usedAt < 12;
        const int coil = sprung ? 4 : 2;
        g.hline(sx, at(0), TILE, SPIKE_DARK);
        for (int i = 1; i <= coil; ++i) g.pixel(sx + 1 + ((i + 1) % 2), at(i), SPIKE);
        g.hline(sx, at(coil + 1), TILE, PAD_COL);
        break;
      }
      case 'G':
      case 'N': {
        const uint16_t pc = t == 'G' ? PORTAL_UP : PORTAL_DOWN;
        g.vline(sx + 1, sy, TILE, pc);
        g.vline(sx + 2, sy, TILE, (timer_ / 4 + r) % 2 ? dim(pc, 1) : pc);
        if (map_.at(c, r - 1) != t) g.hline(sx, sy, TILE, pc);
        if (map_.at(c, r + 1) != t) g.hline(sx, sy + TILE - 1, TILE, pc);
        break;
      }
      default: break;
    }
  }

  void drawPlayer(Gfx& g, uint16_t pc) {
    const int px = PLAYER_SX, py = run_.y / SUB;
    // Spur
    for (int i = 1; i < trailLen_; ++i) {
      const int ty = trail_[(trailHead_ - 1 - i + 16) % 8];
      g.pixel(px - 1 - (i * 3) / 4, ty + 1 + (i % 2), dim(pc, 1 + i / 3));
    }
    g.rect(px, py, 4, 4, pc);
    g.fillRect(px + 1, py + 1, 2, 2, dim(pc, 2));
    // Auge, dreht sich in der Luft im Uhrzeigersinn (kopfüber andersherum)
    static constexpr int kEx[4] = {1, 2, 2, 1}, kEy[4] = {1, 1, 2, 2};
    int rot = run_.grounded ? 1 : (run_.airTicks / 6 + 1) % 4;
    if (run_.grav < 0) rot = 3 - rot;
    g.pixel(px + kEx[rot], py + kEy[rot], color::WHITE);
  }

  void drawMenu(Context& ctx) {
    Gfx& g = ctx.gfx;
    const bool isEndless = endless();
    const Level& lv = kLevels[isEndless ? (timer_ / 120) % kLevelCount : save_.sel];
    g.clear(lv.bg);
    drawBackground(g, lv, int(timer_ * 3 / 4));  // zieht wie im Spiel mit 1/4 des Bodens
    // Boden mit Stacheln als Kulisse
    const int off = int(timer_ * 3 / 4) % 24;
    for (int x = -off; x < Gfx::W; x += 24) {
      g.fillRect(x + 10, 30, 3, 1, SPIKE);
      g.pixel(x + 11, 29, SPIKE);
    }
    g.hline(0, 31, Gfx::W, lv.edge);

    const char* name = isEndless ? ctx.tr("ENDLESS", "ENDLOS") : ctx.tr(lv.nameEn, lv.nameDe);
    const uint16_t nc = !isEndless && save_.best[save_.sel] >= 100 ? rgb(0, 255, 80) : lv.edge;
    g.text(32 - g.textWidth(name, Font::Large) / 2, 2, name, nc, Font::Large);
    if ((timer_ / 20) % 2) {
      g.text(0, 3, "<", LABEL);
      g.text(Gfx::W - 3, 3, ">", LABEL);
    }

    char buf[24];
    if (isEndless) {
      std::snprintf(buf, sizeof buf, "%s %lu", ctx.tr("BEST", "REKORD"), (unsigned long)save_.endlessBest);
    } else if (save_.best[save_.sel] >= 100) {
      std::snprintf(buf, sizeof buf, "%s", ctx.tr("COMPLETE", "GESCHAFFT"));
    } else {
      std::snprintf(buf, sizeof buf, "%s %d%%", ctx.tr("BEST", "REKORD"), save_.best[save_.sel]);
    }
    g.text(32 - g.textWidth(buf) / 2, 11, buf, color::WHITE);

    if (!isEndless) {
      std::snprintf(buf, sizeof buf, "%s", save_.practice ? ctx.tr("PRACTICE", "UEBEN") : "NORMAL");
      g.text(32 - g.textWidth(buf) / 2, 17, buf, save_.practice ? rgb(0, 255, 80) : LABEL);
    }
    g.text(32 - g.textWidth("A = START") / 2, 23, "A = START", color::YELLOW);
  }

  SaveData save_{};
  Map map_;
  Runner run_;
  Runner cp_[CP_MAX];
  Particle part_[NPART] = {};
  int8_t trail_[8] = {};
  int trailHead_ = 0, trailLen_ = 0;
  int cpCount_ = 0, sinceRestore_ = 0, attemptX_ = 0;
  uint32_t lastCp_ = 0;
  uint32_t timer_ = 0, dist_ = 0;
  int attempts_ = 0, deathPct_ = 0;
  const Seg* lastSeg_ = nullptr;  // Endlos: zuletzt angehängter Abschnitt
  bool newBest_ = false;
  State state_ = State::Menu;
};

}  // namespace

PD_REGISTER_GAME(Sprung, {
  .id          = "sprung",
  .name        = "LEAP",
  .icon        = assets::icon,
  .scoreMode   = ScoreMode::Higher,
  .minPlayers  = 1,
  .maxPlayers  = 1,
  .saveVersion = 5,  // 3: WOLKEN als Level 3; 4: KOPFUEBER taktfest; 5: WENDE statt ZWEI WEGE
  .stickAsDpad = true,
  .nameDe      = "SPRUNG",
})
