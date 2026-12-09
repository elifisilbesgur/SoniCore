// SoniCore - Test 05: INMP441 I2S mikrofon + RGB LED + titreşim motoru
// Bağlantı: SCK -> GPIO4, WS -> GPIO5, SD -> GPIO6,
//           VDD -> 3V3 (5V'a TAKMAYIN), GND -> GND, L/R -> GND
// Ses seviyesine göre LED: sessiz mavi, konuşma yeşil, yüksek ses kırmızı (+ titreşim).

#include <ESP_I2S.h>

const int R = 16, G = 17, B = 18;
const int MOTOR_PIN = 15;
const int I2S_SCK = 4, I2S_WS = 5, I2S_SD = 6;

// Seviye eşikleri: ortama göre ayarlayın
const int ORTA_SES = 300;
const int YUKSEK_SES = 1500;

I2SClass i2s;

void renk(int r, int g, int b) {
  analogWrite(R, r); analogWrite(G, g); analogWrite(B, b);
}

void setup() {
  Serial.begin(115200);
  pinMode(MOTOR_PIN, OUTPUT);
  i2s.setPins(I2S_SCK, I2S_WS, -1, I2S_SD);
  if (!i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_32BIT,
                 I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) {
    Serial.println("I2S baslatilamadi!");
    while (1) delay(1000);
  }
  Serial.println("Mikrofon hazir!");
}

void loop() {
  int32_t buf[256];
  size_t n = i2s.readBytes((char*)buf, sizeof(buf)) / 4;
  if (n == 0) return;

  long long toplam = 0;
  for (size_t i = 0; i < n; i++) toplam += abs(buf[i] >> 14);
  int seviye = toplam / n;

  Serial.printf("%6d ", seviye);
  for (int i = 0; i < min(seviye / 50, 60); i++) Serial.print('#');
  Serial.println();

  if (seviye > YUKSEK_SES) {
    renk(255, 0, 0);
    digitalWrite(MOTOR_PIN, HIGH);
    delay(200);
    digitalWrite(MOTOR_PIN, LOW);
  } else if (seviye > ORTA_SES) {
    renk(0, 255, 0);
  } else {
    renk(0, 0, 255);
  }
}
