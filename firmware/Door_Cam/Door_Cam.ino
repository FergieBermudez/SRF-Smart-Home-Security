// =====================================================================
//  SRF Smart Home Security - DOOR CAM  (ESP32-CAM at the front door)
//  1. Makes its own WiFi "SRF-Door-Cam" (password CHANGE_ME_PASSWORD) with live video:
//        http://192.168.4.1/          page with the video
//        http://192.168.4.1:81/stream video only (port 81)
//        http://192.168.4.1/capture   one photo
//        http://192.168.4.1/last      last ALERT photo (also shown on the page)
//  2. Listens to the OUTSIDE SENDER (ESP32 #3) with ESP-NOW. Wrong card,
//     wrong code, doormat, doorbell or door opened without access ->
//     takes a photo (and sends it to Telegram if HOME WiFi is set).
//
//  Board: AI Thinker ESP32-CAM     No extra libraries needed
//  Wiring: 5V and GND only (no signal wires). To upload use an ESP32-CAM-MB
//          or an FTDI (5V, GND, TX->U0R, RX->U0T, IO0->GND while uploading)
// =====================================================================
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include "esp_camera.h"
#include "esp_http_server.h"
#include "soc/soc.h"
#include "soc/rtc_cntl_reg.h"

#define WIFI_CHANNEL    1      // must be the same on all ESP32s
const char* CAM_AP_NAME = "SRF-Door-Cam";
const char* CAM_AP_PASS = "CHANGE_ME_PASSWORD";

// Optional: home WiFi + Telegram. Leave "" to skip.
// NOTE: if you use home WiFi, the CAM moves to the router's channel. Then set
// WIFI_CHANNEL on ALL the boards to the channel it prints.
const char* HOME_SSID = "";
const char* HOME_PASS = "";
const char* BOT_TOKEN = "";
const char* CHAT_ID   = "";

const bool USE_FLASH = false;  // true = white LED on for photos

// ---------- AI Thinker camera pins (do not change) ----------
#define PWDN_GPIO_NUM     32
#define RESET_GPIO_NUM    -1
#define XCLK_GPIO_NUM      0
#define SIOD_GPIO_NUM     26
#define SIOC_GPIO_NUM     27
#define Y9_GPIO_NUM       35
#define Y8_GPIO_NUM       34
#define Y7_GPIO_NUM       39
#define Y6_GPIO_NUM       36
#define Y5_GPIO_NUM       21
#define Y4_GPIO_NUM       19
#define Y3_GPIO_NUM       18
#define Y2_GPIO_NUM        5
#define VSYNC_GPIO_NUM    25
#define HREF_GPIO_NUM     23
#define PCLK_GPIO_NUM     22
#define FLASH_LED_PIN      4

// ----- Same message as Outside_Sender -----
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

bool homeWifi = false;
volatile bool photoRequested = false;
String photoCaption = "";
unsigned long lastPhotoMs = 0;
const unsigned long PHOTO_COOLDOWN_MS = 8000;    // max 1 alert photo every 8 s

httpd_handle_t server = NULL;
httpd_handle_t streamServer = NULL;   // video on port 81 so the page still works

// Last alert photo, kept in memory so the web page can show it
uint8_t* lastJpg = nullptr;
size_t lastJpgLen = 0;
String lastCaption = "No alerts yet";
unsigned long lastAlertMs = 0;

void storeLastPhoto(const String& caption) {
  if (USE_FLASH) { digitalWrite(FLASH_LED_PIN, HIGH); delay(150); }
  camera_fb_t* fb = esp_camera_fb_get();          // throw away one old frame
  if (fb) esp_camera_fb_return(fb);
  fb = esp_camera_fb_get();
  if (USE_FLASH) digitalWrite(FLASH_LED_PIN, LOW);
  if (!fb) { Serial.println("Camera capture failed"); return; }
  uint8_t* buf = psramFound() ? (uint8_t*)ps_malloc(fb->len) : (uint8_t*)malloc(fb->len);
  if (buf) {
    memcpy(buf, fb->buf, fb->len);
    uint8_t* old = lastJpg;
    lastJpg = buf; lastJpgLen = fb->len;
    if (old) free(old);
    lastCaption = caption;
    lastAlertMs = millis();
    Serial.printf("Alert photo saved (%u bytes): %s\n", (unsigned)fb->len, caption.c_str());
  }
  esp_camera_fb_return(fb);
}

