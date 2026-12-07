<p align="center">
  <img src="docs/banner.svg" alt="SRF Smart Home Security" width="100%">
</p>

<p align="center">
  <img src="https://img.shields.io/badge/ESP32-x4%20NodeMCU--32S-22d3ee?style=for-the-badge&logo=espressif&logoColor=white" alt="4 x ESP32">
  <img src="https://img.shields.io/badge/ESP32--CAM-AI%20Thinker-f43f5e?style=for-the-badge&logo=espressif&logoColor=white" alt="ESP32-CAM">
  <img src="https://img.shields.io/badge/ESP--NOW-wireless-a78bfa?style=for-the-badge" alt="ESP-NOW">
  <img src="https://img.shields.io/badge/Arduino-IDE%202-00979D?style=for-the-badge&logo=arduino&logoColor=white" alt="Arduino IDE">
  <img src="https://img.shields.io/badge/App-iPhone%20%C2%B7%20iPad%20%C2%B7%20laptop-facc15?style=for-the-badge&logo=safari&logoColor=black" alt="App">
</p>

<p align="center">
  <b>A model house that protects itself.</b><br>
  Three sensor boards talk wirelessly to one main board, a camera watches the front door,<br>
  and everything shows up live on your phone. No router, no internet, no app store.
</p>

<p align="center">
  <a href="#-how-it-works">How it works</a> ·
  <a href="#-the-app">The app</a> ·
  <a href="#-alarm-rules">Alarm rules</a> ·
  <a href="#-boards-and-pins">Boards &amp; pins</a> ·
  <a href="#-setup">Setup</a> ·
  <a href="#-troubleshooting">Troubleshooting</a>
</p>

---

## ✨ What it does

<table>
<tr>
<td width="50%" valign="top">

### 🛡️ Security
- **Arm / disarm** with the keypad, an RFID card or the app
- **Door lock** opens for 10 s with a good card or code
- **Intruder alarm** when armed: door opened without a card, motion inside, safe moved
- **Camera photo** on a wrong card, wrong code, doorbell or forced door

</td>
<td width="50%" valign="top">

### 🔥 Safety (always on)
- **Fire** from the flame sensor
- **Gas / smoke** from the MQ-2, which learns your normal air by itself
- **Water leak** in the bathroom
- **Panic button**: one press sounds the siren
- **Fan** turns on by itself for gas or heat

</td>
</tr>
</table>

---

## 🧠 How it works

<p align="center">
  <img src="docs/system.svg" alt="System map: Room 1, Room 2 and Outside send to the Main board with ESP-NOW; the camera makes the WiFi for the app" width="100%">
</p>

| Board | Job | Sketch |
|---|---|---|
| 🟧 **Room 1** | Motion, fire, gas, temperature, panic → sends every 200 ms | [`firmware/Room1_Sender`](firmware/Room1_Sender) |
| 🟪 **Room 2** | Sound, water, safe tilt → sends every 200 ms | [`firmware/Room2_Sender`](firmware/Room2_Sender) |
| 🟩 **Outside** | Card reader, keypad, porch, driveway, doormat, door → sends + events | [`firmware/Outside_Sender`](firmware/Outside_Sender) |
| 🟦 **Main board** | Receives all three, decides the alarm, runs siren / LEDs / lock / fan / OLED, hosts the app | [`firmware/Main_Receiver`](firmware/Main_Receiver) |
| 🟥 **Door camera** | Makes the WiFi, streams video, takes alert photos | [`firmware/Door_Cam`](firmware/Door_Cam) |

All boards talk with **ESP-NOW broadcast on WiFi channel 1**. Each message starts with a tag (`SRF1`, `SRF2`, `SRF3`) so the main board knows which room it came from and ignores anything else.

---

## 📱 The app

The main board runs the app itself, so there's **nothing to install**. It works on **iPhone, iPad, Android and laptops**, in any web browser.

<table>
<tr>
<td width="45%" valign="top">

**Open it**
1. Power on the **camera** and the **main board**.
2. Go to **Settings → Wi-Fi** and join **`SRF-Door-Cam`**. The password is `srf12345`.<br><sub>iPhone/iPad says "No Internet Connection"? That's normal, stay connected.</sub>
3. Open Safari or Chrome and go to **`http://192.168.4.10`**.
4. Optional: tap **Share → Add to Home Screen** and it opens like a real app.

</td>
<td width="55%" valign="top">

