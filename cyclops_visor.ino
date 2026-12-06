#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <hd44780.h>
#include <hd44780ioClass/hd44780_I2Cexp.h>

#define SDA_PIN 8
#define SCL_PIN 9
#define TOUCH_PIN 10

const int LASER_PINS[] = {4, 5, 6};
const int NUM_LASERS = 3;

// true = lasers turn on when the pin is LOW (your current wiring)
#define LASER_ACTIVE_LOW true

#define BEAM_TOP 26
#define BEAM_BOT 37
#define CHARGE_MS 500
#define BAR_CELLS 7

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
hd44780_I2Cexp lcd;

// ---- LCD custom characters (8 max) ----
// Big X is 2x2 cells:  [0][1]
//                      [1][0]
byte bBack[8]  = {B11000,B11000,B01100,B01100,B00110,B00110,B00011,B00011}; // bold "\"
byte bSlash[8] = {B00011,B00011,B00110,B00110,B01100,B01100,B11000,B11000}; // bold "/"
byte tBack[8]  = {B10000,B01000,B01000,B00100,B00100,B00010,B00010,B00001}; // thin "\"
byte tSlash[8] = {B00001,B00010,B00010,B00100,B00100,B01000,B01000,B10000}; // thin "/"
byte iBack[8];                                                              // inverted "\" (built in setup)
byte iSlash[8];                                                             // inverted "/" (built in setup)
byte chFull[8]   = {B11111,B11111,B11111,B11111,B11111,B11111,B11111,B11111};
byte chHollow[8] = {B11111,B10001,B10001,B10001,B10001,B10001,B10001,B11111};

#define G_BACK    0
#define G_SLASH   1
#define G_TBACK   2
#define G_TSLASH  3
#define G_IBACK   4
#define G_ISLASH  5
#define G_FULL    6
#define G_HOLLOW  7

enum State { IDLE, CHARGE, FIRE, SUSTAIN };
State state = IDLE;

unsigned long stateStart = 0;
unsigned long lastOled = 0, lastEnergy = 0, lcdNext = 0;
int beamX = 0;
int scanX = 0, scanDir = 4;      // OLED idle scanner
int idleFrame = 0;               // LCD idle sequence step
bool flip = false;               // LCD charge/fire flash
int frame = 0;                   // LCD beam animation counter
int energy = BAR_CELLS;
int shownEnergy = -1;

// ---------- lasers ----------
void laserOn() {
  for (int i = 0; i < NUM_LASERS; i++)
    digitalWrite(LASER_PINS[i], LASER_ACTIVE_LOW ? LOW : HIGH);
}

void laserOff() {
  for (int i = 0; i < NUM_LASERS; i++)
    digitalWrite(LASER_PINS[i], LASER_ACTIVE_LOW ? HIGH : LOW);
}

// ---------- LCD helpers ----------
// Draws the big X in the middle: a = "\" glyph, b = "/" glyph
void drawX(byte a, byte b) {
  lcd.setCursor(7, 0); lcd.write(a); lcd.write(b);
  lcd.setCursor(7, 1); lcd.write(b); lcd.write(a);
}

void lcdTitleRow() {
  lcd.setCursor(0, 0); lcd.print("  X-MEN");
  lcd.setCursor(9, 0); lcd.print("CYCLOPS");
}

void lcdStatus(const char* s) {
  char buf[8];
  snprintf(buf, sizeof(buf), "%-7s", s);
  lcd.setCursor(0, 1);
  lcd.print(buf);
}

void lcdPower() {
  if (energy == shownEnergy) return;
  shownEnergy = energy;
  lcd.setCursor(9, 1);
  for (int i = 0; i < BAR_CELLS; i++) lcd.write((byte)(i < energy ? G_FULL : G_HOLLOW));
}

// ---------- LCD animations ----------
// Idle: X draws in, flashes inverted, then holds
void lcdIdleAnim(unsigned long now) {
  const int dur[5] = {300, 150, 150, 100, 1300};
  switch (idleFrame) {
    case 0: drawX(' ', ' ');               break;   // blank
    case 1: drawX(G_TBACK, G_TSLASH);      break;   // thin X
    case 2: drawX(G_BACK, G_SLASH);        break;   // bold X
    case 3: drawX(G_IBACK, G_ISLASH);      break;   // inverted flash
    case 4: drawX(G_BACK, G_SLASH);        break;   // hold
  }
  lcdNext = now + dur[idleFrame];
  idleFrame = (idleFrame + 1) % 5;
}

// Charge: X flashes faster and faster
void lcdChargeAnim(unsigned long now, unsigned long elapsed) {
  flip = !flip;
  if (flip) drawX(G_IBACK, G_ISLASH);
  else      drawX(G_BACK, G_SLASH);
  lcdNext = now + map(elapsed, 0, CHARGE_MS, 200, 40);
}

// Fire: X strobes, beams shoot out of both sides of the top row
void lcdFireAnim(unsigned long now) {
  flip = !flip;
  if (flip) drawX(G_IBACK, G_ISLASH);
  else      drawX(G_BACK, G_SLASH);

  lcd.setCursor(0, 0);
  for (int c = 0; c <= 6; c++)
    lcd.write((byte)(((c + frame) % 3 == 0) ? '<' : '-'));
  lcd.setCursor(9, 0);
  for (int c = 9; c <= 15; c++)
    lcd.write((byte)(((c - 9) + 3 - (frame % 3)) % 3 == 0 ? '>' : '-'));

  frame++;
  lcdNext = now + 70;
}

