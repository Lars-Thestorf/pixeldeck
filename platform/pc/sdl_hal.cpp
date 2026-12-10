// HAL-Implementierung für den PC-Simulator (SDL3).
#include <SDL3/SDL.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "pd/hal/app.h"
#include "pd/hal/display.h"
#include "pd/hal/input.h"
#include "pd/hal/log.h"
#include "pd/hal/power.h"
#include "pd/hal/random.h"
#include "pd/hal/time.h"
#include "pd/input.h"
#include "keymap.h"
#include "sim.h"

namespace pd::pc {
namespace {

constexpr int MW = 64, MH = 32;  // Matrix

struct State {
  SimConfig cfg;
  SDL_Window* win = nullptr;
  SDL_Renderer* ren = nullptr;
  SDL_Texture* tex = nullptr;    // 64x32 RGB565
  SDL_Texture* mask = nullptr;   // LED-Maske in Zielgröße
  int maskScale = 0;
  uint8_t brightness = 255;
  bool quit = false;
  bool videoOk = false;
  uint16_t lastFrame[MW * MH] = {};
  uint64_t virtualUs = 0;        // Uhr im Headless-Modus
  uint32_t fuzzState = 1;
  static constexpr int kMaxFuzz = 4;  // Slot 0 + bis zu 3 Zufalls-Gamepads
  uint16_t fuzzButtons[kMaxFuzz] = {};
  int8_t fuzzAxes[kMaxFuzz][4] = {};
  struct Pad {
    SDL_Gamepad*   gp = nullptr;
    SDL_JoystickID jid = 0;
    uint32_t       id = 0;
    char           name[16] = {};
  };
  static constexpr int kMaxPads = 6;
  Pad pads[kMaxPads];
  KeyMap keys = defaultKeyMap();
  std::string keyFile;           // Pfad der geladenen INI, leer = nur Vorgaben
  // Tasten, für die SDL keinen Scancode kennt (z. B. Wine mit nicht erkanntem Layout),
  // belegt die INI als "raw:0x63"; intern Code kRawBase + Index, Zustand aus den Events
  static constexpr int kRawBase = 0x1000, kRawCount = 0x200;
  bool rawDown[kRawCount] = {};
  bool keyLogged[SDL_SCANCODE_COUNT + kRawCount] = {};  // freie Taste schon gemeldet
} g;

// Rohcode der Plattform -> interner Code (0 = nicht darstellbar). Einfache Codes
// 0x01-0xFF und erweiterte 0xE0xx (Windows-Scancodes).
int rawToCode(unsigned raw) {
  if (raw > 0 && raw < 0x100) return State::kRawBase + int(raw);
  if ((raw >> 8) == 0xE0) return State::kRawBase + 0x100 + int(raw & 0xFF);
  return 0;
}
bool isRawCode(int code) { return code >= State::kRawBase && code < State::kRawBase + State::kRawCount; }
int logIndex(int code) {
  return isRawCode(code) ? SDL_SCANCODE_COUNT + code - State::kRawBase : code;
}

// interner Code einer Taste aus dem Event: SDL-Scancode, sonst Rohcode
int eventCode(const SDL_KeyboardEvent& k) {
  if (k.scancode != SDL_SCANCODE_UNKNOWN && k.scancode < SDL_SCANCODE_COUNT) return int(k.scancode);
  return rawToCode(k.raw);
}

// keymap.cpp kennt SDL nicht und nutzt die USB-HID-Nummern direkt
static_assert(SDL_SCANCODE_A == 4 && SDL_SCANCODE_SEMICOLON == 51 && SDL_SCANCODE_UP == 82 &&
              SDL_SCANCODE_KP_0 == 98 && SDL_SCANCODE_RSHIFT == 229, "Scancodes");

// Tastenname -> Scancode: zuerst nach Beschriftung im aktuellen Layout ("Ö" auf
// deutscher Tastatur), dann SDL-Scancode-Name (US-Position), dann "scancode:<n>".
int resolveKey(const std::string& name) {
  if (name.compare(0, 9, "scancode:") == 0) {
    char* end = nullptr;
    const long v = std::strtol(name.c_str() + 9, &end, 10);
    return (*end == 0 && v > 0 && v < SDL_SCANCODE_COUNT) ? int(v) : 0;
  }
  if (name.compare(0, 4, "raw:") == 0) {
    char* end = nullptr;
    const unsigned long v = std::strtoul(name.c_str() + 4, &end, 0);
    return *end == 0 ? rawToCode(unsigned(v)) : 0;
  }
  const SDL_Keycode key = SDL_GetKeyFromName(name.c_str());
  if (key != SDLK_UNKNOWN) {
    const SDL_Scancode sc = SDL_GetScancodeFromKey(key, nullptr);
    if (sc != SDL_SCANCODE_UNKNOWN) return int(sc);
  }
  return int(SDL_GetScancodeFromName(name.c_str()));
}

// Scancode -> Name nach Beschriftung, der beim Einlesen wieder dieselbe Taste ergibt
std::string keyName(int sc) {
  if (isRawCode(sc)) {
    const int i = sc - State::kRawBase;
    char buf[16];
    std::snprintf(buf, sizeof buf, "raw:0x%x", unsigned(i < 0x100 ? i : 0xE000 | (i & 0xFF)));
    return buf;
  }
  const SDL_Keycode key = SDL_GetKeyFromScancode(SDL_Scancode(sc), SDL_KMOD_NONE, false);
  const char* n = SDL_GetKeyName(key);
  if (n && *n && resolveKey(n) == sc) return n;
  n = SDL_GetScancodeName(SDL_Scancode(sc));
  if (n && *n && resolveKey(n) == sc) return n;
  return "scancode:" + std::to_string(sc);
}

bool fileExists(const std::string& path) {
  SDL_PathInfo info;
  return SDL_GetPathInfo(path.c_str(), &info) && info.type == SDL_PATHTYPE_FILE;
}

// Datei suchen: --keys, sonst neben dem Programm, sonst im Datenordner.
// Fehlt sie, mit der Standardbelegung anlegen (neben dem Programm, falls beschreibbar).
std::string findKeyFile() {
  constexpr const char* kName = "pixeldeck-keys.ini";
  std::vector<std::string> cand;
  if (!g.cfg.keyFile.empty()) {
    cand.push_back(g.cfg.keyFile);
  } else {
    if (const char* base = SDL_GetBasePath()) cand.push_back(std::string(base) + kName);
    std::string data = dataDirPath();
    if (!data.empty() && data.back() != '/' && data.back() != '\\') data += '/';
    cand.push_back(data + kName);
  }
  for (const std::string& c : cand)
    if (fileExists(c)) return c;
  const std::string text = writeKeyIni(defaultKeyMap(), keyName);
  for (const std::string& c : cand) {
    if (c == cand.back() && cand.size() > 1) {  // Datenordner evtl. noch nicht angelegt
      const size_t slash = c.find_last_of("/\\");
      if (slash != std::string::npos) SDL_CreateDirectory(c.substr(0, slash).c_str());
    }
    if (SDL_SaveFile(c.c_str(), text.data(), text.size())) {
      std::fprintf(stderr, "[INFO] Tastenbelegung angelegt: %s\n", c.c_str());
      return c;
    }
  }
  std::fprintf(stderr, "[WARN] Tastenbelegung konnte nicht angelegt werden (%s), "
               "Standardbelegung aktiv\n", cand.front().c_str());
  return {};
}

void printKeySummary() {
  for (int l = 0; l < kKeyLayouts; ++l) {
    std::string s;
    static const int kShow[] = {8, 9, 10, 11, 0, 1, 2, 3, 4, 5, 6, 7};
    for (int t : kShow) {
      s += s.empty() ? "" : ", ";
      s += std::string(keyTargetName(t)) + "=";
      const uint16_t* slots = g.keys.layout[l].keys[t];
      bool any = false;
      for (int i = 0; i < kKeysPerTarget; ++i)
        if (slots[i]) { s += (any ? "/" : "") + keyName(slots[i]); any = true; }
      if (!any) s += "-";
    }
    std::fprintf(stderr, "[INFO] Tastatur %d: %s\n", l + 1, s.c_str());
  }
}

void loadKeys() {
  g.keys = defaultKeyMap();
  g.keyFile = findKeyFile();
  if (g.keyFile.empty()) { printKeySummary(); return; }
  size_t size = 0;
  void* data = SDL_LoadFile(g.keyFile.c_str(), &size);
  if (!data) {
    std::fprintf(stderr, "[WARN] Tastenbelegung %s: %s, Standardbelegung aktiv\n",
                 g.keyFile.c_str(), SDL_GetError());
    printKeySummary();
    return;
  }
  const std::string text(static_cast<const char*>(data), size);
  SDL_free(data);
  std::vector<std::string> warnings;
  parseKeyIni(text, g.keys, resolveKey, warnings);
  for (const std::string& w : warnings)
    std::fprintf(stderr, "[WARN] %s, %s\n", g.keyFile.c_str(), w.c_str());
  std::fprintf(stderr, "[INFO] Tastenbelegung aus %s (F5 lädt neu)\n", g.keyFile.c_str());
  printKeySummary();
  std::memset(g.keyLogged, 0, sizeof g.keyLogged);
}

bool keyMapped(int sc) {
  for (const KeyLayout& l : g.keys.layout)
    for (const auto& slots : l.keys)
      for (uint16_t k : slots)
        if (k == sc) return true;
  return false;
}

// Stabile Geräte-ID eines Gamepads: GUID + Seriennummer, bei gleichen Geräten ohne
// Seriennummer zusätzlich die Reihenfolge. Hohes Bit gesetzt (Tastaturen: 1, 2).
uint32_t padId(SDL_Gamepad* gp) {
  char guid[64] = {};
  SDL_GUIDToString(SDL_GetJoystickGUID(SDL_GetGamepadJoystick(gp)), guid, sizeof guid);
  uint32_t h = 2166136261u;
  auto mix = [&h](const char* s) {
    for (; s && *s; ++s) h = (h ^ uint8_t(*s)) * 16777619u;
  };
  mix(guid);
  mix(SDL_GetGamepadSerial(gp));
  for (;;) {  // gleiche ID schon vergeben -> weiterzählen
    bool dup = false;
    for (const State::Pad& p : g.pads)
      if (p.gp && p.id == (h | 0x80000000u)) dup = true;
    if (!dup) break;
    h = h * 16777619u + 1;
  }
  return h | 0x80000000u;
}

void openPad(SDL_JoystickID jid) {
  for (State::Pad& p : g.pads)
    if (p.gp && p.jid == jid) return;
  for (State::Pad& p : g.pads) {
    if (p.gp) continue;
    SDL_Gamepad* gp = SDL_OpenGamepad(jid);
    if (!gp) { std::fprintf(stderr, "[WARN] Gamepad: %s\n", SDL_GetError()); return; }
    p.id = padId(gp);
    p.gp = gp;
    p.jid = jid;
    const char* n = SDL_GetGamepadName(gp);
    int k = 0;
    for (; n && n[k] && k < int(sizeof p.name) - 1; ++k) {
      char c = n[k];
      if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
      p.name[k] = (c >= 32 && c <= 126) ? c : ' ';
    }
    if (k == 0) std::snprintf(p.name, sizeof p.name, "GAMEPAD");
    std::fprintf(stderr, "[INFO] Gamepad verbunden: %s (id %08x), A drücken zum Mitspielen\n",
                 n ? n : "?", unsigned(p.id));
    return;
  }
  std::fprintf(stderr, "[WARN] Gamepad ignoriert, schon %d verbunden\n", State::kMaxPads);
}

void closePad(SDL_JoystickID jid) {
  for (State::Pad& p : g.pads)
    if (p.gp && p.jid == jid) {
      std::fprintf(stderr, "[INFO] Gamepad getrennt: %s\n", p.name);
      SDL_CloseGamepad(p.gp);
      p = State::Pad{};
    }
}

// -32768..32767 -> -127..127 mit Totzone [Annahme] ca. 25 %
int8_t padAxis(SDL_Gamepad* gp, SDL_GamepadAxis a) {
  constexpr int kDead = 8000;
  int v = SDL_GetGamepadAxis(gp, a);
  const int mag = v < 0 ? -v : v;
  if (mag <= kDead) return 0;
  int out = (mag - kDead) * 127 / (32767 - kDead);
  if (out > 127) out = 127;
  return int8_t(v < 0 ? -out : out);
}

uint32_t fuzzNext() {  // xorshift32
  uint32_t x = g.fuzzState;
  x ^= x << 13; x ^= x >> 17; x ^= x << 5;
  return g.fuzzState = x;
}

void logSdlError(const char* what) {
  std::fprintf(stderr, "[ERROR] %s: %s\n", what, SDL_GetError());
}

// Maske: dunkle Fläche mit runden, transparenten Löchern pro LED (kantengeglättet).
void rebuildMask(int s) {
  if (g.mask) { SDL_DestroyTexture(g.mask); g.mask = nullptr; }
  g.maskScale = s;
  const int w = MW * s, h = MH * s;
  std::vector<uint8_t> px(size_t(w) * h * 4);
  const float r = s * 0.42f, c = (s - 1) * 0.5f;
  std::vector<uint8_t> cell(size_t(s) * s);
  for (int y = 0; y < s; ++y)
    for (int x = 0; x < s; ++x) {
      float d = std::sqrt((x - c) * (x - c) + (y - c) * (y - c));
      float a = d - r + 0.5f;
      a = a < 0 ? 0 : (a > 1 ? 1 : a);
      cell[size_t(y) * s + x] = uint8_t(a * 255.0f + 0.5f);
    }
  for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x) {
      uint8_t* p = &px[(size_t(y) * w + x) * 4];
      p[0] = p[1] = p[2] = 10;
      p[3] = cell[size_t(y % s) * s + (x % s)];
    }
  g.mask = SDL_CreateTexture(g.ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
  if (!g.mask) { logSdlError("Maske"); return; }
  SDL_UpdateTexture(g.mask, nullptr, px.data(), w * 4);
  SDL_SetTextureBlendMode(g.mask, SDL_BLENDMODE_BLEND);
  SDL_SetTextureScaleMode(g.mask, SDL_SCALEMODE_NEAREST);
}

void handleEvents() {
  SDL_Event ev;
  while (SDL_PollEvent(&ev)) {
    switch (ev.type) {
      case SDL_EVENT_QUIT:
        g.quit = true;
        break;
      case SDL_EVENT_GAMEPAD_ADDED:
        openPad(ev.gdevice.which);
        break;
      case SDL_EVENT_GAMEPAD_REMOVED:
        closePad(ev.gdevice.which);
        break;
      case SDL_EVENT_KEY_UP:
      case SDL_EVENT_KEY_DOWN:
        if (g.cfg.logKeys)  // Fehlersuche: was SDL vom System bekommt
          std::fprintf(stderr, "[INFO] Taste %s: scancode %d \"%s\", keycode 0x%x \"%s\", raw 0x%x%s\n",
                       ev.type == SDL_EVENT_KEY_DOWN ? "unten" : "oben", int(ev.key.scancode),
                       SDL_GetScancodeName(ev.key.scancode), unsigned(ev.key.key),
                       SDL_GetKeyName(ev.key.key), unsigned(ev.key.raw),
                       ev.key.repeat ? " (Wiederholung)" : "");
        if (const int code = eventCode(ev.key); isRawCode(code))
          g.rawDown[code - State::kRawBase] = ev.type == SDL_EVENT_KEY_DOWN;
        if (ev.type == SDL_EVENT_KEY_UP || ev.key.repeat) break;
        if (ev.key.scancode == SDL_SCANCODE_ESCAPE) g.quit = true;
        if (ev.key.scancode == SDL_SCANCODE_F2) {
          g.cfg.led = !g.cfg.led;
          std::fprintf(stderr, "[INFO] Anzeige: %s\n", g.cfg.led ? "LED-Optik" : "Pixel");
        } else if (ev.key.scancode == SDL_SCANCODE_F5) {
          loadKeys();
        } else if (const int code = eventCode(ev.key);
                   code && ev.key.scancode != SDL_SCANCODE_ESCAPE && !keyMapped(code) &&
                   !g.keyLogged[logIndex(code)]) {
          // hilft beim Bearbeiten der INI: Name der Taste, wie sie dort einzutragen ist
          g.keyLogged[logIndex(code)] = true;
          std::fprintf(stderr, "[INFO] Taste \"%s\" ist nicht belegt\n", keyName(code).c_str());
        }
        break;
      case SDL_EVENT_WINDOW_FOCUS_LOST:  // wie SDL selbst: ohne Fokus gilt nichts als gedrückt
        std::memset(g.rawDown, 0, sizeof g.rawDown);
        break;
      default:
        break;
    }
  }
}

bool anyHeld(const bool* k, const uint16_t* slots) {
  for (int i = 0; i < kKeysPerTarget; ++i)
    if (slots[i] && (isRawCode(slots[i]) ? g.rawDown[slots[i] - State::kRawBase]
                                         : slots[i] < SDL_SCANCODE_COUNT && k[slots[i]]))
      return true;
  return false;
}

// Tastenzustand eines Layouts als Rohdaten (Buttons und Sticks)
pd::hal::input::RawInput readLayout(const bool* k, const KeyLayout& l) {
  pd::hal::input::RawInput r{0, 0, 0, 0, 0};
  for (int t = 0; t < kTgtButtons; ++t)
    if (anyHeld(k, l.keys[t])) r.buttons |= uint16_t(1u << t);
  auto axis = [&](int neg) {
    return int8_t((anyHeld(k, l.keys[neg + 1]) ? 127 : 0) - (anyHeld(k, l.keys[neg]) ? 127 : 0));
  };
  r.lx = axis(kTgtLxNeg);
  r.ly = axis(kTgtLyNeg);
  r.rx = axis(kTgtRxNeg);
  r.ry = axis(kTgtRyNeg);
  return r;
}

}  // namespace

SimConfig& config() { return g.cfg; }

bool writeLastFrame(const char* path) { return writePng(path, g.lastFrame, MW, MH); }

void shutdown() {
  for (State::Pad& p : g.pads)
    if (p.gp) SDL_CloseGamepad(p.gp);
  if (g.mask) SDL_DestroyTexture(g.mask);
  if (g.tex) SDL_DestroyTexture(g.tex);
  if (g.ren) SDL_DestroyRenderer(g.ren);
  if (g.win) SDL_DestroyWindow(g.win);
  g = State{};
  SDL_Quit();
}

}  // namespace pd::pc

