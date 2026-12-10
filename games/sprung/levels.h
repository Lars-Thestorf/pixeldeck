#pragma once
#include <cstdint>
#include <cstring>

namespace sprung {

constexpr int TILE = 4, ROWS = 8;  // 8 Reihen zu 4 px = 32 px Höhe
constexpr int MAX_SEGS = 64;
constexpr int MAX_CHUNK_W = 90;  // breitester Endlos-Abschnitt, 2 Takte (Puffergröße in game.cpp)

// Ein Abschnitt: 8 gleich lange Zeilen, oben nach unten. Zeichen siehe physics.h.
struct Seg {
  const char* rows[ROWS];
  bool fork = false;  // Weggabelung: das Portal darf man auslassen (Test prüft beide Wege)
};
inline int segWidth(const Seg& s) { return int(std::strlen(s.rows[0])); }

struct Tune {          // Musik: 16 Achtel, 0 = Pause
  uint16_t bass[16];
  uint16_t lead[16];
};

struct Level {
  const char* nameEn;
  const char* nameDe;
  const Seg* const* segs;
  uint8_t count;
  uint8_t tune;                 // Index in kTunes
  uint16_t bg, fill, edge;      // Farben (RGB565): Hintergrund, Block, Blockkante
};

constexpr int kLevelCount = 5;
extern const Level kLevels[kLevelCount];

// Abschnitte für den Endlos-Modus, taktfest: 45 oder 90 Spalten breit (1 oder 2 Takte),
// alle Drücke auf Achteln. Jeder beginnt und endet mit der Figur ruhig am Boden, normale
// Schwerkraft, Taste los (Übergangsregel siehe levels.cpp). tier: 0 leicht, 1 mittel, 2 schwer.
struct Chunk {
  const Seg* seg;
  uint8_t tier;
};
extern const Chunk kChunks[];
extern const int kChunkCount;

extern const Tune kTunes[];
extern const int kTuneCount;

}  // namespace sprung
