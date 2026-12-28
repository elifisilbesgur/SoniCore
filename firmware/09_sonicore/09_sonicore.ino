/*
 * SoniCore - İşitme engelliler için akıllı ev sesi tanıma cihazı (ana kod)
 *
 * Ne yapar?
 *  1) INMP441 mikrofondan sürekli ses alır (I2S + DMA, 16 kHz).
 *  2) Edge Impulse ile eğitilen TinyML modeli sesi cihazın İÇİNDE sınıflandırır
 *     (edge AI): kapi, bebek, alarm, arka_plan. Her 250 ms'de bir yeni tahmin.
 *  3) Yanlış alarmı önlemek için: model en az %80 emin olmalı ve aynı sesi
 *     ARDI ARDINA 2 kez bulmalı. Kapı için ayrıca sinyal işlemeyle "tak tak tak"
 *     vuruş kalıbı aranır (konuşma kapı sanılmasın diye).
 *  4) Ses algılanınca LED sese özel renge döner (kapı: mavi, bebek: sarı,
 *     alarm: kırmızı yanıp sönen). PIR sensörü (kesme / interrupt ile) son 30 sn'de
 *     hareket gördüyse kişi "odada" sayılır ve titreşim motoru da çalışır.
 *     Uyarı yokken LED: mor = sakin, yeşil = hareket var, soluk mavi = sessiz mod.
 *  5) Her olay Telegram ile telefona bildirilir (secrets.h'de ayarlıysa;
 *     aynı ses türü için 30 sn'de en fazla 1 mesaj).
 *  6) Her olayı ve her saniye cihaz durumunu MQTT ile web paneline gönderir.
 *     Panelden "sessiz mod" ve "test" komutlarını alır.
 *
 * Gerekli kütüphaneler: SoniCore_inferencing (Edge Impulse'tan .zip), PubSubClient
 * Kart ayarları: ESP32S3 Dev Module, Flash 16MB, PSRAM: OPI PSRAM
 */

#define EIDSP_QUANTIZE_FILTERBANK 0
#include <SoniCore_inferencing.h>

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <PubSubClient.h>
#include <ESP_I2S.h>
#include <algorithm>
#include "secrets.h"

// =================== AYARLAR ===================
// MQTT (herkese açık HiveMQ broker). Öneki panelde de aynı yazın.
#define MQTT_HOST  "broker.hivemq.com"
#define MQTT_PORT  1883
#define ONEK       "sonicore-x7k2/cihaz1"
#define TELEGRAM_ARALIK 30000UL   // aynı ses için iki Telegram mesajı arası en az süre (ms)

const float  GUVEN_ESIGI    = 0.80;    // model en az bu kadar emin olmalı
const int    ARDISIK_GEREK  = 2;       // aynı sonuç ardı ardına kaç kez gelmeli
// Kapı sesi yüksek sesli konuşmayla karışabildiği için daha sıkı kural:
const float  KAPI_ESIGI     = 0.50;    // kapı: model en az bu kadar "kapı" demeli VE sinyal kontrolü vuruş/zil bulmalı
const int    KAPI_ARDISIK   = 2;       // kapı için ardı ardına kaç kez (2 x 250 ms)
const unsigned long OLAY_ARASI_MS   = 4000;   // iki olay arası en az süre
const unsigned long ODADA_SURESI_MS = 30000;  // son hareketten sonra 30 sn "odada"
const unsigned long PIR_ISINMA_MS   = 60000;  // PIR ilk 60 sn kararsız
const int    SES_KAYDIRMA   = 14;      // mikrofon kazancı: 16 = sessiz, 14 = x4, 13 = x8

// =================== PİNLER ===================
const int R_PIN = 16, G_PIN = 17, B_PIN = 18;
const int MOTOR_PIN = 15;
const int PIR_PIN = 7;
const int I2S_SCK = 4, I2S_WS = 5, I2S_SD = 6;

// =================== MQTT KONULARI ===================
const char* KONU_DURUM     = ONEK "/durum";
const char* KONU_OLAY      = ONEK "/olay";
const char* KONU_CEVRIMICI = ONEK "/cevrimici";
const char* KONU_KOMUT     = ONEK "/komut";

