#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "MFRC522_I2C.h"
#include <Adafruit_NeoPixel.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <ArduinoJson.h>
#include "secureData.h"
#define delay1000 1000
#define PIRPin 14
#define yellowLedPin 12
int buzzerPin = 25;

#ifdef __AVR__
#include <avr/power.h>
#endif

#define LED_PIN 26
#define LED_COUNT 4

LiquidCrystal_I2C mylcd(0x27, 16, 2);
MFRC522_I2C mfrc522(0x28, -1);

String password = "";
String UID = "11419912056"; 
Adafruit_NeoPixel strip(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

unsigned long rfidPollTimer = 0;

unsigned long lcdTimer = 0;
bool lcdShowingStatus = false;

unsigned long greenLedTimer = 0;
bool greenLedActive = false;

unsigned long yellowLedTimer = 0;
bool yellowLedState = false;

bool alarmActive = false;

unsigned long sirenTimer = 0;
int sirenFreq = 600;
int sirenStep = 25;

unsigned long ledAnimTimer = 0;
float ledPhase = 0.0;
unsigned long currentMillis;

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
  pinMode(yellowLedPin, OUTPUT);
  Wire.begin();
  
  mylcd.init();
  mylcd.backlight();
  
  mfrc522.PCD_Init();
  ShowReaderDetails();
  
  Serial.println(F("Scan PICC to see UID..."));
  mylcd.setCursor(0, 0);
  mylcd.print("Locked");
}

void loop() {
  currentMillis = millis();

  if (currentMillis - rfidPollTimer >= 50) {
    rfidPollTimer = currentMillis;
    
    if (mfrc522.PICC_IsNewCardPresent() && mfrc522.PICC_ReadCardSerial()) {
      password = "";
      Serial.print(F("Card UID:"));
      for (byte i = 0; i < mfrc522.uid.size; i++) {
        Serial.print(mfrc522.uid.uidByte[i] < 0x10 ? " 0" : " ");
        Serial.print(mfrc522.uid.uidByte[i]);
        password += String(mfrc522.uid.uidByte[i]);
      }
      Serial.println();
      Serial.println("Password string: " + password);

      mylcd.clear();
      mylcd.setCursor(0, 0);

      if (password == UID) {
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
    mylcd.clear();
    mylcd.setCursor(0, 0);
    mylcd.print("Scan Card...");
  }

  if (greenLedActive && (currentMillis - greenLedTimer >= delay1000)) {
    greenLedActive = false;
    strip.clear();
    strip.show();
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

  if (password != UID && pyroelectric_val == HIGH) {
    if (!alarmActive) {
      alarmActive = true;
      greenLedActive = false; 
      sirenFreq = 600;
      sirenStep = 25;
      ledPhase = 0.0;
    }
  } else if (alarmActive) {
    stopAlarm();
  }

  if (alarmActive) {
    startAlarm();
  }
}

void startAlarm() {
  if (currentMillis - sirenTimer >= 15) {
    sirenTimer = currentMillis;
    tone(buzzerPin, sirenFreq);
    
    sirenFreq += sirenStep;
    if (sirenFreq >= 1500 || sirenFreq <= 600) {
      sirenStep = -sirenStep;
    }
  }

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
