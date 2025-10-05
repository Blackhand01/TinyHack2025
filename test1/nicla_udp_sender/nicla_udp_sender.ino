// Installa prima File → Examples → STM32H747_System → WiFiFirmwareUpdater -> Serial Monitor
// Clicca 2 volte su reset nicla, lampeggia il led verde, poi parte (dopo connessione WiFi)
// Impostare l'ip del server wifi (Comando: ipconfig getifaddr en0)

// nicla_udp_sender.ino
#include <Arduino.h>
#include <WiFi.h>      // Core mbed (Portenta/Nicla/GIGA)
#include <WiFiUdp.h>

// ====== CONFIG ======
const char* WIFI_SSID = "toolbox";
const char* WIFI_PASS = "Toolbox.Torino";

// IP del server nella stessa LAN
IPAddress SERVER_IP(10, 100, 18, 17);
const uint16_t SERVER_PORT = 5005;

const char* CAM_ID  = "nicla-01";
const uint8_t SEND_HZ = 5;                 // 5 pacchetti/sec
// ====================

WiFiUDP udp;
unsigned long lastSend = 0;
const unsigned long sendPeriodMs = 1000UL / SEND_HZ;

void connectWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  Serial.print("[WiFi] Connecting to ");
  Serial.print(WIFI_SSID);
  Serial.println(" ...");

  // Su core mbed basta begin(ssid, pass). Nessun WiFi.mode() qui.
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - t0) < 15000UL) {
    delay(200);
    Serial.print('.');
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("[WiFi] Connected. IP=");
    Serial.println(WiFi.localIP());
    // Se vuoi anche ricevere, apri una porta locale:
    udp.begin(0); // 0 = porta effimera
  } else {
    Serial.println("[WiFi] Connect timeout.");
  }
}

void setup() {
  Serial.begin(115200);
  // attesa breve perché alcune board mbed inizializzano USB serial dopo boot
  delay(300);
  connectWiFi();
}

void loop() {
  // Riprova se cade la connessione
  if (WiFi.status() != WL_CONNECTED) {
    connectWiFi();
    // se ancora non connesso, salta l'invio per questo giro
    if (WiFi.status() != WL_CONNECTED) {
      delay(200);
      return;
    }
  }

  const unsigned long now = millis();
  if (now - lastSend >= sendPeriodMs) {
    lastSend = now;

    // TODO: sostituisci con lettura reale del sensore ToF (VL53L1)
    int   tof_mm = 800 + (now / 10) % 50;              // valore fittizio
    float fps    = 1000.0f / (float)sendPeriodMs;
    double ts    = (double)now / 1000.0;               // epoch relativo (ms -> s)

    // JSON compatto (NDJSON: \n finale opzionale)
    char payload[256];
    int n = snprintf(payload, sizeof(payload),
      "{\"ts\":%.3f,\"cam_id\":\"%s\",\"mode\":\"tof_only\",\"tof_mm\":%d,\"fps\":%.1f}\n",
      ts, CAM_ID, tof_mm, fps);

    if (n > 0) {
      udp.beginPacket(SERVER_IP, SERVER_PORT);
      udp.write((uint8_t*)payload, n);
      int ok = udp.endPacket();  // <-- NEW
      Serial.print("[UDP] sent="); Serial.println(ok); // 1=ok
      Serial.print("[UDP] to "); Serial.print(SERVER_IP);
      Serial.print(":"); Serial.println(SERVER_PORT);
    }


  }
}
