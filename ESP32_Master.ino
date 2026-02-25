#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <SoftwareSerial.h>
#include "DFRobotDFPlayerMini.h"
#include <ArduinoJson.h>
#include <HTTPClient.h>
#include <TinyGPS++.h>
#include <HardwareSerial.h>

/* ========= WiFi / MQTT ========= */
const char* WIFI_SSID     = "PTIT.HCM_SV";
const char* WIFI_PASSWORD = "";
const char* MQTT_HOST     = "10.251.10.119";
const int   MQTT_PORT     = 1883;
const char* TOPIC_CAM_CMD = "cam/cmd";               // start / stop
const char* TOPIC_DET     = "smartcane/detections";  // {"label":"chair","score":0.87}

/* ========= FastAPI ========= */
const char* LOCAL_SERVER_IP        = "10.251.10.119";
const int   LOCAL_SERVER_PORT      = 8080;
/* Dùng endpoint ESP32 đúng như backend của bạn */
const char* LOCAL_SERVER_SAVE_PATH = "/esp32/save_location";
const char* DEVICE_ID              = "SmartCane01";
/* Nếu có kiểm tra API key qua header */
const char* API_KEY                = "";  // ví dụ: "my-secret"

unsigned long lastServerUpdateTime = 0;
const unsigned long SERVER_UPDATE_INTERVAL_MS = 30000; // 30s

/* Chọn POST JSON (1) hay GET query (0) */
#define USE_POST_JSON 1
/* Tùy chọn: bật health check để tránh spam khi server down */
#define USE_HEALTH_CHECK 1

/* ========= Chân phần cứng ========= */
// HC-SR04 phía TRƯỚC (điều khiển CAM)
#define FRONT_TRIG   13
#define FRONT_ECHO   34    // 3.3V input
// HC-SR04 phía DƯỚI gậy (bíp cảnh báo)
#define FOOT_TRIG    12
#define FOOT_ECHO    35    // 3.3V input
// Buzzer chủ động 5V (qua transistor/MOSFET)
#define BUZZER_CTRL_PIN 25
// Nút MUTE (toggle bíp khoảng cách + hủy báo động té ngã)
#define BTN_MUTE_PIN    26   // PULLUP, nhấn = LOW
// Nút SOS
#define SOS_BUTTON_PIN  27   // PULLUP, nhấn = LOW
// Cảm biến rung SW-420
#define VIBR_PIN        14

/* ========= DFPlayer ========= */
#define DF_RX   22   // ESP32 RX  <- DFPlayer TX
#define DF_TX   21   // ESP32 TX  -> DFPlayer RX
SoftwareSerial dfSS(DF_RX, DF_TX);
DFRobotDFPlayerMini df;

/* ========= Track /MP3/000N.mp3 ========= */
#define TRK_TABLE    1
#define TRK_CHAIR    2
#define TRK_FRIDGE   3
#define TRK_DOOR     4
#define TRK_PERSON   5

/* ========= Phạm vi đo ========= */
const float RANGE_MIN      = 2.0f;
const float RANGE_MAX      = 400.0f;

/* ========= MQTT/WiFi ========= */
WiFiClient   net;
PubSubClient mqtt(net);

/* ========= Trạng thái chung ========= */
bool camActive = false;
unsigned long lastCamCmdMs_local = 0;
const unsigned long CAM_CMD_COOLDOWN_MS = 300;

bool dfBusy = false;
int  g_lastCmFoot = 1000;

/* ========= Map label → track ========= */
struct MapItem { const char* name; uint8_t track; };
MapItem LABELS[] = {
  {"table",        TRK_TABLE},
  {"chair",        TRK_CHAIR},
  {"refrigerator", TRK_FRIDGE},
  {"door",         TRK_DOOR},
  {"person",       TRK_PERSON}
};
const size_t NMAP = sizeof(LABELS) / sizeof(LABELS[0]);

