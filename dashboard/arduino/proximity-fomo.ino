// nicla_people_counter_tof_fomo_udp.ino (ToF + FOMO ZANT on-device)
//
// - ToF fa da tripwire (ENTER 500 mm, EXIT 800 mm)
// - In CANDIDATE avvia UNA inferenza ZANT on-device (camera GC2145 -> 96x96 NCHW float)
// - Se "person" con conf >= FOMO_CONF_TH -> ACTIVE e count++
// - Telemetria/eventi via UDP invariati
//
// Board: Arduino Nicla Vision (Arduino Mbed OS Nicla Boards)

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Wire.h>
#include <VL53L1X.h>
#include <ctype.h>   // per isspace se dovesse servire

#if defined(ARDUINO_ARCH_MBED)
  #include <mbed.h>
  #include <rtos.h>
  using rtos::Thread;
  using rtos::Mutex;
#else
  #warning "Questo sketch usa RTOS (Mbed). Su core non-Mbed disabilita il threading."
#endif

// ======== ZANT + Camera (come nel tuo script modello) ========
#include "lib_zant.h"
#include "camera.h"
#include "gc2145.h"

// ============================== CONFIG =======================================
namespace cfg {
  constexpr char WIFI_SSID[]   = "toolbox";
  constexpr char WIFI_PASS[]   = "Toolbox.Torino";
  const IPAddress SERVER_IP(10,100,18,17);
  constexpr uint16_t SERVER_PORT = 5005;   // telemetria/eventi
  constexpr uint16_t LOCAL_PORT  = 5006;   // libero per comandi futuri
  constexpr char CAM_ID[]        = "nicla-01";

  constexpr uint8_t  TICK_HZ      = 10;
  constexpr uint8_t  TELEMETRY_HZ = 5;

  enum class ConfirmMode : uint8_t { None=0, OnDeviceFOMO=1 };
  constexpr ConfirmMode CONFIRM_MODE = ConfirmMode::OnDeviceFOMO; // <— ora usiamo ZANT on-device

  // 🔧 Soglie ricalibrate
  constexpr int      ENTER_TH_MM      = 500;   // entra sotto ~50 cm
  constexpr int      EXIT_TH_MM       = 800;   // esce sopra ~80 cm (isteresi ampia)
  constexpr uint32_t ENTER_HOLD_MS    = 200;
  constexpr uint32_t EXIT_HOLD_MS     = 500;
  constexpr uint32_t MISSING_TIMEOUT  = 1800;

  constexpr float    EMA_ALPHA        = 0.45f;

  // FOMO/ZANT
  constexpr uint16_t FOMO_IMG_W      = 96;
  constexpr uint16_t FOMO_IMG_H      = 96;
  constexpr uint32_t FOMO_TIMEOUT_MS = 25000;
  constexpr float    FOMO_CONF_TH    = 0.70f;    // soglia persona

  // Opzione log/stream (come nel tuo script)
  constexpr bool     STREAM_TO_PC     = false;   // true: stream FRME raw (disabilitati i log locali)
}

// ============================== HW: ToF ======================================
namespace hw {
  VL53L1X tof;

  bool begin_tof() {
    Wire1.begin();
    Wire1.setClock(400000);
    tof.setBus(&Wire1);
    if (!tof.init()) return false;
    tof.setDistanceMode(VL53L1X::Long);
    tof.setMeasurementTimingBudget(10000);
    tof.startContinuous(10);
    return true;
  }
  inline int read_tof_mm() { return (int)tof.read(); }
}

// ============================== NET: UDP =====================================
namespace net {
  WiFiUDP udp;
  unsigned long lastTickMs      = 0;
  unsigned long lastTelemetryMs = 0;
  const unsigned long tickPeriodMs      = 1000ul / cfg::TICK_HZ;
  const unsigned long telemetryPeriodMs = 1000ul / cfg::TELEMETRY_HZ;

