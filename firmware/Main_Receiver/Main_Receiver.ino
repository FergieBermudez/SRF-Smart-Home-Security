// =====================================================================
//  SRF Smart Home Security - MAIN RECEIVER  (ESP32 #4, outputs board)
//  Receives Room 1, Room 2 AND Outside (ESP32 #3) wirelessly (ESP-NOW) and
//  shows them on the OLED, the LEDs and the Serial Monitor (115200).
//
//  Board: NodeMCU-32S      Libraries: Adafruit SSD1306, Adafruit GFX
//  Senders: Room1_Sender (picture 1), Room2_Sender (picture 2),
//           Outside_Sender (picture 3)
//
//  Alarm: keypad A outside = ARM.  B = DISARM (only after a good card/code).
//         When ARMED: door opened without card/code, motion, or safe moved
//         -> siren + red LED. Fire, gas, panic, water ALWAYS sound the siren.
//  Door lock: good card/code outside -> servo UNLOCKS for 10 s, then locks.
//  Fan: turns on with gas/smoke or very hot in Room 1 (to clear the air).
//  Libraries also: ESP32Servo
//  DASHBOARD (phone + laptop): connect to WiFi "SRF-Door-Cam" (password srf12345),
//  then open  http://192.168.4.10   (live sensors, camera, Arm/Disarm/Unlock/Fan)
//  Serial Monitor:  b = beep on/off   a = arm   d = disarm   u = unlock 10 s   f = fan on/off
// =====================================================================
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <ESP32Servo.h>
#include <WebServer.h>

// Outputs from wiring picture 4
#define PIN_LED_RED     26     // any alert
#define PIN_LED_GREEN   14     // on = system DISARMED
#define PIN_LED_YELLOW  2      // on = all boards online, blinking = one missing
#define PIN_SIREN       25     // buzzer module: LOW = sound, HIGH = silent
#define PIN_SERVO       4      // SG90 door lock
#define PIN_FAN         15     // 2N2222 base through 1k
#define SERVO_LOCKED    90
#define SERVO_UNLOCKED  0
#define UNLOCK_MS       10000
#define PIN_SDA         21
#define PIN_SCL         22

#define WIFI_CHANNEL    1
// The ESP32-CAM makes this WiFi on channel 1; the main board joins it for the dashboard
const char* DASH_SSID = "SRF-Door-Cam";
const char* DASH_PASS = "srf12345";
IPAddress DASH_IP(192, 168, 4, 10), DASH_GW(192, 168, 4, 1), DASH_MASK(255, 255, 255, 0);
WebServer web(80);
#define OFFLINE_MS      3000

// ----- Messages (MUST match the senders) -----
typedef struct __attribute__((packed)) {
  uint32_t magic; uint32_t seq;
  uint8_t motion, flame, panic, gasAlarm, gasReady, heat;
  int16_t gas, temp10;
  uint32_t panicCount;
} Room1Msg;
#define ROOM1_MAGIC 0x53524631UL

typedef struct __attribute__((packed)) {
  uint32_t magic; uint32_t seq;
  uint8_t noise, wet, moved;
  int16_t water, dx, dy;
  uint32_t noiseCount;
} Room2Msg;
#define ROOM2_MAGIC 0x53524632UL

typedef struct __attribute__((packed)) {
  uint32_t magic; uint32_t seq;
  uint8_t door, mat, person, car, access, event;
  int16_t porchCm, driveCm, matRaw;
  uint32_t eventCount;
  char uid[12];
} OutsideMsg;
#define OUTSIDE_MAGIC 0x53524633UL
enum : uint8_t {
  EV_NONE = 0, EV_CARD_OK, EV_CARD_BAD, EV_CODE_OK, EV_CODE_BAD,
  EV_ARM, EV_DISARM, EV_DOORBELL
};

Room1Msg r1 = {};  Room2Msg r2 = {};  OutsideMsg r3 = {};
volatile bool new1 = false, new2 = false, new3 = false;
unsigned long rx1Ms = 0, rx2Ms = 0, rx3Ms = 0;
uint32_t count1 = 0, count2 = 0, count3 = 0;

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool oledOk = false, beepOn = false;
bool armed = false;
String lastAlarm = "";
Servo lockServo;
unsigned long unlockUntil = 0;
bool doorUnlocked = false;
bool fanManual = false;
bool fanOn = false;
String danger = "";
String lastEvent = "System started";
unsigned long lastEventMs = 0;

void logEvent(const String& e) { lastEvent = e; lastEventMs = millis(); }

float gasBase = 0;  // learned 'normal air' level of the MQ-2 (it drifts while heating)
unsigned long gasHighMs = 0;
// Learns clean air slowly; gas alarm = reading 600+ above normal, held 5 s after the last high reading
void gasCheck() {
  if (!r1.gasReady) { r1.gasAlarm = 0; return; }
  if (gasBase == 0) gasBase = r1.gas;
  if (r1.gas > gasBase + 600) gasHighMs = millis();
  if (r1.gas < gasBase + 300) gasBase = gasBase * 0.995 + r1.gas * 0.005;
  r1.gasAlarm = gasHighMs && millis() - gasHighMs < 5000;
}

