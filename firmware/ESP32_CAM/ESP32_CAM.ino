// =====================================================================
//  SRF Smart Home Security  -  ESP32-CAM (AI Thinker) front door camera
//  Team 22 - CDA4630 Embedded System Design
//
//  - Connects to the house WiFi with a FIXED IP (so the link never changes)
//  - http://<CAM_IP>/          small page with the video
//  - http://<CAM_IP>/capture   one photo (JPEG)
//  - http://<CAM_IP>:81/stream live video (the main website shows this)
//
//  Upload with the ESP32-CAM-MB board:
//   Board: "AI Thinker ESP32-CAM"   Port: the MB's COM port
//   If it says "Connecting....": hold IO0 on the MB, tap RST, let go of IO0.
//  Settings: cam_secrets.h (copy cam_secrets_example.h -> cam_secrets.h)
// =====================================================================

#include "esp_camera.h"
#include "esp_http_server.h"
#include <WiFi.h>

#if __has_include("cam_secrets.h")
  #include "cam_secrets.h"
#else
  #warning "cam_secrets.h not found - using cam_secrets_example.h. Copy it to cam_secrets.h!"
  #include "cam_secrets_example.h"
#endif

// ----- AI Thinker ESP32-CAM pins (do not change) -----
#define PWDN_GPIO_NUM   32
#define RESET_GPIO_NUM  -1
#define XCLK_GPIO_NUM    0
#define SIOD_GPIO_NUM   26
#define SIOC_GPIO_NUM   27
#define Y9_GPIO_NUM     35
#define Y8_GPIO_NUM     34
#define Y7_GPIO_NUM     39
#define Y6_GPIO_NUM     36
#define Y5_GPIO_NUM     21
#define Y4_GPIO_NUM     19
#define Y3_GPIO_NUM     18
#define Y2_GPIO_NUM      5
#define VSYNC_GPIO_NUM  25
#define HREF_GPIO_NUM   23
#define PCLK_GPIO_NUM   22
#define FLASH_LED_PIN    4

httpd_handle_t webHttpd    = NULL;
httpd_handle_t streamHttpd = NULL;

// ---------------------------------------------------------------------
//  Live video (MJPEG)
// ---------------------------------------------------------------------
#define PART_BOUNDARY "srfframeboundary"
static const char* STREAM_TYPE     = "multipart/x-mixed-replace;boundary=" PART_BOUNDARY;
static const char* STREAM_BOUNDARY = "\r\n--" PART_BOUNDARY "\r\n";
static const char* STREAM_PART     = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

static esp_err_t streamHandler(httpd_req_t* req) {
  esp_err_t res = httpd_resp_set_type(req, STREAM_TYPE);
  if (res != ESP_OK) return res;
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

  char partHeader[64];
  while (true) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (!fb) { Serial.println("Camera frame failed"); res = ESP_FAIL; break; }

    size_t hlen = snprintf(partHeader, sizeof(partHeader), STREAM_PART, fb->len);
    res = httpd_resp_send_chunk(req, STREAM_BOUNDARY, strlen(STREAM_BOUNDARY));
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, partHeader, hlen);
    if (res == ESP_OK) res = httpd_resp_send_chunk(req, (const char*)fb->buf, fb->len);
    esp_camera_fb_return(fb);
    if (res != ESP_OK) break;     // phone closed the page
  }
  return res;
}

// ---------------------------------------------------------------------
//  One photo
// ---------------------------------------------------------------------
static esp_err_t captureHandler(httpd_req_t* req) {
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) { httpd_resp_send_500(req); return ESP_FAIL; }
  httpd_resp_set_type(req, "image/jpeg");
  httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=capture.jpg");
  httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
  esp_err_t res = httpd_resp_send(req, (const char*)fb->buf, fb->len);
  esp_camera_fb_return(fb);
  return res;
}

// ---------------------------------------------------------------------
//  Small page
// ---------------------------------------------------------------------
static const char INDEX_HTML[] = R"HTML(<!DOCTYPE html><html><head>
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>SRF Camera</title>
<style>body{margin:0;background:#0f172a;color:#e2e8f0;font-family:-apple-system,sans-serif;text-align:center}
img{width:100%;max-width:800px;display:block;margin:0 auto}a{color:#60a5fa}</style></head>
<body><h3>SRF Front Door Camera</h3>
<img id="v" alt="loading video...">
<p><a href="/capture">Take photo</a></p>
<script>document.getElementById('v').src='http://'+location.hostname+':81/stream';</script>
</body></html>)HTML";

static esp_err_t indexHandler(httpd_req_t* req) {
  httpd_resp_set_type(req, "text/html");
  return httpd_resp_send(req, INDEX_HTML, strlen(INDEX_HTML));
}

void startServers() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 80;

  httpd_uri_t indexUri   = { .uri = "/",        .method = HTTP_GET, .handler = indexHandler,   .user_ctx = NULL };
  httpd_uri_t captureUri = { .uri = "/capture", .method = HTTP_GET, .handler = captureHandler, .user_ctx = NULL };
  httpd_uri_t streamUri  = { .uri = "/stream",  .method = HTTP_GET, .handler = streamHandler,  .user_ctx = NULL };

  if (httpd_start(&webHttpd, &config) == ESP_OK) {
    httpd_register_uri_handler(webHttpd, &indexUri);
    httpd_register_uri_handler(webHttpd, &captureUri);
  }

  config.server_port = 81;      // video on its own port
  config.ctrl_port  += 1;
  if (httpd_start(&streamHttpd, &config) == ESP_OK) {
    httpd_register_uri_handler(streamHttpd, &streamUri);
  }
}

