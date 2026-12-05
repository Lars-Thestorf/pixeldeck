#include "synth.h"

#include <atomic>
#include <cstring>

#include "pd/config.h"
#include "pd/hal/audio.h"
#include "pd/hal/time.h"

namespace pd::os::synth {

namespace {

constexpr uint32_t kRate = PD_AUDIO_RATE;
constexpr int kPeak = 28;  // Spitze pro Kanal = volume * kPeak, 4 Kanäle passen in int16_t

struct Cmd {
  uint8_t stop;  // 1 = stop, 0 = play
  int8_t  channel;
  Sfx     sfx;
};

struct Voice {
  bool     on = false;
  Wave     wave = Wave::Square;
  uint8_t  volume = 0, duty = 128;
  uint32_t phase = 0;
  int64_t  incQ = 0, dIncQ = 0;      // Phasenschritt pro Sample in 1/65536, linearer Verlauf
  uint32_t pos = 0, len = 0;         // Samples
  uint32_t attack = 0, release = 0;  // Samples
  uint16_t lfsr = 1;                 // Rauschen, 15 Bit
};

// Queue: nur der OS-Task schreibt head, nur der Audio-Thread schreibt tail.
constexpr uint32_t kQueue = 32;
Cmd g_queue[kQueue];
std::atomic<uint32_t> g_head{0}, g_tail{0};
std::atomic<uint16_t> g_gain{256};
std::atomic<bool> g_running{false};

Voice g_voice[Audio::CHANNELS];  // gehört dem Audio-Thread

uint32_t msToSamples(uint32_t ms) { return uint32_t(uint64_t(ms) * kRate / 1000u); }

// Phasenschritt für f Hz in 1/65536 (Phase läuft einmal über 2^32 pro Periode)
int64_t incFor(uint32_t f, Wave w) {
  const uint32_t maxF = w == Wave::Noise ? kRate - 1 : kRate / 2;
  if (f < 1) f = 1;
  if (f > maxF) f = maxF;
  return int64_t((uint64_t(f) << 48) / kRate);
}

void startVoice(Voice& v, const Sfx& s) {
  const uint32_t len = msToSamples(s.durationMs);
  if (len == 0) { v.on = false; return; }
  v.wave = s.wave;
  v.volume = s.volume;
  v.duty = s.duty;
  v.pos = 0;
  v.len = len;
  v.attack = msToSamples(s.attackMs);
  v.release = msToSamples(s.releaseMs);
  v.incQ = incFor(s.freqStart, s.wave);
  v.dIncQ = (incFor(s.freqEnd, s.wave) - v.incQ) / int64_t(len);
  // Phase läuft weiter, damit ein neuer Effekt auf demselben Kanal nicht knackt;
  // Rauschen startet immer gleich, damit Effekte reproduzierbar klingen.
  if (s.wave == Wave::Noise) v.lfsr = 0x4000;
  v.on = true;
}

void drainQueue() {
  uint32_t tail = g_tail.load(std::memory_order_relaxed);
  const uint32_t head = g_head.load(std::memory_order_acquire);
  for (; tail != head; ++tail) {
    const Cmd& c = g_queue[tail % kQueue];
    if (c.stop) {
      for (int ch = 0; ch < Audio::CHANNELS; ++ch)
        if (c.channel < 0 || c.channel == ch) g_voice[ch].on = false;
    } else if (c.channel >= 0 && c.channel < Audio::CHANNELS) {
      startVoice(g_voice[c.channel], c.sfx);
    }
  }
  g_tail.store(tail, std::memory_order_release);
}

bool push(const Cmd& c) {
  const uint32_t head = g_head.load(std::memory_order_relaxed);
  if (head - g_tail.load(std::memory_order_acquire) >= kQueue) return false;
  g_queue[head % kQueue] = c;
  g_head.store(head + 1, std::memory_order_release);
  return true;
}

// Hüllkurve 0-256 an Position pos
int envelope(const Voice& v) {
  int e = 256;
  if (v.attack && v.pos < v.attack) e = int(uint64_t(v.pos) * 256 / v.attack);
  const uint32_t left = v.len - v.pos;
  if (v.release && left < v.release) {
    const int r = int(uint64_t(left) * 256 / v.release);
    if (r < e) e = r;
  }
  return e;
}

// Ein Sample eines Kanals, Bereich ca. +-volume*kPeak
int sample(Voice& v) {
  const int amp = v.volume * envelope(v) >> 8;  // 0-255
  const uint32_t old = v.phase;
  v.phase += uint32_t(v.incQ >> 16);
  v.incQ += v.dIncQ;
  int s = 0;
  switch (v.wave) {
    case Wave::Square:
      s = (old >> 24) < v.duty ? amp * kPeak : -amp * kPeak;
      break;
    case Wave::Triangle: {
      const int p = int(old >> 16);  // 0-65535
      const int tri = p < 32768 ? p * 2 - 32768 : (65535 - p) * 2 - 32768;
      s = int(int64_t(tri) * amp * kPeak >> 15);
      break;
    }
    case Wave::Noise:
      if (v.phase < old) {  // Überlauf = ein Takt des Zufallsgenerators
        const uint16_t bit = uint16_t((v.lfsr ^ (v.lfsr >> 1)) & 1u);
        v.lfsr = uint16_t((v.lfsr >> 1) | (bit << 14));
      }
      s = (v.lfsr & 1u) ? amp * kPeak : -amp * kPeak;
      break;
  }
  if (++v.pos >= v.len) v.on = false;
  return s;
}

}  // namespace

bool start() {
  if (g_running.load()) return true;
  const bool ok = hal::audio::start(kRate, &render);
  g_running.store(ok);
  return ok;
}

void stop() {
  if (!g_running.load()) return;
  hal::audio::stop();
  g_running.store(false);
}

bool running() { return g_running.load(std::memory_order_relaxed); }

void setGain(uint16_t gain) { g_gain.store(gain > 256 ? 256 : gain, std::memory_order_relaxed); }

bool pushPlay(int channel, const Sfx& sfx) { return push(Cmd{0, int8_t(channel), sfx}); }
bool pushStop(int channel) { return push(Cmd{1, int8_t(channel), Sfx{}}); }

void render(int16_t* out, size_t n) {
  drainQueue();
  const int gain = g_gain.load(std::memory_order_relaxed);
  bool any = false;
  for (const Voice& v : g_voice) any |= v.on;
  if (!any || gain == 0) {
    // stumm: Kanäle laufen trotzdem weiter, damit Effekte nicht nach dem Lautschalten
    // verspätet erklingen
    if (any)
      for (Voice& v : g_voice)
        if (v.on) {
          const uint32_t step = uint32_t(n) < v.len - v.pos ? uint32_t(n) : v.len - v.pos;
          v.pos += step;
          v.incQ += v.dIncQ * int64_t(step);
          if (v.pos >= v.len) v.on = false;
        }
    std::memset(out, 0, n * sizeof *out);
    return;
  }
  for (size_t i = 0; i < n; ++i) {
    int mix = 0;
    for (Voice& v : g_voice)
      if (v.on) mix += sample(v);
    mix = mix * gain >> 8;
    if (mix > 32767) mix = 32767;
    if (mix < -32768) mix = -32768;
    out[i] = int16_t(mix);
  }
}

void resetForTest() {
  g_head.store(0);
  g_tail.store(0);
  g_gain.store(256);
  for (Voice& v : g_voice) v = Voice{};
}

}  // namespace pd::os::synth

