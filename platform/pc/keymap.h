#pragma once
// Tastenbelegung des PC-Simulators als INI-Datei (SPEC 15). Ohne SDL, damit testbar:
// Tastennamen löst der Aufrufer über resolve/nameOf in Scancodes auf (0 = keine Taste).
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace pd::pc {

// Ziele einer Taste: die 14 Buttons in Bitreihenfolge von pd::Button, dann 8 Stick-Richtungen.
enum KeyTarget : int {
  kTgtButtons = 14,
  kTgtLxNeg = 14, kTgtLxPos, kTgtLyNeg, kTgtLyPos,
  kTgtRxNeg, kTgtRxPos, kTgtRyNeg, kTgtRyPos,
  kTgtCount
};
constexpr int kKeysPerTarget = 4;
constexpr int kKeyLayouts = 2;

struct KeyLayout {
  uint16_t keys[kTgtCount][kKeysPerTarget] = {};  // Scancodes, 0 = frei
};
struct KeyMap {
  KeyLayout layout[kKeyLayouts];
};

KeyMap defaultKeyMap();
const char* keyTargetName(int target);  // "a", "start", "lstick_left", ...

using KeyResolve = std::function<int(const std::string&)>;   // Name -> Scancode, 0 = unbekannt
using KeyNameOf = std::function<std::string(int)>;           // Scancode -> Name

// Liest INI-Text in map (vorher mit Vorgaben füllen). Ein Ziel, das in einer Sektion
// mit gültiger Taste oder leerem Wert vorkommt, ersetzt seine Vorgaben; mehrere Zeilen
// für dasselbe Ziel ergeben mehrere Tasten. Probleme landen mit Zeilennummer in warnings.
void parseKeyIni(const std::string& text, KeyMap& map, const KeyResolve& resolve,
                 std::vector<std::string>& warnings);

std::string writeKeyIni(const KeyMap& map, const KeyNameOf& nameOf);

}  // namespace pd::pc
