// =====================================================================
//  SRF Smart Home Security - ROOM 2 RECEIVER  (ESP32 #1, Breadboard 1)
//  Receives the Room 2 sensors WIRELESSLY from ESP32 #2 (ESP-NOW) and
//  shows them on the OLED, the red LED and the Serial Monitor (115200).
//
//  Board: NodeMCU-32S      Libraries: Adafruit SSD1306, Adafruit GFX
//  Upload Room2_Sender to ESP32 #2 first.
//  Serial Monitor:  b = beep on/off when something triggers (default off)
// =====================================================================
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// Outputs from wiring picture 4
#define PIN_LED_RED     26
#define PIN_LED_YELLOW  2      // on = Room 2 online
#define PIN_SIREN       25     // buzzer module: LOW = sound, HIGH = silent
#define PIN_SDA         21
#define PIN_SCL         22

#define WIFI_CHANNEL    1      // must be the same on both ESP32s
#define OFFLINE_MS      3000   // no message for 3 s = Room 2 offline

// ----- The message (MUST be the same as in Room2_Sender) -----
typedef struct __attribute__((packed)) {
  uint32_t magic;
  uint32_t seq;
  uint8_t  noise;
  uint8_t  wet;
  uint8_t  moved;
  int16_t  water;
  int16_t  dx, dy;
  uint32_t noiseCount;
} Room2Msg;
#define ROOM2_MAGIC 0x53524632UL

volatile bool gotNew = false;
Room2Msg last = {};
unsigned long lastRxMs = 0;
uint32_t received = 0;

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool oledOk = false, beepOn = false;

// Called by ESP-NOW when a message arrives
#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onReceive(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
#else
void onReceive(const uint8_t* mac, const uint8_t* data, int len) {
#endif
  if (len != sizeof(Room2Msg)) return;
  Room2Msg m;
  memcpy(&m, data, sizeof(m));
  if (m.magic != ROOM2_MAGIC) return;
  last = m;
  lastRxMs = millis();
  received++;
  gotNew = true;
}

void beep() {
  if (!beepOn) return;
  digitalWrite(PIN_SIREN, LOW);
  delay(80);
  digitalWrite(PIN_SIREN, HIGH);
}

void setup() {
  pinMode(PIN_SIREN, OUTPUT);
  digitalWrite(PIN_SIREN, HIGH);        // buzzer quiet
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_YELLOW, OUTPUT);
  Serial.begin(115200);
  delay(300);
  Serial.println("\n===== SRF ROOM 2 RECEIVER (ESP32 #1) =====");

  Wire.begin(PIN_SDA, PIN_SCL);
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  Serial.println(oledOk ? "OLED ........ OK" : "OLED ........ not found");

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
  esp_now_register_recv_cb(onReceive);
  Serial.println("Waiting for Room 2 (ESP32 #2)...");
}

void loop() {
  if (Serial.available() && Serial.read() == 'b') {
    beepOn = !beepOn;
    Serial.printf("Beep %s\n", beepOn ? "ON" : "OFF");
  }

  bool online = received > 0 && millis() - lastRxMs < OFFLINE_MS;
  static bool wasOnline = false, wasNoise = false, wasWet = false, wasMoved = false;

  if (online != wasOnline) {
    Serial.println(online ? ">>> Room 2 ONLINE (ESP32 #2 connected wirelessly)"
                          : ">>> Room 2 OFFLINE (no messages for 3 s)");
    wasOnline = online;
  }

  if (gotNew) {
    gotNew = false;
    if (last.noise && !wasNoise) { Serial.println(">>> NOISE in Room 2!"); beep(); }
    if (last.wet   && !wasWet)   { Serial.println(">>> WATER in Room 2!"); beep(); }
    if (last.moved && !wasMoved) { Serial.println(">>> SAFE MOVED!");      beep(); }
    if (!last.wet && wasWet)     Serial.println("    water gone");
    if (!last.moved && wasMoved) Serial.println("    safe still again");
    wasNoise = last.noise; wasWet = last.wet; wasMoved = last.moved;
  }

  bool alert = online && (last.noise || last.wet || last.moved);
  digitalWrite(PIN_LED_RED, alert ? HIGH : LOW);
  digitalWrite(PIN_LED_YELLOW, online ? HIGH : LOW);

  static unsigned long lastPrint = 0;
  if (millis() - lastPrint < 1000) return;
  lastPrint = millis();

  if (online)
    Serial.printf("[RX %lu msgs] sound:%-5s water:%4d %-3s safe:%-5s (dx %+d, dy %+d)\n",
                  (unsigned long)received, last.noise ? "NOISE" : "quiet", last.water,
                  last.wet ? "WET" : "dry", last.moved ? "MOVED" : "still", last.dx, last.dy);
  else
    Serial.println("... waiting for ESP32 #2");

  if (oledOk) {
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    oled.print("ROOM 2 ");
    oled.println(online ? "- WIRELESS OK" : "- OFFLINE");
    oled.drawLine(0, 10, 127, 10, SSD1306_WHITE);
    if (online) {
      oled.setCursor(0, 16); oled.printf("Sound: %s", last.noise ? "NOISE!" : "quiet");
      oled.setCursor(0, 28); oled.printf("Water: %s %d", last.wet ? "WET!" : "dry", last.water);
      oled.setCursor(0, 40); oled.printf("Safe : %s", last.moved ? "MOVED!" : "still");
      oled.setCursor(0, 54); oled.printf("msgs: %lu", (unsigned long)received);
    } else {
      oled.setCursor(0, 24); oled.println("Waiting for");
      oled.setCursor(0, 36); oled.println("ESP32 #2 ...");
    }
    oled.display();
  }
}
