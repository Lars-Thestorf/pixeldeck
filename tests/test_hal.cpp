// Minimale Test-HAL: kein Fenster, Zeit läuft nur über sleepUntil, Speicher im RAM.
#include "test_hal.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "pd/hal/app.h"
#include "pd/hal/display.h"
#include "pd/hal/log.h"
#include "pd/hal/power.h"
#include "pd/hal/random.h"
#include "pd/hal/storage.h"
#include "pd/hal/time.h"

namespace testhal {
pd::hal::input::Device device{};
bool deviceAttached = true;
pd::hal::input::Device extra[4] = {};
int extraCount = 0;
uint32_t lastRumbleId = 0;
uint64_t nowUs = 0;
int presents = 0;
bool quit = false;
uint32_t lastRumbleMs = 0;
uint8_t brightness = 0;
void (*onPoll)(int) = nullptr;
pd::hal::power::PowerState power{};
int shutdownReadyCalls = 0;
pd::hal::app::LastReset nextReset{};
std::string activity;
uint32_t seedCalls = 0;
bool netStartOk = true;
bool netRunning = false;
std::vector<pd::hal::net::Event> netIn;
std::vector<NetMsg> netOut;
bool audioOk = true;
void (*audioRender)(int16_t*, size_t) = nullptr;
uint32_t audioRate = 0;

void netOpen(pd::hal::net::ClientId c) {
  pd::hal::net::Event e{};
  e.type = pd::hal::net::EventType::Open;
  e.client = c;
  netIn.push_back(e);
}
void netClose(pd::hal::net::ClientId c) {
  pd::hal::net::Event e{};
  e.type = pd::hal::net::EventType::Close;
  e.client = c;
  netIn.push_back(e);
}
void netMsg(pd::hal::net::ClientId c, std::vector<uint8_t> d) {
  pd::hal::net::Event e{};
  e.type = pd::hal::net::EventType::Message;
  e.client = c;
  e.len = uint8_t(d.size());
  std::memcpy(e.data, d.data(), d.size());
  netIn.push_back(e);
}

struct Entry { std::string name; std::vector<uint8_t> data; };
std::vector<Entry> store;

void reset() {
  device = {};
  device.id = 7;
  device.type = pd::hal::input::DeviceType::Builtin;
  std::strcpy(device.name, "TEST");
  device.connected = true;
  deviceAttached = true;
  for (int i = 0; i < 4; ++i) {
    extra[i] = {};
    extra[i].id = 100 + uint32_t(i);
    extra[i].type = pd::hal::input::DeviceType::Gamepad;
    std::snprintf(extra[i].name, sizeof extra[i].name, "PAD %d", i);
    extra[i].connected = true;
  }
  extraCount = 0;
  lastRumbleId = 0;
  nowUs = 0;
  presents = 0;
  quit = false;
  lastRumbleMs = 0;
  onPoll = nullptr;
  power = {};
  shutdownReadyCalls = 0;
  nextReset = {};
  activity.clear();
  netStartOk = true;
  netRunning = false;
  netIn.clear();
  netOut.clear();
  seedCalls = 0;
  audioOk = true;
}
void clearStorage() { store.clear(); }

Entry* find(const char* ns, const char* key) {
  const std::string n = std::string(ns) + "/" + key;
  for (Entry& e : store)
    if (e.name == n) return &e;
  return nullptr;
}
}  // namespace testhal

namespace pd::hal {
namespace display {
void init() {}
void present(const uint16_t*) { ++testhal::presents; }
void setBrightness(uint8_t b) { testhal::brightness = b; }
}  // namespace display
namespace input {
size_t poll(Device* out, size_t max) {
  if (testhal::onPoll) testhal::onPoll(testhal::presents);
  size_t n = 0;
  if (testhal::deviceAttached && n < max) out[n++] = testhal::device;
  for (int i = 0; i < testhal::extraCount && n < max; ++i) out[n++] = testhal::extra[i];
  return n;
}
void rumble(uint32_t id, uint16_t ms) {
  testhal::lastRumbleMs = ms;
  testhal::lastRumbleId = id;
}
}  // namespace input
namespace time {
uint64_t micros() { return testhal::nowUs; }
void sleepUntil(uint64_t t) { if (t > testhal::nowUs) testhal::nowUs = t; }
}  // namespace time
namespace log {
void write(Level, const char*) {}
}  // namespace log
namespace random {
uint32_t seed() { return 1234 + 7919 * testhal::seedCalls++; }  // je Lauf reproduzierbar
}  // namespace random
namespace app {
bool quitRequested() { return testhal::quit; }
void heartbeat() {}
void setActivity(const char* id) { testhal::activity = id ? id : ""; }
LastReset lastReset() {
  const LastReset r = testhal::nextReset;
  testhal::nextReset = {};
  return r;
}
}  // namespace app
namespace power {
PowerState read() { return testhal::power; }
void shutdownReady() { ++testhal::shutdownReadyCalls; }
}  // namespace power
namespace storage {
bool load(const char* ns, const char* key, void* buf, size_t len, size_t* outLen) {
  testhal::Entry* e = testhal::find(ns, key);
  if (outLen) *outLen = 0;
  if (!e) return false;
  if (outLen) *outLen = e->data.size();
  if (e->data.size() <= len) std::memcpy(buf, e->data.data(), e->data.size());
  return true;
}
bool save(const char* ns, const char* key, const void* buf, size_t len) {
  testhal::Entry* e = testhal::find(ns, key);
  if (!e) {
    testhal::store.push_back({std::string(ns) + "/" + key, {}});
    e = &testhal::store.back();
  }
  e->data.assign(static_cast<const uint8_t*>(buf), static_cast<const uint8_t*>(buf) + len);
  return true;
}
bool erase(const char* ns, const char* key) {
  const std::string n = std::string(ns) + "/" + key;
  for (size_t i = 0; i < testhal::store.size(); ++i)
    if (testhal::store[i].name == n) {
      testhal::store.erase(testhal::store.begin() + long(i));
      return true;
    }
  return false;
}
}  // namespace storage
namespace net {
void serveStatic(const char*, const uint8_t*, size_t, const char*) {}
bool start(const char*, const char*) {
  testhal::netRunning = testhal::netStartOk;
  return testhal::netRunning;
}
void stop() { testhal::netRunning = false; }
Info info() { return Info{testhal::netRunning, true, 0, 80, "192.168.4.1"}; }
size_t poll(Event* out, size_t max) {
  size_t n = 0;
  while (n < max && !testhal::netIn.empty()) {
    out[n++] = testhal::netIn.front();
    testhal::netIn.erase(testhal::netIn.begin());
  }
  return n;
}
bool send(ClientId c, const uint8_t* d, size_t len) {
  testhal::netOut.push_back({c, std::vector<uint8_t>(d, d + len)});
  return true;
}
}  // namespace net
namespace audio {
bool start(uint32_t rate, RenderFn fn) {
  if (!testhal::audioOk) return false;
  testhal::audioRate = rate;
  testhal::audioRender = fn;
  return true;
}
void stop() { testhal::audioRender = nullptr; }
}  // namespace audio
}  // namespace pd::hal
