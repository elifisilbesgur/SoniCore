// SoniCore - Test 01: ESP32-S3 kart testi
// Kartın kendi RGB LED'ini yakar, Flash ve PSRAM boyutunu yazdırır.
// Beklenen: Flash: 16 MB, PSRAM: 8 MB (N16R8)

void setup() {
  Serial.begin(115200);
  delay(2000);
  Serial.println("SoniCore - ESP32-S3 test");
  Serial.printf("Flash: %d MB\n", ESP.getFlashChipSize() / (1024 * 1024));
  Serial.printf("PSRAM: %d MB\n", ESP.getPsramSize() / (1024 * 1024));
}

void loop() {
  rgbLedWrite(RGB_BUILTIN, 50, 0, 0);  // kırmızı
  delay(500);
  rgbLedWrite(RGB_BUILTIN, 0, 50, 0);  // yeşil
  delay(500);
  rgbLedWrite(RGB_BUILTIN, 0, 0, 50);  // mavi
  delay(500);
}
