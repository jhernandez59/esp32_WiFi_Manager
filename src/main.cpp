#include <Arduino.h>
#include <WiFi.h>
#include <ESPAsyncWebServer.h>
#include <AsyncTCP.h>
#include <LittleFS.h>

// Create AsyncWebServer object on port 80
AsyncWebServer server(80);

// Search for parameter in HTTP POST request
const char* PARAM_INPUT_1 = "ssid";
const char* PARAM_INPUT_2 = "pass";
const char* PARAM_INPUT_3 = "ip";
const char* PARAM_INPUT_4 = "gateway";
const char* PARAM_INPUT_5 = "subnet";
const char* PARAM_INPUT_6 = "dhcp";

// Variables to save values from HTML form
String ssid;
String pass;
String ip;
String gateway;
String subnetMask;
String useDHCP;

// File paths to save input values permanently
const char* ssidPath = "/ssid.txt";
const char* passPath = "/pass.txt";
const char* ipPath = "/ip.txt";
const char* gatewayPath = "/gateway.txt";
const char* subnetPath = "/subnet.txt";
const char* dhcpPath = "/dhcp.txt";

IPAddress localIP;
IPAddress localGateway;
IPAddress subnet(255, 255, 255, 0);

// Timer variables
unsigned long previousMillis = 0;
const long interval = 10000;  // interval to wait for Wi-Fi connection (milliseconds)
unsigned long wifiCheckMillis = 0;
const long wifiCheckInterval = 30000; // Check WiFi every 30 seconds

// Set LED GPIO
const int ledPin = 2;

// LED states for status indication
enum LEDState {
  LED_OFF,
  LED_CONNECTING,
  LED_CONNECTED,
  LED_AP_MODE
};

LEDState currentLEDState = LED_OFF;
unsigned long ledBlinkMillis = 0;
bool ledBlinkState = false;

// Stores LED state for manual control
String ledState;

// AP Password (change this for security)
const char* apPassword = "12345678"; // Minimum 8 characters for WPA2

// Initialize LittleFS
void initLittleFS() {
  if (!LittleFS.begin(true)) {
    Serial.println("An error has occurred while mounting LittleFS");
  }
  Serial.println("LittleFS mounted successfully");
}

// Read complete file
String readFile(const char * path){
  File file = LittleFS.open(path, "r");
  if(!file) return String();
  String content = file.readString();
  file.close();
  content.trim();
  return content;
}

// Write file (overwrite)
bool writeFile(const char * path, const char * message){
  File file = LittleFS.open(path, "w");
  if(!file) return false;
  file.print(message);
  file.close();
  return true;
}

// Append to end of file
bool appendFile(const char * path, const char * message){
  File file = LittleFS.open(path, "a");
  if(!file) return false;
  file.print(message);
  file.close();
  return true;
}

// Check if file exists
bool fileExists(const char * path){
  return LittleFS.exists(path);
}

// Delete file
bool deleteFile(const char * path){
  return LittleFS.remove(path);
}

// Validate IP address format
bool isValidIP(String ipStr) {
  if (ipStr == "" || ipStr == "0.0.0.0") return true; // Allow empty for DHCP
  IPAddress testIP;
  return testIP.fromString(ipStr);
}

// Update LED based on current state
void updateLED() {
  switch(currentLEDState) {
    case LED_OFF:
      digitalWrite(ledPin, LOW);
      break;
    
    case LED_CONNECTED:
      digitalWrite(ledPin, HIGH);
      break;
    
    case LED_CONNECTING:
    case LED_AP_MODE:
      // Blink LED
      if (millis() - ledBlinkMillis >= 500) {
        ledBlinkMillis = millis();
        ledBlinkState = !ledBlinkState;
        digitalWrite(ledPin, ledBlinkState);
      }
      break;
  }
}

// Initialize WiFi
bool initWiFi() {
  if(ssid == ""){
    Serial.println("Undefined SSID.");
    return false;
  }

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);

  // Check if using DHCP or static IP
  if(useDHCP == "true" || ip == "" || ip == "0.0.0.0"){
    Serial.println("Using DHCP...");
    WiFi.begin(ssid.c_str(), pass.c_str());
  } else {
    // Validate IP addresses
    if(!isValidIP(ip) || !isValidIP(gateway) || !isValidIP(subnetMask)){
      Serial.println("Invalid IP configuration");
      return false;
    }

    Serial.println("Using Static IP...");
    localIP.fromString(ip.c_str());
    localGateway.fromString(gateway.c_str());
    subnet.fromString(subnetMask.c_str());

    if (!WiFi.config(localIP, localGateway, subnet)){
      Serial.println("STA Failed to configure");
      return false;
    }
    WiFi.begin(ssid.c_str(), pass.c_str());
  }
  
  Serial.println("Connecting to WiFi...");
  currentLEDState = LED_CONNECTING;

  unsigned long currentMillis = millis();
  previousMillis = currentMillis;

  // Wait for connection
  while(WiFi.status() != WL_CONNECTED) {
    currentMillis = millis();
    updateLED(); // Blink LED while connecting
    if (currentMillis - previousMillis >= interval) {
      Serial.println("Failed to connect.");
      return false;
    }
  }

  Serial.print("Connected! IP address: ");
  Serial.println(WiFi.localIP());
  currentLEDState = LED_CONNECTED;
  return true;
}