  void connect_wifi() {
    if (WiFi.status() == WL_CONNECTED) return;
    Serial.print("[WiFi] Connecting to "); Serial.println(cfg::WIFI_SSID);
    WiFi.begin(cfg::WIFI_SSID, cfg::WIFI_PASS);
    const unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
      delay(200); Serial.print('.');
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("[WiFi] IP="); Serial.println(WiFi.localIP());
      udp.begin(cfg::LOCAL_PORT);
      Serial.print("[UDP] listening on "); Serial.println(cfg::LOCAL_PORT);
    } else {
      Serial.println("[WiFi] Connect timeout");
    }
  }
  int send_raw(const char* json, size_t len) {
    udp.beginPacket(cfg::SERVER_IP, cfg::SERVER_PORT);
    udp.write((const uint8_t*)json, len);
    return udp.endPacket();
  }
}

// ============================ VISION: ZANT on-device ==========================
//
// Integra il tuo script ZANT: GC2145 -> 96x96 NCHW -> predict() -> softmax -> top1.
// Esegue UNA inferenza per evento ToF (CANDIDATE) in thread separato (RTOS).

namespace vision {

// --- Config del modello (come nel tuo script) ---
static const uint32_t N=1, C=3, H=96, W=96;   // input RGB (channels-first)
static const uint32_t CLASSES=2;              // "person", "not_person"
static uint32_t inputShape[4] = {N, C, H, W}; // NCHW

// --- Buffer input + (opz.) gray preview ---
alignas(32) static float   gInput[N*C*H*W];   // ~108 KB
static       uint8_t gGray8[W*H];

// --- Camera ---
static GC2145  sensor;
static Camera  cam(sensor);
static FrameBuffer fb;

// --- Stato modello/worker ---
struct Result { bool ok=false; float conf=0.f; };
static bool s_model_ready = false;
static volatile bool s_job_running = false;
static volatile bool s_job_done    = false;
static Result s_last;

#if defined(ARDUINO_ARCH_MBED)
  // stack più ampio: inferenza può usare parecchio stack
  Thread s_worker(osPriorityNormal, 16 * 1024);
#endif

// ================== ZANT hooks (deboli) ==================
extern "C" void setLogFunction(void (*logger)(char*)) __attribute__((weak));
extern "C" void zant_free_result(float*) __attribute__((weak));
extern "C" void zant_init_weights_io(void) __attribute__((weak));
extern "C" void zant_set_weights_base_address(const uint8_t*) __attribute__((weak));
extern "C" void zant_register_weight_callback(int (*cb)(size_t,uint8_t*,size_t)) __attribute__((weak));
extern "C" __attribute__((used)) const uint8_t* flash_weights_base=(const uint8_t*)0x90000000u;

// ================== QSPI / HAL (STM32H747) ==================
extern "C" {
  #ifndef STM32H747xx
  #define STM32H747xx
  #endif
  #ifndef HAL_QSPI_MODULE_ENABLED
  #define HAL_QSPI_MODULE_ENABLED
  #endif
  #include "stm32h7xx_hal.h"
  #include "stm32h7xx_hal_qspi.h"
}
static QSPI_HandleTypeDef hqspi;

static const uint8_t CMD_RDSR1   = 0x05;
static const uint8_t CMD_RDSR2   = 0x35;
static const uint8_t CMD_WRSR    = 0x01;
static const uint8_t CMD_WREN    = 0x06;
static const uint8_t CMD_READ_QO = 0x6B;   // Quad Output Fast Read

extern "C" void HAL_QSPI_MspInit(QSPI_HandleTypeDef* h) {
  if (h->Instance != QUADSPI) return;
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_GPIOD_CLK_ENABLE();
  __HAL_RCC_GPIOG_CLK_ENABLE();
  __HAL_RCC_QSPI_CLK_ENABLE();

  GPIO_InitTypeDef G = {0};
  // PB2: CLK
  G.Pin = GPIO_PIN_2; G.Mode = GPIO_MODE_AF_PP; G.Pull = GPIO_NOPULL;
  G.Speed = GPIO_SPEED_FREQ_VERY_HIGH; G.Alternate = GPIO_AF9_QUADSPI;
  HAL_GPIO_Init(GPIOB, &G);
  // PG6: nCS
  G.Pin = GPIO_PIN_6; G.Alternate = GPIO_AF10_QUADSPI;
  HAL_GPIO_Init(GPIOG, &G);
  // PD11..PD14: IO0..IO3
  G.Pin = GPIO_PIN_11 | GPIO_PIN_12 | GPIO_PIN_13 | GPIO_PIN_14;
  G.Alternate = GPIO_AF9_QUADSPI;
  HAL_GPIO_Init(GPIOD, &G);
}

static HAL_StatusTypeDef rd_sr(QSPI_HandleTypeDef* h, uint8_t cmd, uint8_t* v){
  QSPI_CommandTypeDef c = {0};
  c.InstructionMode = QSPI_INSTRUCTION_1_LINE;
  c.Instruction     = cmd;
  c.AddressMode     = QSPI_ADDRESS_NONE;
  c.DataMode        = QSPI_DATA_1_LINE;
  c.NbData          = 1;
  if (HAL_QSPI_Command(h, &c, HAL_MAX_DELAY) != HAL_OK) return HAL_ERROR;
  return HAL_QSPI_Receive(h, v, HAL_MAX_DELAY);
}
static HAL_StatusTypeDef wren(QSPI_HandleTypeDef* h){
  QSPI_CommandTypeDef c = {0};
  c.InstructionMode = QSPI_INSTRUCTION_1_LINE;
  c.Instruction     = CMD_WREN;
  c.AddressMode     = QSPI_ADDRESS_NONE;
  c.DataMode        = QSPI_DATA_NONE;
  return HAL_QSPI_Command(h, &c, HAL_MAX_DELAY);
}
static HAL_StatusTypeDef wait_wip_clear(QSPI_HandleTypeDef* h, uint32_t to_ms){
  uint32_t t0 = millis();
  for(;;){
    uint8_t sr1 = 0;
    if (rd_sr(h, CMD_RDSR1, &sr1) != HAL_OK) return HAL_ERROR;
    if ((sr1 & 0x01) == 0) return HAL_OK;    // WIP=0
    if ((millis() - t0) > to_ms) return HAL_TIMEOUT;
    delay(1);
  }
}
static HAL_StatusTypeDef enable_quad(QSPI_HandleTypeDef* h){
  uint8_t sr1=0, sr2=0;
  if (rd_sr(h, CMD_RDSR1, &sr1) != HAL_OK) return HAL_ERROR;
  if (rd_sr(h, CMD_RDSR2, &sr2) != HAL_OK) return HAL_ERROR;
  if (sr2 & 0x02) return HAL_OK; // QE già attivo
  if (wren(h) != HAL_OK) return HAL_ERROR;
  QSPI_CommandTypeDef c = {0};
  c.InstructionMode = QSPI_INSTRUCTION_1_LINE;
  c.Instruction     = CMD_WRSR;
  c.AddressMode     = QSPI_ADDRESS_NONE;
  c.DataMode        = QSPI_DATA_1_LINE;
  c.NbData          = 2;
  uint8_t buf[2] = { sr1, (uint8_t)(sr2 | 0x02) };
  if (HAL_QSPI_Command(h, &c, HAL_MAX_DELAY) != HAL_OK) return HAL_ERROR;
  if (HAL_QSPI_Transmit(h, buf, HAL_MAX_DELAY) != HAL_OK) return HAL_ERROR;
  if (wait_wip_clear(h, 500) != HAL_OK) return HAL_ERROR;
  if (rd_sr(h, CMD_RDSR2, &sr2) != HAL_OK) return HAL_ERROR;
  return (sr2 & 0x02) ? HAL_OK : HAL_ERROR;
}
static HAL_StatusTypeDef qspi_init_16mb(QSPI_HandleTypeDef* h){
  h->Instance               = QUADSPI;
  h->Init.ClockPrescaler    = 7;  // f_qspi = f_ahb/(Presc+1)
  h->Init.FifoThreshold     = 4;
  h->Init.SampleShifting    = QSPI_SAMPLE_SHIFTING_NONE;
  h->Init.FlashSize         = 24; // 16MB
  h->Init.ChipSelectHighTime= QSPI_CS_HIGH_TIME_2_CYCLE;
  h->Init.ClockMode         = QSPI_CLOCK_MODE_0;
  h->Init.FlashID           = QSPI_FLASH_ID_1;
  h->Init.DualFlash         = QSPI_DUALFLASH_DISABLE;
  return HAL_QSPI_Init(h);
}
static HAL_StatusTypeDef qspi_enter_mmap(QSPI_HandleTypeDef* h){
  QSPI_CommandTypeDef c = {0};
  c.InstructionMode  = QSPI_INSTRUCTION_1_LINE;
  c.Instruction      = CMD_READ_QO;
  c.AddressMode      = QSPI_ADDRESS_1_LINE;
  c.AddressSize      = QSPI_ADDRESS_24_BITS;
  c.Address          = 0x000000;
  c.AlternateByteMode= QSPI_ALTERNATE_BYTES_NONE;
  c.DataMode         = QSPI_DATA_4_LINES;
  c.DummyCycles      = 8;
  QSPI_MemoryMappedTypeDef mm = {0};
  mm.TimeOutActivation = QSPI_TIMEOUT_COUNTER_DISABLE;
  mm.TimeOutPeriod     = 0;
  return HAL_QSPI_MemoryMapped(h, &c, &mm);
}
static int qspi_xip_read(size_t off, uint8_t* buf, size_t sz) {
  if (!buf || !flash_weights_base) return -1;
  memcpy(buf, flash_weights_base + off, sz);
  return 0;
}
static void attach_weights_io() {
  if (zant_init_weights_io) zant_init_weights_io();
  if (zant_set_weights_base_address)      zant_set_weights_base_address(flash_weights_base);
  else if (zant_register_weight_callback) zant_register_weight_callback(qspi_xip_read);
}

// ================== Logger ==================
static inline bool streaming() { return cfg::STREAM_TO_PC; }
static void myLogger(char* msg) {
  if (streaming()) return;
  Serial.print("[ZANT] ");
  if (msg) Serial.println(msg); else Serial.println("(null)");
}
static void mySilentLogger(char*) { /* no-op */ }

// ================== Helpers colore/resize ==================
static inline uint16_t load_rgb565_BE(const uint8_t* S2, int idx) {
  return (uint16_t)((S2[2*idx] << 8) | S2[2*idx + 1]);
}
static inline uint16_t load_rgb565_LE(const uint8_t* S2, int idx) {
  return (uint16_t)((S2[2*idx + 1] << 8) | S2[2*idx]);
}
static inline void rgb565_to_rgb888_u16(uint16_t v, uint8_t &R, uint8_t &G, uint8_t &B){
  uint8_t r5=(v>>11)&0x1F, g6=(v>>5)&0x3F, b5=v&0x1F;
  R=(uint8_t)((r5<<3)|(r5>>2));
  G=(uint8_t)((g6<<2)|(g6>>4));
  B=(uint8_t)((b5<<3)|(b5>>2));
}
static inline uint8_t clamp_u8(float x){
  if (x <= 0.f)   return 0;
  if (x >= 255.f) return 255;
  return (uint8_t)lrintf(x);
}
static inline int clampi(int v, int lo, int hi){
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}
static void resize_rgb565_to_96x96_rgbNCHW_and_gray_NEAREST(
    const uint8_t* src, int sw, int sh,
    float* __restrict dst_f, uint8_t* __restrict dst_gray)
{
  const float sx = (float)sw / (float)W;
  const float sy = (float)sh / (float)H;
  const int plane = (int)(H*W);
  float* __restrict dstR = dst_f + 0*plane;
  float* __restrict dstG = dst_f + 1*plane;
  float* __restrict dstB = dst_f + 2*plane;

  for (int y = 0; y < (int)H; ++y) {
    int ys = clampi((int)floorf((y + 0.5f) * sy), 0, sh - 1);
    for (int x = 0; x < (int)W; ++x) {
      int xs = clampi((int)floorf((x + 0.5f) * sx), 0, sw - 1);
      int si = ys * sw + xs;
      // Nicla GC2145 default: RGB565 big-endian
      uint16_t v = load_rgb565_BE(src, si);
      uint8_t r,g,b; rgb565_to_rgb888_u16(v, r,g,b);
      const int di = y*W + x;
      // normalizzazione (come nel tuo script)
      dstR[di] = ((float)r  - 123.675f) / 58.395f;
      dstG[di] = ((float)g - 116.28f)  / 57.12f;
      dstB[di] = ((float)b - 103.53f)  / 57.375f;
      // gray per eventuale preview
      dst_gray[di] = clamp_u8(0.299f*r + 0.587f*g + 0.114f*b);
    }
  }
}

// ================== Math utils ==================
static void softmax_vec(const float* in, int n, float* out){
  float m = -INFINITY;
  for (int i=0;i<n;++i) if (isfinite(in[i]) && in[i]>m) m=in[i];
  float s = 0.f;
  for (int i=0;i<n;++i){
    float z = isfinite(in[i]) ? (in[i]-m) : -50.f;
    float e = expf(z);
    out[i] = e; s += e;
  }
  if (s <= 0.f) {
    float u = 1.0f / (float)n;
    for (int i=0;i<n;++i) out[i] = u;
  } else {
    float inv = 1.0f / s;
    for (int i=0;i<n;++i) out[i] *= inv;
  }
}
static inline void top1(const float* p,int n,int* idx,float* val){
  int k=0; float b=-1.f;
  for (int i=0;i<n;++i){ if (p[i]>b){ b=p[i]; k=i; } }
  *idx=k; *val=b;
}

// ================== Worker di inferenza ==================
static void worker_job() {
  s_job_running = true;
  s_job_done    = false;

  Result r{};
  float* out_raw = nullptr;

  // 1) Frame dalla camera
  if (cam.grabFrame(fb, 3000) != 0){
    if (!streaming()) Serial.println("[ZANT] camera timeout");
    s_job_running = false; s_job_done = true; s_last = r; return;
  }
  const uint8_t* buf = fb.getBuffer();

  // 2) Preprocess a 96x96 NCHW + gray
  resize_rgb565_to_96x96_rgbNCHW_and_gray_NEAREST(buf, 160, 120, gInput, gGray8);

  // 3) Inferenza
  unsigned long t0 = micros();
  int rc = predict(gInput, inputShape, 4, &out_raw);   // OUT: logits[CLASSES]
  unsigned long t1 = micros();
  float ms_f = (t1 - t0) / 1000.0f;

  if (rc != 0 || !out_raw) {
    if (!streaming()) { Serial.print("[ZANT] predict() rc="); Serial.println(rc); }
    s_job_running = false; s_job_done = true; s_last = r;
    return;
  }

  // 4) Softmax + top1
  float probs[CLASSES];
  softmax_vec(out_raw, (int)CLASSES, probs);
  int cls = 0; float prob = 0.f;
  top1(probs, (int)CLASSES, &cls, &prob);

  if (!streaming()) {
    Serial.print("[ZANT] PERSON top1: idx="); Serial.print(cls);
    Serial.print(" label="); Serial.print((cls==0) ? "person" : "not_person");
    Serial.print(" prob="); Serial.print(prob, 3);
    Serial.print(" time="); Serial.print(ms_f, 1); Serial.println(" ms");
  }

  if (zant_free_result) zant_free_result(out_raw);
  out_raw = nullptr;

  r.conf = prob;
  r.ok   = (cls == 0) && (prob >= cfg::FOMO_CONF_TH);

  s_last = r;
  s_job_done = true;
  s_job_running = false;
}

// ================== API Vision usata dall’app ==================
bool begin() {
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);

