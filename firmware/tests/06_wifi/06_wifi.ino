// SoniCore - Test 06: Wi-Fi bağlantısı
// Ağ bilgileri secrets.h dosyasında tutulur (GitHub'a yüklenmez).
// İlk kullanımda: secrets.example.h dosyasını kopyalayıp adını secrets.h yapın
// ve içine kendi ağ bilgilerinizi yazın.
// Not: ESP32 sadece 2.4 GHz ağlara bağlanabilir.

#include <WiFi.h>
#include "secrets.h"

const int R = 16, G = 17, B = 18;

void renk(int r, int g, int b) {
  analogWrite(R, r); analogWrite(G, g); analogWrite(B, b);
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.printf("Baglaniliyor: %s\n", WIFI_SSID);
  renk(255, 180, 0);                       // sarı: bağlanıyor
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  int sayac = 0;
  while (WiFi.status() != WL_CONNECTED && sayac < 40) {
    delay(500);
    Serial.print(".");
    sayac++;
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    renk(0, 255, 0);                       // yeşil: bağlandı
    Serial.println("BAGLANDI!");
    Serial.print("IP adresi: ");
    Serial.println(WiFi.localIP());
  } else {
    renk(255, 0, 0);                       // kırmızı: bağlanamadı
    Serial.println("Baglanamadi! Ag adi/sifre veya 2.4 GHz kontrol et.");
  }
}

void loop() {
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("Sinyal gucu: %d dBm\n", WiFi.RSSI());
  } else {
    Serial.println("Baglanti koptu!");
    renk(255, 0, 0);
  }
  delay(3000);
}
