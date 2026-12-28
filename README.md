# SesGör (SoniCore): İşitme Engelliler İçin Ev Sesi Tanıma ve Uyarı Cihazı

Gömülü Sistemler Final Projesi · Balıkesir Üniversitesi Bilgisayar Mühendisliği · 2026–2027 Güz

İşitme engelli bireylerin evdeki kritik sesleri fark edebilmesi için geliştirilen bir cihaz. **ESP32-S3** üzerindeki bir TinyML modeli, **INMP441** mikrofondan gelen sesi cihazın içinde (buluta göndermeden) dört sınıfa ayırır: **kapı vurma, bebek ağlaması, alarm, arka plan**. Ses algılanınca:

- **RGB LED** sese özel renge döner (kapı: mavi · bebek: sarı · alarm: kırmızı yanıp sönen),
- **PIR** sensörü kişinin odada olduğunu görüyorsa **titreşim motoru** çalışır,
- **Telegram** ile telefona bildirim gider,
- olay **MQTT** ile **web paneline** düşer.

![Blok diyagram](docs/blok_diyagram.png)

## Takım: SoniCore

| Üye | Sorumluluk |
|---|---|
| Elif Işıl Beşgür | Donanım ve gömülü yazılım |
| Burak Mert | Veri seti ve TinyML modeli |
| Zahide Torun | MQTT, web paneli ve bildirimler |

## Donanım

| Bileşen | Model | Bağlantı |
|---|---|---|
| Mikrodenetleyici | ESP32-S3-DevKitC-1 N16R8 | USB 5 V |
| Mikrofon | INMP441 I²S MEMS | SCK→GPIO4, WS→GPIO5, SD→GPIO6, VDD→3V3, L/R→GND |
| Hareket sensörü | HC-SR501 PIR | OUT→GPIO7, VCC→5V |
| Aktüatör | Titreşim motoru modülü | IN→GPIO15, VCC→5V |
| Görsel uyarı | KY-016 RGB LED | R/G/B→GPIO16/17/18 |

Ayrıntılar: [docs/baglanti_semasi.md](docs/baglanti_semasi.md) · Devre şeması: [docs/devre_semasi.png](docs/devre_semasi.png)

### LED renkleri

| Renk | Anlamı |
|---|---|
| Mor | Ortam sakin, cihaz dinliyor |
| Yeşil | Hareket algılandı (kişi odada) |
| Soluk mavi | Sessiz mod |
| Parlak mavi | Kapı |
| Sarı | Bebek ağlaması |
| Kırmızı, yanıp sönen | Alarm |

## Klasör yapısı

```
SoniCore/
├── docs/                    # Diyagramlar, devre şeması, panel görüntüsü, model sonuçları
├── firmware/
│   ├── 09_sonicore/         # ANA KOD: ses tanıma + uyarılar + MQTT + Telegram
│   ├── 10_kayit/            # Model eğitimi için cihazdan WAV kaydı alan web sunucusu
│   ├── 08_mqtt/             # Ara sürüm: sensörler + MQTT (ses tanıma yok)
│   └── tests/               # 01–07: donanım test kodları
├── model/                   # Edge Impulse Arduino kütüphanesi (.zip)
└── panel/                   # Web izleme paneli (index.html + mqtt.min.js)
```

## Kurulum

1. **Arduino IDE 2.x**'e *esp32 by Espressif Systems* kart paketini kurun
   (Board manager URL: `https://espressif.github.io/arduino-esp32/package_esp32_index.json`).
2. **Tools** ayarları: Board **ESP32S3 Dev Module** · USB CDC On Boot **Disabled** · Flash Size **16MB** · PSRAM **OPI PSRAM**.
3. Kütüphaneler: `model/` klasöründeki zip'i **Sketch → Include Library → Add .ZIP Library** ile ekleyin; **PubSubClient**'ı Kütüphane Yöneticisi'nden kurun.
4. `firmware/09_sonicore/secrets.example.h` dosyasını aynı klasöre **secrets.h** adıyla kopyalayın; Wi-Fi bilgilerini ve isteğe bağlı Telegram bot anahtarı ile sohbet numarasını yazın. *(secrets.h GitHub'a yüklenmez.)*
5. Kartı **UART** yazan USB-C girişinden bağlayıp `09_sonicore`'u yükleyin. Serial Monitor (115200) ekranında `MQTT BAGLANDI` görülmelidir.
6. `panel/index.html` dosyasını (yanındaki `mqtt.min.js` ile birlikte) tarayıcıda açın. Cihaz yokken denemek için ayarlardan **Simülasyon** veri kaynağını seçin.

## Nasıl çalışıyor?

- **Ses yakalama:** I²S + DMA, 16 kHz; ayrı bir FreeRTOS görevi 250 ms'lik tamponları doldurur.
- **Sınıflandırma:** Edge Impulse (MFE öznitelikleri, alt frekans 150 Hz + 1B evrişimli ağ, int8). Her 250 ms'de son 1 s'lik ses sınıflandırılır.
- **Karar:** Aynı ses art arda 2 kez ve en az %80 güvenle gelmeli; iki olay arası en az 4 s. Motor titrerken ve sonraki 1,5 s sesler yok sayılır.
- **Kapı doğrulaması:** Konuşmanın kapı sanılmaması için sinyal işlemeyle "tak tak tak" kalıbı (aralarında sessizlik olan, düzenli aralıklı en az 3 kısa darbe) aranır.
- **Kesme:** PIR çıkışı GPIO7'de yükselen kenar kesmesiyle izlenir.

![Durum diyagramı](docs/durum_diyagrami.png)

## MQTT

Broker: `broker.hivemq.com` (cihaz TCP 1883 · panel `wss://mqtt-dashboard.com:8884/mqtt`) · Önek: `sonicore-x7k2/cihaz1`

| Konu | Yön | İçerik |
|---|---|---|
| `durum` | Cihaz → panel, her 1 s | `{"ses":..,"odada":..,"rssi":..,"sure":..,"sessiz":..,"tahmin":"..","guven":..}` |
| `olay` | Cihaz → panel | `{"tur":"kapi","guven":0.94,"odada":true,"aksiyon":"titresim"}` |
| `cevrimici` | Cihaz → panel | `1` / `0` (son vasiyet, retained) |
| `komut` | Panel → cihaz | `sessiz:1` · `sessiz:0` · `test` |

## Web paneli

![Panel](docs/panel.png)

## Model sonuçları

İnternet seslerinden (ESC-50) eğitilen ilk model gerçek mikrofonda alarmı tanıyamadı ve konuşmayı kapı sandı. Cihazın kendi mikrofonuyla toplanan kayıtlarla eğitilen ikinci model: doğrulama %90,1; eğitimde kullanılmayan kayıtlarda alarm %100, arka plan %96,1, bebek %54,2, kapı %37,5 (kapı için ayrıca vuruş doğrulaması kullanılır).

![Model sonuçları](docs/model_sonuclari.png)

## Kaynaklar

- K. J. Piczak, "ESC: Dataset for Environmental Sound Classification," ACM Multimedia 2015.
- Edge Impulse · PubSubClient · MQTT.js · Telegram Bot API
