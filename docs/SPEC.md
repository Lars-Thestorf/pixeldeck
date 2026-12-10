# pixeldeck - Spezifikation

Stand: 2026-12-11, Version 0.25 (PC-Simulator: Tastenbelegung einstellbar in `pixeldeck-keys.ini` neben dem Programm, siehe 15; Version 0.24: BLOECKE: Feld 18 Reihen hoch, die oberen 2 verdeckt, ein Stein darf oben herausragen, siehe 17; Version 0.23: SPRUNG: der Endlos-Modus reiht die Abschnitte der fünf Level aneinander, alle 4 Takte kommt ein Level hinzu, eigene Endlos-Abschnitte und Weggabelungen entfallen, siehe 17; Version 0.22: SPRUNG: neues Level 5 WENDE führt den blauen Ring ein, der die Schwerkraft mitten in der Luft umdreht, taktfest, ZWEI WEGE entfällt, Spielstand zurückgesetzt, siehe 17; Version 0.21: SPRUNG: KOPFUEBER neu und taktfest, führt die Schwerkraft-Portale Schritt für Schritt ein, Spielstand zurückgesetzt, siehe 17; Version 0.20: SPRUNG: neues Level 3 WOLKEN führt die gelben Kugeln ein, taktfest, KOPFUEBER und ZWEI WEGE rücken auf 4 und 5, Spielstand zurückgesetzt, siehe 17; Version 0.19: SPRUNG: Level neu geordnet, AUFTAKT (ehemals TAKT) und neues Level FEDERN, beide taktfest aus Abschnitten nach der Übergangsregel des Endlos-Modus, ZACKEN und das alte AUFTAKT entfallen, Spielstand zurückgesetzt, siehe 17; Version 0.18: Helligkeit und Lautstärke mit je 7 Stufen, unterste Helligkeit ist das technische Minimum, TON erreicht stumm mit Links, A ändert die Helligkeit nicht mehr, siehe 10 und 12.2; Version 0.17: neues Spiel SPRUNG, Auto-Runner mit Leveln, Übungs- und Endlos-Modus, siehe 17; Version 0.16: Tonausgabe am ESP über die internen DACs GPIO25/26 an einen Klasse-D-Verstärker vorbereitet, siehe 1.3 und 10; Version 0.15: M5 Audio: Synth im Core, Sfx-API, SDL-Ausgabe am PC, Lautstärke im Systemmenü, siehe 10; ESP ohne Ton-Hardware stumm; Version 0.14: neue Spiele BLOECKE und KISTEN, portiert aus larsledmatrix, siehe 17; Version 0.13: Snake POWER: Bombe, grünes Futter, 10 Futter gleichzeitig, mehr Powerups, Regenbogenschlange bei Unverwundbarkeit; Version 0.12: Gäste bekommen eine eigene Farbe aus der Palette, siehe 7.1, WebPad-SLOT mit Farbindex; Version 0.11: Spiele: Snake und Tennis in Profilfarbe, Snake langsamer, Tennis-Mittellinie zentriert, Stapel-Vorschau am Schacht; Version 0.10: Sprache der Oberfläche einstellbar, Englisch oder Deutsch, Vorgabe Englisch, siehe 12.4; Version 0.9: Begrüßung mit Profil nach dem Einschalten, Podestfarben in der Rekordliste, Start+Select ohne Haltezeit; Version 0.8: Snake mit 1-4 Spielern und Powerup-Modus, Simulator-Option `--fuzz-players`; Version 0.7: Festlegungen aus M6 eingearbeitet: WebPad mit Access Point, Captive Portal, Protokoll, Controller-Seite, PC-Server; M5 Audio steht noch aus; Version 0.6: Festlegungen aus M4: Slots, Lobby, Profile, Highscores, Tastaturlayouts, Gamepads; Version 0.5: Festlegungen und Messwerte aus M3; Version 0.4: M1 und M2; Version 0.2: Registry per CMake, WebPad-Protokoll im Core und Profilwahl beim Join im laufenden Spiel bestätigt)

pixeldeck ist ein kleines "Betriebssystem" mit Spielen für eine selbstgebaute Spielekonsole (ESP32 + 64x32 RGB-LED-Matrix). Derselbe C++-Code läuft nativ auf dem ESP32 und als Simulator am PC. Dieses Dokument beschreibt alles oberhalb der Hardware-Ansteuerung; die HAL wird hier nur als Schnittstelle spezifiziert.

Kennzeichnung: **[Annahme]** = begründete Festlegung ohne Messung oder ausdrückliche Entscheidung, vor der Umsetzung prüfen. **[Offen]** = noch zu klären.

---

## 1. Hardware-Rahmen

| Komponente | Ausführung |
|---|---|
| MCU | ESP32-D0WD-V3 (Rev. 3.0, 2 Kerne, 240 MHz), 8 MB Flash (gemessen), **kein PSRAM** |
| Display | 64x32 RGB-LED-Matrix mit FM6126A-Treibern, HUB75 direkt an GPIOs, Ansteuerung per I2S-DMA |
| Eingabe | Zweiter Mikrocontroller (ATxmega, "xmega") meldet Tastenzustand per UART |
| Tasten | A, B, X, Y, L, R, Start, Select, D-Pad (4), linker + rechter Analogstick mit L3/R3, Power |
| Power | Akkumessung, Lade-Erkennung und Power-Taste am xmega, Daten per UART (siehe 1.2) |
| USB | einziger Anschluss, am xmega: Laden, USB-CDC-Brücke auf ESP-UART0 (Flashen, Log), DFU für den xmega |
| Ton | geplant: interne DACs (GPIO25/26) an kleinen Klasse-D-Verstärker mit 8-Ohm-Lautsprechern (1.3), noch nicht bestückt |

### 1.1 Display-Anschluss (M3)

Pins: R1 32, G1 33, B1 27, R2 14, G2 12, B2 13, A 2, B 0, C 4, D 16, LAT 5, OE 18, CLK 17 (E entfällt, 1/16 Scan).
Treiber `ESP32-HUB75-MatrixPanel-DMA` 3.1.0 (MIT) unverändert, Konfiguration: Double Buffer,
`HZ_20M` (`PD_PANEL_20MHZ`), `min_refresh_rate` 240 (`PD_PANEL_MIN_REFRESH`), `clkphase = false`,
8 Bit Farbtiefe, kein CIE-Mapping. Die Lib wählt damit Transition-Bit 1 (Bits 0 und 1 gleich
gewichtet), rechnerisch ca. 275 Hz Bildwiederholung. Vorher mit `HZ_10M` (real 10 MHz, Teiler 4)
waren es ca. 137 Hz, PWM bei dunklen Pixeln war bei Bewegung sichtbar. 480 (Transition-Bit 2,
ca. 500 Hz) am Gerät verglichen und verworfen, kostet Abstufung in dunklen Tönen.
Die FM6126A-Register setzt die HAL vor `begin()` selbst per Bitbang (REG1 = alle Bits 1, REG2 = 0);
mit den Upstream-Werten hatte das Panel einen Rotstich. Der Lib wird deshalb `SHIFTREG` übergeben.
Gamma-Korrektur in der HAL: RGB565 → 8 Bit je Kanal per Tabelle mit `PD_PANEL_GAMMA`
(2,2, am Gerät bestätigt: Testbild sieht aus wie am PC). Der Simulator zeigt die Werte unkorrigiert (sRGB).

### 1.2 xmega-Link (M3)

xmega-Firmware: `platform/pixeldeck/xmega` (aus dem HMatrix-Projekt übernommen; LUFA 170418 als
Teilmenge in `lufa/LUFA`, ATxmega128A4U, 48 MHz),
Flashen per DFU (Joystick beim Einschalten halten, `dfu-programmer atxmega128a4u erase/flash/start`).
In M3 geändert: fester Sendetakt und Power-Taste (siehe unten); Protokoll unverändert.


- ESP-UART0, 115200 Baud. ESP-TX = Konsole/Log (xmega leitet an USB), ESP-RX = Statuspakete des
  xmega, gemischt mit Daten vom USB-Host (Flashen, Dev-Kanal).
- Paket, 10 Byte: `u16 buttons (LE) | u8 lx | u8 ly | u8 rx | u8 ry | u16 Akku-ADC (LE) | crcH | crcL`.
  CRC16 vom xmega-CRC-Modul; Prüfung `~esp_crc16_be(0, paket, 10) == 0`. Der ESP sucht Pakete mit
  einem Schiebefenster über den Byte-Strom (Resync ohne Startbyte).
- Bits: 0 A, 1 B, 2 X, 3 Y, 4 L, 5 R, 6 Select, 7 Start, 8 Links, 9 Hoch, 10 Rechts, 11 Runter,
  12 L3, 13 R3, 14 Laden, 15 Abschalten läuft (gelatcht, siehe unten).
- Rate: **200 Pakete/s**, fester Takt per Timer TCC0 (gemessen 1048 Pakete in 5 s). Vorher alle
  1024 Durchläufe der xmega-Hauptschleife, gemessen ca. 20/s am USB.
- Bitbelegung am Gerät bestätigt (alle 14 Tasten in Sollreihenfolge gedrückt).
- Sticks: Rohwert 1-255, Ruhelage gemessen 127-128; der rechte Stick X zittert in Ruhe um bis
  zu +15. Rechts und unten = größere Werte, passt zur Spielsicht. HAL: `raw - 128`, Totzone
  **[Annahme]** ±16 (knapp über dem gemessenen Zittern), auf ±127 skaliert.
- Akku: `mV = ADC * 4125 / 4095`, 3300 mV = 0 %, 4125 mV = 100 % (Formel aus dem HMatrix-Projekt,
  nicht kalibriert). Am USB-Kabel liefert der ADC 4095.
- Link gilt nach **[Annahme]** 500 ms ohne gültiges Paket als getrennt.
- DTR/RTS des USB-Hosts steuern über den xmega BOOT/EN des ESP. Linux setzt beim Öffnen des
  Ports beide Leitungen, jedes Öffnen startet den ESP also neu.
- Fällt RTS bei gesetztem DTR, schaltet der xmega in den Flash-Modus: keine Statuspakete, UART-Baudrate
  folgt dem Host (esptool: 460800). Fällt RTS ohne DTR (normaler Reset, auch esptool `hard_reset`),
  gehen die Pakete wieder an und die UART zurück auf 115200. Vorher blieb sie nach `idf.py flash`
  ohne `monitor` auf 460800 und der ESP sah keine Pakete.

Power-Taste: Solange die Taste gedrückt ist, hält die Hardware die Versorgung; sonst hält sie der
xmega über `KEEPALIVE`. Ablauf seit M3 (Polling im 200-Hz-Takt, kein Pin-Interrupt mehr):
1. Der Einschalt-Druck zählt nicht, bis die Taste einmal losgelassen wurde.
2. 20 ms gedrückt → Bit 15 gesetzt und gelatcht.
3. Nach **1,5 s Gnadenfrist** `KEEPALIVE` low; das Gerät ist aus, sobald die Taste losgelassen ist.
4. Läuft es 2 s nach dem Loslassen trotzdem weiter (z. B. Versorgung über USB), wieder `KEEPALIVE`
   high und Bit 15 löschen; der Betrieb geht weiter.

Bis M3 setzte ein fehlerhafter Interrupt (ISC per `|=` auf Low-Level) die Taste in eine
Dauer-ISR mit 100-ms-Delays; die Hauptschleife stand, der ESP sah das Power-Bit nie.

---

### 1.3 Ton-Anschluss (0.16, Hardware noch nicht bestückt)

DAC 1 an GPIO25 und DAC 2 an GPIO26, 8 Bit, 0-3,3 V, an einen kleinen Klasse-D-Verstärker mit
8-Ohm-Lautsprechern. Beide Pins sind sonst unbelegt. Die DACs laufen per DMA über **I2S0**; die
HUB75-Lib belegt auf dem ESP32 I2S1, `bootloader_random` (I2S0) ist beim Audio-Start schon wieder
freigegeben. Takt aus PLL_D2 (APLL bleibt frei). Umsetzung: `platform/pixeldeck/esp32/main/hal_audio.cpp`.

CMake-Optionen der ESP-Firmware, je nach Verstärker:

| Option | Vorgabe | Bedeutung |
|---|---|---|
| `PD_AUDIO_DAC_DIFF` | OFF | OFF: beide DACs gleiches Signal (Stereo-Verstärker mit zwei Lautsprechern, oder Mono-Verstärker an einem Ausgang). ON: GPIO26 gegenphasig, für Verstärker mit Differenzeingang (INP/INN), doppelter Hub. Gleiches Signal an INP und INN wäre still |
| `PD_AUDIO_DAC_GAIN` | 2 | feste Verstärkung vor der 8-Bit-Wandlung; ein voller Kanal ±56 von ±127 Stufen, mehr wird begrenzt |
| `PD_AUDIO_AMP_EN_PIN` | -1 | Freigabe-Pin des Verstärkers (SD/EN, high = an), an nach der Anlauframpe, aus vor der Abklingrampe; -1 = keiner |

Ohne bestückten Verstärker schadet die Ausgabe nicht: die Pins liegen dann ruhig auf 1,65 V.

## 2. Architektur

```
┌──────────────────────────────────────────────────────┐
│ Spiele (games/*)                                     │  nur pd/*.h + erlaubte STL
├──────────────────────────────────────────────────────┤
│ Core / OS (core/)                                    │  plattformunabhängig
│  Hauptschleife, Arena, Gfx, Fonts, Input-Snapshot,   │
│  Slot-Manager, Profile, Scores, Storage, Synth,      │
│  Launcher, Systemmenü, WebPad-Protokoll              │
├──────────────────────────────────────────────────────┤
│ HAL-Schnittstelle (core/include/pd/hal/*.h)          │  nur Deklarationen
├────────────────────────┬─────────────────────────────┤
│ platform/pixeldeck/    │ platform/pc (SDL3)          │  Implementierungen
│   esp32 (IDF)          │                             │
└────────────────────────┴─────────────────────────────┘
```

