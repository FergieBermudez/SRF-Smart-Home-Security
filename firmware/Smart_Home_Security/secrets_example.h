// =====================================================================
//  secrets_example.h  - TEMPLATE, safe to upload to GitHub
//
//  1. Make a copy of this file in the same folder and name it  secrets.h
//  2. Put your real WiFi, password and Telegram info in secrets.h
//  3. secrets.h is in .gitignore, so it never goes to GitHub.
// =====================================================================
#pragma once

#define WIFI_SSID          "YOUR_WIFI_NAME"
#define WIFI_PASSWORD      "YOUR_WIFI_PASSWORD"

// Code to arm/disarm (keypad: type it and press #, website: type it in the box)
#define ALARM_CODE         "1234"

// Telegram alerts (leave as is to turn Telegram OFF)
//  - Token: talk to @BotFather -> /newbot
//  - Chat ID: talk to @userinfobot
#define TELEGRAM_BOT_TOKEN "YOUR_BOT_TOKEN"
#define TELEGRAM_CHAT_ID   "YOUR_CHAT_ID"

// IP of the ESP32-CAM (same as in ESP32_CAM/cam_secrets.h)
#define CAMERA_IP          "192.168.1.60"

// If the house WiFi is not found, the ESP32 makes its own WiFi network
// so you can still open the website (camera and Telegram won't work then).
#define FALLBACK_AP_SSID   "SRF-Security"
#define FALLBACK_AP_PASS   "CHANGE_ME_PASSWORD"     // at least 8 characters
