/*
 * SoniCore - 10: Cihaz mikrofonuyla veri kaydı (Edge Impulse için)
 *
 * ESP32 küçük bir web sayfası açar. Aynı ağdaki bilgisayardan bu sayfaya girip
 * bir sınıf ve süre seçerek "Kaydet"e basınca cihaz o kadar süre kaydeder ve
 * kayıt bilgisayara "<sinif>.cihaz_<no>.wav" adıyla iner.
 * Edge Impulse'a yüklerken "Infer from filename" seçilince etiket otomatik gelir.
 *
 * Ses işleme (I2S ayarı ve kazanç) 09_sonicore ile BİREBİR aynıdır;
 * böylece model, cihazın gerçekte duyduğu sesle eğitilir.
 */
#include <WiFi.h>
#include <WebServer.h>
#include <ESP_I2S.h>
#include "secrets.h"

const int SR = 16000;
const int SES_KAYDIRMA = 14;          // 09_sonicore ile aynı olmalı
const int MAX_SN = 10;

const int R_PIN = 16, G_PIN = 17, B_PIN = 18;
const int I2S_SCK = 4, I2S_WS = 5, I2S_SD = 6;

I2SClass i2s;
WebServer sunucu(80);
int16_t* kayit = nullptr;
uint32_t kayitNo = 0;

void renk(int r, int g, int b) { analogWrite(R_PIN, r); analogWrite(G_PIN, g); analogWrite(B_PIN, b); }

