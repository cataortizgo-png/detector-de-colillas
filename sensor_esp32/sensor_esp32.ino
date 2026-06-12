#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <DHT.h>
#include <ESP32Servo.h>
#include <Adafruit_NeoPixel.h>

// WiFi
const char *ssids[] = {"iPhone Chikawa", "JCOA 2,4ghz"};
const char *passwords[] = {"maiteteamo", "Pepe1606"};
const int wifi_count = 2;

// Pins
#define DHT_PIN 14
#define DHT_TYPE DHT11
#define TRIG_PIN 13
#define ECHO_PIN 15
#define MQ2_PIN 26
#define SERVO_PIN 16
#define LED_PIN 17
#define LED_COUNT 16

// Objects
DHT dht(DHT_PIN, DHT_TYPE);
Servo servo;
Adafruit_NeoPixel ring(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
WebServer server(80);

// State
int servoAngle = 0;
float temperature = 0, humidity = 0;
float distance = 0;
bool smokeDetected = false;
bool doorOpen = false;
unsigned long doorOpenTime = 0;
const unsigned long DOOR_AUTO_CLOSE_MS = 2000;

void connectWiFi() {
  for (int i = 0; i < wifi_count; i++) {
    Serial.printf("Trying WiFi: %s\n", ssids[i]);
    WiFi.begin(ssids[i], passwords[i]);
    for (int t = 0; t < 30; t++) {
      if (WiFi.status() == WL_CONNECTED) {
        Serial.printf("\nConnected! IP: %s\n", WiFi.localIP().toString().c_str());
        return;
      }
      delay(500); Serial.print(".");
    }
    Serial.println(" FAILED");
    WiFi.disconnect();
  }
}

void readSensors() {
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  if (!isnan(h) && !isnan(t)) { humidity = h; temperature = t; }

  digitalWrite(TRIG_PIN, LOW); delayMicroseconds(2);
  digitalWrite(TRIG_PIN, HIGH); delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  long dur = pulseIn(ECHO_PIN, HIGH, 30000);
  if (dur > 0) distance = dur * 0.034 / 2;

  smokeDetected = !digitalRead(MQ2_PIN);
}

void updateLEDRing() {
  int lit = map(constrain(distance, 5, 30), 5, 30, LED_COUNT, 0);
  lit = constrain(lit, 0, LED_COUNT);
  ring.clear();
  for (int i = 0; i < LED_COUNT; i++) {
    if (i < lit) {
      uint32_t color = ring.Color(0, 255, 0);
      if (i < LED_COUNT * 0.3) color = ring.Color(255, 0, 0);
      else if (i < LED_COUNT * 0.6) color = ring.Color(255, 255, 0);
      ring.setPixelColor(i, color);
    }
  }
  ring.show();
}

void openDoor() {
  servo.attach(SERVO_PIN, 500, 2400);
  servoAngle = 90;
  doorOpen = true;
  doorOpenTime = millis();
  servo.write(servoAngle);
}

void closeDoor() {
  servo.attach(SERVO_PIN, 500, 2400);
  servoAngle = 0;
  doorOpen = false;
  servo.write(servoAngle);
}

void handleRoot() {
  String html = R"rawliteral(
<!DOCTYPE html><html lang="es">
<head>
  <meta charset="UTF-8"><meta name="viewport" content="width=device-width,initial-scale=1.0">
  <title>Sensores ESP32</title>
  <style>
    *{box-sizing:border-box;margin:0;padding:0;font-family:system-ui,sans-serif}
    body{background:#080b11;color:#f3f4f6;display:flex;flex-direction:column;align-items:center;padding:2rem;min-height:100vh}
    h1{font-size:2rem;margin-bottom:2rem;background:linear-gradient(135deg,#fff,#00f0ff);-webkit-background-clip:text;-webkit-text-fill-color:transparent}
    .grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(200px,1fr));gap:1rem;width:100%;max-width:800px}
    .card{background:rgba(17,24,39,0.7);backdrop-filter:blur(12px);border:1px solid rgba(255,255,255,0.08);border-radius:16px;padding:1.5rem;text-align:center}
    .value{font-size:2.5rem;font-weight:800;margin:0.5rem 0;font-variant-numeric:tabular-nums}
    .label{color:#9ca3af;font-size:0.9rem}
    .unit{color:#00f0ff;font-size:1rem}
    .badge{padding:0.3rem 0.8rem;border-radius:99px;font-size:0.85rem;font-weight:600;display:inline-block}
    .badge.on{background:rgba(16,185,129,0.15);color:#10b981}
    .badge.off{background:rgba(239,68,68,0.15);color:#ef4444}
    .btn{background:linear-gradient(135deg,#00f0ff,#00bcff);color:#000;border:none;padding:0.8rem 1.5rem;border-radius:12px;font-weight:600;font-size:1rem;cursor:pointer;margin:0.5rem;transition:all 0.2s}
    .btn:hover{box-shadow:0 0 20px rgba(0,240,255,0.5);transform:translateY(-2px)}
    .btn.danger{background:linear-gradient(135deg,#ff4444,#ff0000)}
    .led-ring{width:120px;height:120px;border-radius:50%;margin:0.5rem auto;display:flex;align-items:center;justify-content:center;font-size:1.5rem;font-weight:800}
  </style>
</head><body>
  <h1>Contenedor Inteligente</h1>
  <div class="grid">
    <div class="card"><div class="label">Temperatura</div><div class="value" id="temp">--</div><div class="unit">°C</div></div>
    <div class="card"><div class="label">Humedad</div><div class="value" id="hum">--</div><div class="unit">%</div></div>
    <div class="card"><div class="label">Nivel Llenado</div><div class="value" id="dist">--</div><div class="unit">cm</div></div>
    <div class="card"><div class="label">Humo/Gas</div><div id="smoke" style="font-size:2rem;margin:0.5rem 0">--</div></div>
  </div>
  <div style="margin-top:1.5rem;display:flex;gap:1rem;flex-wrap:wrap;justify-content:center">
    <button class="btn" onclick="fetch('/servo/open')">Abrir Compuerta</button>
    <button class="btn danger" onclick="fetch('/servo/close')">Cerrar Compuerta</button>
  </div>
  <div style="margin-top:1rem;display:flex;gap:0.5rem;align-items:center">
    <span class="badge" id="door">--</span>
  </div>
  <p style="margin-top:2rem;color:#4b5563;font-size:0.8rem">ESP32 Sensores | IP: )rawliteral";
  html += WiFi.localIP().toString();
  html += R"rawliteral(</p>
  <script>
    async function update(){
      try{
        const d=await(await fetch('/data')).json();
        document.getElementById('temp').textContent=d.temperature.toFixed(1);
        document.getElementById('hum').textContent=d.humidity.toFixed(1);
        document.getElementById('dist').textContent=d.distance.toFixed(1);
        document.getElementById('smoke').textContent=d.smokeDetected?'🔥 SÍ':'✅ NO';
        document.getElementById('smoke').style.color=d.smokeDetected?'#ef4444':'#10b981';
        document.getElementById('door').textContent=d.doorOpen?'🚪 Abierta':'🚪 Cerrada';
        document.getElementById('door').className='badge '+(d.doorOpen?'on':'off');
      }catch(e){}
    }
    setInterval(update,2000);update();
  </script>
</body></html>
)rawliteral";
  server.send(200, "text/html", html);
}

void handleData() {
  readSensors();
  String json = "{\"temperature\":";
  json += String(temperature, 1);
  json += ",\"humidity\":";
  json += String(humidity, 1);
  json += ",\"distance\":";
  json += String(distance, 1);
  json += ",\"smokeDetected\":";
  json += smokeDetected ? "true" : "false";
  json += ",\"doorOpen\":";
  json += doorOpen ? "true" : "false";
  json += ",\"servoAngle\":";
  json += String(servoAngle);
  json += ",\"ledCount\":";
  json += String(LED_COUNT);
  json += "}";
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", json);
}

void handleServoOpen() {
  openDoor();
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", "{\"status\":\"open\",\"angle\":90}");
}

void handleServoClose() {
  closeDoor();
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", "{\"status\":\"closed\",\"angle\":0}");
}

void handleServoSet() {
  if (server.hasArg("angle")) {
    int angle = server.arg("angle").toInt();
    angle = constrain(angle, 0, 180);
    servo.write(angle);
    servoAngle = angle;
    doorOpen = (angle >= 45);
    server.send(200, "application/json", "{\"status\":\"ok\",\"angle\":" + String(angle) + "}");
  } else {
    server.send(400, "application/json", "{\"error\":\"missing angle\"}");
  }
}

void setup() {
  Serial.begin(115200);
  Serial.println("\n--- ESP32 Sensor Hub ---");

  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  pinMode(MQ2_PIN, INPUT);
  dht.begin();

  servo.setPeriodHertz(50);
  servo.attach(SERVO_PIN, 500, 2400);
  servo.write(0);

  ring.begin();
  ring.setBrightness(50);
  ring.show();

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  connectWiFi();

  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/servo/open", HTTP_ANY, handleServoOpen);
  server.on("/servo/close", HTTP_ANY, handleServoClose);
  server.on("/servo", handleServoSet);
  server.on("/servotest", []() {
    openDoor();
    delay(1000);
    closeDoor();
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(200, "text/plain", "servo test done");
  });
  server.begin();
  Serial.println("Server started!");
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect();
    connectWiFi();
  }
  if (doorOpen && millis() - doorOpenTime > DOOR_AUTO_CLOSE_MS) {
    closeDoor();
  }
  static unsigned long lastRead = 0;
  if (millis() - lastRead > 2000) {
    lastRead = millis();
    readSensors();
    updateLEDRing();
  }
  server.handleClient();
  delay(2);
}
