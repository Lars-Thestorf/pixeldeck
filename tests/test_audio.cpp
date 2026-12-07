// Synth, Mixer und Sfx-API (SPEC 10)
#include <doctest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "pd/audio.h"
#include "pd/config.h"
#include "pd/hal/storage.h"
#include "pd/input.h"
#include "pd/os/runtime.h"
#include "lang_impl.h"
#include "settings.h"
#include "synth.h"
#include "test_hal.h"

using namespace pd;

namespace {

std::vector<int16_t> render(size_t n) {
  std::vector<int16_t> v(n);
  REQUIRE(testhal::audioRender != nullptr);
  testhal::audioRender(v.data(), n);
  return v;
}

int peak(const std::vector<int16_t>& v, size_t from = 0, size_t to = SIZE_MAX) {
  int p = 0;
  for (size_t i = from; i < v.size() && i < to; ++i) p = std::max(p, std::abs(int(v[i])));
  return p;
}

// Vorzeichenwechsel im Bereich [from, to)
int crossings(const std::vector<int16_t>& v, size_t from, size_t to) {
  int c = 0;
  for (size_t i = from + 1; i < to && i < v.size(); ++i)
    if ((v[i - 1] < 0) != (v[i] < 0)) ++c;
  return c;
}

struct Fixture {
  Fixture() {
    testhal::reset();
    os::synth::stop();
    os::synth::resetForTest();
    REQUIRE(os::synth::start());
  }
  ~Fixture() { os::synth::stop(); }
};

constexpr uint32_t kRate = PD_AUDIO_RATE;

}  // namespace

TEST_CASE("Audio: ohne Ausgabe ist play() ein No-Op") {
  testhal::reset();
  os::synth::stop();
  testhal::audioOk = false;
  CHECK_FALSE(os::synth::start());
  Audio a;
  CHECK(a.play(Sfx{}) == -1);
  CHECK_FALSE(a.busy(0));
}

TEST_CASE_FIXTURE(Fixture, "Audio: Rechteck mit Frequenz, Lautstärke und Dauer") {
  CHECK(testhal::audioRate == kRate);
  Audio a;
  CHECK(a.play(Sfx{Wave::Square, 1000, 1000, 100, 255, 128}) == 0);
  const size_t len = kRate / 10;  // 100 ms
  auto v = render(len + 500);
  CHECK(peak(v, 0, len) == 255 * 28);
  // 1000 Hz über 100 ms: 100 Perioden, 200 Wechsel
  const int c = crossings(v, 0, len);
  CHECK(c >= 197);
  CHECK(c <= 201);
  CHECK(peak(v, len) == 0);  // danach still
}

TEST_CASE_FIXTURE(Fixture, "Audio: Dreieck und Rauschen") {
  Audio a;
  CHECK(a.play(Sfx{Wave::Triangle, 500, 500, 50, 200}) == 2);
  auto v = render(kRate / 20);
  const int p = peak(v);
  CHECK(p > 200 * 28 * 9 / 10);
  CHECK(p <= 200 * 28);
  CHECK(crossings(v, 0, v.size()) >= 48);

  CHECK(a.play(Sfx{Wave::Noise, 8000, 8000, 50, 200}) == 3);
  v = render(kRate / 20);
  CHECK(peak(v) == 200 * 28);
  CHECK(crossings(v, 0, v.size()) > 100);  // unregelmäßig, aber oft
}

TEST_CASE_FIXTURE(Fixture, "Audio: Frequenzverlauf und Hüllkurve") {
  Audio a;
  a.play(Sfx{Wave::Square, 200, 2000, 200, 255, 128, 20, 50});
  const size_t len = kRate / 5;
  auto v = render(len);
  // steigender Ton: zweite Hälfte hat viel mehr Wechsel als die erste
  CHECK(crossings(v, len / 2, len) > 2 * crossings(v, 0, len / 2));
  // Einblenden: am Anfang leise, nach 20 ms voll
  CHECK(peak(v, 0, 20) < 255 * 28 / 10);
  CHECK(peak(v, kRate / 50, kRate / 25) == 255 * 28);
  // Ausblenden: das letzte Sample ist fast still
  CHECK(peak(v, len - 10, len) < 255 * 28 / 20);
}

