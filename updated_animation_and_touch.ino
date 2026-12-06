#include <Wire.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>

#define SDA_PIN 8
#define SCL_PIN 9
#define LASER_PIN 4   // GPIO 4 -> 100 ohm resistor -> laser +
#define TOUCH_PIN 10  // touch sensor I/O

hd44780_I2Cexp lcd;

byte eyeOpen[8]   = {B00000,B01110,B10001,B10101,B10101,B10001,B01110,B00000};
byte eyeClosed[8] = {B00000,B00000,B00000,B11111,B00000,B00000,B00000,B00000};
byte beamThick[8] = {B00000,B11111,B11111,B11111,B11111,B11111,B11111,B00000};

#define CH_EYE_OPEN   0
#define CH_EYE_CLOSED 1
#define CH_BEAM       2

enum State { IDLE, CHARGE, FIRE, SUSTAIN };
State state = IDLE;

unsigned long stateStart = 0;
unsigned long lastStep = 0;
int beamCol = 1;
bool phaseFlag = false;

void laserOn()  { digitalWrite(LASER_PIN, HIGH); }
void laserOff() { digitalWrite(LASER_PIN, LOW); }

void screenOff() {
  laserOff();
  lcd.noBacklight();
  lcd.noDisplay();
  lcd.clear();
}

void startBlast() {
  lcd.clear();
  lcd.display();
  lcd.backlight();
  lcd.setCursor(0, 0);
  lcd.write(CH_EYE_OPEN);
  laserOff();                       // laser stays off while charging
  state = CHARGE;
  stateStart = lastStep = millis();
  phaseFlag = true;
}

void setup() {
  Serial.begin(115200);

  pinMode(LASER_PIN, OUTPUT);
  laserOff();
  pinMode(TOUCH_PIN, INPUT);

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);

  int status = lcd.begin(16, 2);
  if (status) {
    Serial.print("LCD init failed: ");
    Serial.println(status);
    hd44780::fatalError(status);
  }

  lcd.createChar(CH_EYE_OPEN, eyeOpen);
  lcd.createChar(CH_EYE_CLOSED, eyeClosed);
  lcd.createChar(CH_BEAM, beamThick);

  screenOff();
}

void loop() {
  bool touched = digitalRead(TOUCH_PIN);
  unsigned long now = millis();

  // Touch released: stop everything
  if (!touched) {
    if (state != IDLE) {
      state = IDLE;
      screenOff();
    }
    return;
  }

  // Touch started
  if (state == IDLE) {
    startBlast();
    return;
  }

  switch (state) {
    case CHARGE:
      // Eye flickers on screen, laser off
      if (now - lastStep >= 100) {
        lastStep = now;
        phaseFlag = !phaseFlag;
        lcd.setCursor(0, 0);
        lcd.write(phaseFlag ? CH_EYE_OPEN : CH_EYE_CLOSED);
      }
      if (now - stateStart >= 500) {
        lcd.setCursor(0, 0);
        lcd.write(CH_EYE_OPEN);
        beamCol = 1;
        lastStep = now;
        laserOn();                  // laser fires with the beam
        state = FIRE;
      }
      break;

    case FIRE:
      // Beam shoots out one column at a time, laser already solid
      if (now - lastStep >= 35) {
        lastStep = now;
        lcd.setCursor(beamCol, 0);
        lcd.write(CH_BEAM);
        beamCol++;
        if (beamCol > 15) {
          state = SUSTAIN;
        }
      }
      break;

    case SUSTAIN:
      // Full beam on screen, laser solid. Nothing to update.
      break;

    default:
      break;
  }
}