Grundsätze:
- **Statisch gelinkt:** Alle Spiele werden mit dem OS in ein Binary kompiliert. Kein Nachladen.
- **HAL ist "dumm":** Sie liefert Rohzustand und nimmt Ausgaben entgegen. Jede Logik (Flanken, Slot-Zuordnung, Menüs, Mischen) liegt im Core, damit sie auf allen Plattformen identisch ist.
- **HAL-Bindung zur Link-Zeit:** Freie Funktionen, deklariert im Core, definiert in der Plattform. Keine virtuellen Klassen. Welche Plattform aktiv ist, entscheidet allein, was gelinkt wird.
- **Core und Spiele haben keine Abhängigkeit auf SDL oder ESP-IDF.** Erzwungen über CMake-Targets.

---

## 3. Sprache und Regeln

- **C++17.** Compiler: GCC (Xtensa) für ESP32, GCC/Clang am PC, MSVC optional.
- Verboten bzw. abgeschaltet: Exceptions (`-fno-exceptions`), RTTI (`-fno-rtti`), `<iostream>`.
- Keine Heap-Allokation in Spielen (`new`, `malloc`, allokierende STL-Container). Speicher nur über die Arena (Abschnitt 9). Am PC per Debug-Hook prüfbar.
- Erlaubte STL: header-only und allokationsfrei, z. B. `<cstdint>`, `<array>`, `<algorithm>`, `<cstring>`, `<type_traits>`, `<limits>`.
- Spiele sind single-threaded und laufen im OS-Task.
- `float` ist auf dem ESP32 per FPU schnell, `double` wird in Software emuliert und ist langsam. Spiele sollen `double` meiden.
- Determinismus ist **Empfehlung, keine Pflicht.** Wer nur `ctx.random()` und `ctx.tick()` nutzt, bekommt auf derselben Plattform reproduzierbare Abläufe.

---

## 4. Spiel-API

### 4.1 Lebenszyklus

Das OS besitzt die Hauptschleife. Pro Tick (fest **60 Hz**):

1. HAL-Eingaben lesen, Slot-Manager aktualisieren, Input-Snapshot bilden
2. OS-Kombination prüfen (Start+Select auf Slot 0)
3. `game.tick(ctx)` - Logik **und** Zeichnen in einem Aufruf
4. OS-Overlays (Verbindungsverlust, Akkuwarnung) über den Framebuffer legen
5. `hal::display::present(framebuffer)`
6. Bis zum nächsten Tick warten

Schafft ein Spiel 60 Hz nicht, läuft es langsamer. Es werden keine Frames übersprungen. Budget pro Tick: ca. 16,6 ms inklusive OS-Anteil.

```cpp
namespace pd {

class Game {
public:
  virtual ~Game() = default;
  virtual void init(Context& ctx) {}        // einmal nach dem Anlegen; hier ctx.alloc() erlaubt
  virtual void tick(Context& ctx) = 0;      // 60 Hz, Logik + Zeichnen
  virtual void onShutdown(Context& ctx) {}  // vor Beenden oder bei angekündigtem Abschalten; hier speichern
};

}
```

- `onShutdown` wird aufgerufen bei: "Spiel beenden" im Systemmenü, `shutdownPending` von der Power-HAL. Danach wird das Spielobjekt zerstört und die Arena verworfen.
- Während das Systemmenü offen ist, wird `tick()` **nicht** aufgerufen. Spiele brauchen keine eigene Pause-Logik.

### 4.2 Registrierung und Metadaten

```cpp
PD_REGISTER_GAME(Snake, {
  .id          = "snake",           // stabil, [a-z0-9_], max. 12 Zeichen
  .name        = "SNAKE",           // Anzeige im Launcher
  .icon        = assets::icon,      // 16x16 Sprite
  .scoreMode   = ScoreMode::Higher, // None | Higher | Lower
  .minPlayers  = 1,
  .maxPlayers  = 4,
  .saveVersion = 1,
  .stickAsDpad = false,             // linken Stick zusätzlich als D-Pad melden
  .nameDe      = nullptr,           // deutscher Anzeigename, nullptr = wie name (0.10)
});
```

- `sizeof(Game)` wird per `static_assert` gegen `PD_ARENA_SIZE` geprüft. Zu großes Spiel = Compile-Fehler.
- Die `id` muss **gleich dem Ordnernamen** unter `games/` sein. CMake übergibt den Ordnernamen als `PD_GAME_SYMBOL`, daraus benennt das Makro die Registrierungsfunktion (`pd_game_entry_<id>`); Abweichung = Compile-Fehler. Das Makro steht im globalen Namensraum.
- Die Länge von `id` wird zur Compile-Zeit geprüft (NVS-Namespaces sind auf 15 Zeichen begrenzt, 3 Zeichen sind für OS-Präfixe reserviert).
- **[Annahme]** Designated Initializers sind formal C++20; GCC/Clang akzeptieren sie in C++17 als Erweiterung. Falls MSVC (Windows) relevant wird, auf Konstruktor- oder Builder-Syntax ausweichen.
- Spiele werden **nicht** über statische Initialisierer registriert, weil der Linker unreferenzierte Objekte aus statischen Bibliotheken verwirft. Stattdessen erzeugt CMake aus allen Spielordnern eine Datei `game_registry.cpp`, die jede Registrierung explizit referenziert. Das Makro erzeugt dafür eine Funktion mit festem Namensschema.

### 4.3 Context

```cpp
class Context {
public:
  Gfx&     gfx;
  Input&   input;
  Audio&   audio;
  Storage& storage;
  Scores&  scores;

  uint32_t tick() const;                    // Ticks seit Spielstart, ohne Pausen
  uint32_t random();                        // OS-PRNG (PCG32 oder xorshift32)
  uint32_t random(uint32_t maxExclusive);
  void*    alloc(size_t size, size_t align = alignof(std::max_align_t)); // nur in init()
  void     log(const char* fmt, ...);
  Lang        lang() const;                              // Lang::En oder Lang::De (0.10)
  const char* tr(const char* en, const char* de) const;  // Text in der eingestellten Sprache
};
```

- `ctx.tick()` ist die **einzige Zeitquelle** für Spiele. `uint32_t` reicht bei 60 Hz für ca. 2,2 Jahre.
- Der PRNG wird bei jedem Spielstart aus `hal::random::seed()` initialisiert. Am PC per `--seed` festlegbar.

---

## 5. Grafik

### 5.1 Framebuffer

- 64x32 Pixel, **RGB565** (`uint16_t`, native Byte-Reihenfolge), 4 KB.
- Gehört dem OS. Das Spiel zeichnet in `tick()` hinein, das OS übergibt ihn danach an `hal::display::present()`.
- **Kein automatisches Löschen.** Wer neu zeichnen will, ruft `gfx.clear()`.
- Gamma-Korrektur und Helligkeit sind Sache der HAL.

### 5.2 Farben

```cpp
constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
  return uint16_t(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
constexpr uint16_t TRANSPARENT = 0xF81F;   // Magenta, Farbschlüssel für Sprites
```

Reines Magenta ist damit in Sprites nicht als sichtbare Farbe nutzbar.

### 5.3 Zeichenfunktionen

Alle Funktionen clippen. Koordinaten außerhalb des Bildschirms sind erlaubt.

```cpp
class Gfx {
public:
  static constexpr int W = 64, H = 32;

  void     clear(uint16_t c = 0);
  void     pixel(int x, int y, uint16_t c);
  uint16_t get(int x, int y) const;         // außerhalb: 0

  void hline(int x, int y, int w, uint16_t c);
  void vline(int x, int y, int h, uint16_t c);
  void line(int x0, int y0, int x1, int y1, uint16_t c);
  void rect(int x, int y, int w, int h, uint16_t c);
  void fillRect(int x, int y, int w, int h, uint16_t c);
  void circle(int cx, int cy, int r, uint16_t c);
  void fillCircle(int cx, int cy, int r, uint16_t c);

  void blit(const Sprite& s, int x, int y, uint8_t flags = 0);  // FLIP_X, FLIP_Y

  int  text(int x, int y, const char* str, uint16_t c, Font f = Font::Small); // gibt Breite zurück
  int  textWidth(const char* str, Font f = Font::Small) const;

  uint16_t* buffer();                       // direkter Zugriff, Zeilen hintereinander
};
```

Nicht enthalten: Tilemaps, Rotation, Skalierung, Alpha-Blending, Kamera/Scroll-Offset.

### 5.4 Sprites

```cpp
struct Sprite {
  uint8_t w, h;
  uint16_t frames;
  const uint16_t* data;                     // im Flash, frames * w * h Pixel
  Sprite frame(uint16_t n) const;
};
```

### 5.5 Fonts

| Font | Glyphe | Zeichen pro Zeile x Zeilen (inkl. 1 px Abstand) |
|---|---|---|
| `Font::Small` | 3x5 | 16 x 5 |
| `Font::Large` | 5x7 | 10 x 4 |

- Zeichensatz ASCII 32-126. Umlaute nur bei Bedarf nachrüsten.
- `Font::Small` hat **keine Kleinbuchstaben**: a-z werden als A-Z gezeichnet. `Font::Large` hat eigene Kleinbuchstaben.
- Beide Fonts sind im Projekt selbst gepixelt (`core/src/font_data.cpp`), keine Fremdvorlage.

---

## 6. Eingabe

### 6.1 Buttons und Sticks

16 Buttons in einer `uint16_t`-Bitmaske:

```cpp
enum class Button : uint16_t {
  A = 1 << 0,  B = 1 << 1,  X = 1 << 2,  Y = 1 << 3,
  L = 1 << 4,  R = 1 << 5,  Start = 1 << 6, Select = 1 << 7,
  Up = 1 << 8, Down = 1 << 9, Left = 1 << 10, Right = 1 << 11,
  L3 = 1 << 12, R3 = 1 << 13,
  // Bits 14, 15 reserviert
};

struct Stick { int8_t x, y; };              // -127..127, Deadzone/Kalibrierung bereits angewendet
                                            // Achsen wie der Bildschirm: x > 0 rechts, y > 0 unten
```

### 6.2 Spielersicht

```cpp
class Player {
public:
  bool connected() const;
  bool held(Button b) const;
  bool pressed(Button b) const;             // in diesem Tick neu gedrückt
  bool released(Button b) const;            // in diesem Tick losgelassen
  uint16_t buttons() const;                 // Rohmaske aller gehaltenen Buttons
  Stick left() const;
  Stick right() const;
  const char* name() const;                 // Profilname oder "GUEST" bzw. "GAST"
  uint16_t color() const;                   // Profilfarbe bzw. Gastfarbe (0.12)
  bool hasProfile() const;                  // false für Gast (0.11)
  void rumble(uint16_t ms);                 // No-Op, wenn das Gerät es nicht kann
};

class Input {
public:
  static constexpr int MAX_PLAYERS = 4;
  Player& player(int slot);
  // Kurzformen für Slot 0:
  bool held(Button b) const;
  bool pressed(Button b) const;
  bool released(Button b) const;
};
```

- **Snapshot:** Vor jedem `tick()` gebildet, während des Ticks konstant.
- Spiele kennen den **Controller-Typ nicht**. Das OS kennt ihn (für Icons im Menü).
- **Start+Select am Primärgerät** (eingebautes Pad bzw. Tastatur 1, normalerweise Slot 0) öffnet das Systemmenü. Seit 0.9 ohne Haltezeit: Es öffnet im ersten Tick, in dem beide gedrückt sind, das Spiel bekommt danach keinen Tick mehr (vorher ca. 1 s halten, im Spiel zu spät). Für 250 ms **[Annahme]** nach Öffnen oder Schließen des Menüs zählt die Kombination nicht, sonst öffnet ein Start, das einen Tick vor Select kommt und das Menü schon schließt, es gleich wieder (und im Launcher umgekehrt). Diese Kombination sieht das Spiel nie. An anderen Geräten ohne OS-Funktion. Technisch: Sind beide gleichzeitig gehalten, blendet das OS beide aus, bis beide losgelassen sind; ein vorher allein gedrücktes Start erreicht das Spiel also kurz.
- Slots oberhalb von `maxPlayers` sind für das Spiel immer `connected() == false`.
- Mit `stickAsDpad` meldet das OS den linken Stick zusätzlich als D-Pad-Bits (Schwelle **[Annahme]** 50 % Auslenkung).

### 6.3 Geräte und Slot-Manager

- Quellen: eingebautes Pad (UART), WebPad (WLAN), am PC Tastatur (zwei Layouts) und SDL-Gamepads.
- Jedes Gerät hat eine stabile ID, einen Typ (`Builtin`, `Keyboard`, `Gamepad`, `WebPad`) und einen Anzeigenamen.
- **Slot 0** ist fest das eingebaute Pad, am PC die Tastatur (Layout 1).
- Weitere Geräte belegen einen Slot erst nach **"Press A to join"**, und zwar den ersten freien.
- **Trennung:** Slot bleibt für `PD_SLOT_HOLD_MS` (**[Annahme]** 10 s) reserviert. Kommt dasselbe Gerät (gleiche ID) zurück, bekommt es seinen Slot wieder. WebPad-ID = Token aus `localStorage` des Browsers.
- Bei Trennung während eines Spiels: **kein Auto-Pause**, nur kurzes Overlay "P2 GETRENNT".
- Slots tauschen im Systemmenü.

Umgesetzt (M4), `core/src/input_system.*`:
- **Primärgerät** = erstes Gerät vom Typ `Builtin` oder `Keyboard` in der HAL-Liste. Es bekommt ohne A einen Slot (Slot 0, wenn frei) und bedient immer das OS (Launcher, Lobby, Menüs, Start+Select), auch wenn es per Tausch in einem anderen Slot sitzt. Es lässt sich nicht aus dem Slot entfernen.
- Das A, mit dem ein Gerät beitritt, erreicht weder Spiel noch OS (ausgeblendet, bis losgelassen). Frisch verbundene Geräte erzeugen keine Flanken für bereits gehaltene Tasten.
- Kanten (`pressed`/`released`) werden pro Gerät gebildet, nicht pro Slot; ein Tausch erzeugt keine Phantom-Flanken.
- Reservierung zählt in Ticks (`PD_SLOT_HOLD_MS` bei 60 Hz). Während der Reservierung ist der Slot für das Spiel `connected() == false`, Name und Farbe bleiben.
- Overlays (12.3): "P2 GETRENNT", "P2 ZURUECK", bei Join im Spiel "P2 <NAME>".
- WebPads (M6) sind Geräte vom Typ `WebPad`, die der Core selbst erzeugt und hinter den HAL-Geräten in den Slot-Manager speist (`MAX_DEVICES` = 16). Beitritt wie ein Gamepad per A, Profil kommt vom Handy (7.1), keine Profilwahl auf der Matrix; im Spiel und außerhalb erscheint "P2 <NAME>".

