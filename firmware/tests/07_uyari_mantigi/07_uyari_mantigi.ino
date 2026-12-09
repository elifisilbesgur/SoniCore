// SoniCore - Test 07: Uyarı mantığının ilk sürümü (tüm modüller birlikte)
//
// - PIR hareketi KESME (interrupt) ile algılar; son 30 sn içinde hareket
//   olduysa kişi "odada" sayılır.
// - Mikrofon I2S ile okunur. Şimdilik ses tanıma modeli yerine "yüksek ses"
//   eşiği kullanılır.
// - Yüksek ses gelince:
//     kişi odadaysa  -> motor 3 kez titrer + LED kırmızı yanıp söner
//     kişi odada değilse -> "TELEFONA BILDIRIM" (ileride Telegram)
// - LED normalde: kişi odadaysa yeşil, oda boşsa mavi.

#include <ESP_I2S.h>

const int R = 16, G = 17, B = 18;
const int MOTOR_PIN = 15;
const int PIR_PIN = 7;
const int I2S_SCK = 4, I2S_WS = 5, I2S_SD = 6;

const int YUKSEK_SES = 1500;               // ortama göre ayarlayın
const unsigned long ODADA_SURESI = 30000;  // son hareketten sonra 30 sn "odada"

I2SClass i2s;
volatile unsigned long sonHareket = 0;

void IRAM_ATTR pirKesmesi() {
  sonHareket = millis();
}

void renk(int r, int g, int b) {
  analogWrite(R, r); analogWrite(G, g); analogWrite(B, b);
}

bool kisiOdada() {
  return sonHareket != 0 && millis() - sonHareket < ODADA_SURESI;
}

void uyar() {
  for (int i = 0; i < 3; i++) {
    renk(255, 0, 0);
    digitalWrite(MOTOR_PIN, HIGH);
    delay(300);
    renk(0, 0, 0);
    digitalWrite(MOTOR_PIN, LOW);
    delay(200);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(MOTOR_PIN, OUTPUT);
  pinMode(PIR_PIN, INPUT_PULLDOWN);

  i2s.setPins(I2S_SCK, I2S_WS, -1, I2S_SD);
  if (!i2s.begin(I2S_MODE_STD, 16000, I2S_DATA_BIT_WIDTH_32BIT,
                 I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) {
    Serial.println("I2S baslatilamadi!");
    while (1) delay(1000);
  }

  Serial.println("PIR isiniyor (60 sn)...");
  renk(255, 180, 0);
  delay(60000);
  attachInterrupt(digitalPinToInterrupt(PIR_PIN), pirKesmesi, RISING);
  Serial.println("SoniCore HAZIR!");
}

void loop() {
  int32_t buf[256];
  size_t n = i2s.readBytes((char*)buf, sizeof(buf)) / 4;
  if (n == 0) return;

  long long toplam = 0;
  for (size_t i = 0; i < n; i++) toplam += abs(buf[i] >> 14);
  int seviye = toplam / n;

  bool odada = kisiOdada();

  if (seviye > YUKSEK_SES) {
    Serial.printf("YUKSEK SES (%d) - ", seviye);
    if (odada) {
      Serial.println("kisi odada -> TITRESIM + LED");
      uyar();
    } else {
      Serial.println("kisi odada degil -> TELEFONA BILDIRIM (ileride Telegram)");
      delay(1000);
    }
  }

  if (odada) renk(0, 255, 0);   // yeşil: kişi odada
  else       renk(0, 0, 255);   // mavi: oda boş
}