// =================== GLOBAL DEĞİŞKENLER ===================
WiFiClient net;
PubSubClient mqtt(net);
I2SClass i2s;

// Ses tamponları (çift tampon: biri dolarken diğeri işlenir)
static int16_t* tampon[2];
static volatile uint8_t yazilan = 0;          // şu an doldurulan tampon
static volatile uint32_t yazIndeks = 0;
static volatile bool tamponHazir = false;
static volatile int sesSeviyesi = 0;          // panel için anlık ses seviyesi

volatile unsigned long sonHareket = 0;
bool sessizMod = false;

// Tahmin durumu
String sonTahmin = "arka_plan";
float  sonGuven = 0;
String adayEtiket = "";
int    adaySayac = 0;
unsigned long sonOlayZamani = 0;
unsigned long sonDurumZamani = 0;

// Telegram için kuyruk (HTTPS isteği ses işlemeyi bekletmesin diye ayrı görevde)
QueueHandle_t telegramKuyrugu;

// =================== YARDIMCI FONKSİYONLAR ===================
void IRAM_ATTR pirKesmesi() { sonHareket = millis(); }

bool kisiOdada() {
  if (millis() < PIR_ISINMA_MS) return false;
  return sonHareket != 0 && millis() - sonHareket < ODADA_SURESI_MS;
}

void renk(int r, int g, int b) {
  analogWrite(R_PIN, r); analogWrite(G_PIN, g); analogWrite(B_PIN, b);
}

const char* turAdi(const String& t) {
  if (t == "kapi")  return "Kapı çalıyor";
  if (t == "bebek") return "Bebek ağlıyor";
  if (t == "alarm") return "Alarm çalıyor";
  return "Ses";
}

// ---------- Uyarı deseni (bloklamayan, millis ile) ----------
String uyariTuru = "";
unsigned long uyariBaslangic = 0;
unsigned long uyariBitisZamani = 0;
bool uyariMotor = true;                  // oda boşken yalnız ışık, motor çalışmaz
const unsigned long SUSTUR_MS = 1500;   // motor durduktan sonra bu kadar süre sesleri yok say
const unsigned long UYARI_SURESI_MS = 3000;

void uyariBaslat(const String& tur, bool motor = true) {
  uyariTuru = tur;
  uyariMotor = motor;
  uyariBaslangic = millis();
}

void uyariGuncelle() {
  if (uyariTuru == "") return;
  unsigned long t = millis() - uyariBaslangic;
  if (t > UYARI_SURESI_MS) {
    uyariTuru = "";
    uyariBitisZamani = millis();
    digitalWrite(MOTOR_PIN, LOW);
    return;
  }
  bool acik;
  if (uyariTuru == "alarm") {             // hızlı yanıp sönme + kesik titreşim
    acik = (t / 150) % 2 == 0;
    renk(acik ? 255 : 0, 0, 0);
  } else if (uyariTuru == "kapi") {       // iki uzun titreşim, mavi
    acik = (t < 600) || (t > 900 && t < 1500);
    renk(0, 0, 255);
  } else {                                // bebek: dalgalı titreşim, sarı
    acik = (t / 400) % 2 == 0;
    renk(255, 180, 0);
  }
  digitalWrite(MOTOR_PIN, (acik && uyariMotor) ? HIGH : LOW);
}

void normalRenk() {
  if (uyariTuru != "") return;
  // Ses uyarısı yokken: sessiz mod soluk mavi, hareket varsa yeşil, sakin ortam mor.
  // (Ses algılanınca uyarı rengi her durumda bunların önüne geçer.)
  if (sessizMod)        renk(0, 0, 40);     // sessiz mod: soluk mavi
  else if (kisiOdada()) renk(0, 60, 0);     // hareket algılandı / kişi odada: yeşil
  else                  renk(40, 0, 40);    // ortam sakin, dinliyor: mor
}