### 6.4 Lobby

Startet ein Spiel mit `minPlayers` > verbundenen Spielern, zeigt das OS zuerst eine Lobby ("PRESS A TO JOIN 1/2"). Start, sobald genug Spieler da sind. Spieler können auch während des Spiels joinen; ob das Spiel sie berücksichtigt, entscheidet es selbst.

Umgesetzt (M4): Anzeige Spielname, "A: MITSPIELEN", "n/minPlayers" und je Slot bis `maxPlayers` ein Kästchen in Profilfarbe. Gezählt werden verbundene Slots unterhalb von `maxPlayers`. B am Primärgerät bricht ab und führt in den Launcher. Gilt auch für den Direktstart (`--game`). Gestartet wird erst nach der Profilwahl des neuen Spielers.

---

## 7. Profile und Highscores

### 7.1 Profile

- Lokal auf der Konsole gespeichert, kein Netz-Account. Max. **16 Profile**.
- Profil = **Name** (max. 8 Zeichen) + **Farbe** aus fester Palette (**[Annahme]** 8 Farben).
- **Gast** gibt es immer, Name "GUEST" bzw. auf Deutsch "GAST" (0.10).
- **Gastfarbe** (0.12): Gäste bekommen eine Farbe aus der Profilpalette, die kein anderer belegter Slot trägt. Vorzugsfarbe je Slot grün, orange, cyan, pink; ist sie belegt, die nächste freie in Palettenreihenfolge. Profile behalten ihre Farbe und haben Vorrang, Gäste wählen in Slot-Reihenfolge. Die Farbe ergibt sich aus der aktuellen Slotbelegung; tritt ein Profil mit der Farbe eines Gasts bei, wechselt der Gast. Gilt überall, wo Spieler farbig erscheinen: Statuszeile, Lobby, SPIELER, Begrüßung, Beitritts-Overlay, Profilwahl (Vorschau), `Player::color()`, WebPad-Statuszeile. `InputSystem::slotColor()`/`colorIndex()`.
- Anlegen, Umbenennen, Löschen im Systemmenü, ohne Schutz.
- Auswahl beim Join:
  - **WebPad:** Auswahl oder Neuanlage auf dem Handy. Handy merkt sich das Profil, danach genügt A.
  - **Eingebautes Pad / Gamepad / Tastatur:** Kurze Profilliste auf der Matrix, vorausgewählt das zuletzt genutzte Profil des Geräts.
  - Join **während eines laufenden Spiels** an Konsole oder Gamepad übernimmt ohne Auswahl das letzte Profil des Geräts (sonst Gast). Ändern über das Systemmenü. Grund: kein Auswahlbildschirm mitten im Spiel.

Umgesetzt (M4), `core/src/profiles.*`:
- Ablage `os/profiles` (ein Blob, ca. 300 Byte): Profile in Anlagereihenfolge und pro Gerät (max. 8, älteste fallen heraus) das zuletzt genutzte Profil.
- Profil-ID 1-254, Gast = `0xFF` (wie im WebPad-Protokoll). Neue IDs werden fortlaufend vergeben, gelöschte also erst nach einem Umlauf wieder, damit Highscore-Einträge nicht sofort einem neuen Profil zugeordnet werden.
- Namen: Großbuchstaben, Ziffern, Leerzeichen, "-"; Leerzeichen am Ende werden entfernt, leere Namen abgelehnt.
- Farbpalette **[Annahme]**: Rot, Orange, Gelb, Grün, Cyan, Blau, Violett, Pink. Gast ist weiß.
- Ein Profil kann nur in einem Slot gleichzeitig sein. Ist das zuletzt genutzte Profil schon vergeben, spielt das Gerät als Gast.
- Profilwahl nach dem Join (außerhalb eines Spiels): modaler Bildschirm "P2: WER BIST DU?", bedient vom beitretenden Gerät. Links/Rechts (oder Hoch/Runter) wählt zwischen Gast und freien Profilen, A bestätigt und merkt sich die Wahl für das Gerät, B (dort oder am Primärgerät) bricht den Join ab. Mehrere Joins werden nacheinander abgefragt. Ein neues Profil lässt sich dort nicht anlegen, nur im Systemmenü.
- Das Primärgerät startet mit seinem zuletzt genutzten Profil, ohne Auswahl.
- WebPad (M6): Das Handy schickt sein Profil mit HELLO und bei Änderung (PROFILE_SELECT); beim Beitritt übernimmt der Slot es, wenn kein anderer Slot es nutzt (sonst Gast). Profile lassen sich auf dem Handy anlegen (PROFILE_CREATE). Ändert jemand im Systemmenü das Profil eines WebPad-Slots, übernimmt das Handy es (PROFILE_SET). Die Konsole merkt sich für WebPads kein Profil pro Gerät; das macht der Browser.

### 7.2 Highscores

- Nur für Spiele mit `scoreMode != None`. `Higher` oder `Lower` ist besser.
- `ctx.scores.submit(slot, int32_t score)` ordnet den Score dem Profil im Slot zu. Keine Namenseingabe im Spiel.
- Top 10 pro Spiel. Eintrag = Profil-ID, **Kopie des Namens**, Score. **[Annahme]** Die Namenskopie sorgt dafür, dass Einträge gelöschter Profile erhalten bleiben.
- Gast-Scores werden gespeichert (Namenskopie in der Sprache beim Eintrag; angezeigt wird der Gastname immer in der aktuellen Sprache, erkannt an Profil-ID `0xFF`).
- Launcher zeigt den Rekord pro Spiel. Systemmenü: Listen ansehen, pro Spiel zurücksetzen.

Umgesetzt (M4), `core/src/score_table.*`:
- Ablage: Namensraum `s_<id>`, Schlüssel `top`, 164 Byte. Geschrieben wird bei jedem `submit()`, der in die Liste kommt.
- Bei Gleichstand steht der ältere Eintrag vorn.
- **[Annahme]** Bei `Higher` zählen nur Scores > 0 (sonst füllen 0-Punkte-Runden die Liste). Bei `Lower` zählt jeder Wert.
- Slot ohne Gerät oder außerhalb der Slots: Eintrag als Gast.

---

## 8. Storage

### 8.1 Spiel-API

```cpp
class Storage {
public:
  // Lädt den Spielstand. false, wenn nicht vorhanden, Größe abweicht
  // oder saveVersion nicht passt.
  bool load(void* buf, size_t len);
  bool save(const void* buf, size_t len);   // max. PD_SAVE_MAX (4 KB)
  void erase();
};
```

- Jedes Spiel speichert **einen Blob** in seinem Namensraum `g_<id>`, Schlüssel `save`. Zugriff auf fremde Daten nicht möglich.
- Vor den Daten liegt ein 8-Byte-Kopf (Kennung, `saveVersion`, Länge). Das OS braucht dafür einen statischen Puffer von `PD_SAVE_MAX` + 8 Byte.
- Versionierung über `saveVersion` aus den Metadaten: Erhöhen invalidiert alte Stände.
- Geschrieben wird nur bei `save()`. Typische Stelle: `onShutdown()`.

### 8.2 Ablage

| Plattform | Ort |
|---|---|
| ESP32 | NVS (Wear-Leveling durch IDF), Partition `nvs` 128 KB (M3), ein Blob pro Schlüssel |
| PC | `~/.pixeldeck/` (Linux), `%APPDATA%\pixeldeck\` (Windows) |

OS-Daten (Profile, Scores, Einstellungen) liegen in reservierten Namensräumen ohne `g_`-Präfix: Einstellungen in `os/settings` (Version 2 seit M6: zusätzlich WebPad an/aus, SSID-Suffix, WLAN-Passwort; Version 3 seit 0.10: zusätzlich Sprache; Version 4 seit M5: zusätzlich Lautstärke und stumm; ältere Versionen werden übernommen, neue Felder bekommen ihre Vorgabe), Profile in `os/profiles`, Highscores in `s_<id>/top`. Namensräume und Schlüssel: nur `[a-z0-9_]`, max. 15 Zeichen. Am PC ist das Verzeichnis per `--data-dir` wählbar; geschrieben wird atomar (temporäre Datei, dann umbenennen).

---

## 9. Speicher

- Statische **Arena** im `.bss`, Größe `PD_ARENA_SIZE` (Konfigurationswert, Startwert 64 KB, **seit M6 32 KB**: die Spiele brauchen max. 3,9 KB (Snake mit 4 Schlangen, vorher 1,3 KB), das WLAN braucht den Heap).
- Spielobjekt per Placement-new an den Anfang der Arena.
- `ctx.alloc()` = Bump-Allocator auf dem Rest, nur in `init()`. Kein `free`.
- Beim Beenden: Destruktor, Arena komplett verworfen. Keine Lecks und keine Fragmentierung zwischen Spielen.
- Der **PC-Build verwendet dieselbe Arena-Größe** und meldet den Höchststand.
- Sprites, Fonts, Soundeffekte liegen als `const` im Flash und zählen nicht zur Arena.

Grobe RAM-Bilanz ESP32 **[Annahme, nicht gemessen]**:

| Posten | ca. |
|---|---|
| Nutzbares DRAM nach IDF-Start | 250-290 KB |
| HUB75-DMA-Puffer | 20-30 KB |
| WLAN + WebSocket (nur wenn aktiv) | gemessen M6: 26 KB statisch, ca. 54-65 KB Heap |
| OS, Framebuffer, Stacks, Puffer | 30-40 KB |
| Arena | 32 KB (bis M6: 64 KB) |

---

## 10. Audio

Die Spiel-API und der Synth sind seit M5 fertig und laufen am PC über SDL. Seit 0.16 gibt die ESP-Firmware über die internen DACs aus (1.3); der Verstärker ist noch nicht bestückt, nach Gehör abgestimmt ist am Gerät also noch nichts.

- **Synth im Core** (`core/src/synth.*`), 4 Kanäle mit fester Wellenform: 0 und 1 Rechteck (Pulsbreite einstellbar), 2 Dreieck, 3 Rauschen.
- Version 1: **nur Soundeffekte.** Musik (Tracker-Format) kommt später auf denselben Kanälen; dafür lässt sich ein Kanal ausdrücklich wählen (`play(sfx, channel)`), `stop()` und `busy()` arbeiten pro Kanal.
- Spiele schreiben Befehle in eine Queue; gemischt wird im Audio-Thread der Plattform (Abweichung von "eigener Task im Core", siehe 11).
- Ausgabe an die HAL: **22 050 Hz, mono, `int16_t`**.
- Globale Lautstärke und Stummschaltung im Systemmenü (12.2).

```cpp
enum class Wave : uint8_t { Square, Triangle, Noise };

struct Sfx {                                // Aggregat, als constexpr im Flash
  Wave     wave = Wave::Square;
  uint16_t freqStart = 440, freqEnd = 440;  // Hz, linearer Verlauf über die ganze Dauer
  uint16_t durationMs = 100;                // Gesamtdauer inklusive Ausklingen
  uint8_t  volume = 200;                    // 0-255
  uint8_t  duty = 128;                      // nur Square, 128 = 50 %
  uint8_t  attackMs = 0, releaseMs = 0;     // linear ein-/ausblenden, Teil der Dauer
};

class Audio {
public:
  static constexpr int CHANNELS = 4;
  static constexpr int ANY = -1;
  int  play(const Sfx& sfx, int channel = ANY);  // benutzter Kanal, -1 ohne Tonausgabe
  void stop(int channel);                        // ANY = alle
  bool busy(int channel) const;                  // läuft dort noch ein Effekt
};

