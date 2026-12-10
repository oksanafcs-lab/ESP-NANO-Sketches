#include <ESP32Servo.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT11.h>
#include "MFRC522_I2C.h"
#include <Adafruit_NeoPixel.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include "secureData.h"

// Піни виконавчих пристроїв та датчиків
#define fanPin1 19
#define fanPin2 18
#define doorPin 13
#define windowPin 5
#define btn1 27  // Перемикання пунктів меню
#define btn2 16  // Дія у вибраному пункті меню
#define tempPin 17
#define steamPin 34
#define PIRPin 14
#define yellowLedPin 12
#define gasPin 23
#define buzzerPin 25
#define LED_PIN 26
#define LED_COUNT 4

// Ініціалізація об'єктів
LiquidCrystal_I2C lcd(0x27, 16, 2);
MFRC522_I2C mfrc522(0x28, -1);
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
DHT11 dht11(tempPin);
Servo doorServo;
Servo windowServo;

// Налаштування Wi-Fi та Telegram
const char* ssid = WIFI_SSID;
const char* password = WIFI_PASS;
#define BOT_TOKEN Bot_Token
#define CHAT_ID CHATID
WiFiClientSecure client;
UniversalTelegramBot bot(BOT_TOKEN, client);

// Кастомні іконки для LCD
byte doorClosed[8] = { 0b01110, 0b10001, 0b10001, 0b10011, 0b10001, 0b10001, 0b10001, 0b11111 };
byte doorOpen[8] = { 0b01110, 0b11001, 0b11101, 0b11101, 0b11101, 0b11101, 0b11001, 0b11111 };
byte windowClosed[8] = { 0b11111, 0b10101, 0b10101, 0b11111, 0b10101, 0b10101, 0b10101, 0b11111 };
byte windowOpen[8] = { 0b11111, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b10001, 0b11111 };
byte fanFrame1[8] = { 0b00100, 0b00100, 0b01110, 0b11111, 0b01110, 0b00100, 0b00100, 0b00000 };
byte fanFrame2[8] = { 0b10001, 0b01010, 0b01110, 0b00100, 0b01110, 0b01010, 0b10001, 0b00000 };

// Змінні стану системи
int menuIndex = 0;
const int maxMenuIndex = 6;  // 7 пунктів меню (0..6)
int doorAngle = 0;
int windowAngle = 0;
int fanMode = 0;
int temperature = 0;
int humidity = 0;
int steamPercent = 0;

// Таймери millis та змінні для надійного debouncing кнопок
unsigned long currentMillis = 0;
unsigned long lastSensorTime = 0;
const unsigned long sensorInterval = 2000;

const unsigned long debounceDelay = 50;  // 50 мс на стабілізацію брязкоту контактів

int btn1State = HIGH;        // Поточний стабільний стан кнопки 1
int lastBtn1Reading = HIGH;  // Попереднє зчитування піна 1
unsigned long lastBtn1Debounce = 0;

int btn2State = HIGH;        // Поточний стабільний стан кнопки 2
int lastBtn2Reading = HIGH;  // Попереднє зчитування піна 2
unsigned long lastBtn2Debounce = 0;

unsigned long rfidPollTimer = 0;
unsigned long lcdAlertTimer = 0;
bool lcdAlertActive = false;
unsigned long greenLedTimer = 0;
bool greenLedActive = false;
unsigned long yellowLedTimer = 0;
bool yellowLedState = false;

// Змінні безпеки та звуку
String cardPassword = "";
String UID = "11419912056";
bool systemArmed = true;
bool alarmActive = false;
bool botAlarmSent = false;
String alarmReason = "";
bool gasDanger = false;
bool lastGasDanger = false;

unsigned long sirenTimer = 0;
int sirenStage = 0;
unsigned long beepEndTimer = 0;
bool shortBeepActive = false;

unsigned long ledAnimTimer = 0;
float ledPhase = 0.0;

