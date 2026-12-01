#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "MFRC522_I2C.h"
#include <Adafruit_NeoPixel.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include "secureData.h"
#include <ESP32Servo.h>
#define delay1000 1000
#define PIRPin 14
#define yellowLedPin 12
#define gasPin 23
int buzzerPin = 25;
#define gasServoPin 13

#ifdef __AVR__
#include <avr/power.h>
#endif

#define LED_PIN 26
#define LED_COUNT 4

LiquidCrystal_I2C mylcd(0x27, 16, 2);
MFRC522_I2C mfrc522(0x28, -1);
Servo gasServo;
String cardPassword = "";
String UID = "11419912056";
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

unsigned long rfidPollTimer = 0;

unsigned long lcdTimer = 0;
bool lcdShowingStatus = false;

bool gasDanger = false;
bool botAlarm = false;

unsigned long greenLedTimer = 0;
bool greenLedActive = false;

unsigned long yellowLedTimer = 0;
bool yellowLedState = false;

bool alarmActive = false;

bool lastGasDanger = false;

unsigned long sirenTimer = 0;
int sirenFreq = 600;
int sirenStep = 25;

unsigned long ledAnimTimer = 0;
float ledPhase = 0.0;
unsigned long currentMillis;


// Налаштування Wi-Fi
const char* ssid = WIFI_SSID;
const char* password = WIFI_PASS;

// Налаштування Telegram
#define BOT_TOKEN Bot_Token
#define CHAT_ID CHATID
WiFiClientSecure client;
UniversalTelegramBot bot(BOT_TOKEN, client);

void setup() {
#ifdef __AVR__
  if (F_CPU == 16000000) clock_prescale_set(clock_div_1);
#endif
  Serial.begin(9600);
  strip.begin();
  strip.show();
  strip.setBrightness(100);
  pinMode(buzzerPin, OUTPUT);
  pinMode(PIRPin, INPUT);
  pinMode(gasPin, INPUT_PULLUP);
  pinMode(yellowLedPin, OUTPUT);
  Wire.begin();

  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  
  gasServo.setPeriodHertz(50);

  gasServo.attach(gasServoPin, 500, 2500);
  gasServo.write(0);

  mylcd.init();
  mylcd.backlight();

  mfrc522.PCD_Init();
  ShowReaderDetails();

  Serial.println(F("Scan PICC to see UID..."));
  mylcd.setCursor(0, 0);
  mylcd.print("Locked");
  mylcd.setCursor(0, 1);
  mylcd.print("GAS: Ok         ");
  // Підключення до Wi-Fi
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  client.setCACert(TELEGRAM_CERTIFICATE_ROOT);  // Кореневий сертифікат Telegram

  Serial.print("Підключення до Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWi-Fi підключено!");

  // Повідомлення про запуск системи
  bot.sendMessage(CHAT_ID, "🟢 Сигналізацію запущено!", "");
}