// Beispiel
constexpr pd::Sfx kEat{pd::Wave::Square, 600, 900, 60, 180, 64, 0, 20};
ctx.audio.play(kEat);
```

Festlegungen M5:
- **Kanalwahl:** Mit `ANY` (oder einem Kanal mit anderer Wellenform) nimmt das OS den Kanal zur Wellenform; bei Rechteck den freien der beiden, sonst den, der schon länger spielt. Ein neuer Effekt ersetzt den alten auf dem Kanal. `busy()` schätzt aus Startzeit und Dauer, ohne Rückfrage beim Audio-Thread.
- **Klang:** Phasenakkumulator (32 Bit) mit linear wanderndem Phasenschritt, also echter linearer Frequenzverlauf. Rechteck ohne Bandbegrenzung (Chiptune). Dreieck aus der Phase. Rauschen: 15-Bit-LFSR, der bei jedem Phasenüberlauf einmal taktet; `freq` ist beim Rauschen also der Takt (sinnvoll ca. 200-20 000 Hz, tief knackt es nur), der LFSR startet je Effekt gleich, damit Effekte reproduzierbar klingen. Frequenzen werden auf 1 Hz bis 11 025 Hz (Rauschen: bis 22 049 Hz) begrenzt.
- **Pegel:** Spitze pro Kanal `volume * 28`, vier Kanäle zusammen bleiben unter 32 767; danach Gesamtlautstärke und Begrenzung auf `int16_t`.
- **Lautstärke:** 7 Stufen **[Annahme]** (12, 20, 33, 55, 92, 153, 256 von 256, je Stufe etwa 4,4 dB), Vorgabe Stufe 5 von 7 (Index 4), eine gespeicherte Stufe außerhalb der Skala wird auf die lauteste begrenzt, dazu "stumm", das die Stufe behält. Bedienung im Systemmenü (TON): Links/Rechts Stufe, Links auf der leisesten Stufe schaltet stumm, Rechts aus stumm kehrt zur gemerkten Stufe zurück; A schaltet stumm um. Gespeichert in `os/settings` (Version 4). Stumm laufen Effekte unhörbar weiter, damit sie nach dem Lautschalten nicht verspätet kommen.
- **Queue:** 32 Befehle, sperrfrei (ein Schreiber im OS-Task, ein Leser im Audio-Thread, `std::atomic`). Ist sie voll, wird der Befehl verworfen und `play()` liefert -1. Der Audio-Thread leert sie zu Beginn jedes `render()`.
- **OS:** Öffnen des Systemmenüs und Beenden eines Spiels stoppen alle Kanäle (das Spiel ist eingefroren). Launcher und Systemmenü haben leise Klicks für Blättern, Bestätigen, Zurück und Spielstart sowie einen Probeton beim Ändern der Lautstärke **[Annahme]**.
- **Spiele:** Snake, Tennis, STAPEL, BLOECKE und KISTEN haben Effekte (Futter, Treffer, Landen, Reihe, Spielende usw.); die Werte sind **[Annahme]**, nach Gehör anpassen. TESTBILD hat eine Seite TON (5/6): A Rechteck, B Dreieck, X Rauschen, Y Sweep um eine Oktave, Hoch/Runter Halbtöne um 440 Hz, Links/Rechts Pulsbreite (12/25/50 %), unten belegte Kanäle. Seite 6/6 ist ein Scroll-Test für das Panel: senkrechte Linien über die volle Höhe laufen von selbst, Hoch/Runter Tempo in 1/16 px pro Tick (Start 12 wie SPRUNG), A Pause, B Richtung, X Linien oder Säulen.
- **Speicher:** Synth und Queue ca. 1 KB statisch, nichts in der Arena, kein Heap.

Festlegungen ESP-Ausgabe (0.16):
- Task `pd_audio` auf Kern 0, Prio 7 (über `pd_link`), 3 KB Stack. Asynchroner Modus des Treibers: 4 DMA-Puffer zu 256 Samples laufen im Ring, die DMA hält nie an. Der Interrupt meldet jeden ausgegebenen Puffer über eine Queue, der Task füllt ihn mit dem nächsten Block aus `render()` (`dac_continuous_write_asynchronously`); der DAC gibt den Takt vor. Latenz bis ca. 46 ms. Ist der Task zu spät, wiederholt sich ein alter Block, es hängt nichts.
- Verworfen: blockierender Modus (`dac_continuous_write`). Er blieb am Gerät nach 5 Blöcken stehen (DMA leergelaufen, alle Puffer noch in der Kette des Treibers, ohne freien Puffer kein Neustart); am Oszilloskop dauerhaft 1,6 V, und nach 32 Effekten war die Synth-Queue voll.
- Diagnose: `!stat` zeigt `audio_blocks` (an den DAC gegeben, ca. 86/s), `audio_errors`, `audio_err` (letzter Fehlercode) und `audio_task` (`eTaskState`).
- Wandlung: `int16_t` mal `PD_AUDIO_DAC_GAIN`, gerundet auf 0-255 um die Mitte 128, begrenzt. Stille ist genau 128, also kein Rauschen im Leerlauf.
- Anlauf- und Abklingrampe 0 → 128 → 0 über 40 ms, damit der Verstärker beim Start nicht knackt.
- Bei den unteren Lautstärkestufen bleiben nur wenige DAC-Stufen (Stufe 1: ca. ±3); Rechteck klingt damit noch sauber, Dreieck und Ausblenden werden stufig. Ob die Stufen am Gerät passen, zeigt erst der Verstärker **[Annahme]**.

---

## 11. HAL-Schnittstelle

Alle Funktionen in `core/include/pd/hal/`, Namespace `pd::hal`. Die Plattform muss jede definieren. Signaturen sind ein Entwurf und dürfen bei der Umsetzung noch präzisiert werden.

```cpp
namespace pd::hal {

namespace display {
  void init();
  void present(const uint16_t* fb);         // 64*32 RGB565, Zeile für Zeile
  void setBrightness(uint8_t level);        // 0-255
}

namespace input {
  enum class DeviceType : uint8_t { Builtin, Keyboard, Gamepad, WebPad };  // WebPad nur vom Core
  struct RawInput { uint16_t buttons; int8_t lx, ly, rx, ry; };  // kalibriert, mit Deadzone
  struct Device {
    uint32_t   id;                          // stabil über Neuverbindungen
    DeviceType type;
    char       name[16];
    bool       connected;
    RawInput   state;
  };
  size_t poll(Device* out, size_t max);     // alle bekannten Hardware-Geräte
  void   rumble(uint32_t id, uint16_t ms);  // darf No-Op sein
}

namespace power {
  struct PowerState {
    bool     available;                     // Akku vorhanden/gemessen (PC: false)
    uint16_t millivolts;
    uint8_t  percent;
    bool     charging;
    bool     shutdownPending;               // Power-Taste gedrückt, Abschalten steht bevor
  };
  PowerState read();
  void shutdownReady();                     // OS hat gesichert, darf abschalten
}

namespace time {
  uint64_t micros();                        // monoton
  void     sleepUntil(uint64_t micros);
}

namespace storage {
  bool load(const char* ns, const char* key, void* buf, size_t len, size_t* outLen);
  bool save(const char* ns, const char* key, const void* buf, size_t len);
  bool erase(const char* ns, const char* key);
}

namespace log {
  enum class Level : uint8_t { Debug, Info, Warn, Error };
  void write(Level lvl, const char* msg);   // Formatierung macht der Core
}

namespace random {
  uint32_t seed();                          // echter Zufall
}

namespace app {
  bool quitRequested();                     // PC: Fenster geschlossen oder Esc; ESP32: immer false
  void heartbeat();                         // einmal pro Hauptschleife; ESP32: Task-Watchdog
  void setActivity(const char* gameId);     // laufendes Spiel (nullptr = OS), übersteht Reset
  enum class ResetCause : uint8_t { None, Hang, Crash };
  struct LastReset { ResetCause cause; char gameId[13]; };
  LastReset lastReset();                    // Grund des letzten Neustarts, einmal nach Boot
}

namespace audio {                           // M5
  using RenderFn = void (*)(int16_t* out, size_t n);
  bool start(uint32_t sampleRate, RenderFn render);  // false = keine Ausgabe (ESP ohne Hardware)
  void stop();
}

namespace net {                             // Transport für WebPad, Protokoll liegt im Core (M6)
  using ClientId = uint32_t;
  void serveStatic(const char* path, const uint8_t* gz, size_t len, const char* mime);
  bool start(const char* ssid, const char* pass);  // ESP: AP + Captive Portal + HTTP/WS; PC: HTTP/WS
  void stop();
  struct Info { bool running, accessPoint; uint8_t stations; uint16_t port; char host[24]; };
  Info info();
  enum class EventType : uint8_t { Open, Message, Close };
  struct Event { EventType type; uint8_t len; ClientId client; uint8_t data[32]; };
  size_t poll(Event* out, size_t max);      // Ereignisse abholen, einmal pro Tick
  bool send(ClientId c, const uint8_t* data, size_t len);
}

}
```

Hinweise:
- `input::poll` liefert nur Hardware-Geräte. WebPad-Geräte erzeugt der Core aus dem Protokoll und speist sie in denselben Slot-Manager. Die HAL stellt für das WebPad nur den Transport bereit (`net`), das Protokoll ist plattformunabhängig im Core.
- `net` (M6): statt der ursprünglich geplanten Callbacks legt die Plattform Ereignisse (Verbindung auf, Nachricht, Verbindung zu) in eine gesperrte Warteschlange, die der Core einmal pro Tick mit `poll()` leert. So bleibt der Core single-threaded. Nachrichten über 32 Byte verwirft die Plattform. Captive Portal ist Teil von `start()` statt eigener Funktion.
- `audio` (M5): statt `init()` und blockierendem `write()` aus einem Mixer-Task des Core ruft die Plattform `render()` aus ihrem eigenen Audio-Thread (PC: SDL-Audio-Callback; ESP: der DAC-Task `pd_audio` auf Kern 0). So braucht der Core keine Threads. `render()` blockiert nicht und allokiert nicht. Liefert `start()` false, bleibt alles stumm und `Audio::play()` gibt -1 zurück.
- UART-Protokoll zum xmega: Abschnitt 1.2. Es bestimmt nur die ESP-Implementierung von `input` und `power`.
- ESP32: `input::poll` liefert ein Gerät `Builtin` "KONSOLE", verbunden, solange Pakete kommen.
  `power::read().shutdownPending` = Power-Bit, aber erst nachdem die Taste nach dem Einschalten
  einmal losgelassen wurde (sonst löst der Einschalt-Druck sofort den Shutdown aus).

---

## 12. OS-Oberfläche

Launcher und Systemmenü sind intern selbst Spiele über dieselbe API (Test der API, dieselbe Grafikbibliothek).

### 12.1 Launcher

- Karussell: ein Spiel pro Ansicht. Icon 16x16 links, rechts Name (5x7), darunter Rekord + Profilname (3x5) und Spielerzahl ("1-4P").
- Links/Rechts (D-Pad oder Stick) blättert, A startet, Start öffnet das Systemmenü.
- Statuszeile (3x5): Akkustand, WebPad an/aus, belegte Slots als farbige Punkte. Umgesetzt (M2): Position "n/m" links, Slot-Punkte rechts; WebPad ab M6. Akku (M3): Batteriesymbol links der Slot-Punkte, grün, unter 10 % rot, beim Laden gelb; nur wenn `available`. Slot-Punkte (M4) in Profilfarbe, reservierte Slots blinken. WebPad (M6): "W" links vom Akku, blau wenn an, cyan sobald ein Handy verbunden ist. Rekord (M4): Score in Gelb, dahinter der Profilname, wenn er noch in die Zeile passt; ohne Eintrag "REK ---".
- Der Launcher merkt sich das zuletzt gestartete Spiel (OS-Einstellungen) und wählt es beim nächsten Mal vor.
- Namen bis 38 px Breite (6 Zeichen) in 5x7, längere in 3x5.

### 12.2 Systemmenü

Aus dem Launcher per Start, im Spiel per Start+Select (Slot 0, sofort). Im Spiel liegt das Menü über dem **abgedunkelten, eingefrorenen Spielbild**.

Umgesetzt (M2): Weiter, Beenden, Helligkeit; aus dem Launcher Helligkeit und Zurück. Bedienung: Hoch/Runter wählen, A ausführen, Links/Rechts Helligkeit (A ändert sie nicht), B oder Start schließt, Start+Select schließt ebenfalls. Das Bild wird beim Öffnen einmal im Framebuffer abgedunkelt (kein zweiter 4-KB-Puffer); ein Spiel, das nicht selbst `clear()` aufruft, sieht nach "Weiter" Reste davon. Helligkeit: 7 Stufen (4, 12, 24, 48, 96, 160, 255), Vorgabe Stufe 6 von 7 (Index 5), gespeichert in den OS-Einstellungen. Die HUB75-Lib setzt den Wert in aktive OE-Takte pro Zeile um (48 bei 20 MHz, mindestens 1); die Stufen ergeben 1, 2, 4, 9, 18, 30, 48 Takte, die unterste ist also das technische Minimum. Eine gespeicherte Stufe außerhalb der Skala wird auf die hellste begrenzt. "Beenden" führt immer in den Launcher, auch nach Direktstart.

Umgesetzt (M4): Hauptliste im Spiel WEITER, BEENDEN, SPIELER, PROFILE, REKORDE, HELL; im Launcher SPIELER, PROFILE, REKORDE, HELL, ZURUECK. Drei Zeilen sichtbar, das Fenster rollt mit, Rollbalken rechts. Start schließt das Menü von jeder Seite, B geht eine Ebene zurück. Die Unterseiten füllen den ganzen Bildschirm; nach "Weiter" sieht ein Spiel ohne `clear()` deren Reste.
- **SPIELER:** vier Zeilen Slot, Profilfarbe, Name, Gerät (KON, TAS, PAD; reserviert blinkt). Hoch/Runter Slot, Links/Rechts Profil (Gast und freie Profile, wird für das Gerät gemerkt), A markiert, zweites A tauscht, X entfernt das Gerät aus dem Slot (nicht das Primärgerät).
- **PROFILE:** Liste mit "+ NEU" am Ende, Anzahl "n/16". A öffnet den Editor: Hoch/Runter Zeichen, Links/Rechts Cursor, X Farbe, A speichern, B abbrechen, Y löschen mit Rückfrage "LOESCHEN? A JA B NEIN". Gelöschte Profile werden in Slots und Gerätezuordnung zu Gast.
- **REKORDE:** Links/Rechts Spiel (nur mit `scoreMode`), vorgewählt das zuletzt gestartete, vier Einträge sichtbar, Hoch/Runter blättert, X setzt nach Rückfrage zurück. Platznummern (0.9): 1 Gold (255, 210, 0), 2 Silber (das bisherige Grau 60, 60, 60), 3 Bronze (180, 90, 30) **[Annahme]**, ab 4 im Rahmenblau (50, 50, 110).

Umgesetzt (M6): Menüpunkt **WEBPAD** zwischen REKORDE und HELL (grüner Punkt, wenn an). Die Seite zeigt "AN n" (verbundene Handys) und am ESP SSID, Passwort und 192.168.77.1, am PC IP und Port. A schaltet ein/aus (gespeichert, gilt auch nach Neustart), X erzeugt nach Bestätigung ("NEUES PW?", A ja, B nein, wie beim Löschen eines Profils) ein neues WLAN-Passwort (Access Point startet neu), B zurück. Scheitert der Start, steht dort "NETZ FEHLER".

Umgesetzt (M5): Menüpunkt **TON** (englisch VOL) zwischen HELL und der Sprache, nur wenn es eine Tonausgabe gibt (seit 0.16 auch am ESP). Balken wie bei HELL, stumm zeigt "AUS"/"OFF". Links/Rechts Stufe (hebt stumm auf), A schaltet stumm, danach jeweils ein Probeton. Gespeichert beim Schließen des Menüs.

Gesamtumfang:
- Nur im Spiel: **Weiter**, **Spiel beenden**
- **Spieler:** Slots mit Controller-Icon, tauschen, Profil wechseln
- **Profile:** anlegen, umbenennen, löschen
- **WebPad:** an/aus, SSID + Passwort (umgesetzt M6, als Text), QR-Code (umgesetzt nach M6, siehe unten)

QR-Ansicht (nach M6): Y auf der WEBPAD-Seite. Links der Code mit 1 px pro Modul und 1 Modul hellem Rand, rechts die Erklärung. Schritt 1/2 "WLAN MIT KAMERA": `WIFI:T:WPA;S:PIXELDECK-XXXX;P:<pw>;;` (Byte-Modus, Version 3, 29x29, mit Rand 31 px hoch). Schritt 2/2 "SEITE IM BROWSER": `HTTP://192.168.77.1` in Großbuchstaben, damit alphanumerisch und Version 1 (21x21). Wechsel nur mit Links/Rechts (kein automatischer Wechsel mehr). Hoch/Runter stellt die Helligkeit nur für die QR-Ansicht ein (Balken oben rechts, Start ist die eingestellte Stufe), weil manche Kameras einen hellen Code besser lesen; beim Verlassen der Ansicht oder Schließen des Menüs gilt wieder die gespeicherte Helligkeit. B oder Y zurück. Am PC nur die Adresse mit Port. Helle Module leuchten in Grau (170, 170, 170) **[Annahme]**, damit die Kamera nicht überstrahlt. Der Seiten-Code öffnet die Seite direkt im normalen Browser, unter iOS also in Safari statt im Anmeldefenster, das nicht ins Querformat dreht.
Encoder `core/src/qrcode.*`: eigene Umsetzung nach ISO/IEC 18004, Version 1-4, Fehlerkorrektur L (je ein Reed-Solomon-Block), alphanumerisch oder Byte, Maskenwahl nach Strafpunkten, kein Heap. Geprüft mit `zbarimg` (CTest `qr_zbar`, nur wenn zbar installiert ist) und am Gerät über den Framebuffer (`pd_serial.py fb` + `zbarimg`, beide Codes gelesen). Mit der Handykamera direkt von der Matrix lesbar (vom Nutzer am Gerät bestätigt).
- **Helligkeit**, **Lautstärke**
- **Highscores:** ansehen, pro Spiel zurücksetzen
- **Info:** Firmware-Version, freier Heap, Arena-Höchststand, Tick-Dauer (Durchschnitt/Maximum), Akku in mV