// Replaces placeholder with LED state value
String processor(const String& var) {
  if(var == "STATE") {
    if(digitalRead(ledPin)) {
      ledState = "ON";
    }
    else {
      ledState = "OFF";
    }
    return ledState;
  }
  if(var == "SSID") {
    return ssid;
  }
  if(var == "IP") {
    return WiFi.localIP().toString();
  }
  if(var == "GATEWAY") {
    return WiFi.gatewayIP().toString();
  }
  if(var == "SUBNET") {
    return WiFi.subnetMask().toString();
  }
  return String();
}

void setup() {
  // Serial port for debugging purposes
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n\n=== ESP32 WiFi Manager ===");

  initLittleFS();

  // Set GPIO 2 as an OUTPUT
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);
  
  // Load values saved in LittleFS
  ssid = readFile(ssidPath);
  pass = readFile(passPath);
  ip = readFile(ipPath);
  gateway = readFile(gatewayPath);
  subnetMask = readFile(subnetPath);
  useDHCP = readFile(dhcpPath);
  
  // Set default subnet if empty
  if(subnetMask == "") {
    subnetMask = "255.255.255.0";
  }
  
  Serial.println("Stored configuration:");
  Serial.println("SSID: " + ssid);
  Serial.println("IP: " + ip);
  Serial.println("Gateway: " + gateway);
  Serial.println("Subnet: " + subnetMask);
  Serial.println("Use DHCP: " + useDHCP);

  if(initWiFi()) {
    // ========== STATION MODE - Connected to WiFi ==========
    
    // Route for root / web page
    server.on("/", HTTP_GET, [](AsyncWebServerRequest *request) {
      request->send(LittleFS, "/index.html", "text/html", false, processor);
    });
    
    server.serveStatic("/", LittleFS, "/");
    
    // Route to set GPIO state to HIGH
    server.on("/on", HTTP_GET, [](AsyncWebServerRequest *request) {
      digitalWrite(ledPin, HIGH);
      request->send(LittleFS, "/index.html", "text/html", false, processor);
    });

    // Route to set GPIO state to LOW
    server.on("/off", HTTP_GET, [](AsyncWebServerRequest *request) {
      digitalWrite(ledPin, LOW);
      request->send(LittleFS, "/index.html", "text/html", false, processor);
    });
    
    // Route to reset WiFi settings
    server.on("/reset", HTTP_GET, [](AsyncWebServerRequest *request) {
      request->send(200, "text/html", 
        "<!DOCTYPE html><html><head><meta charset='UTF-8'>"
        "<style>body{font-family:Arial;text-align:center;margin-top:50px;}</style></head>"
        "<body><h1>Resetting WiFi Configuration...</h1>"
        "<p>The ESP32 will restart in AP mode.</p>"
        "<p>Connect to 'ESP-WIFI-MANAGER' to reconfigure.</p></body></html>");
      delay(2000);
      deleteFile(ssidPath);
      deleteFile(passPath);
      deleteFile(ipPath);
      deleteFile(gatewayPath);
      deleteFile(dhcpPath);
      delay(1000);
      ESP.restart();
    });
    
    server.begin();
    Serial.println("HTTP server started in Station Mode");
  }
  else {
    // ========== ACCESS POINT MODE - WiFi Config Portal ==========
    
    Serial.println("Setting AP (Access Point)");
    currentLEDState = LED_AP_MODE;
    
    // Set Access Point with password for security
    WiFi.softAP("ESP-WIFI-MANAGER", apPassword);

    IPAddress IP = WiFi.softAPIP();
    Serial.print("AP IP address: ");
    Serial.println(IP);
    Serial.println("AP Password: " + String(apPassword));

    // Web Server Root URL
    server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
      request->send(LittleFS, "/wifimanager.html", "text/html");
    });
    
    // Serve static files
    server.serveStatic("/", LittleFS, "/");
    
    // Handle POST request from WiFi config form
    server.on("/", HTTP_POST, [](AsyncWebServerRequest *request) {
      int params = request->params();
      bool configValid = true;
      String errorMsg = "";
      
      for(int i=0; i<params; i++){
        const AsyncWebParameter* p = request->getParam(i);
        if(p->isPost()){
          // HTTP POST ssid value
          if (p->name() == PARAM_INPUT_1) {
            ssid = p->value().c_str();
            Serial.print("SSID set to: ");
            Serial.println(ssid);
            if(ssid == "") {
              configValid = false;
              errorMsg = "SSID cannot be empty";
            } else {
              writeFile(ssidPath, ssid.c_str());
            }
          }
          // HTTP POST pass value
          if (p->name() == PARAM_INPUT_2) {
            pass = p->value().c_str();
            Serial.print("Password set to: ");
            Serial.println(pass);
            writeFile(passPath, pass.c_str());
          }
          // HTTP POST dhcp checkbox
          if (p->name() == PARAM_INPUT_6) {
            useDHCP = p->value().c_str();
            Serial.print("Use DHCP: ");
            Serial.println(useDHCP);
            writeFile(dhcpPath, useDHCP.c_str());
          }
          // HTTP POST ip value
          if (p->name() == PARAM_INPUT_3) {
            ip = p->value().c_str();
            Serial.print("IP Address set to: ");
            Serial.println(ip);
            if(useDHCP != "true" && !isValidIP(ip)) {
              configValid = false;
              errorMsg = "Invalid IP Address format";
            } else {
              writeFile(ipPath, ip.c_str());
            }
          }
          // HTTP POST gateway value
          if (p->name() == PARAM_INPUT_4) {
            gateway = p->value().c_str();
            Serial.print("Gateway set to: ");
            Serial.println(gateway);
            if(useDHCP != "true" && !isValidIP(gateway)) {
              configValid = false;
              errorMsg = "Invalid Gateway format";
            } else {
              writeFile(gatewayPath, gateway.c_str());
            }
          }
          // HTTP POST subnet value
          if (p->name() == PARAM_INPUT_5) {
            subnetMask = p->value().c_str();
            Serial.print("Subnet set to: ");
            Serial.println(subnetMask);
            if(subnetMask == "") subnetMask = "255.255.255.0";
            if(useDHCP != "true" && !isValidIP(subnetMask)) {
              configValid = false;
              errorMsg = "Invalid Subnet Mask format";
            } else {
              writeFile(subnetPath, subnetMask.c_str());
            }
          }
        }
      }
      
      if(configValid) {
        String responseHTML = 
          "<!DOCTYPE html><html><head><meta charset='UTF-8'>"
          "<style>body{font-family:Arial;text-align:center;margin-top:50px;background:#f0f0f0;}"
          "h1{color:#4CAF50;}p{font-size:18px;}</style></head>"
          "<body><h1>✓ Configuration Saved!</h1>"
          "<p>ESP32 will restart and connect to your WiFi network.</p>";
        
        if(useDHCP == "true") {
          responseHTML += "<p>Using DHCP - IP will be assigned automatically</p>";
        } else {
          responseHTML += "<p>Static IP: " + ip + "</p>";
        }
        
        responseHTML += "<p>Please wait 10 seconds then connect to your WiFi network.</p>"
          "<p style='color:#888;'>If connection fails, the device will return to AP mode.</p>"
          "</body></html>";
        
        request->send(200, "text/html", responseHTML);
        delay(3000);
        ESP.restart();
      } else {
        String errorHTML = 
          "<!DOCTYPE html><html><head><meta charset='UTF-8'>"
          "<style>body{font-family:Arial;text-align:center;margin-top:50px;}"
          "h1{color:#f44336;}</style></head>"
          "<body><h1>✗ Configuration Error</h1>"
          "<p>" + errorMsg + "</p>"
          "<p><a href='/'>Go Back</a></p></body></html>";
        
        request->send(400, "text/html", errorHTML);
      }
    });
    
    server.begin();
    Serial.println("HTTP server started in AP Mode");
  }
}

void loop() {
  // Update LED status indicator
  updateLED();
  
  // Check WiFi connection periodically (only in Station mode)
  if(WiFi.getMode() == WIFI_STA) {
    if(millis() - wifiCheckMillis >= wifiCheckInterval) {
      wifiCheckMillis = millis();
      
      if(WiFi.status() != WL_CONNECTED) {
        Serial.println("WiFi connection lost. Attempting to reconnect...");
        currentLEDState = LED_CONNECTING;
        
        if(!initWiFi()) {
          Serial.println("Reconnection failed. Restarting to AP mode...");
          delay(2000);
          ESP.restart();
        }
      }
    }
  }
}