TEST_CASE_FIXTURE(Fixture, "Audio: Kanalwahl") {
  Audio a;
  const Sfx sq{Wave::Square, 440, 440, 100};
  testhal::nowUs = 1000;
  CHECK(a.play(sq) == 0);
  testhal::nowUs = 2000;
  CHECK(a.play(sq) == 1);
  CHECK(a.busy(0));
  CHECK(a.busy(1));
  testhal::nowUs = 3000;
  CHECK(a.play(sq) == 0);       // beide belegt: der ältere wird ersetzt
  testhal::nowUs = 4000;
  CHECK(a.play(sq) == 1);
  CHECK(a.play(sq, 1) == 1);    // ausdrücklich
  CHECK(a.play(sq, 2) != 2);    // Kanal 2 ist Dreieck: OS wählt
  CHECK(a.play(Sfx{Wave::Noise}, 0) == 3);
  testhal::nowUs = 1000000;
  CHECK_FALSE(a.busy(0));
  CHECK(a.play(sq) == 0);
  a.stop(Audio::ANY);
  CHECK_FALSE(a.busy(0));
  CHECK(a.play(Sfx{Wave::Square, 440, 440, 0}) == -1);  // Dauer 0
}

TEST_CASE_FIXTURE(Fixture, "Audio: stop und Mischung mehrerer Kanäle") {
  Audio a;
  a.play(Sfx{Wave::Square, 440, 440, 500, 255});
  a.play(Sfx{Wave::Square, 660, 660, 500, 255});
  a.play(Sfx{Wave::Noise, 5000, 5000, 500, 255});
  auto v = render(1000);
  CHECK(peak(v) > 255 * 28);  // mehrere Kanäle addieren sich
  a.stop(1);
  a.stop(3);
  v = render(1000);
  CHECK(peak(v) == 255 * 28);
  a.stop(Audio::ANY);
  v = render(1000);
  CHECK(peak(v) == 0);
}

TEST_CASE_FIXTURE(Fixture, "Audio: Gesamtlautstärke und Stumm") {
  Audio a;
  os::synth::setGain(128);
  a.play(Sfx{Wave::Square, 440, 440, 500, 200});
  auto v = render(500);
  CHECK(peak(v) == 200 * 28 / 2);
  os::synth::setGain(0);
  v = render(500);
  CHECK(peak(v) == 0);
  // stumm laufen die Effekte weiter: nach dem Lautschalten ist der alte Effekt vorbei
  render(kRate);
  os::synth::setGain(256);
  v = render(500);
  CHECK(peak(v) == 0);
}

TEST_CASE_FIXTURE(Fixture, "Audio: volle Queue verwirft Befehle") {
  Audio a;
  int dropped = 0;
  for (int i = 0; i < 100; ++i)
    if (a.play(Sfx{Wave::Triangle, 440, 440, 100}) < 0) ++dropped;
  CHECK(dropped == 100 - 32);
  render(10);  // leert die Queue
  CHECK(a.play(Sfx{Wave::Triangle, 440, 440, 100}) == 2);
}

TEST_CASE("Einstellungen: Version 3 bekommt Lautstärke-Vorgaben") {
  testhal::reset();
  testhal::clearStorage();
  os::Settings s;
  s.version = 3;
  s.brightnessLevel = 2;
  s.lang = 1;
  REQUIRE(hal::storage::save("os", "settings", &s, offsetof(os::Settings, volumeLevel)));
  os::Settings got;
  got.volumeLevel = 0;
  got.muted = 1;
  REQUIRE(os::loadSettings(got));
  CHECK(got.version == 4);
  CHECK(got.brightnessLevel == 2);
  CHECK(got.lang == 1);
  CHECK(got.volumeLevel == os::Settings{}.volumeLevel);
  CHECK(got.muted == 0);

  got.volumeLevel = 99;  // außerhalb der Skala -> lauteste Stufe
  got.muted = 7;
  REQUIRE(os::saveSettings(got));
  REQUIRE(os::loadSettings(got));
  CHECK(got.volumeLevel == os::kVolumeLevels - 1);
  CHECK(got.muted == 1);
}