### 12.3 Overlays

- Spieler getrennt / verbunden (kurz, oben). Umgesetzt (M4): 2 s, Streifen 64x7 oben; der überdeckte Bildteil wird nach `present()` zurückgeschrieben, Spiele sehen das Overlay also nie im Framebuffer.
- Akku niedrig **[Annahme]** unter 10 %
- Hinweis nach Absturz oder Watchdog-Reset (siehe 14.2)
- Begrüßung nach dem Einschalten (0.9): "HALLO" und darunter der Name des Profils, mit dem das Primärgerät (eingebautes Pad bzw. Tastatur) startet, in Profilfarbe; eine Linie in Profilfarbe wächst darunter von der Mitte aus. Ohne gemerktes Profil "GAST". Dauer 2 s **[Annahme]**, A, B oder Start beendet sie, der Tastendruck erreicht den Launcher nicht. Bis zu 1 s wird auf das Primärgerät gewartet (am ESP kommt es über den xmega-Link), sonst entfällt die Begrüßung. Nicht bei Direktstart; ein Hinweis nach Absturz kommt zuerst. `RunOptions::greeting = false` schaltet sie ab (Tests).

### 12.4 Sprache (0.10)

Englisch (Vorgabe) oder Deutsch, umschaltbar im Systemmenü. Die Texte in 12.1-12.3 sind die deutschen; die englischen stehen jeweils daneben im Code (`tr("EN", "DE")`).

- Menüpunkt nach HELL (englisch LED): zeigt den Namen der aktuellen Sprache in ihr selbst, **ENGLISH** bzw. **DEUTSCH**, damit man ihn ohne Sprachkenntnis findet. Links, Rechts oder A schaltet um, sofort wirksam; gespeichert beim Schließen des Menüs (`os/settings`, Version 3). Bestehende Geräte bekommen beim Update Englisch.
- OS: `core/src/lang_impl.h` mit `g_lang`, `tr()` und `gameName()`. Spiele: `ctx.lang()` und `ctx.tr(en, de)`; Spielnamen über `GameMeta::nameDe` (STACK/STAPEL, TESTCARD/TESTBILD, BLOCKS/BLOECKE, CRATES/KISTEN). Spiel-ids bleiben, Spielstände und Highscores sind davon unberührt.
- WebPad: WELCOME trägt die Sprache als letztes Byte; bei einer Umstellung schickt die Konsole WELCOME erneut an alle Handys, die Seite stellt sofort um. Vor dem ersten WELCOME nimmt die Seite die zuletzt gemerkte Sprache (`localStorage`), sonst die des Browsers.
- Auf Englisch gekürzt bzw. angepasst wegen der Breite: HELL = LED, Spielerzahl "1-4P" (deutsch "1-4 SP"), Profilwahl "P2: WHO ARE YOU", Menüpunkt PROFILE (PROFILES passt in 5x7 nicht neben den Rollbalken). Gerätekürzel CON, KEY, PAD, WEB (deutsch KON, TAS, PAD, WEB). "P1" als Slot-Kürzel bleibt in beiden Sprachen.
- Logausgaben, Kommentare und diese Spezifikation bleiben deutsch.

---

## 13. WebPad

Optional zuschaltbar im Systemmenü (RAM und Akku). Läuft auf ESP und PC.

### 13.1 Netz und Seite

- ESP spannt einen eigenen **Access Point** auf (SSID z. B. `PIXELDECK-XXXX`). Kein Heim-WLAN in Version 1.
- **Captive Portal:** DNS beantwortet alle Anfragen mit der eigenen IP, Controller-Seite öffnet sich auf den meisten Handys automatisch.
- Eine HTML-Datei mit inline JS/CSS, gzip-komprimiert im Flash, Ziel < 20 KB.
- Querformat, Nintendo-Layout: zwei virtuelle Sticks, D-Pad, ABXY, L/R, Start/Select. L3/R3 per Doppeltipp auf den Stick. Multitouch.
- Profilauswahl und -anlage auf dem Handy; Token und Profil im `localStorage`.
- Rumble über die Vibration-API des Browsers. **[Annahme]** funktioniert auf Android, nicht auf iOS Safari; nicht aktuell geprüft.
- Passwortschema **[Annahme, M6]**: WPA2, pro Gerät einmal zufällig erzeugt (8 Ziffern, leicht am Handy einzutippen) und in `os/settings` gespeichert, SSID `PIXELDECK-XXXX` mit zufälligem 4-stelligem Hex-Suffix. Neues Passwort im Systemmenü. Wer das WLAN offen will, kann `start()` ein leeres Passwort geben.

Umgesetzt (M6):
- ESP32 (`platform/pixeldeck/esp32/main/hal_net.cpp`): eigenes Netz 192.168.77.0/24 **[Annahme]** statt des ESP-Standards 192.168.4.0/24 (kollidierte mit dem Büronetz 192.168.0.0/21 des Testrechners). Access Point auf Kanal 6 **[Annahme]**, max. 4 WLAN-Geräte **[Annahme]**, kein Stromsparmodus. DHCP bietet die eigene IP als DNS und die Captive-Portal-URL (RFC 8910, Option 114) an. Ein kleiner DNS-Task beantwortet jede A-Anfrage mit 192.168.77.1 (AAAA leer). `esp_http_server` liefert die Seite unter "/" (gzip), WebSocket unter "/ws", alle anderen URLs (z. B. `generate_204`, `hotspot-detect.html`) per 302 auf die Seite. Gesendet wird per `httpd_queue_work` im HTTP-Task, der Frame wird selbst gebaut und in einem Stück geschrieben (`httpd_socket_send`), WebSockets mit `TCP_NODELAY`; `httpd_ws_send_frame_async` schreibt Kopf und Nutzdaten getrennt, mit Nagle wartete der zweite Teil auf die Bestätigung. Sockets: `CONFIG_LWIP_MAX_SOCKETS` 16, davon httpd 12 (+3 intern) und 1 DNS; normale HTTP-Antworten schließen die Verbindung sofort (`Connection: close`). Mit den IDF-Vorgaben (10 Sockets, Keep-Alive) war die Tabelle schon mit zwei Handys voll (`accept`: ENFILE), weitere Handys kamen nicht mehr durch. `stop()` baut WLAN komplett ab (`esp_wifi_deinit`).
- PC (`platform/pc/net_pc.cpp`): HTTP/WebSocket-Server im lokalen Netz, Port 8080 (`--webpad-port`), eigener Thread ohne Heap-Allokationen (sonst meldet der Heap-Hook Fehlalarme). Gleiche 302-Umleitung wie am ESP. Kein Access Point. Windows: nicht umgesetzt.
- Seite `web/webpad.html` (eine Datei, kein Framework), beim Build von `tools/pd_embed.py` von Einrückungen befreit, gzip-komprimiert und als Array in `pd_core` eingebettet (ca. 5 KB). Aufbau quer: L/R oben, dazwischen − (Select), Status, + (Start), darunter PROFIL; links Stick oben und D-Pad unten, rechts ABXY oben und Stick unten. Über Tasten gleiten wechselt die Taste, das D-Pad erkennt 8 Richtungen, Doppeltipp auf einen Stick hält L3/R3. Vollbild und Querformat-Sperre bei jedem Loslassen eines Fingers, solange kein Vollbild aktiv ist (bei Touch gilt erst `pointerup`/`click` als Nutzeraktion, nicht `pointerdown`). Das Layout rechnet mit der sichtbaren Höhe (`--vh` aus `innerHeight`), damit bei eingeblendeter Adressleiste nichts verdeckt wird. iPhone hat keine Fullscreen-API: Hinweis "Teilen → Zum Home-Bildschirm" in der Profilauswahl. Hochkant erscheint "Bitte quer halten".
- Erster Aufruf ohne gespeichertes Profil: Auswahl "WER SPIELT?" (Gast, Profile der Konsole, "+ NEU" mit Name und Farbe). Token (16 Byte, hex) und Profil-ID liegen im `localStorage`. Statuszeile auf dem Handy: "P2 NAME" in Profilfarbe, sonst "A DRÜCKEN ZUM MITSPIELEN".
- Trennung und Rückkehr wie bei anderen Geräten (6.3); dasselbe Handy in einem zweiten Tab übernimmt die Verbindung, der alte Tab zeigt "Anderswo verbunden".
- Kurze Drücke zwischen zwei Ticks hält der Core für einen Tick fest, damit sie nicht verloren gehen.

Gemessen M6 (ESP32): Heap frei vor WLAN 107 KB, mit Access Point 42 KB (größter Block 40 KB), nach dem Ausschalten 96 KB; ab dem zweiten Ein/Aus kein weiterer Verlust. Statisches DRAM durch den WLAN-Stack +26 KB (122 KB von 177 KB). 

Messung mit zweiter WLAN-Karte am PC (rtw88-USB, ohne Default-Route), simulierte Handys mit dem Verkehr der Seite (`load.mjs`-Skript, nicht im Repo), nach TCP_NODELAY und kleineren WLAN-/TCP-Puffern (`CONFIG_ESP_WIFI_STATIC_RX_BUFFER_NUM` 6, dynamische RX/TX 16, kein AMPDU-TX, `TCP_SND_BUF`/`TCP_WND` 2880):
| | 1 Client | 3 Clients (eine Karte) |
|---|---|---|
| Antwortzeit PING/PONG Median / p95 | 40 / 106 ms (vorher 82 / 194 ms) | 100-180 / 440-510 ms |
| größte Empfangslücke im Betrieb | 116-132 ms | 114-137 ms |
| Heap frei, Minimum | 30 KB | 11 KB |
| CPU Kern 0 / Kern 1 | 10-13 % / 30 % | 17-30 % / 32-37 % |

ICMP-Ping zur Konsole über dieselbe Karte schwankt schon 5-200 ms; die Antwortzeiten mit 3 Clients sind deshalb eher eine Grenze der Testkarte. Heap mit Access Point ohne Clients: 43 KB. Die Spiele nutzen höchstens 1,3 KB der 64-KB-Arena (snake). Nach Halbierung der Arena auf 32 KB: Heap mit Access Point 76 KB, Minimum mit 3 Clients 54 KB (vorher 11 KB); statisches DRAM 91 KB von 177 KB.

### 13.2 Protokoll (Version 1, M6)

WebSocket unter `/ws`, **binär, zustandsbasiert**, Little Endian. Umsetzung: `core/src/webpad.*`.

Client → Konsole:

| Typ | Name | Inhalt |
|---|---|---|
| `0x01` | HELLO | Version `u8` (= 1), Token (16 Byte), Profil-ID (`0xFF` = Gast) |
| `0x02` | STATE | Buttons `u16` (Bits wie `pd::Button`), lx, ly, rx, ry (`i8`, y > 0 unten) |
| `0x03` | PROFILE_CREATE | Name (8 Byte, nullgefüllt), Farbindex `u8` |
| `0x04` | PROFILE_SELECT | Profil-ID |
| `0x05` | PING | Folgenummer `u16`, alle 500 ms |

Konsole → Client:

| Typ | Name | Inhalt |
|---|---|---|
| `0x81` | WELCOME | Version `u8`, Anzahl Farben `u8`, Palette als RGB565 `u16` je Farbe, Sprache `u8` (0 Englisch, 1 Deutsch; seit 0.10, auch erneut bei Umstellung) |
| `0x82` | SLOT | Slot (`0xFF` = nicht beigetreten), Profil-ID (im Slot bzw. gewünscht), Farbindex des Slots (`0xFF` = nicht beigetreten; seit 0.12, auch Gäste haben eine Farbe, neu gesendet bei Änderung) |
| `0x83` | RUMBLE | Dauer ms `u16` |
| `0x84` | PROFILES | Anzahl `u8`, je Profil: ID, Farbindex, Name (8 Byte) |
| `0x85` | PROFILE_SET | Profil-ID, die das Handy übernehmen soll (Systemmenü, neu angelegt) |
| `0x86` | RESYNC | bitte HELLO senden (Nachricht ohne vorheriges HELLO) |
| `0x88` | PONG | Folgenummer aus PING zurück |
| `0x87` | REJECT | Grund: 1 Konsole voll, 2 falsche Version, 3 anderswo verbunden, 4 Profil nicht angelegt |

