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
<title>Cenicero Dashboard</title>
<style>
:root{--bg:#0f0f1a;--card:#1a1a2e;--accent:#e94560;--accent2:#0f3460;--green:#2ecc71;--yellow:#f1c40f;--radius:12px}
*{margin:0;padding:0;box-sizing:border-box}
body{font-family:system-ui,sans-serif;background:var(--bg);color:#e0e0e0;padding:16px;min-height:100vh}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:12px;max-width:900px;margin:0 auto}
.full{grid-column:1/-1}
.card{background:var(--card);border-radius:var(--radius);padding:14px;border:1px solid rgba(255,255,255,.05)}
.card h3{font-size:13px;text-transform:uppercase;letter-spacing:1px;color:#888;margin-bottom:8px}
.cam-wrap{position:relative;background:#000;border-radius:8px;overflow:hidden;aspect-ratio:4/3}
.cam-wrap img{width:100%;height:100%;object-fit:cover;display:block}
.cam-overlay{position:absolute;top:8px;left:8px;right:8px;display:flex;justify-content:space-between;pointer-events:none}
.cam-overlay span{background:rgba(0,0,0,.7);padding:3px 8px;border-radius:6px;font-size:12px;backdrop-filter:blur(4px)}
.sensor-row{display:flex;gap:8px;flex-wrap:wrap}
.sensor-item{flex:1;min-width:80px;background:rgba(255,255,255,.04);border-radius:8px;padding:10px;text-align:center}
.sensor-item .val{font-size:22px;font-weight:700;margin:2px 0}
.sensor-item .label{font-size:11px;color:#888}
.door-indicator{display:inline-flex;align-items:center;gap:8px;padding:8px 16px;border-radius:8px;font-weight:700;font-size:18px}
.door-closed{background:rgba(231,76,60,.2);color:#e74c3c}
.door-open{background:rgba(46,204,113,.2);color:var(--green)}
.dot{width:10px;height:10px;border-radius:50%;display:inline-block}
.dot-green{background:var(--green);box-shadow:0 0 8px var(--green)}
.dot-red{background:#e74c3c;box-shadow:0 0 8px #e74c3c}
.dot-yellow{background:var(--yellow);box-shadow:0 0 8px var(--yellow)}
.btn{padding:8px 16px;border:none;border-radius:8px;background:var(--accent2);color:#fff;font-size:14px;cursor:pointer;margin:2px;transition:filter .2s}
.btn:hover{filter:brightness(1.2)}
.btn-accent{background:var(--accent)}
.btn-group{display:flex;gap:4px;flex-wrap:wrap;justify-content:center;margin-top:8px}
.det-log{max-height:120px;overflow-y:auto;font-size:12px;text-align:left}
.det-log::-webkit-scrollbar{width:4px}
.det-log::-webkit-scrollbar-thumb{background:var(--accent2);border-radius:2px}
.det-log div{padding:3px 0;border-bottom:1px solid rgba(255,255,255,.04)}
.det-log .time{color:#888;margin-right:6px}
.status-bar{display:flex;justify-content:space-between;align-items:center;font-size:13px}
@media(max-width:600px){.grid{grid-template-columns:1fr}}
</style>
</head>
<body>
<div class="grid">
  <div class="card full">
    <div class="status-bar">
      <span><strong style="color:var(--accent)">Cenicero</strong> <span id="ip"></span></span>
      <span id="wifiStatus"><span class="dot dot-yellow"></span> conectando...</span>
    </div>
  </div>

  <div class="card full">
    <h3>Camera</h3>
    <div class="cam-wrap">
      <img id="cv" src="/photo">
      <div class="cam-overlay">
        <span id="detCount">0 detecciones</span>
        <span id="fps">1 fps</span>
      </div>
    </div>
    <div class="btn-group">
      <button class="btn" onclick="fetch('/detect')">Detectar ahora</button>
      <button class="btn" id="flashBtn" onclick="toggleFlash()">Flash</button>
    </div>
  </div>

  <div class="card">
    <h3>Sensor</h3>
    <div class="sensor-row">
      <div class="sensor-item"><div class="label">Temperatura</div><div class="val" id="t">--</div><div class="label">°C</div></div>
      <div class="sensor-item"><div class="label">Humedad</div><div class="val" id="h">--</div><div class="label">%</div></div>
      <div class="sensor-item"><div class="label">Distancia</div><div class="val" id="d">--</div><div class="label">cm</div></div>
      <div class="sensor-item"><div class="label">Humo</div><div class="val" id="s">--</div><div class="label"></div></div>
    </div>
  </div>

  <div class="card">
    <h3>Puerta</h3>
    <div style="text-align:center;padding:8px 0">
      <div id="doorIndicator" class="door-indicator door-closed"><span class="dot dot-red"></span> Cerrada</div>
    </div>
    <div class="btn-group">
      <button class="btn btn-accent" onclick="fetch('http://172.20.10.8/servo/open')">Abrir</button>
      <button class="btn" onclick="fetch('http://172.20.10.8/servo/close')">Cerrar</button>
    </div>
  </div>

    <div class="card full">
      <h3>Detecciones</h3>
      <div id="detStatus" style="font-size:14px;margin-bottom:6px">---</div>
      <div id="detLog" class="det-log"></div>
    </div>
    <img id="srvTrig" style="display:none">
</div>

<script>
var flashOn=false;
document.getElementById('ip').textContent=location.hostname;
var camEl=document.getElementById('cv');
var camRetries=0;

function refreshCam(){
  var t=Date.now();
  camEl.src='/photo?t='+t;
}
camEl.onerror=function(){
  camRetries++;
  if(camRetries<5) setTimeout(refreshCam,500);
};
camEl.onload=function(){camRetries=0};
refreshCam();
setInterval(refreshCam,2000);

async function toggleFlash(){
  try{
    var r=await fetch('/flash');
    var t=await r.text();
    flashOn=t.includes('On');
    document.getElementById('flashBtn').style.background=flashOn?'var(--accent)':'var(--accent2)';
  }catch(e){}
}

async function updateSensors(){
  try{
    var r=await fetch('http://172.20.10.8/data');
    var d=await r.json();
    document.getElementById('t').textContent=d.temperature.toFixed(1);
    document.getElementById('h').textContent=d.humidity.toFixed(1);
    document.getElementById('d').textContent=d.distance.toFixed(1);
    var smokeEl=document.getElementById('s');
    var smoke=d.smokeDetected;
    smokeEl.textContent=smoke?'SI':'NO';
    smokeEl.style.color=smoke?'var(--accent)':'var(--green)';
    var di=document.getElementById('doorIndicator');
    if(d.doorOpen){
      di.className='door-indicator door-open';
      di.innerHTML='<span class="dot dot-green"></span> Abierta';
    }else{
      di.className='door-indicator door-closed';
      di.innerHTML='<span class="dot dot-red"></span> Cerrada';
    }
  }catch(e){}
}

var detLog=[];
async function updateDetStatus(){
  try{
    var r=await fetch('/detstatus');
    var t=await r.text();
    document.getElementById('detStatus').textContent=t;
    if(t.includes('detecciones')||t.includes('ABRIENDO')){
      detLog.unshift({time:new Date().toLocaleTimeString(),msg:t});
      if(detLog.length>20) detLog.pop();
      var logEl=document.getElementById('detLog');
      logEl.innerHTML=detLog.map(function(e){return '<div><span class=time>'+e.time+'</span>'+e.msg+'</div>'}).join('');
    }
  }catch(e){}
}

async function pollServoTrigger(){
  try{
    var r=await fetch('/servotrigger');
    var t=await r.text();
    if(t=='1') document.getElementById('srvTrig').src='http://172.20.10.8/servo/open';
  }catch(e){}
}

setInterval(updateSensors,2000);updateSensors();
setInterval(updateDetStatus,2000);updateDetStatus();
setInterval(pollServoTrigger,2000);pollServoTrigger();
document.getElementById('wifiStatus').innerHTML='<span class="dot dot-green"></span> '+location.hostname;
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
          WiFiClient srvClient;
          if (srvClient.connect("172.20.10.8", 80, 1000)) {
            srvClient.print("GET /servo/open HTTP/1.1\r\nHost: 172.20.10.8\r\nConnection: close\r\n\r\n");
            srvClient.stop();
          }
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
