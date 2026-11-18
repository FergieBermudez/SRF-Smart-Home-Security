<p align="center">
  <img src="docs/banner.svg" alt="SRF Smart Home Security" width="100%">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/ESP32-Dev%20Module-22d3ee?style=for-the-badge&logo=espressif&logoColor=white" alt="ESP32">
  <img src="https://img.shields.io/badge/ESP32--CAM-AI%20Thinker-ef4444?style=for-the-badge&logo=espressif&logoColor=white" alt="ESP32-CAM">
  <img src="https://img.shields.io/badge/Arduino-IDE-00979D?style=for-the-badge&logo=arduino&logoColor=white" alt="Arduino">
  <img src="https://img.shields.io/badge/iPhone-Dashboard-111827?style=for-the-badge&logo=apple&logoColor=white" alt="iPhone">
  <img src="https://img.shields.io/badge/Telegram-Alerts-26A5E4?style=for-the-badge&logo=telegram&logoColor=white" alt="Telegram">
</p>

<p align="center"><b>A model smart house that protects itself.</b><br>
15 different sensors · live front-door camera · alarm panel on your phone · alerts to Telegram</p>

---

## ✨ What it does

| | |
|---|---|
| 🛡️ **Alarm system** | Arm and disarm with a keypad code, an RFID card, or the phone. Exit and entry delays like a real alarm. |
| 🚨 **Intruder detection** | Motion, laser tripwire, door sensor, sound, and a safe that knows when it is moved. |
| 🔥 **Safety 24/7** | Fire, gas/smoke, water leaks and overheating are watched even when the alarm is off. |
| 🆘 **Panic button** | One touch sounds the siren and sends a message to your phone. |
| 📹 **Live camera** | ESP32-CAM streams the front door straight into the dashboard. |
| 📱 **Phone dashboard** | Security panel website for iPhone: status ring, PIN pad, house map, all sensors, event log. |
| 📨 **Telegram alerts** | Get the alarm reason on your phone, even when you are away from home. |
| 🔒 **Smart outputs** | Servo door lock, ventilation fan, siren, status LEDs and an OLED screen. |

---

## 📱 Phone dashboard

The main ESP32 hosts the dashboard itself — no app to install. Open it in Safari, then **Share → Add to Home Screen** and it works like an app.

- **Status ring** — Disarmed / Exit delay / Armed / Entry delay / Alarm, with a live countdown
- **PIN pad** — arm, disarm and silence the siren from the phone
- **Live camera** — CAM-01 front door with a LIVE badge
- **House map** — every sensor is a dot on the floor plan; it turns red and pulses when triggered
- **Sensors, environment and outputs** — temperature and gas bars, siren / lock / fan status
- **Event log** — the last 10 events, color coded

> **Try it without the hardware:** open `web/index.html?demo` in any browser. Demo code: **1234**.

---

## 🧠 How it works

~~~mermaid
flowchart LR
  subgraph R1[Room 1 - living / kitchen]
    PIR[PIR motion] & TMP[Temperature] & GAS[Gas MQ-2] & FL[Flame] & PAN[Panic button]
  end
  subgraph R2[Room 2 - bedroom / bath]
    SND[Sound] & WAT[Water] & ACC[Safe accelerometer] & LAS[Laser tripwire]
  end
  subgraph OUT[Outside]
    DOOR[Door reed] & MAT[Door mat] & US[Ultrasonic] & IR[Garage IR] & KEY[Keypad] & RF[RFID]
  end
  R1 & R2 & OUT --> MCP[MCP23017 expander + ADC pins]
  MCP --> ESP[ESP32 main board]
  ESP --> ACT[Siren · LEDs · servo lock · fan · OLED]
  ESP -- WiFi --> WEB[Phone dashboard]
  CAM[ESP32-CAM] -- live video --> WEB
  ESP -- internet --> TG[Telegram alert]
~~~

### Alarm modes

~~~mermaid
stateDiagram-v2
  [*] --> DISARMED
  DISARMED --> EXIT_DELAY: correct code / RFID / phone
  EXIT_DELAY --> ARMED: 15 s
  ARMED --> ENTRY_DELAY: front door opens
  ENTRY_DELAY --> DISARMED: correct code
  ENTRY_DELAY --> ALARM: 15 s, no code
  ARMED --> ALARM: motion, laser, sound, safe moved, 3 wrong codes
  DISARMED --> ALARM: fire, gas, water, heat, panic
  ALARM --> DISARMED: correct code
~~~

---

## 🔌 The 15 sensors

| # | Sensor | Where | Detects |
|---|---|---|---|
| 1 | PIR HC-SR501 | Room 1 – living room | Motion |
| 2 | MCP9700 temperature | Room 1 | Heat (fan on > 30 °C, alarm > 50 °C) |
| 3 | MQ-2 gas/smoke | Room 1 – kitchen | Gas, smoke, CO |
| 4 | Flame KY-026 | Room 1 – kitchen | Fire |
| 5 | Touch TTP223 | Room 1 | **Panic button** |
| 6 | Sound KY-038 | Room 2 – bedroom | Loud noise / glass |
| 7 | Water FC-37 | Room 2 – bathroom | Water leak |
| 8 | Accelerometer ADXL335 | Room 2 – safe | Safe moved |
| 9 | Laser + photocell GL5516 | Hallway | Beam broken |
| 10 | Magnetic reed switch | Outside – front door | Door opened |
| 11 | Pressure FSR402 | Outside – door mat | Someone steps on it |
| 12 | Keypad 4x4 | Outside – entrance | Code to arm/disarm |
| 13 | RFID RC522 | Outside – entrance | Card to arm/disarm |
| 14 | Ultrasonic HC-SR04 | Outside – entrance | Someone approaching |
| 15 | Sharp IR GP2Y0A21 | Outside – garage | Car / person |