// ---------------------------------------------------------
// ESP-NOW receive (from ESP32 #3)
// ---------------------------------------------------------
void handleOutside(const uint8_t* data, int len) {
  if (len != sizeof(OutsideMsg)) return;
  OutsideMsg m;
  memcpy(&m, data, sizeof(m));
  if (m.magic != OUTSIDE_MAGIC) return;

  static uint32_t lastEventCount = 0;
  static uint8_t lastDoor = 0, lastMat = 0;
  const char* why = nullptr;
  if (m.eventCount != lastEventCount) {
    lastEventCount = m.eventCount;
    if (m.event == EV_CARD_BAD) why = "Unknown card at the front door";
    if (m.event == EV_CODE_BAD) why = "Wrong code at the front door";
    if (m.event == EV_DOORBELL) why = "Doorbell";
  }
  if (m.door && !lastDoor && !m.access) why = "Front door opened without card/code";
  if (m.mat && !lastMat) why = "Someone on the doormat";
  lastDoor = m.door; lastMat = m.mat;

  if (why && !photoRequested) { photoCaption = why; photoRequested = true; }
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
void onEspNowRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  handleOutside(data, len);
}
#else
void onEspNowRecv(const uint8_t* mac, const uint8_t* data, int len) {
  handleOutside(data, len);
}
#endif

// ---------------------------------------------------------
// Telegram photo upload
// ---------------------------------------------------------
bool sendPhotoTelegram(const String& caption) {
  if (!homeWifi || strlen(BOT_TOKEN) == 0) { Serial.println("(Telegram not set up - photo only shown on /capture)"); return false; }
  if (USE_FLASH) { digitalWrite(FLASH_LED_PIN, HIGH); delay(150); }

  // Throw away one old frame so the photo is fresh
  camera_fb_t* fb = esp_camera_fb_get();
  if (fb) esp_camera_fb_return(fb);
  fb = esp_camera_fb_get();

  if (USE_FLASH) digitalWrite(FLASH_LED_PIN, LOW);
  if (!fb) { Serial.println("Camera capture failed"); return false; }

  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(15);
  bool ok = false;

  if (client.connect("api.telegram.org", 443)) {
    String boundary = "----Team22Cam";
    String head = "--" + boundary + "\r\n"
                  "Content-Disposition: form-data; name=\"chat_id\"\r\n\r\n" + String(CHAT_ID) + "\r\n"
                  "--" + boundary + "\r\n"
                  "Content-Disposition: form-data; name=\"caption\"\r\n\r\n" + caption + "\r\n"
                  "--" + boundary + "\r\n"
                  "Content-Disposition: form-data; name=\"photo\"; filename=\"door.jpg\"\r\n"
                  "Content-Type: image/jpeg\r\n\r\n";
    String tail = "\r\n--" + boundary + "--\r\n";
    size_t total = head.length() + fb->len + tail.length();

    client.print(String("POST /bot") + BOT_TOKEN + "/sendPhoto HTTP/1.1\r\n");
    client.print("Host: api.telegram.org\r\n");
    client.print("Content-Type: multipart/form-data; boundary=" + boundary + "\r\n");
    client.print("Content-Length: " + String(total) + "\r\n");
    client.print("Connection: close\r\n\r\n");
    client.print(head);

    // Send the JPG in chunks
    size_t sent = 0;
    while (sent < fb->len) {
      size_t n = min((size_t)1024, fb->len - sent);
      client.write(fb->buf + sent, n);
      sent += n;
    }
    client.print(tail);

    // Read the reply
    unsigned long t0 = millis();
    String reply = "";
    while (client.connected() && millis() - t0 < 10000) {
      while (client.available()) reply += (char)client.read();
      if (reply.indexOf("\"ok\"") >= 0) break;
      delay(10);
    }
    ok = reply.indexOf("\"ok\":true") >= 0;
    client.stop();
  } else {
    Serial.println("Could not reach Telegram");
  }

  esp_camera_fb_return(fb);
  Serial.println(ok ? "Telegram photo sent" : "Telegram photo FAILED");
  return ok;
}

