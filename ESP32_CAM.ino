#include "esp_camera.h"
#include <WiFi.h>
#include <PubSubClient.h>

/* ===== WiFi & MQTT ===== */
const char* WIFI_SSID = "PTIT.HCM_SV";
const char* WIFI_PASSWORD = "";
const char* MQTT_HOST = "10.251.10.119";
const int   MQTT_PORT = 1883;
const char* TOPIC_IMAGE   = "cam/image";
const char* TOPIC_CAM_CMD = "cam/cmd";

WiFiClient espClient;
PubSubClient client(espClient);

/* ===== AI Thinker pins ===== */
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

/* ===== Stream control ===== */
volatile bool capture_enabled = false;
unsigned long lastShotMs = 0;
const unsigned long SHOT_INTERVAL_MS = 190;  // ~8–10 fps tùy mạng/máy

/* ===== Helpers ===== */
void ensureWiFi(){
  if (WiFi.status()==WL_CONNECTED) return;
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("WiFi connecting");
  while (WiFi.status()!=WL_CONNECTED){ delay(250); Serial.print("."); }
  Serial.printf("\nWiFi OK: %s\n", WiFi.localIP().toString().c_str());
}

bool initCamera(){
  camera_config_t config = {};
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer   = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;   config.pin_pclk  = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM; config.pin_href  = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM; config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;   config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 20000000;
  config.pixel_format = PIXFORMAT_JPEG;

  // Giữ QVGA/quality=14 như trước để YOLO bên Python ổn định
  config.frame_size   = FRAMESIZE_QVGA;  // 320x240
  config.jpeg_quality = 14;
  config.fb_count     = 2;
  #ifdef CAMERA_GRAB_LATEST
  config.grab_mode    = CAMERA_GRAB_LATEST;
  #endif
  return (esp_camera_init(&config) == ESP_OK);
}

bool publishJpeg(const uint8_t* data, size_t len){
  if (!client.connected()) return false;
  if (!client.beginPublish(TOPIC_IMAGE, len, false)) return false;
  const size_t CHUNK = 1024;
  size_t sent = 0;
  while (sent < len){
    size_t n = (len - sent > CHUNK) ? CHUNK : (len - sent);
    client.write(data + sent, n);
    sent += n;
    client.loop(); // giữ kết nối mượt
    yield();
  }
  return client.endPublish();
}

bool shootOnce(){
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb){ Serial.println("fb_get fail"); return false; }
  bool ok = publishJpeg(fb->buf, fb->len);
  if (ok) Serial.printf("PUB cam/image len=%u\n", fb->len);
  else    Serial.printf("publish fail len=%u\n", fb->len);
  esp_camera_fb_return(fb);
  return ok;
}

/* ===== MQTT ===== */
void onCmd(char* topic, byte* payload, unsigned int len){
  if (String(topic) != TOPIC_CAM_CMD) return;
  String s; s.reserve(len);
  for (unsigned i=0;i<len;i++) s += (char)payload[i];
  s.trim(); s.toLowerCase();

  if (s == "start"){
    capture_enabled = true;
    Serial.println("[CAM] START streaming");
  } else if (s == "stop"){
    capture_enabled = false;
    Serial.println("[CAM] STOP streaming");
  }
}

void reconnect(){
  while(!client.connected()){
    Serial.print("MQTT connecting...");
    if(client.connect("esp32-cam")){
      Serial.println("OK");
      client.subscribe(TOPIC_CAM_CMD, 0);
    } else {
      Serial.printf("rc=%d retry\n", client.state());
      delay(500);
    }
  }
}

/* ===== setup/loop ===== */
void setup(){
  Serial.begin(115200); delay(200);
  if (!initCamera()){
    while(true){ Serial.println("Cam init fail"); delay(1500); }
  }
  ensureWiFi();

  client.setServer(MQTT_HOST, MQTT_PORT);
  client.setCallback(onCmd);
  client.setKeepAlive(60);
  client.setSocketTimeout(30);
  client.setBufferSize(16384);  // nới buffer để stream ổn định
  reconnect();

  // mặc định dừng
  capture_enabled = false;
}

void loop(){
  if (WiFi.status()!=WL_CONNECTED) ensureWiFi();
  if (!client.connected()) reconnect();
  client.loop();

  if (!capture_enabled) { delay(5); return; }

  unsigned long now = millis();
  if (now - lastShotMs >= SHOT_INTERVAL_MS){
    lastShotMs = now;
    shootOnce();
  }
}