// =================== KAPI DOĞRULAMA (sinyal işleme) ===================
// Model "kapı" dese bile uyarı vermeden önce sesin gerçekten kapı sesi gibi
// davrandığı kontrol edilir. Konuşma bu iki kalıba nadiren uyar:
//   1) ZİL: 450 ms'den uzun süren, frekansı sabit, net bir ton
//   2) VURMA: aralarında sessizlik olan, düzenli aralıklı en az 3 kısa darbe
// Değerler cihazın kendi kayıtları üzerinde ayarlandı.
namespace kapiDsp {
const int CERCEVE = 128;                 // 8 ms enerji çerçevesi
const int E_SAYI = 125;                  // 1 sn = 125 çerçeve
const int FFT_N = 512, FFT_KAYMA = 256;  // 32 ms FFT, 16 ms kayma
const int T_SAYI = 61;                   // 1 sn = 61 FFT çerçevesi
const int BIN_ALT = 9, BIN_UST = 144;    // 300 Hz - 4500 Hz
const float TON_SIVRILIK = 12.0f;
const int TON_GEREK = 29;                // 29 x 16 ms = ~460 ms sabit ton
const float VURUS_ORAN = 20.0f, VURUS_MIN_E = 2e-5f;

// 300 Hz yüksek geçiren süzgeç (2. derece Butterworth)
float z1 = 0, z2 = 0;
inline float suzgec(float x) {
  const float b0 = 0.92006616f, b1 = -1.84013232f, b2 = 0.92006616f, a1 = -1.83373266f, a2 = 0.84653197f;
  float y = b0 * x + z1;
  z1 = b1 * x - a1 * y + z2;
  z2 = b2 * x - a2 * y;
  return y;
}

float E[E_SAYI]; int eYaz = 0; float eTop = 0; int eSay = 0;
float fftTampon[FFT_N]; int fYaz = 0; int fSay = 0;
int16_t tBin[T_SAYI]; float tSivri[T_SAYI]; int tYaz = 0;
float pencere[FFT_N];
float re[FFT_N], im[FFT_N];

void hazirla() {
  for (int i = 0; i < FFT_N; i++) pencere[i] = 0.5f - 0.5f * cosf(2 * PI * i / (FFT_N - 1));
  for (int i = 0; i < E_SAYI; i++) E[i] = 1e-10f;
  for (int i = 0; i < T_SAYI; i++) { tBin[i] = -9; tSivri[i] = 0; }
}

void fft() {  // yerinde, radix-2
  for (int i = 1, j = 0; i < FFT_N; i++) {
    int bit = FFT_N >> 1;
    for (; j & bit; bit >>= 1) j ^= bit;
    j ^= bit;
    if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
  }
  for (int len = 2; len <= FFT_N; len <<= 1) {
    float a = -2 * PI / len, wr = cosf(a), wi = sinf(a);
    for (int i = 0; i < FFT_N; i += len) {
      float cr = 1, ci = 0;
      for (int k = 0; k < len / 2; k++) {
        int u = i + k, v = i + k + len / 2;
        float xr = re[v] * cr - im[v] * ci, xi = re[v] * ci + im[v] * cr;
        re[v] = re[u] - xr; im[v] = im[u] - xi; re[u] += xr; im[u] += xi;
        float t = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = t;
      }
    }
  }
}

void tonCercevesi() {
  // son 512 örnek (en eskiden yeniye) pencerelenip FFT alınır
  for (int i = 0; i < FFT_N; i++) { re[i] = fftTampon[(fYaz + i) % FFT_N] * pencere[i]; im[i] = 0; }
  fft();
  static float mag[BIN_UST - BIN_ALT], kopya[BIN_UST - BIN_ALT];
  int n = BIN_UST - BIN_ALT, enIyi = 0;
  for (int k = 0; k < n; k++) {
    mag[k] = sqrtf(re[k + BIN_ALT] * re[k + BIN_ALT] + im[k + BIN_ALT] * im[k + BIN_ALT]);
    kopya[k] = mag[k];
    if (mag[k] > mag[enIyi]) enIyi = k;
  }
  std::nth_element(kopya, kopya + n / 2, kopya + n);
  float med = kopya[n / 2];
  if (n % 2 == 0) {  // numpy median: iki ortanın ortalaması
    float alt = *std::max_element(kopya, kopya + n / 2);
    med = 0.5f * (med + alt);
  }
  tBin[tYaz] = enIyi; tSivri[tYaz] = mag[enIyi] / (med + 1e-9f);
  tYaz = (tYaz + 1) % T_SAYI;
}

// Her ses örneği için çağrılır (örnek: cihazın 16 bit değeri)
inline void ornekEkle(int16_t s) {
  float h = suzgec(s / 32768.0f);
  eTop += h * h;
  if (++eSay == CERCEVE) { E[eYaz] = eTop / CERCEVE + 1e-10f; eYaz = (eYaz + 1) % E_SAYI; eTop = 0; eSay = 0; }
  fftTampon[fYaz] = h; fYaz = (fYaz + 1) % FFT_N;
  if (++fSay == FFT_KAYMA) { fSay = 0; tonCercevesi(); }
}

// Son 1 sn için: 't' zil, 'v' vurma, 0 kapı sesi değil
char kontrol() {
  // --- zil: sabit ton ---
  int en = 0, cur = 0;
  for (int j = 1; j < T_SAYI; j++) {
    int a = (tYaz + j - 1) % T_SAYI, b = (tYaz + j) % T_SAYI;
    if (tSivri[b] > TON_SIVRILIK && tSivri[a] > TON_SIVRILIK && abs(tBin[b] - tBin[a]) <= 1) cur++;
    else cur = 0;
    if (cur > en) en = cur;
  }
  if (en >= TON_GEREK) return 't';
  // --- vurma: düzenli aralıklı 3 kısa darbe ---
  float e[E_SAYI];
  for (int i = 0; i < E_SAYI; i++) e[i] = E[(eYaz + i) % E_SAYI];
  int imp[16], ni = 0, i = 10;
  while (i < E_SAYI - 7 && ni < 16) {
    float once = 0;
    for (int k = i - 10; k < i - 1; k++) once += e[k];
    once /= 9;
    if (e[i] > VURUS_MIN_E && e[i] / once > VURUS_ORAN) {
      int j = i;
      for (int k = i; k < i + 3 && k < E_SAYI; k++) if (e[k] > e[j]) j = k;
      if (j + 6 < E_SAYI && e[j + 5] < e[j] / 6) { imp[ni++] = j; i = j + 8; continue; }
    }
    i++;
  }
  for (int k = 0; k + 2 < ni; k++) {
    float d1 = (imp[k + 1] - imp[k]) * 8.0f, d2 = (imp[k + 2] - imp[k + 1]) * 8.0f;
    if (d1 >= 100 && d1 <= 600 && d2 >= 100 && d2 <= 600 && d2 / d1 >= 0.6f && d2 / d1 <= 1.6f) return 'v';
  }
  return 0;
}
}  // namespace kapiDsp

