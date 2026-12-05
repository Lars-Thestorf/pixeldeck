#pragma once
#include <cstddef>
#include <cstdint>

#include "pd/audio.h"

// Synth und Mixer (SPEC 10). Der OS-Task schreibt Befehle in eine sperrfreie Queue
// (ein Schreiber, ein Leser), der Audio-Thread der Plattform holt sie in render() ab.
namespace pd::os::synth {

bool start();                    // hal::audio::start; false = keine Ausgabe, play() ist No-Op
void stop();
bool running();

void setGain(uint16_t gain);     // Gesamtlautstärke 0-256, wirkt ab dem nächsten render()

// Befehle aus dem OS-Task. false, wenn die Queue voll ist (Befehl verworfen).
bool pushPlay(int channel, const Sfx& sfx);
bool pushStop(int channel);      // -1 = alle

// Mischt n Samples. Aufruf nur aus dem Audio-Thread (bzw. in Tests direkt).
void render(int16_t* out, size_t n);

void resetForTest();             // Kanäle, Queue und Lautstärke zurücksetzen

}  // namespace pd::os::synth