/* ========= GPS + SIM (A7680C) ========= */
HardwareSerial GPSSerial(2);
TinyGPSPlus gps;
float  currentLatitude = 0.0f, currentLongitude = 0.0f;
bool   gpsFix = false;
double lastLat = 0.0, lastLon = 0.0;
bool   haveLast = false;
unsigned long lastGpsUpdateMs = 0;

HardwareSerial SIMSerial(1);
#define SIM_RX_PIN 18
#define SIM_TX_PIN 19
String GUARDIAN_PHONE_NUMBER = "+84373148007";

/* ========= SW-420 (té ngã) ========= */
const unsigned long VIBR_PULSE_THRESH_US     = 70000UL;   // ngưỡng pulse
const unsigned long VIBR_PULSE_TIMEOUT_US    = 120000UL;
const unsigned long VIBR_MEASURE_INTERVAL_MS = 120;
unsigned long lastVibrMeasureMs = 0;

/* ====== Buzzer Control ====== */
void buzzerInit() { pinMode(BUZZER_CTRL_PIN, OUTPUT); digitalWrite(BUZZER_CTRL_PIN, LOW); }
inline void buzzerOn()  { digitalWrite(BUZZER_CTRL_PIN, HIGH); }
inline void buzzerOff() { digitalWrite(BUZZER_CTRL_PIN, LOW);  }

/* ====== Báo động té ngã (đặt TRƯỚC để các hàm khác dùng được) ====== */
bool fallAlarmActive = false;
unsigned long fallAlarmStart = 0;
const unsigned long FALL_ALARM_DURATION_MS = 30000; // auto-stop sau 30s

void updateFallAlarm() {
  if (!fallAlarmActive) return;
  static bool on = false;
  static unsigned long t = 0;
  unsigned long now = millis();
  // Nhịp nhanh 150ms on/off
  if (now - t >= 150) {
    t = now;
    on = !on;
    if (on) buzzerOn(); else buzzerOff();
  }
  if (now - fallAlarmStart >= FALL_ALARM_DURATION_MS) {
    fallAlarmActive = false;
    buzzerOff();
    Serial.println("[FALL] alarm auto-stopped");
  }
}

/* ====== MUTE button logic ======
   - Nếu đang báo động té ngã -> nhấn để tắt ngay báo động
   - Nếu không -> toggle mute bíp khoảng cách (<40cm)
*/
bool buzzerMuted = false;
void handleMuteButton(){
  static bool lastLevel = HIGH;        // PULLUP: nhả = HIGH
  static unsigned long lastChange = 0;
  const unsigned long DEBOUNCE_MS = 60;

  bool cur = digitalRead(BTN_MUTE_PIN);
  if (cur != lastLevel){
    lastLevel = cur;
    lastChange = millis();
  }
  if (millis() - lastChange > DEBOUNCE_MS && cur == LOW){
    if (fallAlarmActive){
      fallAlarmActive = false;
      buzzerOff();
      Serial.println("[MUTE] Fall alarm cancelled by button");
    } else {
      buzzerMuted = !buzzerMuted;
      Serial.printf("[MUTE] proximity beep %s\n", buzzerMuted? "OFF":"ON");
    }
    delay(250); // chống nhấn đúp
  }
}

/* ===================== Tiện ích đo khoảng cách ===================== */
float measureCm(uint8_t trig, uint8_t echo) {
  digitalWrite(trig, LOW);  delayMicroseconds(2);
  digitalWrite(trig, HIGH); delayMicroseconds(10);
  digitalWrite(trig, LOW);
  long dur = pulseIn(echo, HIGH, 30000);     // timeout 30ms ~ 5m
  float cm = dur * 0.034f / 2.0f;
  if (cm < RANGE_MIN || cm > RANGE_MAX) return -1.0f;
  return cm;
}

/* ===================== DFPlayer helpers ===================== */
void dfPlayTrack(uint8_t n){
  if (!dfBusy && n>0){
    df.playMp3Folder(n);   // /MP3/000N.mp3
    dfBusy = true;
  }
}
void dfPoll(){
  if (df.available()){
    uint8_t t=df.readType();
    if (t==DFPlayerPlayFinished || t==DFPlayerError){
      dfBusy=false;
    }
  }
}

