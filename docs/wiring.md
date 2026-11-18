# Wiring – SRF Smart Home Security

These pins match `firmware/Smart_Home_Security/config.h` and wiring picture 4 (outputs). If you wire something differently, change `config.h` so they match.

**Colors:** red = + power, blue/black = GND. All sensors share GND with the ESP32.

## Breadboard 1 – Room 1 (ESP32 + MCP23017 + outputs)

| Part | Part pin | Goes to | Power |
|---|---|---|---|
| MCP23017 | SDA / SCL | ESP32 **21 / 22** | 3.3 V, A0-A1-A2 → GND, RESET → 3.3 V |
| OLED SSD1306 | SDA / SCL | ESP32 **21 / 22** (same bus) | 3.3 V |
| PIR HC-SR501 | OUT | MCP **GPA0** | 5 V (its output is 3.3 V) |
| Flame KY-026 | DO | MCP **GPA1** | 3.3 V |
| Touch TTP223 (panic) | I/O | MCP **GPA5** | 3.3 V |
| MCP9700 temperature | Vout | ESP32 **36 (VP)** | 3.3 V |
| MQ-2 gas | AO | divider → ESP32 **39 (VN)** | 5 V (AO: 10k + 20k divider) |
| Siren – buzzer module (low-level trigger) | I/O | ESP32 **25** | 3.3 V · **LOW = sound, HIGH = silent** |
| Servo SG90 (lock) | signal (orange) | ESP32 **4** | 5 V |
| Fan – 2N2222 (flat side facing you: E B C) | B through **1k** | ESP32 **15** | E → GND · C → motor (−) · motor (+) → 5 V · diode across motor, stripe on 5 V side |
| LED red (+330 Ω) | + | ESP32 **26** | |
| LED green (+330 Ω) | + | ESP32 **14** | |
| LED yellow (+330 Ω) | + | ESP32 **2** | |
| 3.3 V regulator LD1117 | GND · OUT · IN | 3.3 V strip from OUT, IN from 5 V | 10 µF on OUT, 0.1 µF + 100 µF on the strips |

## Breadboard 2 – Room 2

| Part | Part pin | Goes to | Power |
|---|---|---|---|
| Sound KY-038 | DO | MCP **GPA2** | 3.3 V |
| Water FC-37 | DO | MCP **GPA3** | 3.3 V |
| ADXL335 (safe) | X / Y | ESP32 **32 / 33** | 3.3 V (Z not used) |

## Breadboard 3 – Outside

| Part | Part pin | Goes to | Power |
|---|---|---|---|
| Reed switch (door) | one wire / other wire | MCP **GPA4** / GND | (internal pull-up) |
| FSR402 mat | one leg / other leg | 3.3 V / MCP **GPA6** + **10k to GND** | |
| Laser KY-008 | S | 3.3 V (always on) | GND |
| Photocell GL5516 | one leg / other leg | 3.3 V / ESP32 **34** + **10k to GND** | |
| Sharp IR GP2Y0A21 | Vo | ESP32 **35** | 5 V (output is < 3.3 V) |
| Ultrasonic HC-SR04 | TRIG / ECHO | ESP32 **27** / divider → **13** | 5 V (ECHO: 1k + 2k divider) |
| RFID RC522 | SDA(SS) / SCK / MOSI / MISO / RST | ESP32 **5 / 18 / 23 / 19 / 16** | **3.3 V ONLY** |
| Keypad 4x4 | rows R1-R4 | MCP **GPB0-GPB3** | |
| Keypad 4x4 | cols C1-C4 | MCP **GPB4-GPB7** | |

## ESP32-CAM

Only power: **5V** and **GND** (from the 5 V rail, with a 1000 µF capacitor across it). It talks over WiFi – no signal wires.

## Why these analog pins?
With WiFi on, the ESP32 **cannot read analog on ADC2 pins** (0, 2, 4, 12-15, 25-27). All analog sensors are on ADC1: **32, 33, 34, 35, 36, 39**. The door mat (FSR) is read as on/off through the MCP so we have enough ADC1 pins.
