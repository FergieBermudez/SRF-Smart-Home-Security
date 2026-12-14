![SRF Smart Home Security](docs/banner.svg)

# SRF Smart Home Security - Team 22

CDA4630 Embedded System Design 1, Fall 2026
Fergie Bermudez Goumachvili, Samuel Mendez, Roberto J Mendiburt

A model house with three sensor boards (Room 1, Room 2, Outside) that send their readings wirelessly to a main board using ESP-NOW. The main board runs the alarm, siren, LEDs, servo door lock, fan and OLED, and serves a web dashboard. An ESP32-CAM at the front door makes its own WiFi network, streams video and takes alert photos. No router or internet is needed.

## Files

```text
firmware/
  Room1_Sender/     Room 1 board (final)
  Room2_Sender/     Room 2 board (final)
  Outside_Sender/   Outside board (final)
  Main_Receiver/    Main board + dashboard (final)
  Door_Cam/         ESP32-CAM (final)
  Output_Test/      test for LEDs, siren, servo, fan, OLED
  Room2_Test/, Room2_Receiver/       early tests
  Smart_Home_Security/, ESP32_CAM/   first one-board version (MCP23017 + Telegram)
web/index.html      dashboard design from the first version
docs/               system map and wiring notes
```

## Boards

| Board | What it does | Sketch |
|---|---|---|
| Room 1 | motion (Sharp IR), flame, gas (MQ-2), temperature, panic button; sends every 200 ms | Room1_Sender |
| Room 2 | sound, water, safe tilt (ADXL335); sends every 200 ms | Room2_Sender |
| Outside | RFID, keypad, porch ultrasonic, driveway IR, doormat, door switch; sends status and events | Outside_Sender |
| Main | receives all three, runs the alarm and outputs, hosts the dashboard | Main_Receiver |
| Door camera | WiFi access point, live video, alert photos | Door_Cam |

All boards use ESP-NOW broadcast on WiFi channel 1. Each message starts with a tag (SRF1, SRF2, SRF3) so the main board knows where it came from.

## Alarm rules

| Trigger | Disarmed | Armed | Notes |
|---|---|---|---|
| Fire | alarm | alarm | flame must last 2 s |
| Gas / smoke | alarm + fan | alarm + fan | MQ-2 warms up for 60 s first |
| Panic button | alarm | alarm | |
| Water leak | alarm | alarm | |
| Door opened without card/code | - | alarm | camera takes a photo |
| Motion inside | - | alarm | |
| Safe moved | - | alarm | |
| Very hot | fan | fan | |

Keypad: code + # or a good card unlocks the door for 10 s. A = arm, B = disarm (after a good card or code), D = doorbell, * = clear.

LEDs on the main board: red = alarm, green = disarmed, yellow = all boards online (blinks if one is missing).

## Pins

Analog sensors only use ADC1 pins (32-39) because ADC2 does not work when WiFi/ESP-NOW is on. The 5 V signals (MQ-2 AO and HC-SR04 ECHO) go through a voltage divider.

Room 1: Sharp IR 32 (5 V), flame DO 39, panic 34, MQ-2 AO 36 (5 V, 10k/20k divider), MCP9700 35, status LED 2.
Use a wall charger for Room 1. The MQ-2 heater draws too much from a laptop USB port.

Room 2: sound DO 13, water 35, ADXL335 X 32, Y 33. Type `c` in the Serial Monitor to recalibrate.

Outside: RFID SS 5, SCK 18, MISO 19, MOSI 23, RST to 3.3 V (3.3 V only). Keypad rows 33, 25, 26, 27, cols 14, 13, 4, 15. HC-SR04 TRIG 17, ECHO 16 (1k/2k divider). Driveway IR 39. Doormat FSR 35. Door switch 32 to GND.

Main: siren 25 (LOW = on), red LED 26, green 14, yellow 2, servo 4 (90 = locked, 0 = open), fan 15 (2N2222, 1k base), OLED SDA 21, SCL 22.
Serial Monitor commands: b beep, a arm, d disarm, u unlock, f fan.

Door camera: AI Thinker ESP32-CAM on the ESP32-CAM-MB board, 5 V and GND only.

## Setup

1. Arduino IDE: add `https://espressif.github.io/arduino-esp32/package_esp32_index.json` in Preferences and install esp32 by Espressif (3.x).
2. Libraries: Adafruit SSD1306, Adafruit GFX, ESP32Servo, MFRC522, Keypad (Mark Stanley).
3. Board: NodeMCU-32S for the four ESP32 sketches, AI Thinker ESP32-CAM for Door_Cam. Hold BOOT (IO0 on the camera) if the upload is stuck on "Connecting...".
4. Set your keypad code, card UIDs and WiFi password in the sketches (they are placeholders here).
5. Power on the camera first, then Room 1, Room 2, Outside, then the main board. Wait 2 minutes before testing gas.

Dashboard: join the WiFi "SRF-Door-Cam" and open http://192.168.4.10. Camera only: http://192.168.4.1, video: http://192.168.4.1:81/stream.

## Troubleshooting

| Problem | Fix |
|---|---|
| Random beeps, last alarm FIRE | turn the flame sensor knob until its LED is off, press EN on Room 1 |
| Gas always 0 or board restarting | use a wall charger for Room 1, check the MQ-2 wires |
| Ultrasonic shows -1 | TRIG and ECHO are swapped |
| Doormat always 0 | FSR is not getting 3.3 V |
| A room shows offline | no power, or a different WiFi channel (all must be channel 1) |
| Dashboard does not load | phone must be on SRF-Door-Cam; press EN on the main board after the camera is on |
| Camera probe failed | reseat the ribbon cable and close the latch |
