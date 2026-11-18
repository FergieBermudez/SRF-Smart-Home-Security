// =====================================================================
//  SRF Smart Home Security  -  main ESP32 (ESP32 Dev Module, 38 pins)
//  Team 22 - CDA4630 Embedded System Design
//
//  What it does:
//   - Reads the 15 sensors (Room 1, Room 2, Outside)
//   - Alarm modes: DISARMED -> EXIT DELAY -> ARMED -> ENTRY DELAY -> ALARM
//   - Arm / disarm with keypad code (+ #), RFID card, or the website
//   - Website for the phone (all sensors + live camera + arm/disarm)
//   - Telegram message to the phone for alarm, panic, fire, gas, water
//   - Siren, red/green/yellow LEDs, servo door lock, fan, OLED screen
//
//  Libraries (Arduino IDE -> Library Manager):
//   Adafruit MCP23017 Arduino Library, Adafruit SSD1306, Adafruit GFX,
//   MFRC522 (GithubCommunity), ESP32Servo, UniversalTelegramBot, ArduinoJson
//  Board: "NodeMCU-32S" (or "ESP32 Dev Module")
//
//  Pins and settings:  config.h
//  WiFi / code / Telegram:  secrets.h  (copy secrets_example.h -> secrets.h)
// =====================================================================

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <WiFiClientSecure.h>
#include <Wire.h>
#include <SPI.h>
#include <time.h>
#include <Adafruit_MCP23X17.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <MFRC522.h>
#include <ESP32Servo.h>
#include <UniversalTelegramBot.h>

#include "config.h"
#if __has_include("secrets.h")
  #include "secrets.h"
#else
  #warning "secrets.h not found - using secrets_example.h (no real WiFi). Copy it to secrets.h!"
  #include "secrets_example.h"
#endif
#include "web_page.h"

// ---------------------------------------------------------------------
//  Objects
// ---------------------------------------------------------------------
Adafruit_MCP23X17 mcp;
Adafruit_SSD1306  oled(128, 64, &Wire, -1);
MFRC522           rfid(PIN_RFID_SS, PIN_RFID_RST);
Servo             lockServo;
WebServer         server(80);
WiFiClientSecure  tgClient;
UniversalTelegramBot bot(TELEGRAM_BOT_TOKEN, tgClient);

bool mcpOk = false, oledOk = false, rfidOk = false;

// ---------------------------------------------------------------------
//  Alarm state
// ---------------------------------------------------------------------
enum Mode { DISARMED, EXIT_DELAY, ARMED, ENTRY_DELAY, ALARM };
Mode mode = DISARMED;
const char* MODE_ID[]   = {"DISARMED", "EXIT_DELAY", "ARMED", "ENTRY_DELAY", "ALARM"};
const char* MODE_TEXT[] = {"Disarmed", "Leaving... (exit delay)", "Armed", "Enter code! (entry delay)", "ALARM!"};

unsigned long modeStartMs  = 0;
unsigned long sirenUntilMs = 0;   // siren ON until this time (alarm)
unsigned long beepUntilMs  = 0;   // short beeps
unsigned long lastBeepMs   = 0;   // to ignore the sound sensor right after a beep
String alarmReason = "";
int    wrongCodes  = 0;
bool   locked      = false;
bool   fanOn       = false;
bool   sirenOn     = false;

// ---------------------------------------------------------------------
//  Sensor values
// ---------------------------------------------------------------------
struct Sensors {
  float temp = 0;  int gas = 0;  bool gasReady = false, gasAlarm = false;
  bool pir = false, flame = false, sound = false, water = false;
  bool door = false, panic = false, mat = false;
  int  laser = 0;  bool laserBroken = false;
  int  sharp = 0;  bool sharpClose  = false;
  int  dist  = -1; bool distClose   = false;
  int  ax = 0, ay = 0; bool safeMoved = false;
  bool heat = false;
} S, P;   // S = now, P = previous (to detect changes)

int accelBaseX = 0, accelBaseY = 0;
String lastRfid = "";
char   lastKey  = 0;
String typedCode = "";
int    oledPage = 0;     // keypad B switches page
bool   apMode   = false;

