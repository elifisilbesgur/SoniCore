// SoniCore - 08: MQTT ile veri gönderimi (ara kontrol sürümü)
//
// - Wi-Fi'ye bağlanır, herkese açık HiveMQ broker'ına (broker.hivemq.com:1883) MQTT ile bağlanır.
// - Her 1 sn: <önek>/cihaz1/durum  -> {"ses":..,"odada":..,"rssi":..,"sure":..}
// - Yüksek ses: <önek>/cihaz1/olay  -> {"tur":"yuksek_ses","seviye":..,"odada":..}
// - Bağlantı durumu: <önek>/cihaz1/cevrimici -> "1" / "0" (son vasiyet, retained)
// - PIR kesme ile okunur; kişi odadaysa yüksek seste titreşim + LED uyarısı verir.
//
// Gerekli kütüphane: PubSubClient (Nick O'Leary)
// secrets.h içinde WIFI_SSID ve WIFI_PASSWORD tanımlı olmalı (secrets.example.h'ye bakın).

#include <WiFi.h>
#include <PubSubClient.h>
#include <ESP_I2S.h>
#include "secrets.h"

// ---- MQTT ----
#define MQTT_HOST "broker.hivemq.com"
#define MQTT_PORT 1883
// "x7k2" yerine kendinize özel rastgele bir ek yazın (panelde de aynısını kullanın)
const char* KONU_DURUM     = "sonicore-x7k2/cihaz1/durum";
const char* KONU_OLAY      = "sonicore-x7k2/cihaz1/olay";
const char* KONU_CEVRIMICI = "sonicore-x7k2/cihaz1/cevrimici";

// ---- Pinler ----
const int R = 16, G = 17, B = 18;
const int MOTOR_PIN = 15;
const int PIR_PIN = 7;
const int I2S_SCK = 4, I2S_WS = 5, I2S_SD = 6;

// ---- Ayarlar ----
const int YUKSEK_SES = 1500;
const unsigned long ODADA_SURESI = 30000;

WiFiClient net;
PubSubClient mqtt(net);
I2SClass i2s;

volatile unsigned long sonHareket = 0;
unsigned long sonDurumZamani = 0, sonOlayZamani = 0;
int maxSeviye = 0;

void IRAM_ATTR pirKesmesi() { sonHareket = millis(); }

void renk(int r, int g, int b) {
  analogWrite(R, r); analogWrite(G, g); analogWrite(B, b);
}

bool kisiOdada() {
  return sonHareket != 0 && millis() - sonHareket < ODADA_SURESI;
}

void uyar() {
  for (int i = 0; i < 3; i++) {
    renk(255, 0, 0); digitalWrite(MOTOR_PIN, HIGH); delay(300);
    renk(0, 0, 0);   digitalWrite(MOTOR_PIN, LOW);  delay(200);
  }
}

void wifiBaglan() {
  Serial.printf("Wi-Fi: %s ", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.printf(" BAGLANDI (%s)\n", WiFi.localIP().toString().c_str());
}

void mqttBaglan() {
  while (!mqtt.connected()) {
    if (WiFi.status() != WL_CONNECTED) wifiBaglan();
    Serial.print("MQTT baglaniliyor... ");
    String id = "sonicore-" + String((uint32_t)ESP.getEfuseMac(), HEX);
    if (mqtt.connect(id.c_str(), NULL, NULL, KONU_CEVRIMICI, 1, true, "0")) {
      Serial.println("BAGLANDI");
      mqtt.publish(KONU_CEVRIMICI, "1", true);
    } else {
      Serial.printf("hata kodu %d, 3 sn sonra tekrar\n", mqtt.state());
      delay(3000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  pinMode(MOTOR_PIN, OUTPUT);
  pinMode(PIR_PIN, INPUT_PULLDOWN);
  renk(255, 180, 0);

  i2s.setPins(I2S_SCK, I2S_WS, -1, I2S_SD);
  if (!i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_32BIT,
                 I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) {
    Serial.println("I2S baslatilamadi!");
    while (1) delay(1000);
  }

  wifiBaglan();
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqttBaglan();

  Serial.println("PIR isiniyor (60 sn)...");
  for (int i = 0; i < 600; i++) { mqtt.loop(); delay(100); }
  attachInterrupt(digitalPinToInterrupt(PIR_PIN), pirKesmesi, RISING);
  Serial.println("SoniCore HAZIR!");
}

void loop() {
  if (!mqtt.connected()) mqttBaglan();
  mqtt.loop();

  int32_t buf[256];
  size_t n = i2s.readBytes((char*)buf, sizeof(buf)) / 4;
  if (n == 0) return;
  long long toplam = 0;
  for (size_t i = 0; i < n; i++) toplam += abs(buf[i] >> 14);
  int seviye = toplam / n;
  if (seviye > maxSeviye) maxSeviye = seviye;

  bool odada = kisiOdada();

  if (seviye > YUKSEK_SES && millis() - sonOlayZamani > 2000) {
    sonOlayZamani = millis();
    char json[128];
    snprintf(json, sizeof(json),
             "{\"tur\":\"yuksek_ses\",\"seviye\":%d,\"odada\":%s}",
             seviye, odada ? "true" : "false");
    mqtt.publish(KONU_OLAY, json);
    Serial.printf("OLAY gonderildi: %s\n", json);
    if (odada) uyar();
  }

  if (millis() - sonDurumZamani > 1000) {
    sonDurumZamani = millis();
    char json[128];
    snprintf(json, sizeof(json),
             "{\"ses\":%d,\"odada\":%s,\"rssi\":%d,\"sure\":%lu}",
             maxSeviye, odada ? "true" : "false", WiFi.RSSI(), millis() / 1000);
    mqtt.publish(KONU_DURUM, json);
    Serial.println(json);
    maxSeviye = 0;
  }

  if (odada) renk(0, 255, 0); else renk(0, 0, 255);
}