  Serial.println("[FOMO] init QSPI + ZANT + Camera...");
  // Logger ZANT
  if (setLogFunction) {
    if (streaming()) setLogFunction(mySilentLogger);
    else             setLogFunction(myLogger);
  }
  // QSPI XIP per pesi
  if (qspi_init_16mb(&hqspi) != HAL_OK)        { Serial.println("[ZANT] QSPI init FAILED"); return (s_model_ready=false); }
  if (enable_quad(&hqspi) != HAL_OK)           { Serial.println("[ZANT] QSPI enable QUAD FAILED"); return (s_model_ready=false); }
  if (qspi_enter_mmap(&hqspi) != HAL_OK)       { Serial.println("[ZANT] QSPI MMAP FAILED"); return (s_model_ready=false); }
  attach_weights_io();
  Serial.println("[ZANT] QSPI MMAP OK @0x90000000");

  // Camera
  cam.begin(CAMERA_R160x120, CAMERA_RGB565, 30);
  Serial.println("[FOMO] Camera OK");
  s_model_ready = true;
  return true;
}
bool is_ready() { return s_model_ready; }
bool is_busy()  { return s_job_running; }

bool start_async_once() {
  if (!s_model_ready || s_job_running) return false;
#if defined(ARDUINO_ARCH_MBED)
  osStatus st = s_worker.start(mbed::callback(worker_job));
  if (st != osOK) { Serial.println("[FOMO] Thread start failed."); return false; }
  return true;
#else
  worker_job(); return true; // fallback bloccante (sconsigliato)
#endif
}