- Nach HELLO schickt die Konsole WELCOME, PROFILES und SLOT; PROFILES und SLOT danach bei jeder Änderung.
- Geräte-ID = FNV-1a über das Token, Bits 31/30 = 01 (kollidiert nicht mit Tastaturen und SDL-Gamepads).
- Höchstens 8 Verbindungen gleichzeitig im Core; ist die Tabelle voll, wird eine Verbindung verdrängt, die seit über 2,5 s schweigt, sonst REJECT 1.

- STATE wird bei jeder Änderung und zusätzlich alle **100 ms** als Heartbeat gesendet. Kein Ereignisstrom, damit keine "hängenden" Tasten.
- Zweistufiger Timeout (seit 2026-11-24, vorher 1 s = getrennt): nach **1 s** ohne Nachricht gelten Tasten und Sticks des Handys als losgelassen, getrennt wird erst nach **2,5 s** (Slot bleibt reserviert, siehe 6.3). Grund: Funklöcher von 1-2 s beim Spielen, siehe Messung unten.
- Latenz, gemessen 2026-11-24 (Büro, 2,4 GHz voll belegt; PC mit MT7921 und ein Android-Handy mit Firefox bzw. Captive Portal):
  - Konsole: Empfang bis Antwort im Median 11 ms (Warten auf den nächsten Tick der Hauptschleife), CPU-Kern 0 bei 6-25 %. Der ESP ist nicht der Engpass, sein WLAN-Power-Save ist aus (im AP-Modus ohnehin wirkungslos).
  - Handy → Konsole: meist pünktlich, aber in 55-90 % der 5-s-Fenster geht ein TCP-Segment verloren (gemessen mit einem vorübergehenden lwIP-Hook, der Segmente hinter einer Lücke zählte). TCP wiederholt es erst nach Duplicate-ACKs bzw. Timeout, dazwischen staut sich alles: Lücken von meist 300-500 ms, einzeln 1-3 s. Daher die schwankende Anzeige und die früheren "Disconnects".
  - Konsole → PC: Der MT7921 schläft trotz `power_save off`, 85 % der Pakete laufen über die Power-Save-Queue des AP (Rückweg 70-650 ms). Beim Android-Handy nur 3 %.
  - Ohne messbare Wirkung ausprobiert: 20 statt 40 MHz, Kanal 1 statt 6, kleinste Helligkeit, mehr WLAN-Empfangspuffer (12/32 statt 6/16). A-MPDU-Empfang aus machte es eher schlechter (nicht sicher, die Läufe streuen stark).
  - Offen: Verluste kommen aus der Luft bzw. vom Handy. Denkbar wäre, den Heartbeat zu verdichten (TCP bemerkt Verluste dann früher); nicht getestet.
- Sticks schickt die Seite gebündelt alle 16 ms, Tasten sofort.
- PING/PONG (ergänzt nach dem ersten Handy-Test): Das Handy zeigt die Antwortzeit unter PROFIL an und "HAKT x s" in Rot, wenn 1,5 s keine Antwort kam. Vorher merkte das Handy Aussetzer gar nicht, nur die Konsole.
- Diagnose (vorläufig): Core loggt Lücken über 250 ms, Timeouts und ersetzte Verbindungen; der ESP loggt je WebSocket Lücken direkt beim Empfang, Schließen, langsames Senden und alle 5 s Frames, größte Lücke, Queue-Füllstand, RSSI und Heap-Minimum.

---

## 14. ESP32-Laufzeit

### 14.1 Tasks

| Kern | Aufgaben |
|---|---|
| 0 | WLAN-Stack, HTTP/WebSocket, UART-Empfang (`pd_link`, Prio 6), Audio (`pd_audio`, Prio 7: ruft `render()` und schreibt in die DAC-DMA, seit 0.16) |
| 1 | OS-Hauptschleife `pd_main` (Prio 5): Snapshot → `tick()` → `present()` |

HUB75-DMA läuft ohne CPU-Last. Datenaustausch zwischen den Kernen nur über kleine gesperrte Puffer (Input-Zustand, Audio-Queue).

Stack der Hauptschleife: `PD_MAIN_STACK_SIZE`, Startwert **16 KB**. Große Arrays gehören in die Arena, nicht auf den Stack.

Umgesetzt (M3): `app_main` (Kern 0) initialisiert NVS, wertet den Neustartgrund aus, sammelt
Entropie (`bootloader_random`, vor dem I2S-Start), startet Display und UART-Task und legt dann
`pd_main` auf Kern 1 an. `CONFIG_FREERTOS_HZ = 1000`. `sleepUntil` wartet per `vTaskDelay` und
die letzte Millisekunde aktiv.

Messwerte M3 (Launcher und alle vier Spiele, Dev-Build):

| Wert | gemessen |
|---|---|
| Heap frei vor Display-Init | 216 KB, größter Block 108 KB |
| HUB75-DMA (Double Buffer, 8 Bit) | 32 KB Puffer + 2x 1024 Deskriptoren |
| Heap frei im Betrieb (Minimum) | ca. 134 KB |
| Stack `pd_main` belegt (Höchststand) | ca. 2,6 KB von 16 KB |
| `present()` (2048 Pixel + Flip) | 2,6 ms |
| `tick()` der Spiele, Schnitt / Maximum | 50-150 µs / 440 µs |
| statisches DRAM | 96 KB von 177 KB (davon Arena 64 KB) |

### 14.2 Hänger und Abstürze

- **Task-Watchdog** auf der Hauptschleife, Timeout **5 s** → Reset. Nur `pd_main` ist angemeldet (`hal::app::heartbeat()` je Durchlauf), die Idle-Tasks nicht.
- **Panic** (Nullzeiger, Stack-Überlauf) → IDF-Panic-Reset, Backtrace über UART.
- Vor bzw. bei beidem werden Grund und Spiel-ID im RTC-Speicher abgelegt. Nach dem Neustart zeigt das OS "SNAKE HAT NICHT REAGIERT" bzw. "SNAKE ABGESTÜRZT" und landet im Launcher.
- **Kein automatischer Neustart** des Spiels (Boot-Schleife).
- Umgesetzt (M3): Spiel-ID per `hal::app::setActivity` in `RTC_NOINIT`. Neustartgrund aus
  `esp_reset_reason()`: Task-/Interrupt-WDT = "HAT NICHT REAGIERT", Panic = "ABGESTUERZT"
  (die Fonts haben keine Umlaute). Ohne Spiel heißt es "SYSTEM". Der Hinweis steht 5 s oder bis
  A/B/Start, dann Launcher. Am Gerät getestet mit den Dev-Befehlen `hang` und `crash`.
- Letzte Rettung bleibt die Power-Taste am zweiten µC.

### 14.3 Shutdown

1. `shutdownPending` wird gesetzt.
2. OS ruft `onShutdown()` des laufenden Spiels, sichert OS-Daten, zeigt kurz "BYE".
3. OS ruft `hal::power::shutdownReady()`.
4. **[Offen]** Maximale Wartezeit des zweiten µC, falls `shutdownReady` nie kommt.

Stand M3: Der Core führt die Schritte 1-3 aus, sobald `shutdownPending` gesetzt ist (Spiel-
`onShutdown`, Einstellungen sichern, "BYE"). Bleibt das Abschalten aus und ist `shutdownPending`
3 s lang wieder false, geht es zurück in den Launcher. Es gibt keinen Rückkanal zum xmega;
`shutdownReady()` ist auf dem ESP nur ein Log-Eintrag. Statt Handshake hat der xmega eine feste
Gnadenfrist von 1,5 s (Abschnitt 1.2), damit ist Punkt 4 erledigt.

---

## 15. PC-Simulator

- SDL3-Fenster, Matrix hochskaliert.
- **LED-Optik:** runde Punkte mit dunklem Raster, umschaltbar auf harte Pixel.
- **Direktstart:** `pixeldeck --game snake --seed 42` überspringt den Launcher.
- **Tick-Budget-Warnung:** misst `tick()`, warnt bei Überschreitung eines Grenzwerts (`--tick-warn-us`, Standard **[Annahme]** 1666 µs = ca. 1/10 des Budgets, 0 = aus). **[Annahme]** Der PC ist grob 10-50x schneller als der ESP32; die Warnung ist nur ein Grobfilter, maßgeblich ist die Messung auf dem Gerät (Info-Menü).
- **Arena-Statistik:** Höchststand pro Spiel, Warnung über 80 %.
- **Screenshot und GIF-Aufnahme** per Taste, in Originalauflösung und hochskaliert. **[Offen]** GIF-Encoder auswählen, Lizenz prüfen.
- **Power simulieren:** Tasten für Akku leer, lädt, Power-Taste (Shutdown).
- **Zweites Tastaturlayout** als eigener Spieler (Pfeile vs. WASD), dazu SDL-Gamepads und Rumble. Umgesetzt (M4): Layout 1 liegt dafür auf der rechten Tastaturhälfte (Tabelle unten), Layout 2 links. Beide sind Geräte vom Typ `Keyboard` (ID 1 und 2); Layout 2 tritt wie ein Gamepad per A bei.
- **SDL-Gamepads (M4):** bis 6, Hotplug. Belegung nach Position wie am Nintendo-Pad **[Annahme]**: rechte Aktionstaste = A, untere = B, obere = X, linke = Y; Schultertasten und Trigger (> 50 %) = L/R, Back = Select. Sticks mit Totzone **[Annahme]** ca. 25 %. Geräte-ID aus GUID und Seriennummer (bei gleichen Pads ohne Seriennummer zusätzlich die Reihenfolge), damit derselbe Controller seinen Slot zurückbekommt. Rumble über `SDL_RumbleGamepad`. Im Headless- und Fuzz-Modus gibt es nur Tastatur 1.
- **Headless-Modus:** `--headless --ticks N --out frame.png`, für Smoke-Tests in CI. Ohne Fenster läuft eine virtuelle Uhr (so schnell wie möglich); die Tick-Messung ist dort ohne Aussage. `--fuzz-input <seed>` erzeugt zufällige Eingaben auf Slot 0; mit `--fuzz-players <n>` (1-4) kommen n-1 Zufalls-Gamepads dazu, die per A beitreten (ohne Start/Select). CTest startet jedes Spiel und den Launcher so, Snake zusätzlich mit 4 Spielern; ein Test scheitert bei `[ERROR]` oder einer Heap-Warnung.
- **Ton (M5):** Ausgabe über einen SDL3-Audiostream (S16, mono, 22 050 Hz, Gerätepuffer 512 Samples), SDL wandelt auf die Geräterate. `--mute` schaltet den Ton für den Lauf ab; ohne Audiogerät läuft der Simulator stumm weiter (Warnung im Log). Headless gibt es keinen Ton, außer mit `--wav <datei>`: dann werden die Samples passend zur (virtuellen) Uhr in eine WAV-Datei geschrieben, auch mit Fenster statt Lautsprecher. CTest `smoke_audio` nimmt so Snake mit 4 Zufallsspielern auf.
- **WebPad (M6):** einschalten im Systemmenü oder mit `--webpad` (nur dieser Lauf). Das Handy öffnet `http://<PC-IP>:8080/` im selben Netz; Port per `--webpad-port`. `--webpad` funktioniert auch headless, dann mit echter Uhr statt virtueller (Ende-zu-Ende-Tests mit einem WebSocket-Client).
- **Heap-Hook:** meldet `operator new` während Spielcode läuft. Aufrufe des Spiels in OS-Dienste (Storage, Rumble) sind ausgenommen, weil dort allokiert werden darf.
- Hänger: Warnung im Log nach 5 s. Absturz: normaler Prozess-Crash mit Debugger.
- Nicht vorgesehen: Hot-Reload von Spielcode.

Tastaturbelegung (seit M4, vorher lagen die Aktionstasten von Layout 1 auf X Z S A):

| Funktion | Layout 1 (Primärgerät, rechts) | Layout 2 (links, Beitritt mit A) |
|---|---|---|
| D-Pad | Pfeiltasten | W A S D |
| A / B / X / Y | ; / . / O / K (Raute um L) | H / B / T / F (Raute um G) |
| L / R | I / P | Q / E |
| Start / Select | Enter / Rechts-Shift | 2 / 1 |
| linker Stick | Ziffernblock 8 4 5 6 | - |
| rechter Stick | Pos1 / Entf / Ende / Bild-ab | - |
| L3 / R3 | Ziffernblock 0 / Bild-auf | - |

Esc beendet den Simulator, F2 schaltet LED-Optik und Pixel um. Die Standardbelegung gilt nach **physischer Position im US-Layout** (SDL-Scancodes). Auf deutschem QWERTZ liegt ";" auf "Ö".

**Tastenbelegung einstellbar (0.25):** Beide Layouts kommen aus `pixeldeck-keys.ini`. Gesucht wird neben dem Programm, dann im Datenordner (`--data-dir`, Standard `~/.pixeldeck` bzw. `%APPDATA%\pixeldeck`); `--keys <datei>` gibt den Pfad fest vor. Fehlt die Datei, legt der Simulator sie mit der Standardbelegung an, bevorzugt neben dem Programm, sonst im Datenordner. Löschen setzt also zurück, F5 lädt sie im laufenden Simulator neu. Aufbau: Sektionen `[keyboard1]` und `[keyboard2]`, Zeilen `<funktion> = <taste>` mit den Funktionen `a b x y l r start select up down left right l3 r3` und `lstick_left/right/up/down`, `rstick_left/right/up/down` (beide Layouts dürfen Sticks haben). Tastennamen gelten nach Beschriftung im eingestellten Tastaturlayout (SDL-Tastenname, z. B. "Ö", "Space", "Right Shift"), ersatzweise als SDL-Scancode-Name oder `scancode:<n>`. Tasten, für die SDL keinen Scancode kennt, sind über den Rohcode des Systems belegbar (`raw:0x63`, Windows-Scancodes 0x01-0xFF und 0xE0xx), ihr Zustand kommt dann aus den Tastenereignissen. Anlass: Wine erkennt manche X-Tastaturbelegungen nicht vollständig (z. B. KDE/Wayland mit deutscher Belegung) und schickt für Ö den Ersatz-Scancode 0x63 statt 0x27; `--log-keys` schreibt jedes Tastenereignis mit Scancode, Keycode und Rohcode ins Log; die angelegte Datei nutzt die Namen des Layouts, auf deutscher Tastatur also "Ö". Mehrere Zeilen für eine Funktion ergeben bis zu 4 Tasten; die erste gültige Zeile ersetzt die Vorgabe, ein leerer Wert gibt die Funktion frei, nicht genannte Funktionen behalten die Vorgabe. Unbekannte Tasten, Funktionen oder Sektionen meldet das Log mit Zeilennummer, die Vorgabe bleibt. Beim Laden schreibt das Log die wirksame Belegung, und die erste Betätigung einer freien Taste meldet ihren Namen, wie er in die Datei gehört. Esc und F2/F5 sind fest. Headless und im Fuzz-Modus wird die Datei nicht gelesen.

