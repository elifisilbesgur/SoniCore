<p align="center">
  <img src="docs/readme/kapak.svg" width="100%" alt="SoniCore: evdeki sesleri ışığa ve titreşime çeviren cihaz">
</p>

# SesGör (SoniCore)

**İşitme engelliler için ev sesi tanıma ve uyarı cihazı.** ESP32-S3 üzerinde çalışan bir TinyML modeli kapı vurmayı, bebek ağlamasını ve alarmı tanır. Ses buluta gönderilmez, sınıflandırma cihazın içinde yapılır.

Gömülü Sistemler Final Projesi · Balıkesir Üniversitesi Bilgisayar Mühendisliği · 2026–2027 Güz

[Uyarılar](#hangi-ses-nasıl-uyarır) · [Panel](#web-paneli) · [Nasıl çalışır](#nasıl-çalışır) · [Kurulum](#kurulum) · [Donanım](#donanım) · [Sonuçlar](#model-sonuçları) · [Takım](#takım)

## Hangi ses nasıl uyarır?

| | Ses | LED | Titreşim | Bildirim |
|:---:|---|---|---|---|
| <img src="docs/readme/kapi.svg" width="96" alt=""> | **Kapı** | Parlak mavi | Kişi odadaysa | Telegram + panel |
| <img src="docs/readme/bebek.svg" width="96" alt=""> | **Bebek ağlaması** | Sarı | Kişi odadaysa | Telegram + panel |
| <img src="docs/readme/yangin.svg" width="96" alt=""> | **Alarm** | Kırmızı, yanıp sönen | Kişi odadaysa | Telegram + panel |
| <img src="docs/readme/hareket.svg" width="96" alt=""> | *Ses yok, odada hareket var* | Yeşil | – | – |

Ortam sakinken LED mor yanar. Sessiz mod açıkken soluk maviye döner; olaylar yalnızca panele yazılır.

## Web paneli

<p align="center">
  <img src="docs/readme/panel.gif" width="860" alt="Web panelinde kapı ve bebek uyarıları, açık ve koyu görünüm">
</p>

Panel tek bir HTML dosyasıdır. Cihaz olmadan denemek için `panel/index.html` dosyasını açın ve ayarlardan **Simülasyon** kaynağını seçin.

## Nasıl çalışır?

<p align="center">
  <img src="docs/readme/akis.svg" width="860" alt="Mikrofon, pencere, TinyML, karar; ardından LED, titreşim, Telegram ve web paneli">
</p>

- **Ses yakalama:** I²S + DMA, 16 kHz. Ayrı bir FreeRTOS görevi 250 ms'lik tamponları doldurur.
- **Sınıflandırma:** Edge Impulse (MFE öznitelikleri + 1B evrişimli ağ, int8). Her 250 ms'de son 1 saniyelik ses dört sınıfa ayrılır: kapı, bebek, alarm, arka plan.
- **Karar:** Aynı ses art arda 2 kez ve en az %80 güvenle gelmelidir. İki olay arasında en az 4 saniye geçer. Motor titrerken ve sonraki 1,5 saniyede sesler yok sayılır.
- **Kapı doğrulaması:** Konuşma kapı sanılmasın diye kapıda ayrı bir kural vardır: modelin en az %50 "kapı" demesi ve sinyalde "tak tak tak" kalıbının bulunması gerekir.
- **Kişi algılama:** PIR sensörü kesmeyle izlenir. Son hareketten sonraki 30 saniye boyunca kişi odada sayılır.

<details>
<summary><b>Durum diyagramı</b></summary>

![Durum diyagramı](docs/durum_diyagrami.png)

</details>

<details>
<summary><b>Blok diyagram</b></summary>

![Blok diyagram](docs/blok_diyagram.png)

</details>

## Kurulum

1. **Kart paketi:** Arduino IDE 2.x'e *esp32 by Espressif Systems* paketini kurun.
   Board manager URL: `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Tools ayarları:** Board **ESP32S3 Dev Module** · USB CDC On Boot **Disabled** · Flash Size **16MB** · PSRAM **OPI PSRAM**
3. **Kütüphaneler:** `model/` klasöründeki zip'i **Sketch → Include Library → Add .ZIP Library** ile ekleyin. **PubSubClient**'ı Kütüphane Yöneticisi'nden kurun.
4. **Şifreler:** `firmware/09_sonicore/secrets.example.h` dosyasını aynı klasöre `secrets.h` adıyla kopyalayıp Wi-Fi bilgilerinizi yazın. Telegram bilgileri isteğe bağlıdır. `secrets.h` GitHub'a yüklenmez.
5. **Yükleme:** Kartı **UART** yazan USB-C girişinden bağlayıp `09_sonicore`'u yükleyin. Serial Monitor'de (115200) `MQTT BAGLANDI` görünmelidir.
6. **Panel:** `panel/index.html` dosyasını tarayıcıda açın. `mqtt.min.js` aynı klasörde kalmalıdır.

## Donanım

| Bileşen | Model | Bağlantı |
|---|---|---|
| Mikrodenetleyici | ESP32-S3-DevKitC-1 N16R8 | USB 5 V |
| Mikrofon | INMP441 I²S MEMS | SCK→GPIO4, WS→GPIO5, SD→GPIO6, VDD→**3V3**, L/R→GND |
| Hareket sensörü | HC-SR501 PIR | OUT→GPIO7, VCC→5V |
| Titreşim motoru | Motor modülü | IN→GPIO15, VCC→5V |
| Işık | KY-016 RGB LED | R/G/B→GPIO16/17/18 |

> [!WARNING]
> INMP441 mikrofonu 5V'a bağlamayın, yalnızca 3V3 ile beslenir.

<details>
<summary><b>Devre şeması</b></summary>

![Devre şeması](docs/devre_semasi.png)

</details>

Güç dağıtımı ve montaj notları: [docs/baglanti_semasi.md](docs/baglanti_semasi.md)

## MQTT

Broker: `broker.hivemq.com` (cihaz TCP 1883 · panel `wss://mqtt-dashboard.com:8884/mqtt`) · Önek: `sonicore-x7k2/cihaz1`

| Konu | Yön | İçerik |
|---|---|---|
| `durum` | Cihaz → panel, her 1 s | `{"ses":..,"odada":..,"rssi":..,"sure":..,"sessiz":..,"tahmin":"..","guven":..}` |
| `olay` | Cihaz → panel | `{"tur":"kapi","guven":0.94,"odada":true,"aksiyon":"titresim"}` |
| `cevrimici` | Cihaz → panel | `1` / `0` (son vasiyet, retained) |
| `komut` | Panel → cihaz | `sessiz:1` · `sessiz:0` · `test` |

> [!NOTE]
> Bu broker herkese açıktır. Kendi cihazınızı kurarken öneki hem `09_sonicore.ino` içinde (`ONEK`) hem panelde (`mqttKonu`) değiştirin.

## Model sonuçları

İnternet seslerinden (ESC-50) eğitilen ilk model, gerçek mikrofonda alarmı tanıyamadı ve konuşmayı kapı sandı. İkinci model cihazın kendi mikrofonuyla toplanan kayıtlarla eğitildi ve doğrulamada **%90,1** başarıya ulaştı.

| Eğitimde kullanılmayan kayıtlar | Doğru sınıflandırma |
|---|---:|
| Alarm | %100 |
| Arka plan | %96,1 |
| Bebek ağlaması | %54,2 |
| Kapı | %37,5 |

Modelin zayıf kaldığı sınıf kapı olduğu için cihazda ayrıca vuruş doğrulaması kullanılır.

![Model sonuçları](docs/model_sonuclari.png)

## Klasör yapısı

```
SoniCore/
├── docs/                    # Diyagramlar, devre şeması, model sonuçları, README görselleri
├── firmware/
│   ├── 09_sonicore/         # ANA KOD: ses tanıma + uyarılar + MQTT + Telegram
│   ├── 10_kayit/            # Model eğitimi için cihazdan WAV kaydı alan web sunucusu
│   ├── 08_mqtt/             # Ara sürüm: sensörler + MQTT (ses tanıma yok)
│   └── tests/               # 01–07: donanım test kodları
├── model/                   # Edge Impulse Arduino kütüphanesi (.zip)
└── panel/                   # Web izleme paneli (index.html + mqtt.min.js)
```

## Takım

| Üye | Sorumluluk |
|---|---|
| **Elif Işıl Beşgür** | Donanım ve gömülü yazılım |
| **Burak Mert** | Veri seti ve TinyML modeli |
| **Zahide Torun** | MQTT, web paneli ve bildirimler |

## Kaynaklar

- K. J. Piczak, "ESC: Dataset for Environmental Sound Classification," ACM Multimedia 2015.
- Edge Impulse · PubSubClient · MQTT.js · Telegram Bot API
