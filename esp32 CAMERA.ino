#include <Arduino.h>
#include "esp_camera.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <ArduinoJson.h>

#include "board_config.h"

const char *ssids[] = {"iPhone Chikawa", "JCOA 2,4ghz"};
const char *passwords[] = {"maiteteamo", "Pepe1606"};
const int wifi_count = 2;
unsigned long lastKeepAlive = 0;

const char *roboflow_host = "detect.roboflow.com";
const char *roboflow_endpoint = "/cigarette-butts-1fukc-ij95h/2?api_key=eDwOG0Z0roqJYQmmo5UR";

const char *sensor_host = "172.20.10.8";
const int sensor_port = 80;

WebServer server(80);

String latest_predictions = "{\"predictions\":[]}";
String detect_status = "---";
bool flashState = false;
bool detecting = false;
bool doorTrigger = false;
unsigned long lastAutoDetect = 0;
unsigned long lastDetectedTime = 0;
bool prevButtDetected = false;
const int AUTO_DETECT_INTERVAL = 4000;
const int DETECTION_COOLDOWN = 2000;

const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Cenicero</title>
<style>
*{margin:0;padding:0;box-sizing:border-box}
body{font-family:system-ui;background:#1a1a2e;color:#eee;padding:14px;text-align:center}
.card{background:#16213e;border-radius:12px;padding:14px;margin:12px auto;max-width:600px}
img{width:100%;max-width:600px;border-radius:8px;display:block;margin:10px auto}
.btn{padding:10px 20px;border:none;border-radius:8px;background:#e94560;color:#fff;font-size:16px;cursor:pointer;margin:4px}
</style>
</head>
<body>
<div class="card">
<h2 style="color:#e94560">Cenicero Inteligente</h2>
<p>IP: <span id="ip"></span></p>
</div>
<div class="card">
<img id="cv" src="/photo">
<div><button class="btn" onclick="fetch('/photo')">Foto</button><button class="btn" onclick="fetch('/detect')">Detectar</button><button class="btn" onclick="fetch('/flash')">Flash</button></div>
</div>
<div class="card" id="sensores">
<p>Temperatura: <span id="t">--</span> C</p>
<p>Humedad: <span id="h">--</span> %</p>
<p>Distancia: <span id="d">--</span> cm</p>
<p>Humo: <span id="s">--</span></p>
<p>Puerta: <span id="dl">--</span></p>
<p>Estado: <span id="ds">---</span></p>
</div>
<script>
document.getElementById('ip').textContent=location.hostname;
function rp(){document.getElementById('cv').src='/photo?t='+Date.now()}
setInterval(rp,2000);
async function us(){
  try{
    var r=await fetch('http://172.20.10.8/data');
    var d=await r.json();
    document.getElementById('t').textContent=d.temperature.toFixed(1);
    document.getElementById('h').textContent=d.humidity.toFixed(1);
    document.getElementById('d').textContent=d.distance.toFixed(1);
    document.getElementById('s').textContent=d.smokeDetected?'SI':'NO';
    document.getElementById('dl').textContent=d.doorOpen?'Abierta':'Cerrada';
  }catch(e){}
}
async function ds(){
  try{
    var r=await fetch('/detstatus');
    var t=await r.text();
    document.getElementById('ds').textContent=t;
  }catch(e){}
}
async function ct(){
  try{
    var r=await fetch('/servotrigger');
    var t=await r.text();
    if(t=='1') new Image().src='http://172.20.10.8/servo/open';
  }catch(e){}
}
setInterval(us,2000);us();setInterval(ds,2000);ds();setInterval(ct,2000);ct();
</script>
</body>
</html>
)rawliteral";

String base64Encode(const uint8_t *data, size_t len) {
  const char b64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String out;
  out.reserve(((len + 2) / 3) * 4);
  for (size_t i = 0; i < len; i += 3) {
    uint32_t val = (uint32_t)data[i] << 16;
    if (i + 1 < len) val |= (uint32_t)data[i + 1] << 8;
    if (i + 2 < len) val |= (uint32_t)data[i + 2];
    out += b64[(val >> 18) & 0x3F];
    out += b64[(val >> 12) & 0x3F];
    out += (i + 1 < len) ? b64[(val >> 6) & 0x3F] : '=';
    out += (i + 2 < len) ? b64[val & 0x3F] : '=';
  }
  return out;
}

void blinkRedLED(int times, int durationMs) {
#if defined(RED_LED_GPIO_NUM)
  for (int i = 0; i < times; i++) {
    digitalWrite(RED_LED_GPIO_NUM, LOW);
    delay(durationMs);
    digitalWrite(RED_LED_GPIO_NUM, HIGH);
    delay(durationMs);
  }
#endif
}

bool runDetection() {
  if (detecting) return false;
  detecting = true;
  detect_status = "heap=" + String(ESP.getFreeHeap());

#if defined(LED_GPIO_NUM)
  digitalWrite(LED_GPIO_NUM, HIGH);
  delay(50);
#endif
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    detect_status = "ERR: camera";
    detecting = false;
    return false;
  }

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  String url = String("https://") + roboflow_host + roboflow_endpoint;
  detect_status = "POST " + String(fb->len) + " bytes...";
#if defined(LED_GPIO_NUM)
  digitalWrite(LED_GPIO_NUM, LOW);
#endif

  bool found = false;
  int httpResponseCode = -99;
  if (http.begin(client, url)) {
    String boundary = "----FormBoundary7MA4YWxkTrZu0gW";
    String header = "--" + boundary + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"image.jpg\"\r\nContent-Type: image/jpeg\r\n\r\n";
    String footer = "\r\n--" + boundary + "--\r\n";
    size_t bodyLen = header.length() + fb->len + footer.length();
    uint8_t *body = (uint8_t*)malloc(bodyLen);
    if (body) {
      memcpy(body, header.c_str(), header.length());
      memcpy(body + header.length(), fb->buf, fb->len);
      memcpy(body + header.length() + fb->len, footer.c_str(), footer.length());
      http.addHeader("Content-Type", "multipart/form-data; boundary=" + boundary);
      httpResponseCode = http.sendRequest("POST", body, bodyLen);
      free(body);
    }
    detect_status = "HTTP " + String(httpResponseCode);

    if (httpResponseCode > 0) {
      latest_predictions = http.getString();
      detect_status = "R:" + latest_predictions.substring(0, 80);

      JsonDocument doc;
      DeserializationError error = deserializeJson(doc, latest_predictions);
      if (!error) {
        JsonArray predictions = doc["predictions"];
        int n = predictions.size();
        found = (n > 0);
        detect_status = String(n) + " detecciones";
        if (found && !prevButtDetected && millis() - lastDetectedTime > DETECTION_COOLDOWN) {
          detect_status += " - ABRIENDO!";
          doorTrigger = true;
          lastDetectedTime = millis();
#if defined(LED_GPIO_NUM)
          digitalWrite(LED_GPIO_NUM, HIGH);
#endif
          blinkRedLED(3, 100);
#if defined(LED_GPIO_NUM)
          digitalWrite(LED_GPIO_NUM, LOW);
#endif
        }
        prevButtDetected = found;
      } else {
        detect_status = "JSON err: " + String(error.c_str());
      }
    }
    http.end();
  } else {
    detect_status = "ERR: http.begin failed";
  }

  esp_camera_fb_return(fb);
  detecting = false;
  return found;
}

void handleDetect() {
  runDetection();
  server.send(200, "application/json", latest_predictions);
}

void handlePredictions() {
  server.send(200, "application/json", latest_predictions);
}

void handlePhoto() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    server.send(500, "text/plain", "Camera Capture Failed");
    return;
  }
  server.setContentLength(fb->len);
  server.send(200, "image/jpeg", "");
  server.sendContent((const char*)fb->buf, fb->len);
  esp_camera_fb_return(fb);
}