// ---------------------------------------------------------------------
//  Event log (shown on the website)
// ---------------------------------------------------------------------
#define LOG_SIZE 10
String logTime[LOG_SIZE], logMsg[LOG_SIZE];
int logCount = 0;

String timeStr() {
  struct tm t;
  char b[16];
  if (getLocalTime(&t, 0)) { strftime(b, sizeof(b), "%H:%M:%S", &t); return String(b); }
  unsigned long s = millis() / 1000;
  snprintf(b, sizeof(b), "+%02lu:%02lu:%02lu", s / 3600, (s / 60) % 60, s % 60);
  return String(b);
}

void logEvent(const String& m) {
  for (int i = LOG_SIZE - 1; i > 0; i--) { logTime[i] = logTime[i - 1]; logMsg[i] = logMsg[i - 1]; }
  logTime[0] = timeStr();
  logMsg[0]  = m;
  if (logCount < LOG_SIZE) logCount++;
  Serial.println("[EVENT] " + m);
}

// ---------------------------------------------------------------------
//  Telegram (small queue so the alarm never waits for the internet)
// ---------------------------------------------------------------------
#define TG_QUEUE 6
String tgQueue[TG_QUEUE];
int tgHead = 0, tgTail = 0;
unsigned long tgLastSend = 0;

bool telegramEnabled() {
  return String(TELEGRAM_BOT_TOKEN) != "YOUR_BOT_TOKEN" && String(TELEGRAM_CHAT_ID) != "YOUR_CHAT_ID";
}

void notifyPhone(const String& msg) {
  if (!telegramEnabled()) return;
  int next = (tgTail + 1) % TG_QUEUE;
  if (next == tgHead) return;          // queue full, drop
  tgQueue[tgTail] = msg;
  tgTail = next;
}

void processTelegram() {
  if (tgHead == tgTail) return;
  if (WiFi.status() != WL_CONNECTED) return;
  if (millis() - tgLastSend < 1500) return;
  String text = tgQueue[tgHead];
  text += "\n\nWebsite: http://" + WiFi.localIP().toString();
  text += "\nCamera: http://" + String(CAMERA_IP);
  bool ok = bot.sendMessage(TELEGRAM_CHAT_ID, text, "");
  Serial.println(ok ? "[TELEGRAM] sent" : "[TELEGRAM] failed");
  tgHead = (tgHead + 1) % TG_QUEUE;
  tgLastSend = millis();
}

// ---------------------------------------------------------------------
//  Outputs
// ---------------------------------------------------------------------
void beep(unsigned int ms) {
  beepUntilMs = millis() + ms;
  lastBeepMs  = millis() + ms;
}

void setLock(bool lockIt) {
  locked = lockIt;
  lockServo.write(lockIt ? SERVO_LOCKED_DEG : SERVO_UNLOCKED_DEG);
}

void updateOutputs() {
  unsigned long now = millis();
  bool blink = (now / 500) % 2;

  // Siren
  sirenOn = (mode == ALARM && now < sirenUntilMs) || now < beepUntilMs;
  digitalWrite(PIN_SIREN, sirenOn ? SIREN_ACTIVE : !SIREN_ACTIVE);

  // Red = alarm, Green = armed (blinks in delays)
  digitalWrite(PIN_LED_RED,   mode == ALARM ? blink : LOW);
  bool green = (mode == ARMED) || ((mode == EXIT_DELAY || mode == ENTRY_DELAY) && blink);
  digitalWrite(PIN_LED_GREEN, green ? HIGH : LOW);

  // Yellow = WiFi (solid connected, blinking = not connected / own network)
  bool wifiOk = WiFi.status() == WL_CONNECTED;
  digitalWrite(PIN_LED_YELLOW, wifiOk ? HIGH : blink);

  // Fan
  fanOn = S.temp >= FAN_ON_TEMP_C;
  digitalWrite(PIN_FAN, fanOn ? HIGH : LOW);
}

bool sirenIsOn() { return sirenOn; }

// ---------------------------------------------------------------------
//  Modes
// ---------------------------------------------------------------------
void setMode(Mode m) {
  mode = m;
  modeStartMs = millis();
}