const char SAYFA[] PROGMEM = R"HTML(<!doctype html><html lang="tr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>SoniCore Kayıt</title>
<style>
body{font-family:system-ui,Segoe UI,sans-serif;max-width:640px;margin:0 auto;padding:20px 16px;background:#f4f5f7;color:#1c1f24}
h1{font-size:1.4rem;margin:0 0 4px}p{color:#555;margin:4px 0 16px}
.sinif{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.sinif button{padding:18px 10px;font-size:1.05rem;border-radius:12px;border:2px solid transparent;cursor:pointer;color:#fff}
.sinif button.secili{border-color:#111;box-shadow:0 0 0 3px #fff inset}
.sure{margin:16px 0;display:flex;gap:8px;align-items:center;flex-wrap:wrap}
.sure button{padding:8px 14px;border-radius:8px;border:1px solid #ccc;background:#fff;cursor:pointer}
.sure button.secili{background:#1c1f24;color:#fff}
#kaydet{width:100%;padding:18px;font-size:1.2rem;border:0;border-radius:12px;background:#dc2626;color:#fff;cursor:pointer}
#kaydet:disabled{background:#999}
#durum{margin:12px 0;font-weight:600}
table{width:100%;border-collapse:collapse;background:#fff;border-radius:10px;overflow:hidden}
td{padding:8px 12px;border-bottom:1px solid #eee}td:last-child{text-align:right;font-variant-numeric:tabular-nums}
</style></head><body>
<h1>SoniCore · Veri kaydı</h1>
<p>Sınıfı ve süreyi seç, sesi çalmaya başla, sonra <b>Kaydet</b>'e bas.</p>
<div class="sinif">
 <button data-s="kapi" style="background:#2563eb">🚪 Kapı</button>
 <button data-s="bebek" style="background:#d97706">👶 Bebek</button>
 <button data-s="alarm" style="background:#dc2626">🚨 Alarm</button>
 <button data-s="arka_plan" style="background:#4b5563">🔈 Arka plan</button>
</div>
<div class="sure">Süre:
 <button data-t="2">2 sn</button><button data-t="5">5 sn</button><button data-t="10">10 sn</button>
</div>
<button id="kaydet">● Kaydet</button>
<div id="durum">Hazır</div>
<table id="sayac"></table>
<script>
let sinif="alarm", sure=5;
const say={kapi:0,bebek:0,alarm:0,arka_plan:0};
try{Object.assign(say,JSON.parse(localStorage.getItem("say")||"{}"))}catch(e){}
function ciz(){
 document.querySelectorAll(".sinif button").forEach(b=>b.classList.toggle("secili",b.dataset.s==sinif));
 document.querySelectorAll(".sure button").forEach(b=>b.classList.toggle("secili",+b.dataset.t==sure));
 document.getElementById("sayac").innerHTML=Object.entries(say).map(([k,v])=>`<tr><td>${k}</td><td>${v} kayıt</td></tr>`).join("");
}
document.querySelectorAll(".sinif button").forEach(b=>b.onclick=()=>{sinif=b.dataset.s; if(sinif=="kapi")sure=2; ciz();});
document.querySelectorAll(".sure button").forEach(b=>b.onclick=()=>{sure=+b.dataset.t; ciz();});
document.getElementById("kaydet").onclick=async()=>{
 const k=document.getElementById("kaydet"), d=document.getElementById("durum");
 k.disabled=true; d.textContent=`Kaydediliyor (${sure} sn)…`;
 try{
  const r=await fetch(`/kaydet?sinif=${sinif}&sure=${sure}`);
  if(!r.ok) throw new Error(r.status);
  const ad=(r.headers.get("Content-Disposition")||"").split("filename=")[1]||`${sinif}.cihaz.wav`;
  const a=document.createElement("a"); a.href=URL.createObjectURL(await r.blob()); a.download=ad.replace(/"/g,"");
  document.body.appendChild(a); a.click(); a.remove();
  say[sinif]++; try{localStorage.setItem("say",JSON.stringify(say))}catch(e){}
  d.textContent="İndirildi: "+a.download;
 }catch(e){ d.textContent="Hata: "+e.message; }
 k.disabled=false; ciz();
};
ciz();
</script></body></html>)HTML";

void wavBaslik(uint8_t* h, uint32_t veriBayt) {
  auto u32 = [&](int o, uint32_t v) { h[o] = v; h[o+1] = v >> 8; h[o+2] = v >> 16; h[o+3] = v >> 24; };
  auto u16 = [&](int o, uint16_t v) { h[o] = v; h[o+1] = v >> 8; };
  memcpy(h, "RIFF", 4); u32(4, 36 + veriBayt); memcpy(h + 8, "WAVEfmt ", 8);
  u32(16, 16); u16(20, 1); u16(22, 1); u32(24, SR); u32(28, SR * 2); u16(32, 2); u16(34, 16);
  memcpy(h + 36, "data", 4); u32(40, veriBayt);
}

void kaydet() {
  String sinif = sunucu.arg("sinif");
  int sure = constrain(sunucu.arg("sure").toInt(), 1, MAX_SN);
  if (sinif != "kapi" && sinif != "bebek" && sinif != "alarm" && sinif != "arka_plan") {
    sunucu.send(400, "text/plain", "gecersiz sinif"); return;
  }
  uint32_t n = SR * sure;
  renk(255, 0, 0);
  // İlk birkaç ms'yi at (mikrofon / DMA artıkları)
  int32_t ham[256];
  i2s.readBytes((char*)ham, sizeof(ham));
  uint32_t i = 0;
  while (i < n) {
    size_t okunan = i2s.readBytes((char*)ham, sizeof(ham)) / 4;
    for (size_t j = 0; j < okunan && i < n; j++) {
      int32_t s = ham[j] >> SES_KAYDIRMA;
      kayit[i++] = (int16_t)constrain(s, -32768, 32767);
    }
  }
  renk(0, 60, 0);

  uint8_t baslik[44];
  wavBaslik(baslik, n * 2);
  String ad = sinif + ".cihaz_" + String((uint32_t)ESP.getEfuseMac() & 0xFFFF, HEX) + "_" + String(++kayitNo) + "_" + String(millis() / 1000) + ".wav";
  sunucu.sendHeader("Content-Disposition", "attachment; filename=\"" + ad + "\"");
  sunucu.sendHeader("Access-Control-Expose-Headers", "Content-Disposition");
  sunucu.setContentLength(44 + n * 2);
  sunucu.send(200, "audio/wav", "");
  sunucu.sendContent((const char*)baslik, 44);
  const uint8_t* p = (const uint8_t*)kayit;
  size_t kalan = n * 2;
  while (kalan) {
    size_t parca = kalan > 4096 ? 4096 : kalan;
    sunucu.sendContent((const char*)p, parca);
    p += parca; kalan -= parca;
  }
  Serial.printf("Kayit: %s (%d sn)\n", ad.c_str(), sure);
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  renk(40, 30, 0);
  kayit = (int16_t*)ps_malloc(SR * MAX_SN * sizeof(int16_t));
  if (!kayit) { Serial.println("PSRAM yok! Tools > PSRAM: OPI PSRAM secin."); while (1) delay(1000); }

  i2s.setPins(I2S_SCK, I2S_WS, -1, I2S_SD);
  if (!i2s.begin(I2S_MODE_STD, SR, I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_MONO, I2S_STD_SLOT_LEFT)) {
    Serial.println("I2S baslatilamadi!"); while (1) delay(1000);
  }

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Wi-Fi baglaniyor");
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println();
  sunucu.on("/", []() { sunucu.send_P(200, "text/html; charset=utf-8", SAYFA); });
  sunucu.on("/kaydet", kaydet);
  sunucu.begin();
  renk(0, 60, 0);
  Serial.println("==============================================");
  Serial.print  ("Tarayicida su adresi ac:  http://");
  Serial.println(WiFi.localIP());
  Serial.println("(Bilgisayar da AYNI Wi-Fi agina bagli olmali)");
  Serial.println("==============================================");
}

void loop() {
  sunucu.handleClient();
  static unsigned long son = 0;
  if (millis() - son > 15000) {
    son = millis();
    Serial.print("Adres: http://"); Serial.println(WiFi.localIP());
  }
}
