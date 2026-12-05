#pragma once
#include <cstdint>

namespace pd {

// Soundeffekte (SPEC 10). Der Synth im Core hat vier Kanäle mit fester Wellenform:
// 0 und 1 Rechteck, 2 Dreieck, 3 Rauschen. Musik kommt später auf denselben Kanälen.
enum class Wave : uint8_t { Square, Triangle, Noise };

// Ein Effekt: Ton mit linearem Frequenzverlauf und Hüllkurve. Aggregat, also als
// constexpr im Flash anlegbar:  constexpr pd::Sfx kEat{pd::Wave::Square, 600, 900, 60};
struct Sfx {
  Wave     wave = Wave::Square;
  uint16_t freqStart = 440, freqEnd = 440;  // Hz, linearer Verlauf über die ganze Dauer;
                                            // Rauschen: Takt des Zufallsgenerators
  uint16_t durationMs = 100;                // Gesamtdauer inklusive Ausklingen
  uint8_t  volume = 200;                    // 0-255
  uint8_t  duty = 128;                      // nur Square: Pulsbreite, 128 = 50 %
  uint8_t  attackMs = 0, releaseMs = 0;     // linear ein- bzw. ausblenden, Teil der Dauer
};

class Audio {
public:
  static constexpr int CHANNELS = 4;
  static constexpr int ANY = -1;

  // Spielt sfx ab und ersetzt, was auf dem Kanal lief. channel = ANY: das OS nimmt den
  // Kanal passend zur Wellenform (Rechteck: den freien oder den länger laufenden der beiden).
  // Ein Kanal mit anderer Wellenform wird ignoriert und wie ANY behandelt.
  // Rückgabe: benutzter Kanal, -1 ohne Tonausgabe.
  int  play(const Sfx& sfx, int channel = ANY);
  void stop(int channel);                   // ANY = alle Kanäle
  bool busy(int channel) const;             // läuft dort noch ein Effekt (Schätzung über die Zeit)

private:
  uint64_t until_[CHANNELS] = {};           // geschätztes Ende je Kanal (hal::time::micros)
  uint64_t since_[CHANNELS] = {};           // Startzeit je Kanal
};

}  // namespace pd
