// =====================================================================
//  SRF Smart Home Security - ROOM 2 SENSOR TEST  (wiring picture 2 of 5)
//  Breadboard 2: sound sensor, water leak sensor and the safe (ADXL335),
//  all wired straight to ESP32 #1.
//
//  Shows live values in the Serial Monitor (115200) and on the OLED.
//  When a sensor triggers, the red LED (GPIO 26) lights up.
//
//  Board: NodeMCU-32S      Libraries: Adafruit SSD1306, Adafruit GFX
//
//  Serial Monitor commands (type a letter + Enter):
//    c = re-calibrate (keep the safe still, room quiet, sensor dry)
//    b = turn the short beep on/off when something triggers (default off)
// =====================================================================
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ----- Pins from wiring picture 2 -----
#define PIN_SOUND_DO    13   // KY-038 DO  (digital)
#define PIN_WATER       35   // water sensor S (analog, input only)
#define PIN_ACCEL_X     32   // ADXL335 X  (analog)
#define PIN_ACCEL_Y     33   // ADXL335 Y  (analog)

// ----- Outputs from wiring picture 4 (used to show alerts) -----
#define PIN_LED_RED     26
#define PIN_SIREN       25   // buzzer module: LOW = sound, HIGH = silent
#define PIN_SDA         21
#define PIN_SCL         22

// ----- Thresholds (change them after watching the live values) -----
#define WATER_WET_RAW    800   // above this = water detected (0..4095)
#define SAFE_MOVE_RAW    200   // change from rest position = safe moved
#define SOUND_HOLD_MS    1500  // keep "NOISE" on screen this long

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool oledOk = false;
bool beepOn = false;

int  soundIdle = LOW;            // level of the DO pin when the room is quiet
int  baseX = 0, baseY = 0;       // safe rest position
unsigned long lastNoise = 0;
unsigned long noiseCount = 0;
bool wasWet = false, wasMoved = false;

int readAvg(int pin, int n = 16) {
  long sum = 0;
  for (int i = 0; i < n; i++) sum += analogRead(pin);
  return sum / n;
}

void calibrate() {
  Serial.println("Calibrating... keep the safe still and the room quiet.");
  delay(500);
  soundIdle = digitalRead(PIN_SOUND_DO);
  baseX = readAvg(PIN_ACCEL_X, 64);
  baseY = readAvg(PIN_ACCEL_Y, 64);
  Serial.printf("Done. Sound idle level = %s, safe rest X=%d Y=%d\n",
                soundIdle ? "HIGH" : "LOW", baseX, baseY);
}

void beep() {
  if (!beepOn) return;
  digitalWrite(PIN_SIREN, LOW);
  delay(80);
  digitalWrite(PIN_SIREN, HIGH);
}

void setup() {
  pinMode(PIN_SIREN, OUTPUT);
  digitalWrite(PIN_SIREN, HIGH);          // buzzer quiet
  pinMode(PIN_LED_RED, OUTPUT);
  digitalWrite(PIN_LED_RED, LOW);
  pinMode(PIN_SOUND_DO, INPUT);
  analogReadResolution(12);               // 0..4095

  Serial.begin(115200);
  delay(300);
  Serial.println("\n===== SRF ROOM 2 SENSOR TEST (wiring picture 2) =====");

  Wire.begin(PIN_SDA, PIN_SCL);
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  Serial.println(oledOk ? "OLED ........ OK" : "OLED ........ not found (test still works)");

  calibrate();
  Serial.println("Commands: c = calibrate, b = beep on/off");
}

void loop() {
  // --- Commands ---
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'c') calibrate();
    if (c == 'b') { beepOn = !beepOn; Serial.printf("Beep %s\n", beepOn ? "ON" : "OFF"); }
  }

  // --- Sound: catch even very short claps ---
  if (digitalRead(PIN_SOUND_DO) != soundIdle) {
    if (millis() - lastNoise > 300) {
      noiseCount++;
      Serial.printf(">>> NOISE detected (#%lu)\n", noiseCount);
      beep();
    }
    lastNoise = millis();
  }
  bool noise = millis() - lastNoise < SOUND_HOLD_MS && noiseCount > 0;

  // --- Water + safe, every 300 ms ---
  static unsigned long last = 0;
  if (millis() - last < 300) return;
  last = millis();

  int water = readAvg(PIN_WATER);
  int x = readAvg(PIN_ACCEL_X);
  int y = readAvg(PIN_ACCEL_Y);
  int dx = x - baseX, dy = y - baseY;
  bool wet   = water > WATER_WET_RAW;
  bool moved = abs(dx) > SAFE_MOVE_RAW || abs(dy) > SAFE_MOVE_RAW;

  if (wet && !wasWet)     { Serial.println(">>> WATER detected!");    beep(); }
  if (!wet && wasWet)     { Serial.println("    water gone (dry)"); }
  if (moved && !wasMoved) { Serial.println(">>> SAFE MOVED!");        beep(); }
  if (!moved && wasMoved) { Serial.println("    safe back still"); }
  wasWet = wet; wasMoved = moved;

  digitalWrite(PIN_LED_RED, (noise || wet || moved) ? HIGH : LOW);

  // Live line (every 300 ms)
  Serial.printf("sound:%-6s water:%4d %-4s  safe X:%4d(%+4d) Y:%4d(%+4d) %s\n",
                noise ? "NOISE" : "quiet", water, wet ? "WET" : "dry",
                x, dx, y, dy, moved ? "MOVED" : "still");

  if (oledOk) {
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    oled.println("ROOM 2 SENSOR TEST");
    oled.drawLine(0, 10, 127, 10, SSD1306_WHITE);
    oled.setCursor(0, 16);
    oled.printf("Sound: %s (%lu)\n", noise ? "NOISE!" : "quiet", noiseCount);
    oled.setCursor(0, 28);
    oled.printf("Water: %s %d\n", wet ? "WET!" : "dry", water);
    oled.setCursor(0, 40);
    oled.printf("Safe : %s\n", moved ? "MOVED!" : "still");
    oled.setCursor(0, 52);
    oled.printf("X%+d Y%+d", dx, dy);
    oled.display();
  }
}
