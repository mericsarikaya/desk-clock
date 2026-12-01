#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <WiFiClient.h>
#include <ESP8266HTTPClient.h>
#include <ArduinoJson.h>
#include <NTPClient.h>
#include <WiFiUdp.h>
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include <EEPROM.h>
#include <time.h>
#include <math.h>

extern "C" {
  #include "user_interface.h"
  #include "gpio.h"
}

// Wi-Fi Bilgileri
const char* ssid     = "Wifi_Adı";
const char* password = "Wifi_Sifresi";

// Sabit IP Ayarları (sabit IP: DHCP süresini ortadan kaldırır, bağlantı hızlı kurulur)
IPAddress local_IP(192, 168, 1, 200);
IPAddress gateway(192, 168, 1, 1);
IPAddress subnet(255, 255, 255, 0);
IPAddress primaryDNS(8, 8, 8, 8);

// Hava Durumu API Bilgileri
String apiKey = "Weather_App_Api_Key";
String city = "Istanbul";
String countryCode = "TR";

// Pin Tanımlamaları
#define TFT_CS     D8
#define TFT_DC     D3
#define TFT_RST    D4
#define TFT_BLK    D1
#define BUTTON_PIN D2   // D2 = GPIO4
#define BUZZER_PIN D6

// Özel Renk Tanımlamaları
#define RENK_TURUNCU      0xFD20
#define RENK_KOYU_KIRMIZI 0x8000
#define RENK_GRI          0x4208

// Light sleep ayarı: router'ın her kaçıncı DTIM sinyalinde uyanılacağı.
// Büyük değer = daha az güç, ama daha yavaş tepki. Bağlantı kopuyorsa 1 veya 2 yap.
#define LISTEN_INTERVAL 3

Adafruit_ST7735 tft = Adafruit_ST7735(TFT_CS, TFT_DC, TFT_RST);
ESP8266WebServer server(80);

WiFiUDP ntpUDP;
NTPClient timeClient(ntpUDP, "pool.ntp.org", 10800); // GMT+3

// ==========================================
// KRİSTAL (millis) TABANLI ZAMAN TAKİBİ
// ==========================================
uint32_t sonTickMs = 0;
uint32_t calismaSn = 0;
int64_t  epochOfseti = 0;
bool     zamanSenkronlu = false;

// Ekran ve Sayfa Kontrol Değişkenleri
bool ekranAcikMi = false;
int aktifSayfa = 0;
unsigned long acilisZamani = 0;
unsigned long sonSaniyeGuncelleme = 0;
const unsigned long ekranSuresi = 5000; // 5 saniye

// Web Sunucu Değişkenleri
bool webModuAktif = false;
bool webHandlerKayitli = false;
volatile bool webKapatIstegi = false;
unsigned long webModuBaslangic = 0;
const unsigned long webModuSuresi = 120000; // 2 dakika

// Zamanlayıcı Değişkenleri
enum TimerDurum {
  TIMER_HAZIR,
  TIMER_CALISIYOR,
  TIMER_DURAKLATILDI,
  TIMER_AYAR_MODU
};

TimerDurum timerDurum = TIMER_HAZIR;
long timerKayitliSureSn = 1500;
long timerKalanSn = 1500;
long timerHedefSn = 0;
unsigned long timerAyarSonIslemMs = 0;
const unsigned long timerAyarKilitSuresi = 3000;
long sonCizilenTimerSn = -1;

// Arka plan görev zamanlaması (calismaSn tabanlı, NTP'den etkilenmez)
const uint32_t ntpAraligiSn  = 900;   // 15 dk: bağlantı zaten açık olduğu için ucuz
const uint32_t havaAraligiSn = 1800;  // 30 dk
uint32_t sonNtpSn  = 0;
uint32_t sonHavaSn = 0;
bool wifiOncekiBagli = false;
unsigned long sonWifiDenemeMs = 0;
bool alarmCaldiMi = false;

// Anlık Hava Durumu Verileri
float cachedTemp = 0.0;
String cachedMain = "Clear";
bool veriAlindi = false;

// 3 Günlük Tahmin Verileri
struct GunlukTahmin {
  String gunKisa;
  int minTemp;
  int maxTemp;
  String durum;
};
GunlukTahmin tahminler[3];
bool tahminAlindi = false;

// 7 Günlük Plan Verileri (0: Pzt ... 6: Paz)
#define GUN_PLAN_MAKS_KARAKTER 28
String gunlukPlanlar[7] = {"-", "-", "-", "-", "-", "-", "-"};
const char* planGunBasliklari[7] = {"PZT", "SAL", "CAR", "PER", "CUM", "CMT", "PAZ"};
const char* webGunIsimleri[7] = {"Pazartesi", "Sali", "Carsamba", "Persembe", "Cuma", "Cumartesi", "Pazar"};

// Çok Sayfalı Genel Not Verileri
#define MAKS_NOT_SATIR 42
#define SATIR_BASINA_KARAKTER 22
#define SAYFA_BASINA_SATIR 7

String kayitliNot = "Not ve plan eklemek icin butona 2 sn basili tutun.";
String notSatirlari[MAKS_NOT_SATIR];
int toplamNotSatiri = 0;
int toplamNotSayfasi = 1;