/* ===== Proximity Beep (<40cm) — bíp càng gần càng nhanh ===== */
bool     beepOn      = false;
uint32_t lastToggle  = 0;
uint16_t periodMs    = 500;  // chu kỳ bíp
uint16_t onMs        = 120;  // thời gian bật trong chu kỳ
int      lastQcm     = 1000;

void updateProximityBeepActive(int cm, bool enable) {
  uint32_t now = millis();
  if (!enable || cm <= 0) {
    if (beepOn) { buzzerOff(); beepOn = false; }
    return;
  }
  // Chống rung: lượng tử theo 2 cm
  int q = (cm / 2) * 2;
  if (q != lastQcm) {
    lastQcm = q;
    int c = constrain(q, 5, 40);
    // Gần → bíp nhanh; Xa → chậm
    periodMs = map(c, 5, 40, 70, 750);      // 5cm ~ 70ms, 40cm ~ 750ms
    onMs     = max<uint16_t>(60, (uint16_t)(periodMs * 45 / 100)); // duty ~45%
  }
  uint32_t dt = now - lastToggle;
  if (!beepOn) {
    if (dt >= (periodMs - onMs)) {
      buzzerOn();
      beepOn = true;
      lastToggle = now;
    }
  } else {
    if (dt >= onMs) {
      buzzerOff();
      beepOn = false;
      lastToggle = now;
    }
  }
}

/* ===================== WiFi/MQTT ===================== */
void ensureWiFi(){
  if (WiFi.status()==WL_CONNECTED) return;
  WiFi.mode(WIFI_STA); WiFi.setSleep(false);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("WiFi connecting");
  while (WiFi.status()!=WL_CONNECTED){ delay(300); Serial.print("."); }
  Serial.printf("\nWiFi OK: %s\n", WiFi.localIP().toString().c_str());
}

void camSendCmd(const char* cmd){
  unsigned long now=millis();
  if (now - lastCamCmdMs_local < CAM_CMD_COOLDOWN_MS) return;
  mqtt.publish(TOPIC_CAM_CMD, cmd, false);
  lastCamCmdMs_local = now;
  Serial.printf("[CAM] %s streaming\n", (String(cmd)=="start")?"START":"STOP");
}

/* ====== Giữ CAM khi có detection ====== */
unsigned long lastDetMs = 0;
/* ====== onMqtt: nhận label từ ESP32-CAM ====== */
uint8_t trackFromLabel(String s){
  s.trim(); s.toLowerCase();
  for (size_t i=0;i<NMAP;i++){
    String n = LABELS[i].name; n.toLowerCase();
    if (s == n) return LABELS[i].track;
  }
  return 0;
}
void onMqtt(char* topic, byte* payload, unsigned int len){
  if (String(topic) != TOPIC_DET) return;
  String s; s.reserve(len);
  for (unsigned i=0;i<len;i++) s += (char)payload[i];

  StaticJsonDocument<256> doc;
  DeserializationError e = deserializeJson(doc, s);
  if (e) return;

  String label = doc.containsKey("label") ? String((const char*)doc["label"]) : String("");
  label.toLowerCase();

  uint8_t tr = trackFromLabel(label);
  if (tr){
    dfPlayTrack(tr);
    lastDetMs = millis();
  } else {
    Serial.printf("[DET] ignored label: %s\n", label.c_str());
  }
}

void mqttReconnect(){
  while(!mqtt.connected()){
    Serial.print("MQTT connecting...");
    if (mqtt.connect("ESP32-MASTER")){
      Serial.println("OK");
      mqtt.subscribe(TOPIC_DET, 0);
      camActive=false;   // đảm bảo stop khi boot
      mqtt.publish(TOPIC_CAM_CMD, "stop", false);
    } else {
      Serial.printf("rc=%d retry\n", mqtt.state()); delay(1000);
    }
  }
}