void triggerAlarm(const String& reason, unsigned int sirenSeconds) {
  if (mode == ALARM) {             // already in alarm: just log it
    logEvent("Also: " + reason);
    return;
  }
  alarmReason = reason;
  setMode(ALARM);
  sirenUntilMs = millis() + (unsigned long)sirenSeconds * 1000UL;
  logEvent("ALARM: " + reason);
  notifyPhone("ALARM! " + reason);
}

void startExitDelay(const String& who) {
  wrongCodes = 0;
  setMode(EXIT_DELAY);
  logEvent("Arming (" + who + ") - " + String(EXIT_DELAY_S) + " s to leave");
}

void disarm(const String& who) {
  wrongCodes = 0;
  sirenUntilMs = 0;
  alarmReason = "";
  setMode(DISARMED);
  setLock(false);
  logEvent("Disarmed (" + who + ")");
  notifyPhone("System disarmed (" + who + ")");
}

int countdownLeft() {
  unsigned long el = (millis() - modeStartMs) / 1000;
  if (mode == EXIT_DELAY)  return max(0, (int)EXIT_DELAY_S  - (int)el);
  if (mode == ENTRY_DELAY) return max(0, (int)ENTRY_DELAY_S - (int)el);
  return 0;
}

// Code from keypad, RFID or website. Correct code = arm if disarmed, disarm otherwise.
bool checkCode(const String& code, const String& who) {
  if (code == ALARM_CODE) {
    if (mode == DISARMED) startExitDelay(who);
    else                  disarm(who);
    return true;
  }
  wrongCodes++;
  beep(400);
  logEvent("Wrong code (" + who + ") " + String(wrongCodes) + "/" + String(MAX_WRONG_CODES));
  if (mode != DISARMED && wrongCodes >= MAX_WRONG_CODES) triggerAlarm("Too many wrong codes", ALARM_SIREN_S);
  return false;
}

// ---------------------------------------------------------------------
//  Reading sensors
// ---------------------------------------------------------------------
int readAvg(int pin, int n = 8) {
  long sum = 0;
  for (int i = 0; i < n; i++) sum += analogRead(pin);
  return sum / n;
}

int readUltrasonicCm() {
  digitalWrite(PIN_US_TRIG, LOW);  delayMicroseconds(2);
  digitalWrite(PIN_US_TRIG, HIGH); delayMicroseconds(10);
  digitalWrite(PIN_US_TRIG, LOW);
  unsigned long us = pulseIn(PIN_US_ECHO, HIGH, 25000UL);   // max ~4 m
  if (us == 0) return -1;
  return (int)(us / 58);
}

void calibrateAccel() {
  accelBaseX = readAvg(PIN_ACCEL_X, 32);
  accelBaseY = readAvg(PIN_ACCEL_Y, 32);
}

void readSensors() {
  static unsigned long lastUs = 0;

  // --- Analog ---
  long mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_TEMP);
  mv /= 8;
  S.temp = (mv - 500) / 10.0;                 // MCP9700: 500 mV at 0 C, 10 mV per C
  S.heat = S.temp >= HEAT_ALARM_TEMP_C;

  S.gas      = readAvg(PIN_GAS);
  S.gasReady = millis() > GAS_WARMUP_MS;
  S.gasAlarm = S.gasReady && S.gas >= GAS_ALARM_RAW;

  S.laser       = readAvg(PIN_LASER_LDR);
  S.laserBroken = S.laser < LASER_BROKEN_RAW;

  S.sharp      = readAvg(PIN_SHARP_IR);
  S.sharpClose = S.sharp > SHARP_CLOSE_RAW;

  S.ax = readAvg(PIN_ACCEL_X);
  S.ay = readAvg(PIN_ACCEL_Y);
  S.safeMoved = abs(S.ax - accelBaseX) > ACCEL_MOVE_RAW || abs(S.ay - accelBaseY) > ACCEL_MOVE_RAW;

  if (millis() - lastUs > 150) {
    lastUs = millis();
    S.dist = readUltrasonicCm();
    S.distClose = S.dist > 0 && S.dist < ULTRASONIC_CLOSE_CM;
  }

  // --- Digital sensors on the MCP23017 (port A) ---
  if (mcpOk) {
    uint8_t a = mcp.readGPIOA();
    auto lvl = [&](int bit) { return (a >> bit) & 1 ? HIGH : LOW; };
    S.pir   = lvl(MCP_PIR)   == PIR_ACTIVE;
    S.flame = lvl(MCP_FLAME) == FLAME_ACTIVE;
    S.sound = lvl(MCP_SOUND) == SOUND_ACTIVE;
    S.water = lvl(MCP_WATER) == WATER_ACTIVE;
    S.door  = lvl(MCP_DOOR)  == DOOR_OPEN_LEVEL;
    S.panic = lvl(MCP_PANIC) == PANIC_ACTIVE;
    S.mat   = lvl(MCP_MAT)   == MAT_ACTIVE;
  }
}

