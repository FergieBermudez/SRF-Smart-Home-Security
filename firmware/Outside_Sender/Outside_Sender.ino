// =====================================================================
//  SRF Smart Home Security - OUTSIDE SENDER  (ESP32 #3, Breadboard 3, picture 3)
//  Front door + porch + driveway: RFID, keypad, door sensor, doormat,
//  ultrasonic and IR distance. Sends them WIRELESSLY with ESP-NOW to the
//  main ESP32 (Main_Receiver) and to the ESP32-CAM.
//
//  Board: NodeMCU-32S
//  Libraries: MFRC522 (GithubCommunity), Keypad (Mark Stanley)
//  Wiring (picture 3):
//    RFID RC522  SDA -> 5, SCK -> 18, MOSI -> 23, MISO -> 19, RST -> 3.3V
//    Keypad      R1-R4 -> 33, 25, 26, 27   C1-C4 -> 14, 13, 4, 15
//    HC-SR04     Trig -> 17, Echo -> 16 (1k/2k divider)
//    Sharp IR    Vo -> 39       Doormat FSR -> 35 (10k to GND)
//    Door MC-38  -> 32 and GND (INPUT_PULLUP)
//
//  Keypad: type the code then #   * = clear   A = arm   B = disarm   D = doorbell
//  Serial Monitor 115200: scan a card to see its UID, then add it to CARDS[]
// =====================================================================
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <SPI.h>
#include <MFRC522.h>
#include <Keypad.h>

#define PIN_RFID_SS     5
#define PIN_TRIG        17
#define PIN_ECHO        16
#define PIN_IR          39     // Sharp GP2Y0A21 Vo (input only)
#define PIN_MAT         35     // FSR402 + 10k to GND (input only)
#define PIN_DOOR        32     // MC-38 reed switch to GND

#define MAT_PRESSED_RAW 1500   // above this = someone on the mat (0..4095)
#define PERSON_CM       50     // ultrasonic: closer than this = person at the porch
#define CAR_CM          40     // IR: closer than this = car in the driveway
#define ACCESS_MS       10000  // good card/code is valid for 10 s
#define SEND_EVERY_MS   200
#define WIFI_CHANNEL    1      // must be the same on all ESP32s

// ----- Cards that may open the door (UID from the Serial Monitor) -----
const char* CARDS[] = {"AAAAAAAA", "BBBBBBBB"};   // replace with your card UIDs
const char* DOOR_CODE = "CHANGE_ME";   // set your own keypad code

// ----- The message (MUST be the same in the receiver and the CAM) -----
typedef struct __attribute__((packed)) {
  uint32_t magic;       // 'SRF3'
  uint32_t seq;
  uint8_t  door;        // 1 = door open
  uint8_t  mat;         // 1 = someone on the doormat
  uint8_t  person;      // 1 = person at the porch (ultrasonic)
  uint8_t  car;         // 1 = car in the driveway (IR)
  uint8_t  access;      // 1 = good card/code in the last 10 s
  uint8_t  event;       // last event (see EV_ list)
  int16_t  porchCm;     // ultrasonic distance, -1 = nothing
  int16_t  driveCm;     // IR distance
  int16_t  matRaw;      // 0..4095
  uint32_t eventCount;  // goes up on every event
  char     uid[12];     // last card read
} OutsideMsg;
#define OUTSIDE_MAGIC 0x53524633UL

enum : uint8_t {
  EV_NONE = 0, EV_CARD_OK, EV_CARD_BAD, EV_CODE_OK, EV_CODE_BAD,
  EV_ARM, EV_DISARM, EV_DOORBELL
};

uint8_t broadcastAddr[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
OutsideMsg msg = {};
OutsideMsg sent = {};
unsigned long lastSend = 0, accessUntil = 0;
String typed = "";

// ----- Keypad -----
char keys[4][4] = {
  {'1', '2', '3', 'A'},
  {'4', '5', '6', 'B'},
  {'7', '8', '9', 'C'},
  {'*', '0', '#', 'D'}
};
byte rowPins[4] = {33, 25, 26, 27};
byte colPins[4] = {14, 13, 4, 15};
Keypad keypad = Keypad(makeKeymap(keys), rowPins, colPins, 4, 4);

MFRC522 rfid(PIN_RFID_SS, MFRC522::UNUSED_PIN);   // RST tied to 3.3V

void sendNow(const char* why) {
  msg.magic = OUTSIDE_MAGIC;
  msg.seq++;
  msg.access = millis() < accessUntil;
  esp_err_t r = esp_now_send(broadcastAddr, (uint8_t*)&msg, sizeof(msg));
  if (why[0] == 'E' || why[0] == 'C' || msg.seq % 10 == 0 || r != ESP_OK)
    Serial.printf("[SEND #%lu %s] door:%s mat:%d(%d) porch:%dcm drive:%dcm person:%d car:%d access:%d ev:%d %s\n",
                  (unsigned long)msg.seq, why, msg.door ? "OPEN" : "shut", msg.mat, msg.matRaw,
                  msg.porchCm, msg.driveCm, msg.person, msg.car, msg.access, msg.event,
                  r == ESP_OK ? "" : "SEND ERROR");
  lastSend = millis();
  sent = msg;
}

void fireEvent(uint8_t ev) {
  msg.event = ev;
  msg.eventCount++;
  // send it 3 times so it is not lost
  for (int i = 0; i < 3; i++) { sendNow("EVENT"); delay(15); }
  msg.event = EV_NONE;
}

int readPorchCm() {
  digitalWrite(PIN_TRIG, LOW);  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH); delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  unsigned long us = pulseIn(PIN_ECHO, HIGH, 30000);
  if (us == 0) return -1;
  return us / 58;
}

