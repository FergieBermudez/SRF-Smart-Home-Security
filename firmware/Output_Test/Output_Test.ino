// =====================================================================
//  SRF Smart Home Security - OUTPUT TEST  (wiring picture 4 of 4)
//  Tests every output on Breadboard 1, one by one, and shows each step
//  on the OLED screen and in the Serial Monitor (115200).
//
//  Board: NodeMCU-32S (or ESP32 Dev Module)
//  Libraries: Adafruit SSD1306, Adafruit GFX, ESP32Servo
//
//  Serial Monitor commands (type a letter + Enter):
//    a = auto test (default)   p = pause auto test
//    r / g / y = red / green / yellow LED on-off
//    s = short siren beep      l = lock (servo 90)   u = unlock (servo 0)
//    f = fan on-off            o = all outputs off
// =====================================================================
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <ESP32Servo.h>

// ----- Pins from wiring picture 4 -----
#define PIN_LED_RED     26   // alarm LED   (330 ohm)
#define PIN_LED_GREEN   14   // armed LED   (330 ohm)
#define PIN_LED_YELLOW  2    // WiFi LED    (330 ohm)
#define PIN_SIREN       25   // buzzer module I/O (low-level trigger)
#define PIN_SERVO       4    // SG90 door lock signal
#define PIN_FAN         15   // 2N2222 base through 1k
#define PIN_SDA         21   // OLED SDA
#define PIN_SCL         22   // OLED SCL
#define OLED_ADDRESS    0x3C

// Buzzer module is "low-level trigger": LOW = sound, HIGH = silent
#define SIREN_ON        LOW
#define SIREN_OFF       HIGH

#define SERVO_LOCKED    90
#define SERVO_UNLOCKED  0

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
Servo lockServo;
bool oledOk = false;
bool autoMode = true;
int  step = 0;
unsigned long lastStep = 0;

bool redOn = false, greenOn = false, yellowOn = false, fanOn = false;

void show(const char* big, const char* small) {
  Serial.printf("[TEST] %-10s %s\n", big, small);
  if (!oledOk) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.println("SRF OUTPUT TEST");
  oled.drawLine(0, 10, 127, 10, SSD1306_WHITE);
  oled.setTextSize(2);
  oled.setCursor(0, 18);
  oled.println(big);
  oled.setTextSize(1);
  oled.setCursor(0, 44);
  oled.println(small);
  oled.display();
}

void allOff() {
  digitalWrite(PIN_LED_RED, LOW);
  digitalWrite(PIN_LED_GREEN, LOW);
  digitalWrite(PIN_LED_YELLOW, LOW);
  digitalWrite(PIN_SIREN, SIREN_OFF);
  digitalWrite(PIN_FAN, LOW);
  redOn = greenOn = yellowOn = fanOn = false;
}

void beep(int ms) {
  digitalWrite(PIN_SIREN, SIREN_ON);
  delay(ms);
  digitalWrite(PIN_SIREN, SIREN_OFF);
}

// One step of the automatic test (every 2.5 s)
void runStep() {
  allOff();
  switch (step) {
    case 0: digitalWrite(PIN_LED_RED, HIGH);    show("RED LED", "GPIO 26 - alarm");   break;
    case 1: digitalWrite(PIN_LED_GREEN, HIGH);  show("GREEN LED", "GPIO 14 - armed"); break;
    case 2: digitalWrite(PIN_LED_YELLOW, HIGH); show("YELLOW", "GPIO 2 - WiFi LED");  break;
    case 3: show("SIREN", "GPIO 25 - 0.3 s beep"); beep(300);                         break;
    case 4: lockServo.write(SERVO_LOCKED);      show("LOCKED", "GPIO 4 - servo 90");  break;
    case 5: lockServo.write(SERVO_UNLOCKED);    show("UNLOCKED", "GPIO 4 - servo 0"); break;
    case 6: digitalWrite(PIN_FAN, HIGH);        show("FAN ON", "GPIO 15 - 2N2222");   break;
    case 7:                                     show("FAN OFF", "test again in 2 s"); break;
  }
  step = (step + 1) % 8;
}

void handleSerial() {
  if (!Serial.available()) return;
  char c = Serial.read();
  if (c == '\n' || c == '\r' || c == ' ') return;
  autoMode = (c == 'a');
  switch (c) {
    case 'a': step = 0; show("AUTO TEST", "running..."); break;
    case 'p': allOff(); show("PAUSED", "type a letter"); break;
    case 'r': redOn = !redOn;       digitalWrite(PIN_LED_RED, redOn);       show(redOn ? "RED ON" : "RED OFF", "GPIO 26"); break;
    case 'g': greenOn = !greenOn;   digitalWrite(PIN_LED_GREEN, greenOn);   show(greenOn ? "GREEN ON" : "GREEN OFF", "GPIO 14"); break;
    case 'y': yellowOn = !yellowOn; digitalWrite(PIN_LED_YELLOW, yellowOn); show(yellowOn ? "YELLOW ON" : "YELLOW OFF", "GPIO 2"); break;
    case 's': show("SIREN", "GPIO 25 - beep"); beep(300); break;
    case 'l': lockServo.write(SERVO_LOCKED);   show("LOCKED", "servo 90"); break;
    case 'u': lockServo.write(SERVO_UNLOCKED); show("UNLOCKED", "servo 0"); break;
    case 'f': fanOn = !fanOn; digitalWrite(PIN_FAN, fanOn); show(fanOn ? "FAN ON" : "FAN OFF", "GPIO 15"); break;
    case 'o': allOff(); show("ALL OFF", ""); break;
    default:  Serial.println("Unknown letter. Use: a p r g y s l u f o"); break;
  }
}

void setup() {
  // Siren first: the module beeps if its pin is LOW, so make it HIGH right away
  pinMode(PIN_SIREN, OUTPUT);
  digitalWrite(PIN_SIREN, SIREN_OFF);
  pinMode(PIN_FAN, OUTPUT);
  digitalWrite(PIN_FAN, LOW);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_YELLOW, OUTPUT);
  allOff();

  Serial.begin(115200);
  delay(300);
  Serial.println("\n===== SRF OUTPUT TEST (wiring picture 4) =====");

  Wire.begin(PIN_SDA, PIN_SCL);
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS);
  Serial.println(oledOk ? "OLED ........ OK"
                        : "OLED ........ NOT FOUND (check SDA=21, SCL=22, VCC=3.3V, address 0x3C)");

  lockServo.setPeriodHertz(50);
  lockServo.attach(PIN_SERVO, 500, 2400);
  lockServo.write(SERVO_UNLOCKED);

  Serial.println("Auto test starts. Commands: a p r g y s l u f o");
  show("HELLO", "Team 22 - SRF");
  delay(1500);
}

void loop() {
  handleSerial();
  if (autoMode && millis() - lastStep > 2500) {
    lastStep = millis();
    runStep();
  }
}
