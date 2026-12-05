// KISTEN: Schiebe-Puzzle, 1 Spieler, portiert aus larsledmatrix (games/sokoban).
// Alle Kisten auf die Ziele schieben; Kisten lassen sich nur schieben, nicht
// ziehen, und nur eine auf einmal. Sieben Levelsammlungen (levels.cpp), in jeder
// wird ein Level nach dem anderen freigeschaltet.
//
// Auswahl: Links/Rechts Level (bis zum ersten ungelösten), Hoch/Runter Sammlung,
// A startet. Im Level: Steuerkreuz läuft (mit Wiederholung beim Halten),
// B oder Y nimmt Züge zurück (bis zu 256), X führt zurück zur Auswahl.
// Fortschritt und ein angefangenes Level werden gespeichert.
#include <cstdio>
#include <cstring>

#include "kisten_assets.h"
#include "levels.h"
#include "pd/pd.h"

using namespace pd;
using namespace kisten;

namespace {

// Feldinhalt; die Werte stehen so im Spielstand
enum : uint8_t { EMPTY = 0, WALL = 1, BOX = 2, GOAL = 3, GOAL_BOX = 4 };

// Farben aus dem Original
constexpr uint16_t COL_WALL = 0x93AA;
constexpr uint16_t COL_BOX = 0xD523;
constexpr uint16_t COL_GOAL = 0xD0E3;
constexpr uint16_t COL_GOAL_BOX = 0x4609;
constexpr uint16_t COL_PLAYER = 0x185A;
constexpr uint16_t COL_DONE = rgb(0, 255, 0);

constexpr int MAX_WORLDS = 8;
constexpr int UNDO_MAX = 256;                 // Ringpuffer, ältere Züge fallen heraus
constexpr int REPEAT_DELAY = 12, REPEAT_RATE = 5;
constexpr int SOLVED_TICKS = 120;

// Richtungen: 0 hoch, 1 runter, 2 links, 3 rechts
constexpr int kDx[4] = {0, 0, -1, 1}, kDy[4] = {-1, 1, 0, 0};
constexpr Button kDirBtn[4] = {Button::Up, Button::Down, Button::Left, Button::Right};
constexpr uint8_t PUSH = 4;                   // Bit im Zug: Kiste mitgeschoben

constexpr Sfx kStep{Wave::Square, 220, 220, 15, 60, 128, 0, 5};
constexpr Sfx kPush{Wave::Triangle, 140, 110, 40, 140, 0, 0, 10};
constexpr Sfx kUndo{Wave::Square, 330, 260, 25, 80, 128, 0, 5};
constexpr Sfx kSolved{Wave::Square, 500, 1000, 300, 180, 64, 0, 80};

// Spielstand (SPEC 8): Fortschritt aller Sammlungen und das angefangene Level
struct SaveData {
  uint16_t progress[MAX_WORLDS];  // gelöste Level je Sammlung (die ersten n)
  uint16_t level;
  uint8_t world;
  uint8_t playing;                // 1 = Level angefangen, Rest gültig
  uint8_t px, py;
  uint16_t moves, pushes;
  uint16_t undoCount;
  uint8_t undoHead;
  uint8_t pad;
  uint8_t undo[UNDO_MAX];
  uint8_t field[MAX_H][MAX_W];
};

// Tastenwiederholung beim Halten
struct Repeat {
  int t = 0;
  bool update(const Player& p, Button b) {
    if (p.pressed(b)) { t = 0; return true; }
    if (!p.held(b)) { t = 0; return false; }
    ++t;
    return t >= REPEAT_DELAY && (t - REPEAT_DELAY) % REPEAT_RATE == 0;
  }
};

class Kisten : public Game {
public:
  void init(Context& ctx) override {
    static_assert(sizeof(SaveData) <= PD_SAVE_MAX, "Spielstand zu groß");
    if (kWorldCount > MAX_WORLDS) ctx.log("[ERROR] zu viele Levelsammlungen (%d)", kWorldCount);
    SaveData sd;
    if (ctx.storage.load(&sd, sizeof sd) && restore(ctx, sd)) {
      ctx.log("Spielstand geladen (Sammlung %d, Level %d%s)", world_ + 1, level_ + 1,
              state_ == State::Play ? ", angefangen" : "");
    } else {
      std::memset(progress_, 0, sizeof progress_);
      world_ = 0;
      level_ = firstOpen();
      state_ = State::Select;
    }
  }

