// SoniCore - Test 02: KY-016 RGB LED
// Bağlantı: R -> GPIO16, G -> GPIO17, B -> GPIO18, - -> GND

const int R = 16, G = 17, B = 18;

void renk(int r, int g, int b) {
  analogWrite(R, r); analogWrite(G, g); analogWrite(B, b);
}

void setup() {
  Serial.begin(115200);
}

void loop() {
  Serial.println("MAVI - kapi zili");
  renk(0, 0, 255);   delay(1000);
  Serial.println("SARI - bebek");
  renk(255, 180, 0); delay(1000);
  Serial.println("KIRMIZI - alarm");
  renk(255, 0, 0);   delay(1000);
  Serial.println("KAPALI");
  renk(0, 0, 0);     delay(1000);
}
