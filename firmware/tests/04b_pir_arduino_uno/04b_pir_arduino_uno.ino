// SoniCore - Test 04b: PIR'ı ESP32'den bağımsız test (Arduino UNO ile)
// Bağlantı: PIR VCC -> 5V, OUT -> D2, GND -> GND
// Board: Arduino Uno, Serial Monitor: 9600 baud

void setup() {
  Serial.begin(9600);
  pinMode(2, INPUT);
  pinMode(13, OUTPUT);
  Serial.println("PIR isiniyor, 60 sn bekle...");
}

void loop() {
  int d = digitalRead(2);
  digitalWrite(13, d);   // Arduino'nun üstündeki "L" LED'i
  Serial.println(d ? "HAREKET VAR" : "yok");
  delay(500);
}