unsigned long sonKapiOnay = 0;   // sinyal işleme en son ne zaman "kapı sesi" dedi
char sonOnayTuru = 0;

// =================== SES YAKALAMA GÖREVİ ===================
// I2S'ten 32 bit örnek okur, 16 bite çevirir ve tampona yazar.
void sesYakala(void*) {
  const size_t PARCA = 512;
  int32_t ham[PARCA];
  while (true) {
    size_t okunan = i2s.readBytes((char*)ham, sizeof(ham)) / 4;
    long long toplam = 0;
    for (size_t i = 0; i < okunan; i++) {
      int32_t s = ham[i] >> SES_KAYDIRMA;
      if (s > 32767) s = 32767;
      if (s < -32768) s = -32768;
      toplam += abs(s);
      tampon[yazilan][yazIndeks++] = (int16_t)s;
      if (yazIndeks >= EI_CLASSIFIER_SLICE_SIZE) {
        yazilan ^= 1;
        yazIndeks = 0;
        tamponHazir = true;
      }
    }
    if (okunan) sesSeviyesi = toplam / okunan;
  }
}

// Edge Impulse'un modele veri vermek için çağırdığı fonksiyon
static int sesVerisiAl(size_t offset, size_t length, float* out) {
  numpy::int16_to_float(&tampon[yazilan ^ 1][offset], out, length);
  return 0;
}