void setup() {
  Serial.begin(9600);
  Wire.begin();

  // Налаштування пінів
  pinMode(btn1, INPUT_PULLUP);
  pinMode(btn2, INPUT_PULLUP);
  pinMode(fanPin1, OUTPUT);
  pinMode(fanPin2, OUTPUT);
  pinMode(PIRPin, INPUT);
  pinMode(gasPin, INPUT_PULLUP);
  pinMode(yellowLedPin, OUTPUT);
  pinMode(buzzerPin, OUTPUT);

  // Ініціалізація NeoPixel
  strip.begin();
  strip.show();
  strip.setBrightness(100);

  // Ініціалізація сервоприводів
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  doorServo.setPeriodHertz(50);
  doorServo.attach(doorPin, 500, 2500);
  doorServo.write(doorAngle);
  windowServo.setPeriodHertz(50);
  windowServo.attach(windowPin, 500, 2500);
  windowServo.write(windowAngle);

  applyFanState();

  // Ініціалізація LCD
  lcd.init();
  lcd.backlight();
  lcd.createChar(0, doorClosed);
  lcd.createChar(1, doorOpen);
  lcd.createChar(2, windowClosed);
  lcd.createChar(3, windowOpen);
  lcd.createChar(4, fanFrame1);
  lcd.createChar(5, fanFrame2);

  // Ініціалізація RFID
  mfrc522.PCD_Init();
  ShowReaderDetails();

  // Підключення до Wi-Fi
  lcd.setCursor(0, 0);
  lcd.print("Connecting WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  client.setCACert(TELEGRAM_CERTIFICATE_ROOT);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi підключено!");
  bot.sendMessage(CHAT_ID, "🟢 Розумний дім та сигналізацію запущено (Режим: ПІД ОХОРОНОЮ)!", "");

  playShortBeep(1800, 120);
  readAllSensors();
  updateLCD();
}