// ---------------------------------------------------------
// Web server
// ---------------------------------------------------------
static esp_err_t indexHandler(httpd_req_t* req) {
  String ago = lastAlertMs ? String((millis() - lastAlertMs) / 1000) + " s ago" : "";
  String html =
    "<!doctype html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>Front door camera</title>"
    "<style>body{font-family:sans-serif;background:#111;color:#eee;text-align:center;margin:0;padding:12px}"
    "img{width:100%;max-width:640px;border-radius:8px}a{color:#4af;margin:0 8px}"
    ".alert{color:#ff6b6b;font-weight:bold}</style></head>"
    "<body><h2>Front door camera (live)</h2><img id='live'>"
    "<script>document.getElementById('live').src='http://'+location.hostname+':81/stream';</script>"
    "<h3>Last alert</h3><p class='alert'>" + lastCaption + " " + ago + "</p>";
  if (lastJpg) html += "<img src='/last?t=" + String(lastAlertMs) + "'>";
  html += "<p><a href='/'>Refresh</a><a href='/capture'>Take photo</a></p></body></html>";
  httpd_resp_set_type(req, "text/html");
  return httpd_resp_send(req, html.c_str(), html.length());
}

static esp_err_t lastHandler(httpd_req_t* req) {
  if (!lastJpg) { httpd_resp_send_404(req); return ESP_FAIL; }
  httpd_resp_set_type(req, "image/jpeg");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  return httpd_resp_send(req, (const char*)lastJpg, lastJpgLen);
}

static esp_err_t captureHandler(httpd_req_t* req) {
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) { httpd_resp_send_500(req); return ESP_FAIL; }
  httpd_resp_set_type(req, "image/jpeg");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  esp_err_t res = httpd_resp_send(req, (const char*)fb->buf, fb->len);
  esp_camera_fb_return(fb);
  return res;
}

static esp_err_t alertHandler(httpd_req_t* req) {
  photoCaption = "Photo requested from the dashboard";
  photoRequested = true;
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  return httpd_resp_send(req, "OK, sending photo to Telegram", HTTPD_RESP_USE_STRLEN);
}

#define PART_BOUNDARY "123456789000000000000987654321"
static const char* STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char* STREAM_BOUNDARY = "\r\n--" PART_BOUNDARY "\r\n";
static const char* STREAM_PART = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

static esp_err_t streamHandler(httpd_req_t* req) {
  char partBuf[64];
  esp_err_t res = httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  while (res == ESP_OK) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) { res = ESP_FAIL; break; }
    size_t hlen = snprintf(partBuf, sizeof(partBuf), STREAM_PART, fb->len);
    res = httpd_resp_send_chunk(req, STREAM_BOUNDARY, strlen(STREAM_BOUNDARY));
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, partBuf, hlen);
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char*)fb->buf, fb->len);
    esp_camera_fb_return(fb);
    delay(30);   // about 15-20 frames per second, leaves time for WiFi
  }
  return res;
}

void startServer() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 80;
  config.max_open_sockets = 5;
  config.max_uri_handlers = 8;
  httpd_uri_t uris[] = {
    {"/",        HTTP_GET, indexHandler,   NULL},
    {"/capture", HTTP_GET, captureHandler, NULL},
    {"/alert",   HTTP_GET, alertHandler,   NULL},
    {"/last",    HTTP_GET, lastHandler,    NULL},
  };
  if (httpd_start(&server, &config) == ESP_OK) {
    for (auto& u : uris) httpd_register_uri_handler(server, &u);
  }
  // The live video blocks its server, so it gets its own one on port 81
  httpd_config_t sconfig = HTTPD_DEFAULT_CONFIG();
  sconfig.server_port = 81;
  sconfig.ctrl_port = 32769;
  httpd_uri_t streamUri = {"/stream", HTTP_GET, streamHandler, NULL};
  if (httpd_start(&streamServer, &sconfig) == ESP_OK) {
    httpd_register_uri_handler(streamServer, &streamUri);
  }
}