// =================== TELEGRAM ===================
String urlKodla(const String& s) {
  String o;
  const char* hex = "0123456789ABCDEF";
  for (size_t i = 0; i < s.length(); i++) {
    uint8_t c = s[i];
    if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') o += (char)c;
    else { o += '%'; o += hex[c >> 4]; o += hex[c & 15]; }
  }
  return o;
}

void telegramGorevi(void*) {
  char mesaj[160];
  while (true) {
    if (xQueueReceive(telegramKuyrugu, mesaj, portMAX_DELAY) == pdTRUE) {
#if defined(TELEGRAM_TOKEN) && defined(TELEGRAM_CHAT_ID)
      if (WiFi.status() == WL_CONNECTED) {
        WiFiClientSecure tls;
        tls.setInsecure();
        HTTPClient http;
        String url = String("https://api.telegram.org/bot") + TELEGRAM_TOKEN +
                     "/sendMessage?chat_id=" + TELEGRAM_CHAT_ID +
                     "&text=" + urlKodla(mesaj);
        if (http.begin(tls, url)) {
          int kod = http.GET();
          Serial.printf("Telegram: %d\n", kod);
          http.end();
        }
      }
#endif
    }
  }
}

void telegramGonder(const String& metin) {
  char mesaj[160];
  strncpy(mesaj, metin.c_str(), sizeof(mesaj) - 1);
  mesaj[sizeof(mesaj) - 1] = 0;
  xQueueSend(telegramKuyrugu, mesaj, 0);
}

// =================== WI-FI & MQTT ===================
void komutGeldi(char* konu, byte* veri, unsigned int uzunluk) {
  String k;
  for (unsigned int i = 0; i < uzunluk; i++) k += (char)veri[i];
  Serial.printf("Komut: %s\n", k.c_str());
  if (k == "sessiz:1") sessizMod = true;
  else if (k == "sessiz:0") sessizMod = false;
  else if (k == "test") {
    // Test: cihazda kapı uyarısı çalar, panelde de görünsün diye olay olarak yayınlanır
    uyariBaslat("kapi");
    char json[120];
    snprintf(json, sizeof(json), "{\"tur\":\"kapi\",\"guven\":1.00,\"odada\":%s,\"aksiyon\":\"test\"}",
             kisiOdada() ? "true" : "false");
    mqtt.publish(KONU_OLAY, json);
    Serial.printf(">>> TEST: %s\n", json);
  }
}

void wifiBaglan() {
  Serial.printf("Wi-Fi: %s ", WIFI_SSID);
  WiFi.mode(WIFI_STA);
  // Wi-Fi güç tasarrufunu kapat: kart sürekli ~100 mA üstü çeker, böylece powerbank
  // "yük yok" sanıp kendini kapatmaz (ayrıca MQTT/Telegram tepkisi hızlanır).
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  unsigned long bas = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - bas < 15000) { delay(500); Serial.print("."); }
  if (WiFi.status() == WL_CONNECTED)
    Serial.printf(" BAGLANDI (%s)\n", WiFi.localIP().toString().c_str());
  else
    Serial.println(" baglanamadi (cihaz internetsiz de calisir)");
}

unsigned long sonMqttDeneme = 0;
void mqttKontrol() {
  if (mqtt.connected()) { mqtt.loop(); return; }
  if (millis() - sonMqttDeneme < 5000) return;     // ses işlemeyi bekletmemek için seyrek dene
  sonMqttDeneme = millis();
  if (WiFi.status() != WL_CONNECTED) { WiFi.reconnect(); return; }
  String id = "sonicore-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  if (mqtt.connect(id.c_str(), NULL, NULL, KONU_CEVRIMICI, 1, true, "0")) {
    Serial.println("MQTT BAGLANDI");
    mqtt.publish(KONU_CEVRIMICI, "1", true);
    mqtt.subscribe(KONU_KOMUT);
  }
}