// --- Spiel-API ------------------------------------------------------------------

namespace pd {

namespace {
// Kanäle je Wellenform (SPEC 10)
Wave channelWave(int ch) { return ch < 2 ? Wave::Square : (ch == 2 ? Wave::Triangle : Wave::Noise); }
}  // namespace

int Audio::play(const Sfx& sfx, int channel) {
  if (!os::synth::running() || sfx.durationMs == 0) return -1;
  const uint64_t now = hal::time::micros();
  if (channel < 0 || channel >= CHANNELS || channelWave(channel) != sfx.wave) {
    switch (sfx.wave) {
      case Wave::Square: {
        // freier Rechteck-Kanal, sonst der, der schon länger läuft
        const bool free0 = until_[0] <= now, free1 = until_[1] <= now;
        channel = free0 ? 0 : (free1 ? 1 : (since_[0] <= since_[1] ? 0 : 1));
        break;
      }
      case Wave::Triangle: channel = 2; break;
      case Wave::Noise: channel = 3; break;
    }
  }
  if (!os::synth::pushPlay(channel, sfx)) return -1;
  since_[channel] = now;
  until_[channel] = now + uint64_t(sfx.durationMs) * 1000u;
  return channel;
}

void Audio::stop(int channel) {
  if (!os::synth::running()) return;
  if (channel >= CHANNELS) return;
  if (!os::synth::pushStop(channel < 0 ? -1 : channel)) return;
  for (int ch = 0; ch < CHANNELS; ++ch)
    if (channel < 0 || ch == channel) until_[ch] = 0;
}

bool Audio::busy(int channel) const {
  if (channel < 0 || channel >= CHANNELS) return false;
  return until_[channel] > hal::time::micros();
}

}  // namespace pd