// ---------- OLED (visor) ----------
void oledIdle() {
  oled.clearDisplay();
  oled.drawRect(0, BEAM_TOP, 128, BEAM_BOT - BEAM_TOP + 1, SSD1306_WHITE);
  oled.fillRect(scanX, BEAM_TOP + 2, 20, BEAM_BOT - BEAM_TOP - 3, SSD1306_WHITE);
  oled.display();
  scanX += scanDir;
  if (scanX <= 0 || scanX >= 108) scanDir = -scanDir;
}

void oledCharge(unsigned long elapsed) {
  int w = map(elapsed, 0, CHARGE_MS, 0, 128);
  if (w > 128) w = 128;
  oled.clearDisplay();
  oled.drawRect(0, BEAM_TOP, 128, BEAM_BOT - BEAM_TOP + 1, SSD1306_WHITE);
  oled.fillRect(64 - w / 2, BEAM_TOP + 2, w, BEAM_BOT - BEAM_TOP - 3, SSD1306_WHITE);
  oled.display();
}

void oledBlast(int len) {
  oled.clearDisplay();
  for (int x = 0; x < len; x += 4) {
    int hTop = random(3, 14);
    int hBot = random(3, 14);
    oled.fillTriangle(x, BEAM_TOP, x + 4, BEAM_TOP, x + 2, BEAM_TOP - hTop, SSD1306_WHITE);
    oled.fillTriangle(x, BEAM_BOT, x + 4, BEAM_BOT, x + 2, BEAM_BOT + hBot, SSD1306_WHITE);
  }
  oled.fillRect(0, BEAM_TOP, len, BEAM_BOT - BEAM_TOP + 1, SSD1306_WHITE);
  if (len < 128) {
    oled.fillTriangle(len, BEAM_TOP - 10, len, BEAM_BOT + 10, len + 6, 32, SSD1306_WHITE);
  }
  oled.display();
}

// ---------- state changes ----------
void startBlast() {
  laserOff();
  state = CHARGE;
  stateStart = lastOled = millis();
  lcdNext = 0;
  flip = false;
  lcdStatus("CHARGE");
}

void goIdle() {
  state = IDLE;
  laserOff();
  lcdTitleRow();              // restore the text the beams overwrote
  lcdStatus("READY");
  idleFrame = 0;
  lcdNext = 0;
}

void setup() {
  Serial.begin(115200);

  laserOff();                                   // set level first so they don't blip on
  for (int i = 0; i < NUM_LASERS; i++) pinMode(LASER_PINS[i], OUTPUT);
  laserOff();
  pinMode(TOUCH_PIN, INPUT);

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);

  if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED init failed");
    while (true) delay(1000);
  }

  int status = lcd.begin(16, 2);
  if (status) {
    Serial.print("LCD init failed: ");
    Serial.println(status);
    hd44780::fatalError(status);
  }
  lcd.backlight();

  // build inverted X glyphs from the bold ones
  for (int r = 0; r < 8; r++) {
    iBack[r]  = (~bBack[r])  & 0x1F;
    iSlash[r] = (~bSlash[r]) & 0x1F;
  }
  lcd.createChar(G_BACK,   bBack);
  lcd.createChar(G_SLASH,  bSlash);
  lcd.createChar(G_TBACK,  tBack);
  lcd.createChar(G_TSLASH, tSlash);
  lcd.createChar(G_IBACK,  iBack);
  lcd.createChar(G_ISLASH, iSlash);
  lcd.createChar(G_FULL,   chFull);
  lcd.createChar(G_HOLLOW, chHollow);

  randomSeed(analogRead(1));
  lcdTitleRow();
  lcdStatus("READY");
  lcdPower();
}

void loop() {
  bool touched = digitalRead(TOUCH_PIN);
  unsigned long now = millis();

  if (!touched && state != IDLE) goIdle();
  if (touched && state == IDLE) startBlast();

  switch (state) {
    case IDLE:
      if (now - lastOled >= 25) { lastOled = now; oledIdle(); }
      if (now >= lcdNext) lcdIdleAnim(now);
      if (energy < BAR_CELLS && now - lastEnergy >= 250) { lastEnergy = now; energy++; }
      break;

    case CHARGE:
      if (now - lastOled >= 30) { lastOled = now; oledCharge(now - stateStart); }
      if (now >= lcdNext) lcdChargeAnim(now, now - stateStart);
      if (now - stateStart >= CHARGE_MS) {
        beamX = 0;
        lastOled = lastEnergy = now;
        lcdNext = 0;
        frame = 0;
        laserOn();                       // lasers fire with the beam
        lcdStatus("FIRING");
        state = FIRE;
      }
      break;

    case FIRE:
      if (now - lastOled >= 20) {
        lastOled = now;
        beamX += 8;
        if (beamX > 128) beamX = 128;
        oledBlast(beamX);
        if (beamX >= 128) state = SUSTAIN;
      }
      if (now >= lcdNext) lcdFireAnim(now);
      break;

    case SUSTAIN:
      if (now - lastOled >= 40) { lastOled = now; oledBlast(128); }
      if (now >= lcdNext) lcdFireAnim(now);
      break;
  }

  // power bar drains while firing (display only, it doesn't cut the beam)
  if ((state == FIRE || state == SUSTAIN) && energy > 0 && now - lastEnergy >= 500) {
    lastEnergy = now;
    energy--;
  }

  lcdPower();   // only redraws when the value changed
}
