# SRF Smart Home Security

**Team 22 · CDA4630 Embedded System Design**

An ESP32 home security system for a model house. It has **15 different sensors**, a **WiFi camera**, a **website for the phone** (works on iPhone) and **Telegram alerts**.

```
 15 sensors ──► ESP32 (main) ──► siren, LEDs, door lock, fan, OLED
                    │
                    │ WiFi
                    ▼
                 router ◄── ESP32-CAM (front door video)
                    │
                    ▼
        iPhone:  website (all sensors + live video + arm/disarm)
                 Telegram (alarm / panic / fire alerts, even away from home)
```

---

## Folder layout

```
firmware/
  Smart_Home_Security/        <- main ESP32 (open the .ino in Arduino IDE)
    Smart_Home_Security.ino      main program
    config.h                     ALL pins and settings
    web_page.h                   the phone website
    secrets_example.h            copy to secrets.h and fill in
  ESP32_CAM/                  <- camera board
    ESP32_CAM.ino
    cam_secrets_example.h        copy to cam_secrets.h and fill in
docs/
  wiring.md                   pin table for the breadboards
  servo_fan_wiring.svg        diagram: door lock servo + fan
```

---

## The 15 sensors

| # | Sensor | Where | Detects |
|---|---|---|---|
| 1 | PIR HC-SR501 | Room 1 – living room | Motion |
| 2 | MCP9700 temperature | Room 1 | Heat (turns on fan > 30 °C, alarm > 50 °C) |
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

Outputs: siren (buzzer), red/green/yellow LEDs, SG90 servo door lock, 5V fan (driven by an L293D), OLED screen.

---

## Wiring diagram – door lock + fan

![Door lock servo and fan wiring](docs/servo_fan_wiring.svg)

All other pins: [docs/wiring.md](docs/wiring.md)

---

## How the alarm works

| Mode | What happens |
|---|---|
| **DISARMED** | Only safety sensors are on: fire, gas, water, heat, panic button |
| **EXIT DELAY** | 15 s to leave. Green LED blinks, beep every second |
| **ARMED** | Everything is on. Door locks (servo) |
| **ENTRY DELAY** | Front door opened: 15 s to type the code |
| **ALARM** | Siren + red LED + Telegram message. Website shows which sensor |

- **Arm / disarm:** type the code and `#` on the keypad, tap an RFID card, or use the website.
- `*` clears what you typed. `B` changes the OLED page (shows all sensor values).
- 3 wrong codes while armed → alarm.
- Outside sensors (mat, ultrasonic, garage IR) only give a warning beep + message, no siren.

---

## Setup (step by step)

### 1. Arduino IDE
1. **File → Preferences → Additional boards manager URLs:**
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Tools → Board → Boards Manager →** install **esp32** by Espressif.
3. **Library Manager →** install:
   - Adafruit MCP23017 Arduino Library
   - Adafruit SSD1306 (say yes to Adafruit GFX)
   - MFRC522 (by GithubCommunity)
   - ESP32Servo
   - UniversalTelegramBot
   - ArduinoJson

### 2. Get the code
Green **Code** button → **Download ZIP** → unzip. (Or GitHub Desktop → Clone.)

### 3. Camera first (ESP32-CAM on the MB board)
1. In `firmware/ESP32_CAM/` copy `cam_secrets_example.h` → **`cam_secrets.h`** and type your WiFi.
2. Open `ESP32_CAM.ino`. **Board: AI Thinker ESP32-CAM.** Upload.
   If stuck on `Connecting....` → hold **IO0** on the MB, tap **RST**, let go.
3. Serial Monitor **115200**, tap RST. It prints `http://192.168.1.60`. Open it on the phone.
4. If your router uses `192.168.0.x`, change `CAM_IP` and `CAM_GATEWAY` to match.

### 4. Main ESP32
1. In `firmware/Smart_Home_Security/` copy `secrets_example.h` → **`secrets.h`**.
2. Fill in WiFi, alarm code, Telegram token + chat ID, and `CAMERA_IP` (same as step 3).
3. Open `Smart_Home_Security.ino`. **Board: ESP32 Dev Module.** Upload.
4. Serial Monitor **115200**. It says which parts were found and prints the website address.

### 5. Open it on the iPhone
- Same WiFi as the house → Safari → the IP from the Serial Monitor (or `http://srf-security.local`).
- **Share → Add to Home Screen** → now it has an icon like an app.
- No house WiFi? The ESP32 makes its own network **SRF-Security** (password `srf12345`) → open `http://192.168.4.1`.

### 6. Telegram alerts (free)
1. In Telegram talk to **@BotFather** → `/newbot` → copy the **token**.
2. Talk to **@userinfobot** → copy your **chat ID**.
3. Open your new bot and press **Start** (or it can't message you).
4. Put both in `secrets.h` and upload again.

---

## Adjusting sensors

Everything is in **`config.h`**:
- A sensor works backwards (e.g. says FIRE when there is none) → flip `HIGH`/`LOW` in the `_ACTIVE` lines.
- Gas, laser, garage IR, distance and safe sensitivity → change the numbers in *Thresholds*. Watch the values on the website or Serial Monitor to choose them.
- RFID: tap your card, copy the UID from the Serial Monitor into `AUTHORIZED_CARDS`.
- Keep the safe still when powering on (the accelerometer saves its rest position, and again every time you arm).
- The MQ-2 needs about 1 minute to warm up; gas is ignored until then.

## Important
- **Never upload `secrets.h` or `cam_secrets.h`** — they have your passwords. `.gitignore` already blocks them.
- Analog sensors use only ADC1 pins (32–39), because **ADC2 pins stop working when WiFi is on**.
- RC522 is **3.3 V only**. HC-SR04 ECHO and MQ-2 AO need a **voltage divider** (5 V → 3.3 V).
- The ESP32-CAM needs a strong 5 V supply (2 A+), or it keeps restarting.
- Website and video work on the **same WiFi** only. Telegram works from anywhere.