**What you see**
- 🟢 **Status banner**: Disarmed / ARMED / flashing red **ALARM: reason**
- 🎛️ **Buttons**: Arm · Disarm · Unlock door 10 s · Fan on/off
- 📹 **Live camera** plus the **last alert photo**
- 🏠 **Room 1, Room 2, Outside** cards with every sensor, live
- 📢 **Outputs**: siren and fan, plus the **last event**

</td>
</tr>
</table>

| Address | What it is |
|---|---|
| `http://192.168.4.10` | **The full app** (main board) |
| `http://192.168.4.1` | Camera page: video + last alert photo |
| `http://192.168.4.1:81/stream` | Video only |

---

## 🚨 Alarm rules

| Trigger | Disarmed | Armed | Notes |
|---|:---:|:---:|---|
| 🔥 Fire | 🔔 | 🔔 | Flame must last **2 s** (ignores flickers) |
| 💨 Gas / smoke | 🔔 + 🌀 | 🔔 + 🌀 | MQ-2 warms up for 60 s first; fan clears the air |
| 🆘 Panic button | 🔔 | 🔔 | |
| 💧 Water leak | 🔔 | 🔔 | |
| 🚪 Door opened without card/code | – | 🔔 | Camera takes a photo |
| 🚶 Motion inside | – | 🔔 | |
| 🔐 Safe moved | – | 🔔 | |
| 🌡️ Very hot | 🌀 | 🌀 | Fan only |

```mermaid
stateDiagram-v2
  direction LR
  [*] --> DISARMED
  DISARMED --> ARMED: keypad A / app Arm
  ARMED --> DISARMED: good card or code, then B / app Disarm
  ARMED --> ALARM: door forced, motion, safe moved
  DISARMED --> ALARM: fire, gas, water, panic
  ALARM --> DISARMED: problem gone + disarm
```

**Keypad:** type the code + `#` or tap a card to unlock · `A` arm · `B` disarm · `D` doorbell · `*` clear

**LEDs on the main board:** 🔴 alarm · 🟢 disarmed · 🟡 all boards online (blinks if one is missing)

---

## 🔌 Boards and pins

> Analog sensors only use **ADC1 pins (32–39)**, because ADC2 stops working when WiFi/ESP-NOW is on.
> 5 V signals (**MQ-2 AO**, **HC-SR04 ECHO**) go through a **voltage divider** before the ESP32.

<details>
<summary><b>🟧 Room 1</b> · living room + kitchen</summary>

| Sensor | Pin | Power | Notes |
|---|---|---|---|
| Sharp IR distance (motion) | GPIO 32 | 5 V | motion = something closer than 40 cm |
| Flame sensor DO | GPIO 39 (VN) | 3.3 V | turn the knob until its LED is off with no flame |
| Panic button | GPIO 34 | 3.3 V | |
| MQ-2 gas AO | GPIO 36 (VP) | **5 V** | through 10 kΩ / 20 kΩ divider |
| MCP9700 temperature | GPIO 35 | 3.3 V | |
| Status LED | GPIO 2 | – | blinks when sending |

⚡ Use a **wall phone charger**, not laptop USB. The MQ-2 heater pulls too much current and the board resets.
</details>

<details>
<summary><b>🟪 Room 2</b> · bedroom + bathroom</summary>

| Sensor | Pin | Power |
|---|---|---|
| Sound sensor DO | GPIO 13 | 3.3 V |
| Water sensor S | GPIO 35 | 3.3 V |
| ADXL335 X | GPIO 32 | 3.3 V |
| ADXL335 Y | GPIO 33 | 3.3 V |

Type `c` in the Serial Monitor to recalibrate (keep the safe still and the room quiet).
</details>

<details>
<summary><b>🟩 Outside</b> · front door + driveway</summary>

| Part | Pins | Power |
|---|---|---|
| RFID RC522 | SS 5 · SCK 18 · MISO 19 · MOSI 23 · RST → 3.3 V | **3.3 V only** |
| Keypad 4x4 | rows 33, 25, 26, 27 · cols 14, 13, 4, 15 | – |
| HC-SR04 porch | TRIG 17 · ECHO 16 (1 kΩ / 2 kΩ divider) | 5 V |
| Driveway IR | GPIO 39 | 5 V |
| Doormat FSR | GPIO 35 | 3.3 V |
| Door switch | GPIO 32 (to GND, internal pull-up) | – |

