/*
 * CS2 Arduino Bomba Zamanlayıcısı (C4 Simülatörü)
 * ------------------------------------------------
 * Counter-Strike 2 Game State Integration (GSI) verilerini Python köprüsü
 * üzerinden Seri Port (115200 baud) aracılığıyla okuyarak kırmızı LED, pasif
 * buzzer ve 16x2 I2C LCD ekran üzerinde gerçek zamanlı olarak gösterir.
 *
 * Donanım Bağlantıları:
 *  - Kırmızı LED (+)  -> 220 Ohm Direnç -> Arduino Pin D8 (Katot -> GND)
 *  - Pasif Buzzer (+) -> Arduino Pin D9 (Eksi -> GND)
 *  - 16x2 I2C LCD     -> SDA: A4, SCL: A5, VCC: 5V, GND: GND (Adres: 0x27)
 *
 * Gerekli Kütüphane:
 *  - LiquidCrystal_I2C (Frank de Brabander veya Marco Schwartz)
 */

#include <Wire.h>
#include <LiquidCrystal_I2C.h>

// Not: Ekranınızda yazı çıkmazsa 0x27 adresini 0x3F olarak değiştirin.
LiquidCrystal_I2C lcd(0x27, 16, 2);

const int LED_PIN = 8;
const int BUZZER_PIN = 9;
const unsigned long SERIAL_BAUD = 115200;

// Standart HD44780 LCD'de bulunmayan Türkçe karakterler için özel piksel haritaları
byte charC_cedilla[8] = {
  B01110,
  B10001,
  B10000,
  B10000,
  B10001,
  B01110,
  B00100,
  B01000
};

byte charO_umlaut[8] = {
  B01010,
  B00000,
  B01110,
  B10001,
  B10001,
  B10001,
  B01110,
  B00000
};

byte charU_umlaut[8] = {
  B01010,
  B00000,
  B10001,
  B10001,
  B10001,
  B10001,
  B01110,
  B00000
};

enum BombState {
  STATE_IDLE,
  STATE_PLANTED,
  STATE_EXPLODED,
  STATE_DEFUSED
};

BombState currentState = STATE_IDLE;

// Zamanlayıcı ve seri haberleşme değişkenleri
int remainingSeconds = 40;
int lastDisplayedSeconds = -1;
bool lastUrgentMode = false;

unsigned long lastCountdownTick = 0;
unsigned long lastPulseTime = 0;
unsigned long pulseStartTime = 0;
bool pulseActive = false;

// Patlama ve çözülme ses efektleri için durum takibi (bloklamayan yapı)
unsigned long effectStartTime = 0;
unsigned long lastEffectStepTime = 0;
int explosionFreq = 190;
bool effectPlaying = false;
int defuseStep = 0;

char serialBuffer[32];
uint8_t bufferIndex = 0;

