# SoniCore: İşitme Engelliler İçin Akıllı Ev Sesi Tanıma Cihazı

Gömülü Sistemler Final Projesi, 2026–2027 Güz

İşitme engelli bireylerin evdeki kritik sesleri (kapı zili, bebek ağlaması, duman/yangın alarmı) fark edebilmesi için geliştirilen bir cihaz. Mikrofondan alınan sesler **ESP32-S3** üzerinde çalışan bir TinyML modeliyle cihazın içinde (edge AI) sınıflandırılır. Kullanıcı odadaysa **titreşim** ve sese özel **renkli ışıkla**, odada değilse **telefon bildirimiyle** uyarılır. Olaylar bir **web panelinde** canlı izlenir.

![Blok diyagram](docs/blok_diyagram.png)

## Takım: SoniCore

- Elif Işıl Beşgür
- Burak Mert
- Zahide Torun

## Donanım

| Bileşen | Model | Görev |
|---|---|---|
| Mikrodenetleyici | ESP32-S3-DevKitC-1 N16R8 | Ses işleme, TinyML, Wi-Fi |
| Ses sensörü | INMP441 I²S MEMS mikrofon | Ortam sesini dinleme |
| Hareket sensörü | HC-SR501 PIR | Odada kişi varlığı |
| Aktüatör | Titreşim motoru modülü | Dokunsal uyarı |
| Aktüatör | KY-016 RGB LED | Renk kodlu görsel uyarı |

Renk kodları: **mavi** = kapı zili, **sarı** = bebek ağlaması, **kırmızı (yanıp sönen)** = alarm

Pin bağlantıları için: [docs/baglanti_semasi.md](docs/baglanti_semasi.md)

## Klasör yapısı

```
SoniCore/
├── docs/
│   ├── blok_diyagram.png
│   └── baglanti_semasi.md
├── panel/
│   └── index.html             # Web izleme paneli (tarayıcıda açılır)
└── firmware/
    ├── 08_mqtt/               # Ana kod: sensörler + MQTT
    └── tests/                 # Donanım test kodları (sırayla)
        ├── 01_kart_testi/
        ├── 02_rgb_led/
        ├── 03_titresim_motoru/
        ├── 04_pir/
        ├── 04b_pir_arduino_uno/
        ├── 05_mikrofon/
        ├── 06_wifi/
        └── 07_uyari_mantigi/   # Tüm modüller birlikte, uyarı mantığı
```

## Geliştirme ortamı

- **Arduino IDE 2.x** ve **esp32 by Espressif Systems** kart paketi
- Board manager URL: `https://espressif.github.io/arduino-esp32/package_esp32_index.json`

**Tools** menüsündeki ayarlar:

| Ayar | Değer |
|---|---|
| Board | ESP32S3 Dev Module |
| USB CDC On Boot | Disabled |
| Flash Size | 16MB (128Mb) |
| PSRAM | OPI PSRAM |

Kod, kartın **UART/COM** yazan USB-C girişinden yüklenir. Serial Monitor hızı 115200 baud.

## Sistem mimarisi

```
ESP32-S3 --(Wi-Fi, MQTT :1883)--> broker.hivemq.com --(MQTT/WebSocket :8884)--> Web paneli
```

| MQTT konusu | İçerik |
|---|---|
| `<önek>/cihaz1/durum` | Her 1 sn: `{"ses":842,"odada":true,"rssi":-18,"sure":125}` |
| `<önek>/cihaz1/olay` | Yüksek ses: `{"tur":"yuksek_ses","seviye":2210,"odada":true}` |
| `<önek>/cihaz1/cevrimici` | `1` / `0` (son vasiyet, retained) |

`<önek>` kodda ve panelde aynı olmalıdır (ör. `sonicore-x7k2`).

## Web paneli

`panel/index.html` dosyasını tarayıcıda açmanız yeterli; kurulum gerekmez. Panel broker'a WebSocket ile bağlanır ve şunları gösterir: canlı ses seviyesi grafiği, kişinin odada olup olmadığı, Wi-Fi sinyali, çalışma süresi, cihazın çevrimiçi durumu ve olay geçmişi.

## Gizli bilgiler

Wi-Fi şifresi gibi bilgiler `secrets.h` dosyasında tutulur ve **GitHub'a yüklenmez** (`.gitignore`).
İlk kullanımda ilgili klasördeki `secrets.example.h` dosyasını kopyalayıp adını `secrets.h` yapın ve kendi bilgilerinizi yazın.

## Durum

- [x] Proje önerisi teslim edildi
- [x] Donanım testleri: kart, RGB LED, titreşim motoru, PIR, mikrofon
- [x] 5V sorunu çözüldü (IN-OUT pedi lehimlendi)
- [x] Uyarı mantığının ilk sürümü (PIR kesmesi + ses eşiği → titreşim/LED)
- [x] Wi-Fi + MQTT bağlantısı
- [x] Web izleme paneli (ilk sürüm)
- [ ] Ses veri seti toplama ve TinyML modeli (Edge Impulse)
- [ ] Uyarı mantığı (PIR'a göre titreşim/LED veya Telegram bildirimi)
- [ ] Kalıcı devre (mikrofon pinlerinin lehimi, pertinax)
