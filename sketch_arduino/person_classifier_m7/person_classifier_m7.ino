#include <Arduino.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <RPC.h>
#include "lib_zant.h"
#include "camera.h"
#include "gc2145.h"

// ================== Config ==================
#define BAUD                 921600
#define THR                  0.60f
#define RGB565_IS_MSB_FIRST  1   // 1: big-endian (MSB-first), 0: little-endian

// ================== Modello (NCHW) ==================
static const uint32_t N=1, C=3, H=96, W=96;     // input RGB channels-first
static const uint32_t CLASSES=2;               // person, no_person
static uint32_t inputShape[4] = {N, C, H, W};   // NCHW

// ================== Buffers ==================
// Input normalizzato 0..1 (float). ~108 KB
alignas(32) static float gInput[N*C*H*W];

// ================== Camera ==================
GC2145  sensor;
Camera  cam(sensor);
FrameBuffer fb;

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

// Comandi tipici NOR esterna (verifica con il tuo chip se servono diversi)
static const uint8_t CMD_RDSR1 = 0x05;
static const uint8_t CMD_RDSR2 = 0x35;
static const uint8_t CMD_WRSR  = 0x01;
static const uint8_t CMD_WREN  = 0x06;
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
  h->Init.FlashSize         = 24; // 2^24 -> 16MB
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
  c.DummyCycles      = 8; // tipico per fast read quad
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
static void myLogger(char* msg) {
  Serial.print("[M7-ZANT] ");
  if (msg) Serial.println(msg);
  else     Serial.println("(null)");
}

// ================== PERSON labels ==================
static const char* PERSON_CLASSES[CLASSES] = {
  "person","not_person"
};

// ================== Helpers colore ==================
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
static inline int clampi(int v, int lo, int hi){
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

// ================== Resize → NCHW ==================
// Output gInput (NCHW): float normalizzato con mean/std Focoos
static void resize_rgb565_to_96x96_rgbNCHW_NEAREST(
    const uint8_t* src, int sw, int sh,
    float* __restrict dst_f)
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

      uint16_t v = RGB565_IS_MSB_FIRST ? load_rgb565_BE(src, si)
                                       : load_rgb565_LE(src, si);
      uint8_t r,g,b; rgb565_to_rgb888_u16(v, r,g,b);

      const int di = y*W + x;
      // Focoos normalization: pixel_mean=[123.675, 116.28, 103.53], pixel_std=[58.395, 57.12, 57.375]
      dstR[di] = ((float)r - 123.675f) / 58.395f;
      dstG[di] = ((float)g - 116.28f) / 57.12f;
      dstB[di] = ((float)b - 103.53f) / 57.375f;
    }
  }
}

// ================== softmax + top1 ==================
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

// ================== Setup ==================
void setup(){
  pinMode(LED_BUILTIN, OUTPUT);
  digitalWrite(LED_BUILTIN, LOW);

  Serial.begin(BAUD);
  while (Serial.available()) Serial.read();

  // Initialize RPC for M7-M4 communication
  RPC.begin();
  Serial.println("[M7] RPC initialized");

  // Logger
  if (setLogFunction) {
    setLogFunction(myLogger);
  }

  // ---- QSPI in Memory-Mapped Mode (XIP) ----
  if (qspi_init_16mb(&hqspi) != HAL_OK) {
    Serial.println("[M7] QSPI init FAILED");
  } else if (enable_quad(&hqspi) != HAL_OK) {
    Serial.println("[M7] QSPI enable QUAD FAILED");
  } else if (qspi_enter_mmap(&hqspi) != HAL_OK) {
    Serial.println("[M7] QSPI MMAP FAILED");
  } else {
    Serial.println("[M7] QSPI MMAP OK @0x90000000");
  }
  attach_weights_io();

  // ---- Camera ----
  cam.begin(CAMERA_R160x120, CAMERA_RGB565, 30);

  Serial.println("[M7] Ready (NCHW 1x3x96x96, Focoos normalized).");
}

// ================== Loop ==================
void loop(){
  if (cam.grabFrame(fb, 3000) != 0){
    Serial.println("[M7] camera timeout");
    delay(5);
    return;
  }
  const uint8_t* buf = fb.getBuffer();

  // Preprocess: NCHW (float normalized)
  resize_rgb565_to_96x96_rgbNCHW_NEAREST(buf, 160, 120, gInput);

  // Inference
  float* out_raw = nullptr;
  unsigned long t0 = micros();
  int rc = predict(gInput, inputShape, 4, &out_raw);   // OUT: [2]
  unsigned long t1 = micros();
  float ms_f = (t1 - t0) / 1000.0f;

  if (rc != 0 || !out_raw) {
    Serial.print("[M7] predict() rc=");
    Serial.println(rc);
    delay(5);
    return;
  }

  float p2[CLASSES];
  softmax_vec(out_raw, (int)CLASSES, p2);

  int cls = 0; float prob = 0.f;
  top1(p2, (int)CLASSES, &cls, &prob);
  if (prob < 0.f) prob = 0.f; if (prob > 1.f) prob = 1.f;

  // LED feedback locale
  digitalWrite(LED_BUILTIN, (prob >= THR) ? HIGH : LOW);

  // Send to M4 via RPC
  RPC.call("onPersonDetected", cls, prob);

  // Log testuale locale
  const char* name = (cls>=0 && cls<(int)CLASSES) ? PERSON_CLASSES[cls] : "unknown";
  Serial.print("[M7] PERSON top1: idx=");
  Serial.print(cls);
  Serial.print(" label=");
  Serial.print(name);
  Serial.print(" prob=");
  Serial.print(prob, 3);
  Serial.print(" time=");
  Serial.print(ms_f, 1);
  Serial.println(" ms → sent to M4");

  // Libera l'output SOLO tramite hook ZANT (evita double-free)
  if (zant_free_result) zant_free_result(out_raw);
  out_raw = nullptr;

  delay(5);
}
