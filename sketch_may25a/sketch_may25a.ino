#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h>
#include <ESPmDNS.h>
#include <NewPing.h>

const char* ssid = "M..";
const char* password = "elma.armutt";

#define TRIGGER_PIN 5
#define ECHO_PIN 18
#define MAX_DISTANCE 70
#define DETECTION_THRESHOLD 65
#define MOTOR_TUR_MS 770 // 0.77 saniyede bir tur

NewPing sonar(TRIGGER_PIN, ECHO_PIN, MAX_DISTANCE);

WebServer server(80);
WebSocketsServer webSocket = WebSocketsServer(81);

unsigned long lastPingTime = 0;
unsigned long pingInterval = MOTOR_TUR_MS / 11; // ≈ 70 ms aralık
int currentAngle = 0;
const int angleStep = 32; // 11 ölçüm/tur: 360 / 11 ≈ 32°

const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <title>ESP32 LIDAR</title>
  <style>
    body { background: black; color: lime; font-family: monospace; text-align:center;}
    canvas { background: #111; margin-top: 20px; }
  </style>
</head>
<body>
  <h1>ESP32 Basit LIDAR</h1>
  <canvas id="radar" width="400" height="400"></canvas>

<script>
const canvas = document.getElementById('radar');
const ctx = canvas.getContext('2d');
const centerX = canvas.width/2;
const centerY = canvas.height/2;
const maxRadius = 180;
const maxDistance = 70;
const stepDegree = 32;

let points = [];

function drawRadarBackground(){
  ctx.strokeStyle = '#0f0';
  ctx.lineWidth = 1;
  for(let r=40;r<=maxRadius;r+=40){
    ctx.beginPath();
    ctx.arc(centerX, centerY, r, 0, 2*Math.PI);
    ctx.stroke();
  }
  for(let angle=0;angle<360;angle+=90){
    let rad = angle*Math.PI/180;
    ctx.beginPath();
    ctx.moveTo(centerX, centerY);
    ctx.lineTo(centerX + maxRadius*Math.cos(rad), centerY + maxRadius*Math.sin(rad));
    ctx.stroke();
  }
}

function drawPoints(){
  ctx.clearRect(0, 0, canvas.width, canvas.height);
  drawRadarBackground();
  
  let now = Date.now();
  points = points.filter(p => now - p.time < 5000);
  
  for(let p of points){
    let age = now - p.time;
    let alpha = 1 - (age / 5000);

    let radius = (p.distance/maxDistance)*maxRadius;
    let rad = p.angle * Math.PI / 180;
    let x = centerX + radius * Math.cos(rad);
    let y = centerY + radius * Math.sin(rad);

    ctx.fillStyle = `rgba(0,255,0,${alpha})`;
    ctx.beginPath();
    ctx.arc(x, y, 5, 0, 2*Math.PI);
    ctx.fill();
  }
}

setInterval(drawPoints, 100);

const ws = new WebSocket('ws://' + location.hostname + ':81');

ws.onmessage = event => {
  try{
    let data = JSON.parse(event.data);
    let distance = parseFloat(data.d);
    let angle = parseInt(data.a);

    if(isNaN(distance) || isNaN(angle)) return;
    if(distance <= 0 || distance > maxDistance) return;

    points.push({
      angle: angle,
      distance: distance,
      time: Date.now()
    });
  } catch(e){
    console.error('WS error:', e);
  }
};
</script>

</body>
</html>
)rawliteral";

void handleRoot() {
  server.send_P(200, "text/html", index_html);
}

void notifyClients(float distance, int angle){
  if(distance > 0 && distance <= DETECTION_THRESHOLD){
    String json = "{\"d\":" + String(distance, 1) + ",\"a\":" + String(angle) + "}";
    webSocket.broadcastTXT(json);
  }
}

void setup() {
  Serial.begin(115200);

  WiFi.begin(ssid, password);
  Serial.print("WiFi bağlanıyor");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("");
  Serial.print("WiFi Bağlandı, IP: ");
  Serial.println(WiFi.localIP());

  if (!MDNS.begin("esp32lidar")) {
    Serial.println("MDNS başlatılamadı");
  }

  server.on("/", handleRoot);
  server.begin();

  webSocket.begin();
  webSocket.onEvent([](uint8_t num, WStype_t type, uint8_t * payload, size_t length){
    // WebSocket olayı kullanılmıyor
  });

  Serial.println("Hazır");
}

void loop() {
  server.handleClient();
  webSocket.loop();

  unsigned long now = millis();
  if (now - lastPingTime >= pingInterval) {
    lastPingTime = now;

    float distance = sonar.ping_cm();
    if(distance == 0 || distance > MAX_DISTANCE){
      distance = MAX_DISTANCE + 1;
    }

    notifyClients(distance, currentAngle);
    currentAngle += angleStep;
    if(currentAngle >= 360){
      currentAngle = 0;
    }
  }
}