**Outputs:** buzzer siren · red/green/yellow LEDs · SG90 servo door lock · ventilation fan (2N2222) · OLED screen

---

## 🔧 Wiring

| Output | ESP32 pin | | Output | ESP32 pin |
|---|---|---|---|---|
| 🔴 Red LED (alarm) | GPIO 26 | | 📢 Siren (LOW = on) | GPIO 25 |
| 🟢 Green LED (armed) | GPIO 14 | | 🔒 Servo lock | GPIO 4 |
| 🟡 Yellow LED (WiFi) | GPIO 2 | | 🌀 Fan (2N2222) | GPIO 15 |

OLED: SDA 21 · SCL 22. Every pin is in **[docs/wiring.md](docs/wiring.md)** and in `config.h`.

> **Test the outputs first:** upload `firmware/Output_Test/Output_Test.ino`. It lights each LED, beeps, moves the lock, spins the fan and shows each step on the OLED.

---

## 📁 Project files

~~~text
firmware/
  Output_Test/                  quick test for the LEDs, siren, servo, fan and OLED
  Smart_Home_Security/          main ESP32 (open the .ino in Arduino IDE)
    Smart_Home_Security.ino       main program
    config.h                      ALL pins and settings
    web_page.h                    the phone dashboard (built from web/index.html)
    secrets_example.h             copy to secrets.h and fill in
  ESP32_CAM/                    camera board
    ESP32_CAM.ino
    cam_secrets_example.h         copy to cam_secrets.h and fill in
web/
  index.html                    readable copy of the dashboard (+ demo mode)
docs/
  wiring.md                     pin table for the breadboards
  banner.svg                    this page's banner
~~~

---

## 🚀 Setup

<details>
<summary><b>1. Arduino IDE (one time)</b></summary>

1. **File → Preferences → Additional boards manager URLs:**
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Tools → Board → Boards Manager →** install **esp32** by Espressif.
3. **Library Manager →** install: Adafruit MCP23017 Arduino Library · Adafruit SSD1306 (+ Adafruit GFX) · MFRC522 (GithubCommunity) · ESP32Servo · UniversalTelegramBot · ArduinoJson
</details>

<details>
<summary><b>2. Camera (ESP32-CAM on the MB board)</b></summary>

1. In `firmware/ESP32_CAM/` copy `cam_secrets_example.h` → **`cam_secrets.h`** and type your WiFi.
2. Open `ESP32_CAM.ino`. **Board: AI Thinker ESP32-CAM.** Upload.
   Stuck on `Connecting....`? Hold **IO0** on the MB, tap **RST**, let go.
3. Serial Monitor **115200**, tap RST → it prints `http://192.168.1.60`.
4. If your router uses `192.168.0.x`, change `CAM_IP` and `CAM_GATEWAY`.
</details>

<details>
<summary><b>3. Main ESP32</b></summary>

1. In `firmware/Smart_Home_Security/` copy `secrets_example.h` → **`secrets.h`**.
2. Fill in WiFi, alarm code, Telegram token + chat ID, and `CAMERA_IP`.
3. Open `Smart_Home_Security.ino`. **Board: NodeMCU-32S.** Upload (hold **BOOT** if it gets stuck on Connecting).
4. Serial Monitor **115200** shows which parts were found and the dashboard address.
</details>

<details>
<summary><b>4. Open it on the iPhone</b></summary>

- Same WiFi as the house → Safari → the IP from the Serial Monitor, or `http://srf-security.local`
- **Share → Add to Home Screen**
- No house WiFi? Join **SRF-Security** (password `srf12345`) → `http://192.168.4.1`
</details>

<details>
<summary><b>5. Telegram alerts (free)</b></summary>

1. Telegram → **@BotFather** → `/newbot` → copy the **token**.
2. **@userinfobot** → copy your **chat ID**.
3. Open your new bot and press **Start**.
4. Put both in `secrets.h` and upload again.
</details>

<details>
<summary><b>⚙️ Adjusting sensors</b></summary>

Everything is in **`config.h`**:
- Sensor works backwards (says FIRE when there is none) → flip `HIGH`/`LOW` in the `_ACTIVE` lines.
- Gas, laser, garage IR, distance and safe sensitivity → change the *Thresholds*. Watch the values on the dashboard to pick them.
- RFID: tap your card, copy the UID from the Serial Monitor into `AUTHORIZED_CARDS`.
- Keep the safe still at power on (it saves its rest position, and again every time you arm).
- The MQ-2 warms up for about 1 minute; gas is ignored until then.
- Test the fan fast: set `FAN_ON_TEMP_C` to `20.0`.
</details>

---

## ⚠️ Important

- **Never upload `secrets.h` or `cam_secrets.h`** — they hold your passwords. `.gitignore` already blocks them.
- Analog sensors use only ADC1 pins (32–39) because **ADC2 pins stop working when WiFi is on**.
- RC522 is **3.3 V only**. HC-SR04 ECHO and MQ-2 AO need a **voltage divider** (5 V → 3.3 V).
- The ESP32-CAM needs a strong 5 V supply (2 A+), or it keeps restarting.
- Dashboard and video work on the **same WiFi** only. Telegram works from anywhere.

---

<p align="center"><b>Team 22 · SRF</b> — CDA4630 Embedded System Design</p>
