#pragma once
#include <cstdint>

namespace pd::os {

// OS-Einstellungen im reservierten Namensraum "os" (SPEC 8.2).
struct Settings {
  uint8_t version = 4;
  uint8_t brightnessLevel = 5;  // Index in kBrightnessSteps
  char    lastGame[13] = {};    // zuletzt im Launcher gestartetes Spiel
  // ab Version 2 (M6): WebPad
  uint8_t webpadOn = 0;         // beim Start einschalten
  char    apSuffix[5] = {};     // SSID PIXELDECK-<suffix>, 4 Hex-Ziffern, einmal zufällig erzeugt
  char    apPass[9] = {};       // WPA2-Passwort, 8 Ziffern, einmal zufällig erzeugt
  // ab Version 3: Sprache der Oberfläche (pd::Lang)
  uint8_t lang = 0;             // 0 Englisch, 1 Deutsch
  // ab Version 4 (M5): Ton
  uint8_t volumeLevel = 4;      // Index in kVolumeSteps
  uint8_t muted = 0;            // stumm, Stufe bleibt erhalten
};

constexpr int kBrightnessLevels = 7;
// Je Stufe etwa doppelt so lange OE (HUB75-Lib: 48 aktive Takte bei 20 MHz, 56 bei 10 MHz,
// mindestens 1): 1, 2, 4, 9, 18, 30, 48 Takte. 4 ist bei beiden Takten das technische Minimum.
constexpr uint8_t kBrightnessSteps[kBrightnessLevels] = {4, 12, 24, 48, 96, 160, 255};

constexpr int kVolumeLevels = 7;
// Gesamtlautstärke in 1/256, gleichmäßig in dB: je Stufe etwa 4,4 dB (Faktor 1,66) [Annahme]
constexpr uint16_t kVolumeSteps[kVolumeLevels] = {12, 20, 33, 55, 92, 153, 256};

bool loadSettings(Settings& s);
bool saveSettings(const Settings& s);

}  // namespace pd::os
