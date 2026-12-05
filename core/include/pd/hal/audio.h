#pragma once
#include <cstddef>
#include <cstdint>

// Tonausgabe (SPEC 10, 11). Präzisiert in M5: statt eines blockierenden write() aus einem
// Mixer-Task des Core holt die Plattform die Samples selbst ab. Sie ruft render() aus ihrem
// eigenen Audio-Thread bzw. -Task (PC: SDL-Audio-Callback, ESP32: I2S-Task, sobald es Hardware
// gibt). Der Core bleibt so ohne eigene Threads; Spiel und Mixer tauschen nur über eine
// sperrfreie Befehlsqueue Daten aus.
namespace pd::hal::audio {

// Füllt n Samples (mono, int16_t). Darf nicht blockieren und nichts allokieren.
using RenderFn = void (*)(int16_t* out, size_t n);

// Ausgabe mit sampleRate starten. false, wenn es keine Ausgabe gibt (ESP32 ohne Hardware,
// PC headless oder ohne Audiogerät); dann bleibt der Ton stumm.
bool start(uint32_t sampleRate, RenderFn render);

// Ausgabe anhalten. Danach wird render() nicht mehr aufgerufen.
void stop();

}  // namespace pd::hal::audio