Add your own cards: tap the card, copy the UID from the Serial Monitor into `CARDS[]`.
</details>

<details>
<summary><b>🟦 Main board</b> · outputs</summary>

| Output | Pin |
|---|---|
| 📢 Siren (LOW = on) | GPIO 25 |
| 🔴 Red LED | GPIO 26 |
| 🟢 Green LED | GPIO 14 |
| 🟡 Yellow LED | GPIO 2 |
| 🔒 SG90 servo lock (90° locked · 0° open) | GPIO 4 |
| 🌀 Fan (2N2222, 1 kΩ base) | GPIO 15 |
| 🖥️ OLED SSD1306 | SDA 21 · SCL 22 · addr 0x3C |

Serial Monitor commands: `b` beep on/off · `a` arm · `d` disarm · `u` unlock · `f` fan
</details>

<details>
<summary><b>🟥 Door camera</b> · ESP32-CAM</summary>

- Board: **AI Thinker ESP32-CAM** on the **ESP32-CAM-MB** USB board
- 5 V and GND only, no signal wires
- Ribbon cable fully in and the black latch pressed down, or you get `Camera probe failed`
</details>

---

## 🚀 Setup

<details>
<summary><b>1 · Arduino IDE (one time)</b></summary>

1. **File → Preferences → Additional boards manager URLs:**
   `https://espressif.github.io/arduino-esp32/package_esp32_index.json`
2. **Boards Manager →** install **esp32** by Espressif (3.x works).
3. **Library Manager →** install:
   **Adafruit SSD1306** · **Adafruit GFX** · **ESP32Servo** · **MFRC522** · **Keypad** (Mark Stanley)
</details>

<details>
<summary><b>2 · Upload each board</b></summary>

| Sketch | Board in Arduino IDE |
|---|---|
| `Room1_Sender` · `Room2_Sender` · `Outside_Sender` · `Main_Receiver` | **NodeMCU-32S** |
| `Door_Cam` | **AI Thinker ESP32-CAM** |

- Before uploading, open the **Serial Monitor (115200)** and check which board is on that COM port.
- Stuck on `Connecting.....`? Hold **BOOT** (or **IO0** on the camera board) until it says `Writing`.
</details>

<details>
<summary><b>3 · Turn it on</b></summary>

1. Plug in the **camera** first (it makes the WiFi).
2. Then **Room 1**, **Room 2**, **Outside**.
3. Then the **main board**. The yellow LED stays on when all three rooms are online.
4. Wait **2 minutes** before testing gas (MQ-2 warm-up).

To turn everything off, unplug the main board first, then the rest. The code stays saved on every board.
</details>

---

## 🛠️ Troubleshooting

| Problem | Fix |
|---|---|
| Siren beeps at random, `last alarm: FIRE` | Turn the flame sensor knob left until its LED is off, then press **EN** on Room 1 |
| Gas always `0` or the board keeps restarting | Room 1 on a **wall charger**; check the MQ-2 wires are pushed in |
| Ultrasonic shows `-1` | TRIG and ECHO are swapped |
| Doormat always `0` | FSR isn't getting 3.3 V |
| `[ROOM x] offline` | That board has no power, or a different WiFi channel. All must be **channel 1** |
| App won't load | Phone must be on **SRF-Door-Cam**; press **EN** on the main board after the camera is on |
| Camera `probe failed` | Reseat the ribbon cable and press the latch down |
| `Wrong boot mode` on upload | Hold **BOOT / IO0** during `Connecting...` |

---

## 📁 Files

```text
firmware/
  Room1_Sender/     Room 1 board        ← final
  Room2_Sender/     Room 2 board        ← final
  Outside_Sender/   Outside board       ← final
  Main_Receiver/    Main board + app    ← final
  Door_Cam/         ESP32-CAM           ← final
  Output_Test/      quick test: LEDs, siren, servo, fan, OLED
  Room2_Test/ Room2_Receiver/           early tests
  Smart_Home_Security/ ESP32_CAM/       first one-board version (MCP23017 + Telegram)
web/index.html      dashboard design from the first version (open with ?demo)
docs/               banner, system map, wiring notes
```

---

<p align="center">
  <img src="https://img.shields.io/badge/Team%2022-SRF-0b1020?style=flat-square&labelColor=22d3ee" alt="Team 22">
  <br><sub>CDA4630 Embedded System Design</sub>
</p>