/* ===================== GPS/FastAPI ===================== */
void processGPS() {
  while (GPSSerial.available() > 0) {
    if (gps.encode(GPSSerial.read())) {
      if (gps.location.isValid() && gps.location.isUpdated()) {
        currentLatitude  = gps.location.lat();
        currentLongitude = gps.location.lng();
        gpsFix = true; haveLast = true;
        lastLat = currentLatitude; lastLon = currentLongitude;
        lastGpsUpdateMs = millis();
      }
    }
  }
}

#if USE_HEALTH_CHECK
bool serverHealthy(){
  if (WiFi.status()!=WL_CONNECTED) return false;
  HTTPClient http;
  String url = String("http://") + LOCAL_SERVER_IP + ":" + LOCAL_SERVER_PORT + "/health";
  http.begin(url);
  http.setConnectTimeout(3000);
  http.setTimeout(3000);
  int code = http.GET();
  http.end();
  if (code == 200) Serial.println("[HEALTH] OK");
  else Serial.printf("[HEALTH] code=%d\n", code);
  return code == 200;
}
#endif

void sendPositionToServer(){
  if (WiFi.status()!=WL_CONNECTED) return;
  if (!gpsFix && !haveLast) return;
  unsigned long now = millis();
  if (now - lastServerUpdateTime < SERVER_UPDATE_INTERVAL_MS) return;

#if USE_HEALTH_CHECK
  static unsigned long lastHealth = 0;
  if (now - lastHealth > 15000) { // 15s
    lastHealth = now;
    if (!serverHealthy()) return;
  }
#endif

  float lat = gpsFix ? currentLatitude  : lastLat;
  float lon = gpsFix ? currentLongitude : lastLon;

  HTTPClient http;
  String base = String("http://") + LOCAL_SERVER_IP + ":" + LOCAL_SERVER_PORT + LOCAL_SERVER_SAVE_PATH;
  http.setConnectTimeout(8000);
  http.setTimeout(8000);

#if USE_POST_JSON
  // ===== POST JSON tới /esp32/save_location =====
  StaticJsonDocument<256> doc;
  doc["deviceId"]  = DEVICE_ID;
  doc["latitude"]  = lat;
  doc["longitude"] = lon;
  doc["timestamp"] = (uint32_t)(now / 1000); // tùy chọn

  String payload; serializeJson(doc, payload);

  http.begin(base);
  http.addHeader("Content-Type", "application/json");
  if (strlen(API_KEY) > 0) http.addHeader("X-API-Key", API_KEY);

  int code = http.POST(payload);
  String body = http.getString();
  Serial.printf("[HTTP] POST %s -> code=%d, resp=%s\n", base.c_str(), code, body.c_str());
  http.end();
#else
  // ===== GET query tới /esp32/save_location =====
  String url = base +
               "?deviceId=" + DEVICE_ID +
               "&latitude=" + String(lat, 6) +
               "&longitude=" + String(lon, 6);
  http.begin(url);
  if (strlen(API_KEY) > 0) http.addHeader("X-API-Key", API_KEY);

  int code = http.GET();
  String body = http.getString();
  Serial.printf("[HTTP] GET %s -> code=%d, resp=%s\n", url.c_str(), code, body.c_str());
  http.end();
#endif

  lastServerUpdateTime = now;
}