const char* gunIsimleri[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
const char* gunKisaIsimleri[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
const char* ayIsimleri[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

// Fonksiyon Prototipleri
void zamanIlerlet();
uint32_t calismaSaniyesiGetir();
time_t gercekEpochGetir();
bool ntpSenkronize();
bool wifiBaglan(unsigned long timeoutMs);
void uykuModunuAyarla();
void agIslemiBasla();
void agIslemiBitir();
void wifiBakimi();
void arkaPlanGorevleri(uint32_t suAnSn);
bool havaDurumuGuncelle();
bool tahminGuncelle();
void ekraniAc();
void ekraniKapat();
void sayfaCiz();
void saatCercevesiCiz();
void saatVerisiniYaz();
void tarihVerisiniYaz();
void havaDurumuCercevesiCiz();
void havaDurumuVerileriniYaz();
void timerSayfasiCiz(bool tamCizim);
void timerHalkaCiz(float oran, uint16_t renk);
void timerBuzzerCal();
void haftalikPlanSayfasiCiz();
void notSatirlariniHazirla();
void notlarSayfasiCiz(int notSayfaNo);
void verileriEepromaYaz();
void verileriEepromdanOku();
void webModunuBaslat();
void webModunuKapat();
void havaIkonuCiz(int cx, int cy, String durum);
void miniHavaIkonuCiz(int cx, int cy, String durum);

// ==========================================
// ZAMAN HESAPLAMA (millis tabanlı, taşmaya dayanıklı)
// ==========================================
void zamanIlerlet() {
  uint32_t simdi = millis();
  while ((uint32_t)(simdi - sonTickMs) >= 1000) {
    sonTickMs += 1000;
    calismaSn++;
  }
}

uint32_t calismaSaniyesiGetir() {
  zamanIlerlet();
  return calismaSn;
}

time_t gercekEpochGetir() {
  zamanIlerlet();
  return (time_t)(epochOfseti + (int64_t)calismaSn);
}

// Wi-Fi bağlıyken çağrılmalı.
bool ntpSenkronize() {
  for (int deneme = 0; deneme < 3; deneme++) {
    if (timeClient.forceUpdate()) {
      zamanIlerlet();
      epochOfseti = (int64_t)timeClient.getEpochTime() - (int64_t)calismaSn;
      zamanSenkronlu = true;
      return true;
    }
    delay(300);
  }
  return false;
}

// ==========================================
// WI-FI VE UYKU YÖNETİMİ
// ==========================================
bool wifiBaglan(unsigned long timeoutMs) {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.config(local_IP, gateway, subnet, primaryDNS);
  WiFi.begin(ssid, password);

  unsigned long bas = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - bas < timeoutMs) {
    delay(200);
  }
  return WiFi.status() == WL_CONNECTED;
}

// Ekran/web kapalıyken gerçek light sleep, aksi halde modem sleep (tepki hızlı kalsın)
void uykuModunuAyarla() {
  if (WiFi.status() != WL_CONNECTED) return;
  if (ekranAcikMi || webModuAktif) {
    WiFi.setSleepMode(WIFI_MODEM_SLEEP);
  } else {
    WiFi.setSleepMode(WIFI_LIGHT_SLEEP, LISTEN_INTERVAL);
  }
}

// Ağ işlemi (NTP/HTTP) sırasında light sleep gecikmesi olmasın
void agIslemiBasla() {
  WiFi.setSleepMode(WIFI_MODEM_SLEEP);
}

void agIslemiBitir() {
  uykuModunuAyarla();
}

// Bağlantı koptuysa (router yeniden başladı vs.) 30 sn'de bir tekrar dene
void wifiBakimi() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!wifiOncekiBagli) {
      wifiOncekiBagli = true;
      uykuModunuAyarla();
    }
  } else {
    wifiOncekiBagli = false;
    if (millis() - sonWifiDenemeMs >= 30000) {
      sonWifiDenemeMs = millis();
      WiFi.reconnect();
    }
  }
}

void arkaPlanGorevleri(uint32_t suAnSn) {
  if (WiFi.status() != WL_CONNECTED) return;

  bool ntpVakti  = (uint32_t)(suAnSn - sonNtpSn)  >= ntpAraligiSn;
  bool havaVakti = (uint32_t)(suAnSn - sonHavaSn) >= havaAraligiSn;
  if (!ntpVakti && !havaVakti) return;

  agIslemiBasla();

  if (ntpVakti) {
    if (ntpSenkronize()) {
      sonNtpSn = calismaSaniyesiGetir();
    } else {
      sonNtpSn = calismaSaniyesiGetir() - ntpAraligiSn + 60; // 60 sn sonra tekrar
    }
  }

  if (havaVakti) {
    bool a = havaDurumuGuncelle();
    bool b = tahminGuncelle();
    if (a && b) {
      sonHavaSn = calismaSaniyesiGetir();
      if (ekranAcikMi && aktifSayfa == 1) sayfaCiz();
    } else {
      sonHavaSn = calismaSaniyesiGetir() - havaAraligiSn + 60;
    }
  }

  agIslemiBitir();
}

void setup() {
  Serial.begin(115200);
  EEPROM.begin(1024);

  sonTickMs = millis();

  pinMode(BUTTON_PIN, INPUT_PULLUP);
  pinMode(TFT_BLK, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, LOW);
  analogWrite(TFT_BLK, 150);

  verileriEepromdanOku();
  notSatirlariniHazirla();

  tft.initR(INITR_BLACKTAB);
  tft.setRotation(1);
  tft.fillScreen(ST7735_BLACK);

  tft.setTextColor(ST7735_WHITE);
  tft.setTextSize(1);
  tft.setCursor(25, 55);
  tft.print("Sistem Baslatiliyor...");

  timeClient.begin();

  if (wifiBaglan(10000)) {
    ntpSenkronize();
    havaDurumuGuncelle();
    tahminGuncelle();
  }

  uint32_t suAn = calismaSaniyesiGetir();
  sonNtpSn  = zamanSenkronlu ? suAn : suAn - ntpAraligiSn + 60;
  sonHavaSn = (veriAlindi && tahminAlindi) ? suAn : suAn - havaAraligiSn + 60;

  // Buton, light sleep'ten uyandırabilsin (LOW seviyede uyandır)
  gpio_pin_wakeup_enable(GPIO_ID_PIN(BUTTON_PIN), GPIO_PIN_INTR_LOLEVEL);

  // Ekranı ve sürücü çipini uykuya al
  analogWrite(TFT_BLK, 0);
  tft.fillScreen(ST7735_BLACK);
  tft.sendCommand(ST77XX_SLPIN);
  ekranAcikMi = false;

  wifiOncekiBagli = (WiFi.status() == WL_CONNECTED);
  uykuModunuAyarla();
}