// ---------------------------------------------------------
bool initCamera() {
  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer = LEDC_TIMER_0;
  c.pin_d0 = Y2_GPIO_NUM;  c.pin_d1 = Y3_GPIO_NUM;  c.pin_d2 = Y4_GPIO_NUM;  c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM;  c.pin_d5 = Y7_GPIO_NUM;  c.pin_d6 = Y8_GPIO_NUM;  c.pin_d7 = Y9_GPIO_NUM;
  c.pin_xclk = XCLK_GPIO_NUM;
  c.pin_pclk = PCLK_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM;
  c.pin_href = HREF_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM;
  c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_pwdn = PWDN_GPIO_NUM;
  c.pin_reset = RESET_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_JPEG;
  c.grab_mode = CAMERA_GRAB_LATEST;

  if (psramFound()) {
    c.frame_size = FRAMESIZE_VGA;      // 640x480
    c.jpeg_quality = 12;
    c.fb_count = 2;
    c.fb_location = CAMERA_FB_IN_PSRAM;
  } else {
    c.frame_size = FRAMESIZE_QVGA;     // 320x240
    c.jpeg_quality = 15;
    c.fb_count = 1;
    c.fb_location = CAMERA_FB_IN_DRAM;
  }

  esp_err_t err = esp_camera_init(&c);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed: 0x%x (check the ribbon cable)\n", err);
    return false;
  }
  sensor_t* s = esp_camera_sensor_get();
  if (s) {
    s->set_vflip(s, 1);      // flip if the picture is upside down: change 1 to 0
    s->set_hmirror(s, 0);
  }
  return true;
}

void setup() {
  WRITE_PERI_REG(RTC_CNTL_BROWN_OUT_REG, 0);   // stop random resets from weak power
  Serial.begin(115200);
  delay(300);
  Serial.println("\nESP32-CAM - Front door");

  pinMode(FLASH_LED_PIN, OUTPUT);
  digitalWrite(FLASH_LED_PIN, LOW);

  if (!initCamera()) { delay(3000); ESP.restart(); }

  WiFi.mode(WIFI_AP_STA);
  WiFi.setSleep(false);
  WiFi.softAP(CAM_AP_NAME, CAM_AP_PASS, WIFI_CHANNEL);
  Serial.printf("Camera WiFi: %s  (password %s)\n", CAM_AP_NAME, CAM_AP_PASS);
  Serial.println("Open: http://192.168.4.1");

  if (strlen(HOME_SSID) > 0) {
    WiFi.begin(HOME_SSID, HOME_PASS);
    Serial.print("Connecting to home WiFi");
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) { delay(500); Serial.print("."); }
    Serial.println();
    homeWifi = WiFi.status() == WL_CONNECTED;
    if (homeWifi) {
      Serial.print("Home WiFi OK, also open: http://"); Serial.println(WiFi.localIP());
      if (WiFi.channel() != WIFI_CHANNEL)
        Serial.printf("!!! Router is on channel %d: set WIFI_CHANNEL %d on ALL boards\n", WiFi.channel(), WiFi.channel());
    } else {
      Serial.println("Home WiFi failed - only the camera WiFi works");
      WiFi.disconnect();
    }
  }

  if (esp_now_init() == ESP_OK) {
    esp_now_register_recv_cb(onEspNowRecv);
    Serial.println("ESP-NOW ready - waiting for the Outside board");
  } else {
    Serial.println("ESP-NOW init failed");
  }

  startServer();
}

void loop() {
  if (photoRequested) {
    if (millis() - lastPhotoMs > PHOTO_COOLDOWN_MS || lastPhotoMs == 0) {
      Serial.println("Taking photo: " + photoCaption);
      storeLastPhoto(photoCaption);
      sendPhotoTelegram(photoCaption);
      lastPhotoMs = millis();
    } else {
      Serial.println("Photo skipped (cooldown)");
    }
    photoRequested = false;
  }

  delay(20);
}