void handleCamTest() {
  camera_fb_t *fb = esp_camera_fb_get();
  if (!fb) {
    server.send(500, "text/plain", "{\"error\":\"fb null\"}");
    return;
  }
  String json = "{\"len\":" + String(fb->len) + ",\"ok\":true}";
  esp_camera_fb_return(fb);
  server.send(200, "application/json", json);
}

void handleFlash() {
  flashState = !flashState;
#if defined(LED_GPIO_NUM)
  pinMode(LED_GPIO_NUM, OUTPUT);
  digitalWrite(LED_GPIO_NUM, flashState ? HIGH : LOW);
#endif
  server.send(200, "text/plain", flashState ? "Flash On" : "Flash Off");
}

void handleRoot() {
  server.send(200, "text/html", index_html);
}

void connectToWiFi() {
  for (int i = 0; i < wifi_count; i++) {
    Serial.printf("Trying WiFi: %s\n", ssids[i]);
    WiFi.begin(ssids[i], passwords[i]);
    for (int t = 0; t < 30; t++) {
      if (WiFi.status() == WL_CONNECTED) {
        Serial.println("\nWiFi Connected!");
        Serial.printf("SSID: %s, IP: %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
        blinkRedLED(5, 100);
        return;
      }
      delay(500);
      Serial.print(".");
    }
    Serial.println(" FAILED");
    WiFi.disconnect();
  }
}

void keepAlive() {
  if (WiFi.status() == WL_CONNECTED && millis() - lastKeepAlive > 20000) {
    lastKeepAlive = millis();
    WiFiClient client;
    if (client.connect("172.20.10.1", 80)) {
      client.print("GET / HTTP/1.1\r\nHost: 172.20.10.1\r\n\r\n");
      client.stop();
    }
  }
}

void setup() {
  Serial.begin(115200);
  Serial.setDebugOutput(true);
  Serial.println("\n--- ESP32-CAM ---");

#if defined(RED_LED_GPIO_NUM)
  pinMode(RED_LED_GPIO_NUM, OUTPUT);
  digitalWrite(RED_LED_GPIO_NUM, HIGH);
#endif

#if defined(LED_GPIO_NUM)
  pinMode(LED_GPIO_NUM, OUTPUT);
  digitalWrite(LED_GPIO_NUM, LOW);
#endif

  camera_config_t config;
  config.ledc_channel = LEDC_CHANNEL_0;
  config.ledc_timer = LEDC_TIMER_0;
  config.pin_d0 = Y2_GPIO_NUM;
  config.pin_d1 = Y3_GPIO_NUM;
  config.pin_d2 = Y4_GPIO_NUM;
  config.pin_d3 = Y5_GPIO_NUM;
  config.pin_d4 = Y6_GPIO_NUM;
  config.pin_d5 = Y7_GPIO_NUM;
  config.pin_d6 = Y8_GPIO_NUM;
  config.pin_d7 = Y9_GPIO_NUM;
  config.pin_xclk = XCLK_GPIO_NUM;
  config.pin_pclk = PCLK_GPIO_NUM;
  config.pin_vsync = VSYNC_GPIO_NUM;
  config.pin_href = HREF_GPIO_NUM;
  config.pin_sccb_sda = SIOD_GPIO_NUM;
  config.pin_sccb_scl = SIOC_GPIO_NUM;
  config.pin_pwdn = PWDN_GPIO_NUM;
  config.pin_reset = RESET_GPIO_NUM;
  config.xclk_freq_hz = 10000000;
  config.frame_size = FRAMESIZE_VGA;
  config.pixel_format = PIXFORMAT_JPEG;
  config.grab_mode = CAMERA_GRAB_LATEST;
  config.fb_location = CAMERA_FB_IN_PSRAM;
  config.jpeg_quality = 8;
  config.fb_count = 2;

  if (!psramFound()) {
    config.fb_location = CAMERA_FB_IN_DRAM;
    config.fb_count = 1;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed: 0x%x\n", err);
    while (true) {
      blinkRedLED(1, 150);
    }
  }

  sensor_t *s = esp_camera_sensor_get();
  if (s->id.PID == OV3660_PID) {
    s->set_vflip(s, 1);
    s->set_brightness(s, 1);
    s->set_saturation(s, -2);
  }
  s->set_framesize(s, FRAMESIZE_VGA);

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  connectToWiFi();

  server.on("/", HTTP_GET, handleRoot);
  server.on("/detect", HTTP_GET, handleDetect);
  server.on("/predictions", HTTP_GET, handlePredictions);
  server.on("/photo", HTTP_GET, handlePhoto);
  server.on("/flash", HTTP_GET, handleFlash);
  server.on("/camtest", HTTP_GET, handleCamTest);
  server.on("/detstatus", HTTP_GET, []() { server.send(200, "text/plain", detect_status); });
  server.on("/servotrigger", HTTP_GET, []() { 
    String r = doorTrigger ? "1" : "0";
    doorTrigger = false;
    server.send(200, "text/plain", r);
  });
  server.begin();
  lastAutoDetect = millis() + 5000;
  Serial.println("HTTP server started!");
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect();
    connectToWiFi();
  }
  keepAlive();
  server.handleClient();
  if (!detecting && millis() - lastAutoDetect >= AUTO_DETECT_INTERVAL) {
    lastAutoDetect = millis();
    runDetection();
  }
  server.handleClient();
  delay(2);
}
