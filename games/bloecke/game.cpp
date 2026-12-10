// BLOECKE: Fallblock-Spiel mit Vierersteinen, 1-2 Spieler, portiert aus
// larsledmatrix (games/tetris). Volle Reihen verschwinden; je mehr auf einmal,
// desto mehr Punkte. Alle 10 Reihen steigt die Stufe und die Steine fallen schneller.
//
// Vor dem Start Stufe 0-9 mit Links/Rechts wählen, A startet. Im Spiel
// Links/Rechts schieben (mit Wiederholung), Runter schneller fallen lassen,
// A dreht rechts, B links, der rechte Stick setzt die Drehung direkt.
// Zu zweit hat jeder sein eigenes Feld (links P1, rechts P2), beide spielen
// unabhängig. Allein wird der Spielstand beim Beenden gesichert.
#include <cstdio>
#include <cstring>

#include "bloecke_assets.h"
#include "pd/pd.h"

using namespace pd;

namespace {

// 18 Reihen, davon die oberen HIDDEN über dem Bildschirm: sie zählen wie die
// anderen, ein Stein darf also bis zu 2 Reihen oben herausragen.
constexpr int COLS = 10, ROWS = 18, HIDDEN = 2, CELL = 2;
constexpr int SPAWN_X = 3, SPAWN_Y = HIDDEN - 3;  // Steine erscheinen in den verdeckten Reihen
constexpr int MAX_START_LEVEL = 9;

// Zeiten in Ticks (60 Hz), aus dem Original
constexpr int DAS_DELAY = 12;      // Wiederholung beim Halten: erste Verzögerung
constexpr int DAS_REPEAT = 5;      // danach alle 5 Ticks
constexpr int ARE_DELAY = 2;       // Pause bis zum nächsten Stein (3 Ticks)
constexpr int SOFTDROP_DELAY = 3;  // Runter gehalten: alle 4 Ticks eine Zeile
constexpr int CLEAR_TICKS = 90;    // Blinken voller Reihen
constexpr int CLEAR_BLINK = 15;
constexpr int TOPOUT_TICKS = 80;   // Feld füllt sich von unten, eine Reihe alle 5 Ticks
constexpr int STICK_ROTATE = 64;   // Auslenkung des rechten Sticks für direkte Drehung

constexpr uint8_t kGravity[21] = {53, 49, 45, 41, 37, 33, 28, 22, 17, 11, 10,
                                  9,  8,  7,  6,  6,  5,  5,  4,  4,  3};
constexpr int32_t kLineScore[5] = {0, 40, 100, 300, 1200};  // mal (Stufe + 1)

// Steine als 4x4-Masken je Drehung, Bit (Zeile * 4 + Spalte)
constexpr uint16_t kPieces[7][4] = {
    {0x0F00, 0x4444, 0x0F00, 0x4444}, {0x0630, 0x0132, 0x0630, 0x0132},
    {0x0360, 0x0462, 0x0360, 0x0462}, {0x0720, 0x2620, 0x2700, 0x2320},
    {0x0710, 0x2260, 0x4700, 0x3220}, {0x0740, 0x6220, 0x1700, 0x2230},
    {0x0660, 0x0660, 0x0660, 0x0660}};

// Feldinhalt: 0 leer, 1-7 Stein (Farbe nach Steinart), 8 Füllung bei Spielende
constexpr uint8_t FILL = 8;
constexpr uint16_t kColors[9] = {0,      0xF800, 0x07E0, 0x001F, 0xFFE0,
                                 0xF81F, 0x07FF, 0xFFFF, 0x8710};

// Rahmen in Spielerfarbe; zu zweit bei gleicher Farbe feste Seitenfarben (wie Tennis)
constexpr uint16_t COL_SIDE[2] = {rgb(80, 200, 255), rgb(255, 150, 40)};
constexpr uint16_t LABEL = rgb(110, 110, 110);

constexpr Sfx kMove{Wave::Square, 300, 300, 15, 90, 128, 0, 5};
constexpr Sfx kRotate{Wave::Square, 420, 480, 20, 90, 128, 0, 5};
constexpr Sfx kLand{Wave::Triangle, 180, 120, 50, 160, 0, 0, 20};
constexpr Sfx kClear{Wave::Square, 500, 1000, 180, 180, 64, 0, 60};
constexpr Sfx kClear4{Wave::Square, 400, 1400, 400, 200, 64, 0, 100};
constexpr Sfx kOver{Wave::Noise, 4000, 300, 600, 200, 0, 0, 200};

// Spielstand (SPEC 8), nur Feld 1 und nur allein
struct SaveData {
  uint8_t field[ROWS][COLS];
  uint8_t piece, next, rot;
  int8_t x, y;
  uint8_t phase;  // 0 = Stein fällt, 1 = vor dem nächsten Stein
  uint8_t level, startLevel;
  uint16_t lines;
  int32_t score;
};

enum class St : uint8_t { Off, Select, Resume, Are, Drop, Clear, Topout, Over };

struct Board {
  uint8_t field[ROWS][COLS];
  uint32_t fullRows;  // Bitmaske der vollen Reihen während Clear
  int8_t x, y;
  uint8_t piece, next, rot;
  bool hasPiece;
  uint8_t level, startLevel;
  uint8_t resumePhase;
  uint16_t lines;
  int32_t score;
  int counter, dropFrames, downFrames, leftFrames, rightFrames;
  St st;
};

bool cellOf(uint16_t mask, int cx, int cy) { return (mask >> (cy * 4 + cx)) & 1; }

class Bloecke : public Game {
public:
  void init(Context& ctx) override {
    for (Board& b : boards_) {
      std::memset(&b, 0, sizeof b);
      b.startLevel = MAX_START_LEVEL;
      b.st = St::Off;
    }
    boards_[0].st = St::Select;
    resetBoard(ctx, boards_[0]);
    SaveData sd;
    if (ctx.storage.load(&sd, sizeof sd) && restore(sd)) {
      ctx.log("Spielstand geladen (%ld Punkte)", long(boards_[0].score));
    }
  }