bool poll_result(Result* out) {
  if (!s_job_done) return false;
  if (out) *out = s_last;
  s_job_done = false;
  return true;
}

} // namespace vision

// =============================== APP (FSM) ===================================
namespace app {
  enum class State : uint8_t { IDLE=0, CANDIDATE=1, ACTIVE=2 };

  static State  sm = State::IDLE;
  static uint32_t t_enter = 0;
  static uint32_t t_lastSeen = 0;
  static uint32_t t_sessionStart = 0;
  static uint32_t t_candidateStart = 0;

  static uint32_t seq = 0;
  static uint32_t people_count = 0;
  static float    d_f = 0;

  void send_event(const char* ev, int tof_mm, uint32_t dwell_ms = 0, float fomo_conf = -1.f) {
    char buf[352];
    const double ts = millis() / 1000.0;
    size_t off = 0;

    off += snprintf(buf + off, sizeof(buf) - off,
      "{\"ts\":%.3f,\"seq\":%lu,\"cam_id\":\"%s\",\"event\":\"%s\",\"tof_mm\":%d",
      ts, (unsigned long)++seq, cfg::CAM_ID, ev, tof_mm);

    if (dwell_ms > 0) off += snprintf(buf + off, sizeof(buf) - off, ",\"dwell_ms\":%lu", (unsigned long)dwell_ms);
    if (fomo_conf >= 0.f) off += snprintf(buf + off, sizeof(buf) - off, ",\"fomo_conf\":%.3f", fomo_conf);
    off += snprintf(buf + off, sizeof(buf) - off, "}\n");

    net::send_raw(buf, off);
    Serial.print("[EVT] "); Serial.write(buf, off);
  }

