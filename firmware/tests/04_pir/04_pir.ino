// SoniCore - Test 04: HC-SR501 PIR + titreşim motoru + RGB LED
// Bağlantı: PIR OUT -> GPIO7, VCC -> 5V hattı, GND -> GND
// Hareket varken LED yeşil (motor hareket başlarken kısa titrer), yokken mavi.
// PIR ilk 60 saniye ısınır (LED sarı).

const int R = 16, G = 17, B = 18;
const int MOTOR_PIN = 15;
const int PIR_PIN = 7;

int oncekiDurum = LOW;

void renk(int r, int g, int b) {
  analogWrite(R, r); analogWrite(G, g); analogWrite(B, b);
}

void setup() {
  Serial.begin(115200);
  pinMode(MOTOR_PIN, OUTPUT);
  pinMode(PIR_PIN, INPUT_PULLDOWN);

  Serial.println("PIR isiniyor... 60 sn hareket etme");
  renk(255, 180, 0);                 // sarı
  for (int i = 60; i > 0; i--) {
    Serial.printf("%d sn  (PIR su an: %d)\n", i, digitalRead(PIR_PIN));
    delay(1000);
  }
  Serial.println("HAZIR!");
}

void loop() {
  int durum = digitalRead(PIR_PIN);

  if (durum == HIGH && oncekiDurum == LOW) {
    Serial.println(">>> HAREKET BASLADI");
    digitalWrite(MOTOR_PIN, HIGH);
    delay(300);
    digitalWrite(MOTOR_PIN, LOW);
  }
  if (durum == LOW && oncekiDurum == HIGH) {
    Serial.println("<<< hareket bitti");
  }

  if (durum == HIGH) renk(0, 255, 0);   // yeşil
  else               renk(0, 0, 255);   // mavi

  oncekiDurum = durum;
  delay(100);
}
