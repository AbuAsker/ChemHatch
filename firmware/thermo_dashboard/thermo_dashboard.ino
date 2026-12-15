/*
  ESP32 + MAX6675 (K-Type) + Relay  —  Web Dashboard (Bilingual: AR/EN)
  ----------------------------------------------------------------------
  المكتبات المطلوبة:
    - "MAX6675 library" من Adafruit (من Library Manager)
    - باقي المكتبات (WiFi, WebServer, ESPmDNS, Preferences) مدمجة مع ESP32 Arduino Core
  اللوحة: ESP32 Dev Module  |  Core: esp32 by Espressif 3.x (أو 2.0.x)

  الواجهة:  http://<IP>/   أو   http://esp32-thermo.local/
*/

#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include "max6675.h"

// ====================== إعدادات الشبكة ======================
#define USE_STATION_MODE  false

const char* STA_SSID = "YOUR_WIFI_NAME";
const char* STA_PASS = "YOUR_WIFI_PASSWORD";

const char* AP_SSID  = "ESP32-Thermo";
const char* AP_PASS  = "12345678";

const char* HOST_NAME = "esp32-thermo";

// ====================== الأطراف (Pinout) ======================
const int thermoDO  = 19;   // SO / MISO
const int thermoCS  = 5;
const int thermoCLK = 18;
const int RELAY_PIN = 13;

#define RELAY_ACTIVE_LOW  true

// Hard safety ceiling (C). Heater is forced OFF at or above this value, in any mode.
// Set it from your incubator manual before use. 60 C is a placeholder.
const float MAX_SAFE_TEMP_C = 60.0f;

MAX6675 thermocouple(thermoCLK, thermoCS, thermoDO);
WebServer server(80);
Preferences prefs;

// ====================== حالة النظام ======================
float tempC = NAN;
float tempF = NAN;
bool  sensorOk = false;

bool  relayOn   = false;
bool  autoMode  = false;       // false = يدوي ، true = تلقائي
float targetC   = 60.0;        // درجة الحرارة المستهدفة
float hystC     = 2.0;         // هامش التذبذب (Hysteresis)
bool  onBelow   = true;        // true: الريلاي ON عندما الحرارة أقل من الهدف

unsigned long lastRead = 0;
const unsigned long READ_INTERVAL = 500;

