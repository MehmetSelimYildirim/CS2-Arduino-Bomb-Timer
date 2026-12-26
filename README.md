# CS2 Arduino Bomba Zamanlayıcısı

Counter-Strike 2 (CS2) oyunundaki C4 bomba olaylarını gerçek dünyaya taşıyan, **Arduino Uno**, **kırmızı LED**, **pasif buzzer** ve **16x2 I2C LCD ekran** kullanan açık kaynaklı donanım projesidir.

> **Canlı Etkileşimli Demo:** [Tarayıcıda Simülatörü Başlat (GitHub Pages)](https://MehmetSelimYildirim.github.io/cs2-arduino-bomba-zamanlayici/)
>
> *(GitHub `README.md` içinde güvenlik sebebiyle JavaScript ve ses çalıştırmaz. Depodaki [`docs/index.html`](docs/index.html) dosyasını GitHub Pages üzerinden yayınladığınızda, yukarıdaki bağlantıdan gerçek sesli simülatörü doğrudan açabilirsiniz.)*

---

## Bu Proje Ne İşe Yarar?

Normalde CS2 oynarken bombanın patlamasına kaç saniye kaldığını yalnızca oyun içi ses hızından tahmin edersiniz. Bu proje sayesinde masanızın üzerindeki fiziksel bir Arduino devresi oyunla **tam eş zamanlı** çalışır:

- Bomba kurulduğu anda masanızdaki **kırmızı LED** yanıp sönmeye, **buzzer** bip sesi çıkarmaya başlar.
- **16x2 LCD ekranda** oyundaki bombanın kalan süresi saniye saniye görünür.
- **Son 10 saniyeye** girildiğinde LED daha hızlı yanıp söner ve buzzer daha sık uyarır.
- Bomba patladığında kalın ve uzun bir **"BOOM!"** efekti çalar, ekranda `BOMBA PATLADI` yazar.
- Bomba çözüldüğünde alarm hemen susar, **iki notalı başarı melodisi** çalar ve ekranda `BOMBA ÇÖZÜLDÜ` yazar.
- Yeni raund başladığında cihaz otomatik olarak bekleme moduna geçer.

> Proje oyun dosyalarına veya belleğe müdahale etmez; Valve'ın resmi **Game State Integration (GSI)** arayüzünü kullanır, bu nedenle **VAC güvenlidir**.

---

## Adım Adım Nasıl Çalışır?

Sistem birbirine bağlı 4 aşamalı bir veri hattı olarak çalışır:

```mermaid
flowchart LR
    A[1. Counter-Strike 2] -->|HTTP POST JSON 127.0.0.1:3000| B[2. Python GSI Köprüsü]
    B -->|3. USB Seri Port 115200 baud| C[4. Arduino Uno R3]
    C -->|Pin D8| D[Kırmızı LED]
    C -->|Pin D9 tone| E[Pasif Buzzer]
    C -->|A4 SDA / A5 SCL| F[16x2 I2C LCD]
```

### 1. Adım: CS2 Oyun Durumunu Yayınlar (GSI)
CS2'nin `cfg` klasörüne koyduğumuz `gamestate_integration_arduino.cfg` dosyası sayesinde oyun; raund aşamasını, bombanın kurulup kurulmadığını ve geri sayımı yerel bilgisayarınızdaki `http://127.0.0.1:3000` adresine JSON formatında gönderir.

### 2. Adım: Python Köprüsü Veriyi Yorumlar
Bilgisayarınızda arka planda çalışan `cs2_gsi_bridge.py` betiği `127.0.0.1:3000` portunu dinler. Gelen JSON verisinde bomba durumu değiştiğinde Arduino'ya USB seri port üzerinden kısa ve net metin komutları yollar:
- `PLANTED:40` → Bomba kuruldu, 40 saniyelik geri sayımı başlat
- `TICK:39`, `TICK:38` ... → Kalan saniyeyi senkronize tut
- `EXPLODED` → Bomba patladı
- `DEFUSED` → Bomba etkisiz hâle getirildi
- `IDLE` → Yeni raund başladı, bekleme moduna dön

### 3. Adım: Arduino Uno Komutu İşler
Arduino Uno üzerindeki `cs2_bomba_zamanlayici.ino` yazılımı, seri porttan (`115200 baud`) gelen komutu gecikmesiz (`millis()` tabanlı) olarak işler ve ekranı, LED'i ve buzzerı aynı anda yönetir.

### 4. Adım: Fiziksel Tepkiler Oluşur

| Oyun Durumu | 16x2 LCD Çıktısı | Kırmızı LED (D8) | Pasif Buzzer (D9) |
| :--- | :--- | :--- | :--- |
| **1. Bekleme Modu** | `CS2 HAZIR` / `BOMBA BEKLENIYOR` | Kapalı | Sessiz |
| **2. Bomba Kuruldu (40–11 sn)** | `BOMBA KURULDU!` / `KALAN SURE: 39sn` | 1000 ms aralıkla yanıp söner | 2400 Hz senkron bip |
| **3. Son 10 Saniye (10–0 sn)** | `!! SON 10 SN !!` / `KALAN SURE:  9sn` | 250 ms (son 3 sn: 140 ms) hızlı | 2850 Hz sık bip |
| **4. Bomba Patladı** | `BOMBA PATLADI` / `RAUND BITTI` | Patlama anında parlar ve durur | Kalın ve uzun `BOOM!` bas efekti |
| **5. Bomba Çözüldü** | `BOMBA ÇÖZÜLDÜ` / `CT KAZANDI` | Hemen durur | 2 notalı başarı melodisi (523→784 Hz) |

---

## Gerekli Malzemeler

- 1x **Arduino Uno R3** (ve USB-B bağlantı kablosu)
- 1x **16x2 I2C LCD Ekran** (HD44780 + PCF8574 I2C modüllü)
- 1x **5mm Kırmızı LED**
- 1x **220 Ohm (220Ω) Direnç**
- 1x **5V Pasif Buzzer** *(Farklı tonlar ve BOOM efekti için mutlaka pasif olmalıdır)*
- 1x **Breadboard** ve **Jumper Kablolar**

---

## Devre Bağlantıları

| Bileşen | Pin / Uç | Arduino Uno Pini | Açıklama |
| :--- | :--- | :--- | :--- |
| **Kırmızı LED** | Anot (+) *(uzun bacak)* | `D8` | Araya seri olarak 220Ω direnç bağlanır |
| **Kırmızı LED** | Katot (-) *(kısa bacak)* | `GND` | Toprak hattı |
| **Pasif Buzzer** | Artı (+) | `D9` | `tone()` sinyali |
| **Pasif Buzzer** | Eksi (-) | `GND` | Toprak hattı |
| **16x2 I2C LCD** | `VCC` | `5V` | Ekran beslemesi |
| **16x2 I2C LCD** | `GND` | `GND` | Toprak hattı |
| **16x2 I2C LCD** | `SDA` | `A4` | I2C veri hattı |
| **16x2 I2C LCD** | `SCL` | `A5` | I2C saat hattı |

---

## Adım Adım Kurulum

### Adım 1: Devreyi Kurun ve Arduino Kodunu Yükleyin
1. Yukarıdaki tabloya göre LED, 220Ω direnç, pasif buzzer ve I2C LCD ekranı Arduino Uno'ya bağlayın.
2. **Arduino IDE** programını açın.
3. **Araçlar > Kütüphaneleri Yönet** menüsünden `LiquidCrystal I2C` *(Frank de Brabander)* kütüphanesini yükleyin.
4. `arduino/cs2_bomba_zamanlayici/cs2_bomba_zamanlayici.ino` dosyasını açın, kartı **Arduino Uno** ve ilgili **COM** portunu seçip **Yükle** butonuna basın.

### Adım 2: CS2 Bağlantı Dosyasını Ekleyin
`cs2-cfg/gamestate_integration_arduino.cfg` dosyasını CS2 kurulum klasörünüzün `cfg` dizinine kopyalayın:
```text
C:\Program Files (x86)\Steam\steamapps\common\Counter-Strike Global Offensive\game\csgo\cfg\
```

### Adım 3: Python Köprüsünü Hazırlayın
Bilgisayarınızda Python 3 kurulu olduğundan emin olun ve gerekli kütüphaneyi kurun:
```bash
cd python
pip install -r requirements.txt
```

### Adım 4: Başlatın ve Oynayın
1. Arduino Uno'yu USB ile bilgisayara takın *(Arduino IDE Seri Port Ekranı kapalı olmalıdır)*.
2. Terminalde Python köprüsünü çalıştırın:
   ```bash
   python cs2_gsi_bridge.py
   ```
   *(Portu elle belirtmek isterseniz `python cs2_gsi_bridge.py --port COM3` komutunu kullanabilirsiniz.)*
3. Counter-Strike 2'yi açın ve bir maça girin. Bomba kurulduğu anda cihazınız otomatik olarak çalışacaktır.

---

## Depo Klasör Yapısı

```text
cs2-arduino-bomba-zamanlayici/
├── arduino/
│   └── cs2_bomba_zamanlayici/
│       └── cs2_bomba_zamanlayici.ino   # Arduino Uno ana kodu
├── cs2-cfg/
│   └── gamestate_integration_arduino.cfg # CS2 GSI yapılandırma dosyası
├── docs/
│   └── index.html                      # GitHub Pages canlı tarayıcı demosu
├── python/
│   ├── cs2_gsi_bridge.py               # CS2 -> Arduino seri port köprüsü
│   └── requirements.txt                # pyserial bağımlılığı
├── .gitignore
├── LICENSE
└── README.md
```

---

## Canlı Demoyu GitHub Pages'te Yayınlama

1. GitHub deponuzda **Settings > Pages** bölümüne gidin.
2. **Build and deployment > Source** kısmını **Deploy from a branch** olarak seçin.
3. Dalı **main**, klasörü **/docs** seçip **Save** butonuna tıklayın.
4. 1–2 dakika içinde [https://MehmetSelimYildirim.github.io/cs2-arduino-bomba-zamanlayici/](https://MehmetSelimYildirim.github.io/cs2-arduino-bomba-zamanlayici/) adresinde canlı demo açılacaktır.

---

## Sorun Giderme

- **LCD ekran ışığı yanıyor ama yazı görünmüyorsa:** LCD arkasındaki mavi potansiyometreyi (kontrast vidasını) küçük bir tornavida ile çevirin. Hâlâ yazı gelmezse `.ino` dosyasındaki `0x27` adresini `0x3F` yapıp tekrar yükleyin.
- **Python `COM` portunu açamıyorsa:** Arduino IDE'deki Seri Port Ekranı açıksa kapatın ve `--port COMx` ile doğru portu verin.
- **Buzzer yalnızca tek tonda bip sesi çıkarıyorsa:** Kullandığınız parça *aktif* buzzer olabilir. Farklı notalar ve patlama efekti için **pasif buzzer** gerekir.

---

## Lisans

Bu proje [MIT Lisansı](LICENSE) ile açık kaynak olarak sunulmuştur.
