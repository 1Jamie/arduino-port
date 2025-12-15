#ifndef WEB_INTERFACE_H
#define WEB_INTERFACE_H

#include <WiFi.h>
#include <WebServer.h>
#include <WebSocketsServer.h> // Requires "WebSockets" by Markus Sattler
#include "secrets.h"
#include "rfid_logic.h" 
#include "config_storage.h"

extern ConfigData Config;

// --- WebSocket ---
WebSocketsServer webSocket = WebSocketsServer(81);

void broadcastLog(String msg) {
    webSocket.broadcastTXT(msg);
}

// --- HTML Content (Modern SPA) ---
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>RFID Pass</title>
<style>
:root{--primary:#4f46e5;--bg:#f3f4f6;--card:#ffffff;--text:#1f2937;--text-light:#6b7280;--border:#e5e7eb;--danger:#ef4444;--success:#10b981}
body{font-family:'Inter',system-ui,-apple-system,sans-serif;background:var(--bg);color:var(--text);margin:0;padding:0;line-height:1.5}
.container{max-width:600px;margin:20px auto;padding:0 15px}
header{text-align:center;margin-bottom:20px}
h1{font-size:1.8rem;margin:0;color:var(--primary)}
.tabs{display:flex;background:var(--card);border-radius:12px;box-shadow:0 1px 3px rgba(0,0,0,0.1);overflow:hidden;margin-bottom:20px}
.tab{flex:1;text-align:center;padding:12px;cursor:pointer;font-weight:600;color:var(--text-light);border-bottom:3px solid transparent;transition:all 0.2s}
.tab:hover{background:#f9fafb}
.tab.active{color:var(--primary);border-bottom-color:var(--primary)}
.content{display:none}
.content.active{display:block}
.card{background:var(--card);padding:20px;border-radius:12px;box-shadow:0 1px 3px rgba(0,0,0,0.1);margin-bottom:20px}
h2{margin-top:0;font-size:1.2rem;border-bottom:1px solid var(--border);padding-bottom:10px;margin-bottom:15px}
input,select,textarea{width:100%;padding:10px;margin-bottom:15px;border:1px solid var(--border);border-radius:8px;box-sizing:border-box;font-size:1rem;background:#fff}
input:focus,select:focus,textarea:focus{outline:none;border-color:var(--primary);ring:2px solid var(--primary)}
button{width:100%;padding:12px;background:var(--primary);color:#fff;border:none;border-radius:8px;font-size:1rem;font-weight:600;cursor:pointer;transition:opacity 0.2s}
button:hover{opacity:0.9}
.btn-success{background:var(--success)}
.btn-danger{background:var(--danger)}
.status-bar{background:#e0e7ff;color:#3730a3;padding:12px;border-radius:8px;text-align:center;margin-bottom:20px;font-weight:600}
pre{background:#111827;color:#10b981;padding:15px;border-radius:8px;overflow-x:auto;font-family:'Fira Code',monospace;font-size:0.9rem;height:300px}
.hidden{display:none}
label{display:block;margin-bottom:5px;font-weight:500;color:var(--text)}
</style>
</head>
<body>

<div class="container">
  <header>
    <h1>RFID Pass</h1>
  </header>

  <div class="status-bar" id="status">Ready</div>

  <div class="tabs">
    <div class="tab active" onclick="showTab('write')">Write</div>
    <div class="tab" onclick="showTab('read')">Read</div>
    <div class="tab" onclick="showTab('settings')">Settings</div>
    <div class="tab" onclick="showTab('console')">Console</div>
  </div>

  <!-- WRITE TAB -->
  <div id="write" class="content active">
    <div class="card">
      <h2>Write to Card</h2>
      <form id="writeForm" onsubmit="handleWrite(event)">
        <label>Type</label>
        <select id="writeType" onchange="toggleFields()">
          <option value="pass">Password Only</option>
          <option value="user">Username + Password</option>
          <option value="macro">Macro</option>
          <option value="totp">TOTP Authenticator</option>
        </select>

        <div id="fieldUser" class="hidden">
           <label>Username</label>
           <input type="text" id="writeUser" placeholder="admin">
        </div>

        <div id="fieldPass">
           <label>Password</label>
           <input type="password" id="writePass" placeholder="Secret123">
        </div>

        <div id="fieldMacro" class="hidden">
           <label>Macro Script</label>
           <textarea id="writeMacro" rows="4" placeholder="{KEY:WIN}cmd{KEY:ENTER}"></textarea>
        </div>

        <div id="fieldTotp" class="hidden">
           <label>TOTP Secret (Base32)</label>
           <input type="text" id="writeTotp" placeholder="JBSWY3DPEHPK3PXP">
        </div>

        <button type="submit">Burn Data</button>
      </form>
    </div>
  </div>

  <!-- READ TAB -->
  <div id="read" class="content">
    <div class="card">
      <h2>Read / Wipe</h2>
      <button onclick="handleAction('/read')" class="btn-success" style="margin-bottom:10px">Scan & Read Card</button>
      <button onclick="handleAction('/wipe')" class="btn-danger">Wipe Card (Factory Reset)</button>
    </div>
    <div class="card hidden" id="readResultCard">
      <h2>Read Result</h2>
      <pre id="readResultPre"></pre>
    </div>
  </div>

  <!-- SETTINGS TAB -->
  <div id="settings" class="content">
    <div class="card">
      <h2>Device Configuration</h2>
      <form onsubmit="handleSaveConfig(event)">
        <label>WiFi SSID</label>
        <input type="text" id="confSSID" placeholder="SSID">
        
        <label>WiFi Password</label>
        <input type="password" id="confWifiPass" placeholder="WiFi Password">

        <label>Web Admin User</label>
        <input type="text" id="confWebUser" placeholder="admin">

        <label>Web Admin Password</label>
        <input type="password" id="confWebPass" placeholder="Password">

        <button type="submit" style="background:#4b5563">Save & Restart</button>
      </form>
    </div>
  </div>

  <!-- CONSOLE TAB -->
  <div id="console" class="content">
    <div class="card">
      <h2>Real-Time Logs</h2>
      <pre id="consolePre"></pre>
      <button onclick="document.getElementById('consolePre').textContent=''" style="background:#374151;margin-top:10px">Clear Logs</button>
    </div>
  </div>

</div>

<script>
// --- UI Logic ---
function showTab(id){
  document.querySelectorAll('.content').forEach(d=>d.classList.remove('active'));
  document.querySelectorAll('.tab').forEach(t=>t.classList.remove('active'));
  document.getElementById(id).classList.add('active');
  event.target.classList.add('active');
}

function toggleFields(){
  let t=document.getElementById('writeType').value;
  let u=document.getElementById('fieldUser'), p=document.getElementById('fieldPass');
  let m=document.getElementById('fieldMacro'), o=document.getElementById('fieldTotp');
  
  u.classList.add('hidden'); p.classList.add('hidden'); m.classList.add('hidden'); o.classList.add('hidden');
  
  if(t==='user'){u.classList.remove('hidden');p.classList.remove('hidden');}
  else if(t==='pass'){p.classList.remove('hidden');}
  else if(t==='macro'){m.classList.remove('hidden');}
  else if(t==='totp'){o.classList.remove('hidden');}
}

// --- API ---
async function handleWrite(e){
  e.preventDefault();
  let f=new URLSearchParams();
  let t=document.getElementById('writeType').value;
  f.append('type',t);
  
  if(t==='macro') f.append('macro_text',document.getElementById('writeMacro').value);
  else if(t==='totp') f.append('totp_secret',document.getElementById('writeTotp').value);
  else {
    f.append('password',document.getElementById('writePass').value);
    if(t==='user') f.append('username',document.getElementById('writeUser').value);
  }
  
  setStatus('Sending Write Request...');
  try{
    let r=await fetch('/write',{method:'POST',body:f});
    setStatus(await r.text());
  }catch(err){setStatus('Error: '+err);}
}

async function handleAction(ep){
  setStatus('Sending Request...');
  if(ep==='/read') document.getElementById('readResultCard').classList.add('hidden');
  try{
    let r=await fetch(ep,{method:'POST'});
    setStatus(await r.text());
  }catch(err){setStatus('Error: '+err);}
}

async function handleSaveConfig(e){
  e.preventDefault();
  if(!confirm("Save settings and RESTART device?")) return;
  
  let f=new URLSearchParams();
  f.append('ssid', document.getElementById('confSSID').value);
  f.append('wifi_pass', document.getElementById('confWifiPass').value);
  f.append('web_user', document.getElementById('confWebUser').value);
  f.append('web_pass', document.getElementById('confWebPass').value);
  
  setStatus('Saving Config...');
  try{
    let r=await fetch('/save_config',{method:'POST',body:f});
    setStatus(await r.text());
  }catch(err){setStatus('Error: '+err);}
}

function setStatus(s){
  document.getElementById('status').textContent=s;
}

// --- Polling & WebSocket ---
let lastStatus='';
async function pollStatus(){
  try{
    let r=await fetch('/status');
    let d=await r.json();
    if(d.status && d.status!==lastStatus){
      lastStatus=d.status;
      setStatus(d.status);
    }
    if(d.read_result){
       document.getElementById('readResultCard').classList.remove('hidden');
       document.getElementById('readResultPre').textContent=JSON.stringify(d.read_result,null,2);
    }
  }catch(e){}
}
setInterval(pollStatus, 1500);

// WebSocket for Logs
var ws = new WebSocket('ws://'+location.hostname+':81/');
ws.onmessage = function(event) {
  let c = document.getElementById('consolePre');
  c.textContent += event.data; // Append
  c.scrollTop = c.scrollHeight; // Auto scroll
};
ws.onopen = function() { console.log("WS Connected"); };

</script>
</body>
</html>
)rawliteral";

// --- Global Web State ---
enum WebState {
    WEB_IDLE,
    WEB_WRITE_WAIT,
    WEB_WIPE_WAIT,
    WEB_READ_WAIT
};

volatile WebState webState = WEB_IDLE;
volatile bool timeSynced = false; // Flag for Time Sync
// Shared Strings need Mutex protection
SemaphoreHandle_t webMutex = NULL; 
String webStatus = "Ready";
String lastReadResult = ""; 
volatile int pendingWriteType = 0;
String pendingWritePayload = "";

WebServer server(80);

// --- Handlers ---
void handleRoot() {
    if (!server.authenticate(Config.web_user.c_str(), Config.web_pass.c_str())) {
        return server.requestAuthentication();
    }
    server.send(200, "text/html", index_html);
}

void handleWriteReq() {
    if (!server.authenticate(Config.web_user.c_str(), Config.web_pass.c_str())) {
        return server.requestAuthentication();
    }
    if (!server.hasArg("type")) {
        server.send(400, "text/plain", "Missing type");
        return;
    }
    
    String typeStr = server.arg("type");
    String payload = "";
    int type = TYPE_PASS;
    
    if (typeStr == "pass") {
        type = TYPE_PASS;
        payload = server.arg("password");
    } else if (typeStr == "user") {
        type = TYPE_USER;
        payload = server.arg("username") + "\n" + server.arg("password");
    } else if (typeStr == "macro") {
        type = TYPE_MACRO;
        payload = server.arg("macro_text");
    } else if (typeStr == "totp") {
        type = TYPE_TOTP;
        String s = server.arg("totp_secret");
        s.replace(" ", "");
        s.toUpperCase();
        payload = s;
    }
    
    if (xSemaphoreTake(webMutex, portMAX_DELAY)) {
        pendingWriteType = type;
        pendingWritePayload = payload;
        webStatus = "Waiting for card to write (" + typeStr + ")...";
        xSemaphoreGive(webMutex);
    }
    
    webState = WEB_WRITE_WAIT; // Atomic set
    
    broadcastLog("WebUI: Ready to write " + typeStr + "\n");
    Serial.println("WebUI: Ready to write " + typeStr);
    server.send(200, "text/plain", "Device is READY. Scan card to WRITE.");
}

void handleWipeReq() {
    if (!server.authenticate(Config.web_user.c_str(), Config.web_pass.c_str())) {
        return server.requestAuthentication();
    }
    if (xSemaphoreTake(webMutex, portMAX_DELAY)) {
        webStatus = "Waiting for card to wipe...";
        xSemaphoreGive(webMutex);
    }
    webState = WEB_WIPE_WAIT;
    broadcastLog("WebUI: Ready to wipe\n");
    Serial.println("WebUI: Ready to wipe");
    server.send(200, "text/plain", "Device is READY. Scan card to WIPE.");
}

void handleReadReq() {
    if (!server.authenticate(Config.web_user.c_str(), Config.web_pass.c_str())) {
        return server.requestAuthentication();
    }
    if (xSemaphoreTake(webMutex, portMAX_DELAY)) {
        lastReadResult = ""; // Clear
        webStatus = "Waiting for card to read...";
        xSemaphoreGive(webMutex);
    }
    webState = WEB_READ_WAIT;
    broadcastLog("WebUI: Ready to read\n");
    Serial.println("WebUI: Ready to read");
    server.send(200, "text/plain", "Device is READY. Scan card to READ.");
}

void handleStatusReq() {
    if (!server.authenticate(Config.web_user.c_str(), Config.web_pass.c_str())) {
        return server.requestAuthentication();
    }
    String statusCopy = "Busy";
    String resultCopy = "";
    
    // Quick Copy under lock
    if (xSemaphoreTake(webMutex, 100 / portTICK_PERIOD_MS)) { // Don't block long on status
        statusCopy = webStatus;
        resultCopy = lastReadResult;
        xSemaphoreGive(webMutex);
    } else {
        server.send(503, "text/plain", "Busy");
        return;
    }

    String json = "{";
    json += "\"status\": \"" + statusCopy + "\"";
    if (resultCopy != "") {
        json += ", \"read_result\": " + resultCopy; 
    } else {
        json += ", \"read_result\": null";
    }
    json += "}";
    server.send(200, "application/json", json);
}

void handleSaveConfig() {
     if (!server.authenticate(Config.web_user.c_str(), Config.web_pass.c_str())) {
        return server.requestAuthentication();
    }
    
    String new_ssid = server.arg("ssid");
    String new_wifi_pass = server.arg("wifi_pass");
    String new_web_user = server.arg("web_user");
    String new_web_pass = server.arg("web_pass");
    
    if (new_ssid.length() > 0) Config.wifi_ssid = new_ssid;
    if (new_wifi_pass.length() > 0) Config.wifi_pass = new_wifi_pass;
    if (new_web_user.length() > 0) Config.web_user = new_web_user;
    if (new_web_pass.length() > 0) Config.web_pass = new_web_pass;
    
    saveConfig();
    
    broadcastLog("Config Saved. Restarting...\n");
    Serial.println("Config Saved. Restarting...");
    server.send(200, "text/plain", "Saved. Restarting...");
    delay(1000);
    ESP.restart();
}

void webSocketEvent(uint8_t num, WStype_t type, uint8_t * payload, size_t length) {
    if (type == WStype_CONNECTED) {
        Serial.printf("[%u] Connected!\n", num);
    } else if (type == WStype_DISCONNECTED) {
        Serial.printf("[%u] Disconnected!\n", num);
    }
}

void setup_web_server() {
    // WiFi Connect
    WiFi.mode(WIFI_STA);
    Serial.println("");
    Serial.print("WiFi: Connecting to SSID: ");
    Serial.println(Config.wifi_ssid);
    
    set_led(COLOR_WIFI_CONNECT); // Yellow
    
    WiFi.begin(Config.wifi_ssid.c_str(), Config.wifi_pass.c_str());
    
    int retries = 0;
    while (WiFi.status() != WL_CONNECTED && retries < 20) {
        delay(1000);
        Serial.print(".");
        retries++;
    }
    
    if (WiFi.status() == WL_CONNECTED) {
        Serial.println("");
        Serial.println("WiFi: Connected Successfully!");
        set_led(COLOR_WIFI_OK); // Green for a moment
        delay(500);
        
        Serial.print("WiFi: IP Address: ");
        Serial.println(WiFi.localIP());
        
        server.on("/", handleRoot);
        server.on("/write", HTTP_POST, handleWriteReq);
        server.on("/wipe", HTTP_POST, handleWipeReq);
        server.on("/read", HTTP_POST, handleReadReq);
        server.on("/status", HTTP_GET, handleStatusReq);
        server.on("/save_config", HTTP_POST, handleSaveConfig);
        
        server.begin();
        Serial.println("HTTP server started");
        
        // WebSocket logic
        webSocket.begin();
        webSocket.onEvent(webSocketEvent);
        Serial.println("WebSocket server started on port 81");
        
        // Init Time for TOTP
        Serial.println("WiFi: Syncing Time with NTP...");
        configTime(0, 0, "pool.ntp.org", "time.nist.gov"); // UTC
        
        time_t now = time(nullptr);
        int retry = 0;
        while (now < 100000 && retry < 20) {
            delay(500);
            Serial.print(".");
            now = time(nullptr);
            retry++;
        }
        Serial.println("");
        struct tm timeinfo;
        if (getLocalTime(&timeinfo)) {
            Serial.print("Time Synced: ");
            Serial.println(&timeinfo, "%A, %B %d %Y %H:%M:%S");
            timeSynced = true;
        } else {
             Serial.println("Time Sync Failed - TOTP will be wrong!");
        }
    } else {
        Serial.println("");
        Serial.print("WiFi: Connection Failed. Status: ");
        Serial.println(WiFi.status());
        set_led(COLOR_ERROR); // Red
    }
}

void handle_web_client() {
    server.handleClient();
    webSocket.loop();
}

#endif