// ---------------------------------------------------------------------
//  Keypad 4x4 on MCP23017 port B (rows GPB0-3 outputs, cols GPB4-7 inputs)
// ---------------------------------------------------------------------
const char KEYS[4][4] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};

char scanKeypad() {
  if (!mcpOk) return 0;
  for (int r = 0; r < 4; r++) {
    uint8_t out = 0xFF & ~(1 << r);           // this row LOW, others HIGH
    mcp.writeGPIOB(out);
    delayMicroseconds(50);
    uint8_t in = mcp.readGPIOB();
    for (int c = 0; c < 4; c++) {
      if (!(in & (1 << (4 + c)))) { mcp.writeGPIOB(0xFF); return KEYS[r][c]; }
    }
  }
  mcp.writeGPIOB(0xFF);
  return 0;
}

void handleKeypad() {
  static char prev = 0;
  static unsigned long lastScan = 0;
  if (millis() - lastScan < 30) return;
  lastScan = millis();

  char k = scanKeypad();
  if (k == prev) return;     // only act when a key is newly pressed
  prev = k;
  if (!k) return;

  lastKey = k;
  beep(40);
  if (k >= '0' && k <= '9') {
    if (typedCode.length() < 8) typedCode += k;
  } else if (k == '*') {
    typedCode = "";
  } else if (k == '#') {
    checkCode(typedCode, "keypad");
    typedCode = "";
  } else if (k == 'B') {
    oledPage = (oledPage + 1) % 2;
  }
}

// ---------------------------------------------------------------------
//  RFID
// ---------------------------------------------------------------------
void handleRfid() {
  static unsigned long lastCheck = 0;
  if (!rfidOk || millis() - lastCheck < 200) return;
  lastCheck = millis();
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;

  String uid = "";
  for (byte i = 0; i < rfid.uid.size; i++) {
    char b[4];
    snprintf(b, sizeof(b), "%02X", rfid.uid.uidByte[i]);
    if (i) uid += " ";
    uid += b;
  }
  rfid.PICC_HaltA();
  lastRfid = uid;
  Serial.println("[RFID] card UID: " + uid + "  (copy this into AUTHORIZED_CARDS in config.h)");

  bool ok = false;
  for (auto card : AUTHORIZED_CARDS) if (uid.equalsIgnoreCase(card)) ok = true;
  if (ok) checkCode(ALARM_CODE, "RFID card");
  else    checkCode("x", "unknown card " + uid);
}

// ---------------------------------------------------------------------
//  Alarm rules (runs every loop)
// ---------------------------------------------------------------------
#define ROSE(f) (S.f && !P.f)     // became active just now