// ====================== صفحة الواجهة (HTML) ======================
const char INDEX_HTML[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="ar" dir="rtl" id="htmlRoot">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>نظام التحكم الحراري | Thermal Control System</title>
<style>
  :root{--bg:#f3f5f9;--card:#fff;--text:#1d2433;--muted:#6b7488;--accent:#2563eb;--on:#16a34a;--off:#9ca3af;--bad:#dc2626;--bd:#e3e7ef}
  @media (prefers-color-scheme:dark){:root{--bg:#0f1420;--card:#192032;--text:#e8ecf5;--muted:#93a0b8;--accent:#4f8cff;--bd:#27304a}}
  *{box-sizing:border-box}
  body{margin:0;font-family:Tahoma,Arial,sans-serif;background:var(--bg);color:var(--text)}
  header{padding:16px 20px;display:flex;justify-content:space-between;align-items:center}
  h1{font-size:1.15rem;margin:0}
  .header-actions{display:flex;align-items:center;gap:12px}
  .lang-btn{background:var(--bg);border:1px solid var(--bd);color:var(--text);padding:6px 12px;border-radius:8px;cursor:pointer;font-weight:bold;font-size:0.85rem}
  .dot{display:inline-block;width:10px;height:10px;border-radius:50%;background:var(--off);margin-inline-start:6px}
  .dot.live{background:var(--on)}
  .wrap{max-width:900px;margin:0 auto;padding:0 14px 30px;display:grid;gap:14px;grid-template-columns:repeat(auto-fit,minmax(280px,1fr))}
  .card{background:var(--card);border:1px solid var(--bd);border-radius:14px;padding:18px}
  .card h2{font-size:.95rem;color:var(--muted);margin:0 0 12px;font-weight:600}
  .big{font-size:3rem;font-weight:700;line-height:1;direction:ltr;text-align:center}
  .sub{text-align:center;color:var(--muted);margin-top:8px;direction:ltr}
  .row{display:flex;justify-content:space-between;align-items:center;gap:10px;margin:10px 0}
  label{font-size:.9rem}
  input,select{width:130px;padding:8px;border-radius:8px;border:1px solid var(--bd);background:var(--bg);color:var(--text);font-size:0.95rem}
  button.action-btn{border:0;border-radius:10px;padding:12px 16px;font-size:1rem;cursor:pointer;background:var(--accent);color:#fff;width:100%}
  button.sec{background:var(--bg);color:var(--text);border:1px solid var(--bd);padding:10px;border-radius:8px;cursor:pointer}
  button:disabled{opacity:.45;cursor:not-allowed}
  .badge{display:inline-block;padding:6px 14px;border-radius:20px;font-weight:700;color:#fff;background:var(--off)}
  .badge.on{background:var(--on)}
  .seg{display:grid;grid-template-columns:1fr 1fr;gap:8px}
  .seg button.active{background:var(--accent);color:#fff}
  .err{color:var(--bad);text-align:center;font-weight:700}
  small{color:var(--muted)}
</style>
</head>
<body>
<header>
  <h1 id="t_title">🌡️ نظام التحكم الحراري</h1>
  <div class="header-actions">
    <button class="lang-btn" onclick="toggleLang()" id="langBtn">English</button>
    <span><small id="conn">غير متصل</small><span class="dot" id="dot"></span></span>
  </div>
</header>

<div class="wrap">
  <div class="card">
    <h2 id="t_currentTemp">درجة الحرارة الحالية</h2>
    <div class="big" id="c">--</div>
    <div class="sub" id="f">--</div>
    <div class="err" id="err" style="display:none">⚠ الحساس غير متصل أو به عطل</div>
  </div>

  <div class="card">
    <h2 id="t_relayState">حالة الريلاي (GPIO 13)</h2>
    <div class="row"><span id="t_currState">الحالة الحالية</span><span class="badge" id="rstate">--</span></div>
    <button class="action-btn" id="rbtn" onclick="toggleRelay()">تبديل الريلاي</button>
    <small id="rhint"></small>
  </div>

  <div class="card">
    <h2 id="t_controlMode">وضع التشغيل</h2>
    <div class="seg">
      <button class="sec" id="mManual" onclick="setMode('manual')">يدوي</button>
      <button class="sec" id="mAuto" onclick="setMode('auto')">تلقائي</button>
    </div>
  </div>

  <div class="card">
    <h2 id="t_autoSettings">إعدادات الوضع التلقائي</h2>
    <div class="row"><label id="t_targetTemp">الحرارة المستهدفة (°C)</label><input type="number" step="0.5" id="target"></div>
    <div class="row"><label id="t_hysteresis">هامش التذبذب (±°C)</label><input type="number" step="0.5" min="0" id="hyst"></div>
    <div class="row"><label id="t_relayLogic">الريلاي ON عندما الحرارة</label>
      <select id="logic">
        <option value="below" id="opt_below">أقل من الهدف</option>
        <option value="above" id="opt_above">أعلى من الهدف</option>
      </select>
    </div>
    <button class="action-btn" id="t_saveBtn" onclick="saveSettings()">حفظ الإعدادات</button>
    <small id="saved"></small>
  </div>
</div>

<script>
let first = true, state = {}, currentLang = 'ar';
const $ = id => document.getElementById(id);

const i18n = {
  ar: {
    dir: 'rtl',
    langName: 'English',
    title: '🌡️ نظام التحكم الحراري',
    connOk: 'متصل',
    connErr: 'انقطع الاتصال',
    currentTemp: 'درجة الحرارة الحالية',
    sensorErr: '⚠ الحساس غير متصل أو به عطل',
    relayState: 'حالة الريلاي (GPIO 13)',
    currState: 'الحالة الحالية',
    rbtn: 'تبديل الريلاي',
    rhint: 'التحكم اليدوي معطّل في الوضع التلقائي',
    controlMode: 'وضع التشغيل',
    mManual: 'يدوي',
    mAuto: 'تلقائي',
    autoSettings: 'إعدادات الوضع التلقائي',
    targetTemp: 'الحرارة المستهدفة (°C)',
    hysteresis: 'هامش التذبذب (±°C)',
    relayLogic: 'الريلاي ON عندما الحرارة',
    optBelow: 'أقل من الهدف',
    optAbove: 'أعلى من الهدف',
    saveBtn: 'حفظ الإعدادات',
    savedOk: 'تم الحفظ ✓'
  },
  en: {
    dir: 'ltr',
    langName: 'عربي',
    title: '🌡️ Thermal Control System',
    connOk: 'Connected',
    connErr: 'Disconnected',
    currentTemp: 'Current Temperature',
    sensorErr: '⚠ Sensor disconnected or faulty',
    relayState: 'Relay State (GPIO 13)',
    currState: 'Current State',
    rbtn: 'Toggle Relay',
    rhint: 'Manual control disabled in Auto Mode',
    controlMode: 'Operating Mode',
    mManual: 'Manual',
    mAuto: 'Auto',
    autoSettings: 'Auto Mode Settings',
    targetTemp: 'Target Temp (°C)',
    hysteresis: 'Hysteresis (±°C)',
    relayLogic: 'Relay ON when temp is',
    optBelow: 'Below Target',
    optAbove: 'Above Target',
    saveBtn: 'Save Settings',
    savedOk: 'Saved ✓'
  }
};

function applyLang(){
  const t = i18n[currentLang];
  $('htmlRoot').dir = t.dir;
  $('langBtn').textContent = t.langName;
  $('t_title').textContent = t.title;
  $('t_currentTemp').textContent = t.currentTemp;
  $('err').textContent = t.sensorErr;
  $('t_relayState').textContent = t.relayState;
  $('t_currState').textContent = t.currState;
  $('rbtn').textContent = t.rbtn;
  $('t_controlMode').textContent = t.controlMode;
  $('mManual').textContent = t.mManual;
  $('mAuto').textContent = t.mAuto;
  $('t_autoSettings').textContent = t.autoSettings;
  $('t_targetTemp').textContent = t.targetTemp;
  $('t_hysteresis').textContent = t.hysteresis;
  $('t_relayLogic').textContent = t.relayLogic;
  $('opt_below').textContent = t.optBelow;
  $('opt_above').textContent = t.optAbove;
  $('t_saveBtn').textContent = t.saveBtn;
  if(state.auto) $('rhint').textContent = t.rhint;
  $('conn').textContent = $('dot').classList.contains('live') ? t.connOk : t.connErr;
}

function toggleLang(){
  currentLang = currentLang === 'ar' ? 'en' : 'ar';
  applyLang();
}

async function poll(){
  try{
    const r = await fetch('/api/status', {cache:'no-store'});
    const s = await r.json(); state = s;
    const t = i18n[currentLang];
    $('dot').className = 'dot live'; $('conn').textContent = t.connOk;
    if(s.ok){ $('c').textContent = s.c.toFixed(2)+' °C'; $('f').textContent = s.f.toFixed(2)+' °F'; $('err').style.display='none'; }
    else    { $('c').textContent = '--'; $('f').textContent = '--'; $('err').style.display='block'; }
    $('rstate').textContent = s.relay ? 'ON' : 'OFF';
    $('rstate').className = 'badge' + (s.relay ? ' on' : '');
    $('rbtn').disabled = s.auto;
    $('rhint').textContent = s.auto ? t.rhint : '';
    $('mAuto').classList.toggle('active', s.auto);
    $('mManual').classList.toggle('active', !s.auto);
    if(first){ $('target').value = s.target; $('hyst').value = s.hyst; $('logic').value = s.onBelow ? 'below':'above'; first=false; }
  }catch(e){ const t = i18n[currentLang]; $('dot').className='dot'; $('conn').textContent=t.connErr; }
}

async function post(url){ try{ await fetch(url,{method:'POST'}); }catch(e){} poll(); }
function toggleRelay(){ post('/api/relay?state=' + (state.relay ? 0 : 1)); }
function setMode(m){ post('/api/mode?mode=' + m); }
async function saveSettings(){
  const t = i18n[currentLang];
  const q = `/api/settings?target=${$('target').value}&hyst=${$('hyst').value}&logic=${$('logic').value}`;
  await post(q); $('saved').textContent = t.savedOk; setTimeout(()=>$('saved').textContent='', 2000);
}

poll(); setInterval(poll, 1000);
</script>
</body>
</html>
)rawliteral";

// ====================== دوال مساعدة ======================
void applyRelay(bool on) {
  relayOn = on;
  digitalWrite(RELAY_PIN, (on ^ RELAY_ACTIVE_LOW) ? HIGH : LOW);
}

void loadSettings() {
  prefs.begin("thermo", true);
  targetC  = prefs.getFloat("target", 60.0);
  hystC    = prefs.getFloat("hyst", 2.0);
  onBelow  = prefs.getBool("onBelow", true);
  autoMode = prefs.getBool("auto", false);
  prefs.end();
}

void saveSettings() {
  prefs.begin("thermo", false);
  prefs.putFloat("target", targetC);
  prefs.putFloat("hyst", hystC);
  prefs.putBool("onBelow", onBelow);
  prefs.putBool("auto", autoMode);
  prefs.end();
}

void readSensor() {
  float c = thermocouple.readCelsius();
  if (isnan(c)) {
    sensorOk = false;
    tempC = tempF = NAN;
  } else {
    sensorOk = true;
    tempC = c;
    tempF = c * 9.0f / 5.0f + 32.0f;
  }
}

void autoControl() {
  // Safety ceiling: cut the heater above the limit in any mode.
  if (sensorOk && tempC >= MAX_SAFE_TEMP_C) {
    if (relayOn) applyRelay(false);
    return;
  }
  if (!autoMode) return;

  if (!sensorOk) {
    if (relayOn) applyRelay(false);
    return;
  }

  if (onBelow) {
    if (tempC <= targetC - hystC)      applyRelay(true);
    else if (tempC >= targetC + hystC) applyRelay(false);
  } else {
    if (tempC >= targetC + hystC)      applyRelay(true);
    else if (tempC <= targetC - hystC) applyRelay(false);
  }
}

// ====================== مسارات الخادم ======================
void handleRoot() {
  server.send_P(200, "text/html; charset=utf-8", INDEX_HTML);
}

void handleStatus() {
  char buf[256];
  if (sensorOk) {
    snprintf(buf, sizeof(buf),
      "{\"ok\":true,\"c\":%.2f,\"f\":%.2f,\"relay\":%s,\"auto\":%s,\"target\":%.1f,\"hyst\":%.1f,\"onBelow\":%s}",
      tempC, tempF, relayOn ? "true" : "false", autoMode ? "true" : "false",
      targetC, hystC, onBelow ? "true" : "false");
  } else {
    snprintf(buf, sizeof(buf),
      "{\"ok\":false,\"relay\":%s,\"auto\":%s,\"target\":%.1f,\"hyst\":%.1f,\"onBelow\":%s}",
      relayOn ? "true" : "false", autoMode ? "true" : "false",
      targetC, hystC, onBelow ? "true" : "false");
  }
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", buf);
}

void handleRelay() {
  if (autoMode) { server.send(409, "text/plain", "Auto mode active"); return; }
  if (sensorOk && tempC >= MAX_SAFE_TEMP_C) { server.send(423, "text/plain", "Above safe temperature"); return; }
  if (!server.hasArg("state")) { server.send(400, "text/plain", "missing state"); return; }
  applyRelay(server.arg("state") == "1");
  server.send(200, "text/plain", "OK");
}

void handleMode() {
  if (!server.hasArg("mode")) { server.send(400, "text/plain", "missing mode"); return; }
  autoMode = (server.arg("mode") == "auto");
  saveSettings();
  if (autoMode) autoControl();
  server.send(200, "text/plain", "OK");
}

void handleSettings() {
  if (server.hasArg("target")) targetC = constrain(server.arg("target").toFloat(), 0.0f, MAX_SAFE_TEMP_C);
  if (server.hasArg("hyst"))   hystC   = constrain(server.arg("hyst").toFloat(), 0.0f, 100.0f);
  if (server.hasArg("logic"))  onBelow = (server.arg("logic") == "below");
  saveSettings();
  autoControl();
  server.send(200, "text/plain", "OK");
}

void handleNotFound() {
  server.send(404, "text/plain", "Not found");
}

// ====================== الشبكة ======================
void startAP() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, strlen(AP_PASS) ? AP_PASS : nullptr);
  Serial.print("AP started. SSID: "); Serial.println(AP_SSID);
  Serial.print("Open: http://"); Serial.println(WiFi.softAPIP());
}

void startWiFi() {
#if USE_STATION_MODE
  WiFi.mode(WIFI_STA);
  WiFi.setHostname(HOST_NAME);
  WiFi.begin(STA_SSID, STA_PASS);
  Serial.print("Connecting to WiFi");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000) {
    delay(500); Serial.print(".");
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("Connected. Open: http://"); Serial.println(WiFi.localIP());
  } else {
    Serial.println("WiFi failed -> fallback to AP mode");
    startAP();
  }
#else
  startAP();
#endif
}

// ====================== setup / loop ======================
void setup() {
  Serial.begin(115200);
  pinMode(RELAY_PIN, OUTPUT);
  applyRelay(false);
  loadSettings();
  delay(500);

  startWiFi();
  if (MDNS.begin(HOST_NAME)) {
    MDNS.addService("http", "tcp", 80);
  }

  server.on("/", HTTP_GET, handleRoot);
  server.on("/api/status",   HTTP_GET,  handleStatus);
  server.on("/api/relay",    HTTP_POST, handleRelay);
  server.on("/api/mode",     HTTP_POST, handleMode);
  server.on("/api/settings", HTTP_POST, handleSettings);
  server.onNotFound(handleNotFound);
  server.begin();
  Serial.println("Web server started.");
}

void loop() {
  server.handleClient();

  if (millis() - lastRead >= READ_INTERVAL) {
    lastRead = millis();
    readSensor();
    autoControl();

    Serial.print("C = ");
    if (sensorOk) Serial.print(tempC); else Serial.print("ERR");
    Serial.print(" | F = ");
    if (sensorOk) Serial.print(tempF); else Serial.print("ERR");
    Serial.print(" | Relay = "); Serial.print(relayOn ? "ON" : "OFF");
    Serial.print(" | Mode = ");  Serial.println(autoMode ? "AUTO" : "MANUAL");
  }
}