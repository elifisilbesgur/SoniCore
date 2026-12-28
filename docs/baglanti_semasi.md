# Bağlantı Şeması

Mikrodenetleyici: **ESP32-S3-DevKitC-1 N16R8** (klon kart)

## Pin tablosu

| Modül | Modül pini | ESP32-S3 pini | Not |
|---|---|---|---|
| **INMP441 mikrofon** | SCK | GPIO 4 | I²S saat |
| | WS | GPIO 5 | I²S kelime seçimi |
| | SD | GPIO 6 | I²S veri |
| | VDD | **3V3** | 5V'a bağlanmamalı |
| | GND | GND | |
| | L/R | GND | Sol kanal seçimi |
| **HC-SR501 PIR** | OUT (orta) | GPIO 7 | Kodda `INPUT_PULLDOWN` |
| | VCC (sol) | **5V** | 3.3V yetmiyor |
| | GND (sağ) | GND | |
| **Titreşim motoru modülü** | IN | GPIO 15 | |
| | VCC | 5V | 3.3V'ta da çalışır (daha zayıf) |
| | GND | GND | |
| **KY-016 RGB LED** | R | GPIO 16 | PWM |
| | G | GPIO 17 | PWM |
| | B | GPIO 18 | PWM |
| | − | GND | |

## Güç dağıtımı (breadboard)

ESP32 breadboard'a takılmaz; bağlantılar dişi-erkek kablolarla breadboard satırlarında buluşturulur.

| Hat | Kaynak | Kullanan modüller |
|---|---|---|
| Sol + | ESP32 **3V3** | Mikrofon |
| Sol − | ESP32 **GND** | Mikrofon, RGB LED |
| Sağ + | ESP32 **5Vin** | PIR, titreşim motoru |
| Sağ − | ESP32 **GND** | PIR, titreşim motoru |

Sinyal bağlantıları breadboard satırlarında: RGB R/G/B → 5./7./9. satır, motor IN → 12. satır, PIR OUT → 15. satır.

## 5V pini (çözüldü)

Kullandığımız klon ESP32-S3 kartında **5Vin pini fabrikadan çıkışa kapalı** gelir.
Kartın üstündeki **IN-OUT** pedleri (RGB LED'in yanında, 10–11 numaralı pinlerin üstü) lehimle birleştirildi; artık 5Vin pini USB'den gelen 5V'u verir.

- Kart USB'ye takılıyken 5Vin pinine dışarıdan ayrı bir 5V kaynağı bağlanmamalı.
- PIR 3.3V ile kararlı çalışmaz; 5V gereklidir.

## Notlar

- PIR ilk açılışta 30–60 saniye ısınır; bu sürede çıkışı kararsızdır.
- PIR ayarları: zaman düğmesi en solda (~3 sn), jumper **H** konumunda.
- PIR'ın ESP32'den bağımsız testi için `firmware/tests/04b_pir_arduino_uno` kullanılabilir.
- INMP441'in pinleri lehimsiz gelir. Lehimsiz kullanımda bağlantı kopabiliyor (kayıtlar tamamen sessiz çıkıyor); kalıcı kurulumda mutlaka lehimlenmelidir.
- Motor titreşimi masaya geçince mikrofon tıkırtıyı duyabilir; cihaz yumuşak bir zemine konmalı, mikrofonun altına sünger konmalıdır.
- Powerbank ile çalıştırırken bazı powerbank'ler düşük akımda kendini kapatır; ana kodda Wi-Fi güç tasarrufu bu yüzden kapalıdır.

## LED renkleri

| Renk | Anlamı |
|---|---|
| Mor | Ortam sakin |
| Yeşil | Hareket var (kişi odada) |
| Soluk mavi | Sessiz mod |
| Parlak mavi | Kapı |
| Sarı | Bebek |
| Kırmızı, yanıp sönen | Alarm |

![Devre şeması](devre_semasi.png)