  void onShutdown(Context& ctx) override { save(ctx); }

  void tick(Context& ctx) override {
    Player& p = ctx.input.player(0);
    ++timer_;
    switch (state_) {
      case State::Select: select(ctx, p); break;
      case State::Play: play(ctx, p); break;
      case State::Solved:
        if (timer_ >= SOLVED_TICKS || (timer_ > 20 && p.pressed(Button::A))) {
          state_ = State::Select;
          timer_ = 0;
        }
        break;
    }
    draw(ctx);
  }

private:
  enum class State : uint8_t { Select, Play, Solved };

  // ---- Auswahl ----

  int count() const { return kWorlds[world_].count; }
  // Erstes ungelöstes Level, bei fertiger Sammlung das letzte
  int firstOpen() const { return progress_[world_] < count() ? progress_[world_] : count() - 1; }
  bool worldDone() const { return progress_[world_] >= count(); }

  void select(Context& ctx, Player& p) {
    const int maxLevel = firstOpen();
    if (rep_[2].update(p, Button::Left)) level_ = level_ > 0 ? level_ - 1 : maxLevel;
    if (rep_[3].update(p, Button::Right)) level_ = level_ < maxLevel ? level_ + 1 : 0;
    if (p.pressed(Button::Up) || p.pressed(Button::Down)) {
      const int d = p.pressed(Button::Up) ? kWorldCount - 1 : 1;
      world_ = (world_ + d) % kWorldCount;
      level_ = firstOpen();
    }
    if (p.pressed(Button::A)) {
      loadLevel(ctx);
      state_ = State::Play;
      timer_ = 0;
    }
  }

  // ---- Level ----

  void loadLevel(Context& ctx) {
    loadDims(ctx);
    std::memset(field_, EMPTY, sizeof field_);
    int x = 0, y = 0;
    for (const char* s = kWorlds[world_].levels[level_]; *s; ++s, ++x) {
      if (*s == '\n') {
        ++y;
        x = -1;
        continue;
      }
      if (x >= w_ || y >= h_) continue;
      uint8_t& c = field_[y][x];
      switch (*s) {
        case '#': c = WALL; break;
        case '$': c = BOX; break;
        case '.': c = GOAL; break;
        case '*': c = GOAL_BOX; break;
        case '@': px_ = uint8_t(x); py_ = uint8_t(y); break;
        case '+': c = GOAL; px_ = uint8_t(x); py_ = uint8_t(y); break;
        default: break;
      }
    }
    moves_ = pushes_ = 0;
    undoCount_ = 0;
    undoHead_ = 0;
  }

  // Maße, Zoom und Lage des aktuellen Levels aus seiner Definition
  void loadDims(Context& ctx) {
    int x = 0, y = 0;
    w_ = 1;
    for (const char* s = kWorlds[world_].levels[level_]; *s; ++s) {
      if (*s == '\n') { ++y; x = 0; continue; }
      if (++x > w_) w_ = x;
    }
    h_ = y + 1;
    if (w_ > MAX_W || h_ > MAX_H) {
      ctx.log("[ERROR] Level %d zu groß (%dx%d)", level_ + 1, w_, h_);
      if (w_ > MAX_W) w_ = MAX_W;
      if (h_ > MAX_H) h_ = MAX_H;
    }
    zoom_ = Gfx::H / h_;
    if (Gfx::W / w_ < zoom_) zoom_ = Gfx::W / w_;
    ox_ = (Gfx::W - w_ * zoom_) / 2;
    oy_ = (Gfx::H - h_ * zoom_) / 2;
  }

  bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w_ && y < h_; }

  void play(Context& ctx, Player& p) {
    if (p.pressed(Button::X)) {  // zurück zur Auswahl, Level verworfen
      state_ = State::Select;
      timer_ = 0;
      return;
    }
    const bool undoB = undoRep_[0].update(p, Button::B);
    const bool undoY = undoRep_[1].update(p, Button::Y);
    if (undoB || undoY) {
      if (undo()) ctx.audio.play(kUndo);
      return;
    }
    for (int d = 0; d < 4; ++d)
      if (rep_[d].update(p, kDirBtn[d])) {
        step(ctx, d);
        break;  // höchstens ein Schritt pro Tick
      }
  }