/* ===================== SIM A7680C helpers ===================== */
bool simReadResp(String& out, unsigned long timeout=2000){
  out = ""; unsigned long t0 = millis();
  while (millis()-t0 < timeout){
    while (SIMSerial.available()) out += (char)SIMSerial.read();
    if (out.indexOf("OK")!=-1 || out.indexOf("ERROR")!=-1 || out.indexOf(">")!=-1
        || out.indexOf("+CME ERROR")!=-1 || out.indexOf("+CMS ERROR")!=-1) break;
    delay(10);
  }
  out.trim(); return out.length()>0;
}
bool simWaitReady(unsigned long timeout_ms=8000){
  String r; unsigned long t0=millis();
  do { SIMSerial.println("AT"); simReadResp(r, 500);
       if (r.indexOf("OK")!=-1) return true; delay(200);
  } while (millis()-t0 < timeout_ms);
  return false;
}
bool simWaitRegistered(unsigned long timeout_ms=20000){
  String r; unsigned long t0=millis();
  do { SIMSerial.println("AT+CREG?"); if (simReadResp(r, 800)){
         if (r.indexOf(",1")!=-1 || r.indexOf(",5")!=-1) return true;
       } delay(500);
  } while (millis()-t0 < timeout_ms);
  return false;
}
bool simSetupSmsTextMode(){
  String r;
  SIMSerial.println("ATE0");               simReadResp(r, 800);
  SIMSerial.println("AT+CMEE=2");          simReadResp(r, 800);
  SIMSerial.println("AT+CMGF=1");          if (!simReadResp(r, 1200)) return false;
  SIMSerial.println("AT+CSCS=\"GSM\"");    simReadResp(r, 1200);
  SIMSerial.println("AT+CSMP=17,167,0,0"); simReadResp(r, 1200);
  SIMSerial.println("AT+CSCA?");           simReadResp(r, 1200);
  return true;
}
void sendEmergencySMS(){
  if (!simWaitReady()) { Serial.println("[SIM] AT not ready"); return; }
  if (!simWaitRegistered()) { Serial.println("[SIM] Not registered to network"); return; }
  simSetupSmsTextMode();

  String msg;
  if (gpsFix){
    msg = "SOS! Lat=" + String(currentLatitude,6) + ", Lon=" + String(currentLongitude,6) +
          ". http://maps.google.com/maps?q=" + String(currentLatitude,6) + "," + String(currentLongitude,6);
  } else if (haveLast){
    unsigned long age = (millis() - lastGpsUpdateMs)/1000;
    msg = "SOS! Gan nhat (" + String(age) + "s): Lat=" + String(lastLat,6) + ", Lon=" + String(lastLon,6) +
          ". http://maps.google.com/maps?q=" + String(lastLat,6) + "," + String(lastLon,6);
  } else {
    msg = "SOS! Vi tri chua xac dinh.";
  }

  String r;
  while (SIMSerial.available()) SIMSerial.read();
  SIMSerial.print("AT+CMGS=\""); SIMSerial.print(GUARDIAN_PHONE_NUMBER); SIMSerial.println("\"");
  if (!simReadResp(r, 5000) || r.indexOf(">")==-1){ Serial.println("[SIM] CMGS prompt failed"); return; }
  SIMSerial.print(msg); SIMSerial.write(0x1A);
  if (simReadResp(r, 20000) && (r.indexOf("+CMGS:")!=-1 || r.indexOf("OK")!=-1))
    Serial.println("[SIM] SMS sent");
  else { Serial.print("[SIM] SMS send fail: "); Serial.println(r); }
}
void makeEmergencyCall(){
  if (!simWaitReady() || !simWaitRegistered()){ Serial.println("[SIM] Not ready/registered for call"); return; }
  String r; SIMSerial.print("ATD"); SIMSerial.print(GUARDIAN_PHONE_NUMBER); SIMSerial.println(";");
  simReadResp(r, 5000);
  Serial.println("[SIM] Dialing...");
}