void loop() {
  // WEB SUNUCU MODU
  if (webModuAktif) {
    server.handleClient();

    if (webKapatIstegi || digitalRead(BUTTON_PIN) == LOW || (millis() - webModuBaslangic >= webModuSuresi)) {
      delay(50);
      while (digitalRead(BUTTON_PIN) == LOW) delay(10);
      webModunuKapat();
    }
    return;
  }

  time_t suAnEpoch = gercekEpochGetir();
  long suAnSn = (long)calismaSaniyesiGetir();

  // ZAMANLAYICI AYAR MODU KİLİDİ
  if (timerDurum == TIMER_AYAR_MODU && (millis() - timerAyarSonIslemMs >= timerAyarKilitSuresi)) {
    timerDurum = TIMER_HAZIR;
    timerKalanSn = timerKayitliSureSn;
    acilisZamani = millis();
    if (ekranAcikMi && aktifSayfa == 2) {
      timerSayfasiCiz(true);
    }
  }

  // ZAMANLAYICI SÜRE KONTROLÜ
  if (timerDurum == TIMER_CALISIYOR) {
    long kalan = timerHedefSn - suAnSn;
    if (kalan <= 0) {
      timerDurum = TIMER_HAZIR;
      timerKalanSn = timerKayitliSureSn;
      aktifSayfa = 2;
      if (!ekranAcikMi) {
        ekraniAc();
      } else {
        acilisZamani = millis();
      }
      timerSayfasiCiz(true);
      timerBuzzerCal();
    } else {
      timerKalanSn = kalan;
    }
  }

  // BUTON KONTROLÜ
  if (digitalRead(BUTTON_PIN) == LOW) {
    delay(35);
    if (digitalRead(BUTTON_PIN) == LOW) {
      unsigned long basmaBaslangic = millis();
      bool uzunBasildi = false;

      while (digitalRead(BUTTON_PIN) == LOW) {
        if (millis() - basmaBaslangic >= 2000) {
          uzunBasildi = true;
          break;
        }
        delay(10);
      }

      if (uzunBasildi) {
        if (ekranAcikMi && aktifSayfa == 2) {
          timerDurum = TIMER_AYAR_MODU;
          timerAyarSonIslemMs = millis();
          acilisZamani = millis();
          timerSayfasiCiz(true);
        } else {
          webModunuBaslat();
        }
        while (digitalRead(BUTTON_PIN) == LOW) delay(10);
      } else {
        int tikSayisi = 1;
        unsigned long birakmaZamani = millis();

        while (millis() - birakmaZamani < 320) {
          if (digitalRead(BUTTON_PIN) == LOW) {
            delay(35);
            if (digitalRead(BUTTON_PIN) == LOW) {
              tikSayisi++;
              while (digitalRead(BUTTON_PIN) == LOW) delay(10);
              birakmaZamani = millis();
              if (tikSayisi >= 3) break;
            }
          }
          delay(10);
        }

        int toplamSayfa = 4 + toplamNotSayfasi;

        if (!ekranAcikMi) {
          aktifSayfa = 0;
          ekraniAc();
          sayfaCiz();
        } else if (aktifSayfa == 2) {
          acilisZamani = millis();

          if (timerDurum == TIMER_AYAR_MODU) {
            timerAyarSonIslemMs = millis();
            if (tikSayisi == 1) {
              timerKayitliSureSn += 300;
              if (timerKayitliSureSn > 10800) timerKayitliSureSn = 10800;
              timerKalanSn = timerKayitliSureSn;
              timerSayfasiCiz(false);
            } else if (tikSayisi >= 2) {
              timerKayitliSureSn -= 300;
              if (timerKayitliSureSn < 300) timerKayitliSureSn = 300;
              timerKalanSn = timerKayitliSureSn;
              timerSayfasiCiz(false);
            }
          } else if (timerDurum == TIMER_HAZIR) {
            if (tikSayisi == 1) {
              aktifSayfa = (aktifSayfa + 1) % toplamSayfa;
              sayfaCiz();
            } else if (tikSayisi >= 2) {
              timerKalanSn = timerKayitliSureSn;
              timerHedefSn = (long)calismaSaniyesiGetir() + timerKalanSn;
              timerDurum = TIMER_CALISIYOR;
              timerSayfasiCiz(true);
            }
          } else if (timerDurum == TIMER_CALISIYOR) {
            if (tikSayisi == 1) {
              aktifSayfa = (aktifSayfa + 1) % toplamSayfa;
              sayfaCiz();
            } else if (tikSayisi >= 2) {
              timerKalanSn = max(0L, timerHedefSn - (long)calismaSaniyesiGetir());
              timerDurum = TIMER_DURAKLATILDI;
              timerSayfasiCiz(true);
            }
          } else if (timerDurum == TIMER_DURAKLATILDI) {
            if (tikSayisi == 1) {
              aktifSayfa = (aktifSayfa + 1) % toplamSayfa;
              sayfaCiz();
            } else if (tikSayisi == 2) {
              timerDurum = TIMER_HAZIR;
              timerKalanSn = timerKayitliSureSn;
              timerSayfasiCiz(true);
            } else if (tikSayisi >= 3) {
              timerHedefSn = (long)calismaSaniyesiGetir() + timerKalanSn;
              timerDurum = TIMER_CALISIYOR;
              timerSayfasiCiz(true);
            }
          }
        } else {
          aktifSayfa = (aktifSayfa + 1) % toplamSayfa;
          acilisZamani = millis();
          sayfaCiz();
        }
      }
    }
  }

  // GÜNLÜK SABİT ALARM (21:19)
  suAnEpoch = gercekEpochGetir();
  struct tm *ptm = gmtime(&suAnEpoch);
  if (ptm->tm_hour == 21 && ptm->tm_min == 19) {
    if (!alarmCaldiMi) {
      tone(BUZZER_PIN, 2000);
      delay(2000);
      noTone(BUZZER_PIN);
      digitalWrite(BUZZER_PIN, LOW);
      alarmCaldiMi = true;
    }
  } else {
    alarmCaldiMi = false;
  }

  // SAATİ / ZAMANLAYICIYI CANLI GÜNCELLE
  if (ekranAcikMi && aktifSayfa == 0) {
    if (millis() - sonSaniyeGuncelleme >= 1000) {
      saatVerisiniYaz();
      sonSaniyeGuncelleme = millis();
    }
  } else if (ekranAcikMi && aktifSayfa == 2 && timerDurum == TIMER_CALISIYOR) {
    if (timerKalanSn != sonCizilenTimerSn) {
      timerSayfasiCiz(false);
    }
  }

  // SÜRE DOLDUYSA EKRANI KAPAT
  if (ekranAcikMi && timerDurum != TIMER_AYAR_MODU && (millis() - acilisZamani >= ekranSuresi)) {
    ekraniKapat();
  }

  // Wi-Fi bakımı + periyodik NTP / hava durumu
  wifiBakimi();
  arkaPlanGorevleri(calismaSaniyesiGetir());

  // Ekran kapalıyken CPU light sleep'e girer (Wi-Fi bağlı + LIGHT_SLEEP modunda)
  if (!ekranAcikMi) {
    delay(20);
  } else {
    delay(10);
  }
}

void ekraniAc() {
  tft.sendCommand(ST77XX_SLPOUT);
  delay(120);
  analogWrite(TFT_BLK, 450);
  acilisZamani = millis();
  ekranAcikMi = true;
  uykuModunuAyarla();   // ekran açıkken modem sleep
}

void ekraniKapat() {
  analogWrite(TFT_BLK, 0);
  tft.fillScreen(ST7735_BLACK);
  tft.sendCommand(ST77XX_SLPIN);
  ekranAcikMi = false;
  aktifSayfa = 0;
  uykuModunuAyarla();   // ekran kapalıyken light sleep
}

void sayfaCiz() {
  tft.fillScreen(ST7735_BLACK);
  if (aktifSayfa == 0) {
    saatCercevesiCiz();
    saatVerisiniYaz();
    tarihVerisiniYaz();
    sonSaniyeGuncelleme = millis();
  } else if (aktifSayfa == 1) {
    havaDurumuCercevesiCiz();
    havaDurumuVerileriniYaz();
  } else if (aktifSayfa == 2) {
    timerSayfasiCiz(true);
  } else if (aktifSayfa == 3) {
    haftalikPlanSayfasiCiz();
  } else {
    notlarSayfasiCiz(aktifSayfa - 4);
  }
}