void loop() {
  currentMillis = millis();

  // 1. Надійний Debouncing кнопки 1 (Навігація по меню)
  int reading1 = digitalRead(btn1);
  if (reading1 != lastBtn1Reading) {
    lastBtn1Debounce = currentMillis;  // Скидаємо таймер при будь-якому брязкоті
  }
  if ((currentMillis - lastBtn1Debounce) > debounceDelay) {
    if (reading1 != btn1State) {
      btn1State = reading1;
      // Виконуємо дію ТІЛЬКИ один раз при переході в LOW (натисканні)
      if (btn1State == LOW) {
        lcdAlertActive = false;
        menuIndex++;
        if (menuIndex > maxMenuIndex) menuIndex = 0;
        playShortBeep(2400, 30);
        updateLCD();
      }
    }
  }
  lastBtn1Reading = reading1;

  // 2. Надійний Debouncing кнопки 2 (Дія у вибраному меню)
  int reading2 = digitalRead(btn2);
  if (reading2 != lastBtn2Reading) {
    lastBtn2Debounce = currentMillis;  // Скидаємо таймер при будь-якому брязкоті
  }
  if ((currentMillis - lastBtn2Debounce) > debounceDelay) {
    if (reading2 != btn2State) {
      btn2State = reading2;
      // Виконуємо дію ТІЛЬКИ один раз при переході в LOW (натисканні)
      if (btn2State == LOW) {
        lcdAlertActive = false;
        if (menuIndex == 0) {
          doorAngle = (doorAngle == 180) ? 0 : 180;
          doorServo.write(doorAngle);
          playShortBeep(2000, 50);
        } else if (menuIndex == 1) {
          windowAngle = (windowAngle == 0) ? 90 : 0;
          windowServo.write(windowAngle);
          playShortBeep(2000, 50);
        } else if (menuIndex == 2) {
          fanMode++;
          if (fanMode > 4) fanMode = 0;
          applyFanState();
          playShortBeep(2000, 50);
        } else if (menuIndex == 3 || menuIndex == 4 || menuIndex == 5) {
          readAllSensors();
          playShortBeep(2000, 50);
        } else if (menuIndex == 6) {
          if (!systemArmed) {
            armSystem();
          }
        }
        updateLCD();
      }
    }
  }
  lastBtn2Reading = reading2;

  // 3. Періодичне оновлення датчиків DHT11 та Steam
  if (currentMillis - lastSensorTime >= sensorInterval) {
    lastSensorTime = currentMillis;
    readAllSensors();
    if (!lcdAlertActive && (menuIndex == 3 || menuIndex == 4 || menuIndex == 5)) {
      updateLCD();
    }
  }

  // 4. Повернення звичайного меню після тимчасового сповіщення
  if (lcdAlertActive && (currentMillis - lcdAlertTimer >= 2500)) {
    lcdAlertActive = false;
    updateLCD();
  }

  // 5. Зчитування RFID картки
  if (currentMillis - rfidPollTimer >= 100) {
    rfidPollTimer = currentMillis;
    if (mfrc522.PICC_IsNewCardPresent() && mfrc522.PICC_ReadCardSerial()) {
      cardPassword = "";
      for (byte i = 0; i < mfrc522.uid.size; i++) {
        cardPassword += String(mfrc522.uid.uidByte[i]);
      }
      Serial.println("Scanned UID: " + cardPassword);

      lcd.clear();
      lcd.setCursor(0, 0);
      if (cardPassword == UID) {
        Serial.println("Access Granted: Open & Disarmed");
        lcd.print("RFID: Open");
        lcd.setCursor(0, 1);
        lcd.print("System Disarmed");

        stopAlarm();
        playShortBeep(2600, 180);

        if (systemArmed) {
          systemArmed = false;
        }

        doorAngle = 180;
        doorServo.write(doorAngle);
        for (int i = 0; i < LED_COUNT; i++) {
          strip.setPixelColor(i, strip.Color(0, 255, 0));
        }
        strip.show();
        greenLedActive = true;
        greenLedTimer = currentMillis;
      } else {
        Serial.println("Access Denied: Locked");
        lcd.print("RFID: Denied!");
        lcd.setCursor(0, 1);
        lcd.print("ALARM ACTIVE!");

        if (!alarmActive) {
          systemArmed = true;
          alarmActive = true;
          greenLedActive = false;
          sirenStage = 0;
          sirenTimer = 0;
          ledPhase = 0.0;
          alarmReason = "Невідома RFID картка (UID: " + cardPassword + ")";
        }
      }
      mfrc522.PICC_HaltA();
      lcdAlertTimer = currentMillis;
      lcdAlertActive = true;
    }
  }

  // Вимкнення зеленої індикації через 1.5 сек
  if (greenLedActive && (currentMillis - greenLedTimer >= 1500)) {
    greenLedActive = false;
    if (!alarmActive && !gasDanger) {
      strip.clear();
      strip.show();
    }
  }

  // 6. Датчик руху PIR та жовтий світлодіод
  boolean pyroelectric_val = digitalRead(PIRPin);
  if (pyroelectric_val == HIGH) {
    if (currentMillis - yellowLedTimer >= 500) {
      yellowLedTimer = currentMillis;
      yellowLedState = !yellowLedState;
      digitalWrite(yellowLedPin, yellowLedState ? HIGH : LOW);
    }
    if (systemArmed && !alarmActive) {
      alarmActive = true;
      greenLedActive = false;
      sirenStage = 0;
      sirenTimer = 0;
      ledPhase = 0.0;
      alarmReason = "Виявлено рух (PIR)";
    }
  } else {
    yellowLedState = false;
    digitalWrite(yellowLedPin, LOW);
  }

  // 7. Датчик газу
  int gasValue = digitalRead(gasPin);
  gasDanger = (gasValue == 0);
  if (gasDanger && !lastGasDanger) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("ALERT!");
    lcd.setCursor(0, 1);
    lcd.print("GAS: Danger!");
    lcdAlertTimer = currentMillis;
    lcdAlertActive = true;
    sirenStage = 0;
    sirenTimer = 0;
    bot.sendMessage(CHAT_ID, "🚨 Увага! Витік газу!", "");
    lastGasDanger = true;
  } else if (!gasDanger && lastGasDanger) {
    noTone(buzzerPin);
    bot.sendMessage(CHAT_ID, "🔒 Газ в нормі!", "");
    lastGasDanger = false;
    updateLCD();
  }
  // 8. Керування звуком базера та світлодіодами тривоги
  if (gasDanger) {
    playGasAlarmSound();
    ledSiren();
  } else if (alarmActive) {
    startAlarm();
  } else {
    if (shortBeepActive && currentMillis >= beepEndTimer) {
      shortBeepActive = false;
      noTone(buzzerPin);
    } else if (!shortBeepActive) {
      noTone(buzzerPin);
    }
    if (!greenLedActive) {
      strip.clear();
      strip.show();
    }
  }
}
// --- Звукові функції ---
void playShortBeep(int freq, unsigned long duration) {
  if (!alarmActive && !gasDanger) {
    tone(buzzerPin, freq);
    beepEndTimer = currentMillis + duration;
    shortBeepActive = true;
  }
}
void startAlarm() {
  if (!botAlarmSent) {
    bot.sendMessage(CHAT_ID, "🚨 Увага! Спрацювала система безпеки (" + alarmReason + ")!", "");
    botAlarmSent = true;
  }
  if (currentMillis >= sirenTimer) {
    switch (sirenStage) {
      case 0:
        tone(buzzerPin, 2200);
        sirenTimer = currentMillis + 180;
        sirenStage = 1;
        break;
      case 1:
        tone(buzzerPin, 1400);
        sirenTimer = currentMillis + 180;
        sirenStage = 2;
        break;
      case 2:
        tone(buzzerPin, 2200);
        sirenTimer = currentMillis + 180;
        sirenStage = 3;
        break;
      case 3:
        noTone(buzzerPin);
        sirenTimer = currentMillis + 140;
        sirenStage = 0;
        break;
    }
  }
  ledSiren();
}
void playGasAlarmSound() {
  if (currentMillis >= sirenTimer) {
    if (sirenStage == 0) {
      tone(buzzerPin, 2800);
      sirenTimer = currentMillis + 100;
      sirenStage = 1;
    } else {
      noTone(buzzerPin);
      sirenTimer = currentMillis + 100;
      sirenStage = 0;
    }
  }
}
// --- Інші допоміжні функції ---
void armSystem() {
  systemArmed = true;
  cardPassword = "";
  doorAngle = 0;
  doorServo.write(doorAngle);
  windowAngle = 0;
  windowServo.write(windowAngle);
  playShortBeep(1200, 250);
  bot.sendMessage(CHAT_ID, "🛡️ Систему поставлено на охорону! Двері та вікно зачинено.", "");
}
void readAllSensors() {
  int t = dht11.readTemperature();
  int h = dht11.readHumidity();
  if (t < 100 && t > -50) temperature = t;
  if (h <= 100 && h >= 0) humidity = h;
  int steam_val = analogRead(steamPin);
  steamPercent = map(steam_val, 0, 4095, 0, 100);
  if (menuIndex == 3) {
    if (temperature > 20) {
      digitalWrite(fanPin1, LOW);
      analogWrite(fanPin2, 128);
    } else {
      digitalWrite(fanPin1, LOW);
      analogWrite(fanPin2, 0);
    }
  }
}
void applyFanState() {
  switch (fanMode) {
    case 0:
      digitalWrite(fanPin1, LOW);
      analogWrite(fanPin2, 0);
      break;
    case 1:
      digitalWrite(fanPin1, LOW);
      analogWrite(fanPin2, 128);
      break;
    case 2:
      digitalWrite(fanPin1, LOW);
      analogWrite(fanPin2, 255);
      break;
    case 3:
      digitalWrite(fanPin1, HIGH);
      analogWrite(fanPin2, 127);
      break;
    case 4:
      digitalWrite(fanPin1, HIGH);
      analogWrite(fanPin2, 0);
      break;
  }
}
void updateLCD() {
  lcd.clear();
  lcd.setCursor(0, 0);
  if (menuIndex == 0) {
    lcd.print("> 1. Door");
    lcd.setCursor(0, 1);
    if (doorAngle == 180) {
      lcd.write(byte(1));
      lcd.print(" Open");
    } else {
      lcd.write(byte(0));
      lcd.print(" Closed");
    }
  } else if (menuIndex == 1) {
    lcd.print("> 2. Window");
    lcd.setCursor(0, 1);
    if (windowAngle == 90) {
      lcd.write(byte(3));
      lcd.print(" Open");
    } else {
      lcd.write(byte(2));
      lcd.print(" Closed");
    }
  } else if (menuIndex == 2) {
    lcd.print("> 3. Fan Control");
    lcd.setCursor(0, 1);
    lcd.write(byte(5));
    if (fanMode == 0) lcd.print(" State: OFF");
    else if (fanMode == 1) lcd.print(" FWD (In): 50%");
    else if (fanMode == 2) lcd.print(" FWD (In): 100%");
    else if (fanMode == 3) lcd.print(" REV (Out): 50%");
    else if (fanMode == 4) lcd.print(" REV (Out): 100%");
  } else if (menuIndex == 3) {
    lcd.print("> 4. Auto Fan");
    lcd.setCursor(0, 1);
    lcd.print("Temp:");
    lcd.print(temperature);
    lcd.print("C ");
    lcd.print(temperature > 20 ? "[ON]" : "[OFF]");
  } else if (menuIndex == 4) {
    lcd.print("> 5. Climate");
    lcd.setCursor(0, 1);
    lcd.print("T:");
    lcd.print(temperature);
    lcd.print("C H:");
    lcd.print(humidity);
    lcd.print("%");
  } else if (menuIndex == 5) {
    lcd.print("> 6. Sensors");
    lcd.setCursor(0, 1);
    lcd.print("Steam:");
    lcd.print(steamPercent);
    lcd.print("% Gas:");
    lcd.print(gasDanger ? "BAD" : "OK");
  } else if (menuIndex == 6) {
    lcd.print("> 7. Security");
    lcd.setCursor(0, 1);
    if (systemArmed) {
      lcd.print("Status: ARMED");
    } else {
      lcd.print("OFF (Btn2: Arm)");
    }
  }
}
void ledSiren() {
  if (currentMillis - ledAnimTimer >= 25) {
    ledAnimTimer = currentMillis;
    for (int i = 0; i < LED_COUNT; i++) {
      float dist = fabs(ledPhase - i);
      if (dist > LED_COUNT / 2.0) {
        dist = LED_COUNT - dist;
      }
      float brightness = 0.0;
      if (dist < 1.5) {
        brightness = (cos(dist * PI / 1.5) + 1.0) / 2.0;
      }
      byte redValue = 10 + (byte)(brightness * 245);
      strip.setPixelColor(i, strip.Color(redValue, 0, 0));
    }
    strip.show();
    ledPhase += 0.08;
    if (ledPhase >= LED_COUNT) {
      ledPhase -= LED_COUNT;
    }
  }
}
void stopAlarm() {
  alarmActive = false;
  cardPassword = "";
  noTone(buzzerPin);
  strip.clear();
  strip.show();
  if (botAlarmSent) {
    bot.sendMessage(CHAT_ID, "🔒 Сигналізацію вимкнено карткою.", "");
    botAlarmSent = false;
  }
}
void ShowReaderDetails() {
  byte v = mfrc522.PCD_ReadRegister(mfrc522.VersionReg);
  Serial.print(F("MFRC522 Software Version: 0x"));
  Serial.print(v, HEX);
  if ((v == 0x00) || (v == 0xFF)) {
    Serial.println(F(" WARNING: Communication failure, check MFRC522!"));
  } else {
    Serial.println(F(" (OK)"));
  }
}