void loop() {
  currentMillis = millis();

  if (currentMillis - rfidPollTimer >= 100) {
    rfidPollTimer = currentMillis;

    if (mfrc522.PICC_IsNewCardPresent() && mfrc522.PICC_ReadCardSerial()) {
      cardPassword = "";
      Serial.print(F("Card UID:"));
      for (byte i = 0; i < mfrc522.uid.size; i++) {
        Serial.print(mfrc522.uid.uidByte[i] < 0x10 ? " 0" : " ");
        Serial.print(mfrc522.uid.uidByte[i]);
        cardPassword += String(mfrc522.uid.uidByte[i]);
      }
      Serial.println();
      Serial.println("Password string: " + cardPassword);

     // mylcd.clear();
      mylcd.setCursor(0, 0);

      if (cardPassword == UID) {
        Serial.println("open");
        mylcd.print("Open");
        stopAlarm();

        for (int i = 0; i < LED_COUNT; i++) {
          strip.setPixelColor(i, strip.Color(0, 255, 0));
        }
        strip.show();
        greenLedActive = true;
        greenLedTimer = currentMillis;
      } else {
        Serial.println("Locked");
        mylcd.print("Locked");
        if (greenLedActive) {
          greenLedActive = false;
          strip.clear();
          strip.show();
        }
      }

      mfrc522.PICC_HaltA();

      lcdTimer = currentMillis;
      lcdShowingStatus = true;
    }
  }

  if (lcdShowingStatus && (currentMillis - lcdTimer >= delay1000)) {
    lcdShowingStatus = false;
  }

  if (greenLedActive && (currentMillis - greenLedTimer >= delay1000)) {
    greenLedActive = false;
    if (!alarmActive && !gasDanger) {
      strip.clear();
      strip.show();
    }
  }

  boolean pyroelectric_val = digitalRead(PIRPin);

  if (pyroelectric_val == HIGH) {
    if (currentMillis - yellowLedTimer >= delay1000) {
      yellowLedTimer = currentMillis;
      yellowLedState = !yellowLedState;
      digitalWrite(yellowLedPin, yellowLedState ? HIGH : LOW);
    }
  } else {
    yellowLedState = false;
    digitalWrite(yellowLedPin, LOW);
  }

  if (cardPassword != UID && pyroelectric_val == HIGH) {
    if (!alarmActive) {
      alarmActive = true;
      greenLedActive = false;
      sirenFreq = 600;
      sirenStep = 25;
      ledPhase = 0.0;
    }
  } else {
    alarmActive = false;
  }


  int gasValue = digitalRead(gasPin);
  gasDanger = (gasValue == 0);

  Serial.print("gasValue: ");
  Serial.println(gasValue);

  if (gasDanger && !lastGasDanger) {
     tone(buzzerPin, 1000);
    gasServo.write(180);
    mylcd.setCursor(0, 1);
    mylcd.print("GAS: Danger!    ");
    ledSiren(); 
    bot.sendMessage(CHAT_ID, "🚨 Увага! Витік газу!", "");
    lastGasDanger = true;
  } else if (!gasDanger && lastGasDanger) {
    mylcd.setCursor(0, 1);
    mylcd.print("GAS: Ok         "); 
    gasServo.write(0);
    noTone(buzzerPin);
    bot.sendMessage(CHAT_ID, "🔒 Газ в нормі!", "");
    lastGasDanger = false;
  }
  int messageSent = false;
  if (gasDanger) {
    tone(buzzerPin, 1000);
  } else if (alarmActive) {
    startAlarm();
  } else {
    noTone(buzzerPin);
    if (!greenLedActive) {
      strip.clear();
      strip.show();
    }

  }


}

void startAlarm() {
  if (!botAlarm) {
    //bot.sendMessage(CHAT_ID, "🚨 Увага! Спрацювала система безпеки!", "");
    botAlarm = true;
  }
  if (currentMillis - sirenTimer >= 15) {
    sirenTimer = currentMillis;
    tone(buzzerPin, sirenFreq);

    sirenFreq += sirenStep;
    if (sirenFreq >= 1500 || sirenFreq <= 600) {
      sirenStep = -sirenStep;
    }
  }
  ledSiren();
  
}

void ledSiren(){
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
  if (botAlarm) {
    //bot.sendMessage(CHAT_ID, "🔒 Сигналізацію вимкнено.", "");
    botAlarm = false;
  }
  alarmActive = false;
  noTone(buzzerPin);
  strip.clear();
  strip.show();
}

void ShowReaderDetails() {
  byte v = mfrc522.PCD_ReadRegister(mfrc522.VersionReg);
  Serial.print(F("MFRC522 Software Version: 0x"));
  Serial.print(v, HEX);
  if (v == 0x91) Serial.print(F(" = v1.0"));
  else if (v == 0x92) Serial.print(F(" = v2.0"));
  else Serial.print(F(" (unknown)"));
  Serial.println("");

  if ((v == 0x00) || (v == 0xFF)) {
    Serial.println(F("WARNING: Communication failure, is the MFRC522 properly connected?"));
  }
}
