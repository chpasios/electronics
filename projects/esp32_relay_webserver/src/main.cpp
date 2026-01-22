#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <AceButton.h>
#include <EEPROM.h>

using namespace ace_button;

// =======================
// 2. Pins / states
// =======================
const int relayPins[] = {23, 19, 18, 5};
const int buttonPins[] = {13, 12, 14, 27};
const int numRelays = 4;
bool relayStates[numRelays] = {false, false, false, false};

// =======================
// 3. EEPROM + LED
// =======================
const int eepromLed = 2;
const int EEPROM_SIZE = 64;
const int EEPROM_FLAG_ADDR = 0;
const int EEPROM_STATE_ADDR = 1;
bool eepromRestoreFlag = false;

// =======================
// 4. AceButton objects
// =======================
ButtonConfig buttonConfigs[numRelays];

AceButton btn0(&buttonConfigs[0]);
AceButton btn1(&buttonConfigs[1]);
AceButton btn2(&buttonConfigs[2]);
AceButton btn3(&buttonConfigs[3]);
AceButton *buttons[numRelays] = {&btn0, &btn1, &btn2, &btn3};

// =======================
// 5. Web server + WiFi (DHCP only)
// =======================
WebServer server(80);
bool serverStarted = false;

// DHCP only (no static IP)
static const bool USE_STATIC_IP = false;

// Kept for reference only (used only if USE_STATIC_IP=true)
IPAddress local_IP(192, 168, 1, 100);
IPAddress gateway(192, 168, 1, 1);
IPAddress subnet(255, 255, 255, 0);
IPAddress dns1(8, 8, 8, 8);
IPAddress dns2(1, 1, 1, 1);

// Set your WiFi credentials
const char *ssid = "wifi_name";
const char *password = "wifi_password";

// WiFi timeout (ms) to avoid getting stuck
static const unsigned long WIFI_TIMEOUT_MS = 20000;

// =======================
// EEPROM helper functions
// =======================
void saveRelayStates()
{
  for (int i = 0; i < numRelays; i++)
  {
    EEPROM.write(EEPROM_STATE_ADDR + i, relayStates[i]);
  }
  EEPROM.commit();
}

void loadRelayStates()
{
  for (int i = 0; i < numRelays; i++)
  {
    relayStates[i] = EEPROM.read(EEPROM_STATE_ADDR + i);
  }
}

void saveRestoreFlag()
{
  EEPROM.write(EEPROM_FLAG_ADDR, eepromRestoreFlag);
  EEPROM.commit();
}

void loadRestoreFlag()
{
  eepromRestoreFlag = EEPROM.read(EEPROM_FLAG_ADDR);
}

// =======================
// Relay apply (active LOW)
// =======================
void applyRelayPin(int i)
{
  // relayStates[i] == true => ON => LOW
  digitalWrite(relayPins[i], relayStates[i] ? LOW : HIGH);
}

// =======================
// Helpers: print URL or offline message
// =======================
void printWebInfo()
{
  Serial.println();
  if (WiFi.status() == WL_CONNECTED)
  {
    IPAddress ip = WiFi.localIP();
    Serial.print("ESP IP: ");
    Serial.println(ip);

    Serial.print("Open in browser: http://");
    Serial.print(ip);
    Serial.println("/");

    Serial.print("Status endpoint: http://");
    Serial.print(ip);
    Serial.println("/status");
  }
  else
  {
    Serial.println("Web UI: NOT AVAILABLE (WiFi not connected)");
  }
  Serial.println();
}

// =======================
// Web handlers
// =======================
String buildStatusJson()
{
  String json = "{";
  for (int i = 0; i < numRelays; i++)
  {
    json += "\"relay" + String(i) + "\":" + String(relayStates[i] ? "true" : "false");
    json += ",";
  }
  json += "\"eeprom\":" + String(eepromRestoreFlag ? "true" : "false");
  json += "}";
  return json;
}

void handleStatus()
{
  server.send(200, "application/json", buildStatusJson());
}

void handleToggle()
{
  int relay = server.arg("relay").toInt();
  if (relay >= 0 && relay < numRelays)
  {
    relayStates[relay] = !relayStates[relay];
    applyRelayPin(relay);

    if (eepromRestoreFlag)
      saveRelayStates();
  }
  handleStatus();
}

void handleAllOff()
{
  for (int i = 0; i < numRelays; i++)
  {
    relayStates[i] = false;
    digitalWrite(relayPins[i], HIGH);
  }

  if (eepromRestoreFlag)
    saveRelayStates();

  handleStatus();
}

void handleEEPROMFlag()
{
  eepromRestoreFlag = !eepromRestoreFlag;
  saveRestoreFlag();

  if (eepromRestoreFlag)
    saveRelayStates();

  handleStatus();
}

const char INDEX_HTML[] PROGMEM = R"HTML(
<!doctype html>
<html lang="el">
<head>
  <meta charset="utf-8"/>
  <meta name="viewport" content="width=device-width, initial-scale=1"/>
  <title>ESP32 Home Automation</title>
  <link href="https://cdn.jsdelivr.net/npm/bootstrap@5.3.3/dist/css/bootstrap.min.css" rel="stylesheet">