---

## 16. Build, Repo, Assets, Tests

### 16.1 Werkzeuge

- **ESP32:** ESP-IDF **v5.5**, CMake. Projekt unter `platform/pixeldeck/esp32/`; Core und Spiele werden über dieselben CMake-Dateien eingebunden wie am PC. HUB75 über `ESP32-HUB75-MatrixPanel-DMA` **3.1.0** (MIT-Lizenz geprüft) per IDF Component Manager (Git-Tag, `dependencies.lock`).
- **Dev-Kanal (ESP32, `PD_DEV=ON`):** Textbefehle `!<befehl>` über USB → xmega → ESP-RX (`fb`, `press`, `stick`, `stat`, `raw`, `hang`, `crash`, `reset`), Werkzeug `tools/pd_serial.py`. Im Release (`-DPD_DEV=OFF`) nicht enthalten.
- **PC:** CMake, SDL3. Linux ist Pflicht, Windows optional.
- **Assets:** Python 3 + Pillow (Python ist durch ESP-IDF ohnehin vorhanden).
- **Tests:** doctest (MIT-Lizenz, header-only).
- **WebPad-Seite:** `tools/pd_embed.py` (Python 3, nur Standardbibliothek) bettet `web/webpad.html` gzip-komprimiert in `pd_core` ein; Ziel < 20 KB, der Build warnt darüber.
- **ESP32 und WLAN (M6):** `CONFIG_HTTPD_WS_SUPPORT=y`. Die main-Komponente wird mit `WHOLE_ARCHIVE` gelinkt, weil auf `hal_net.cpp` nur `pd_core` verweist und der Linker die Datei sonst verwirft.

### 16.2 Verzeichnisse

```
pixeldeck/
├── CMakeLists.txt            # PC-Build
├── core/
│   ├── include/pd/           # Spiel-API
│   │   └── hal/              # HAL-Schnittstelle (nur Header)
│   └── src/                  # OS
├── platform/
│   ├── pc/                   # SDL3-HAL, Simulator, main()
│   └── pixeldeck/            # Konsole
│       ├── esp32/            # IDF-Projekt, HAL, app_main()
│       └── xmega/            # Firmware Eingabe/Power-Controller (LUFA), kein Teil der HAL
├── games/<id>/               # game.cpp, assets/icon.png, ...
├── web/                      # WebPad-Seite
├── tools/                    # Asset-Konverter, Dev-Werkzeuge
│   └── sprung/               # Level-Generatoren für SPRUNG (Physik-Nachbau, Python 3)
├── docs/                     # diese Spezifikation
└── tests/                    # Unit-Tests (Test-HAL) + Headless-Smoke-Tests
```

- `core` und `games` linken weder SDL noch IDF. Falscher Include = Build-Fehler.
- Spiele werden automatisch aus `games/*` eingesammelt, Ausschluss per Konfigurationsliste.
- Unit-Tests linken gegen eine dritte, minimale **Test-HAL**.

### 16.3 Asset-Pipeline

- PNGs liegen beim Spiel (`games/<id>/assets/`).
- Der Konverter erzeugt beim Build `constexpr`-Arrays in RGB565 und einen Header `<id>_assets.h`. Generierte Dateien kommen nicht ins Repo.
- PNG-Alpha (< 50 % **[Annahme]**) wird zu `TRANSPARENT`.
- Spritesheets: Rastergröße im Dateinamen (`player_8x8.png` → `assets::player`, Frames zeilenweise). Begleitdatei noch nicht umgesetzt.
- `icon.png` (16x16) ist pro Spiel Pflicht; fehlt es, bricht CMake ab.
- Opakes reines Magenta wird mit Warnung zu `0xF81E`.
- Werkzeug: `tools/pd_assets.py` (Python 3 + Pillow). Der Header liegt unter `build/generated/<id>/`, Arrays haben interne Bindung, damit gleichnamige Assets verschiedener Spiele nicht kollidieren.

### 16.4 Konfigurationswerte

| Name | Startwert |
|---|---|
| `PD_ARENA_SIZE` | 32 KB (M6, vorher 64 KB) |
| `PD_SAVE_MAX` | 4 KB |
| `PD_MAIN_STACK_SIZE` | 16 KB |
| `PD_TICK_HZ` | 60 |
| `PD_WATCHDOG_MS` | 5000 |
| `PD_SLOT_HOLD_MS` | 10000 |
| `PD_AUDIO_RATE` | 22050 |
| `PD_MAX_PROFILES` | 16 |

---

## 17. Meilensteine

| | Inhalt |
|---|---|
| **M1 Gerüst (PC)** | CMake, Game-API, Arena, Gfx + beide Fonts, Input-Snapshot Slot 0 (Tastatur), SDL3-Fenster mit LED-Optik, Direktstart, Testspiel |
| **M2 Spiele + Launcher** | Launcher, Systemmenü (Weiter/Beenden/Helligkeit), Storage, Asset-Konverter, Headless-Smoke-Test, Snake, Pong, Fallblock-Spiel |
| **M3 ESP32** | IDF-Projekt, HAL für Display/Time/Storage/Log/Random, Input und Power über den xmega-Link, Watchdog und Crash-Meldung, Dev-Kanal |
| **M4 Mehrspieler + Profile** | Slot-Manager, Join, Lobby, Profile, Highscores, SDL-Gamepads, zweites Tastaturlayout |
| **M5 Audio** | Synth, Sfx-API, SDL-Ausgabe; ESP-Ausgabe über die internen DACs (umgesetzt nach M6, 0.15; ESP 0.16) |
| **M6 WebPad** | AP, Captive Portal, WebSocket-Protokoll, Controller-Seite, Rumble, auch am PC (umgesetzt vor M5) |

Startspiele (eigene Designs, keine Nachbildungen bestehender Spiele):
- **Snake** - 1-4P. Tempo: Zugintervall 10 Ticks minus Länge/8, mindestens 3 (0.11, vorher 8) **[Annahme]**. Schlangen in Spielerfarbe (0.11); haben zwei Profile dieselbe Farbe, bekommen beide die Slotfarbe (0.12). Vor dem Start Modus wählen (Links/Rechts, wird im Spielstand gemerkt):
  - **KLASSIK**: nur Futter. Highscore nur allein im Klassik-Modus **[Annahme]**, damit Powerup- und Mehrspielerrunden die Liste nicht verzerren.
  - **POWER**: zusätzlich alle 2-4 s ein Powerup (max. 4 gleichzeitig, 0.13, vorher 3-7 s und max. 2; liegt 10 s, blinkt vor dem Verschwinden), +2 Punkte, wirkt nur auf den Fresser: blau = langsamer (6 s, Zugintervall x1,5), gelb = schneller (6 s, x2/3; hebt "langsamer" auf und umgekehrt), weiß = unverwundbar (5 s: durch alle Körper hindurch, Wände führen auf die Gegenseite; andere sterben weiterhin an diesem Körper; Schlange als Regenbogen, der mit 1 Umlauf/s vom Kopf zum Schwanz durchläuft, in der letzten Sekunde im Wechsel mit der eigenen Farbe, 0.13), violett = unsichtbar (6 s, nur der Kopf ist zu sehen, der Körper bleibt Hindernis), rot = Bombe (0.13, nur ab 2 Spielern): explodiert sofort am Kopf des Fressers; jede andere lebende Schlange mit einem Segment im Umkreis von 3 Feldern (euklidisch) wird ab dem kopfnächsten getroffenen Segment abgeschnitten, liegt der Kopf im Umkreis, stirbt sie; Unverwundbare bleiben verschont. Futter ist grün (0.13, vorher rot); im POWER-Modus liegen 10 Futter gleichzeitig (0.13), im KLASSIK-Modus weiter 1 (ab 3 Spielern 2). Restzeit als Leiste unter der Punktezahl. Werte sind **[Annahme]**, nach Spieltest anpassen.
  - Ab 2 Spielern: Startreihen abwechselnd von links und rechts, Countdown 2,5 s. Wand, Körper oder zwei Köpfe auf demselben Feld töten; Züge eines Ticks werden gemeinsam aufgelöst (Slot-Reihenfolge ohne Vorteil). Tote Körper bleiben 1 s als Hindernis. Letzter Überlebender gewinnt, Siege werden bis zum Moduswechsel gezählt; sterben alle gleichzeitig: unentschieden. Ab 3 Spielern liegen 2 Futter. Beitritt wirkt ab der nächsten Runde.