TEST_CASE("Systemmenü: TON stellt Lautstärke und Stumm ein und speichert") {
  testhal::reset();
  testhal::clearStorage();
  os::synth::resetForTest();
  static bool audioDuringRun;
  static int peakMuted, peakLoud;
  audioDuringRun = false;
  peakMuted = peakLoud = -1;
  testhal::onPoll = [](int f) {
    constexpr uint16_t START = uint16_t(Button::Start), SELECT = uint16_t(Button::Select),
                       DOWN = uint16_t(Button::Down), LEFT = uint16_t(Button::Left),
                       A = uint16_t(Button::A);
    uint16_t b = 0;
    if (testhal::audioRender) audioDuringRun = true;
    if (f >= 10 && f < 75) b = START | SELECT;  // Menü auf
    // WEITER, BEENDEN, SPIELER, PROFILE, REKORDE, WEBPAD, HELL, TON
    if (f >= 78 && f <= 90 && f % 2 == 0) b = DOWN;
    if (f == 94) b = LEFT;  // Stufe 4 -> 3, Probeton
    if (f == 96) peakLoud = peak(render(200));
    if (f == 98) b = A;     // stumm
    if (f == 100) peakMuted = peak(render(200));
    if (f == 104) b = START;
    testhal::device.state.buttons = b;
  };
  os::RunOptions o;
  o.gameId = "testgame";
  o.maxTicks = 120;
  CHECK(os::run(o) == 0);
  testhal::onPoll = nullptr;
  CHECK(audioDuringRun);
  CHECK(testhal::audioRender == nullptr);  // am Ende gestoppt
  CHECK(peakLoud > 0);
  CHECK(peakMuted == 0);
  os::Settings s;
  REQUIRE(os::loadSettings(s));
  CHECK(s.volumeLevel == 3);
  CHECK(s.muted == 1);
}

TEST_CASE("Systemmenü: TON erreicht stumm mit Links und verlässt es mit Rechts") {
  testhal::reset();
  testhal::clearStorage();
  os::synth::resetForTest();
  static int peakLow, peakMuted;
  peakLow = peakMuted = -1;
  testhal::onPoll = [](int f) {
    constexpr uint16_t START = uint16_t(Button::Start), SELECT = uint16_t(Button::Select),
                       DOWN = uint16_t(Button::Down), LEFT = uint16_t(Button::Left),
                       RIGHT = uint16_t(Button::Right);
    uint16_t b = 0;
    if (f >= 10 && f < 75) b = START | SELECT;  // Menü auf
    if (f >= 78 && f <= 90 && f % 2 == 0) b = DOWN;
    if (f >= 92 && f <= 98 && f % 2 == 0) b = LEFT;  // Stufe 4 -> 0
    if (f == 99) peakLow = peak(render(200));
    if (f == 100) b = LEFT;   // leiseste Stufe -> stumm
    if (f == 101) peakMuted = peak(render(200));
    if (f == 102) b = LEFT;   // stumm bleibt stumm
    if (f == 104) b = RIGHT;  // zurück auf Stufe 0
    if (f == 108) b = START;
    testhal::device.state.buttons = b;
  };
  os::RunOptions o;
  o.gameId = "testgame";
  o.maxTicks = 120;
  CHECK(os::run(o) == 0);
  testhal::onPoll = nullptr;
  CHECK(peakLow > 0);
  CHECK(peakMuted == 0);
  os::Settings s;
  REQUIRE(os::loadSettings(s));
  CHECK(s.volumeLevel == 0);
  CHECK(s.muted == 0);
}

TEST_CASE("Systemmenü: ohne Tonausgabe kein TON") {
  testhal::reset();
  testhal::clearStorage();
  testhal::audioOk = false;
  testhal::onPoll = [](int f) {
    constexpr uint16_t START = uint16_t(Button::Start), SELECT = uint16_t(Button::Select),
                       DOWN = uint16_t(Button::Down), RIGHT = uint16_t(Button::Right);
    uint16_t b = 0;
    if (f >= 10 && f < 75) b = START | SELECT;
    // WEITER, BEENDEN, SPIELER, PROFILE, REKORDE, WEBPAD, HELL, ENGLISH
    if (f >= 78 && f <= 90 && f % 2 == 0) b = DOWN;
    if (f == 94) b = RIGHT;  // Sprache statt Lautstärke
    testhal::device.state.buttons = b;
  };
  os::RunOptions o;
  o.gameId = "testgame";
  o.maxTicks = 100;
  CHECK(os::run(o) == 0);
  testhal::onPoll = nullptr;
  CHECK(os::g_lang == Lang::De);
  os::g_lang = Lang::En;
  testhal::audioOk = true;
}