// ==========================================
// KESİK KÖŞELİ ÇERÇEVE ÇİZİCİ
// ==========================================
void kesikKoseliCerceve(int x, int y, int w, int h, int cut, uint16_t renk) {
  tft.drawLine(x + cut, y, x + w - cut, y, renk);
  tft.drawLine(x + cut, y + h, x + w - cut, y + h, renk);
  tft.drawLine(x, y + cut, x, y + h - cut, renk);
  tft.drawLine(x + w, y + cut, x + w, y + h - cut, renk);

  tft.drawLine(x, y + cut, x + cut, y, renk);
  tft.drawLine(x + w - cut, y, x + w, y + cut, renk);
  tft.drawLine(x, y + h - cut, x + cut, y + h, renk);
  tft.drawLine(x + w - cut, y + h, x + w, y + h - cut, renk);
}

// ==========================================
// SAYFA 0: SAAT & TARİH
// ==========================================
void saatCercevesiCiz() {
  kesikKoseliCerceve(4, 7, 152, 117, 6, ST7735_RED);
  kesikKoseliCerceve(7, 10, 146, 111, 5, RENK_KOYU_KIRMIZI);

  tft.drawFastHLine(16, 7, 26, ST7735_WHITE);
  tft.drawFastHLine(118, 7, 26, ST7735_WHITE);
}

void saatVerisiniYaz() {
  time_t suAnEpoch = gercekEpochGetir();
  struct tm *ptm = gmtime(&suAnEpoch);

  char saatBuf[3], dkBuf[3], snBuf[3];
  sprintf(saatBuf, "%02d", ptm->tm_hour);
  sprintf(dkBuf,   "%02d", ptm->tm_min);
  sprintf(snBuf,   "%02d", ptm->tm_sec);

  tft.setTextSize(3);
  tft.setTextColor(ST7735_WHITE, ST7735_BLACK);

  tft.setCursor(13, 35);
  tft.print(saatBuf);
  tft.setCursor(47, 35);
  tft.print(":");
  tft.setCursor(63, 35);
  tft.print(dkBuf);
  tft.setCursor(97, 35);
  tft.print(":");
  tft.setCursor(113, 35);
  tft.print(snBuf);
}

void tarihVerisiniYaz() {
  time_t suAnEpoch = gercekEpochGetir();
  struct tm *ptm = gmtime(&suAnEpoch);

  int gunHafta = ptm->tm_wday;
  int gunAy = ptm->tm_mday;
  int ay = ptm->tm_mon;
  int yil = ptm->tm_year + 1900;

  String gunStr = String(gunIsimleri[gunHafta]);
  tft.setTextSize(2);
  tft.setTextColor(ST7735_CYAN, ST7735_BLACK);
  int gunX = (160 - (gunStr.length() * 12)) / 2;
  tft.setCursor(gunX, 70);
  tft.print(gunStr);

  String tarihStr = String(gunAy) + " " + String(ayIsimleri[ay]) + " " + String(yil);
  tft.setTextSize(2);
  tft.setTextColor(ST7735_RED, ST7735_BLACK);
  int tarihX = (160 - (tarihStr.length() * 12)) / 2;
  tft.setCursor(tarihX, 95);
  tft.print(tarihStr);
}

// ==========================================
// SAYFA 1: HAVA DURUMU
// ==========================================
void havaDurumuCercevesiCiz() {
  kesikKoseliCerceve(4, 7, 74, 117, 5, ST7735_RED);
  kesikKoseliCerceve(7, 10, 68, 111, 4, RENK_KOYU_KIRMIZI);
  tft.drawFastHLine(14, 7, 18, ST7735_WHITE);
  tft.drawFastHLine(48, 7, 18, ST7735_WHITE);

  kesikKoseliCerceve(82, 7, 74, 117, 5, ST7735_RED);
  kesikKoseliCerceve(85, 10, 68, 111, 4, RENK_KOYU_KIRMIZI);
  tft.drawFastHLine(92, 7, 18, ST7735_WHITE);
  tft.drawFastHLine(126, 7, 18, ST7735_WHITE);
}

void havaDurumuVerileriniYaz() {
  havaIkonuCiz(41, 42, cachedMain);

  if (veriAlindi) {
    String tempStr = String(cachedTemp, 1);
    tft.setTextSize(2);
    tft.setTextColor(ST7735_WHITE, ST7735_BLACK);

    int toplamGenislik = (tempStr.length() * 12) + 8;
    int baslangicX = 4 + (74 - toplamGenislik) / 2;

    tft.setCursor(baslangicX, 88);
    tft.print(tempStr);
    tft.setTextSize(1);
    tft.setTextColor(RENK_TURUNCU, ST7735_BLACK);
    tft.print(" C");
  } else {
    tft.setTextSize(2);
    tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
    tft.setCursor(17, 88);
    tft.print("--.-");
  }

  if (!tahminAlindi) {
    tft.setTextSize(1);
    tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
    tft.setCursor(96, 60);
    tft.print("NO DATA");
    return;
  }

  int satirY[3] = {20, 52, 84};

  for (int i = 0; i < 3; i++) {
    int y = satirY[i];

    tft.setTextSize(1);
    tft.setTextColor(ST7735_CYAN, ST7735_BLACK);
    tft.setCursor(89, y);
    tft.print(tahminler[i].gunKisa);

    miniHavaIkonuCiz(137, y + 6, tahminler[i].durum);

    tft.setTextSize(1);
    tft.setCursor(89, y + 12);
    tft.setTextColor(RENK_TURUNCU, ST7735_BLACK);
    tft.print(String(tahminler[i].maxTemp));
    tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
    tft.print("/");
    tft.setTextColor(0x5DFF, ST7735_BLACK);
    tft.print(String(tahminler[i].minTemp));

    if (i < 2) {
      tft.drawFastHLine(90, y + 25, 58, RENK_KOYU_KIRMIZI);
    }
  }
}

// ==========================================
// SAYFA 2: ZAMANLAYICI
// ==========================================
void timerHalkaCiz(float oran, uint16_t aktifRenk) {
  int cx = 80;
  int cy = 65;
  int rDis = 44;
  int rIc  = 39;

  if (oran < 0.0f) oran = 0.0f;
  if (oran > 1.0f) oran = 1.0f;

  int aktifAci = (int)(oran * 360.0f);

  for (int aci = 0; aci < 360; aci += 2) {
    float rad = (aci - 90) * 0.0174532925f;
    float cosA = cos(rad);
    float sinA = sin(rad);

    int x1 = cx + (int)(rIc * cosA);
    int y1 = cy + (int)(rIc * sinA);
    int x2 = cx + (int)(rDis * cosA);
    int y2 = cy + (int)(rDis * sinA);

    uint16_t renk = (aci <= aktifAci) ? aktifRenk : RENK_GRI;
    tft.drawLine(x1, y1, x2, y2, renk);
  }
}