- **Tennis** (`tennis`) - 1-2P; ohne zweiten Spieler steuert die CPU die rechte Seite. Erster mit 7 Punkten gewinnt. Schläger in Spielerfarbe, CPU hellgrau, bei gleicher Farbe Seitenfarben blau/orange (0.12); Mittellinie vertikal zentriert (0.11).
- **Fallblock-Spiel STAPEL** (`stapel`, englisch STACK) - Zweierpaare farbiger Blöcke fallen in einen 6x10-Schacht; 3 oder mehr gleiche Farben waagerecht oder senkrecht lösen sich auf, Ketten zählen mehrfach. Highscore, Text, Spielstand (wird in `onShutdown` gesichert und beim nächsten Start fortgesetzt). Vorschau des nächsten Paars direkt rechts neben dem Schacht (0.11).
- **BLOECKE** (`bloecke`, englisch BLOCKS, 0.14) - Fallblock-Spiel mit den sieben Vierersteinen, portiert aus larsledmatrix (`games/tetris`), Name und Farben eigene. Feld 10x18 mit 2 px pro Feld, davon 16 Reihen sichtbar; die oberen 2 Reihen liegen über dem Bildschirm, zählen sonst wie die anderen, neue Steine erscheinen dort (0.24, vorher 10x16, saveVersion 2 setzt den Spielstand zurück). Mechanik wie im Original: Startstufe 0-9 (Vorgabe 9) mit Links/Rechts, A startet; Fallzeit je Stufe aus der Originaltabelle (53 bis 3 Ticks pro Zeile), Schieben mit Wiederholung nach 12 Ticks alle 5, Runter alle 4 Ticks (+Stufe+1 Punkte pro Zeile), A dreht rechts, B links, rechter Stick setzt die Lage direkt, keine Wandausweichung; 3 Ticks bis zum nächsten Stein; volle Reihen blinken 1,5 s, Punkte 40/100/300/1200 mal (Stufe + 1); Stufe steigt, solange Stufe < Reihen/10; ragt ein Stein auch über die beiden verdeckten Reihen hinaus oder passt ein neuer Stein nicht mehr hinein, füllt sich das Feld von unten (80 Ticks) und der Score geht an die Highscores. Neu gegenüber dem Original: Rahmen in Spielerfarbe, Spielstand allein (in `onShutdown`, Fortsetzen mit A), Highscore-Menü und Pause entfallen (macht das OS). Zu zweit (0.14): sobald Slot 1 belegt ist, links Feld P1, rechts Feld P2, Mitte mit Vorschau, Punkten (ab 10000 als K/M) und Stufe; beide spielen unabhängig, jeder bekommt seinen Highscore. Ein laufendes Feld bleibt nach Trennung von P2 bestehen. Zu zweit kein Spielstand. Im Original lagen die Felder zu zweit um 90 Grad gedreht für gegenübersitzende Spieler; hier aufrecht nebeneinander **[Annahme]**.
- **KISTEN** (`kisten`, englisch CRATES, 0.14) - Schiebe-Puzzle, portiert aus larsledmatrix (`games/sokoban`), Farben und Level aus dem Original. 7 Sammlungen von sourcecode.se mit 883 Leveln (Microban I-IV von David W. Skinner, A.K.K. Informatika von Peter Asztalos, AC-Smileys_3 von Andrej Cerjak, SokHard von Lee Haywood; Autoren in `levels.cpp`), max. 27x16 Felder, Zoom = größte ganze Zahl, die passt (mind. 2 px). Pro Sammlung wird ein Level nach dem anderen freigeschaltet. Auswahl: Links/Rechts Level (mit Umlauf, bis zum ersten ungelösten), Hoch/Runter Sammlung, A startet; gelöste Level grün, fertige Sammlung mit grünem Rahmen. Im Level: Steuerkreuz mit Wiederholung, B oder Y nimmt Züge zurück (Ringpuffer 256), X zurück zur Auswahl (Level verworfen; im Original Menütaste, Start/Select sind hier belegt). Gelöst: "GESCHAFFT" mit Zugzahl 2 s oder A, danach ist das nächste Level gewählt. Spielstand: Fortschritt aller Sammlungen plus angefangenes Level mit Undo-Verlauf (ca. 820 Byte), geschrieben beim Lösen und in `onShutdown`. Kein Highscore. **[Offen]** Weitergabebedingungen der Levelsammlungen prüfen (Microban: frei mit Nennung des Autors; die übrigen drei nicht geprüft).
- **SPRUNG** (`sprung`, englisch LEAP, 0.17) - Auto-Runner, 1P, eigener Entwurf im Genre der Rhythmus-Hüpfspiele. Die Figur (4x4 px, Spielerfarbe, Auge dreht sich in der Luft) läuft mit 0,75 px/Tick nach rechts und steht in Bildschirmspalte 8, also 52 px Sicht nach vorn (vorher Spalte 14, auf Wunsch des Nutzers); A, B oder Hoch springt (32 Ticks Luft, 10 px hoch), Halten springt bei jeder Landung erneut. Feld 8 Reihen zu 4 px, Level aus Abschnitten in `levels.cpp`: Blöcke (von oben landen, Seite oder Unterseite ist tödlich), Stacheln (Trefferfläche 2x2 px), gelbe Kugel (Druck in der Luft springt, Druck zählt 6 Ticks vorher), Sprungfeder (springt von selbst, ca. 19 px; sie löst schon bei Berührung ihres Feldes aus, wer draufspringt, startet also weiter oben und kommt höher, vom Nutzer gewollt; gezeichnet als Fuß, Zickzack-Spirale und Platte, nach dem Abschuss 12 Ticks lang ausgefahren), Schwerkraft-Portale (beim Umdrehen wird die Geschwindigkeit halbiert, zeigt sie gegen die neue Schwerkraft, verfällt sie, damit man knapp im Fallen nicht am alten Boden zerschellt), blauer Ring (Zeichen `b`, seit 0.22; Druck beim Berühren dreht die Schwerkraft um, mitten in der Luft und ohne Portal, Druck zählt wie bei der gelben Kugel 6 Ticks vorher, jeder Ring einmal pro Durchflug; danach bekommt die Figur 160/256 px pro Tick in die neue Fallrichtung, schnappt also sofort vom alten Boden weg und kann dort nicht zerschellen; gezeichnet wie die gelbe Kugel in kräftigem Blau rgb(60, 110, 255), deutlich vom hellblauen Portal unterschieden, benutzt gedimmt). Physik in `physics.h` ohne OS-Abhängigkeit. Auswahl mit Links/Rechts: fünf Level AUFTAKT/WARMUP, FEDERN/SPRINGS, WOLKEN/CLOUDS, KOPFUEBER/UPSIDE, WENDE/FLIP (36, 32, 36, 36 und 36 s; 0.19: AUFTAKT ist das frühere TAKT ohne Kugeln, ZACKEN und das alte AUFTAKT entfallen, saveVersion 2 setzt den Spielstand zurück; 0.20: WOLKEN neu als Level 3, saveVersion 3 setzt den Spielstand erneut zurück, weil sich die Indizes verschieben; 0.21: KOPFUEBER neu und taktfest, saveVersion 4; 0.22: WENDE ersetzt ZWEI WEGE, saveVersion 5). Alle fünf Level sind taktfest: jeder Absprung liegt auf einem Achtel der Musik, jeder Abschnitt ist genau ein oder zwei Takte (45 oder 90 Spalten) und erfüllt die Übergangsregel (unten), der Endlos-Modus reiht sie aneinander; Leveldaten per Skript aus einer Schlagliste erzeugt (`tools/sprung/levels.py`, Physik-Nachbau und Bausteine in `tools/sprung/bausteine.py`; Ausgabe ins Temp-Verzeichnis, zum Einsetzen in `levels.cpp`). AUFTAKT führt Stacheln ein (anfangs nur auf dem Kick, später Viertel und Synkopen), dazu Blockstufen, Gruben und eine Feder, in die man hineinläuft. FEDERN führt Sprungfedern ein: mitnehmen, auf den Turm, in Folge über Stachelfelder, auf die Mauer, unter niedriger Decke überspringen (sonst Kopfstoß), von oben draufspringen, um einen Turm zu erreichen, der vom Boden aus nicht erreichbar ist; keine Kugeln, keine Portale. WOLKEN (Thema Luftschloss, Farben Schiefergrau-Blau mit weißen Kanten, Musik in F-Dur) führt die gelben Kugeln ein: kaum Boden, schwebende Inseln aus einer Blockreihe ohne Unterbau, lange Gruben. Erst eine Kugel über einer kurzen Grube, dann längere Gruben und Kugelketten (zwei Achtel Abstand, die Kette steigt leicht), Inseln in verschiedenen Höhen, Kugel nach einer Feder (hoch oben) und nach dem Sturz von einer Inselkante (tief unten), Stacheln auf Inseln und Kugeln unter einer Wolke (Block), die man auslassen muss, sonst stößt man sich den Kopf; Drücke liegen mindestens zwei Achtel auseinander, keine Portale. KOPFUEBER (grün, 9 Takte) führt die Schwerkraft-Portale ein. Man springt in die Portale hinein: G (nach oben) in Reihe 3-4 ist nur per Sprung erreichbar, N (zurück) in Reihe 2-3 erreicht man von der Decke aus per Sprung "nach unten"; unter jeder Kopfüber-Strecke liegt bis zum Rückweg-Portal eine lange Grube, sodass Unten-Bleiben scheitert. Steigerung: erst ein Portal mit langer, ruhiger Decke und einem Rückweg-Portal an der Decke zum Durchlaufen, dann Stacheln an der Decke (kopfüber "hinunter" überspringen), Rückweg per Sprung, Wechsel Boden/Decke über zwei Takte, Zickzack im Abstand von vier Achteln, Loch in der Decke (abspringen, sonst fällt man hinaus), zum Schluss zwei dichte Takte mit Deckenstacheln, Löchern und Bodenstacheln; keine Weggabelungen, Federn und Kugeln kommen nicht vor. Der Test prüft, dass kein Abschnitt mit Portal ohne Umdrehen lösbar ist. WENDE (orange wie zuvor ZWEI WEGE, dessen Melodie es übernimmt, 9 Takte) führt den blauen Ring ein. Unter jeder Strecke an der Decke liegt eine Grube, über jeder Strecke am Boden nach einem Ring hinab fehlt die Decke, Unten- oder Oben-Bleiben scheitert also wie in KOPFUEBER. Steigerung: erster Ring am Boden mit Decke darüber (im Laufen drücken, hinauf an die Decke, zurück durchs Rückweg-Portal), Ring hinauf und Ring an der Decke wieder hinab, Ringe über Gruben (abspringen, zwei Achtel später im Flug drücken, auch von der Decke aus), gelb und blau im Wechsel (Sprung, gelbe Kugel, blauer Ring), Deckenstacheln zwischen den Ringen, Ping-Pong zwischen Boden und Decke über zwei Takte, zum Schluss zwei dichte Takte mit Drücken im Abstand von zwei Achteln (14 Drücke, engste Zeitfenster 3 Ticks); keine Weggabelung. ZWEI WEGE (Federn unter niedrigen Decken, Weggabelungen) entfällt mit 0.22, die Weggabelungen der Endlos-Abschnitte mit 0.23. Dazu kommt ENDLOS; Hoch/Runter wählt NORMAL oder UEBEN. Fortschritt als Linie in der obersten Pixelzeile, Versuchszähler als mitlaufendes Schild, beim Tod Explosion und Prozent, nach 50 Ticks neuer Versuch. UEBEN: alle 100 Ticks am Boden ein Checkpoint (max. 3), Tod setzt dorthin zurück, wer innerhalb von 45 Ticks erneut stirbt, einen weiter zurück; zählt nicht für den Rekord. ENDLOS: hat seit 0.23 keine eigenen Abschnitte mehr, sondern reiht die Abschnitte der fünf Level zufällig aneinander (vorher 20 eigene Abschnitte in drei Stufen). Ein Takt (16 Achtel, 240 Ticks) sind genau 45 Spalten; die Strecke beginnt mit einem ruhigen Takt Boden, danach folgen ohne Lücke Abschnitte von genau 1 oder 2 Takten, jeder beginnt also auf einem Taktanfang, und jeder Absprung und Kugel-Druck liegt auf einem Achtel der Musik. Übergangsregel: jeder Abschnitt beginnt und endet mit der Figur ruhig am Boden (normale Schwerkraft, Taste los), erste Spalte Boden, letzter Absprung spätestens auf Achtel 13 des letzten Takts und vor dem Ende gelandet, die letzten drei Spalten freier Boden; damit ist jede Reihenfolge spielbar. Stufen: alle 180 Spalten (4 Takte) kommt das nächste Level hinzu, maßgeblich ist die Spalte, an der der Abschnitt beginnt; erst nur AUFTAKT, ab Spalte 180 auch FEDERN, ab 720 alle fünf. Gewählt wird in der Hälfte der Fälle das neueste Level, sonst ein beliebiges freigeschaltetes, darin ein zufälliger Abschnitt, nie derselbe zweimal hintereinander. Farben und Musik wechseln mit jeder Stufe (also auf einem Taktanfang) zum neuen Level und gehen nach dem fünften reihum weiter. Strecke in Feldern geht an die Highscores. Gespeichert: bester Fortschritt und Versuche je Level, Endlos-Rekord, Auswahl. X zurück zur Auswahl. Musik pro Level aus 16 Achteln bei 120 BPM (Bass, Melodie, Kick, Hi-Hat) auf allen vier Kanälen, beginnt mit jedem Versuch neu. `tests/test_sprung.cpp` prüft per Breitensuche mit derselben Physik, dass jedes Level und jeder Abschnitt für sich lösbar ist, auch wenn die Taste nur alle 4 Ticks (ca. 67 ms) wechseln darf; für alle fünf Level Lösbarkeit mit der Taste nur auf Achteln (AUFTAKT um ein halbes Achtel versetzt unlösbar) und je Abschnitt die Übergangsregel (Breite 45 oder 90, Lösbarkeit mit der Taste nur auf Achteln, ruhiges Ende am Boden); für den Endlos-Modus jedes geordnete Paar aus allen Abschnitten aller Level hintereinander im Takt; dass kein Abschnitt mit Portal ohne Umdrehen lösbar ist, in FEDERN außerdem, dass jede Feder unter einer Decke tödlich ist und zwei Abschnitte nur mit Draufspringen schaffbar sind, in WOLKEN, dass das Level und jeder Abschnitt ohne Kugeln unlösbar ist, jede Kugel von einem Lauf ins Ziel benutzt wird und genau die zwei Kugeln unter Wolken immer tödlich sind, in KOPFUEBER, dass jede Gruppe von Deckenstacheln ohne Absprung von der Decke kurz davor unlösbar ist, in WENDE, dass jeder Abschnitt blaue Ringe hat und ohne sie unlösbar ist, und in allen Leveln, dass niemand in den 8 Ticks nach dem Umdrehen (Portal oder blauer Ring) stirbt. Physikwerte, Levelaufbau, Checkpoint-Abstand und Musik sind **[Annahme]**, nach Spieltest anpassen.
- später ein **4-Spieler-Partyspiel** mit Lichtspuren als Zugpferd für das WebPad

---

## 18. Offene Punkte

1. ~~UART-Protokoll zum zweiten µC~~ dokumentiert in 1.2, Paketrate und Gnadenfrist in M3 umgesetzt. Offen bleibt die Stick-Kalibrierung
2. RAM gemessen (14.1): genug Reserve; `PD_ARENA_SIZE` in M6 auf 32 KB halbiert (16), `PD_MAIN_STACK_SIZE` (16 KB) bleibt vorerst, Stack könnte auf 8 KB sinken. NVS-Partition 128 KB
3. Tick-Dauer gemessen (14.1): unter 0,5 ms. Die PC-Warnschwelle von 1666 µs bleibt
4. Audio-Hardware: entschieden für interne DACs an Klasse-D-Verstärker, Firmware vorbereitet (1.3). Offen: Verstärkertyp (Differenzeingang? Freigabe-Pin?), Test am Gerät, Lautstärkestufen
5. ~~Fonts erstellen bzw. lizenzkonforme Quelle wählen~~ erledigt in M1 (selbst gepixelt)
6. ~~QR-Code-Lesbarkeit auf der Matrix testen~~ umgesetzt (12.2), mit Handykamera lesbar
7. ~~WLAN-Passwortschema für das WebPad~~ **[Annahme]** in M6: WPA2, 8 zufällige Ziffern pro Gerät (13.1); bestätigen
8. GIF-Encoder für den Simulator auswählen (Lizenz)
9. Registrierungs-Syntax, falls Windows/MSVC wichtig wird (Designated Initializers)
10. ~~Lizenz von `ESP32-HUB75-MatrixPanel-DMA` bestätigen~~ MIT, geprüft in M3
11. ~~Sichtprüfung am Gerät~~ in M3 bestätigt (Bild wie am PC, Gamma 2,2 passt); Tastenzuordnung und Stick-Richtungen ebenfalls
12. Profil anlegen direkt in der Profilwahl beim Join (bisher nur im Systemmenü)
13. Gamepad-Belegung nach Position (Nintendo) am echten Controller prüfen; Xbox-Nutzer erwarten "A" unten
14. ~~Am ESP sind Slots 1-3 bis zum WebPad (M6) nicht erreichbar~~ mit dem WebPad erreichbar
15. WebPad mit echten Handys prüfen (M6 nur mit WebSocket-Client am PC und AP-Sichtbarkeit am Gerät getestet): Captive Portal auf Android und iOS (öffnet sich die Seite, bleiben `localStorage` und WebSocket im Portal-Browser erhalten?), Vibration, Multitouch, Latenz, Heap mit 4 Handys. Test mit zwei Handys (M6, nach dem Socket-Fix): beide gleichzeitig verbunden und beigetreten, Captive Portal öffnete sich auf iOS (`hotspot-detect.html`) und Android (`generate_204`). Tokens bleiben pro Browser erhalten, aber Portal-Browser und normaler Browser desselben Handys haben getrennte Speicher, also zwei Geräte-IDs und getrennte Profilwahl. Aussetzer von 1-2 s mit zwei Handys: ein Teil kam von einem zweiten, im Hintergrund gedrosselten Browser desselben Handys (Portal-Fenster, 1 Nachricht/s), dazu Lücken von 300-600 ms bei knappem Heap (4,9 KB). Nach Socket-Fix, TCP_NODELAY und Puffer-Tuning im Test mit zwei Handys keine Aussetzer mehr bemerkt; Diagnose bleibt vorerst drin. iOS: das Captive-Portal-Fenster dreht nicht ins Querformat, in Safari geht es; die Seite zeigt hochkant einen Hinweis dazu
16. RAM mit WLAN knapp: mit zwei echten Handys fiel der Heap vor dem Puffer-Tuning auf 4,9 KB, mit 3 simulierten danach auf 11 KB. Umgesetzt: `PD_ARENA_SIZE` von 64 auf 32 KB (Spiele brauchen bisher max. 1,3 KB)
17. ~~M5 Audio steht noch aus~~ umgesetzt in 0.15 (10); ESP-Ausgabe vorbereitet in 0.16 (4); offen bleibt das Abstimmen der Effekte und Lautstärkestufen nach Gehör