void unlockDoor(const char* who) {
  unlockUntil = millis() + UNLOCK_MS;
  if (!doorUnlocked) {
    lockServo.write(SERVO_UNLOCKED);
    doorUnlocked = true;
    Serial.printf(">>> DOOR UNLOCKED for 10 s (%s)\n", who);
    logEvent(String("Door unlocked (") + who + ")");
  }
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onReceive(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
#else
void onReceive(const uint8_t* mac, const uint8_t* data, int len) {
#endif
  if (len < 4) return;
  uint32_t magic;
  memcpy(&magic, data, 4);
  if (magic == ROOM1_MAGIC && len == sizeof(Room1Msg)) {
    memcpy(&r1, data, sizeof(r1)); gasCheck(); rx1Ms = millis(); count1++; new1 = true;
  } else if (magic == ROOM2_MAGIC && len == sizeof(Room2Msg)) {
    memcpy(&r2, data, sizeof(r2)); rx2Ms = millis(); count2++; new2 = true;
  } else if (magic == OUTSIDE_MAGIC && len == sizeof(OutsideMsg)) {
    memcpy(&r3, data, sizeof(r3)); rx3Ms = millis(); count3++; new3 = true;
  }
}

void beep(int ms = 80) {
  digitalWrite(PIN_SIREN, LOW); delay(ms); digitalWrite(PIN_SIREN, HIGH);
}

void event(bool now, bool& was, const char* msg) {
  if (now && !was) { Serial.println(msg); logEvent(String(msg).substring(4)); if (beepOn) beep(); }
  was = now;
}

void setArmed(bool a, const char* who) {
  armed = a;
  lastAlarm = "";
  Serial.printf(">>> SYSTEM %s (%s)\n", armed ? "ARMED" : "DISARMED", who);
  logEvent(String("System ") + (armed ? "ARMED" : "DISARMED") + " (" + who + ")");
  beep(armed ? 300 : 80);
}

void handleOutsideEvent() {
  static uint32_t lastEventCount = 0;
  if (r3.eventCount == lastEventCount) return;   // the sender repeats each event 3 times
  lastEventCount = r3.eventCount;
  switch (r3.event) {
    case EV_CARD_OK:  Serial.printf(">>> CARD OK (%s)\n", r3.uid); beep(); unlockDoor("card"); break;
    case EV_CARD_BAD: Serial.printf(">>> UNKNOWN CARD (%s) at the front door!\n", r3.uid); logEvent(String("UNKNOWN CARD ") + r3.uid); break;
    case EV_CODE_OK:  Serial.println(">>> CODE OK"); beep(); unlockDoor("code"); break;
    case EV_CODE_BAD: Serial.println(">>> WRONG CODE at the front door!"); logEvent("WRONG CODE at the front door"); break;
    case EV_ARM:      setArmed(true, "keypad"); break;
    case EV_DISARM:
      if (r3.access) setArmed(false, "keypad");
      else Serial.println(">>> Disarm refused: scan a card or type the code first");
      break;
    case EV_DOORBELL: Serial.println(">>> DOORBELL"); logEvent("Doorbell"); beep(150); delay(100); beep(150); break;
  }
}


// ===================== DASHBOARD (web page) =====================
const char DASH_HTML[] PROGMEM = R"HTML(<!doctype html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SRF Smart Home</title>
<style>
body{font-family:system-ui,sans-serif;background:#0f1218;color:#e8e8e8;margin:0;padding:14px}
h1{font-size:20px;margin:0 0 4px}.sub{color:#8a93a3;font-size:13px;margin-bottom:12px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:12px}
.card{background:#1a1f29;border-radius:12px;padding:14px}
.card h2{font-size:15px;margin:0 0 10px;color:#9fb3ff}
.row{display:flex;justify-content:space-between;padding:5px 0;border-bottom:1px solid #262c38;font-size:14px}
.row:last-child{border:0}.ok{color:#5fd38d}.bad{color:#ff6b6b;font-weight:600}.mid{color:#ffc857}
#banner{border-radius:12px;padding:14px;font-size:18px;font-weight:700;text-align:center;margin-bottom:12px;background:#1d3b2a}
#banner.alarm{background:#5a1717;animation:b 1s infinite}@keyframes b{50%{background:#8a1f1f}}
#banner.armed{background:#3b3216}
button{background:#2b3446;color:#fff;border:0;border-radius:10px;padding:12px;font-size:15px;margin:4px 0;width:100%}
button.red{background:#7a2323}button.green{background:#1f6b3e}
.btns{display:grid;grid-template-columns:1fr 1fr;gap:8px}
img{width:100%;border-radius:10px;background:#000;min-height:120px}
.ev{font-size:14px;color:#ffc857}
</style></head><body>
<h1>SRF Smart Home Security</h1><div class="sub">Team 22 &middot; live dashboard</div>
<div id="banner">Connecting...</div>
<div class="grid">
<div class="card"><h2>Controls</h2><div class="btns">
<button class="red" onclick="cmd('a')">Arm</button><button class="green" onclick="cmd('d')">Disarm</button>
<button onclick="cmd('u')">Unlock door 10 s</button><button onclick="cmd('f')">Fan on/off</button>
</div><div class="row"><span>Last event</span><span class="ev" id="ev">-</span></div></div>
<div class="card"><h2>Front door camera</h2><img id="cam"><div class="sub" style="margin-top:6px">Last alert photo:</div><img id="last"></div>
<div class="card"><h2>Room 1 &middot; living room + kitchen <span id="on1"></span></h2>
<div class="row"><span>Motion</span><span id="mot"></span></div>
<div class="row"><span>Fire</span><span id="fire"></span></div>
<div class="row"><span>Gas / smoke</span><span id="gas"></span></div>
<div class="row"><span>Temperature</span><span id="temp"></span></div>
<div class="row"><span>Panic button</span><span id="panic"></span></div></div>
<div class="card"><h2>Room 2 &middot; bedroom + bathroom <span id="on2"></span></h2>
<div class="row"><span>Sound</span><span id="snd"></span></div>
<div class="row"><span>Water leak</span><span id="wtr"></span></div>
<div class="row"><span>Safe</span><span id="safe"></span></div></div>
<div class="card"><h2>Outside &middot; front door <span id="on3"></span></h2>
<div class="row"><span>Door</span><span id="door"></span></div>
<div class="row"><span>Door lock</span><span id="lock"></span></div>
<div class="row"><span>Doormat</span><span id="mat"></span></div>
<div class="row"><span>Porch (ultrasonic)</span><span id="porch"></span></div>
<div class="row"><span>Driveway (IR)</span><span id="drive"></span></div></div>
<div class="card"><h2>Outputs</h2>
<div class="row"><span>Siren</span><span id="siren"></span></div>
<div class="row"><span>Fan</span><span id="fan"></span></div></div>
</div>
<script>
const camHost='192.168.4.1';
document.getElementById('cam').src='http://'+camHost+':81/stream';
function set(id,txt,cls){const e=document.getElementById(id);e.textContent=txt;e.className=cls||'';}
function on(id,v){set(id,v?'online':'offline',v?'ok':'bad');}
let lastPhoto='';
async function tick(){
 try{
  const d=await (await fetch('/data')).json();
  const b=document.getElementById('banner');
  if(d.alarm){b.textContent='ALARM: '+d.alarm;b.className='alarm';}
  else if(d.armed){b.textContent='ARMED';b.className='armed';}
  else{b.textContent='Disarmed - all good';b.className='';}
  on('on1',d.on1);on('on2',d.on2);on('on3',d.on3);
  set('mot',d.motion?'MOTION':'none',d.motion?'mid':'ok');
  set('fire',d.flame?'FIRE!':'no',d.flame?'bad':'ok');
  set('gas',!d.gasReady?'warming up':(d.gasAlarm?'GAS! ('+d.gas+')':'ok ('+d.gas+')'),d.gasAlarm?'bad':(d.gasReady?'ok':'mid'));
  set('temp',d.temp.toFixed(1)+' C',d.heat?'bad':'');
  set('panic',d.panic?'PRESSED!':'ready',d.panic?'bad':'ok');
  set('snd',d.noise?'NOISE':'quiet',d.noise?'mid':'ok');
  set('wtr',d.wet?'WATER!':'dry',d.wet?'bad':'ok');
  set('safe',d.moved?'MOVED!':'still',d.moved?'bad':'ok');
  set('door',d.door?'OPEN':'shut',d.door?'mid':'ok');
  set('lock',d.unlocked?'UNLOCKED':'locked',d.unlocked?'mid':'ok');
  set('mat',d.mat?'someone there':'empty',d.mat?'mid':'ok');
  set('porch',(d.porch<0?'--':d.porch+' cm')+(d.person?' PERSON':''),d.person?'mid':'');
  set('drive',d.drive+' cm'+(d.car?' CAR':''),d.car?'mid':'');
  set('siren',d.alarm?'ON':'off',d.alarm?'bad':'ok');
  set('fan',d.fan?'ON':'off',d.fan?'mid':'ok');
  set('ev',d.event+' ('+d.eventAgo+' s ago)','ev');
  if(d.event!==lastPhoto){lastPhoto=d.event;document.getElementById('last').src='http://'+camHost+'/last?t='+Date.now();}
 }catch(e){const b=document.getElementById('banner');b.textContent='Lost connection to main board';b.className='alarm';}
}
async function cmd(c){await fetch('/cmd?c='+c);tick();}
setInterval(tick,1000);tick();
</script></body></html>)HTML";

void handleRoot() { web.send_P(200, "text/html", DASH_HTML); }

void handleData() {
  bool on1 = count1 > 0 && millis() - rx1Ms < OFFLINE_MS;
  bool on2 = count2 > 0 && millis() - rx2Ms < OFFLINE_MS;
  bool on3 = count3 > 0 && millis() - rx3Ms < OFFLINE_MS;
  char buf[900];
  snprintf(buf, sizeof(buf),
    "{\"armed\":%d,\"alarm\":\"%s\",\"unlocked\":%d,\"fan\":%d,"
    "\"on1\":%d,\"on2\":%d,\"on3\":%d,"
    "\"motion\":%d,\"flame\":%d,\"panic\":%d,\"gasAlarm\":%d,\"gasReady\":%d,\"heat\":%d,\"gas\":%d,\"temp\":%.1f,"
    "\"noise\":%d,\"wet\":%d,\"moved\":%d,"
    "\"door\":%d,\"mat\":%d,\"person\":%d,\"car\":%d,\"porch\":%d,\"drive\":%d,"
    "\"event\":\"%s\",\"eventAgo\":%lu}",
    armed, danger.c_str(), doorUnlocked, fanOn,
    on1, on2, on3,
    r1.motion, r1.flame, r1.panic, r1.gasAlarm, r1.gasReady, r1.heat, r1.gas, r1.temp10 / 10.0,
    r2.noise, r2.wet, r2.moved,
    r3.door, r3.mat, r3.person, r3.car, r3.porchCm, r3.driveCm,
    lastEvent.c_str(), (millis() - lastEventMs) / 1000);
  web.sendHeader("Access-Control-Allow-Origin", "*");
  web.send(200, "application/json", buf);
}

void handleCmd() {
  String c = web.arg("c");
  if (c == "a") setArmed(true, "app");
  if (c == "d") setArmed(false, "app");
  if (c == "u") unlockDoor("app");
  if (c == "f") { fanManual = !fanManual; logEvent(String("Fan ") + (fanManual ? "ON" : "OFF") + " (app)"); }
  web.send(200, "text/plain", "ok");
}

void dashWifi() {
  // Join the camera's WiFi (channel 1). Retry every 15 s if it is not there.
  static unsigned long lastTry = 0;
  static bool wasConnected = false;
  bool c = WiFi.status() == WL_CONNECTED;
  if (c && !wasConnected) Serial.printf(">>> Dashboard ready: join WiFi %s and open http://%s\n", DASH_SSID, WiFi.localIP().toString().c_str());
  if (!c && wasConnected) Serial.println(">>> Dashboard WiFi lost (is the camera on?)");
  wasConnected = c;
  if (!c && (lastTry == 0 || millis() - lastTry > 15000)) {
    lastTry = millis();
    WiFi.begin(DASH_SSID, DASH_PASS, WIFI_CHANNEL);   // channel 1 only, so ESP-NOW keeps working
  }
}

void setup() {
  pinMode(PIN_SIREN, OUTPUT);
  digitalWrite(PIN_SIREN, HIGH);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_YELLOW, OUTPUT);
  pinMode(PIN_FAN, OUTPUT);
  digitalWrite(PIN_FAN, LOW);
  lockServo.setPeriodHertz(50);
  lockServo.attach(PIN_SERVO, 500, 2400);
  lockServo.write(SERVO_LOCKED);
  Serial.begin(115200);
  delay(300);
  Serial.println("\n===== SRF MAIN RECEIVER (main ESP32) =====");

  Wire.begin(PIN_SDA, PIN_SCL);
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  Serial.println(oledOk ? "OLED ........ OK" : "OLED ........ not found");

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(false);
  WiFi.config(DASH_IP, DASH_GW, DASH_MASK);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) { Serial.println("ESP-NOW FAILED"); delay(2000); ESP.restart(); }
  esp_now_register_recv_cb(onReceive);
  Serial.println("Waiting for Room 1, Room 2 and Outside...");
  web.on("/", handleRoot);
  web.on("/data", handleData);
  web.on("/cmd", handleCmd);
  web.begin();
  Serial.println("Dashboard: join WiFi SRF-Door-Cam (srf12345), open http://192.168.4.10");
}

void loop() {
  web.handleClient();
  dashWifi();

  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'b') { beepOn = !beepOn; Serial.printf("Beep %s\n", beepOn ? "ON" : "OFF"); }
    if (c == 'a') setArmed(true, "serial");
    if (c == 'd') setArmed(false, "serial");
    if (c == 'u') unlockDoor("serial");
    if (c == 'f') { fanManual = !fanManual; Serial.printf("Fan manual %s\n", fanManual ? "ON" : "OFF"); }
  }

  // Lock the door again after 10 s
  if (doorUnlocked && millis() > unlockUntil) {
    lockServo.write(SERVO_LOCKED);
    doorUnlocked = false;
    Serial.println(">>> DOOR LOCKED");
  }

  bool on1 = count1 > 0 && millis() - rx1Ms < OFFLINE_MS;
  bool on2 = count2 > 0 && millis() - rx2Ms < OFFLINE_MS;
  bool on3 = count3 > 0 && millis() - rx3Ms < OFFLINE_MS;
  static bool was1 = false, was2 = false, was3 = false;
  if (on1 != was1) { Serial.println(on1 ? ">>> Room 1 ONLINE" : ">>> Room 1 OFFLINE"); was1 = on1; }
  if (on2 != was2) { Serial.println(on2 ? ">>> Room 2 ONLINE" : ">>> Room 2 OFFLINE"); was2 = on2; }
  if (on3 != was3) { Serial.println(on3 ? ">>> Outside ONLINE" : ">>> Outside OFFLINE"); was3 = on3; }

  static bool wMotion, wFlame, wPanic, wGas, wHeat, wNoise, wWet, wMoved;
  static bool wDoor, wMat, wPerson, wCar;
  if (new1) {
    new1 = false;
    event(r1.motion,   wMotion, ">>> MOTION in living room");
    event(r1.flame,    wFlame,  ">>> FIRE in kitchen!");
    event(r1.panic,    wPanic,  ">>> PANIC BUTTON pressed!");
    event(r1.gasAlarm, wGas,    ">>> GAS / SMOKE in kitchen!");
    event(r1.heat,     wHeat,   ">>> VERY HOT in living room!");
  }
  if (new2) {
    new2 = false;
    event(r2.noise, wNoise, ">>> NOISE in bedroom");
    event(r2.wet,   wWet,   ">>> WATER in bathroom!");
    event(r2.moved, wMoved, ">>> SAFE MOVED!");
  }
  if (new3) {
    new3 = false;
    handleOutsideEvent();
    event(r3.door,   wDoor,   ">>> FRONT DOOR opened");
    event(r3.mat,    wMat,    ">>> Someone on the DOORMAT");
    event(r3.person, wPerson, ">>> Person at the PORCH");
    event(r3.car,    wCar,    ">>> Car in the DRIVEWAY");
  }

  // ----- Alarm logic -----
  // Always dangerous, armed or not
  // Fire and gas must be seen for 2 s in a row (a lamp flicker does not count)
  static unsigned long flameSince = 0, gasSince = 0;
  if (on1 && r1.flame)    { if (!flameSince) flameSince = millis(); } else flameSince = 0;
  if (on1 && r1.gasAlarm) { if (!gasSince)   gasSince   = millis(); } else gasSince = 0;
  bool fireReal = flameSince && millis() - flameSince > 2000;
  bool gasReal  = gasSince   && millis() - gasSince   > 2000;

  danger = "";
  if (fireReal)           danger = "FIRE";
  if (gasReal)            danger = "GAS";
  if (on1 && r1.panic)    danger = "PANIC";
  if (on2 && r2.wet)      danger = "WATER";
  // Only when armed
  if (armed && danger == "") {
    if (on3 && r3.door && !r3.access) danger = "DOOR";
    if (on1 && r1.motion)             danger = "MOTION";
    if (on2 && r2.moved)              danger = "SAFE";
  }
  if (danger != "" && danger != lastAlarm) { Serial.printf("!!!!! ALARM: %s !!!!!\n", danger.c_str()); logEvent("ALARM: " + danger); }
  if (danger != "") lastAlarm = danger;

  bool sirenOn = danger != "" && (millis() / 250) % 2;   // pulsing siren
  static bool sirenWas = false;
  if (danger != "" || sirenWas) { digitalWrite(PIN_SIREN, sirenOn ? LOW : HIGH); sirenWas = danger != ""; }

  bool alert = danger != "" ||
               (on1 && (r1.motion || r1.heat)) || (on2 && (r2.noise || r2.moved)) ||
               (on3 && (r3.door || r3.mat || r3.person));
  digitalWrite(PIN_LED_RED, alert);
  digitalWrite(PIN_LED_GREEN, !armed);
  fanOn = fanManual || (on1 && (r1.gasAlarm || r1.heat));
  digitalWrite(PIN_FAN, fanOn);
  bool blink = (millis() / 400) % 2;
  int online = on1 + on2 + on3;
  digitalWrite(PIN_LED_YELLOW, online == 3 ? HIGH : (online > 0 ? blink : LOW));

  static unsigned long lastPrint = 0;
  if (millis() - lastPrint < 1000) return;
  lastPrint = millis();

  Serial.printf("[SYSTEM] %s  door lock:%s  fan:%s%s%s\n", armed ? "ARMED" : "disarmed",
                doorUnlocked ? "UNLOCKED" : "locked", fanOn ? "ON" : "off",
                lastAlarm != "" ? "  last alarm: " : "", lastAlarm.c_str());
  if (on1) Serial.printf("[ROOM 1] motion:%d flame:%d panic:%d gas:%d%s temp:%.1fC\n",
                         r1.motion, r1.flame, r1.panic, r1.gas, r1.gasReady ? "" : "(warming)", r1.temp10 / 10.0);
  else     Serial.println("[ROOM 1] offline");
  if (on2) Serial.printf("[ROOM 2] sound:%s water:%d %s safe:%s\n",
                         r2.noise ? "NOISE" : "quiet", r2.water, r2.wet ? "WET" : "dry", r2.moved ? "MOVED" : "still");
  else     Serial.println("[ROOM 2] offline");
  if (on3) Serial.printf("[OUTSIDE] door:%s mat:%d porch:%dcm drive:%dcm access:%d\n",
                         r3.door ? "OPEN" : "shut", r3.mat, r3.porchCm, r3.driveCm, r3.access);
  else     Serial.println("[OUTSIDE] offline");

  if (!oledOk) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print(on1 ? "R1 " : "-- ");
  oled.print(on2 ? "R2 " : "-- ");
  oled.print(on3 ? "OUT " : "--- ");
  oled.print(lastAlarm != "" ? lastAlarm : (doorUnlocked ? "OPEN" : (armed ? "ARMED" : "OFF")));
  oled.drawLine(0, 10, 127, 10, SSD1306_WHITE);
  oled.setCursor(0, 13);
  if (on1) {
    oled.printf("Mot:%s Fire:%s\n", r1.motion ? "YES" : "no", r1.flame ? "YES" : "no");
    oled.setCursor(0, 22);
    oled.printf("Gas:%s %.1fC P:%s", r1.gasReady ? (r1.gasAlarm ? "ALARM" : "ok") : "warm", r1.temp10 / 10.0,
                r1.panic ? "YES" : "-");
  } else oled.println("Room 1 offline");
  oled.setCursor(0, 33);
  if (on2) oled.printf("Snd:%s Wtr:%s Safe:%s", r2.noise ? "Y" : "n", r2.wet ? "WET" : "dry", r2.moved ? "MOV" : "ok");
  else     oled.print("Room 2 offline");
  oled.drawLine(0, 43, 127, 43, SSD1306_WHITE);
  oled.setCursor(0, 46);
  if (on3) {
    oled.printf("Door:%s Mat:%s\n", r3.door ? "OPEN" : "shut", r3.mat ? "YES" : "no");
    oled.setCursor(0, 56);
    oled.printf("Porch:%s Car:%s", r3.person ? "PERSON" : "-", r3.car ? "YES" : "no");
  } else oled.print("Outside offline");
  oled.display();
}
// =====================================================================
//  SRF Smart Home Security - MAIN RECEIVER  (ESP32 #4, outputs board)
//  Receives Room 1, Room 2 AND Outside (ESP32 #3) wirelessly (ESP-NOW) and
//  shows them on the OLED, the LEDs and the Serial Monitor (115200).
//
//  Board: NodeMCU-32S      Libraries: Adafruit SSD1306, Adafruit GFX
//  Senders: Room1_Sender (picture 1), Room2_Sender (picture 2),
//           Outside_Sender (picture 3)
//
//  Alarm: keypad A outside = ARM.  B = DISARM (only after a good card/code).
//         When ARMED: door opened without card/code, motion, or safe moved
//         -> siren + red LED. Fire, gas, panic, water ALWAYS sound the siren.
//  Door lock: good card/code outside -> servo UNLOCKS for 10 s, then locks.
//  Fan: turns on with gas/smoke or very hot in Room 1 (to clear the air).
//  Libraries also: ESP32Servo
//  DASHBOARD (phone + laptop): connect to WiFi "SRF-Door-Cam" (password srf12345),
//  then open  http://192.168.4.10   (live sensors, camera, Arm/Disarm/Unlock/Fan)
//  Serial Monitor:  b = beep on/off   a = arm   d = disarm   u = unlock 10 s   f = fan on/off
// =====================================================================
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <ESP32Servo.h>
#include <WebServer.h>

// Outputs from wiring picture 4
#define PIN_LED_RED     26     // any alert
#define PIN_LED_GREEN   14     // on = system DISARMED
#define PIN_LED_YELLOW  2      // on = all boards online, blinking = one missing
#define PIN_SIREN       25     // buzzer module: LOW = sound, HIGH = silent
#define PIN_SERVO       4      // SG90 door lock
#define PIN_FAN         15     // 2N2222 base through 1k
#define SERVO_LOCKED    90
#define SERVO_UNLOCKED  0
#define UNLOCK_MS       10000
#define PIN_SDA         21
#define PIN_SCL         22

#define WIFI_CHANNEL    1
// The ESP32-CAM makes this WiFi on channel 1; the main board joins it for the dashboard
const char* DASH_SSID = "SRF-Door-Cam";
const char* DASH_PASS = "srf12345";
IPAddress DASH_IP(192, 168, 4, 10), DASH_GW(192, 168, 4, 1), DASH_MASK(255, 255, 255, 0);
WebServer web(80);
#define OFFLINE_MS      3000

// ----- Messages (MUST match the senders) -----
typedef struct __attribute__((packed)) {
  uint32_t magic; uint32_t seq;
  uint8_t motion, flame, panic, gasAlarm, gasReady, heat;
  int16_t gas, temp10;
  uint32_t panicCount;
} Room1Msg;
#define ROOM1_MAGIC 0x53524631UL

typedef struct __attribute__((packed)) {
  uint32_t magic; uint32_t seq;
  uint8_t noise, wet, moved;
  int16_t water, dx, dy;
  uint32_t noiseCount;
} Room2Msg;
#define ROOM2_MAGIC 0x53524632UL

typedef struct __attribute__((packed)) {
  uint32_t magic; uint32_t seq;
  uint8_t door, mat, person, car, access, event;
  int16_t porchCm, driveCm, matRaw;
  uint32_t eventCount;
  char uid[12];
} OutsideMsg;
#define OUTSIDE_MAGIC 0x53524633UL
enum : uint8_t {
  EV_NONE = 0, EV_CARD_OK, EV_CARD_BAD, EV_CODE_OK, EV_CODE_BAD,
  EV_ARM, EV_DISARM, EV_DOORBELL
};

Room1Msg r1 = {};  Room2Msg r2 = {};  OutsideMsg r3 = {};
volatile bool new1 = false, new2 = false, new3 = false;
unsigned long rx1Ms = 0, rx2Ms = 0, rx3Ms = 0;
uint32_t count1 = 0, count2 = 0, count3 = 0;

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool oledOk = false, beepOn = false;
bool armed = false;
String lastAlarm = "";
Servo lockServo;
unsigned long unlockUntil = 0;
bool doorUnlocked = false;
bool fanManual = false;
bool fanOn = false;
String danger = "";
String lastEvent = "System started";
unsigned long lastEventMs = 0;

void logEvent(const String& e) { lastEvent = e; lastEventMs = millis(); }

void unlockDoor(const char* who) {
  unlockUntil = millis() + UNLOCK_MS;
  if (!doorUnlocked) {
    lockServo.write(SERVO_UNLOCKED);
    doorUnlocked = true;
    Serial.printf(">>> DOOR UNLOCKED for 10 s (%s)\n", who);
    logEvent(String("Door unlocked (") + who + ")");
  }
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onReceive(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
#else
void onReceive(const uint8_t* mac, const uint8_t* data, int len) {
#endif
  if (len < 4) return;
  uint32_t magic;
  memcpy(&magic, data, 4);
  if (magic == ROOM1_MAGIC && len == sizeof(Room1Msg)) {
    memcpy(&r1, data, sizeof(r1)); rx1Ms = millis(); count1++; new1 = true;
  } else if (magic == ROOM2_MAGIC && len == sizeof(Room2Msg)) {
    memcpy(&r2, data, sizeof(r2)); rx2Ms = millis(); count2++; new2 = true;
  } else if (magic == OUTSIDE_MAGIC && len == sizeof(OutsideMsg)) {
    memcpy(&r3, data, sizeof(r3)); rx3Ms = millis(); count3++; new3 = true;
  }
}

void beep(int ms = 80) {
  digitalWrite(PIN_SIREN, LOW); delay(ms); digitalWrite(PIN_SIREN, HIGH);
}

void event(bool now, bool& was, const char* msg) {
  if (now && !was) { Serial.println(msg); logEvent(String(msg).substring(4)); if (beepOn) beep(); }
  was = now;
}

void setArmed(bool a, const char* who) {
  armed = a;
  lastAlarm = "";
  Serial.printf(">>> SYSTEM %s (%s)\n", armed ? "ARMED" : "DISARMED", who);
  logEvent(String("System ") + (armed ? "ARMED" : "DISARMED") + " (" + who + ")");
  beep(armed ? 300 : 80);
}

void handleOutsideEvent() {
  static uint32_t lastEventCount = 0;
  if (r3.eventCount == lastEventCount) return;   // the sender repeats each event 3 times
  lastEventCount = r3.eventCount;
  switch (r3.event) {
    case EV_CARD_OK:  Serial.printf(">>> CARD OK (%s)\n", r3.uid); beep(); unlockDoor("card"); break;
    case EV_CARD_BAD: Serial.printf(">>> UNKNOWN CARD (%s) at the front door!\n", r3.uid); logEvent(String("UNKNOWN CARD ") + r3.uid); break;
    case EV_CODE_OK:  Serial.println(">>> CODE OK"); beep(); unlockDoor("code"); break;
    case EV_CODE_BAD: Serial.println(">>> WRONG CODE at the front door!"); logEvent("WRONG CODE at the front door"); break;
    case EV_ARM:      setArmed(true, "keypad"); break;
    case EV_DISARM:
      if (r3.access) setArmed(false, "keypad");
      else Serial.println(">>> Disarm refused: scan a card or type the code first");
      break;
    case EV_DOORBELL: Serial.println(">>> DOORBELL"); logEvent("Doorbell"); beep(150); delay(100); beep(150); break;
  }
}


// ===================== DASHBOARD (web page) =====================
const char DASH_HTML[] PROGMEM = R"HTML(<!doctype html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SRF Smart Home</title>
<style>
body{font-family:system-ui,sans-serif;background:#0f1218;color:#e8e8e8;margin:0;padding:14px}
h1{font-size:20px;margin:0 0 4px}.sub{color:#8a93a3;font-size:13px;margin-bottom:12px}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(260px,1fr));gap:12px}
.card{background:#1a1f29;border-radius:12px;padding:14px}
.card h2{font-size:15px;margin:0 0 10px;color:#9fb3ff}
.row{display:flex;justify-content:space-between;padding:5px 0;border-bottom:1px solid #262c38;font-size:14px}
.row:last-child{border:0}.ok{color:#5fd38d}.bad{color:#ff6b6b;font-weight:600}.mid{color:#ffc857}
#banner{border-radius:12px;padding:14px;font-size:18px;font-weight:700;text-align:center;margin-bottom:12px;background:#1d3b2a}
#banner.alarm{background:#5a1717;animation:b 1s infinite}@keyframes b{50%{background:#8a1f1f}}
#banner.armed{background:#3b3216}
button{background:#2b3446;color:#fff;border:0;border-radius:10px;padding:12px;font-size:15px;margin:4px 0;width:100%}
button.red{background:#7a2323}button.green{background:#1f6b3e}
.btns{display:grid;grid-template-columns:1fr 1fr;gap:8px}
img{width:100%;border-radius:10px;background:#000;min-height:120px}
.ev{font-size:14px;color:#ffc857}
</style></head><body>
<h1>SRF Smart Home Security</h1><div class="sub">Team 22 &middot; live dashboard</div>
<div id="banner">Connecting...</div>
<div class="grid">
<div class="card"><h2>Controls</h2><div class="btns">
<button class="red" onclick="cmd('a')">Arm</button><button class="green" onclick="cmd('d')">Disarm</button>
<button onclick="cmd('u')">Unlock door 10 s</button><button onclick="cmd('f')">Fan on/off</button>
</div><div class="row"><span>Last event</span><span class="ev" id="ev">-</span></div></div>
<div class="card"><h2>Front door camera</h2><img id="cam"><div class="sub" style="margin-top:6px">Last alert photo:</div><img id="last"></div>
<div class="card"><h2>Room 1 &middot; living room + kitchen <span id="on1"></span></h2>
<div class="row"><span>Motion</span><span id="mot"></span></div>
<div class="row"><span>Fire</span><span id="fire"></span></div>
<div class="row"><span>Gas / smoke</span><span id="gas"></span></div>
<div class="row"><span>Temperature</span><span id="temp"></span></div>
<div class="row"><span>Panic button</span><span id="panic"></span></div></div>
<div class="card"><h2>Room 2 &middot; bedroom + bathroom <span id="on2"></span></h2>
<div class="row"><span>Sound</span><span id="snd"></span></div>
<div class="row"><span>Water leak</span><span id="wtr"></span></div>
<div class="row"><span>Safe</span><span id="safe"></span></div></div>
<div class="card"><h2>Outside &middot; front door <span id="on3"></span></h2>
<div class="row"><span>Door</span><span id="door"></span></div>
<div class="row"><span>Door lock</span><span id="lock"></span></div>
<div class="row"><span>Doormat</span><span id="mat"></span></div>
<div class="row"><span>Porch (ultrasonic)</span><span id="porch"></span></div>
<div class="row"><span>Driveway (IR)</span><span id="drive"></span></div></div>
<div class="card"><h2>Outputs</h2>
<div class="row"><span>Siren</span><span id="siren"></span></div>
<div class="row"><span>Fan</span><span id="fan"></span></div></div>
</div>
<script>
const camHost='192.168.4.1';
document.getElementById('cam').src='http://'+camHost+':81/stream';
function set(id,txt,cls){const e=document.getElementById(id);e.textContent=txt;e.className=cls||'';}
function on(id,v){set(id,v?'online':'offline',v?'ok':'bad');}
let lastPhoto='';
async function tick(){
 try{
  const d=await (await fetch('/data')).json();
  const b=document.getElementById('banner');
  if(d.alarm){b.textContent='ALARM: '+d.alarm;b.className='alarm';}
  else if(d.armed){b.textContent='ARMED';b.className='armed';}
  else{b.textContent='Disarmed - all good';b.className='';}
  on('on1',d.on1);on('on2',d.on2);on('on3',d.on3);
  set('mot',d.motion?'MOTION':'none',d.motion?'mid':'ok');
  set('fire',d.flame?'FIRE!':'no',d.flame?'bad':'ok');
  set('gas',!d.gasReady?'warming up':(d.gasAlarm?'GAS! ('+d.gas+')':'ok ('+d.gas+')'),d.gasAlarm?'bad':(d.gasReady?'ok':'mid'));
  set('temp',d.temp.toFixed(1)+' C',d.heat?'bad':'');
  set('panic',d.panic?'PRESSED!':'ready',d.panic?'bad':'ok');
  set('snd',d.noise?'NOISE':'quiet',d.noise?'mid':'ok');
  set('wtr',d.wet?'WATER!':'dry',d.wet?'bad':'ok');
  set('safe',d.moved?'MOVED!':'still',d.moved?'bad':'ok');
  set('door',d.door?'OPEN':'shut',d.door?'mid':'ok');
  set('lock',d.unlocked?'UNLOCKED':'locked',d.unlocked?'mid':'ok');
  set('mat',d.mat?'someone there':'empty',d.mat?'mid':'ok');
  set('porch',(d.porch<0?'--':d.porch+' cm')+(d.person?' PERSON':''),d.person?'mid':'');
  set('drive',d.drive+' cm'+(d.car?' CAR':''),d.car?'mid':'');
  set('siren',d.alarm?'ON':'off',d.alarm?'bad':'ok');
  set('fan',d.fan?'ON':'off',d.fan?'mid':'ok');
  set('ev',d.event+' ('+d.eventAgo+' s ago)','ev');
  if(d.event!==lastPhoto){lastPhoto=d.event;document.getElementById('last').src='http://'+camHost+'/last?t='+Date.now();}
 }catch(e){const b=document.getElementById('banner');b.textContent='Lost connection to main board';b.className='alarm';}
}
async function cmd(c){await fetch('/cmd?c='+c);tick();}
setInterval(tick,1000);tick();
</script></body></html>)HTML";

void handleRoot() { web.send_P(200, "text/html", DASH_HTML); }

void handleData() {
  bool on1 = count1 > 0 && millis() - rx1Ms < OFFLINE_MS;
  bool on2 = count2 > 0 && millis() - rx2Ms < OFFLINE_MS;
  bool on3 = count3 > 0 && millis() - rx3Ms < OFFLINE_MS;
  char buf[900];
  snprintf(buf, sizeof(buf),
    "{\"armed\":%d,\"alarm\":\"%s\",\"unlocked\":%d,\"fan\":%d,"
    "\"on1\":%d,\"on2\":%d,\"on3\":%d,"
    "\"motion\":%d,\"flame\":%d,\"panic\":%d,\"gasAlarm\":%d,\"gasReady\":%d,\"heat\":%d,\"gas\":%d,\"temp\":%.1f,"
    "\"noise\":%d,\"wet\":%d,\"moved\":%d,"
    "\"door\":%d,\"mat\":%d,\"person\":%d,\"car\":%d,\"porch\":%d,\"drive\":%d,"
    "\"event\":\"%s\",\"eventAgo\":%lu}",
    armed, danger.c_str(), doorUnlocked, fanOn,
    on1, on2, on3,
    r1.motion, r1.flame, r1.panic, r1.gasAlarm, r1.gasReady, r1.heat, r1.gas, r1.temp10 / 10.0,
    r2.noise, r2.wet, r2.moved,
    r3.door, r3.mat, r3.person, r3.car, r3.porchCm, r3.driveCm,
    lastEvent.c_str(), (millis() - lastEventMs) / 1000);
  web.sendHeader("Access-Control-Allow-Origin", "*");
  web.send(200, "application/json", buf);
}

void handleCmd() {
  String c = web.arg("c");
  if (c == "a") setArmed(true, "app");
  if (c == "d") setArmed(false, "app");
  if (c == "u") unlockDoor("app");
  if (c == "f") { fanManual = !fanManual; logEvent(String("Fan ") + (fanManual ? "ON" : "OFF") + " (app)"); }
  web.send(200, "text/plain", "ok");
}

void dashWifi() {
  // Join the camera's WiFi (channel 1). Retry every 15 s if it is not there.
  static unsigned long lastTry = 0;
  static bool wasConnected = false;
  bool c = WiFi.status() == WL_CONNECTED;
  if (c && !wasConnected) Serial.printf(">>> Dashboard ready: join WiFi %s and open http://%s\n", DASH_SSID, WiFi.localIP().toString().c_str());
  if (!c && wasConnected) Serial.println(">>> Dashboard WiFi lost (is the camera on?)");
  wasConnected = c;
  if (!c && (lastTry == 0 || millis() - lastTry > 15000)) {
    lastTry = millis();
    WiFi.begin(DASH_SSID, DASH_PASS, WIFI_CHANNEL);   // channel 1 only, so ESP-NOW keeps working
  }
}

void setup() {
  pinMode(PIN_SIREN, OUTPUT);
  digitalWrite(PIN_SIREN, HIGH);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_YELLOW, OUTPUT);
  pinMode(PIN_FAN, OUTPUT);
  digitalWrite(PIN_FAN, LOW);
  lockServo.setPeriodHertz(50);
  lockServo.attach(PIN_SERVO, 500, 2400);
  lockServo.write(SERVO_LOCKED);
  Serial.begin(115200);
  delay(300);
  Serial.println("\n===== SRF MAIN RECEIVER (main ESP32) =====");

  Wire.begin(PIN_SDA, PIN_SCL);
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  Serial.println(oledOk ? "OLED ........ OK" : "OLED ........ not found");

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(false);
  WiFi.config(DASH_IP, DASH_GW, DASH_MASK);
  esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);
  if (esp_now_init() != ESP_OK) { Serial.println("ESP-NOW FAILED"); delay(2000); ESP.restart(); }
  esp_now_register_recv_cb(onReceive);
  Serial.println("Waiting for Room 1, Room 2 and Outside...");
  web.on("/", handleRoot);
  web.on("/data", handleData);
  web.on("/cmd", handleCmd);
  web.begin();
  Serial.println("Dashboard: join WiFi SRF-Door-Cam (srf12345), open http://192.168.4.10");
}

void loop() {
  web.handleClient();
  dashWifi();

  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'b') { beepOn = !beepOn; Serial.printf("Beep %s\n", beepOn ? "ON" : "OFF"); }
    if (c == 'a') setArmed(true, "serial");
    if (c == 'd') setArmed(false, "serial");
    if (c == 'u') unlockDoor("serial");
    if (c == 'f') { fanManual = !fanManual; Serial.printf("Fan manual %s\n", fanManual ? "ON" : "OFF"); }
  }

  // Lock the door again after 10 s
  if (doorUnlocked && millis() > unlockUntil) {
    lockServo.write(SERVO_LOCKED);
    doorUnlocked = false;
    Serial.println(">>> DOOR LOCKED");
  }

  bool on1 = count1 > 0 && millis() - rx1Ms < OFFLINE_MS;
  bool on2 = count2 > 0 && millis() - rx2Ms < OFFLINE_MS;
  bool on3 = count3 > 0 && millis() - rx3Ms < OFFLINE_MS;
  static bool was1 = false, was2 = false, was3 = false;
  if (on1 != was1) { Serial.println(on1 ? ">>> Room 1 ONLINE" : ">>> Room 1 OFFLINE"); was1 = on1; }
  if (on2 != was2) { Serial.println(on2 ? ">>> Room 2 ONLINE" : ">>> Room 2 OFFLINE"); was2 = on2; }
  if (on3 != was3) { Serial.println(on3 ? ">>> Outside ONLINE" : ">>> Outside OFFLINE"); was3 = on3; }

  static bool wMotion, wFlame, wPanic, wGas, wHeat, wNoise, wWet, wMoved;
  static bool wDoor, wMat, wPerson, wCar;
  if (new1) {
    new1 = false;
    event(r1.motion,   wMotion, ">>> MOTION in living room");
    event(r1.flame,    wFlame,  ">>> FIRE in kitchen!");
    event(r1.panic,    wPanic,  ">>> PANIC BUTTON pressed!");
    event(r1.gasAlarm, wGas,    ">>> GAS / SMOKE in kitchen!");
    event(r1.heat,     wHeat,   ">>> VERY HOT in living room!");
  }
  if (new2) {
    new2 = false;
    event(r2.noise, wNoise, ">>> NOISE in bedroom");
    event(r2.wet,   wWet,   ">>> WATER in bathroom!");
    event(r2.moved, wMoved, ">>> SAFE MOVED!");
  }
  if (new3) {
    new3 = false;
    handleOutsideEvent();
    event(r3.door,   wDoor,   ">>> FRONT DOOR opened");
    event(r3.mat,    wMat,    ">>> Someone on the DOORMAT");
    event(r3.person, wPerson, ">>> Person at the PORCH");
    event(r3.car,    wCar,    ">>> Car in the DRIVEWAY");
  }

  // ----- Alarm logic -----
  // Always dangerous, armed or not
  // Fire and gas must be seen for 2 s in a row (a lamp flicker does not count)
  static unsigned long flameSince = 0, gasSince = 0;
  if (on1 && r1.flame)    { if (!flameSince) flameSince = millis(); } else flameSince = 0;
  if (on1 && r1.gasAlarm) { if (!gasSince)   gasSince   = millis(); } else gasSince = 0;
  bool fireReal = flameSince && millis() - flameSince > 2000;
  bool gasReal  = gasSince   && millis() - gasSince   > 2000;

  danger = "";
  if (fireReal)           danger = "FIRE";
  if (gasReal)            danger = "GAS";
  if (on1 && r1.panic)    danger = "PANIC";
  if (on2 && r2.wet)      danger = "WATER";
  // Only when armed
  if (armed && danger == "") {
    if (on3 && r3.door && !r3.access) danger = "DOOR";
    if (on1 && r1.motion)             danger = "MOTION";
    if (on2 && r2.moved)              danger = "SAFE";
  }
  if (danger != "" && danger != lastAlarm) { Serial.printf("!!!!! ALARM: %s !!!!!\n", danger.c_str()); logEvent("ALARM: " + danger); }
  if (danger != "") lastAlarm = danger;

  bool sirenOn = danger != "" && (millis() / 250) % 2;   // pulsing siren
  static bool sirenWas = false;
  if (danger != "" || sirenWas) { digitalWrite(PIN_SIREN, sirenOn ? LOW : HIGH); sirenWas = danger != ""; }

  bool alert = danger != "" ||
               (on1 && (r1.motion || r1.heat)) || (on2 && (r2.noise || r2.moved)) ||
               (on3 && (r3.door || r3.mat || r3.person));
  digitalWrite(PIN_LED_RED, alert);
  digitalWrite(PIN_LED_GREEN, !armed);
  fanOn = fanManual || (on1 && (r1.gasAlarm || r1.heat));
  digitalWrite(PIN_FAN, fanOn);
  bool blink = (millis() / 400) % 2;
  int online = on1 + on2 + on3;
  digitalWrite(PIN_LED_YELLOW, online == 3 ? HIGH : (online > 0 ? blink : LOW));

  static unsigned long lastPrint = 0;
  if (millis() - lastPrint < 1000) return;
  lastPrint = millis();

  Serial.printf("[SYSTEM] %s  door lock:%s  fan:%s%s%s\n", armed ? "ARMED" : "disarmed",
                doorUnlocked ? "UNLOCKED" : "locked", fanOn ? "ON" : "off",
                lastAlarm != "" ? "  last alarm: " : "", lastAlarm.c_str());
  if (on1) Serial.printf("[ROOM 1] motion:%d flame:%d panic:%d gas:%d%s temp:%.1fC\n",
                         r1.motion, r1.flame, r1.panic, r1.gas, r1.gasReady ? "" : "(warming)", r1.temp10 / 10.0);
  else     Serial.println("[ROOM 1] offline");
  if (on2) Serial.printf("[ROOM 2] sound:%s water:%d %s safe:%s\n",
                         r2.noise ? "NOISE" : "quiet", r2.water, r2.wet ? "WET" : "dry", r2.moved ? "MOVED" : "still");
  else     Serial.println("[ROOM 2] offline");
  if (on3) Serial.printf("[OUTSIDE] door:%s mat:%d porch:%dcm drive:%dcm access:%d\n",
                         r3.door ? "OPEN" : "shut", r3.mat, r3.porchCm, r3.driveCm, r3.access);
  else     Serial.println("[OUTSIDE] offline");

  if (!oledOk) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.print(on1 ? "R1 " : "-- ");
  oled.print(on2 ? "R2 " : "-- ");
  oled.print(on3 ? "OUT " : "--- ");
  oled.print(lastAlarm != "" ? lastAlarm : (doorUnlocked ? "OPEN" : (armed ? "ARMED" : "OFF")));
  oled.drawLine(0, 10, 127, 10, SSD1306_WHITE);
  oled.setCursor(0, 13);
  if (on1) {
    oled.printf("Mot:%s Fire:%s\n", r1.motion ? "YES" : "no", r1.flame ? "YES" : "no");
    oled.setCursor(0, 22);
    oled.printf("Gas:%s %.1fC P:%s", r1.gasReady ? (r1.gasAlarm ? "ALARM" : "ok") : "warm", r1.temp10 / 10.0,
                r1.panic ? "YES" : "-");
  } else oled.println("Room 1 offline");
  oled.setCursor(0, 33);
  if (on2) oled.printf("Snd:%s Wtr:%s Safe:%s", r2.noise ? "Y" : "n", r2.wet ? "WET" : "dry", r2.moved ? "MOV" : "ok");
  else     oled.print("Room 2 offline");
  oled.drawLine(0, 43, 127, 43, SSD1306_WHITE);
  oled.setCursor(0, 46);
  if (on3) {
    oled.printf("Door:%s Mat:%s\n", r3.door ? "OPEN" : "shut", r3.mat ? "YES" : "no");
    oled.setCursor(0, 56);
    oled.printf("Porch:%s Car:%s", r3.person ? "PERSON" : "-", r3.car ? "YES" : "no");
  } else oled.print("Outside offline");
  oled.display();
}
