# ESP8266 Akıllı Masa Saati & Bilgi Ekranı

ESP8266 (NodeMCU) ve 1.8 inç ST7735 renkli TFT ekran kullanılarak geliştirilmiş; düşük güç tüketimli masa saati, hava durumu istasyonu, zamanlayıcı ve yerel web arayüzü destekli kişisel planlayıcı projesidir.

<p align="center">
  <img src="images/clock.jpg" width="420" alt="Genel Görünüm">
</p>

---

## Özellikler

- **Saat & Tarih (Sayfa 0):** NTP (`pool.ntp.org`, GMT+3) üzerinden senkronize edilir; taşmaya dayanıklı `millis()` tabanlı zaman takibi ile kesintisiz çalışır.
- **Hava Durumu & 3 Günlük Tahmin (Sayfa 1):** OpenWeatherMap API üzerinden anlık sıcaklık ve 3 günlük en yüksek/en düşük sıcaklık tahminlerini özel çizilmiş vektör ikonlarla gösterir.
- **Zamanlayıcı / Pomodoro (Sayfa 2):** Dairesel ilerleme halkasına sahip geri sayım sayacıdır (varsayılan 25 dk, 5–180 dk arası ayarlanabilir). Süre dolduğunda ekranı otomatik uyandırır ve buzzer ile sesli uyarı verir.
- **Haftalık Plan (Sayfa 3):** Pazartesi–Pazar günlerini 4+3 kutu düzeninde listeler ve o günün kutusunu otomatik olarak vurgular.
- **Çok Sayfalı Notlar (Sayfa 4+):** Uzun metinleri kelime bütünlüğünü bozmadan otomatik satır ve sayfa bölmelerine ayırarak gösterir.
- **Yerel Web Paneli (EEPROM Kayıtlı):** Herhangi bir harici sunucu veya uygulama gerektirmeden, aynı Wi-Fi ağındaki telefon/bilgisayar tarayıcısından (`http://192.168.1.200`) not ve haftalık plan düzenlemeye olanak tanır. Veriler EEPROM'da saklanır.
- **Günlük Sabit Alarm:** Her gün belirlenen saatte (kodda `21:19`) buzzer üzerinden sesli hatırlatma yapar.
- **Düşük Güç Tüketimi (Light Sleep):** Ekran 5 saniye işlem yapılmadığında arka ışığı ve sürücü çipini (`ST77XX_SLPIN`) kapatır; işlemci `WIFI_LIGHT_SLEEP` (`LISTEN_INTERVAL = 3`) moduna geçer. Tek buton üzerinden GPIO kesmesi ile anında uyanır.

---

## Arayüz ve Ekran Görüntüleri

| Saat & Tarih | Hava Durumu | Zamanlayıcı |
| :---: | :---: | :---: |
| ![Saat](images/clock.jpg) | ![Hava Durumu](images/weather.jpg) | ![Zamanlayıcı](images/timer.jpg) |

| Haftalık Plan | Notlar | Web Arayüzü |
| :---: | :---: | :---: |
| ![Haftalık Plan](images/week_plan.jpg) | ![Notlar](images/notes.jpg) | ![Web Panel](images/web.jpg) |

---

## Donanım ve Bağlantı Şeması

- **Mikrodenetleyici:** ESP8266 (NodeMCU v2 / v3)
- **Ekran:** 1.8" 128x160 SPI TFT LCD (`ST7735` sürücülü)
- **Giriş & Uyarı:** 1x Push Buton, 1x Aktif/Pasif Buzzer
- **Güç (Opsiyonel):** 3.7V 960mAh Li-Ion Pil ve TP4056 Şarj Modülü

| Bileşen Pini | NodeMCU Pini | GPIO | Açıklama |
| :--- | :--- | :--- | :--- |
| **TFT CS** | `D8` | GPIO15 | SPI Chip Select |
| **TFT DC** | `D3` | GPIO0 | Data / Command |
| **TFT RST** | `D4` | GPIO2 | Ekran Reset |
| **TFT BLK** | `D1` | GPIO5 | Arka Işık (PWM Parlaklık Kontrolü) |
| **TFT SDA (MOSI)** | `D7` | GPIO13 | Donanımsal SPI MOSI |
| **TFT SCK (CLK)** | `D5` | GPIO14 | Donanımsal SPI Clock |
| **Buton** | `D2` | GPIO4 | Dahili Pull-Up (`INPUT_PULLUP`), GND ile tetiklenir |
| **Buzzer (+)** | `D6` | GPIO12 | Sesli uyarı çıkışı |



## Tek Buton Kontrol Rehberi

Cihaz tüm etkileşimi tek bir buton üzerinden yönetir:

| Ekran Durumu / Sayfa | Buton Hareketi | İşlev |
| :--- | :--- | :--- |
| **Ekran Kapalı (Uyku)** | Tek Tıklama | Cihazı uyandırır ve Saat ekranını açar |
| **Genel Sayfalar (0, 1, 3, 4+)** | Tek Tıklama | Sonraki sayfaya geçer |
| **Genel Sayfalar (0, 1, 3, 4+)** | 2 sn Basılı Tutma | Yerel Web Sunucu modunu başlatır (2 dk aktif kalır) |
| **Zamanlayıcı (Sayfa 2)** | 2 sn Basılı Tutma | Süre ayar moduna girer (3 sn işlem yapılmazsa kilitlenir) |
| **Zamanlayıcı — Ayar Modu** | Tek / Çift Tıklama | Süreyi **+5 dk** artırır / **-5 dk** azaltır |
| **Zamanlayıcı — Hazır** | Çift Tıklama | Geri sayımı başlatır |
| **Zamanlayıcı — Çalışıyor** | Çift Tıklama | Geri sayımı duraklatır |
| **Zamanlayıcı — Duraklatıldı** | Çift / Üçlü Tıklama | Sıfırlar / Kaldığı yerden devam ettirir |

---

## Kurulum ve Yapılandırma

1. **Kütüphaneleri Yükleyin:** Arduino IDE Library Manager üzerinden aşağıdaki kütüphaneleri kurun:
   - `Adafruit GFX Library`
   - `Adafruit ST7735 and ST7789 Library`
   - `ArduinoJson` (v6+)
   - `NTPClient`
2. **Ağ ve API Bilgilerini Düzenleyin:** Kodun üst kısmındaki alanları kendi ağınıza ve [OpenWeatherMap](https://openweathermap.org/) API anahtarınıza göre güncelleyin:
   ```cpp
   const char* ssid     = "WIFI_ADI";
   const char* password = "WIFI_SIFRESI";

   IPAddress local_IP(192, 168, 1, 200);
   IPAddress gateway(192, 168, 1, 1);

   String apiKey = "OPENWEATHERMAP_API_KEY";
   String city = "Istanbul";
