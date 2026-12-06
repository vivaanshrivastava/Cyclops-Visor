#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define SDA_PIN 8
#define SCL_PIN 9
#define LASER_PIN 4   // GPIO 4 -> 100 ohm resistor -> laser +
#define TOUCH_PIN 10  // touch sensor I/O

#define BEAM_TOP 26   // core beam occupies y = 26..37
#define BEAM_BOT 37

Adafruit_SSD1306 oled(128, 64, &Wire, -1);

enum State { IDLE, CHARGE, FIRE, SUSTAIN };
State state = IDLE;

unsigned long stateStart = 0;
unsigned long lastStep = 0;
int beamX = 0;

void laserOn()  { digitalWrite(LASER_PIN, HIGH); }
void laserOff() { digitalWrite(LASER_PIN, LOW); }

void screenOff() {
  laserOff();
  oled.clearDisplay();
  oled.display();
  oled.ssd1306_command(SSD1306_DISPLAYOFF);
}

void startBlast() {
  oled.ssd1306_command(SSD1306_DISPLAYON);
  laserOff();                        // laser stays off while charging
  state = CHARGE;
  stateStart = lastStep = millis();
}

// Draws the beam from the left edge to 'len', with flames above and below
void drawBlast(int len) {
  oled.clearDisplay();

  // flames: random triangles that change every frame
  for (int x = 0; x < len; x += 4) {
    int hTop = random(3, 14);
    int hBot = random(3, 14);
    oled.fillTriangle(x, BEAM_TOP, x + 4, BEAM_TOP, x + 2, BEAM_TOP - hTop, SSD1306_WHITE);
    oled.fillTriangle(x, BEAM_BOT, x + 4, BEAM_BOT, x + 2, BEAM_BOT + hBot, SSD1306_WHITE);
  }

  // core beam
  oled.fillRect(0, BEAM_TOP, len, BEAM_BOT - BEAM_TOP + 1, SSD1306_WHITE);

  // bright flared head while the beam is still travelling
  if (len < 128) {
    oled.fillTriangle(len, BEAM_TOP - 10, len, BEAM_BOT + 10, len + 6, 32, SSD1306_WHITE);
  }

  oled.display();
}

void drawCharge(unsigned long elapsed) {
  int w = map(elapsed, 0, 500, 0, 128);
  if (w > 128) w = 128;
  oled.clearDisplay();
  oled.drawRect(0, BEAM_TOP, 128, BEAM_BOT - BEAM_TOP + 1, SSD1306_WHITE);        // visor slit
  oled.fillRect(64 - w / 2, BEAM_TOP + 2, w, BEAM_BOT - BEAM_TOP - 3, SSD1306_WHITE); // fills from center
  oled.display();
}

void setup() {
  Serial.begin(115200);

  pinMode(LASER_PIN, OUTPUT);
  laserOff();
  pinMode(TOUCH_PIN, INPUT);

  Wire.begin(SDA_PIN, SCL_PIN);
  Wire.setClock(400000);

  if (!oled.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
    Serial.println("OLED init failed");
    while (true) delay(1000);
  }

  randomSeed(analogRead(1));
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
      if (now - lastStep >= 30) {
        lastStep = now;
        drawCharge(now - stateStart);
      }
      if (now - stateStart >= 500) {
        beamX = 0;
        lastStep = now;
        laserOn();                   // laser fires with the beam
        state = FIRE;
      }
      break;

    case FIRE:
      // Beam travels from the left end to the right end
      if (now - lastStep >= 20) {
        lastStep = now;
        beamX += 8;
        if (beamX > 128) beamX = 128;
        drawBlast(beamX);
        if (beamX >= 128) state = SUSTAIN;
      }
      break;

    case SUSTAIN:
      // Full-width beam, flames keep flickering, laser solid
      if (now - lastStep >= 40) {
        lastStep = now;
        drawBlast(128);
      }
      break;

    default:
      break;
  }
}