  void onShutdown(Context& ctx) override {
    Board& b = boards_[0];
    const bool running = b.st == St::Resume || b.st == St::Are || b.st == St::Drop || b.st == St::Clear;
    if (!running || twoP()) {  // zu zweit kein Spielstand: der zweite Spieler fehlt beim Fortsetzen
      ctx.storage.erase();
      return;
    }
    if (b.st == St::Clear) finishClear(ctx, b);
    SaveData sd;
    std::memset(&sd, 0, sizeof sd);
    std::memcpy(sd.field, b.field, sizeof sd.field);
    sd.piece = b.piece;
    sd.next = b.next;
    sd.rot = b.rot;
    sd.x = b.x;
    sd.y = b.y;
    sd.phase = (b.st == St::Drop || (b.st == St::Resume && b.resumePhase == 0)) ? 0 : 1;
    sd.level = b.level;
    sd.startLevel = b.startLevel;
    sd.lines = b.lines;
    sd.score = b.score;
    if (!ctx.storage.save(&sd, sizeof sd)) ctx.log("Spielstand konnte nicht gespeichert werden");
  }

  void tick(Context& ctx) override {
    // Zweites Feld, sobald Slot 1 belegt ist. Ein laufendes Spiel läuft nach
    // einer Trennung weiter (kein Auto-Pause, SPEC 6.3).
    Board& b2 = boards_[1];
    const bool p2 = ctx.input.player(1).connected();
    if (p2 && b2.st == St::Off) {
      b2.st = St::Select;
      resetBoard(ctx, b2);
    } else if (!p2 && (b2.st == St::Select || b2.st == St::Over)) {
      b2.st = St::Off;
    }

    for (int i = 0; i < 2; ++i) update(ctx, boards_[i], i);
    draw(ctx);
  }

private:
  bool twoP() const { return boards_[1].st != St::Off; }

  // ---- Spiellogik pro Feld ----

