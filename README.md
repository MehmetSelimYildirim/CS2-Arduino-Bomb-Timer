# CS2-Arduino-Bomb-Timer
Arduino Uno ile çalışan, LED göstergeler, sesli uyarılar ve gerçek zamanlı geri sayım ekranı içeren bir CS2 bomba zamanlayıcısı.
# CS2 Arduino Bomba Zamanlayıcısı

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