  void step(Context& ctx, int d) {
    const int nx = px_ + kDx[d], ny = py_ + kDy[d];
    if (!inside(nx, ny)) return;
    const uint8_t t = field_[ny][nx];
    if (t == WALL) return;
    bool push = false;
    if (t == BOX || t == GOAL_BOX) {
      const int bx = nx + kDx[d], by = ny + kDy[d];
      if (!inside(bx, by)) return;
      const uint8_t t2 = field_[by][bx];
      if (t2 != EMPTY && t2 != GOAL) return;
      field_[by][bx] = t2 == GOAL ? GOAL_BOX : BOX;
      field_[ny][nx] = t == GOAL_BOX ? GOAL : EMPTY;
      push = true;
    }
    px_ = uint8_t(nx);
    py_ = uint8_t(ny);
    ++moves_;
    if (push) ++pushes_;
    undo_[undoHead_++] = uint8_t(d | (push ? PUSH : 0));  // uint8_t läuft bei 256 um
    if (undoCount_ < UNDO_MAX) ++undoCount_;
    ctx.audio.play(push ? kPush : kStep);
    if (push && solved()) onSolved(ctx);
  }

  bool undo() {
    if (!undoCount_) return false;
    --undoCount_;
    const uint8_t m = undo_[--undoHead_];
    const int d = m & 3;
    if (m & PUSH) {  // Kiste vor dem Spieler zurück auf sein Feld
      uint8_t& box = field_[py_ + kDy[d]][px_ + kDx[d]];
      box = box == GOAL_BOX ? GOAL : EMPTY;
      uint8_t& here = field_[py_][px_];
      here = here == GOAL ? GOAL_BOX : BOX;
      --pushes_;
    }
    px_ = uint8_t(px_ - kDx[d]);
    py_ = uint8_t(py_ - kDy[d]);
    --moves_;
    return true;
  }

  bool solved() const {
    for (int y = 0; y < h_; ++y)
      for (int x = 0; x < w_; ++x)
        if (field_[y][x] == BOX) return false;
    return true;
  }

  void onSolved(Context& ctx) {
    ctx.audio.play(kSolved);
    ctx.input.player(0).rumble(150);
    ctx.log("Sammlung %d Level %d gelöst: %u Züge, %u Schübe", world_ + 1, level_ + 1,
            unsigned(moves_), unsigned(pushes_));
    if (level_ == progress_[world_]) ++progress_[world_];
    if (level_ + 1 < count()) ++level_;
    state_ = State::Solved;
    timer_ = 0;
    save(ctx);  // Fortschritt sofort sichern, nicht erst beim Beenden
  }

  // ---- Spielstand ----

  void save(Context& ctx) {
    SaveData sd;
    std::memset(&sd, 0, sizeof sd);
    std::memcpy(sd.progress, progress_, sizeof sd.progress);
    sd.world = uint8_t(world_);
    sd.level = uint16_t(level_);
    if (state_ == State::Play) {
      sd.playing = 1;
      sd.px = px_;
      sd.py = py_;
      sd.moves = moves_;
      sd.pushes = pushes_;
      sd.undoCount = undoCount_;
      sd.undoHead = undoHead_;
      std::memcpy(sd.undo, undo_, sizeof sd.undo);
      std::memcpy(sd.field, field_, sizeof sd.field);
    }
    if (!ctx.storage.save(&sd, sizeof sd)) ctx.log("Spielstand konnte nicht gespeichert werden");
  }

  bool restore(Context& ctx, const SaveData& sd) {
    if (sd.world >= kWorldCount) return false;
    for (int i = 0; i < kWorldCount; ++i)  // Sammlung kann kürzer geworden sein
      progress_[i] = sd.progress[i] > kWorlds[i].count ? kWorlds[i].count : sd.progress[i];
    world_ = sd.world;
    level_ = sd.level <= firstOpen() ? sd.level : firstOpen();
    state_ = State::Select;
    if (!sd.playing || sd.level != level_) return true;

    // Angefangenes Level: Maße aus der Leveldefinition, Inhalt aus dem Stand
    loadDims(ctx);
    for (int y = 0; y < MAX_H; ++y)
      for (int x = 0; x < MAX_W; ++x)
        if (sd.field[y][x] > GOAL_BOX) return true;
    if (!inside(sd.px, sd.py)) return true;
    const uint8_t at = sd.field[sd.py][sd.px];
    if (at != EMPTY && at != GOAL) return true;
    std::memcpy(field_, sd.field, sizeof field_);
    std::memcpy(undo_, sd.undo, sizeof undo_);
    px_ = sd.px;
    py_ = sd.py;
    moves_ = sd.moves;
    pushes_ = sd.pushes;
    undoCount_ = sd.undoCount > UNDO_MAX ? UNDO_MAX : sd.undoCount;
    undoHead_ = sd.undoHead;
    state_ = State::Play;
    return true;
  }