  void resetBoard(Context& ctx, Board& b) {
    std::memset(b.field, 0, sizeof b.field);
    b.fullRows = 0;
    b.score = 0;
    b.lines = 0;
    b.level = b.startLevel;
    b.hasPiece = false;
    b.piece = uint8_t(ctx.random(7));
    b.next = uint8_t(ctx.random(7));
    b.rot = 0;
    b.x = SPAWN_X;
    b.y = SPAWN_Y;
    b.counter = 0;
    b.downFrames = b.leftFrames = b.rightFrames = 0;
  }

  bool fits(const Board& b, uint16_t mask, int x, int y) const {
    for (int cy = 0; cy < 4; ++cy)
      for (int cx = 0; cx < 4; ++cx) {
        if (!cellOf(mask, cx, cy)) continue;
        const int fx = x + cx, fy = y + cy;
        if (fx < 0 || fx >= COLS || fy >= ROWS) return false;
        if (fy >= 0 && b.field[fy][fx]) return false;  // über dem Feld ist frei
      }
    return true;
  }

  int gravity(const Board& b) const { return kGravity[b.level > 20 ? 20 : b.level]; }

  void update(Context& ctx, Board& b, int slot) {
    Player& p = ctx.input.player(slot);
    switch (b.st) {
      case St::Off: break;
      case St::Select:
        if (p.pressed(Button::Left) && b.startLevel > 0) --b.startLevel;
        if (p.pressed(Button::Right) && b.startLevel < MAX_START_LEVEL) ++b.startLevel;
        if (p.pressed(Button::A)) {
          resetBoard(ctx, b);
          b.st = St::Are;
        }
        break;
      case St::Resume:
        if (p.pressed(Button::A)) {
          b.st = b.resumePhase == 0 ? St::Drop : St::Are;
          b.counter = 0;
          b.downFrames = b.leftFrames = b.rightFrames = 0;
        }
        break;
      case St::Are:
        if (++b.counter > ARE_DELAY && !spawn(ctx, b)) topout(ctx, b, p);
        break;
      case St::Drop: drop(ctx, b, p); break;
      case St::Clear:
        if (--b.counter <= 0) {
          finishClear(ctx, b);
          b.st = St::Are;
          b.counter = 0;
        }
        break;
      case St::Topout:
        if (b.counter % 5 == 0) {
          const int row = HIDDEN + b.counter / 5 - 1;  // nur die sichtbaren Reihen
          if (row >= 0 && row < ROWS) std::memset(b.field[row], FILL, COLS);
        }
        if (--b.counter <= 0) {
          b.st = St::Over;
          b.counter = 0;
          ctx.scores.submit(slot, b.score);
          ctx.log("P%d Spielende: %ld Punkte, %u Reihen, Stufe %u", slot + 1, long(b.score),
                  unsigned(b.lines), unsigned(b.level));
        }
        break;
      case St::Over:
        if (++b.counter > 60 && p.pressed(Button::A)) {
          resetBoard(ctx, b);
          b.st = St::Select;
        }
        break;
    }
  }

  // Feld läuft über: füllt sich von unten, danach Spielende
  void topout(Context& ctx, Board& b, Player& p) {
    b.hasPiece = false;
    b.st = St::Topout;
    b.counter = TOPOUT_TICKS;
    ctx.audio.play(kOver);
    p.rumble(300);
  }

  // false, wenn der neue Stein nicht mehr hineinpasst
  bool spawn(Context& ctx, Board& b) {
    b.piece = b.next;
    b.next = uint8_t(ctx.random(7));
    b.rot = 0;
    b.x = SPAWN_X;
    b.y = SPAWN_Y;
    b.hasPiece = true;
    b.dropFrames = gravity(b);
    b.counter = 0;
    b.st = St::Drop;
    return fits(b, kPieces[b.piece][b.rot], b.x, b.y);
  }

  void rotateTo(Context& ctx, Board& b, int r) {
    r &= 3;
    if (r == b.rot) return;
    if (fits(b, kPieces[b.piece][r], b.x, b.y)) {
      b.rot = uint8_t(r);
      ctx.audio.play(kRotate);
    }
  }