// =================== OLAY İŞLEME ===================
void olayIsle(const String& tur, float guven) {
  bool odada = kisiOdada();
  const char* aksiyon;
  if (sessizMod) {
    aksiyon = "sessiz";
  } else if (odada) {
    aksiyon = "titresim";
    uyariBaslat(tur);
  } else {
    aksiyon = "bildirim";
    uyariBaslat(tur, false);              // oda boş: ışık yine yanar, motor titremez
  }
  // Telegram: her olayda (sessiz mod hariç), aynı ses türü için en fazla 30 sn'de 1 mesaj
  if (!sessizMod) {
    static String sonTelegramTuru = "";
    static unsigned long sonTelegramZamani = 0;
    if (tur != sonTelegramTuru || millis() - sonTelegramZamani > TELEGRAM_ARALIK) {
      sonTelegramTuru = tur;
      sonTelegramZamani = millis();
      telegramGonder(String("SoniCore: ") + turAdi(tur) + "! (güven %" + String((int)(guven * 100)) + ", " +
                     (odada ? "kişi odada, titreşim verildi)" : "oda boş)"));
    }
  }
  char json[160];
  snprintf(json, sizeof(json),
           "{\"tur\":\"%s\",\"guven\":%.2f,\"odada\":%s,\"aksiyon\":\"%s\"}",
           tur.c_str(), guven, odada ? "true" : "false", aksiyon);
  if (mqtt.connected()) mqtt.publish(KONU_OLAY, json);
  Serial.printf(">>> OLAY: %s\n", json);
}

// =================== KURULUM ===================
void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n=== SoniCore ===");

  pinMode(MOTOR_PIN, OUTPUT);
  pinMode(PIR_PIN, INPUT_PULLDOWN);
  renk(40, 30, 0);
  attachInterrupt(digitalPinToInterrupt(PIR_PIN), pirKesmesi, RISING);

  // Ses tamponları
  kapiDsp::hazirla();
  tampon[0] = (int16_t*)malloc(EI_CLASSIFIER_SLICE_SIZE * sizeof(int16_t));
  tampon[1] = (int16_t*)malloc(EI_CLASSIFIER_SLICE_SIZE * sizeof(int16_t));
  if (!tampon[0] || !tampon[1]) { Serial.println("Bellek yetersiz!"); while (1) delay(1000); }

  // Mikrofon
  i2s.setPins(I2S_SCK, I2S_WS, -1, I2S_SD);
  if (!i2s.begin(I2S_MODE_STD, EI_CLASSIFIER_FREQUENCY, I2S_DATA_BIT_WIDTH_32BIT,
                 I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) {
    Serial.println("I2S baslatilamadi!");
    while (1) delay(1000);
  }

  // Ağ
  wifiBaglan();
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(komutGeldi);
  mqtt.setBufferSize(512);

  // Görevler
  telegramKuyrugu = xQueueCreate(4, 160);
  xTaskCreatePinnedToCore(telegramGorevi, "telegram", 8192, NULL, 1, NULL, 0);
  run_classifier_init();
  xTaskCreatePinnedToCore(sesYakala, "ses", 8192, NULL, 10, NULL, 0);

  Serial.printf("Model: %d sinif, %d ms pencere, her %d ms'de tahmin\n",
                EI_CLASSIFIER_LABEL_COUNT, EI_CLASSIFIER_RAW_SAMPLE_COUNT / 16,
                EI_CLASSIFIER_SLICE_SIZE / 16);
  Serial.println("PIR 60 sn isiniyor, ses tanima basladi.");
}