void timerSayfasiCiz(bool tamCizim) {
  if (tamCizim) {
    kesikKoseliCerceve(4, 7, 152, 117, 6, ST7735_RED);
    kesikKoseliCerceve(7, 10, 146, 111, 5, RENK_KOYU_KIRMIZI);
    tft.drawFastHLine(16, 7, 26, ST7735_WHITE);
    tft.drawFastHLine(118, 7, 26, ST7735_WHITE);
  }

  long gosterilecekSn = (timerDurum == TIMER_AYAR_MODU || timerDurum == TIMER_HAZIR)
                        ? timerKayitliSureSn
                        : timerKalanSn;
  if (gosterilecekSn < 0) gosterilecekSn = 0;

  float oran = (timerKayitliSureSn > 0)
               ? ((float)gosterilecekSn / (float)timerKayitliSureSn)
               : 1.0f;

  uint16_t halkaRenk = ST7735_CYAN;
  uint16_t yaziRenk  = ST7735_WHITE;

  if (timerDurum == TIMER_AYAR_MODU) {
    halkaRenk = ST7735_YELLOW;
    yaziRenk  = ST7735_YELLOW;
  } else if (timerDurum == TIMER_DURAKLATILDI) {
    halkaRenk = RENK_TURUNCU;
    yaziRenk  = RENK_TURUNCU;
  } else if (timerDurum == TIMER_CALISIYOR) {
    halkaRenk = ST7735_GREEN;
    yaziRenk  = ST7735_WHITE;
  }

  timerHalkaCiz(oran, halkaRenk);

  int toplamDk = gosterilecekSn / 60;
  int kalanSn  = gosterilecekSn % 60;

  char sureBuf[8];
  sprintf(sureBuf, "%02d:%02d", toplamDk, kalanSn);

  tft.setTextSize(2);
  tft.setTextColor(yaziRenk, ST7735_BLACK);
  int yaziGenislik = strlen(sureBuf) * 12;
  int yaziX = 80 - (yaziGenislik / 2);
  tft.setCursor(yaziX, 58);
  tft.print(sureBuf);

  sonCizilenTimerSn = timerKalanSn;
}

void timerBuzzerCal() {
  for (int i = 0; i < 3; i++) {
    tone(BUZZER_PIN, 2200);
    delay(250);
    noTone(BUZZER_PIN);
    delay(150);
  }
  digitalWrite(BUZZER_PIN, LOW);
}

// ==========================================
// SAYFA 3: HAFTALIK PLAN
// ==========================================
void gunKutusuCiz(int gunIdx, int x, int y, int w, int h, bool bugunMu) {
  uint16_t cerceveRenk = bugunMu ? RENK_TURUNCU : ST7735_RED;
  uint16_t baslikRenk  = bugunMu ? ST7735_YELLOW : ST7735_CYAN;

  kesikKoseliCerceve(x, y, w, h, 3, cerceveRenk);

  String baslik = String(planGunBasliklari[gunIdx]);
  tft.setTextSize(1);
  tft.setTextColor(baslikRenk, ST7735_BLACK);
  int baslikX = x + (w - (baslik.length() * 6)) / 2;
  tft.setCursor(baslikX, y + 4);
  tft.print(baslik);

  tft.drawFastHLine(x + 3, y + 13, w - 6, bugunMu ? RENK_TURUNCU : RENK_KOYU_KIRMIZI);

  String metin = gunlukPlanlar[gunIdx];
  metin.trim();
  if (metin.length() == 0) metin = "-";

  int maksKarakter = (w - 6) / 6;
  int maksSatir = 4;
  int satir = 0;
  int pos = 0;

  tft.setTextColor(ST7735_WHITE, ST7735_BLACK);

  while (pos < (int)metin.length() && satir < maksSatir) {
    while (pos < (int)metin.length() && metin[pos] == ' ') pos++;
    if (pos >= (int)metin.length()) break;

    int kalan = metin.length() - pos;
    String parca = "";

    if (kalan <= maksKarakter) {
      parca = metin.substring(pos);
      pos = metin.length();
    } else {
      int bosluk = -1;
      for (int k = pos + maksKarakter; k > pos; k--) {
        if (metin[k] == ' ') {
          bosluk = k;
          break;
        }
      }
      if (bosluk != -1) {
        parca = metin.substring(pos, bosluk);
        pos = bosluk + 1;
      } else {
        parca = metin.substring(pos, pos + maksKarakter);
        pos += maksKarakter;
      }
    }

    int yaziX = (parca == "-") ? (x + (w - 6) / 2) : (x + 3);
    tft.setCursor(yaziX, y + 17 + (satir * 9));
    tft.print(parca);
    satir++;
  }
}

void haftalikPlanSayfasiCiz() {
  time_t suAnEpoch = gercekEpochGetir();
  struct tm *ptm = gmtime(&suAnEpoch);
  int bugunPztBazli = (ptm->tm_wday + 6) % 7;

  int ustW = 36;
  int ustH = 56;
  int ustY = 5;
  int ustX[4] = {3, 42, 81, 120};

  for (int i = 0; i < 4; i++) {
    gunKutusuCiz(i, ustX[i], ustY, ustW, ustH, (i == bugunPztBazli));
  }

  int altW = 48;
  int altH = 56;
  int altY = 66;
  int altX[3] = {5, 56, 107};

  for (int i = 0; i < 3; i++) {
    int gunIdx = 4 + i;
    gunKutusuCiz(gunIdx, altX[i], altY, altW, altH, (gunIdx == bugunPztBazli));
  }
}

