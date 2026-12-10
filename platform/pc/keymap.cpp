#include "keymap.h"

#include <cstdio>

namespace pd::pc {
namespace {

// Ziele in Bitreihenfolge von pd::Button, dann Stick-Richtungen
const char* const kNames[kTgtCount] = {
    "a", "b", "x", "y", "l", "r", "start", "select",
    "up", "down", "left", "right", "l3", "r3",
    "lstick_left", "lstick_right", "lstick_up", "lstick_down",
    "rstick_left", "rstick_right", "rstick_up", "rstick_down",
};

// Scancodes = USB-HID-Usage-IDs (identisch mit SDL_Scancode, geprüft in sdl_hal.cpp)
enum : uint16_t {
  A = 4, B = 5, D = 7, E = 8, F = 9, H = 11, I = 12, K = 14, O = 18, P = 19, Q = 20,
  S = 22, T = 23, W = 26, N1 = 30, N2 = 31, RETURN = 40, SEMICOLON = 51, PERIOD = 55,
  HOME = 74, PAGEUP = 75, DEL = 76, END = 77, PAGEDOWN = 78,
  RIGHT = 79, LEFT = 80, DOWN = 81, UP = 82,
  KP_4 = 92, KP_5 = 93, KP_6 = 94, KP_8 = 96, KP_0 = 98, RSHIFT = 229,
};

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
  while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
  return s.substr(a, b - a);
}

std::string lower(std::string s) {
  for (char& c : s)
    if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
  return s;
}

std::string warn(int line, const std::string& msg) {
  char buf[24];
  std::snprintf(buf, sizeof buf, "Zeile %d: ", line);
  return buf + msg;
}

}  // namespace

const char* keyTargetName(int t) { return t >= 0 && t < kTgtCount ? kNames[t] : "?"; }

KeyMap defaultKeyMap() {
  KeyMap m;
  // Layout 1, rechte Hälfte: Pfeile, Aktionstasten als Raute um L
  const uint16_t k1[kTgtCount] = {SEMICOLON, PERIOD, O, K, I, P, RETURN, RSHIFT,
                                  UP, DOWN, LEFT, RIGHT, KP_0, PAGEUP,
                                  KP_4, KP_6, KP_8, KP_5, DEL, PAGEDOWN, HOME, END};
  // Layout 2, linke Hälfte: WASD, Aktionstasten als Raute um G, ohne Sticks
  const uint16_t k2[kTgtCount] = {H, B, T, F, Q, E, N2, N1, W, S, A, D};
  for (int t = 0; t < kTgtCount; ++t) {
    m.layout[0].keys[t][0] = k1[t];
    m.layout[1].keys[t][0] = k2[t];
  }
  return m;
}