  void send_telemetry(int tof_mm) {
    char buf[320];
    const double ts = millis() / 1000.0;
    const char* mode_str = (cfg::CONFIRM_MODE == cfg::ConfirmMode::None) ? "tof_only" : "tof+fomo";
    const bool fomo_ready = (cfg::CONFIRM_MODE != cfg::ConfirmMode::None) && vision::is_ready();
    const bool fomo_busy  = (cfg::CONFIRM_MODE != cfg::ConfirmMode::None) && vision::is_busy();

    const size_t n = snprintf(buf, sizeof(buf),
      "{\"ts\":%.3f,\"seq\":%lu,\"cam_id\":\"%s\",\"mode\":\"%s\",\"state\":%u,"
      "\"count\":%lu,\"tof_mm\":%d,\"fps\":%.1f,\"fomo_ready\":%s,\"fomo_busy\":%s}\n",
      ts, (unsigned long)++seq, cfg::CAM_ID, mode_str, (unsigned)sm,
      (unsigned long)people_count, tof_mm, (double)cfg::TELEMETRY_HZ,
      fomo_ready ? "true" : "false",
      fomo_busy  ? "true" : "false"
    );
    net::send_raw(buf, n);
    Serial.print("[HB ] "); Serial.write(buf, n);
  }

  void tick_logic() {
    const unsigned long now = millis();

    // ToF + filtro
    const int d = hw::read_tof_mm();
    if (d_f <= 0) d_f = (float)d;
    d_f = (1.0f - cfg::EMA_ALPHA) * d_f + cfg::EMA_ALPHA * (float)d;

    switch (sm) {
      case State::IDLE: {
        if (d_f > 0 && d_f < cfg::ENTER_TH_MM) {
          if (t_enter == 0) t_enter = now;
          if (now - t_enter >= cfg::ENTER_HOLD_MS) {
            t_lastSeen = now;
            t_enter = 0;
            send_event("prox_enter", (int)d_f);

            if (cfg::CONFIRM_MODE == cfg::ConfirmMode::OnDeviceFOMO) {
              sm = State::CANDIDATE;
              t_candidateStart = now;
              (void)vision::start_async_once(); // avvia UNA inferenza
            } else {
              sm = State::ACTIVE; t_sessionStart = now;
              send_event("auto_confirmed", (int)d_f);
              people_count++; // ToF-only
            }
          }
        } else {
          t_enter = 0;
        }
      } break;

      case State::CANDIDATE: {
        if (d_f > 0 && d_f < cfg::ENTER_TH_MM) t_lastSeen = now;

        vision::Result r{};
        if (vision::poll_result(&r)) {
          if (r.ok && r.conf >= cfg::FOMO_CONF_TH) {
            sm = State::ACTIVE; t_sessionStart = now;
            send_event("fomo_confirmed", (int)d_f, 0, r.conf);
            people_count++; // conteggio all’avvio sessione
          } else {
            send_event("fomo_rejected", (int)d_f, 0, r.conf);
            sm = State::IDLE;
          }
        }

        if (now - t_candidateStart > cfg::FOMO_TIMEOUT_MS ||
            (now - t_lastSeen > cfg::MISSING_TIMEOUT)) {
          sm = State::IDLE;
        }
      } break;

      case State::ACTIVE: {
        static uint32_t t_exitStart = 0;
        if (d_f > cfg::EXIT_TH_MM || d_f <= 0) {
          if (t_exitStart == 0) t_exitStart = now;
          if (now - t_exitStart >= cfg::EXIT_HOLD_MS) {
            const uint32_t dwell = now - t_sessionStart;
            send_event("visit_end", (int)d_f, dwell);
            sm = State::IDLE;
            t_exitStart = 0;
          }
        } else {
          t_exitStart = 0;
          t_lastSeen = now;
        }
        if (now - t_lastSeen > cfg::MISSING_TIMEOUT) {
          const uint32_t dwell = now - t_sessionStart;
          send_event("visit_end", (int)d_f, dwell);
          sm = State::IDLE;
        }
      } break;
    }
  }
}

// ============================== ARDUINO ======================================
void setup() {
  Serial.begin(115200);
  delay(300);
  net::connect_wifi();

  if (!hw::begin_tof()) {
    Serial.println("[TOF] VL53L1X init FAILED");
    while (1) delay(1000);
  }
  (void)vision::begin(); // inizializza ZANT + camera + QSPI
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    net::connect_wifi();
    if (WiFi.status() != WL_CONNECTED) { delay(100); return; }
  }

  const unsigned long now = millis();

  if (now - net::lastTickMs >= net::tickPeriodMs) {
    net::lastTickMs = now;
    app::tick_logic();
  }

  if (now - net::lastTelemetryMs >= net::telemetryPeriodMs) {
    net::lastTelemetryMs = now;
    app::send_telemetry((int)app::d_f);
  }

  delay(1);
}