int readDriveCm() {
  long mv = 0;
  for (int i = 0; i < 8; i++) mv += analogReadMilliVolts(PIN_IR);
  float v = mv / 8 / 1000.0;
  if (v < 0.4) return 80;                       // nothing in range
  int cm = (int)(27.86 * pow(v, -1.15));        // GP2Y0A21 curve
  return constrain(cm, 10, 80);
}

void checkCard() {
  if (!rfid.PICC_IsNewCardPresent() || !rfid.PICC_ReadCardSerial()) return;
  String uid = "";
  for (byte i = 0; i < rfid.uid.size && i < 5; i++) {
    if (rfid.uid.uidByte[i] < 0x10) uid += "0";
    uid += String(rfid.uid.uidByte[i], HEX);
  }
  uid.toUpperCase();
  strncpy(msg.uid, uid.c_str(), sizeof(msg.uid) - 1);
  bool ok = false;
  for (const char* c : CARDS) if (uid.equalsIgnoreCase(c)) ok = true;
  Serial.printf(">>> CARD %s  %s\n", uid.c_str(), ok ? "ALLOWED" : "UNKNOWN (add it to CARDS[] to allow it)");
  if (ok) accessUntil = millis() + ACCESS_MS;
  fireEvent(ok ? EV_CARD_OK : EV_CARD_BAD);
  rfid.PICC_HaltA();
  rfid.PCD_StopCrypto1();
}

void checkKeypad() {
  char k = keypad.getKey();
  if (!k) return;
  Serial.printf("Key: %c\n", k);
  if (k == '*') { typed = ""; return; }
  if (k == 'A') { fireEvent(EV_ARM); return; }
  if (k == 'B') { fireEvent(EV_DISARM); return; }
  if (k == 'D') { fireEvent(EV_DOORBELL); return; }
  if (k == 'C') return;
  if (k == '#') {
    bool ok = typed == DOOR_CODE;
    Serial.println(ok ? ">>> CODE OK" : ">>> WRONG CODE");
    if (ok) accessUntil = millis() + ACCESS_MS;
    fireEvent(ok ? EV_CODE_OK : EV_CODE_BAD);
    typed = "";
    return;
  }
  if (typed.length() < 8) typed += k;
}

void setup() {
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  pinMode(PIN_DOOR, INPUT_PULLUP);
  pinMode(PIN_IR, INPUT);
  pinMode(PIN_MAT, INPUT);
  analogReadResolution(12);
  Serial.begin(115200);
  delay(300);
  Serial.println("\n===== SRF OUTSIDE SENDER (front door, porch, driveway) =====");

  SPI.begin(18, 19, 23, PIN_RFID_SS);
  rfid.PCD_Init();
  byte v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  Serial.printf("RFID RC522 .. %s (0x%02X)\n", (v == 0x91 || v == 0x92 || v == 0x88 || v == 0x12) ? "OK" : "NOT FOUND - check wires", v);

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
  Serial.println("ESP-NOW ready - sending to the main ESP32 and the CAM");
}

void loop() {
  checkCard();
  checkKeypad();

  msg.door = digitalRead(PIN_DOOR) == HIGH;    // magnet away = open

  static unsigned long lastRead = 0;
  if (millis() - lastRead >= 100) {
    lastRead = millis();
    msg.matRaw  = analogRead(PIN_MAT);
    msg.mat     = msg.matRaw > MAT_PRESSED_RAW;
    msg.porchCm = readPorchCm();
    msg.person  = msg.porchCm > 0 && msg.porchCm < PERSON_CM;
    msg.driveCm = readDriveCm();
    msg.car     = msg.driveCm < CAR_CM;
  }

  bool changed = msg.door != sent.door || msg.mat != sent.mat ||
                 msg.person != sent.person || msg.car != sent.car ||
                 (millis() < accessUntil) != sent.access;
  if (changed)                                   sendNow("CHANGE");
  else if (millis() - lastSend >= SEND_EVERY_MS) sendNow("update");
}
