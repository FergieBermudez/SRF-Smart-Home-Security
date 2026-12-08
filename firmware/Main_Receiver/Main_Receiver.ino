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
//  DASHBOARD (phone + laptop): connect to WiFi "SRF-Door-Cam" (password CHANGE_ME_PASSWORD),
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
const char* DASH_PASS = "CHANGE_ME_PASSWORD";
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
const char DASH_HTML[] PROGMEM = R"HTML(<!doctype html><html lang="en"><head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
<meta name="apple-mobile-web-app-capable" content="yes">
<meta name="apple-mobile-web-app-status-bar-style" content="black-translucent">
<meta name="apple-mobile-web-app-title" content="SRF Home">
<meta name="theme-color" content="#070b14">
<title>SRF Home</title>
<style>
:root{--bg:#070b14;--card:#0f1626;--card2:#141d31;--line:#1e2a42;--txt:#e8eefc;--dim:#8391ad;--cy:#22d3ee;--ok:#34d399;--warn:#fbbf24;--bad:#f43f5e;--vio:#a78bfa}
*{box-sizing:border-box;-webkit-tap-highlight-color:transparent}
body{margin:0;background:var(--bg) radial-gradient(1200px 600px at 50% -200px,#10213f 0,var(--bg) 60%) no-repeat;color:var(--txt);font:15px/1.35 -apple-system,BlinkMacSystemFont,"Segoe UI",Roboto,sans-serif;padding:calc(env(safe-area-inset-top) + 14px) 14px calc(env(safe-area-inset-bottom) + 24px)}
.wrap{max-width:1100px;margin:0 auto}
header{display:flex;align-items:center;gap:10px;margin-bottom:14px}
header svg{flex:none}
header h1{font-size:19px;margin:0;letter-spacing:.5px}
header small{display:block;color:var(--dim);font-size:12px;font-weight:500;letter-spacing:0}
.conn{margin-left:auto;display:flex;align-items:center;gap:6px;font-size:12px;color:var(--dim);background:var(--card);border:1px solid var(--line);padding:6px 10px;border-radius:99px}
.dot{width:8px;height:8px;border-radius:50%;background:var(--ok);box-shadow:0 0 0 0 var(--ok);animation:pulse 2s infinite}
.conn.off .dot{background:var(--bad);animation:none}
@keyframes pulse{0%{box-shadow:0 0 0 0 rgba(52,211,153,.6)}100%{box-shadow:0 0 0 8px rgba(52,211,153,0)}}
.grid{display:grid;gap:14px;grid-template-columns:1fr;align-items:start}
@media(min-width:760px){.grid{grid-template-columns:1fr 1fr}.span2{grid-column:span 2}}
@media(min-width:1050px){.grid{grid-template-columns:1.1fr 1fr 1fr}.hero{grid-row:span 2}}
.card{background:linear-gradient(180deg,var(--card2),var(--card));border:1px solid var(--line);border-radius:22px;padding:16px}
.card h2{font-size:13px;font-weight:700;letter-spacing:1.2px;text-transform:uppercase;color:var(--dim);margin:0 0 12px;display:flex;align-items:center;gap:8px}
.pill{margin-left:auto;font-size:11px;letter-spacing:.5px;padding:3px 9px;border-radius:99px;background:rgba(52,211,153,.12);color:var(--ok);border:1px solid rgba(52,211,153,.35)}
.pill.off{background:rgba(244,63,94,.12);color:var(--bad);border-color:rgba(244,63,94,.4)}
/* hero */
.hero{text-align:center;padding:22px 16px}
.ring{position:relative;width:190px;height:190px;margin:4px auto 14px}
.ring>svg{position:absolute;inset:0}
.ring .glow{position:absolute;inset:18px;border-radius:50%;background:radial-gradient(circle,var(--st) 0,transparent 70%);opacity:.22}
.ring .ico{position:absolute;inset:0;display:flex;align-items:center;justify-content:center}
#state{font-size:28px;font-weight:800;letter-spacing:3px;color:var(--st)}
#stateSub{color:var(--dim);font-size:14px;margin-top:4px;min-height:19px}
.hero{--st:var(--ok)}
.hero.armed{--st:var(--warn)}
.hero.alarm{--st:var(--bad);animation:flash 1s infinite}
@keyframes flash{50%{box-shadow:0 0 0 2px var(--bad),0 0 40px rgba(244,63,94,.45)}}
.arc{transition:stroke .3s;stroke:var(--st)}
.spin{transform-origin:95px 95px;animation:spin 6s linear infinite}
@keyframes spin{to{transform:rotate(360deg)}}
.seg{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-top:18px}
.btn{appearance:none;border:1px solid var(--line);background:var(--card2);color:var(--txt);font:600 15px/1 inherit;font-family:inherit;padding:15px 10px;border-radius:16px;display:flex;align-items:center;justify-content:center;gap:8px;cursor:pointer;transition:transform .08s,background .2s,border-color .2s}
.btn:active{transform:scale(.96)}
.btn.arm{background:linear-gradient(180deg,#4a3a10,#3a2d0b);border-color:#6b5414;color:#fde68a}
.btn.dis{background:linear-gradient(180deg,#0f4430,#0b3424);border-color:#166b4a;color:#bbf7d0}
.btn.on{border-color:var(--cy);background:rgba(34,211,238,.12);color:#a5f3fc}
.btn small{font-weight:500;color:var(--dim);font-size:12px}
.event{margin-top:16px;display:flex;gap:10px;align-items:center;text-align:left;background:rgba(255,255,255,.03);border:1px solid var(--line);border-radius:14px;padding:10px 12px;font-size:14px}
.event b{display:block;font-size:11px;letter-spacing:1px;color:var(--dim);font-weight:700}
/* camera */
.cam{position:relative;border-radius:16px;overflow:hidden;background:#000;aspect-ratio:4/3}
.cam img{width:100%;height:100%;object-fit:cover;display:block}
.cam .tag{position:absolute;top:10px;left:10px;font-size:11px;font-weight:800;letter-spacing:1px;padding:4px 8px;border-radius:8px;background:rgba(244,63,94,.9)}
.cam .tag.alt{background:rgba(251,191,36,.95);color:#1a1300}
.cam .none{position:absolute;inset:0;display:flex;align-items:center;justify-content:center;color:var(--dim);font-size:14px;text-align:center;padding:20px}
.tabs{display:flex;gap:6px;margin-left:auto}
.tabs button{appearance:none;border:1px solid var(--line);background:none;color:var(--dim);font:600 11px inherit;font-family:inherit;padding:5px 10px;border-radius:99px;letter-spacing:.5px}
.tabs button.sel{color:var(--txt);background:var(--card2);border-color:#2c3b5c}
/* tiles */
.tiles{display:grid;grid-template-columns:1fr 1fr;gap:10px}
.tile{background:rgba(255,255,255,.025);border:1px solid var(--line);border-radius:16px;padding:12px;display:flex;flex-direction:column;gap:6px;transition:border-color .25s,background .25s}
.tile .top{display:flex;align-items:center;justify-content:space-between}
.tile .em{font-size:20px}
.tile .lbl{font-size:12px;color:var(--dim);font-weight:600}
.tile .val{font-size:16px;font-weight:700}
.tile i{width:9px;height:9px;border-radius:50%;background:var(--ok);display:block}
.tile.warn{border-color:rgba(251,191,36,.45);background:rgba(251,191,36,.07)}.tile.warn i{background:var(--warn)}.tile.warn .val{color:#fde68a}
.tile.bad{border-color:rgba(244,63,94,.6);background:rgba(244,63,94,.1)}.tile.bad i{background:var(--bad);animation:blink .8s infinite}.tile.bad .val{color:#fecdd3}
.tile.idle i{background:#475569}
@keyframes blink{50%{opacity:.25}}
.bar{height:6px;border-radius:9px;background:#1b2538;overflow:hidden}
.bar span{display:block;height:100%;width:0;border-radius:9px;background:linear-gradient(90deg,var(--ok),var(--warn),var(--bad));transition:width .5s}
.offline .tile{opacity:.4}
/* house map */
.map svg{width:100%;height:auto;display:block}
.map text.s{font:600 7.5px -apple-system,Segoe UI,sans-serif;fill:#5b6987;letter-spacing:.3px;text-anchor:middle}
.map text{font:700 11px -apple-system,Segoe UI,sans-serif;fill:#8391ad;letter-spacing:1px}
.sd{fill:#34d399;transition:fill .3s}
.sd.warn{fill:#fbbf24}.sd.bad{fill:#f43f5e}
.sd.bad,.sd.warn{animation:blink .8s infinite}
.outs{display:grid;grid-template-columns:1fr 1fr;gap:10px;margin-top:12px}
.row{display:flex;justify-content:space-between;align-items:center;padding:9px 0;border-bottom:1px solid var(--line);font-size:14px}
.row:last-child{border:0}.row span:last-child{font-weight:700}
.g{color:var(--ok)}.y{color:var(--warn)}.r{color:var(--bad)}
footer{color:#4b5875;text-align:center;font-size:12px;margin-top:18px}
</style></head><body><div class="wrap">

<header>
<svg width="34" height="38" viewBox="0 0 120 134"><path d="M60 4L112 22V60C112 95 90 120 60 130C30 120 8 95 8 60V22Z" fill="rgba(34,211,238,.1)" stroke="#22d3ee" stroke-width="8"/><path d="M36 66L54 84L88 46" fill="none" stroke="#22d3ee" stroke-width="12" stroke-linecap="round" stroke-linejoin="round"/></svg>
<h1>SRF HOME<small>Team 22 security</small></h1>
<div class="conn" id="conn"><span class="dot"></span><span id="connTxt">Connecting</span></div>
</header>

<div class="grid">

<section class="card hero" id="hero">
 <div class="ring">
  <div class="glow"></div>
  <svg viewBox="0 0 190 190"><circle cx="95" cy="95" r="84" fill="none" stroke="#1b2538" stroke-width="10"/>
   <g class="spin"><circle class="arc" cx="95" cy="95" r="84" fill="none" stroke-width="10" stroke-linecap="round" stroke-dasharray="380 148"/></g></svg>
  <div class="ico"><svg width="70" height="78" viewBox="0 0 120 134"><path d="M60 4L112 22V60C112 95 90 120 60 130C30 120 8 95 8 60V22Z" fill="none" stroke="currentColor" stroke-width="8" style="color:var(--st)"/><path id="glyph" d="M36 66L54 84L88 46" fill="none" stroke="currentColor" stroke-width="12" stroke-linecap="round" stroke-linejoin="round" style="color:var(--st)"/></svg></div>
 </div>
 <div id="state">—</div>
 <div id="stateSub">Connecting to the main board…</div>
 <div class="seg">
  <button class="btn arm" onclick="cmd('a',this)">🔒 Arm</button>
  <button class="btn dis" onclick="cmd('d',this)">🔓 Disarm</button>
  <button class="btn" id="bUnlock" onclick="cmd('u',this)">🚪 Unlock <small>10 s</small></button>
  <button class="btn" id="bFan" onclick="cmd('f',this)">🌀 Fan <small id="fanTxt">off</small></button>
 </div>
 <div class="event"><span style="font-size:20px">🕑</span><div><b>LAST EVENT</b><span id="ev">—</span></div></div>
</section>

<section class="card">
 <h2>📹 Front door <div class="tabs"><button id="tLive" class="sel" onclick="camTab(0)">LIVE</button><button id="tLast" onclick="camTab(1)">LAST ALERT</button></div></h2>
 <div class="cam"><img id="cam" alt=""><div class="none" id="camNone">Camera offline<br>Is the ESP32-CAM on?</div><span class="tag" id="camTag">● LIVE</span></div>
</section>

<section class="card map">
 <h2>🏠 House</h2>
 <svg viewBox="0 0 320 214">
  <path d="M10 70L160 8L310 70" fill="none" stroke="#2c3b5c" stroke-width="4" stroke-linejoin="round"/>
  <rect x="24" y="66" width="272" height="112" rx="8" fill="#0b1220" stroke="#2c3b5c" stroke-width="3"/>
  <line x1="160" y1="66" x2="160" y2="178" stroke="#2c3b5c" stroke-width="2" stroke-dasharray="5 5"/>
  <rect x="140" y="146" width="40" height="32" fill="#141d31" stroke="#2c3b5c" stroke-width="2"/>
  <text x="38" y="86">ROOM 1</text><text x="174" y="86">ROOM 2</text><text x="26" y="202">OUTSIDE</text>
  <circle id="m_mot" class="sd" cx="60" cy="112" r="7"/><circle id="m_fire" class="sd" cx="92" cy="112" r="7"/><circle id="m_gas" class="sd" cx="124" cy="112" r="7"/>
  <circle id="m_panic" class="sd" cx="60" cy="146" r="7"/><circle id="m_heat" class="sd" cx="92" cy="146" r="7"/>
  <circle id="m_snd" class="sd" cx="196" cy="112" r="7"/><circle id="m_wtr" class="sd" cx="228" cy="112" r="7"/><circle id="m_safe" class="sd" cx="260" cy="112" r="7"/>
  <circle id="m_door" class="sd" cx="160" cy="162" r="6"/>
  <circle id="m_mat" class="sd" cx="160" cy="190" r="6"/><circle id="m_porch" class="sd" cx="100" cy="190" r="6"/><circle id="m_car" class="sd" cx="250" cy="190" r="6"/>
 <text class="s" x="60" y="124">MOTION</text><text class="s" x="92" y="124">FIRE</text><text class="s" x="124" y="124">GAS</text><text class="s" x="60" y="158">PANIC</text><text class="s" x="92" y="158">TEMP</text><text class="s" x="196" y="124">SOUND</text><text class="s" x="228" y="124">WATER</text><text class="s" x="260" y="124">SAFE</text><text class="s" x="100" y="206">PORCH</text><text class="s" x="250" y="206">CAR</text><text class="s" x="196" y="192">MAT</text>
 </svg>
</section>

<section class="card" id="c1">
 <h2>🛋️ Room 1 <span class="pill" id="on1">online</span></h2>
 <div class="tiles">
  <div class="tile" id="t_mot"><div class="top"><span class="em">🚶</span><i></i></div><span class="lbl">Motion</span><span class="val" id="v_mot">—</span></div>
  <div class="tile" id="t_fire"><div class="top"><span class="em">🔥</span><i></i></div><span class="lbl">Fire</span><span class="val" id="v_fire">—</span></div>
  <div class="tile" id="t_gas"><div class="top"><span class="em">💨</span><i></i></div><span class="lbl">Gas / smoke</span><span class="val" id="v_gas">—</span><div class="bar"><span id="gasBar"></span></div></div>
  <div class="tile" id="t_temp"><div class="top"><span class="em">🌡️</span><i></i></div><span class="lbl">Temperature</span><span class="val" id="v_temp">—</span></div>
  <div class="tile" id="t_panic" style="grid-column:span 2"><div class="top"><span class="em">🆘</span><i></i></div><span class="lbl">Panic button</span><span class="val" id="v_panic">—</span></div>
 </div>
</section>

<section class="card" id="c2">
 <h2>🛏️ Room 2 <span class="pill" id="on2">online</span></h2>
 <div class="tiles">
  <div class="tile" id="t_snd"><div class="top"><span class="em">🔊</span><i></i></div><span class="lbl">Sound</span><span class="val" id="v_snd">—</span></div>
  <div class="tile" id="t_wtr"><div class="top"><span class="em">💧</span><i></i></div><span class="lbl">Water leak</span><span class="val" id="v_wtr">—</span></div>
  <div class="tile" id="t_safe" style="grid-column:span 2"><div class="top"><span class="em">🔐</span><i></i></div><span class="lbl">Safe</span><span class="val" id="v_safe">—</span></div>
 </div>
</section>

<section class="card" id="c3">
 <h2>🌳 Outside <span class="pill" id="on3">online</span></h2>
 <div class="tiles">
  <div class="tile" id="t_door"><div class="top"><span class="em">🚪</span><i></i></div><span class="lbl">Front door</span><span class="val" id="v_door">—</span></div>
  <div class="tile" id="t_lock"><div class="top"><span class="em">🔒</span><i></i></div><span class="lbl">Door lock</span><span class="val" id="v_lock">—</span></div>
  <div class="tile" id="t_porch"><div class="top"><span class="em">🧍</span><i></i></div><span class="lbl">Porch</span><span class="val" id="v_porch">—</span></div>
  <div class="tile" id="t_car"><div class="top"><span class="em">🚗</span><i></i></div><span class="lbl">Driveway</span><span class="val" id="v_car">—</span></div>
  <div class="tile" id="t_mat" style="grid-column:span 2"><div class="top"><span class="em">🟫</span><i></i></div><span class="lbl">Doormat</span><span class="val" id="v_mat">—</span></div>
 </div>
</section>

<section class="card">
 <h2>⚙️ Outputs</h2>
 <div class="row"><span>📢 Siren</span><span id="o_siren">—</span></div>
 <div class="row"><span>🌀 Fan</span><span id="o_fan">—</span></div>
 <div class="row"><span>🔒 Door lock</span><span id="o_lock">—</span></div>
 <div class="row"><span>🛡️ System</span><span id="o_sys">—</span></div>
</section>

</div>
<footer>SRF Smart Home Security · Team 22 · CDA4630</footer>
</div>
<script>
var CAM='192.168.4.1',$=function(i){return document.getElementById(i)},camMode=0,lastEv='',camOk=false;
function tile(k,txt,st,m){var t=$('t_'+k);t.className='tile '+(st||'');$('v_'+k).textContent=txt;var d=$('m_'+(m||k));if(d)d.setAttribute('class','sd '+(st&&st!=='idle'?st:''));}
function online(n,v){var p=$('on'+n);p.textContent=v?'online':'offline';p.className='pill'+(v?'':' off');$('c'+n).classList.toggle('offline',!v);}
function camTab(m){camMode=m;$('tLive').className=m?'':'sel';$('tLast').className=m?'sel':'';loadCam();}
function loadCam(){var i=$('cam');$('camTag').textContent=camMode?'LAST ALERT':'● LIVE';$('camTag').className='tag'+(camMode?' alt':'');
 i.onload=function(){$('camNone').style.display='none';i.style.visibility='visible';camOk=true};i.onerror=function(){$('camNone').style.display='flex';i.style.visibility='hidden';camOk=false};
 i.src=camMode?'http://'+CAM+'/last?t='+Date.now():'http://'+CAM+':81/stream';}
function ago(s){return s<60?s+' s ago':s<3600?Math.floor(s/60)+' min ago':Math.floor(s/3600)+' h ago'}
function render(d){
 var h=$('hero');
 if(d.alarm){h.className='card hero alarm';$('state').textContent='ALARM';$('stateSub').textContent=d.alarm;$('glyph').setAttribute('d','M60 38V74M60 92V94');}
 else if(d.armed){h.className='card hero armed';$('state').textContent='ARMED';$('stateSub').textContent='Watching doors, motion and the safe';$('glyph').setAttribute('d','M36 66L54 84L88 46');}
 else{h.className='card hero';$('state').textContent='DISARMED';$('stateSub').textContent='Safety sensors are still on';$('glyph').setAttribute('d','M36 66L54 84L88 46');}
 online(1,d.on1);online(2,d.on2);online(3,d.on3);
 tile('mot',d.motion?'Motion':'Clear',d.motion?'warn':'');
 tile('fire',d.flame?'FIRE!':'No fire',d.flame?'bad':'');
 var gp=Math.min(100,Math.round(d.gas/40));$('gasBar').style.width=(d.gasReady?gp:0)+'%';
 tile('gas',!d.gasReady?'Warming up':(d.gasAlarm?'GAS! '+d.gas:'Clean air'),d.gasAlarm?'bad':(d.gasReady?'':'idle'));
 tile('temp',d.temp.toFixed(1)+' °C',d.heat?'bad':'','heat');
 tile('panic',d.panic?'PRESSED!':'Ready',d.panic?'bad':'');
 tile('snd',d.noise?'Noise!':'Quiet',d.noise?'warn':'');
 tile('wtr',d.wet?'WATER!':'Dry',d.wet?'bad':'');
 tile('safe',d.moved?'MOVED!':'Still',d.moved?'bad':'');
 tile('door',d.door?'Open':'Closed',d.door?'warn':'');
 tile('lock',d.unlocked?'Unlocked':'Locked',d.unlocked?'warn':'','x');
 tile('porch',d.person?'Person · '+d.porch+' cm':(d.porch<0?'Nobody':d.porch+' cm'),d.person?'warn':'');
 tile('car',d.car?'Car · '+d.drive+' cm':'Empty',d.car?'warn':'');
 tile('mat',d.mat?'Someone on it':'Empty',d.mat?'warn':'');
 $('o_siren').innerHTML=d.alarm?'<span class="r">ON</span>':'<span class="g">Off</span>';
 $('o_fan').innerHTML=d.fan?'<span class="y">ON</span>':'<span class="g">Off</span>';
 $('o_lock').innerHTML=d.unlocked?'<span class="y">Unlocked</span>':'<span class="g">Locked</span>';
 $('o_sys').innerHTML=d.alarm?'<span class="r">Alarm</span>':d.armed?'<span class="y">Armed</span>':'<span class="g">Disarmed</span>';
 $('fanTxt').textContent=d.fan?'on':'off';$('bFan').classList.toggle('on',!!d.fan);$('bUnlock').classList.toggle('on',!!d.unlocked);
 $('ev').textContent=d.event?d.event+' · '+ago(d.eventAgo):'Nothing yet';
 if(d.event&&d.event!==lastEv){var first=lastEv==='';lastEv=d.event;if(camMode||!camOk)loadCam();}
}
function setConn(ok){$('conn').className='conn'+(ok?'':' off');$('connTxt').textContent=ok?'Live':'No connection';
 if(!ok){var h=$('hero');h.className='card hero alarm';$('state').textContent='OFFLINE';$('stateSub').textContent='Lost connection to the main board';}}
function tick(){fetch('/data',{cache:'no-store'}).then(function(r){return r.json()}).then(function(d){setConn(true);render(d)}).catch(function(){setConn(false)});}
function cmd(c,b){if(b){b.style.opacity=.6;setTimeout(function(){b.style.opacity=1},300)}fetch('/cmd?c='+c).then(tick);}
loadCam();tick();setInterval(tick,1000);setInterval(function(){if(!camOk&&!camMode)loadCam()},10000);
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
  Serial.println("Dashboard: join WiFi SRF-Door-Cam (CHANGE_ME_PASSWORD), open http://192.168.4.10");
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
