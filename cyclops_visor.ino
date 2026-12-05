#include <Wire.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>

#define SDA_PIN 8
#define SCL_PIN 9
#define LASER_PIN 4   // GPIO 4 -> 100 ohm resistor -> laser +

// Automatically detects the I2C address and pinout
hd44780_I2Cexp lcd;

byte eyeOpen[8] = {
  B00000,
  B01110,
  B10001,
  B10101,
  B10101,
  B10001,
  B01110,
  B00000
};

byte eyeClosed[8] = {
  B00000,
  B00000,
  B00000,
  B11111,
  B00000,
  B00000,
  B00000,
  B00000
};

void setup() {
  Serial.begin(115200);

  pinMode(LASER_PIN, OUTPUT);
  digitalWrite(LASER_PIN, HIGH); // laser on

  Wire.begin(SDA_PIN, SCL_PIN);

  int status = lcd.begin(16, 2);
  if (status) {
    Serial.print("LCD init failed: ");
    Serial.println(status);
    hd44780::fatalError(status);
  }
  lcd.backlight();

  lcd.createChar(0, eyeOpen);
  lcd.createChar(1, eyeClosed);

  lcd.setCursor(4, 1);
  lcd.print("CYCLOPS");
}

void loop() {
  lcd.setCursor(7, 0);
  lcd.write(0);
  delay(2500);

  lcd.setCursor(7, 0);
  lcd.write(1);
  delay(200);
}