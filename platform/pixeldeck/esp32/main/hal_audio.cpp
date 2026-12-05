// Audio-HAL (SPEC 10, 11): interne 8-Bit-DACs (GPIO25 und GPIO26) per DMA über I2S0.
// Die HUB75-Lib belegt auf dem ESP32 I2S1, I2S0 ist frei. An den DACs hängt ein kleiner
// Klasse-D-Verstärker mit 8-Ohm-Lautsprechern (noch nicht bestückt, Stand 0.16).
//
// Asynchroner Modus des Treibers: die DMA-Puffer laufen im Ring, die DMA hält nie an. Nach
// jedem ausgegebenen Puffer meldet der Interrupt ihn über eine Queue; der Task auf Kern 0 füllt
// ihn mit dem nächsten Block aus render(). Der Takt kommt allein vom DAC. Ist der Task zu spät,
// wiederholt sich ein alter Block (Knackser), es hängt aber nichts.
// (Der blockierende Modus, dac_continuous_write, blieb nach wenigen Blöcken stehen: die DMA lief
// leer, alle Puffer hingen noch in der Kette des Treibers, und ohne freien Puffer startet er
// sie nicht neu. Am Oszilloskop: dauerhaft 1,6 V, der letzte Wert der Anlauframpe.)
#include <driver/dac_continuous.h>
#include <driver/gpio.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <freertos/queue.h>

#include <atomic>
#include <cstdint>

#include "esp_platform.h"
#include "pd/hal/audio.h"

// Signal an den beiden DACs:
//   0 = beide gleich (Mono auf beiden Ausgängen; Stereo-Verstärker mit zwei Lautsprechern
//       oder Mono-Verstärker an einem Ausgang)
//   1 = gegenphasig (GPIO26 = invertiert; Verstärker mit Differenzeingang, z. B. INP/INN,
//       doppelter Hub)
#ifndef PD_AUDIO_DAC_DIFF
#define PD_AUDIO_DAC_DIFF 0
#endif
// Feste Verstärkung vor der 8-Bit-Wandlung. Der Synth legt 4 volle Kanäle in int16_t aus;
// ein Kanal allein nutzt sonst nur ±28 von ±127 DAC-Stufen. Bei 2 ist ein Kanal ±56,
// zwei Kanäle ±112; mehr wird begrenzt.
#ifndef PD_AUDIO_DAC_GAIN
#define PD_AUDIO_DAC_GAIN 2
#endif
// Optionaler Freigabe-Pin des Verstärkers (SD/EN, high = an), -1 = keiner
#ifndef PD_AUDIO_AMP_EN_PIN
#define PD_AUDIO_AMP_EN_PIN -1
#endif

namespace {

const char* TAG = "audio";

constexpr int kChunk = 256;  // Samples pro Block (11,6 ms bei 22050 Hz)
constexpr int kDesc = 4;     // DMA-Puffer im Ring; Latenz bis ca. kDesc Blöcke (46 ms)
constexpr int kOut = PD_AUDIO_DAC_DIFF ? 2 : 1;  // Bytes je Sample im Ausgabepuffer
constexpr int kRampMs = 40;  // Anstieg auf Mitte (128) beim Start und zurück beim Stopp

dac_continuous_handle_t g_dac = nullptr;
QueueHandle_t g_free = nullptr;  // DMA-Puffer, die gerade ausgegeben wurden
pd::hal::audio::RenderFn g_render = nullptr;
uint32_t g_rate = 0;
std::atomic<bool> g_run{false};
SemaphoreHandle_t g_done = nullptr;
TaskHandle_t g_task = nullptr;
std::atomic<uint32_t> g_blocks{0}, g_errors{0};
std::atomic<int> g_lastErr{0};

// int16_t -> 0-255 um die Mitte 128, gerundet; Stille ergibt genau 128
inline uint8_t toDac(int s) {
  const int v = (s * PD_AUDIO_DAC_GAIN + 32768 + 128) >> 8;
  return uint8_t(v < 0 ? 0 : v > 255 ? 255 : v);
}

// Interrupt: Puffer fertig ausgegeben. Ist die Queue voll (Task zu spät), fliegt der älteste raus.
bool IRAM_ATTR onDone(dac_continuous_handle_t, const dac_event_data_t* e, void*) {
  BaseType_t woken = pdFALSE, tmp = pdFALSE;
  if (xQueueIsQueueFullFromISR(g_free)) {
    void* old;
    xQueueReceiveFromISR(g_free, &old, &tmp);
  }
  xQueueSendFromISR(g_free, &e->buf, &woken);
  return woken == pdTRUE;
}

// Nächsten freien DMA-Puffer mit n Samples füllen (Werte 0-255, je Sample kOut Bytes)
void put(const uint8_t* data) {
  void* buf;
  if (xQueueReceive(g_free, &buf, pdMS_TO_TICKS(200)) != pdTRUE) {
    g_errors.fetch_add(1);
    g_lastErr.store(ESP_ERR_TIMEOUT);
    return;
  }
  size_t loaded = 0;
  const esp_err_t err = dac_continuous_write_asynchronously(
      g_dac, static_cast<uint8_t*>(buf), size_t(kChunk * kOut * 2), data, size_t(kChunk * kOut),
      &loaded);
  if (err != ESP_OK) {
    g_errors.fetch_add(1);
    g_lastErr.store(err);
  }
  g_blocks.fetch_add(1);
}

inline void set(uint8_t* out, int i, uint8_t v) {
  if (kOut == 2) {
    out[2 * i] = v;
    out[2 * i + 1] = uint8_t(255 - v);
  } else {
    out[i] = v;
  }
}

// Langsam von 0 auf 128 bzw. zurück, damit der Verstärker nicht knackt. Gegenphasig laufen
// beide Ausgänge gemeinsam (keine Differenzspannung während der Rampe).
void ramp(bool up) {
  uint8_t out[kChunk * kOut];
  const int total = int(g_rate) * kRampMs / 1000;
  for (int done = 0; done < total;) {
    for (int i = 0; i < kChunk; ++i, ++done) {
      const int d = done < total ? done : total - 1;
      const uint8_t v = uint8_t((up ? d + 1 : total - 1 - d) * 128 / total);
      if (kOut == 2) out[2 * i] = out[2 * i + 1] = v;
      else out[i] = v;
    }
    put(out);
  }
}

void audioTask(void*) {
  int16_t pcm[kChunk];
  uint8_t out[kChunk * kOut];
  ramp(true);
  if (PD_AUDIO_AMP_EN_PIN >= 0) gpio_set_level(gpio_num_t(PD_AUDIO_AMP_EN_PIN), 1);
  while (g_run.load(std::memory_order_relaxed)) {
    g_render(pcm, kChunk);
    for (int i = 0; i < kChunk; ++i) set(out, i, toDac(pcm[i]));
    put(out);
  }
  if (PD_AUDIO_AMP_EN_PIN >= 0) gpio_set_level(gpio_num_t(PD_AUDIO_AMP_EN_PIN), 0);
  ramp(false);
  // Alle Puffer im Ring auf 0, sonst spielt die DMA bis zum Anhalten alte Blöcke ab
  for (uint8_t& b : out) b = 0;
  for (int i = 0; i < kDesc + 1; ++i) put(out);
  xSemaphoreGive(g_done);
  vTaskDelete(nullptr);
}

void release() {
  if (!g_dac) return;
  dac_continuous_stop_async_writing(g_dac);
  dac_continuous_disable(g_dac);
  dac_continuous_del_channels(g_dac);
  g_dac = nullptr;
}

}  // namespace