// ==========================================
// SAYFA 4+: NOTLAR
// ==========================================
void notSatirlariniHazirla() {
  for (int i = 0; i < MAKS_NOT_SATIR; i++) {
    notSatirlari[i] = "";
  }
  toplamNotSatiri = 0;

  String metin = kayitliNot;
  metin.replace("\r", "");

  int baslangic = 0;
  int uzunluk = metin.length();

  while (baslangic < uzunluk && toplamNotSatiri < MAKS_NOT_SATIR) {
    int yeniSatirIndex = metin.indexOf('\n', baslangic);
    int paragrafSonu = (yeniSatirIndex != -1) ? yeniSatirIndex : uzunluk;
    String paragraf = metin.substring(baslangic, paragrafSonu);

    if (paragraf.length() == 0) {
      notSatirlari[toplamNotSatiri++] = "";
    } else {
      int pPos = 0;
      while (pPos < (int)paragraf.length() && toplamNotSatiri < MAKS_NOT_SATIR) {
        while (pPos < (int)paragraf.length() && paragraf[pPos] == ' ') {
          pPos++;
        }
        if (pPos >= (int)paragraf.length()) break;

        int kalan = paragraf.length() - pPos;
        if (kalan <= SATIR_BASINA_KARAKTER) {
          notSatirlari[toplamNotSatiri++] = paragraf.substring(pPos);
          break;
        }

        int kesmeNoktasi = -1;
        for (int k = pPos + SATIR_BASINA_KARAKTER; k > pPos; k--) {
          if (paragraf[k] == ' ') {
            kesmeNoktasi = k;
            break;
          }
        }

        if (kesmeNoktasi != -1) {
          notSatirlari[toplamNotSatiri++] = paragraf.substring(pPos, kesmeNoktasi);
          pPos = kesmeNoktasi + 1;
        } else {
          notSatirlari[toplamNotSatiri++] = paragraf.substring(pPos, pPos + SATIR_BASINA_KARAKTER);
          pPos += SATIR_BASINA_KARAKTER;
        }
      }
    }

    if (yeniSatirIndex == -1) break;
    baslangic = yeniSatirIndex + 1;
  }

  if (toplamNotSatiri == 0) toplamNotSatiri = 1;
  toplamNotSayfasi = (toplamNotSatiri + SAYFA_BASINA_SATIR - 1) / SAYFA_BASINA_SATIR;
}

void notlarSayfasiCiz(int notSayfaNo) {
  kesikKoseliCerceve(4, 7, 152, 117, 6, ST7735_RED);
  kesikKoseliCerceve(7, 10, 146, 111, 5, RENK_KOYU_KIRMIZI);
  tft.drawFastHLine(16, 7, 26, ST7735_WHITE);
  tft.drawFastHLine(118, 7, 26, ST7735_WHITE);

  tft.setTextSize(1);
  tft.setTextColor(RENK_TURUNCU, ST7735_BLACK);
  tft.setCursor(16, 16);
  tft.print("NOTLARIM");

  if (toplamNotSayfasi > 1) {
    String sayfaBilgi = String(notSayfaNo + 1) + "/" + String(toplamNotSayfasi);
    tft.setTextColor(ST7735_CYAN, ST7735_BLACK);
    tft.setCursor(144 - (sayfaBilgi.length() * 6), 16);
    tft.print(sayfaBilgi);
  }

  tft.drawFastHLine(14, 27, 132, RENK_KOYU_KIRMIZI);

  tft.setTextSize(1);
  tft.setTextColor(ST7735_WHITE, ST7735_BLACK);

  int baslangicSatir = notSayfaNo * SAYFA_BASINA_SATIR;
  for (int i = 0; i < SAYFA_BASINA_SATIR; i++) {
    int hedefIndex = baslangicSatir + i;
    if (hedefIndex >= toplamNotSatiri) break;

    tft.setCursor(14, 33 + (i * 11));
    tft.print(notSatirlari[hedefIndex]);
  }
}

// ==========================================
// EEPROM VE WEB SUNUCU
// ==========================================
void verileriEepromaYaz() {
  EEPROM.write(0, 0xCC);
  int adres = 1;

  for (int g = 0; g < 7; g++) {
    String p = gunlukPlanlar[g];
    if (p.length() > GUN_PLAN_MAKS_KARAKTER) {
      p = p.substring(0, GUN_PLAN_MAKS_KARAKTER);
    }
    int len = p.length();
    EEPROM.write(adres++, len);
    for (int i = 0; i < len; i++) {
      EEPROM.write(adres++, p[i]);
    }
  }

  String n = kayitliNot;
  if (n.length() > 500) n = n.substring(0, 500);
  int nLen = n.length();
  EEPROM.write(adres++, (nLen >> 8) & 0xFF);
  EEPROM.write(adres++, nLen & 0xFF);
  for (int i = 0; i < nLen; i++) {
    EEPROM.write(adres++, n[i]);
  }

  EEPROM.commit();
}

void verileriEepromdanOku() {
  if (EEPROM.read(0) != 0xCC) return;
  int adres = 1;

  for (int g = 0; g < 7; g++) {
    int len = EEPROM.read(adres++);
    if (len < 0 || len > GUN_PLAN_MAKS_KARAKTER) return;
    String p = "";
    for (int i = 0; i < len; i++) {
      p += char(EEPROM.read(adres++));
    }
    gunlukPlanlar[g] = (p.length() > 0) ? p : "-";
  }

  int nLen = (EEPROM.read(adres) << 8) | EEPROM.read(adres + 1);
  adres += 2;
  if (nLen > 0 && nLen <= 500) {
    String okunanNot = "";
    for (int i = 0; i < nLen; i++) {
      okunanNot += char(EEPROM.read(adres++));
    }
    kayitliNot = okunanNot;
  }
}

String turkceKarakterDuzelt(String str) {
  str.replace("ğ", "g"); str.replace("Ğ", "G");
  str.replace("ü", "u"); str.replace("Ü", "U");
  str.replace("ş", "s"); str.replace("Ş", "S");
  str.replace("ı", "i"); str.replace("İ", "I");
  str.replace("ö", "o"); str.replace("Ö", "O");
  str.replace("ç", "c"); str.replace("Ç", "C");
  return str;
}