void parseKeyIni(const std::string& text, KeyMap& map, const KeyResolve& resolve,
                 std::vector<std::string>& warnings) {
  int section = -1;
  bool touched[kKeyLayouts][kTgtCount] = {};
  size_t pos = 0;
  int lineNo = 0;
  if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) pos = 3;  // UTF-8-BOM (Windows-Editor)
  while (pos <= text.size()) {
    size_t end = text.find('\n', pos);
    if (end == std::string::npos) end = text.size();
    const std::string line = trim(text.substr(pos, end - pos));
    pos = end + 1;
    ++lineNo;
    if (line.empty() || line[0] == '#') continue;

    if (line[0] == '[') {
      const std::string name = lower(trim(line.substr(1, line.find(']') - 1)));
      if (line.back() != ']') {
        warnings.push_back(warn(lineNo, "Sektion ohne ']'"));
        section = -1;
      } else if (name == "keyboard1" || name == "tastatur1") {
        section = 0;
      } else if (name == "keyboard2" || name == "tastatur2") {
        section = 1;
      } else {
        warnings.push_back(warn(lineNo, "unbekannte Sektion [" + name + "]"));
        section = -1;
      }
      continue;
    }

    const size_t eq = line.find('=');
    if (eq == std::string::npos) {
      warnings.push_back(warn(lineNo, "'=' fehlt"));
      continue;
    }
    if (section < 0) {
      warnings.push_back(warn(lineNo, "Eintrag außerhalb von [keyboard1]/[keyboard2]"));
      continue;
    }
    const std::string key = lower(trim(line.substr(0, eq)));
    const std::string value = trim(line.substr(eq + 1));
    int target = -1;
    for (int t = 0; t < kTgtCount; ++t)
      if (key == kNames[t]) target = t;
    if (target < 0) {
      warnings.push_back(warn(lineNo, "unbekannte Funktion '" + key + "'"));
      continue;
    }
    int sc = 0;
    if (!value.empty()) {
      sc = resolve(value);
      if (sc <= 0 || sc > 0xFFFF) {
        warnings.push_back(warn(lineNo, "unbekannte Taste '" + value + "', Vorgabe bleibt"));
        continue;
      }
    }
    uint16_t* slots = map.layout[section].keys[target];
    if (!touched[section][target]) {  // erste gültige Zeile ersetzt die Vorgabe
      touched[section][target] = true;
      for (int i = 0; i < kKeysPerTarget; ++i) slots[i] = 0;
    }
    if (sc == 0) continue;
    int i = 0;
    while (i < kKeysPerTarget && slots[i] != 0 && slots[i] != sc) ++i;
    if (i == kKeysPerTarget)
      warnings.push_back(warn(lineNo, "mehr als 4 Tasten für '" + key + "'"));
    else
      slots[i] = uint16_t(sc);
  }
}

std::string writeKeyIni(const KeyMap& map, const KeyNameOf& nameOf) {
  std::string s =
      "# pixeldeck: Tastenbelegung des PC-Simulators\n"
      "#\n"
      "# Wird beim Start gelesen, F5 lädt sie im laufenden Simulator neu.\n"
      "# Fehlt die Datei, legt pixeldeck sie mit der Standardbelegung neu an:\n"
      "# Datei löschen stellt also alles zurück.\n"
      "#\n"
      "# Tasten heißen wie ihre Beschriftung im eingestellten Tastaturlayout, z. B.\n"
      "# A, Ö, Space, Return, Left Shift, Right Ctrl, Up, Keypad 8, PageUp, F3.\n"
      "# Alternativ die Position als Scancode-Nummer: scancode:51\n"
      "# Tasten, die SDL nicht zuordnen kann, über den Rohcode des Systems: raw:0x63\n"
      "# Drückt man im Simulator eine freie Taste, steht ihr Name im Log (Konsole).\n"
      "#\n"
      "# Mehrere Tasten für eine Funktion: Zeile wiederholen (höchstens 4).\n"
      "# Leerer Wert (\"a =\") gibt die Funktion frei. Nicht aufgeführte Funktionen\n"
      "# behalten die Standardbelegung. Esc beendet, F2 schaltet die LED-Optik.\n"
      "#\n"
      "# keyboard1 ist das Hauptgerät (Spieler 1, Start+Select öffnet das Systemmenü),\n"
      "# keyboard2 ein zweiter Spieler an derselben Tastatur, Beitritt mit A.\n";
  for (int l = 0; l < kKeyLayouts; ++l) {
    s += "\n[keyboard" + std::to_string(l + 1) + "]\n";
    for (int t = 0; t < kTgtCount; ++t) {
      if (t == kTgtLxNeg) s += "# Sticks (Analog, Vollausschlag)\n";
      const uint16_t* slots = map.layout[l].keys[t];
      bool any = false;
      for (int i = 0; i < kKeysPerTarget; ++i) {
        if (!slots[i]) continue;
        s += std::string(kNames[t]) + " = " + nameOf(slots[i]) + "\n";
        any = true;
      }
      if (!any) s += std::string(kNames[t]) + " =\n";
    }
  }
  return s;
}

}  // namespace pd::pc