void runAlarmLogic() {
  unsigned long now = millis();

  // 1) Safety sensors: ALWAYS on, even when disarmed
  if (ROSE(flame))    { triggerAlarm("Fire detected (kitchen)", ALARM_SIREN_S); }
  if (ROSE(gasAlarm)) { triggerAlarm("Gas / smoke detected (kitchen)", ALARM_SIREN_S); }
  if (ROSE(water))    { triggerAlarm("Water leak (bathroom)", ALARM_SIREN_S); }
  if (ROSE(heat))     { triggerAlarm("Very high temperature: " + String(S.temp, 1) + " C", ALARM_SIREN_S); }
  if (ROSE(panic))    { triggerAlarm("PANIC BUTTON pressed (living room)", PANIC_SIREN_S); }

  // 2) Delays
  if (mode == EXIT_DELAY) {
    static int lastSec = -1;
    int left = countdownLeft();
    if (left != lastSec) { lastSec = left; if (left > 0) beep(60); }
    if (left == 0) {
      setMode(ARMED);
      setLock(true);
      calibrateAccel();                 // safe rest position = now
      P.safeMoved = S.safeMoved = false;
      logEvent("System ARMED");
      notifyPhone("System armed");
    }
  }
  if (mode == ENTRY_DELAY && countdownLeft() == 0) {
    triggerAlarm("Front door opened, no code entered", ALARM_SIREN_S);
  }

  // 3) Intruder sensors: only when ARMED
  if (mode == ARMED) {
    bool soundOk = now - lastBeepMs > 1000;   // ignore our own beeps
    if (ROSE(door)) {
      setMode(ENTRY_DELAY);
      logEvent("Front door opened - enter code");
    }
    if (ROSE(pir))                 triggerAlarm("Motion in living room", ALARM_SIREN_S);
    if (ROSE(laserBroken))         triggerAlarm("Laser beam broken (hallway)", ALARM_SIREN_S);
    if (ROSE(safeMoved))           triggerAlarm("Safe was moved (bedroom)", ALARM_SIREN_S);
    if (ROSE(sound) && soundOk)    triggerAlarm("Loud noise in bedroom", ALARM_SIREN_S);

    // Outside: only a warning, no siren
    static unsigned long lastOutside = 0;
    String who = "";
    if (ROSE(mat))        who = "Someone stepped on the door mat";
    if (ROSE(distClose))  who = "Someone at the entrance (ultrasonic)";
    if (ROSE(sharpClose)) who = "Something in the garage (IR)";
    if (who.length()) {
      beep(150);
      logEvent("Warning: " + who);
      if (now - lastOutside > 30000) { notifyPhone("Warning: " + who); lastOutside = now; }
    }
  }
}

// ---------------------------------------------------------------------
//  OLED screen
// ---------------------------------------------------------------------
void drawOled() {
  static unsigned long last = 0;
  if (!oledOk || millis() - last < 250) return;
  last = millis();

  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);

  if (oledPage == 0) {
    oled.println("SRF Home Security");
    oled.setTextSize(2);
    oled.setCursor(0, 12);
    if (mode == ALARM)            oled.println("ALARM!");
    else if (mode == ARMED)       oled.println("ARMED");
    else if (mode == DISARMED)    oled.println("DISARMED");
    else { oled.print(mode == EXIT_DELAY ? "EXIT " : "ENTER "); oled.println(countdownLeft()); }
    oled.setTextSize(1);
    oled.setCursor(0, 32);
    if (mode == ALARM) oled.println(alarmReason.substring(0, 21));
    oled.print("Code: ");
    for (unsigned i = 0; i < typedCode.length(); i++) oled.print('*');
    oled.println();
    oled.setCursor(0, 56);
    if (WiFi.status() == WL_CONNECTED) oled.print(WiFi.localIP());
    else if (apMode)                   oled.print("AP 192.168.4.1");
    else                               oled.print("No WiFi");
  } else {
    oled.printf("T:%.1fC  Gas:%d\n", S.temp, S.gas);
    oled.printf("PIR:%d Fl:%d Snd:%d W:%d\n", S.pir, S.flame, S.sound, S.water);
    oled.printf("Door:%d Mat:%d Pan:%d\n", S.door, S.mat, S.panic);
    oled.printf("Laser:%d Sharp:%d\n", S.laser, S.sharp);
    oled.printf("Dist:%dcm\n", S.dist);
    oled.printf("Acc X:%d Y:%d\n", S.ax, S.ay);
    oled.printf("Key:%c  (B=page)\n", lastKey ? lastKey : '-');
  }
  oled.display();
}

// ---------------------------------------------------------------------
//  Website
// ---------------------------------------------------------------------
String jsonBool(bool b) { return b ? "true" : "false"; }

String jsonEscape(const String& s) {
  String o;
  for (unsigned i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') o += '\\';
    if ((uint8_t)c >= 32) o += c;
  }
  return o;
}