/* ===== SOS Button ===== */
void checkSOSButton() {
  static enum { SOS_IDLE, SOS_PRESSED, SOS_WAIT_FOR_CALL, SOS_CALLING } st = SOS_IDLE;
  static unsigned long t0 = 0;
  const unsigned long SOS_DEBOUNCE_MS = 100, SOS_CALL_DELAY_MS = 3000, SOS_COOLDOWN_MS = 5000;

  bool pressed = (digitalRead(SOS_BUTTON_PIN) == LOW);
  switch (st) {
    case SOS_IDLE:
      if (pressed){ st = SOS_PRESSED; t0 = millis(); }
      break;
    case SOS_PRESSED:
      if (!pressed){ st = SOS_IDLE; break; }
      if (millis() - t0 >= SOS_DEBOUNCE_MS){
        if (fallAlarmActive) { fallAlarmActive = false; buzzerOff(); }
        sendEmergencySMS();
        st = SOS_WAIT_FOR_CALL; t0 = millis();
      }
      break;
    case SOS_WAIT_FOR_CALL:
      if (millis() - t0 >= SOS_CALL_DELAY_MS){
        makeEmergencyCall();
        st = SOS_CALLING; t0 = millis();
      }
      break;
    case SOS_CALLING:
      if (millis() - t0 >= SOS_COOLDOWN_MS){ st = SOS_IDLE; }
      break;
  }
}

/* ===== SW-420 (té ngã) ===== */
unsigned long readVibrationPulse() {
  pinMode(VIBR_PIN, INPUT);
  unsigned long w = pulseIn(VIBR_PIN, HIGH, VIBR_PULSE_TIMEOUT_US);
  return w;
}
void checkVibrationPulse() {
  if (digitalRead(SOS_BUTTON_PIN)==LOW) return; // đang SOS thì bỏ
  unsigned long now = millis();
  if (now - lastVibrMeasureMs < VIBR_MEASURE_INTERVAL_MS) return;
  lastVibrMeasureMs = now;

  unsigned long pw = readVibrationPulse();
  if (pw > VIBR_PULSE_THRESH_US) {
    if (!fallAlarmActive) {
      fallAlarmActive = true;
      fallAlarmStart  = now;
      Serial.printf("[FALL] pulse=%lu us -> BUZZER ALARM ON\n", pw);
    }
  }
}

/* ===================== CAM control (lọc + máy trạng thái) ===================== */
// Tham số lọc & ngưỡng vào/ra vùng
float frontEma = -1;                     // EMA khoảng cách TRƯỚC
const float EMA_ALPHA = 0.30f;           // 0.2–0.4

// Vùng bật/tắt CAM (20–200 cm), hysteresis ra vùng
const float CAM_IN_MIN  = 20.0f;
const float CAM_IN_MAX  = 200.0f;
const float CAM_EXIT_LO = 15.0f;         // <15 -> ra vùng
const float CAM_EXIT_HI = 210.0f;        // >210 -> ra vùng

// Tham số “giữ” & chống nháy
unsigned long camStateChangedMs = 0;     // lần cuối START/STOP
unsigned long firstOutsideMs    = 0;     // lần đầu phát hiện ngoài vùng
bool          outsideNow        = false;

const unsigned long OUTSIDE_PERSIST_MS = 1500;  // ngoài vùng ≥1.5s mới xét STOP
const unsigned long MIN_ON_MS          = 8000;  // giữ ON tối thiểu 8s
const unsigned long MIN_OFF_MS         = 3000;  // giữ OFF tối thiểu 3s
const unsigned long START_GUARD_MS     = 2000;  // sau START 2s bỏ qua STOP

const unsigned long DET_HOLD_MS        = 6000;  // giữ ON 6s sau detection

