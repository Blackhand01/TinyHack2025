// nicla_proximity_udp.ino
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <Wire.h>
#include <VL53L1X.h>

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
    Serial.print("[WiFi] Connecting to "); Serial.println(cfg::WIFI_SSID);
    WiFi.begin(cfg::WIFI_SSID, cfg::WIFI_PASS);
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
      delay(200); Serial.print('.');
    }
    Serial.println();
    if (WiFi.status() == WL_CONNECTED) {
      Serial.print("[WiFi] IP="); Serial.println(WiFi.localIP());
      udp.begin(0);
    } else {
      Serial.println("[WiFi] Connect timeout");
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

size_t build_json(char* out, size_t cap, double ts, int dist_mm, float fps) {
  return snprintf(out, cap,
    "{\"ts\":%.3f,\"cam_id\":\"%s\",\"mode\":\"tof_only\",\"tof_mm\":%d,\"fps\":%.1f}\n",
    ts, cfg::CAM_ID, dist_mm, fps);
}

void setup() {
  Serial.begin(115200);
  delay(300);
  net::connect();
  if (!sensors::init_tof()) {
    Serial.println("VL53L1X init FAILED"); while (1) delay(1000);
  }
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    net::connect();
    if (WiFi.status() != WL_CONNECTED) { delay(200); return; }
  }

  const unsigned long now = millis();
  if (now - net::lastSendMs >= net::periodMs) {
    net::lastSendMs = now;

    const int tof_mm = sensors::read_tof_mm();
    const float fps = 1000.0f / (float)net::periodMs;
    const double ts = (double)now / 1000.0;

    char payload[160];
    const size_t n = build_json(payload, sizeof(payload), ts, tof_mm, fps);

    int ok = net::send_json(payload, n);
    Serial.print("[UDP] sent="); Serial.print(ok);
    Serial.print(" tof_mm="); Serial.println(tof_mm);
  }
}