  // ---- Zeichnen ----

  void cell(Gfx& g, int x, int y, uint16_t c) const {
    g.fillRect(ox_ + x * zoom_, oy_ + y * zoom_, zoom_, zoom_, c);
  }

  void drawLevel(Gfx& g) const {
    static constexpr uint16_t kCol[5] = {0, COL_WALL, COL_BOX, COL_GOAL, COL_GOAL_BOX};
    for (int y = 0; y < h_; ++y)
      for (int x = 0; x < w_; ++x)
        if (field_[y][x]) cell(g, x, y, kCol[field_[y][x]]);
    cell(g, px_, py_, COL_PLAYER);
  }

  void centered(Gfx& g, int y, const char* s, uint16_t c, Font f) {
    g.text((Gfx::W - g.textWidth(s, f)) / 2, y, s, c, f);
  }

  void draw(Context& ctx) {
    Gfx& g = ctx.gfx;
    g.clear();
    char buf[24];
    switch (state_) {
      case State::Select: {
        const char* name = kWorlds[world_].name;
        centered(g, 3, name, color::WHITE, g.textWidth(name, Font::Large) <= 62 ? Font::Large : Font::Small);
        std::snprintf(buf, sizeof buf, "%d/%d", level_ + 1, count());
        const bool done = level_ < progress_[world_];
        centered(g, 13, buf, done ? COL_DONE : color::YELLOW, Font::Large);
        // Pfeile: Links/Rechts Level, Hoch/Runter Sammlung
        const int tw = g.textWidth(buf, Font::Large);
        const int lx = (Gfx::W - tw) / 2 - 4, rx = (Gfx::W + tw) / 2 + 2;
        const uint16_t arrow = color::GRAY;
        g.vline(lx, 15, 3, arrow); g.pixel(lx - 1, 16, arrow);
        g.vline(rx, 15, 3, arrow); g.pixel(rx + 1, 16, arrow);
        g.text(2, 25, done ? ctx.tr("SOLVED", "GELOEST") : ctx.tr("A = START", "A = START"),
               done ? COL_DONE : color::GRAY);
        std::snprintf(buf, sizeof buf, "%d/%d", world_ + 1, kWorldCount);
        g.text(Gfx::W - 1 - g.textWidth(buf), 25, buf, color::GRAY);
        if (worldDone()) g.rect(0, 0, Gfx::W, Gfx::H, COL_DONE);  // Sammlung komplett
        break;
      }
      case State::Play:
        drawLevel(g);
        break;
      case State::Solved: {
        drawLevel(g);
        g.fillRect(0, 7, Gfx::W, 18, color::BLACK);
        g.hline(0, 7, Gfx::W, COL_DONE);
        g.hline(0, 24, Gfx::W, COL_DONE);
        centered(g, 9, ctx.tr("SOLVED", "GESCHAFFT"), COL_DONE, Font::Large);
        std::snprintf(buf, sizeof buf, "%u %s", unsigned(moves_), ctx.tr("MOVES", "ZUEGE"));
        centered(g, 18, buf, color::WHITE, Font::Small);
        break;
      }
    }
  }

  uint8_t field_[MAX_H][MAX_W] = {};
  uint8_t undo_[UNDO_MAX] = {};
  uint16_t progress_[MAX_WORLDS] = {};
  Repeat rep_[4], undoRep_[2];
  int world_ = 0, level_ = 0;
  int w_ = 1, h_ = 1, zoom_ = 1, ox_ = 0, oy_ = 0;
  int timer_ = 0;
  uint16_t moves_ = 0, pushes_ = 0, undoCount_ = 0;
  uint8_t undoHead_ = 0;
  uint8_t px_ = 0, py_ = 0;
  State state_ = State::Select;
};

}  // namespace

PD_REGISTER_GAME(Kisten, {
  .id          = "kisten",
  .name        = "CRATES",
  .icon        = assets::icon,
  .scoreMode   = ScoreMode::None,
  .minPlayers  = 1,
  .maxPlayers  = 1,
  .saveVersion = 1,
  .stickAsDpad = true,
  .nameDe      = "KISTEN",
})