void webModunuBaslat() {
  tft.sendCommand(ST77XX_SLPOUT);
  delay(120);
  analogWrite(TFT_BLK, 450);
  ekranAcikMi = true;
  webModuAktif = true;
  webKapatIstegi = false;
  webModuBaslangic = millis();
  uykuModunuAyarla();   // web modunda modem sleep (HTTP isteği kaçmasın)

  tft.fillScreen(ST7735_BLACK);
  kesikKoseliCerceve(4, 7, 152, 117, 6, ST7735_CYAN);
  tft.setTextSize(1);
  tft.setTextColor(ST7735_CYAN, ST7735_BLACK);
  tft.setCursor(16, 22);
  tft.print("NOT & PLAN DUZENLE");

  // Wi-Fi zaten bağlı olmalı; değilse kısa süre bekle
  if (WiFi.status() != WL_CONNECTED) {
    tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
    tft.setCursor(16, 42);
    tft.print("Wi-Fi Baglaniyor...");
    WiFi.reconnect();
    unsigned long bas = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - bas < 10000) {
      delay(200);
    }
  }

  if (WiFi.status() != WL_CONNECTED) {
    tft.setCursor(16, 62);
    tft.setTextColor(ST7735_RED, ST7735_BLACK);
    tft.print("Baglanti Hatasi!");
    delay(1500);
    webModunuKapat();
    return;
  }

  // Bağlantı zaten açık: saati bedavaya senkronize et
  if (ntpSenkronize()) {
    sonNtpSn = calismaSaniyesiGetir();
  }

  if (!webHandlerKayitli) {
    webHandlerKayitli = true;

    server.on("/", HTTP_GET, []() {
      String html = "<!DOCTYPE html><html><head><meta charset='UTF-8'>";
      html += "<meta name='viewport' content='width=device-width, initial-scale=1.0'>";
      html += "<title>Masa Saati Panel</title>";
      html += "<style>body{background:#111;color:#fff;font-family:sans-serif;padding:16px;max-width:440px;margin:auto;}";
      html += "h2{color:#ff4444;margin:14px 0 8px;font-size:18px;border-bottom:1px solid #400;padding-bottom:4px;}";
      html += "textarea{width:100%;height:110px;background:#222;color:#fff;border:1px solid #800000;border-radius:8px;padding:10px;font-size:15px;box-sizing:border-box;}";
      html += "textarea:focus,input:focus{outline:none;border-color:#ff4444;}";
      html += ".row{display:flex;align-items:center;margin-bottom:8px;gap:8px;}";
      html += "label{width:95px;color:#00e5ff;font-weight:bold;font-size:14px;}";
      html += "input{flex:1;background:#222;color:#fff;border:1px solid #800000;border-radius:6px;padding:8px 10px;font-size:14px;}";
      html += "button{width:100%;padding:14px;margin-top:16px;background:#ff4444;color:#fff;border:none;border-radius:8px;font-size:16px;font-weight:bold;cursor:pointer;}</style></head><body>";
      html += "<form action='/kaydet' method='POST'>";

      html += "<h2>Notlarim (Cok Sayfali)</h2>";
      html += "<textarea name='not' maxlength='500' placeholder='Genel notlarinizi yazin...'>" + kayitliNot + "</textarea>";

      html += "<h2>Haftalik Planim (4+3 Kutu)</h2>";
      for (int g = 0; g < 7; g++) {
        String deger = (gunlukPlanlar[g] == "-") ? "" : gunlukPlanlar[g];
        html += "<div class='row'><label>" + String(webGunIsimleri[g]) + "</label>";
        html += "<input type='text' name='g" + String(g) + "' maxlength='28' placeholder='Bos' value='" + deger + "'></div>";
      }

      html += "<button type='submit'>Hepsini Kaydet & Ekrana Gonder</button>";
      html += "</form></body></html>";
      server.send(200, "text/html", html);
    });

    server.on("/kaydet", HTTP_POST, []() {
      if (server.hasArg("not")) {
        String gelenNot = server.arg("not");
        gelenNot = turkceKarakterDuzelt(gelenNot);
        kayitliNot = gelenNot;
        notSatirlariniHazirla();
      }

      for (int g = 0; g < 7; g++) {
        String alanAdi = "g" + String(g);
        if (server.hasArg(alanAdi)) {
          String gelen = server.arg(alanAdi);
          gelen.trim();
          gelen = turkceKarakterDuzelt(gelen);
          gunlukPlanlar[g] = (gelen.length() > 0) ? gelen : "-";
        }
      }

      verileriEepromaYaz();

      String yanit = "<!DOCTYPE html><html><head><meta charset='UTF-8'><meta name='viewport' content='width=device-width, initial-scale=1.0'>";
      yanit += "<style>body{background:#111;color:#0f0;font-family:sans-serif;text-align:center;padding-top:50px;}</style></head>";
      yanit += "<body><h2>Notlar & Plan Kaydedildi!</h2><p>Cihaz ekraninda gosteriliyor...</p></body></html>";
      server.send(200, "text/html", yanit);
      webKapatIstegi = true;   // sunucuyu handler içinde değil, loop içinde kapat
    });
  }

  server.begin();

  tft.fillRect(12, 38, 136, 75, ST7735_BLACK);
  tft.setTextColor(ST7735_WHITE, ST7735_BLACK);
  tft.setCursor(16, 42);
  tft.print("Tarayicidan girin:");
  tft.setTextColor(ST7735_GREEN, ST7735_BLACK);
  tft.setCursor(16, 60);
  tft.print("http://");
  tft.print(WiFi.localIP().toString());
  tft.setTextColor(RENK_TURUNCU, ST7735_BLACK);
  tft.setCursor(16, 85);
  tft.print("Cikmak icin bas...");
}

void webModunuKapat() {
  server.stop();       // Wi-Fi'ı KAPATMA: light sleep için bağlı kalmalı
  webModuAktif = false;
  webKapatIstegi = false;
  aktifSayfa = 3;
  ekraniAc();
  sayfaCiz();
}

// ==========================================
// HAVA DURUMU İKONLARI
// ==========================================
void bulutCiz(int cx, int cy, uint16_t renk) {
  tft.fillCircle(cx - 8, cy + 4, 8, renk);
  tft.fillCircle(cx + 1, cy, 10, renk);
  tft.fillCircle(cx + 10, cy + 5, 7, renk);
  tft.fillRect(cx - 8, cy + 4, 19, 9, renk);
}

void gunesCiz(int sx, int sy, int r) {
  tft.fillCircle(sx, sy, r, ST7735_YELLOW);
  tft.drawLine(sx, sy - r - 6, sx, sy - r - 2, ST7735_YELLOW);
  tft.drawLine(sx - r - 6, sy, sx - r - 2, sy, ST7735_YELLOW);
  tft.drawLine(sx + r + 2, sy, sx + r + 6, sy, ST7735_YELLOW);
  tft.drawLine(sx - r - 4, sy - r - 4, sx - r - 1, sy - r - 1, ST7735_YELLOW);
  tft.drawLine(sx + r + 1, sy - r - 1, sx + r + 4, sy - r - 4, ST7735_YELLOW);
}

void havaIkonuCiz(int cx, int cy, String durum) {
  if (durum == "Clear") {
    gunesCiz(cx, cy + 2, 12);
    tft.drawLine(cx, cy + 16, cx, cy + 20, ST7735_YELLOW);
  }
  else if (durum == "Clouds") {
    gunesCiz(cx - 4, cy - 4, 10);
    bulutCiz(cx + 2, cy + 4, ST7735_WHITE);
  }
  else if (durum == "Rain" || durum == "Drizzle" || durum == "Thunderstorm") {
    bulutCiz(cx, cy - 2, 0xCE79);
    tft.drawLine(cx - 6, cy + 12, cx - 9, cy + 18, ST7735_CYAN);
    tft.drawLine(cx + 1, cy + 12, cx - 2, cy + 18, ST7735_CYAN);
    tft.drawLine(cx + 8, cy + 12, cx + 5, cy + 18, ST7735_CYAN);
  }
  else if (durum == "Snow") {
    bulutCiz(cx, cy - 2, ST7735_WHITE);
    tft.fillCircle(cx - 6, cy + 15, 2, ST7735_CYAN);
    tft.fillCircle(cx + 2, cy + 17, 2, ST7735_CYAN);
    tft.fillCircle(cx + 9, cy + 14, 2, ST7735_CYAN);
  }
  else {
    bulutCiz(cx, cy - 2, 0xCE79);
    tft.drawFastHLine(cx - 10, cy + 13, 20, ST7735_CYAN);
    tft.drawFastHLine(cx - 8, cy + 17, 16, ST7735_CYAN);
  }
}

