// Tonausgabe am PC (SPEC 10, 15): SDL3-Audiostream, der den Synth im Core abfragt.
// Headless mit --wav: die Samples werden pro Bild passend zur (virtuellen) Uhr berechnet
// und als WAV-Datei geschrieben, damit sich der Ton ohne Lautsprecher prüfen lässt.
#include <SDL3/SDL.h>

#include <cstdio>
#include <vector>

#include "pd/hal/audio.h"
#include "pd/hal/time.h"
#include "sim.h"

namespace pd::pc {
namespace {

struct AudioState {
  SDL_AudioStream* stream = nullptr;
  hal::audio::RenderFn render = nullptr;
  uint32_t rate = 0;
  // WAV-Aufnahme (headless)
  std::FILE* wav = nullptr;
  uint64_t wavStartUs = 0;
  uint64_t wavSamples = 0;
} a;

void SDLCALL feed(void*, SDL_AudioStream* s, int additional, int) {
  int16_t buf[512];
  while (additional > 0) {
    const int n = additional / 2 < 512 ? additional / 2 : 512;
    if (n <= 0) break;
    a.render(buf, size_t(n));
    SDL_PutAudioStreamData(s, buf, n * 2);
    additional -= n * 2;
  }
}

void put32(std::FILE* f, uint32_t v) {
  const uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
  std::fwrite(b, 1, 4, f);
}
void put16(std::FILE* f, uint16_t v) {
  const uint8_t b[2] = {uint8_t(v), uint8_t(v >> 8)};
  std::fwrite(b, 1, 2, f);
}

void wavHeader(std::FILE* f, uint32_t rate, uint32_t dataBytes) {
  std::fwrite("RIFF", 1, 4, f);
  put32(f, 36 + dataBytes);
  std::fwrite("WAVEfmt ", 1, 8, f);
  put32(f, 16);
  put16(f, 1);         // PCM
  put16(f, 1);         // mono
  put32(f, rate);
  put32(f, rate * 2);  // Bytes pro Sekunde
  put16(f, 2);
  put16(f, 16);
  std::fwrite("data", 1, 4, f);
  put32(f, dataBytes);
}

}  // namespace

// Aus present(): Samples bis zur aktuellen Uhrzeit nachrechnen und in die WAV-Datei schreiben.
void audioFrame() {
  if (!a.wav || !a.render) return;
  const uint64_t due = (hal::time::micros() - a.wavStartUs) * a.rate / 1000000u;
  int16_t buf[512];
  while (a.wavSamples < due) {
    const uint64_t left = due - a.wavSamples;
    const size_t n = left < 512 ? size_t(left) : 512;
    a.render(buf, n);
    std::fwrite(buf, 2, n, a.wav);  // Linux/Windows auf x86/ARM: little endian wie WAV
    a.wavSamples += n;
  }
}

}  // namespace pd::pc

namespace pd::hal::audio {
using pd::pc::a;

bool start(uint32_t sampleRate, RenderFn render) {
  stop();
  const pd::pc::SimConfig& cfg = pd::pc::config();
  a.render = render;
  a.rate = sampleRate;
  if (!cfg.wavPath.empty()) {
    a.wav = std::fopen(cfg.wavPath.c_str(), "wb");
    if (!a.wav) {
      std::fprintf(stderr, "[ERROR] WAV-Datei nicht beschreibbar: %s\n", cfg.wavPath.c_str());
      return false;
    }
    pd::pc::wavHeader(a.wav, sampleRate, 0);
    a.wavStartUs = hal::time::micros();
    a.wavSamples = 0;
    std::fprintf(stderr, "[INFO] Ton wird aufgezeichnet: %s\n", cfg.wavPath.c_str());
    return true;
  }
  if (cfg.headless || !cfg.audio) return false;
  if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
    std::fprintf(stderr, "[WARN] Kein Ton: %s\n", SDL_GetError());
    return false;
  }
  // kleiner Gerätepuffer für geringe Latenz (ca. 12 ms bei 44,1/48 kHz)
  SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512");
  const SDL_AudioSpec spec{SDL_AUDIO_S16, 1, int(sampleRate)};
  a.stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, pd::pc::feed,
                                       nullptr);
  if (!a.stream) {
    std::fprintf(stderr, "[WARN] Kein Ton: %s\n", SDL_GetError());
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    return false;
  }
  SDL_ResumeAudioStreamDevice(a.stream);
  return true;
}

void stop() {
  if (a.stream) {
    SDL_DestroyAudioStream(a.stream);  // wartet auf einen laufenden Callback
    a.stream = nullptr;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
  }
  if (a.wav) {
    const uint64_t bytes = a.wavSamples * 2;
    std::fseek(a.wav, 0, SEEK_SET);
    pd::pc::wavHeader(a.wav, a.rate, uint32_t(bytes > 0xFFFFFFF0u ? 0xFFFFFFF0u : bytes));
    std::fclose(a.wav);
    a.wav = nullptr;
  }
  a.render = nullptr;
}

}  // namespace pd::hal::audio