  void drop(Context& ctx, Board& b, Player& p) {
    // Drehen: A rechts, B links, rechter Stick setzt die Lage direkt
    if (p.pressed(Button::A)) rotateTo(ctx, b, b.rot + 1);
    if (p.pressed(Button::B)) rotateTo(ctx, b, b.rot + 3);
    const Stick rs = p.right();
    if (rs.x > STICK_ROTATE) rotateTo(ctx, b, 1);
    else if (rs.x < -STICK_ROTATE) rotateTo(ctx, b, 3);
    else if (rs.y > STICK_ROTATE) rotateTo(ctx, b, 2);
    else if (rs.y < -STICK_ROTATE) rotateTo(ctx, b, 0);

    const uint16_t mask = kPieces[b.piece][b.rot];
    b.downFrames = p.held(Button::Down) ? b.downFrames + 1 : 0;
    b.leftFrames = p.held(Button::Left) ? b.leftFrames + 1 : 0;
    b.rightFrames = p.held(Button::Right) ? b.rightFrames + 1 : 0;

    // Schieben mit verzögerter Wiederholung
    if (b.leftFrames == 1 || b.leftFrames > DAS_DELAY) {
      if (fits(b, mask, b.x - 1, b.y)) { --b.x; ctx.audio.play(kMove); }
      if (b.leftFrames > DAS_DELAY) b.leftFrames = DAS_DELAY - DAS_REPEAT;
    }
    if (b.rightFrames == 1 || b.rightFrames > DAS_DELAY) {
      if (fits(b, mask, b.x + 1, b.y)) { ++b.x; ctx.audio.play(kMove); }
      if (b.rightFrames > DAS_DELAY) b.rightFrames = DAS_DELAY - DAS_REPEAT;
    }

    const bool soft = b.downFrames > SOFTDROP_DELAY;
    if (--b.dropFrames > 0 && !soft) return;
    b.dropFrames = gravity(b);
    if (soft) {
      b.score += b.level + 1;
      b.downFrames = 0;
    }
    if (fits(b, mask, b.x, b.y + 1)) {
      ++b.y;
      return;
    }
    lock(ctx, b, p, mask);
  }

  void lock(Context& ctx, Board& b, Player& p, uint16_t mask) {
    b.hasPiece = false;
    for (int cy = 0; cy < 4; ++cy)
      for (int cx = 0; cx < 4; ++cx) {
        if (!cellOf(mask, cx, cy)) continue;
        const int fy = b.y + cy;
        if (fy < 0) {  // ragt auch über die verdeckten Reihen hinaus: verloren
          topout(ctx, b, p);
          return;
        }
        b.field[fy][b.x + cx] = uint8_t(b.piece + 1);
      }
    ctx.audio.play(kLand);
    b.fullRows = 0;
    int n = 0;
    for (int r = 0; r < ROWS; ++r) {
      bool full = true;
      for (int c = 0; c < COLS && full; ++c) full = b.field[r][c] != 0;
      if (full) { b.fullRows |= 1u << r; ++n; }
    }
    if (n) {
      b.st = St::Clear;
      b.counter = CLEAR_TICKS;
      ctx.audio.play(n == 4 ? kClear4 : kClear);
      p.rumble(uint16_t(n == 4 ? 250 : 60));
    } else {
      b.st = St::Are;
      b.counter = 0;
    }
  }

  // Volle Reihen entfernen, Punkte und Stufe
  void finishClear(Context& ctx, Board& b) {
    (void)ctx;
    int n = 0;
    for (int r = 0; r < ROWS; ++r) {
      if (!(b.fullRows & (1u << r))) continue;
      std::memmove(b.field[1], b.field[0], size_t(r) * COLS);
      std::memset(b.field[0], 0, COLS);
      ++n;
    }
    b.fullRows = 0;
    b.lines = uint16_t(b.lines + n);
    b.score += kLineScore[n > 4 ? 4 : n] * (b.level + 1);
    if (b.level < b.lines / 10) ++b.level;
  }

