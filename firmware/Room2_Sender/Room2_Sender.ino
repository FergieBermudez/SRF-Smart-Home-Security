// =====================================================================
//  SRF Smart Home Security - ROOM 2 SENDER  (ESP32 #2, Breadboard 2)
//  Reads the sound sensor, water sensor and the safe (ADXL335) and
//  sends them WIRELESSLY to ESP32 #1 with ESP-NOW (no router needed).
//
//  Board: NodeMCU-32S      No extra libraries needed
//  Wiring (picture 2): sound DO -> 13, water S -> 35, ADXL X -> 32, Y -> 33
//                      sensors get 3.3 V and GND from THIS ESP32
//  Serial Monitor 115200:  c = re-calibrate (safe still, room quiet)
// =====================================================================
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#define PIN_SOUND_DO    13
#define PIN_WATER       35
#define PIN_ACCEL_X     32
#define PIN_ACCEL_Y     33
#define PIN_LED         2      // blue LED on the board: blinks when it sends

#define WATER_WET_RAW   800    // above this = water
#define SAFE_MOVE_RAW   200    // change from rest = safe moved
#define SEND_EVERY_MS   200    // normal update rate (5 times a second)
#define WIFI_CHANNEL    1      // must be the same on both ESP32s

// ----- The message (MUST be the same in Room2_Sender and the receiver) -----
typedef struct __attribute__((packed)) {
  uint32_t magic;       // 'SRF2' so we ignore other ESP-NOW devices
  uint32_t seq;         // counts up every message
  uint8_t  noise;       // 1 = loud noise right now
  uint8_t  wet;         // 1 = water detected
  uint8_t  moved;       // 1 = safe moved
  int16_t  water;       // raw water value 0..4095
  int16_t  dx, dy;      // safe change from rest position
  uint32_t noiseCount;  // how many noises since power on
} Room2Msg;
#define ROOM2_MAGIC 0x53524632UL

uint8_t broadcastAddr[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
Room2Msg msg = {};

int soundIdle = LOW, baseX = 0, baseY = 0;
unsigned long lastNoise = 0, lastSend = 0;
uint8_t lastNoiseSent = 0, lastWetSent = 0, lastMovedSent = 0;

int readAvg(int pin, int n = 16) {
  long sum = 0;
  for (int i = 0; i < n; i++) sum += analogRead(pin);
  return sum / n;
}

void calibrate() {
  delay(300);
  soundIdle = digitalRead(PIN_SOUND_DO);
  baseX = readAvg(PIN_ACCEL_X, 64);
  baseY = readAvg(PIN_ACCEL_Y, 64);
  Serial.printf("Calibrated: sound idle %s, safe rest X=%d Y=%d\n",
                soundIdle ? "HIGH" : "LOW", baseX, baseY);
}

void sendNow(const char* why) {
  msg.magic = ROOM2_MAGIC;
  msg.seq++;
  esp_err_t r = esp_now_send(broadcastAddr, (uint8_t*)&msg, sizeof(msg));
  digitalWrite(PIN_LED, HIGH);
  if (why[0] == 'C' || msg.seq % 10 == 0 || r != ESP_OK)   // print changes + every 2 s
    Serial.printf("[SEND #%lu %s] noise:%d wet:%d(%d) moved:%d (dx %+d, dy %+d) %s\n",
                  (unsigned long)msg.seq, why, msg.noise, msg.wet, msg.water,
                  msg.moved, msg.dx, msg.dy, r == ESP_OK ? "" : "SEND ERROR");
  lastSend = millis();
  lastNoiseSent = msg.noise; lastWetSent = msg.wet; lastMovedSent = msg.moved;
}

void setup() {
  pinMode(PIN_SOUND_DO, INPUT);
  pinMode(PIN_LED, OUTPUT);
  analogReadResolution(12);
  Serial.begin(115200);
  delay(300);
  Serial.println("\n===== SRF ROOM 2 SENDER (ESP32 #2) =====");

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
  Serial.println("ESP-NOW ready - sending to ESP32 #1");

  calibrate();
}

void loop() {
  if (Serial.available() && Serial.read() == 'c') calibrate();

  // Sound: catch short claps
  if (digitalRead(PIN_SOUND_DO) != soundIdle) {
    if (millis() - lastNoise > 300) msg.noiseCount++;
    lastNoise = millis();
  }
  msg.noise = (msg.noiseCount > 0 && millis() - lastNoise < 1000) ? 1 : 0;

  static unsigned long lastRead = 0;
  if (millis() - lastRead >= 100) {
    lastRead = millis();
    msg.water = readAvg(PIN_WATER);
    int x = readAvg(PIN_ACCEL_X), y = readAvg(PIN_ACCEL_Y);
    msg.dx = x - baseX;
    msg.dy = y - baseY;
    msg.wet = msg.water > WATER_WET_RAW;
    msg.moved = abs(msg.dx) > SAFE_MOVE_RAW || abs(msg.dy) > SAFE_MOVE_RAW;
  }

  // Send right away if something changed, otherwise 5 times a second
  bool changed = msg.noise != lastNoiseSent || msg.wet != lastWetSent || msg.moved != lastMovedSent;
  if (changed)                                   sendNow("CHANGE");
  else if (millis() - lastSend >= SEND_EVERY_MS) sendNow("update");

  if (millis() - lastSend > 30) digitalWrite(PIN_LED, LOW);
}