void miniBulutCiz(int cx, int cy, uint16_t renk) {
  tft.fillCircle(cx - 4, cy + 2, 4, renk);
  tft.fillCircle(cx, cy, 5, renk);
  tft.fillCircle(cx + 5, cy + 2, 3, renk);
  tft.fillRect(cx - 4, cy + 2, 10, 4, renk);
}

void miniHavaIkonuCiz(int cx, int cy, String durum) {
  if (durum == "Clear") {
    tft.fillCircle(cx, cy, 5, ST7735_YELLOW);
    tft.drawLine(cx, cy - 8, cx, cy - 6, ST7735_YELLOW);
    tft.drawLine(cx, cy + 6, cx, cy + 8, ST7735_YELLOW);
    tft.drawLine(cx - 8, cy, cx - 6, cy, ST7735_YELLOW);
    tft.drawLine(cx + 6, cy, cx + 8, cy, ST7735_YELLOW);
  }
  else if (durum == "Clouds") {
    tft.fillCircle(cx - 3, cy - 2, 4, ST7735_YELLOW);
    miniBulutCiz(cx + 1, cy + 1, ST7735_WHITE);
  }
  else if (durum == "Rain" || durum == "Drizzle" || durum == "Thunderstorm") {
    miniBulutCiz(cx, cy - 2, 0xCE79);
    tft.drawLine(cx - 3, cy + 5, cx - 5, cy + 8, ST7735_CYAN);
    tft.drawLine(cx + 1, cy + 5, cx - 1, cy + 8, ST7735_CYAN);
    tft.drawLine(cx + 5, cy + 5, cx + 3, cy + 8, ST7735_CYAN);
  }
  else if (durum == "Snow") {
    miniBulutCiz(cx, cy - 2, ST7735_WHITE);
    tft.drawPixel(cx - 3, cy + 6, ST7735_CYAN);
    tft.drawPixel(cx + 1, cy + 7, ST7735_CYAN);
    tft.drawPixel(cx + 5, cy + 6, ST7735_CYAN);
  }
  else {
    miniBulutCiz(cx, cy - 2, 0xCE79);
    tft.drawFastHLine(cx - 5, cy + 6, 10, ST7735_CYAN);
  }
}

// ==========================================
// API İŞLEMLERİ
// ==========================================
bool havaDurumuGuncelle() {
  bool sonuc = false;
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClient client;
    HTTPClient http;
    String url = "http://api.openweathermap.org/data/2.5/weather?q=" + city + "," + countryCode + "&units=metric&appid=" + apiKey;

    http.begin(client, url);
    http.setTimeout(5000);
    int httpCode = http.GET();

    if (httpCode == 200) {
      String payload = http.getString();
      DynamicJsonDocument doc(1024);
      DeserializationError error = deserializeJson(doc, payload);

      if (!error) {
        cachedTemp = doc["main"]["temp"];
        cachedMain = doc["weather"][0]["main"].as<String>();
        veriAlindi = true;
        sonuc = true;
      }
    }
    http.end();
  }
  return sonuc;
}

bool tahminGuncelle() {
  bool sonuc = false;
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClient client;
    HTTPClient http;
    String url = "http://api.openweathermap.org/data/2.5/forecast?q=" + city + "," + countryCode + "&units=metric&cnt=32&appid=" + apiKey;

    http.begin(client, url);
    http.setTimeout(6000);
    int httpCode = http.GET();

    if (httpCode == 200) {
      StaticJsonDocument<256> filter;
      filter["list"][0]["dt"] = true;
      filter["list"][0]["dt_txt"] = true;
      filter["list"][0]["main"]["temp_min"] = true;
      filter["list"][0]["main"]["temp_max"] = true;
      filter["list"][0]["weather"][0]["main"] = true;

      DynamicJsonDocument doc(4096);
      DeserializationError error = deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));

      if (!error) {
        time_t simdi = gercekEpochGetir();
        struct tm *ptmSimdi = gmtime(&simdi);
        char bugunStr[11];
        sprintf(bugunStr, "%04d-%02d-%02d", ptmSimdi->tm_year + 1900, ptmSimdi->tm_mon + 1, ptmSimdi->tm_mday);
        String bugunTarih = String(bugunStr);

        String bulunanGunler[3] = {"", "", ""};
        float gunMin[3] = {999.0, 999.0, 999.0};
        float gunMax[3] = {-999.0, -999.0, -999.0};
        String gunDurum[3] = {"Clear", "Clear", "Clear"};
        String gunAd[3] = {"---", "---", "---"};

        JsonArray list = doc["list"].as<JsonArray>();
        for (JsonObject item : list) {
          String dtTxt = item["dt_txt"].as<String>();
          String tarih = dtTxt.substring(0, 10);
          String saat = dtTxt.substring(11, 13);

          if (tarih == bugunTarih) continue;

          int gunIdx = -1;
          for (int k = 0; k < 3; k++) {
            if (bulunanGunler[k] == tarih) {
              gunIdx = k;
              break;
            } else if (bulunanGunler[k] == "") {
              bulunanGunler[k] = tarih;
              gunIdx = k;
              time_t itemEpoch = item["dt"].as<time_t>() + 10800;
              struct tm *ptmItem = gmtime(&itemEpoch);
              gunAd[k] = String(gunKisaIsimleri[ptmItem->tm_wday]);
              break;
            }
          }

          if (gunIdx == -1) break;

          float tMin = item["main"]["temp_min"];
          float tMax = item["main"]["temp_max"];
          if (tMin < gunMin[gunIdx]) gunMin[gunIdx] = tMin;
          if (tMax > gunMax[gunIdx]) gunMax[gunIdx] = tMax;

          if (saat == "12" || saat == "15" || gunDurum[gunIdx] == "Clear") {
            gunDurum[gunIdx] = item["weather"][0]["main"].as<String>();
          }
        }

        if (bulunanGunler[2] != "") {
          for (int i = 0; i < 3; i++) {
            tahminler[i].gunKisa = gunAd[i];
            tahminler[i].minTemp = round(gunMin[i]);
            tahminler[i].maxTemp = round(gunMax[i]);
            tahminler[i].durum = gunDurum[i];
          }
          tahminAlindi = true;
          sonuc = true;
        }
      }
    }
    http.end();
  }
  return sonuc;
}