void handleStatus() {
  String j;
  j.reserve(1500);
  j += "{\"mode\":\"" + String(MODE_ID[mode]) + "\"";
  j += ",\"modeText\":\"" + String(MODE_TEXT[mode]) + "\"";
  j += ",\"countdown\":" + String(countdownLeft());
  j += ",\"alarmReason\":\"" + jsonEscape(alarmReason) + "\"";
  j += ",\"uptime\":" + String(millis() / 1000);
  j += ",\"camIp\":\"" + String(CAMERA_IP) + "\"";
  j += ",\"heatAlarm\":" + String(HEAT_ALARM_TEMP_C, 1);
  j += ",\"sensors\":{";
  j += "\"temp\":" + String(S.temp, 1);
  j += ",\"gas\":" + String(S.gas) + ",\"gasReady\":" + jsonBool(S.gasReady) + ",\"gasAlarm\":" + jsonBool(S.gasAlarm);
  j += ",\"pir\":" + jsonBool(S.pir) + ",\"flame\":" + jsonBool(S.flame);
  j += ",\"sound\":" + jsonBool(S.sound) + ",\"water\":" + jsonBool(S.water);
  j += ",\"door\":" + jsonBool(S.door) + ",\"panic\":" + jsonBool(S.panic) + ",\"mat\":" + jsonBool(S.mat);
  j += ",\"laser\":" + String(S.laser) + ",\"laserBroken\":" + jsonBool(S.laserBroken);
  j += ",\"sharp\":" + String(S.sharp) + ",\"sharpClose\":" + jsonBool(S.sharpClose);
  j += ",\"dist\":" + String(S.dist) + ",\"distClose\":" + jsonBool(S.distClose);
  j += ",\"ax\":" + String(S.ax) + ",\"ay\":" + String(S.ay) + ",\"safeMoved\":" + jsonBool(S.safeMoved);
  j += ",\"rfid\":\"" + jsonEscape(lastRfid) + "\"";
  j += ",\"key\":\"" + (lastKey ? String(lastKey) : String("")) + "\"";
  j += "},\"outputs\":{";
  j += "\"siren\":" + jsonBool(sirenIsOn()) + ",\"locked\":" + jsonBool(locked) + ",\"fan\":" + jsonBool(fanOn);
  j += "},\"events\":[";
  for (int i = 0; i < logCount; i++) {
    if (i) j += ",";
    j += "{\"t\":\"" + logTime[i] + "\",\"m\":\"" + jsonEscape(logMsg[i]) + "\"}";
  }
  j += "]}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", j);
}

void handleArm() {
  String code = server.arg("code");
  if (mode != DISARMED) { server.send(409, "text/plain", "Already armed"); return; }
  if (checkCode(code, "website")) server.send(200, "text/plain", "Arming - " + String(EXIT_DELAY_S) + " s to leave");
  else                            server.send(403, "text/plain", "Wrong code");
}

void handleDisarm() {
  String code = server.arg("code");
  if (mode == DISARMED) { server.send(409, "text/plain", "Already disarmed"); return; }
  if (checkCode(code, "website")) server.send(200, "text/plain", "Disarmed");
  else                            server.send(403, "text/plain", "Wrong code");
}

void handleSilence() {
  if (server.arg("code") != ALARM_CODE) { server.send(403, "text/plain", "Wrong code"); return; }
  sirenUntilMs = 0;
  logEvent("Siren silenced (website)");
  server.send(200, "text/plain", "Siren off (alarm still on until you disarm)");
}

void setupWeb() {
  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html", WEB_PAGE); });
  server.on("/api/status",  HTTP_GET,  handleStatus);
  server.on("/api/arm",     HTTP_POST, handleArm);
  server.on("/api/disarm",  HTTP_POST, handleDisarm);
  server.on("/api/silence", HTTP_POST, handleSilence);
  server.onNotFound([]() { server.send(404, "text/plain", "Not found"); });
  server.begin();
}

