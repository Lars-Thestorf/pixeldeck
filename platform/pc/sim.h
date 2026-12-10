#pragma once
#include <cstdint>
#include <string>

// Einstellungen des PC-Simulators, von main() vor pd::os::run() gesetzt.
namespace pd::pc {

struct SimConfig {
  int  scale = 12;          // Bildschirmpixel pro LED beim Fensterstart
  bool led = true;          // LED-Optik (runde Punkte) statt harter Pixel
  bool headless = false;    // kein Fenster, virtuelle Uhr (läuft so schnell wie möglich)
  bool fuzzInput = false;   // zufällige Eingaben auf Slot 0 (Smoke-Tests)
  uint32_t fuzzSeed = 1;
  int  fuzzPlayers = 1;     // Anzahl Zufallsgeräte (Slot 0 + Gamepads, die per A beitreten)
  std::string dataDir;      // Ablage für Storage; leer = Standardpfad
  int  webpadPort = 8080;   // HTTP/WebSocket-Port des WebPads, 0 = aus
  bool webpadForce = false; // --webpad: auch headless, dann mit echter Uhr
  bool audio = true;        // Ton über SDL (--mute: aus)
  std::string wavPath;      // --wav: Ton in diese Datei statt auf das Audiogerät
  bool logKeys = false;     // --log-keys: jedes Tastenereignis ins Log
  std::string keyFile;      // --keys: Tastenbelegung (leer = neben dem Programm/Datenordner)
};

SimConfig& config();
void shutdown();                                 // SDL aufräumen
bool writeLastFrame(const char* path);           // letztes Bild als PNG (64x32)
void audioFrame();                               // aus present(): WAV-Aufnahme fortschreiben
std::string dataDirPath();                       // Ablage für Storage (storage_pc.cpp)
bool writePng(const char* path, const uint16_t* fb, int w, int h);

}  // namespace pd::pc