void setup() {
  pinMode(LED_PIN, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
  noTone(BUZZER_PIN);

  Serial.begin(SERIAL_BAUD);

  lcd.init();
  lcd.backlight();

  // Özel Türkçe karakterleri LCD hafızasına yükle
  lcd.createChar(0, charC_cedilla); // Ç
  lcd.createChar(1, charO_umlaut);  // Ö
  lcd.createChar(2, charU_umlaut);  // Ü

  enterIdleState();
}

void loop() {
  readSerialCommands();

  unsigned long now = millis();

  switch (currentState) {
    case STATE_IDLE:
      // Bekleme modunda ekstra işlem gerekmez
      break;

    case STATE_PLANTED:
      handlePlantedState(now);
      break;

    case STATE_EXPLODED:
      handleExplodedEffect(now);
      break;

    case STATE_DEFUSED:
      handleDefusedEffect(now);
      break;
  }
}

void readSerialCommands() {
  while (Serial.available() > 0) {
    char incoming = (char)Serial.read();

    if (incoming == '\n' || incoming == '\r') {
      if (bufferIndex > 0) {
        serialBuffer[bufferIndex] = '\0';
        processCommand(serialBuffer);
        bufferIndex = 0;
      }
    } else if (bufferIndex < sizeof(serialBuffer) - 1) {
      serialBuffer[bufferIndex++] = incoming;
    }
  }
}

void processCommand(const char* cmd) {
  if (strncmp(cmd, "PLANTED:", 8) == 0) {
    int sec = atoi(cmd + 8);
    if (sec < 0) sec = 0;
    enterPlantedState(sec);
  }
  else if (strncmp(cmd, "TICK:", 5) == 0) {
    int sec = atoi(cmd + 5);
    if (sec < 0) sec = 0;
    if (currentState != STATE_PLANTED) {
      enterPlantedState(sec);
    } else {
      remainingSeconds = sec;
      lastCountdownTick = millis();
      updatePlantedLCD(false);
    }
  }
  else if (strcmp(cmd, "EXPLODED") == 0) {
    enterExplodedState();
  }
  else if (strcmp(cmd, "DEFUSED") == 0) {
    enterDefusedState();
  }
  else if (strcmp(cmd, "IDLE") == 0) {
    enterIdleState();
  }
}

void enterIdleState() {
  currentState = STATE_IDLE;
  pulseActive = false;
  effectPlaying = false;

  digitalWrite(LED_PIN, LOW);
  noTone(BUZZER_PIN);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("   CS2 HAZIR    ");
  lcd.setCursor(0, 1);
  lcd.print("BOMBA BEKLENIYOR");
}

void enterPlantedState(int seconds) {
  currentState = STATE_PLANTED;
  remainingSeconds = seconds;
  lastDisplayedSeconds = -1;
  lastUrgentMode = (remainingSeconds <= 10);
  effectPlaying = false;

  unsigned long now = millis();
  lastCountdownTick = now;
  // İlk bip ve LED yanıp sönmesinin hemen tetiklenmesi için aralığı geri çek
  lastPulseTime = now - 2000;
  pulseActive = false;

  lcd.clear();
  updatePlantedLCD(true);
}

void handlePlantedState(unsigned long now) {
  // Python'dan gelen TICK paketleri gecikirse yerel sayaç saniyeyi korur
  if (now - lastCountdownTick >= 1000) {
    lastCountdownTick += 1000;
    if (remainingSeconds > 0) {
      remainingSeconds--;
    }
    updatePlantedLCD(false);
  }

  // Son 10 saniyeye girildiğinde çok daha hızlı yanıp sönme ve sık bip sesi
  bool isUrgent = (remainingSeconds <= 10);
  unsigned long interval = 1000;
  unsigned long pulseDuration = 90;
  int beepFrequency = 2400;

  if (isUrgent) {
    interval = (remainingSeconds <= 3) ? 140 : 250;
    pulseDuration = 55;
    beepFrequency = 2850;
  }

  if (!pulseActive && (now - lastPulseTime >= interval)) {
    lastPulseTime = now;
    pulseStartTime = now;
    pulseActive = true;

    digitalWrite(LED_PIN, HIGH);
    tone(BUZZER_PIN, beepFrequency);
  }

  if (pulseActive && (now - pulseStartTime >= pulseDuration)) {
    pulseActive = false;
    digitalWrite(LED_PIN, LOW);
    noTone(BUZZER_PIN);
  }
}

void updatePlantedLCD(bool forceRedraw) {
  bool isUrgent = (remainingSeconds <= 10);

  if (!forceRedraw && remainingSeconds == lastDisplayedSeconds && isUrgent == lastUrgentMode) {
    return;
  }

  lastDisplayedSeconds = remainingSeconds;
  lastUrgentMode = isUrgent;

  lcd.setCursor(0, 0);
  if (isUrgent) {
    lcd.print("!! SON 10 SN !! ");
  } else {
    lcd.print("BOMBA KURULDU!  ");
  }

  char line2[17];
  snprintf(line2, sizeof(line2), "KALAN SURE: %2dsn", remainingSeconds);
  lcd.setCursor(0, 1);
  lcd.print(line2);
}

void enterExplodedState() {
  currentState = STATE_EXPLODED;
  pulseActive = false;

  // Güçlü, kalın ve uzun "BOOM!" efekti başlat
  effectPlaying = true;
  effectStartTime = millis();
  lastEffectStepTime = 0;
  explosionFreq = 190;

  digitalWrite(LED_PIN, HIGH);

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print(" BOMBA PATLADI  ");
  lcd.setCursor(0, 1);
  lcd.print("  RAUND BITTI   ");
}

void handleExplodedEffect(unsigned long now) {
  if (!effectPlaying) {
    return;
  }

  unsigned long elapsed = now - effectStartTime;

  // 1700 ms süren kalın patlama bas düşüşü ve titreşim efekti
  if (elapsed < 1700) {
    if (now - lastEffectStepTime >= 22) {
      lastEffectStepTime = now;

      if (explosionFreq > 45) {
        explosionFreq -= 4;
        tone(BUZZER_PIN, explosionFreq);
      } else {
        // Alt bas patlama uğultusu (42 Hz - 68 Hz arası titreşim)
        int rumble = ((elapsed / 25) % 2 == 0) ? 44 : 66;
        tone(BUZZER_PIN, rumble);
      }

      // Patlama sırasında LED hızlıca parlar
      digitalWrite(LED_PIN, ((elapsed / 80) % 2 == 0) ? HIGH : LOW);
    }
  } else {
    effectPlaying = false;
    noTone(BUZZER_PIN);
    digitalWrite(LED_PIN, LOW);
  }
}

void enterDefusedState() {
  currentState = STATE_DEFUSED;
  pulseActive = false;

  // Kırmızı LED ve normal bomba sesini hemen durdur
  digitalWrite(LED_PIN, LOW);
  noTone(BUZZER_PIN);

  // LCD ekranda "BOMBA ÇÖZÜLDÜ" yazdır (özel Türkçe karakterlerle)
  lcd.clear();
  lcd.setCursor(1, 0);
  lcd.print("BOMBA ");
  lcd.write(byte(0)); // Ç
  lcd.write(byte(1)); // Ö
  lcd.print("Z");
  lcd.write(byte(2)); // Ü
  lcd.print("LD");
  lcd.write(byte(2)); // Ü

  lcd.setCursor(0, 1);
  lcd.print("   CT KAZANDI   ");

  // İki farklı notadan oluşan özel başarı sesi başlat
  effectPlaying = true;
  effectStartTime = millis();
  defuseStep = 1;
  tone(BUZZER_PIN, 523); // 1. Nota: Do5 (523 Hz)
}

void handleDefusedEffect(unsigned long now) {
  if (!effectPlaying) {
    return;
  }

  unsigned long elapsed = now - effectStartTime;

  if (defuseStep == 1 && elapsed >= 180) {
    noTone(BUZZER_PIN);
    defuseStep = 2;
  } else if (defuseStep == 2 && elapsed >= 230) {
    tone(BUZZER_PIN, 784); // 2. Nota: Sol5 (784 Hz)
    defuseStep = 3;
  } else if (defuseStep == 3 && elapsed >= 620) {
    noTone(BUZZER_PIN);
    effectPlaying = false;
    defuseStep = 0;
  }
}