// =================== ANA DÖNGÜ ===================
void loop() {
  mqttKontrol();
  uyariGuncelle();
  normalRenk();

  // Her saniye durum gönder
  if (millis() - sonDurumZamani > 1000) {
    sonDurumZamani = millis();
    char json[200];
    snprintf(json, sizeof(json),
             "{\"ses\":%d,\"odada\":%s,\"rssi\":%d,\"sure\":%lu,\"sessiz\":%s,\"tahmin\":\"%s\",\"guven\":%.2f}",
             sesSeviyesi, kisiOdada() ? "true" : "false", WiFi.RSSI(), millis() / 1000,
             sessizMod ? "true" : "false", sonTahmin.c_str(), sonGuven);
    if (mqtt.connected()) mqtt.publish(KONU_DURUM, json);
  }

  // Yeni ses parçası hazır mı?
  if (!tamponHazir) { delay(1); return; }
  tamponHazir = false;

  // Kapı doğrulaması için son 250 ms'yi sinyal işlemeye ver
  {
    const int16_t* dilim = tampon[yazilan ^ 1];
    for (int i = 0; i < EI_CLASSIFIER_SLICE_SIZE; i++) kapiDsp::ornekEkle(dilim[i]);
    char onay = kapiDsp::kontrol();
    // Kapı yalnızca vuruşla ("tak tak tak") onaylanır; zil/ton kontrolü kullanılmıyor
    // (alarm sesleri de net ton olduğu için zil sanılabiliyordu).
    if (onay == 'v') { sonKapiOnay = millis(); sonOnayTuru = onay; }
  }

  signal_t sinyal;
  sinyal.total_length = EI_CLASSIFIER_SLICE_SIZE;
  sinyal.get_data = &sesVerisiAl;
  ei_impulse_result_t sonuc = {0};
  if (run_classifier_continuous(&sinyal, &sonuc, false) != EI_IMPULSE_OK) return;

  // En yüksek olasılıklı sınıfı bul
  int enIyi = 0;
  for (int i = 1; i < EI_CLASSIFIER_LABEL_COUNT; i++)
    if (sonuc.classification[i].value > sonuc.classification[enIyi].value) enIyi = i;
  String etiket = sonuc.classification[enIyi].label;
  float guven = sonuc.classification[enIyi].value;
  sonTahmin = etiket;
  sonGuven = guven;

  // Motor titrerken ve durduktan sonra kısa süre: masanın tıkırtısını kapı sanmasın
  if (uyariTuru != "" || millis() - uyariBitisZamani < SUSTUR_MS) {
    adayEtiket = ""; adaySayac = 0;
    return;
  }

  // Kapı: model ilk sırada başka bir şey dese bile (genelde "arka_plan"), sinyal kontrolü
  // vuruş/zil bulduysa ve modelin kapı olasılığı yeterliyse kapı say.
  bool kapiOnayli = millis() - sonKapiOnay < 1500;
  float kapiSkor = 0, alarmSkor = 0;
  for (int i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
    if (strcmp(sonuc.classification[i].label, "kapi") == 0) kapiSkor = sonuc.classification[i].value;
    if (strcmp(sonuc.classification[i].label, "alarm") == 0) alarmSkor = sonuc.classification[i].value;
  }
  // Model alarm ya da bebek diyorsa, ya da alarm olasılığı kapıdan yüksekse kapıya çevirme
  bool baskaUyari = ((etiket == "alarm" || etiket == "bebek") && guven >= 0.5f) || alarmSkor >= kapiSkor;
  if (kapiOnayli && kapiSkor >= KAPI_ESIGI && !baskaUyari) { etiket = "kapi"; guven = kapiSkor; }

  // Teşhis: model bir sesi %70'in üstünde bir şeye benzetirse yaz
  if (etiket != "arka_plan" && (guven >= 0.70 || etiket == "kapi")) {
    if (etiket == "kapi")
      Serial.printf("aday: kapi %.2f  onay: %s\n", guven,
                    kapiOnayli ? (sonOnayTuru == 't' ? "zil" : "vurma") : "yok");
    else
      Serial.printf("aday: %s %.2f\n", etiket.c_str(), guven);
  }
  // Model "kapı" dese de ses zil ya da vurma kalıbına uymuyorsa (ör. konuşma) sayma
  if (etiket == "kapi" && !kapiOnayli) { adayEtiket = ""; adaySayac = 0; return; }

  // Ardışık doğrulama: aynı (arka_plan olmayan) ses en az 2 kez üst üste ve emin
  float esik = (etiket == "kapi") ? KAPI_ESIGI : GUVEN_ESIGI;
  int gerek = (etiket == "kapi") ? KAPI_ARDISIK : ARDISIK_GEREK;
  if (etiket != "arka_plan" && guven >= esik) {
    if (etiket == adayEtiket) adaySayac++;
    else { adayEtiket = etiket; adaySayac = 1; }
  } else {
    adayEtiket = ""; adaySayac = 0;
  }

  if (adaySayac >= gerek && millis() - sonOlayZamani > OLAY_ARASI_MS) {
    sonOlayZamani = millis();
    olayIsle(etiket, guven);
    adaySayac = 0;
  }
}
