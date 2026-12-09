// SoniCore - Test 03: Titreşim motoru + RGB LED
// Bağlantı: Motor IN -> GPIO15, VCC -> 5V hattı, GND -> GND
// Motor titrerken LED kırmızı, dururken yeşil.

const int R = 16, G = 17, B = 18;
const int MOTOR_PIN = 15;

void renk(int r, int g, int b) {
  analogWrite(R, r); analogWrite(G, g); analogWrite(B, b);
}

void setup() {
  Serial.begin(115200);
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);
}

void loop() {
  Serial.println("Motor ACIK");
  digitalWrite(MOTOR_PIN, HIGH);
  renk(255, 0, 0);
  delay(1000);

  Serial.println("Motor KAPALI");
  digitalWrite(MOTOR_PIN, LOW);
  renk(0, 255, 0);
  delay(1000);
}
