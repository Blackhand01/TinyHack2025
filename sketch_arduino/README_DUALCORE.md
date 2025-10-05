# Dual-Core Integration: Nicla Vision Person Classifier + ToF

## Architecture Overview

### M7 Core (480MHz) - `person_classifier_m7/`
**Responsibilities:**
- Camera GC2145 acquisition @ 160x120 RGB565
- QSPI memory-mapped mode for ZANT model weights @ 0x90000000
- CNN inference: 1×3×96×96 NCHW → [person, no_person]
- RPC communication: sends classification results to M4
- LED_BUILTIN feedback

**Key Features:**
- Focoos normalization: `mean=[123.675, 116.28, 103.53]`, `std=[58.395, 57.12, 57.375]`
- Softmax output with confidence score
- ~10-50ms inference latency

### M4 Core (240MHz) - `proximity_m4/`
**Responsibilities:**
- VL53L1X ToF sensor (Wire1 @ 400kHz)
- WiFi connectivity (toolbox network)
- UDP packet transmission to server
- RPC receiver: receives person classification from M7

**Key Features:**
- Combined payload: person class + confidence + ToF distance
- 5Hz UDP transmission rate
- Stale data detection for M7→M4 communication

---

## Communication Flow

```
M7 (Person Classifier)           M4 (Proximity + Network)
     |                                   |
     | 1. Capture frame                  |
     | 2. CNN inference                  |
     | 3. Softmax → cls, prob            |
     |                                   |
     |---RPC.call("onPersonDetected")--->|
     |    (cls, prob)                    |
     |                                   | 4. Read ToF sensor
     |                                   | 5. Build JSON payload
     |                                   | 6. UDP → Server
     |                                   |
```

### UDP Payload Format (M4 → Server)
```json
{
  "ts": 12345.678,
  "cam_id": "nicla-01",
  "mode": "dual_core",
  "person_cls": 0,
  "person_prob": 0.891,
  "tof_mm": 1234,
  "fps": 5.0
}
```

**Fields:**
- `person_cls`: 0 = person, 1 = not_person
- `person_prob`: confidence [0.0, 1.0]
- `tof_mm`: distance in millimeters

---

## Build & Upload Instructions

### Prerequisites
- Arduino Mbed OS Nicla Boards >= 4.0.0
- RPC library (included in Mbed core)
- ZANT library (person classifier model)
- VL53L1X library
- WiFi configured in `proximity_m4.ino`

### Option 1: Arduino IDE (Recommended for Testing)

**⚠️ Important:** Arduino RPC on STM32H747 requires **manual dual-core setup**. The standard Arduino IDE workflow only supports M7 core by default.

**M7 Core (Primary):**
1. Open `person_classifier_m7/person_classifier_m7.ino`
2. Select: Tools → Board → Arduino Nicla Vision
3. Upload to device

**M4 Core (Secondary):**
⚠️ **Not supported via standard Arduino IDE**

Arduino's `RPC.h` library requires both cores to be built as separate binaries and loaded into different memory regions. This typically requires:
- Custom bootloader or
- STM32CubeIDE project setup or
- OpenAMP/RemoteProc framework

### Option 2: STM32CubeIDE (Full Dual-Core Support)

For true dual-core operation with both sketches running simultaneously:

1. **Export Arduino sketches as STM32CubeIDE projects**
2. **Configure linker scripts** for memory partitioning:
   - M7: DTCM (128KB) + AXI SRAM (512KB)
   - M4: SRAM4 (64KB) + shared SRAM regions
3. **Build both projects** with separate targets
4. **Flash M7 binary** to Flash @ 0x08000000
5. **Flash M4 binary** to Flash @ 0x08100000 (offset)

### Option 3: Shared Memory Alternative (Without RPC)

If Arduino RPC is not available, use **shared SRAM** communication:

```cpp
// Both M7 and M4
__attribute__((section(".sram4")))
volatile struct {
  int cls;
  float prob;
  uint32_t timestamp;
} g_shared_person_data;

// M7 writes
g_shared_person_data.cls = cls;
g_shared_person_data.prob = prob;
g_shared_person_data.timestamp = millis();

// M4 reads
int p_cls = g_shared_person_data.cls;
float p_prob = g_shared_person_data.prob;
```

**Synchronization:** Use STM32H7 hardware semaphore (HSEM) to prevent race conditions.

---

## Testing Single-Core Mode

For initial testing without dual-core setup:

### Test M7 Only (Person Classifier)
1. Upload `person_classifier_m7.ino`
2. Open Serial Monitor @ 921600 baud
3. Expected output:
   ```
   [M7] QSPI MMAP OK @0x90000000
   [M7] Ready (NCHW 1x3x96x96, Focoos normalized).
   [M7] PERSON top1: idx=0 label=person prob=0.891 time=42.5 ms → sent to M4
   ```

### Test M4 Only (Proximity + WiFi)
1. Comment out RPC calls in `proximity_m4.ino`
2. Hardcode test values: `person::cls = 0; person::prob = 0.5f;`
3. Upload and verify UDP packets reach server

---

## Troubleshooting

### RPC Call Fails / No Communication
- **Cause:** Arduino RPC requires both cores to call `RPC.begin()`
- **Solution:** Use shared memory approach or STM32CubeIDE dual-core project

### M4 Reports "M7 data stale"
- **Cause:** M7 inference too slow or RPC not initialized
- **Check:** M7 serial log for inference time and RPC status

### QSPI MMAP FAILED
- **Cause:** ZANT model weights not flashed to QSPI @ 0x90000000
- **Solution:** Flash model weights using `STM32_Programmer_CLI` or custom flash tool

### WiFi Connection Timeout
- **Cause:** Wrong credentials or network unavailable
- **Solution:** Update `cfg::WIFI_SSID` and `cfg::WIFI_PASS` in `proximity_m4.ino`

---

## Performance Metrics

| Metric | M7 (Person Classifier) | M4 (Proximity + UDP) |
|--------|------------------------|----------------------|
| Core Speed | 480 MHz | 240 MHz |
| Main Task | CNN Inference | I2C + WiFi |
| Latency | 10-50ms/frame | 10ms ToF read |
| RAM Usage | ~150KB (input buffer) | ~50KB (WiFi stack) |
| Communication | RPC → M4 | RPC ← M7 |

---

## File Structure

```
sketch_arduino/
├── person_classifier_m7/
│   └── person_classifier_m7.ino   # M7: Camera + CNN + RPC sender
├── proximity_m4/
│   └── proximity_m4.ino           # M4: ToF + WiFi + RPC receiver
├── person_classifier_v2.ino       # Original M7 (single-core)
├── proximity.ino                  # Original M4 (single-core)
└── README_DUALCORE.md             # This file
```

---

## Next Steps

1. **Test M7 standalone**: Verify camera + inference working
2. **Test M4 standalone**: Verify ToF + WiFi working with mock person data
3. **Research dual-core deployment**: Investigate Arduino Mbed RPC limitations
4. **Alternative:** Implement shared memory communication (SRAM4 + HSEM)
5. **Integration test**: Flash both cores and verify UDP payloads contain real person data

---

## References

- [STM32H747 Dual-Core Programming](https://www.st.com/resource/en/application_note/an5361-getting-started-with-projects-based-on-dualcore-stm32h7-microcontrollers-in-stm32cubeide-stmicroelectronics.pdf)
- [Arduino Nicla Vision Documentation](https://docs.arduino.cc/hardware/nicla-vision)
- [OpenAMP for STM32H7](https://wiki.st.com/stm32mpu/wiki/OpenAMP_overview)
- [Focoos Model Quantization](https://docs.focoos.ai/)
