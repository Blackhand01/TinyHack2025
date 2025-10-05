// proximity_m4.ino - M4 Core: ToF sensor + WiFi/UDP + RPC receiver
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Wire.h>
#include <VL53L1X.h>
#include <RPC.h>

namespace cfg {
  constexpr char WIFI_SSID[] = "toolbox";
  constexpr char WIFI_PASS[] = "Toolbox.Torino";
  const IPAddress SERVER_IP(10,100,18,17);
  constexpr uint16_t SERVER_PORT = 5005;
  constexpr char CAM_ID[] = "nicla-01";
  constexpr uint8_t SEND_HZ = 5;
}

namespace net {
  WiFiUDP udp;
  unsigned long lastSendMs = 0;
  const unsigned long periodMs = 1000ul / cfg::SEND_HZ;

  void connect() {
    if (WiFi.status() == WL_CONNECTED) return;
    Serial.print("[M4-WiFi] Connecting to "); Serial.println(cfg::WIFI_SSID);
    WiFi.begin(cfg::WIFI_SSID, cfg::WIFI_PASS);
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
      delay(200); Serial.print('.');
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("[M4-WiFi] IP="); Serial.println(WiFi.localIP());
      udp.begin(0);
    } else {
      Serial.println("[M4-WiFi] Connect timeout");
    }
  }

  int send_json(const char* json, size_t len) {
    udp.beginPacket(cfg::SERVER_IP, cfg::SERVER_PORT);
    udp.write((const uint8_t*)json, len);
    return udp.endPacket();           // 1 = inviato
  }
}

namespace sensors {
  VL53L1X tof;

  bool init_tof() {
    Wire1.begin();
    Wire1.setClock(400000);
    tof.setBus(&Wire1);               // Nicla: usare Wire1
    if (!tof.init()) return false;    // init sensore
    tof.setDistanceMode(VL53L1X::Long);
    tof.setMeasurementTimingBudget(10000);
    tof.startContinuous(10);
    return true;
  }

  int read_tof_mm() {
    return (int)tof.read();           // mm
  }
}

// ================== Shared Data from M7 (RPC) ==================
namespace person {
  volatile int cls = -1;
  volatile float prob = 0.0f;
  volatile unsigned long lastUpdateMs = 0;

  void onPersonDetected(int classification, float confidence) {
    cls = classification;
    prob = confidence;
    lastUpdateMs = millis();
  }
}

// ================== JSON Builder ==================
size_t build_json(char* out, size_t cap, double ts, int person_cls, float person_prob,
                  int dist_mm, float fps) {
  return snprintf(out, cap,
    "{\"ts\":%.3f,\"cam_id\":\"%s\",\"mode\":\"dual_core\","
    "\"person_cls\":%d,\"person_prob\":%.3f,\"tof_mm\":%d,\"fps\":%.1f}\n",
    ts, cfg::CAM_ID, person_cls, person_prob, dist_mm, fps);
}

void setup() {
  Serial.begin(115200);
  delay(300);

  // Initialize RPC for M7-M4 communication
  RPC.begin();
  RPC.bind("onPersonDetected", person::onPersonDetected);
  Serial.println("[M4] RPC initialized, waiting for M7 data...");

  // Connect WiFi
  net::connect();

  // Initialize ToF sensor
  if (!sensors::init_tof()) {
    Serial.println("[M4] VL53L1X init FAILED");
    while (1) delay(1000);
  }
  Serial.println("[M4] ToF sensor ready");
}

void loop() {
  // Ensure WiFi connected
  if (WiFi.status() != WL_CONNECTED) {
    net::connect();
    if (WiFi.status() != WL_CONNECTED) {
      delay(200);
      return;
    }
  }

  const unsigned long now = millis();
  if (now - net::lastSendMs >= net::periodMs) {
    net::lastSendMs = now;

    // Read ToF sensor
    const int tof_mm = sensors::read_tof_mm();
    const float fps = 1000.0f / (float)net::periodMs;
    const double ts = (double)now / 1000.0;

    // Get person data from M7 (via RPC)
    int p_cls = person::cls;
    float p_prob = person::prob;

    // Build and send JSON payload
    char payload[200];
    const size_t n = build_json(payload, sizeof(payload), ts, p_cls, p_prob, tof_mm, fps);

    int ok = net::send_json(payload, n);

    Serial.print("[M4-UDP] sent="); Serial.print(ok);
    Serial.print(" person_cls="); Serial.print(p_cls);
    Serial.print(" person_prob="); Serial.print(p_prob, 3);
    Serial.print(" tof_mm="); Serial.print(tof_mm);

    // Check if M7 data is stale
    if (now - person::lastUpdateMs > 1000) {
      Serial.print(" [WARNING: M7 data stale]");
    }
    Serial.println();
  }
}