  bool restore(const SaveData& sd) {
    for (int r = 0; r < ROWS; ++r)
      for (int c = 0; c < COLS; ++c)
        if (sd.field[r][c] > 7) return false;
    if (sd.piece > 6 || sd.next > 6 || sd.rot > 3 || sd.phase > 1) return false;
    if (sd.startLevel > MAX_START_LEVEL || sd.score < 0) return false;
    Board& b = boards_[0];
    std::memcpy(b.field, sd.field, sizeof b.field);
    b.piece = sd.piece;
    b.next = sd.next;
    b.rot = sd.rot;
    b.x = sd.x;
    b.y = sd.y;
    b.level = sd.level;
    b.startLevel = sd.startLevel;
    b.lines = sd.lines;
    b.score = sd.score;
    b.resumePhase = sd.phase;
    b.hasPiece = sd.phase == 0;
    if (b.hasPiece && !fits(b, kPieces[b.piece][b.rot], b.x, b.y)) return false;
    b.dropFrames = gravity(b);
    b.st = St::Resume;
    return true;
  }

  // ---- Zeichnen ----

  static void cell(Gfx& g, int fx, int c, int r, uint16_t col) {
    if (r >= HIDDEN) g.fillRect(fx + c * CELL, (r - HIDDEN) * CELL, CELL, CELL, col);
  }

  static unsigned shownLevel(const Board& b) { return b.st == St::Select ? b.startLevel : b.level; }

  // Score kompakt für die schmale Mitte bei zwei Spielern (max. 4 Zeichen)
  static void shortScore(char* buf, size_t n, int32_t s) {
    if (s < 10000) std::snprintf(buf, n, "%ld", long(s));
    else if (s < 1000000) std::snprintf(buf, n, "%ldK", long(s / 1000));
    else std::snprintf(buf, n, "%ldM", long(s / 1000000));
  }

  void drawPreview(Gfx& g, const Board& b, int x, int y) {
    const uint16_t mask = kPieces[b.next][0];
    for (int cy = 1; cy < 3; ++cy)  // Grundlage aller Steine liegt in Zeile 1-2
      for (int cx = 0; cx < 4; ++cx)
        if (cellOf(mask, cx, cy)) g.fillRect(x + cx * CELL, y + (cy - 1) * CELL, CELL, CELL, kColors[b.next + 1]);
  }

  void drawField(Context& ctx, const Board& b, int fx, uint16_t frame) {
    Gfx& g = ctx.gfx;
    g.vline(fx - 1, 0, Gfx::H, frame);
    g.vline(fx + COLS * CELL, 0, Gfx::H, frame);

    // Volle Reihen blinken (aus, an, aus, ...), wie im Original
    const bool hideFull = b.st == St::Clear && ((CLEAR_TICKS - b.counter) / CLEAR_BLINK) % 2 == 0;
    for (int r = 0; r < ROWS; ++r) {
      if (hideFull && (b.fullRows & (1u << r))) continue;
      for (int c = 0; c < COLS; ++c)
        if (b.field[r][c]) cell(g, fx, c, r, kColors[b.field[r][c]]);
    }
    const bool showPiece = b.hasPiece && (b.st == St::Drop || b.st == St::Resume);
    if (showPiece) {
      const uint16_t mask = kPieces[b.piece][b.rot];
      for (int cy = 0; cy < 4; ++cy)
        for (int cx = 0; cx < 4; ++cx)
          if (cellOf(mask, cx, cy)) cell(g, fx, b.x + cx, b.y + cy, kColors[b.piece + 1]);
    }

    // Meldungen im Feld (passen auch zu zweit)
    const int mid = fx + COLS * CELL / 2;
    auto centered = [&](int y, const char* s, uint16_t c, Font f = Font::Small) {
      g.text(mid - g.textWidth(s, f) / 2, y, s, c, f);
    };
    char buf[8];
    switch (b.st) {
      case St::Select: {
        centered(5, ctx.tr("LEVEL", "STUFE"), LABEL);
        std::snprintf(buf, sizeof buf, "%u", unsigned(b.startLevel));
        centered(12, buf, color::WHITE, Font::Large);
        if (b.startLevel > 0) { g.vline(mid - 6, 14, 3, LABEL); g.pixel(mid - 7, 15, LABEL); }
        if (b.startLevel < MAX_START_LEVEL) { g.vline(mid + 5, 14, 3, LABEL); g.pixel(mid + 6, 15, LABEL); }
        if (twoP() && (ctx.tick() / 30) % 2 == 0) centered(24, "A", color::YELLOW);  // allein steht es rechts
        break;
      }
      case St::Resume:
        g.fillRect(fx, 10, COLS * CELL, 13, color::BLACK);
        centered(11, "PAUSE", color::YELLOW);
        centered(17, "A", color::YELLOW);
        break;
      case St::Over:
        g.fillRect(fx, 9, COLS * CELL, 15, color::BLACK);
        if (ctx.lang() == Lang::De) {
          centered(12, "ENDE", color::RED);
        } else {
          centered(10, "GAME", color::RED);
          centered(16, "OVER", color::RED);
        }
        if (b.counter > 60) centered(26, "A", LABEL);
        break;
      default: break;
    }
  }

