// =====================================================================
//  SRF Smart Home Security - ROOM 1 SENDER  (Breadboard 1, picture 1)
//  Living room + kitchen: motion, flame, panic button, gas/smoke and
//  temperature. Sends them WIRELESSLY to the main ESP32 with ESP-NOW.
//
//  Board: NodeMCU-32S      No extra libraries needed
//  Wiring (picture 1): Sharp IR Vo -> 32 (motion, replaces the PIR),
//                      flame DO -> 39, panic I/O -> 34,
//                      MQ-2 AO (10k/20k divider) -> 36, MCP9700 VOUT -> 35
//  Sharp IR: Vcc -> 5V pin (bottom left, next to USB), GND -> GND strip
//  Serial Monitor 115200:  c = re-calibrate the flame sensor (no flame!)
// =====================================================================
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#define PIN_MOTION_IR   32     // Sharp GP2Y0A21 Vo (analog) - replaces the PIR
#define PIN_FLAME       39     // KY-026 DO   (input only)
#define PIN_PANIC       34     // TTP223 I/O  (HIGH = touched, input only)
#define PIN_GAS         36     // MQ-2 AO through 10k/20k divider (VP)
#define PIN_TEMP        35     // MCP9700 VOUT
#define PIN_LED         2      // blue LED on the board: blinks when it sends

#define MOTION_CM       40     // something closer than this = motion
#define MOTION_HOLD_MS  3000   // keep "motion" on for 3 s after it is seen
#define GAS_ALARM_RAW   700    // above this = gas/smoke (0..4095). Lower = more sensitive
#define GAS_WARMUP_MS   60000  // MQ-2 needs ~1 minute to warm up
#define HEAT_ALARM_C    50.0   // very hot = alarm
#define SEND_EVERY_MS   200
#define WIFI_CHANNEL    1      // must be the same on all ESP32s

// ----- The message (MUST be the same in the receiver) -----
typedef struct __attribute__((packed)) {
  uint32_t magic;       // 'SRF1'
  uint32_t seq;
  uint8_t  motion;      // 1 = something moved in front of the IR sensor
  uint8_t  flame;       // 1 = fire
  uint8_t  panic;       // 1 = panic button touched
  uint8_t  gasAlarm;    // 1 = gas/smoke above limit
  uint8_t  gasReady;    // 0 = MQ-2 still warming up
  uint8_t  heat;        // 1 = temperature above HEAT_ALARM_C
  int16_t  gas;         // raw 0..4095
  int16_t  temp10;      // temperature x10 (253 = 25.3 C)
  uint32_t panicCount;
} Room1Msg;
#define ROOM1_MAGIC 0x53524631UL

uint8_t broadcastAddr[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
Room1Msg msg = {};
int flameIdle = HIGH;          // level of flame DO with no fire (learned at start)
unsigned long flameSince = 0;  // flame must stay on 300 ms (ignores light flicker)
unsigned long lastSend = 0;
unsigned long lastMotionMs = 0;
int motionCm = 80;
Room1Msg sent = {};

int readAvg(int pin, int n = 16) {
  long s = 0;
  for (int i = 0; i < n; i++) s += analogRead(pin);
  return s / n;
}

float readTempC() {
  long mv = 0;
  for (int i = 0; i < 16; i++) mv += analogReadMilliVolts(PIN_TEMP);
  mv /= 16;
  return (mv - 500) / 10.0;    // MCP9700: 500 mV at 0 C, 10 mV per C
}

int readIrCm() {
  long mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_MOTION_IR);
  float v = mv / 8 / 1000.0;
  if (v < 0.4) return 80;                       // nothing in range
  int cm = (int)(27.86 * pow(v, -1.15));        // GP2Y0A21 curve
  return constrain(cm, 10, 80);
}

void calibrate() {
  delay(200);
  flameIdle = digitalRead(PIN_FLAME);
  Serial.printf("Flame sensor idle level = %s (no fire)\n", flameIdle ? "HIGH" : "LOW");
}

void sendNow(const char* why) {
  msg.magic = ROOM1_MAGIC;
  msg.seq++;
  esp_err_t r = esp_now_send(broadcastAddr, (uint8_t*)&msg, sizeof(msg));
  digitalWrite(PIN_LED, HIGH);
  if (why[0] == 'C' || msg.seq % 10 == 0 || r != ESP_OK)
    Serial.printf("[SEND #%lu %s] motion:%d(%dcm) flame:%d panic:%d gas:%d%s%s temp:%.1fC%s %s\n",
                  (unsigned long)msg.seq, why, msg.motion, motionCm, msg.flame, msg.panic, msg.gas,
                  msg.gasReady ? "" : "(warming)", msg.gasAlarm ? " GAS!" : "",
                  msg.temp10 / 10.0, msg.heat ? " HOT!" : "", r == ESP_OK ? "" : "SEND ERROR");
  lastSend = millis();
  sent = msg;
}

void setup() {
  pinMode(PIN_MOTION_IR, INPUT);
  pinMode(PIN_FLAME, INPUT);
  pinMode(PIN_PANIC, INPUT);
  pinMode(PIN_LED, OUTPUT);
  analogReadResolution(12);
  Serial.begin(115200);
  delay(300);
  Serial.println("\n===== SRF ROOM 1 SENDER (living room + kitchen) =====");

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  Serial.print("This board's MAC: ");
  Serial.println(WiFi.macAddress());

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW start FAILED - restarting");
    delay(2000);
    ESP.restart();
  }
  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, broadcastAddr, 6);
  peer.channel = WIFI_CHANNEL;
  peer.encrypt = false;
  esp_now_add_peer(&peer);
  Serial.println("ESP-NOW ready - sending to the main ESP32");
  Serial.println("Motion = Sharp IR on GPIO32 (closer than 40 cm). MQ-2 needs ~1 minute to warm up.");

  calibrate();
}

void loop() {
  if (Serial.available() && Serial.read() == 'c') calibrate();

  // Fast digital sensors
  bool flameNow = digitalRead(PIN_FLAME) != flameIdle;
  if (flameNow) { if (!flameSince) flameSince = millis(); } else flameSince = 0;
  msg.flame = flameSince && millis() - flameSince > 300;
  bool touch = digitalRead(PIN_PANIC) == HIGH;
  if (touch && !msg.panic) msg.panicCount++;
  msg.panic = touch;

  // Analog sensors, 10 times a second
  static unsigned long lastRead = 0;
  if (millis() - lastRead >= 100) {
    lastRead = millis();
    motionCm = readIrCm();
    if (motionCm < MOTION_CM) lastMotionMs = millis();
    msg.motion = lastMotionMs > 0 && millis() - lastMotionMs < MOTION_HOLD_MS;
    msg.gas = readAvg(PIN_GAS);
    msg.gasReady = millis() > GAS_WARMUP_MS;
    msg.gasAlarm = msg.gasReady && msg.gas > GAS_ALARM_RAW;
    float t = readTempC();
    msg.temp10 = (int16_t)(t * 10);
    msg.heat = t >= HEAT_ALARM_C;
  }

  bool changed = msg.motion != sent.motion || msg.flame != sent.flame || msg.panic != sent.panic ||
                 msg.gasAlarm != sent.gasAlarm || msg.heat != sent.heat || msg.gasReady != sent.gasReady;
  if (changed)                                   sendNow("CHANGE");
  else if (millis() - lastSend >= SEND_EVERY_MS) sendNow("update");

  if (millis() - lastSend > 30) digitalWrite(PIN_LED, LOW);
}
