#pragma once
#include <cstdint>

namespace kisten {

// Eine Levelsammlung ("Welt"). Format der Level siehe levels.cpp.
struct World {
  const char* name;
  const char* const* levels;
  uint16_t count;
};

extern const World kWorlds[];
extern const int kWorldCount;

// Größte Level aller Sammlungen: 27x16 Felder, passen also mit mind. 2 px pro Feld.
constexpr int MAX_W = 32, MAX_H = 16;

}  // namespace kisten