// ---------------------------------------------------------------------
//  setup / loop
// ---------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  Serial.println("\n===== SRF Front Door Camera =====");
  pinMode(FLASH_LED_PIN, OUTPUT);
  digitalWrite(FLASH_LED_PIN, LOW);   // keep the bright flash LED off

  camera_config_t c = {};
  c.ledc_channel = LEDC_CHANNEL_0;
  c.ledc_timer   = LEDC_TIMER_0;
  c.pin_d0 = Y2_GPIO_NUM;  c.pin_d1 = Y3_GPIO_NUM;  c.pin_d2 = Y4_GPIO_NUM;  c.pin_d3 = Y5_GPIO_NUM;
  c.pin_d4 = Y6_GPIO_NUM;  c.pin_d5 = Y7_GPIO_NUM;  c.pin_d6 = Y8_GPIO_NUM;  c.pin_d7 = Y9_GPIO_NUM;
  c.pin_xclk  = XCLK_GPIO_NUM;
  c.pin_pclk  = PCLK_GPIO_NUM;
  c.pin_vsync = VSYNC_GPIO_NUM;
  c.pin_href  = HREF_GPIO_NUM;
  c.pin_sccb_sda = SIOD_GPIO_NUM;
  c.pin_sccb_scl = SIOC_GPIO_NUM;
  c.pin_pwdn  = PWDN_GPIO_NUM;
  c.pin_reset = RESET_GPIO_NUM;
  c.xclk_freq_hz = 20000000;
  c.pixel_format = PIXFORMAT_JPEG;

  if (psramFound()) {
    c.frame_size   = FRAMESIZE_VGA;     // 640x480
    c.jpeg_quality = 12;                // 10 = better, 20 = smaller
    c.fb_count     = 2;
    c.fb_location  = CAMERA_FB_IN_PSRAM;
    c.grab_mode    = CAMERA_GRAB_LATEST;
  } else {
    c.frame_size   = FRAMESIZE_QVGA;    // 320x240
    c.jpeg_quality = 15;
    c.fb_count     = 1;
    c.fb_location  = CAMERA_FB_IN_DRAM;
    c.grab_mode    = CAMERA_GRAB_WHEN_EMPTY;
  }

  esp_err_t err = esp_camera_init(&c);
  if (err != ESP_OK) {
    Serial.printf("Camera init FAILED (0x%x). Check the orange ribbon cable and the power (5V, 2A).\n", err);
    delay(3000);
    ESP.restart();
  }
  sensor_t* s = esp_camera_sensor_get();
  s->set_vflip(s, CAM_FLIP_VERTICAL);
  s->set_hmirror(s, CAM_MIRROR);

  // WiFi with fixed IP
  IPAddress ip, gw, mask(255, 255, 255, 0);
  ip.fromString(CAM_IP);
  gw.fromString(CAM_GATEWAY);
  WiFi.mode(WIFI_STA);
  WiFi.config(ip, gw, mask, gw);
  WiFi.setSleep(false);               // smoother video
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to WiFi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED) {
    delay(400);
    Serial.print(".");
    if (millis() - start > 20000) { Serial.println("\nWiFi failed, restarting..."); ESP.restart(); }
  }
  Serial.println();

  startServers();
  Serial.println("Camera ready!");
  Serial.println("  Page:   http://" + WiFi.localIP().toString());
  Serial.println("  Video:  http://" + WiFi.localIP().toString() + ":81/stream");
  Serial.println("  Photo:  http://" + WiFi.localIP().toString() + "/capture");
}

void loop() {
  // Reconnect if WiFi drops
  static unsigned long lastCheck = 0;
  if (millis() - lastCheck > 10000) {
    lastCheck = millis();
    if (WiFi.status() != WL_CONNECTED) {
      Serial.println("WiFi lost, reconnecting...");
      WiFi.reconnect();
    }
  }
  delay(100);
}
