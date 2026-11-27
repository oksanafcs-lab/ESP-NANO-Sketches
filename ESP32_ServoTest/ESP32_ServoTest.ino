#include <ESP32Servo.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT11.h>

#define fanPin1 19
#define fanPin2 18
#define doorPin 13
#define windowPin 5
#define btn1 27 
#define btn2 16 
#define tempPin 17


LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT11 dht11(tempPin);
Servo doorServo;
Servo windowServo;

// Іконка зачинених дверей (комірка пам'яті 0)
byte doorClosed[8] = {
  0b01110,
  0b10001,
  0b10001,
  0b10011, // Ручка дверей
  0b10001,
  0b10001,
  0b10001,
  0b11111
};

// Іконка відчинених дверей (комірка пам'яті 1)
byte doorOpen[8] = {
  0b01110,
  0b11001,
  0b11101,
  0b11101,
  0b11101,
  0b11101,
  0b11001,
  0b11111
};

// Іконка зачиненого вікна (комірка 2)
byte windowClosed[8] = {
  0b11111,
  0b10101,
  0b10101,
  0b11111, // Горизонтальна перетинка рами
  0b10101,
  0b10101,
  0b10101,
  0b11111
};

// Іконка відчиненого вікна (комірка 3)
byte windowOpen[8] = {
  0b11111,
  0b10001,
  0b10001,
  0b10001,
  0b10001,
  0b10001,
  0b10001,
  0b11111
};

// Кадр 1: прямі лопаті (комірка 4)
byte fanFrame1[8] = {
  0b00100,
  0b00100,
  0b01110,
  0b11111,
  0b01110,
  0b00100,
  0b00100,
  0b00000
};

// Кадр 2: діагональні лопаті (комірка 5)
byte fanFrame2[8] = {
  0b10001,
  0b01010,
  0b01110,
  0b00100,
  0b01110,
  0b01010,
  0b10001,
  0b00000
};

int menuIndex = 0;       
int doorAngle = 0;       
int windowAngle = 0;     
int fanMode = 0;   
int temperature = 0;      
unsigned long lastTempTime = 0;
const unsigned long tempInterval = 2000;
unsigned long lastBtn1Time = 0;
unsigned long lastBtn2Time = 0;
const unsigned long debounceDelay = 250;

void setup() {
  Serial.begin(9600);
  
  lcd.init();
  lcd.backlight();
  
  ESP32PWM::allocateTimer(0);
  ESP32PWM::allocateTimer(1);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  
  doorServo.setPeriodHertz(50);
  windowServo.setPeriodHertz(50);
  
  pinMode(btn1, INPUT_PULLUP);
  pinMode(btn2, INPUT_PULLUP);
  
  doorServo.attach(doorPin, 500, 2500);
  doorServo.write(doorAngle);
  
  windowServo.attach(windowPin, 500, 2500);
  windowServo.write(windowAngle);
  
  pinMode(fanPin1, OUTPUT);
  pinMode(fanPin2, OUTPUT);
  applyFanState(); 

  lcd.createChar(0, doorClosed);
  lcd.createChar(1, doorOpen);
  lcd.createChar(2, windowClosed);
  lcd.createChar(3, windowOpen);
  lcd.createChar(4, fanFrame1);
  lcd.createChar(5, fanFrame2);

  updateLCD();
}

void loop() {
  unsigned long currentTime = millis();

  if (digitalRead(btn1) == LOW && (currentTime - lastBtn1Time > debounceDelay)) {
    lastBtn1Time = currentTime;
    menuIndex++;
    if (menuIndex > 3) menuIndex = 0;
    updateLCD();
  }
  if (menuIndex == 3 && (currentTime - lastTempTime >= tempInterval)) {
    lastTempTime = currentTime;
    readTempAndApplyFan();
    updateLCD();
  }
  if (digitalRead(btn2) == LOW && (currentTime - lastBtn2Time > debounceDelay)) {
    lastBtn2Time = currentTime;
    
    if (menuIndex == 0) {
      if (doorAngle == 180) {
        doorAngle = 0;
      } else {
        doorAngle = 180;
      }
      doorServo.write(doorAngle);
    } 
    else if (menuIndex == 1) {
      if (windowAngle == 0) {
        windowAngle = 90;
      } else {
        windowAngle = 0;
      }
      windowServo.write(windowAngle);
    } 
    else if (menuIndex == 2) {
      fanMode++;
      if (fanMode > 4) fanMode = 0; 
      applyFanState();
    }
    else if (menuIndex == 3) {
      lastTempTime = currentTime;
      readTempAndApplyFan(); 
    }
    
    updateLCD();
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

void readTempAndApplyFan() {
  int temp = dht11.readTemperature();
  Serial.print("DHT11 result: ");
  Serial.println(temp);
  if (temp < 100) {
    temperature = temp;
    Serial.println(temperature);
    if (temperature > 20) {
      digitalWrite(fanPin1, LOW);
      analogWrite(fanPin2, 128);
    } else {
      digitalWrite(fanPin1, LOW);
      analogWrite(fanPin2, 0);
    }
  }
}

void updateLCD() {
  lcd.clear();
  lcd.setCursor(0, 0);
  
  if (menuIndex == 0) {
    lcd.print("> 1. Door");
    lcd.setCursor(0, 1);
    if (doorAngle == 180){
      lcd.write(byte(1)); // Іконка відчинених дверей
      lcd.print(" Open");
    } else {
       lcd.write(byte(0)); 
       lcd.print(" Closed");
    }
   
    
  } 
  else if (menuIndex == 1) {
    lcd.print("> 2. Window");
    lcd.setCursor(0, 1);
    if (windowAngle == 90){
      lcd.write(byte(3)); // Іконка відчиненого вікна
      lcd.print(" Open");
    } else {
      lcd.write(byte(2)); // Іконка відчиненого вікна
      lcd.print("Closed");
    }
  } 
  else if (menuIndex == 2) {
    lcd.print("> 3. Fan Control");
    lcd.setCursor(0, 1);
    lcd.write(byte(5)); // Статична іконка лопатей на старті
    
    if (fanMode == 0) lcd.print(" State: OFF");
    else if (fanMode == 1) lcd.print("FWD (In): 50%");
    else if (fanMode == 2) lcd.print("FWD (In): 100%");
    else if (fanMode == 3) lcd.print("REV (Out): 50%");
    else if (fanMode == 4) lcd.print("REV (Out): 100%");
  }
  else if (menuIndex == 3) {
    lcd.print("> 4. Fan Controled By Temp");
    lcd.setCursor(0, 1);
    lcd.setCursor(0, 1);
    lcd.print("Temp: ");
    lcd.print(temperature);
    lcd.print(" C");
  }
}