</head>
<body class="bg-light">
  <div class="container py-4">
    <h3 class="mb-3">ESP32 Home Automation Dashboard</h3>

    <div class="row g-2 mb-3">
      <div class="col-12 col-md-6 col-lg-3">
        <button id="b0" class="btn btn-secondary w-100" onclick="toggleRelay(0)">Relay 1</button>
      </div>
      <div class="col-12 col-md-6 col-lg-3">
        <button id="b1" class="btn btn-secondary w-100" onclick="toggleRelay(1)">Relay 2</button>
      </div>
      <div class="col-12 col-md-6 col-lg-3">
        <button id="b2" class="btn btn-secondary w-100" onclick="toggleRelay(2)">Relay 3</button>
      </div>
      <div class="col-12 col-md-6 col-lg-3">
        <button id="b3" class="btn btn-secondary w-100" onclick="toggleRelay(3)">Relay 4</button>
      </div>
    </div>

    <button class="btn btn-danger w-100 mb-3" onclick="allOff()">ALL OFF</button>

    <div class="card mb-3">
      <div class="card-body d-flex align-items-center justify-content-between">
        <div>
          <div class="fw-bold">EEPROM Restore</div>
          <div class="text-muted small">Relay state save/restore</div>
        </div>
        <div class="form-check form-switch">
          <input class="form-check-input" type="checkbox" role="switch" id="eepromSwitch" onchange="toggleEEPROM()">
        </div>
      </div>
    </div>

    <div class="card">
      <div class="card-body">
        <div><strong>Status:</strong> <span id="statusText">Loading...</span></div>
        <div class="text-muted small">Auto refresh every 1s</div>
      </div>
    </div>
  </div>

<script>
async function refreshStatus() {
  try {
    const r = await fetch('/status');
    const s = await r.json();

    for (let i=0;i<4;i++){
      const btn = document.getElementById('b'+i);
      const on = s['relay'+i] === true;
      btn.className = 'btn w-100 ' + (on ? 'btn-success' : 'btn-secondary');
      btn.textContent = 'Relay ' + (i+1) + (on ? ' (ON)' : ' (OFF)');
    }

    const sw = document.getElementById('eepromSwitch');
    sw.checked = (s.eeprom === true);

    document.getElementById('statusText').textContent =
      `R1=${s.relay0} R2=${s.relay1} R3=${s.relay2} R4=${s.relay3} | EEPROM=${s.eeprom}`;
  } catch (e) {
    document.getElementById('statusText').textContent = 'Offline (no WiFi)';
  }
}

async function toggleRelay(i){
  await fetch('/toggle?relay=' + i);
  await refreshStatus();
}

async function allOff(){
  await fetch('/alloff');
  await refreshStatus();
}

async function toggleEEPROM(){
  await fetch('/eepromflag');
  await refreshStatus();
}

setInterval(refreshStatus, 1000);
refreshStatus();
</script>
</body>
</html>
)HTML";

void handleRoot()
{
  server.send(200, "text/html", INDEX_HTML);
}

// =======================
// Push buttons logic (AceButton)
// Momentary push button: toggle on RELEASED
// =======================
void onButtonEvent(AceButton *btn, uint8_t eventType, uint8_t /*buttonState*/)
{
  if (eventType != AceButton::kEventReleased)
    return;

  uint8_t pin = btn->getPin();
  for (int i = 0; i < numRelays; i++)
  {
    if (buttonPins[i] == pin)
    {
      relayStates[i] = !relayStates[i];
      applyRelayPin(i);
      if (eepromRestoreFlag)
        saveRelayStates();
      break;
    }
  }
}

// =======================
// setup()
// =======================
void setup()
{
  // Use 115200 baud (matches your monitor)
  Serial.begin(115200);
  delay(200);

  Serial.println();
  Serial.println("=== BOOT ===");
  Serial.println("Starting...");

  EEPROM.begin(EEPROM_SIZE);
  loadRestoreFlag();
  if (eepromRestoreFlag)
    loadRelayStates();

  // 1) Initialize relays BEFORE WiFi (so they always work)
  for (int i = 0; i < numRelays; i++)
  {
    pinMode(relayPins[i], OUTPUT);
    applyRelayPin(i);
  }

  // 2) Initialize buttons BEFORE WiFi
  for (int i = 0; i < numRelays; i++)
  {
    pinMode(buttonPins[i], INPUT_PULLUP);
    buttons[i]->init(buttonPins[i]);
    buttonConfigs[i].setEventHandler(onButtonEvent);
  }

  // LED indicator
  pinMode(eepromLed, OUTPUT);
  digitalWrite(eepromLed, eepromRestoreFlag);

  // Web routes (always defined)
  server.on("/", handleRoot);
  server.on("/toggle", handleToggle);
  server.on("/status", handleStatus);
  server.on("/alloff", handleAllOff);
  server.on("/eepromflag", handleEEPROMFlag);

  // 3) WiFi connect attempt with timeout (DHCP default)
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.persistent(true);

  if (USE_STATIC_IP)
  {
    // If you ever switch to static IP, also set DNS
    WiFi.config(local_IP, gateway, subnet, dns1, dns2);
  }

  WiFi.begin(ssid, password);

  Serial.print("Connecting to WiFi");
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < WIFI_TIMEOUT_MS)
  {
    delay(300);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED)
  {
    Serial.println("\nConnected!");
    server.begin();
    serverStarted = true;
    Serial.println("Web Server started");
    printWebInfo();
  }
  else
  {
    Serial.println("\nWiFi FAILED - running OFFLINE (buttons only).");
    serverStarted = false;
    printWebInfo();
  }
}

// =======================
// loop()
// =======================
void loop()
{
  // Only handle web clients if server is running
  if (serverStarted)
  {
    server.handleClient();
  }

  for (uint8_t i = 0; i < numRelays; i++)
  {
    buttons[i]->check();
  }

  digitalWrite(eepromLed, eepromRestoreFlag);
}
