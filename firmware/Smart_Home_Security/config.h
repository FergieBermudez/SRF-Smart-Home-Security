// =====================================================================
//  SRF Smart Home Security - config.h
//  All pins and settings in ONE place. Change things here, not in the code.
// =====================================================================
#pragma once
#include <Arduino.h>

// ---------------------------------------------------------------------
//  IMPORTANT ABOUT ANALOG PINS
//  When WiFi is ON, the ESP32 can NOT read analog values on ADC2 pins
//  (GPIO 0, 2, 4, 12, 13, 14, 15, 25, 26, 27).
//  So every analog sensor below uses ADC1 pins only: 32, 33, 34, 35, 36, 39.
// ---------------------------------------------------------------------

// ----- I2C bus (MCP23017 expander + OLED screen) -----
#define PIN_SDA            21
#define PIN_SCL            22
#define MCP_ADDRESS        0x20   // A0, A1, A2 all to GND
#define OLED_ADDRESS       0x3C

// ----- Analog sensors (ADC1 only!) -----
#define PIN_TEMP           36     // MCP9700 temperature      (Room 1)  VP pin
#define PIN_GAS            39     // MQ-2 gas/smoke (divider!) (Room 1)  VN pin
#define PIN_LASER_LDR      34     // GL5516 photocell for laser (Outside)
#define PIN_SHARP_IR       35     // Sharp GP2Y0A21 distance  (Outside/garage)
#define PIN_ACCEL_X        32     // ADXL335 X axis           (Room 2, safe)
#define PIN_ACCEL_Y        33     // ADXL335 Y axis           (Room 2, safe)

// ----- Ultrasonic HC-SR04 (Outside) -----
#define PIN_US_TRIG        27
#define PIN_US_ECHO        13     // use a voltage divider (5V -> 3.3V)!

// ----- RFID RC522 (Outside) - SPI, powered by 3.3V ONLY -----
#define PIN_RFID_SS        5
#define PIN_RFID_RST       16
// SCK = 18, MISO = 19, MOSI = 23 (default ESP32 SPI pins)

// ----- Outputs (wiring picture 4 of 4) -----
#define PIN_SIREN          25     // buzzer module I/O (low-level trigger)
#define SIREN_ACTIVE       LOW    // LOW = sound, HIGH = silent
#define PIN_SERVO          4      // SG90 door lock
#define PIN_FAN            15     // 2N2222 base through 1k (HIGH = fan on)
#define PIN_LED_RED        26     // alarm            (330 ohm)
#define PIN_LED_GREEN      14     // armed / delays   (330 ohm)
#define PIN_LED_YELLOW     2      // WiFi status      (330 ohm)

// ----- MCP23017 port A (pins 0..7) : digital sensors -----
#define MCP_PIR            0      // GPA0  PIR HC-SR501        (Room 1)
#define MCP_FLAME          1      // GPA1  Flame KY-026 DO     (Room 1)
#define MCP_SOUND          2      // GPA2  Sound KY-038 DO     (Room 2)
#define MCP_WATER          3      // GPA3  Water FC-37 DO      (Room 2)
#define MCP_DOOR           4      // GPA4  Magnetic reed switch(Outside/front door)
#define MCP_PANIC          5      // GPA5  Touch TTP223 = panic button (Room 1)
#define MCP_MAT            6      // GPA6  FSR402 mat (with 10k pull-down) (Outside)
//                         7      // GPA7  free

// ----- MCP23017 port B (pins 8..15) : 4x4 keypad -----
#define MCP_KEY_ROW0       8      // GPB0..GPB3 = rows
#define MCP_KEY_COL0       12     // GPB4..GPB7 = columns

// ----- "Active" level of each digital sensor -----
// If a sensor works backwards (says fire when there is none), flip HIGH <-> LOW here.
#define PIR_ACTIVE         HIGH
#define FLAME_ACTIVE       LOW    // KY-026 goes LOW when it sees flame
#define SOUND_ACTIVE       HIGH
#define WATER_ACTIVE       LOW    // FC-37 DO goes LOW when wet
#define DOOR_OPEN_LEVEL    HIGH   // reed to GND + pull-up: open door = HIGH
#define PANIC_ACTIVE       HIGH   // TTP223 = HIGH when touched
#define MAT_ACTIVE         HIGH   // FSR + 10k pull-down = HIGH when stepped on

// ----- Thresholds (tune them by watching the Serial Monitor / website) -----
#define GAS_ALARM_RAW          2000   // 0..4095
#define GAS_WARMUP_MS          60000  // ignore gas for the first minute
#define FAN_ON_TEMP_C          30.0
#define HEAT_ALARM_TEMP_C      50.0
#define LASER_BROKEN_RAW       1500   // below this = beam is blocked (check yours!)
#define SHARP_CLOSE_RAW        1800   // above this = something close to Sharp IR
#define ULTRASONIC_CLOSE_CM    30     // closer than this = someone at the entrance
#define ACCEL_MOVE_RAW         250    // change from rest position = safe moved

// ----- Timing -----
#define EXIT_DELAY_S           15
#define ENTRY_DELAY_S          15
#define ALARM_SIREN_S          60     // siren stops after this (alarm stays until disarm)
#define PANIC_SIREN_S          10
#define MAX_WRONG_CODES        3

// ----- Servo lock angles -----
#define SERVO_LOCKED_DEG       90
#define SERVO_UNLOCKED_DEG     0

// ----- Authorized RFID cards (copy the UID from the Serial Monitor) -----
static const char* AUTHORIZED_CARDS[] = {
  "DE AD BE EF",   // <- replace with your card UID
};