// ---------------------------------------------------------------------------
namespace pd::hal {
using pd::pc::g;

namespace display {

void init() {
  if (g.videoOk) return;
  g.fuzzState = g.cfg.fuzzSeed ? g.cfg.fuzzSeed : 1;
  if (g.cfg.headless) return;
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) { pd::pc::logSdlError("SDL_Init"); g.quit = true; return; }
  const int s = g.cfg.scale < 1 ? 1 : g.cfg.scale;
  g.win = SDL_CreateWindow("pixeldeck", pd::pc::MW * s, pd::pc::MH * s,
                           SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
  if (!g.win) { pd::pc::logSdlError("SDL_CreateWindow"); g.quit = true; return; }
  g.ren = SDL_CreateRenderer(g.win, nullptr);
  if (!g.ren) { pd::pc::logSdlError("SDL_CreateRenderer"); g.quit = true; return; }
  g.tex = SDL_CreateTexture(g.ren, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                            pd::pc::MW, pd::pc::MH);
  if (!g.tex) { pd::pc::logSdlError("SDL_CreateTexture"); g.quit = true; return; }
  SDL_SetTextureScaleMode(g.tex, SDL_SCALEMODE_NEAREST);
  g.videoOk = true;
  std::fprintf(stderr,
               "[INFO] Simulator: Esc beendet, F2 schaltet LED-Optik/Pixel, F5 lädt die "
               "Tastenbelegung neu. Tastatur 2 und Gamepads treten per A bei.\n");
  pd::pc::loadKeys();
}

void present(const uint16_t* fb) {
  std::memcpy(g.lastFrame, fb, sizeof g.lastFrame);
  pd::pc::audioFrame();
  if (!g.videoOk) return;
  SDL_UpdateTexture(g.tex, nullptr, fb, pd::pc::MW * 2);

  int ow = 0, oh = 0;
  SDL_GetCurrentRenderOutputSize(g.ren, &ow, &oh);
  int s = ow / pd::pc::MW < oh / pd::pc::MH ? ow / pd::pc::MW : oh / pd::pc::MH;
  if (s < 1) s = 1;
  const SDL_FRect dst{float((ow - pd::pc::MW * s) / 2), float((oh - pd::pc::MH * s) / 2),
                      float(pd::pc::MW * s), float(pd::pc::MH * s)};
  const bool led = g.cfg.led && s >= 4;

  SDL_SetRenderDrawColor(g.ren, 0, 0, 0, 255);
  SDL_RenderClear(g.ren);
  SDL_SetTextureColorMod(g.tex, g.brightness, g.brightness, g.brightness);
  if (led) {
    if (s != g.maskScale || !g.mask) pd::pc::rebuildMask(s);
    // unbeleuchtete LEDs schwach grau, Farbe additiv darüber
    SDL_SetRenderDrawColor(g.ren, 24, 24, 24, 255);
    SDL_RenderFillRect(g.ren, &dst);
    SDL_SetTextureBlendMode(g.tex, SDL_BLENDMODE_ADD);
    SDL_RenderTexture(g.ren, g.tex, nullptr, &dst);
    if (g.mask) SDL_RenderTexture(g.ren, g.mask, nullptr, &dst);
  } else {
    SDL_SetTextureBlendMode(g.tex, SDL_BLENDMODE_NONE);
    SDL_RenderTexture(g.ren, g.tex, nullptr, &dst);
  }
  SDL_RenderPresent(g.ren);
}

void setBrightness(uint8_t level) { g.brightness = level; }

}  // namespace display

namespace input {

size_t poll(Device* out, size_t max) {
  if (max == 0) return 0;
  Device& d = out[0];
  d.id = 1;
  d.type = DeviceType::Keyboard;
  std::snprintf(d.name, sizeof d.name, "TASTATUR 1");
  d.connected = true;
  d.state = RawInput{0, 0, 0, 0, 0};

  size_t nFuzz = 1;
  if (g.cfg.fuzzInput) {
    // Slot-0-Gerät und mit --fuzz-players weitere Gamepads, die per A beitreten:
    // zufällig Buttons umschalten, Sticks gelegentlich neu setzen
    nFuzz = size_t(g.cfg.fuzzPlayers < 1 ? 1 : g.cfg.fuzzPlayers);
    if (nFuzz > size_t(pd::pc::State::kMaxFuzz)) nFuzz = pd::pc::State::kMaxFuzz;
    if (nFuzz > max) nFuzz = max;
    for (size_t i = 0; i < nFuzz; ++i) {
      uint16_t& b = g.fuzzButtons[i];
      int8_t* ax = g.fuzzAxes[i];
      if ((pd::pc::fuzzNext() & 7) == 0) b ^= uint16_t(1u << (pd::pc::fuzzNext() % 14));
      if ((pd::pc::fuzzNext() & 31) == 0)
        ax[pd::pc::fuzzNext() % 4] = int8_t(int(pd::pc::fuzzNext() % 255) - 127);
      Device& f = out[i];
      if (i > 0) {
        f.id = 0x80000000u | uint32_t(i);
        f.type = DeviceType::Gamepad;
        std::snprintf(f.name, sizeof f.name, "FUZZ %u", unsigned(i));
        f.connected = true;
        b &= uint16_t(~(uint16_t(pd::Button::Start) | uint16_t(pd::Button::Select)));
      }
      f.state = RawInput{b, ax[0], ax[1], ax[2], ax[3]};
    }
  }
  if (!g.videoOk) return nFuzz;

  pd::pc::handleEvents();
  if (g.cfg.fuzzInput) return nFuzz;

  // Tastatur, zwei Layouts aus pixeldeck-keys.ini (SPEC 15)
  const bool* k = SDL_GetKeyboardState(nullptr);
  d.state = pd::pc::readLayout(k, g.keys.layout[0]);

  size_t n = 1;
  if (n < max) {
    Device& d2 = out[n++];
    d2.id = 2;
    d2.type = DeviceType::Keyboard;
    std::snprintf(d2.name, sizeof d2.name, "TASTATUR 2");
    d2.connected = true;
    d2.state = pd::pc::readLayout(k, g.keys.layout[1]);
  }

  // SDL-Gamepads. Belegung nach Position wie am Nintendo-Pad [Annahme]:
  // rechts = A, unten = B, oben = X, links = Y. Trigger zählen zusätzlich als L/R.
  using B = pd::Button;
  struct PadMap { SDL_GamepadButton sb; B b; };
  static const PadMap kPad[] = {
    {SDL_GAMEPAD_BUTTON_EAST, B::A},          {SDL_GAMEPAD_BUTTON_SOUTH, B::B},
    {SDL_GAMEPAD_BUTTON_NORTH, B::X},         {SDL_GAMEPAD_BUTTON_WEST, B::Y},
    {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, B::L}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, B::R},
    {SDL_GAMEPAD_BUTTON_START, B::Start},     {SDL_GAMEPAD_BUTTON_BACK, B::Select},
    {SDL_GAMEPAD_BUTTON_DPAD_UP, B::Up},      {SDL_GAMEPAD_BUTTON_DPAD_DOWN, B::Down},
    {SDL_GAMEPAD_BUTTON_DPAD_LEFT, B::Left},  {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, B::Right},
    {SDL_GAMEPAD_BUTTON_LEFT_STICK, B::L3},   {SDL_GAMEPAD_BUTTON_RIGHT_STICK, B::R3},
  };
  for (const auto& p : g.pads) {
    if (!p.gp || n >= max) continue;
    Device& pd_ = out[n++];
    pd_.id = p.id;
    pd_.type = DeviceType::Gamepad;
    std::memcpy(pd_.name, p.name, sizeof pd_.name);
    pd_.connected = SDL_GamepadConnected(p.gp);
    uint16_t b = 0;
    for (const PadMap& m : kPad)
      if (SDL_GetGamepadButton(p.gp, m.sb)) b |= uint16_t(m.b);
    if (SDL_GetGamepadAxis(p.gp, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000) b |= uint16_t(B::L);
    if (SDL_GetGamepadAxis(p.gp, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000) b |= uint16_t(B::R);
    pd_.state.buttons = b;
    pd_.state.lx = pd::pc::padAxis(p.gp, SDL_GAMEPAD_AXIS_LEFTX);
    pd_.state.ly = pd::pc::padAxis(p.gp, SDL_GAMEPAD_AXIS_LEFTY);
    pd_.state.rx = pd::pc::padAxis(p.gp, SDL_GAMEPAD_AXIS_RIGHTX);
    pd_.state.ry = pd::pc::padAxis(p.gp, SDL_GAMEPAD_AXIS_RIGHTY);
  }
  return n;
}

void rumble(uint32_t id, uint16_t ms) {  // Tastaturen: No-Op
  for (const auto& p : g.pads)
    if (p.gp && p.id == id) SDL_RumbleGamepad(p.gp, 0xC000, 0xC000, ms);
}

}  // namespace input

namespace time {

// Headless läuft mit virtueller Uhr, außer mit --webpad (echte Handys brauchen Echtzeit).
bool virtualClock() { return g.cfg.headless && !g.cfg.webpadForce; }

uint64_t micros() { return virtualClock() ? g.virtualUs : SDL_GetTicksNS() / 1000u; }

void sleepUntil(uint64_t target) {
  if (virtualClock()) {
    if (target > g.virtualUs) g.virtualUs = target;
    return;
  }
  // grob schlafen, die letzte Millisekunde aktiv warten (Genauigkeit des Takts)
  for (;;) {
    const uint64_t now = micros();
    if (now >= target) return;
    const uint64_t left = target - now;
    if (left > 1500) SDL_DelayNS((left - 1000) * 1000u);
  }
}

}  // namespace time

namespace log {

void write(Level lvl, const char* msg) {
  static const char* const kNames[] = {"DEBUG", "INFO", "WARN", "ERROR"};
  const unsigned i = unsigned(lvl) < 4 ? unsigned(lvl) : 3;
  std::fprintf(stderr, "[%s] %s\n", kNames[i], msg);
}

}  // namespace log

namespace random {

uint32_t seed() {
  std::random_device rd;
  return rd();
}

}  // namespace random

namespace app {

bool quitRequested() { return g.quit; }
void heartbeat() {}
void setActivity(const char*) {}
LastReset lastReset() { return LastReset{ResetCause::None, {}}; }

}  // namespace app

namespace power {

PowerState read() { return PowerState{false, 0, 0, false, false}; }  // kein Akku am PC
void shutdownReady() {}

}  // namespace power
}  // namespace pd::hal