  void draw(Context& ctx) {
    Gfx& g = ctx.gfx;
    g.clear();
    uint16_t frame[2] = {ctx.input.player(0).color(), ctx.input.player(1).color()};
    char buf[16];

    if (!twoP()) {
      const Board& b = boards_[0];
      drawField(ctx, b, 1, frame[0]);
      constexpr int HX = 24;
      if (b.st != St::Select) drawPreview(g, b, HX, 1);
      g.text(HX + 10, 1, ctx.tr("SCORE", "PUNKTE"), LABEL);
      std::snprintf(buf, sizeof buf, "%ld", long(b.score));
      g.text(HX, 7, buf, color::WHITE);
      std::snprintf(buf, sizeof buf, "%s %u", ctx.tr("LEVEL", "STUFE"), unsigned(shownLevel(b)));
      g.text(HX, 14, buf, LABEL);
      std::snprintf(buf, sizeof buf, "%s %u", ctx.tr("LINES", "REIHEN"), unsigned(b.lines));
      g.text(HX, 20, buf, LABEL);
      if (b.st == St::Select) g.text(HX, 27, "A = START", color::YELLOW);
      return;
    }

    if (frame[0] == frame[1]) { frame[0] = COL_SIDE[0]; frame[1] = COL_SIDE[1]; }
    constexpr int FX2 = Gfx::W - 1 - COLS * CELL;  // rechtes Feld bis an den Rand
    drawField(ctx, boards_[0], 1, frame[0]);
    drawField(ctx, boards_[1], FX2, frame[1]);
    // Mitte (x 23-40): P1 oben links bündig (Vorschau, Punkte, Stufe),
    // P2 gespiegelt unten rechts bündig (Stufe, Punkte, Vorschau)
    constexpr int ML = 23, MR = 40;
    constexpr int kPreviewY[2] = {0, 28}, kScoreY[2] = {5, 22}, kLevelY[2] = {10, 17};
    for (int i = 0; i < 2; ++i) {
      const Board& b = boards_[i];
      auto at = [&](const char* s) { return i == 0 ? ML : MR + 1 - g.textWidth(s); };
      if (b.st != St::Select) drawPreview(g, b, i == 0 ? ML : MR - 7, kPreviewY[i]);
      shortScore(buf, sizeof buf, b.score);
      g.text(at(buf), kScoreY[i], buf, frame[i]);
      std::snprintf(buf, sizeof buf, "%s%u", ctx.tr("LV", "ST"), unsigned(shownLevel(b)));
      g.text(at(buf), kLevelY[i], buf, LABEL);
    }
  }

  Board boards_[2];
};

}  // namespace

PD_REGISTER_GAME(Bloecke, {
  .id          = "bloecke",
  .name        = "BLOCKS",
  .icon        = assets::icon,
  .scoreMode   = ScoreMode::Higher,
  .minPlayers  = 1,
  .maxPlayers  = 2,
  .saveVersion = 2,  // 2: Feld 18 Reihen hoch
  .stickAsDpad = true,
  .nameDe      = "BLOECKE",
})