void updateCamControlFiltered() {
  float raw = measureCm(FRONT_TRIG, FRONT_ECHO);
  if (raw <= 0) return;  // đo lỗi/ngoài tầm -> giữ nguyên

  if (frontEma < 0) frontEma = raw;
  else frontEma = EMA_ALPHA * raw + (1.0f - EMA_ALPHA) * frontEma;

  unsigned long now = millis();

  // trong vùng theo EMA
  bool inRange = (frontEma >= CAM_IN_MIN && frontEma <= CAM_IN_MAX);
  // ra vùng theo hysteresis
  bool outByHys = (frontEma <= CAM_EXIT_LO || frontEma >= CAM_EXIT_HI);
  bool outside = !inRange || outByHys;

  if (outside) {
    if (!outsideNow) { outsideNow = true; firstOutsideMs = now; }
  } else {
    outsideNow = false;
    firstOutsideMs = 0;
  }

  bool canStart = (now - camStateChangedMs >= MIN_OFF_MS);
  bool canStop  = (now - camStateChangedMs >= MIN_ON_MS);
  bool inStartGuard = (now - camStateChangedMs < START_GUARD_MS);

  // Nếu đang tắt: START khi đã vào vùng hoặc vừa có detection gần đây
  if (!camActive) {
    bool recentDet = (now - lastDetMs) < DET_HOLD_MS;
    if (canStart && (inRange || recentDet)) {
      camActive = true;
      camSendCmd("start");
      camStateChangedMs = now;
      outsideNow = false; firstOutsideMs = 0;
    }
    return;
  }

  // Đang bật: bỏ qua STOP trong 2s đầu sau START
  if (inStartGuard) return;

  // Chỉ STOP khi: outside PERSIST đủ thời gian + không có detection gần
  bool outsidePersist = outsideNow && (now - firstOutsideMs >= OUTSIDE_PERSIST_MS);
  bool recentDet = (now - lastDetMs) < DET_HOLD_MS;

  if (camActive && canStop && outsidePersist && !recentDet) {
    camActive = false;
    camSendCmd("stop");
    camStateChangedMs = now;
    outsideNow = false; firstOutsideMs = 0;
  }
}

/* ===================== setup / loop ===================== */
void setup(){
  Serial.begin(115200); delay(200);

  pinMode(FRONT_TRIG, OUTPUT);
  pinMode(FRONT_ECHO, INPUT);
  pinMode(FOOT_TRIG,  OUTPUT);
  pinMode(FOOT_ECHO,  INPUT);

  pinMode(SOS_BUTTON_PIN, INPUT_PULLUP);
  pinMode(BTN_MUTE_PIN,  INPUT_PULLUP);
  pinMode(VIBR_PIN,      INPUT);

  buzzerInit();

  // DFPlayer
  dfSS.begin(9600);
  if(!df.begin(dfSS,true,false)) Serial.println("DFPlayer not found");
  else {
    df.outputDevice(DFPLAYER_DEVICE_SD);
    df.volume(30);                  // 0..30
    df.setTimeOut(500);
    Serial.println("DFPlayer ready");
  }

  // GPS / SIM
  GPSSerial.begin(9600, SERIAL_8N1, 16, 17);                  // GPS: RX2=16 (ESP32) ← TX(GPS)
  SIMSerial.begin(115200, SERIAL_8N1, SIM_RX_PIN, SIM_TX_PIN); // SIM: RX=18 (ESP32) ← TX(SIM)

  // WiFi + MQTT
  ensureWiFi();
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(onMqtt);
  mqtt.setBufferSize(1024);
  mqtt.setKeepAlive(60);
  mqtt.setSocketTimeout(30);
  mqttReconnect();

  Serial.println("READY");
}

void loop(){
  if (WiFi.status()!=WL_CONNECTED) ensureWiFi();
  if (!mqtt.connected()) mqttReconnect();
  mqtt.loop();

  processGPS();
  sendPositionToServer();

  // 1) Điều khiển CAM bằng bộ lọc + máy trạng thái (20–200 cm)
  updateCamControlFiltered();

  // 2) Nếu đang báo động té ngã → ưu tiên chạy báo động, bỏ bíp khoảng cách
  if (fallAlarmActive) {
    updateFallAlarm();
  } else {
    // 3) Bíp khoảng cách <40 cm ở cảm biến chân
    float cmFoot = measureCm(FOOT_TRIG, FOOT_ECHO);
    if (cmFoot > 0) g_lastCmFoot = (int)cmFoot;

    if (!buzzerMuted && cmFoot > 0 && cmFoot < 40.0f) {
      updateProximityBeepActive((int)cmFoot, true);
    } else {
      updateProximityBeepActive(-1, false);
    }
  }

  // Nút MUTE/SOS + SW-420
  handleMuteButton();
  checkSOSButton();
  checkVibrationPulse();

  // DFPlayer
  dfPoll();
}