namespace pd::esp {
void audioStat(uint32_t& blocks, uint32_t& errors, int& lastErr, int& taskState) {
  blocks = g_blocks.load();
  errors = g_errors.load();
  lastErr = g_lastErr.load();
  taskState = g_task ? int(eTaskGetState(g_task)) : -1;
}
}  // namespace pd::esp

namespace pd::hal::audio {

bool start(uint32_t sampleRate, RenderFn render) {
  if (g_dac) return true;
  if (PD_AUDIO_AMP_EN_PIN >= 0) {
    gpio_reset_pin(gpio_num_t(PD_AUDIO_AMP_EN_PIN));
    gpio_set_direction(gpio_num_t(PD_AUDIO_AMP_EN_PIN), GPIO_MODE_OUTPUT);
    gpio_set_level(gpio_num_t(PD_AUDIO_AMP_EN_PIN), 0);
  }
  dac_continuous_config_t cfg = {};
  cfg.chan_mask = DAC_CHANNEL_MASK_ALL;
  cfg.desc_num = kDesc;
  cfg.buf_size = size_t(kChunk * kOut * 2);  // ESP32: 16-Bit-Slots, der Treiber verdoppelt
  // Abwechselnd ausgegeben teilt sich die Byte-Rate auf beide DACs auf
  cfg.freq_hz = sampleRate * kOut;
  cfg.offset = 0;
  cfg.clk_src = DAC_DIGI_CLK_SRC_DEFAULT;  // PLL_D2; APLL bleibt frei
  cfg.chan_mode = PD_AUDIO_DAC_DIFF ? DAC_CHANNEL_MODE_ALTER : DAC_CHANNEL_MODE_SIMUL;
  if (!g_free) g_free = xQueueCreate(kDesc, sizeof(void*));
  xQueueReset(g_free);
  const dac_event_callbacks_t cbs = {.on_convert_done = onDone, .on_stop = nullptr};
  esp_err_t err = dac_continuous_new_channels(&cfg, &g_dac);
  if (err == ESP_OK) err = dac_continuous_register_event_callback(g_dac, &cbs, nullptr);
  if (err == ESP_OK) err = dac_continuous_enable(g_dac);
  if (err == ESP_OK) err = dac_continuous_start_async_writing(g_dac);
  if (err != ESP_OK) {
    ESP_LOGE(TAG, "DAC nicht verfügbar (%s)", esp_err_to_name(err));
    release();
    return false;
  }
  if (!g_done) g_done = xSemaphoreCreateBinary();
  g_render = render;
  g_rate = sampleRate;
  g_run.store(true);
  // Kern 0 neben WLAN; über pd_link (6), damit Tastendrücke keine Lücke reißen
  if (xTaskCreatePinnedToCore(audioTask, "pd_audio", 3072, nullptr, 7, &g_task, 0) != pdPASS) {
    ESP_LOGE(TAG, "Audio-Task nicht angelegt");
    g_run.store(false);
    release();
    return false;
  }
  ESP_LOGI(TAG, "DAC GPIO25/26, %u Hz, %s, Verstärkung %d", unsigned(sampleRate),
           PD_AUDIO_DAC_DIFF ? "gegenphasig" : "beide gleich", PD_AUDIO_DAC_GAIN);
  return true;
}

void stop() {
  if (!g_dac) return;
  g_run.store(false);
  if (xSemaphoreTake(g_done, pdMS_TO_TICKS(500)) != pdTRUE) {
    ESP_LOGW(TAG, "Audio-Task beendet sich nicht");
    return;  // Kanäle nicht unter dem laufenden Task freigeben
  }
  g_task = nullptr;
  release();
}

}  // namespace pd::hal::audio
