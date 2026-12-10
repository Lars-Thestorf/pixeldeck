// Tastenbelegung des PC-Simulators: INI lesen und schreiben (SPEC 15)
#include <doctest.h>

#include <map>

#include "keymap.h"

using namespace pd::pc;

namespace {

// Stub statt SDL: ein paar Namen mit festen Nummern
const std::map<std::string, int> kKeys = {
    {"Ö", 51}, {";", 51}, {"Space", 44}, {"J", 13}, {"Up", 82}, {"=", 46}, {"#", 50}};

int resolve(const std::string& n) {
  auto it = kKeys.find(n);
  return it == kKeys.end() ? 0 : it->second;
}

std::string nameOf(int sc) {
  for (const auto& [n, v] : kKeys)
    if (v == sc && n != ";") return n;
  return "scancode:" + std::to_string(sc);
}

}  // namespace

TEST_CASE("keymap: Zeilen ersetzen die Vorgabe, nicht genannte bleiben") {
  KeyMap m = defaultKeyMap();
  const KeyMap def = m;
  std::vector<std::string> w;
  parseKeyIni("\xEF\xBB\xBF# Kommentar\r\n[Keyboard1]\r\nA = Space\r\na = J\r\nB =\r\n"
              "[keyboard2]\nup = =\nx = #\n",
              m, resolve, w);
  CHECK(w.empty());
  CHECK(m.layout[0].keys[0][0] == 44);
  CHECK(m.layout[0].keys[0][1] == 13);
  CHECK(m.layout[0].keys[0][2] == 0);
  CHECK(m.layout[0].keys[1][0] == 0);                          // B freigegeben
  CHECK(m.layout[0].keys[8][0] == def.layout[0].keys[8][0]);   // up unverändert
  CHECK(m.layout[1].keys[8][0] == 46);
  CHECK(m.layout[1].keys[2][0] == 50);
}

TEST_CASE("keymap: Fehler melden, Vorgabe behalten") {
  KeyMap m = defaultKeyMap();
  const KeyMap def = m;
  std::vector<std::string> w;
  parseKeyIni("a = X\n[keyboard3]\na = J\n[keyboard1]\nfoo = J\na = Nix\nb\n", m, resolve, w);
  CHECK(w.size() == 6);
  CHECK(m.layout[0].keys[0][0] == def.layout[0].keys[0][0]);
}

TEST_CASE("keymap: geschriebene Datei ergibt wieder dieselbe Belegung") {
  KeyMap m = defaultKeyMap();
  m.layout[1].keys[0][1] = 44;
  m.layout[1].keys[14][0] = 82;
  const std::string text = writeKeyIni(m, nameOf);
  CHECK(text.find("a = Ö") != std::string::npos);
  KeyMap back;  // leer, alles muss aus der Datei kommen
  for (auto& l : back.layout)
    for (auto& t : l.keys) t[0] = 999;
  std::vector<std::string> w;
  parseKeyIni(text, back, [](const std::string& n) {
    if (n.compare(0, 9, "scancode:") == 0) return std::stoi(n.substr(9));
    return resolve(n);
  }, w);
  CHECK(w.empty());
  for (int l = 0; l < kKeyLayouts; ++l)
    for (int t = 0; t < kTgtCount; ++t)
      for (int i = 0; i < kKeysPerTarget; ++i)
        CHECK(back.layout[l].keys[t][i] == m.layout[l].keys[t][i]);
}