// ---------------------------------------------------------------------
//  WiFi
// ---------------------------------------------------------------------
void setupWifi() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi '" WIFI_SSID "'");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 15000) {
    delay(300);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("WiFi OK. Open on your phone:  http://" + WiFi.localIP().toString());
    configTzTime("EST5EDT,M3.2.0,M11.1.0", "pool.ntp.org");   // Florida time for the log
  } else {
    // Make our own network so the website still works for the demo
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(FALLBACK_AP_SSID, FALLBACK_AP_PASS);
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);   // keep trying the house WiFi
    apMode = true;
    Serial.println("House WiFi not found. Join WiFi '" FALLBACK_AP_SSID "' and open http://192.168.4.1");
  }

  if (MDNS.begin("srf-security")) {
    MDNS.addService("http", "tcp", 80);
    Serial.println("Also works as:  http://srf-security.local");
  }
  tgClient.setInsecure();   // simple for a class project (no certificate check)
}

// ---------------------------------------------------------------------
//  Serial debug
// ---------------------------------------------------------------------
void printSensors() {
  static unsigned long last = 0;
  if (millis() - last < 2000) return;
  last = millis();
  Serial.printf("[%s] T=%.1fC gas=%d%s PIR=%d flame=%d sound=%d water=%d door=%d panic=%d mat=%d "
                "laser=%d%s sharp=%d dist=%dcm acc=%d,%d%s\n",
                MODE_ID[mode], S.temp, S.gas, S.gasReady ? "" : "(warmup)",
                S.pir, S.flame, S.sound, S.water, S.door, S.panic, S.mat,
                S.laser, S.laserBroken ? "(BROKEN)" : "", S.sharp, S.dist,
                S.ax, S.ay, S.safeMoved ? "(MOVED)" : "");
}

// ---------------------------------------------------------------------
//  setup / loop
// ---------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n===== SRF Smart Home Security - Team 22 =====");

  // Outputs (siren first: the buzzer module sounds when its pin is LOW)
  pinMode(PIN_SIREN, OUTPUT);      digitalWrite(PIN_SIREN, !SIREN_ACTIVE);
  pinMode(PIN_FAN, OUTPUT);        digitalWrite(PIN_FAN, LOW);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_YELLOW, OUTPUT);
  pinMode(PIN_US_TRIG, OUTPUT);
  pinMode(PIN_US_ECHO, INPUT);
  analogReadResolution(12);        // 0 - 4095 (default range is about 0 - 3.3 V)

  lockServo.setPeriodHertz(50);
  lockServo.attach(PIN_SERVO, 500, 2400);
  setLock(false);

  // I2C: MCP23017 + OLED
  Wire.begin(PIN_SDA, PIN_SCL);
  mcpOk = mcp.begin_I2C(MCP_ADDRESS, &Wire);
  Serial.println(mcpOk ? "MCP23017 ........ OK" : "MCP23017 ........ NOT FOUND (check SDA/SCL/address)");
  if (mcpOk) {
    for (int p = 0; p < 8; p++) mcp.pinMode(p, INPUT);
    mcp.pinMode(MCP_DOOR, INPUT_PULLUP);                                   // reed switch to GND
    for (int r = 0; r < 4; r++) mcp.pinMode(MCP_KEY_ROW0 + r, OUTPUT);     // keypad rows
    for (int c = 0; c < 4; c++) mcp.pinMode(MCP_KEY_COL0 + c, INPUT_PULLUP); // keypad cols
    mcp.writeGPIOB(0xFF);
  }
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDRESS);
  Serial.println(oledOk ? "OLED ............ OK" : "OLED ............ NOT FOUND");
  if (oledOk) {
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    oled.println("SRF Home Security");
    oled.println("Starting WiFi...");
    oled.display();
  }

  // RFID (SPI)
  SPI.begin();
  rfid.PCD_Init();
  byte v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  rfidOk = !(v == 0x00 || v == 0xFF);
  Serial.println(rfidOk ? "RFID RC522 ...... OK" : "RFID RC522 ...... NOT FOUND (3.3V only!)");

  calibrateAccel();
  Serial.println("Safe accelerometer rest position saved - keep the safe still at power on.");

  setupWifi();
  setupWeb();

  readSensors();
  P = S;
  logEvent("System started");
  notifyPhone("SRF Smart Home Security is online");
}

void loop() {
  server.handleClient();
  readSensors();
  handleKeypad();
  handleRfid();
  runAlarmLogic();
  P = S;
  updateOutputs();
  drawOled();
  processTelegram();
  printSensors();
}
