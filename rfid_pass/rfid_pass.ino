#include <Arduino.h>
#include <SPI.h>
#include <MFRC522.h>
#include "USB.h"
#include "USBHIDKeyboard.h"
#include "secrets.h"
#include "led_status.h" // LED Helper
#include "config_storage.h"
#include "serial_cli.h"
#include "rfid_logic.h"
#include "macro_utils.h"
#include "web_interface.h"

// --- Global Objects ---
USBHIDKeyboard Keyboard;

// Pins for ESP32-S3 (User Specified)
#define SS_PIN    10
#define MOSI_PIN  11
#define SCK_PIN   12
#define MISO_PIN  13
#define RST_PIN   9  // Guessing 9 if not specified, or use unused pin.

MFRC522 mfrc522(SS_PIN, RST_PIN);

// --- State ---
// (webState defined in web_interface.h)

// --- Multithreading ---
TaskHandle_t webTask;

void webTaskLoop(void * parameter) {
    setup_web_server();
    for(;;) {
        handle_web_client();
        delay(10); // Yield to IDLE task
    }
}

// Helper for Logging to Serial + WebSocket
void log_msg(String s) {
    Serial.println(s);
    // broadcastLog is defined in web_interface.h
    broadcastLog(s + "\n");
}

void setup() {
  Serial.begin(115200);
  delay(1000);
  
  // Load Config
  loadConfig();
  
  Serial.println("Starting RFID Pass...");
  
  // Init LED
  setup_led();
  set_led(COLOR_BOOT); // Blue Pulse
  delay(500);
  
  // Initialize Mutex for WebUI IPC
  webMutex = xSemaphoreCreateMutex();
  if (webMutex == NULL) {
      Serial.println("Error: Could not create Mutex!");
  }

  // Init USB HID
  Keyboard.begin();
  USB.begin();

  // Init SPI & RFID
  SPI.begin(SCK_PIN, MISO_PIN, MOSI_PIN, SS_PIN);
  // Lower SPI frequency to 1MHz to verify signal integrity
  // Note: MFRC522 lib does its own beginTransaction, but we can try to influence the bus default.
  
  mfrc522.PCD_Init();
  
  log_msg("RFID Ready. Waiting for card...");
  // Dump MFRC522 details to serial
  mfrc522.PCD_DumpVersionToSerial();
  mfrc522.PCD_SetAntennaGain(mfrc522.RxGain_48dB); // Try Max Gain again

  // Debug: Check Antenna Status
  byte txControl = mfrc522.PCD_ReadRegister(mfrc522.TxControlReg);
  Serial.print("TxControlReg: 0x"); Serial.println(txControl, HEX);
  if ((txControl & 0x03) != 0x03) {
      Serial.println("Antenna wasn't on! Turning on...");
      mfrc522.PCD_AntennaOn();
  }

  // Init Web/WiFi if enabled
  #if WEBUI_ENABLED
    // Create Task on Core 0
    xTaskCreatePinnedToCore(
      webTaskLoop,   /* Function to implement the task */
      "WebTask",     /* Name of the task */
      10000,         /* Stack size in words */
      NULL,          /* Task input parameter */
      1,             /* Priority of the task */
      &webTask,      /* Task handle. */
      0);            /* Core where the task should run */
  #endif
}

// Helper to escape JSON strings
String escapeJson(String s) {
    String out = "";
    for (unsigned int i = 0; i < s.length(); i++) {
        char c = s[i];
        if (c == '"') out += "\\\"";
        else if (c == '\\') out += "\\\\";
        else if (c == '\n') out += "\\n";
        else if (c == '\r') out += "\\r";
        else if (c == '\t') out += "\\t";
        else if (c >= 32 && c <= 126) out += c;
        else {
             // Hex encode others if needed, or ignore
             // out += "\\u...";
        }
    }
    return out;
}

void handle_card_read() {
    byte uid[10];
    byte uidSize = mfrc522.uid.size;
    memcpy(uid, mfrc522.uid.uidByte, uidSize);
    byte piccType = mfrc522.PICC_GetType(mfrc522.uid.sak);
    
    log_msg("UID: " + String(uid[0], HEX) + " " + String(uid[1], HEX) + "..."); // Simplified logging for now
    // Or just iterate and build string
    String uidStr = "UID: ";
    for(int i=0; i<uidSize; i++) {
        if(uid[i] < 0x10) uidStr += "0";
        uidStr += String(uid[i], HEX) + " ";
    }
    log_msg(uidStr);

    // --- WebUI Actions ---
    // Check volatile flag (safe to read without mutex, usually)
    if (webState == WEB_WRITE_WAIT) {
        Serial.println("Processing WebUI Write...");
        // Mutex for payload reading? theoretically yes, but payload is written by Core 0 
        // before setting flag, so logic barrier usually holds. 
        // But let's be safe if we were robust. 
        // For now, payload string is immutable during WRITE_WAIT state.
        
        bool success = write_card(uid, uidSize, piccType, pendingWriteType, pendingWritePayload);
        
        if (xSemaphoreTake(webMutex, portMAX_DELAY)) {
            if (success) {
                webStatus = "Write Success!";
                flash_led(COLOR_SUCCESS, 500); 
            } else {
                webStatus = "Write Failed.";
                flash_led(COLOR_ERROR, 500);
            }
             xSemaphoreGive(webMutex);
        }
        
        if (success) log_msg("Write Success");
        else log_msg("Write Failed");
        
        webState = WEB_IDLE; // Reset to idle after action
        return;
    }
    
    if (webState == WEB_WIPE_WAIT) {
         Serial.println("Processing WebUI Wipe...");
         bool success = write_card(uid, uidSize, piccType, TYPE_PASS, "");
         
         if (xSemaphoreTake(webMutex, portMAX_DELAY)) {
             if (success) {
                 webStatus = "Wipe Success (Reset to Empty)";
                 flash_led(COLOR_WIPE, 500);
             }
             else {
                 webStatus = "Wipe Failed";
                 flash_led(COLOR_ERROR, 500);
             }
             xSemaphoreGive(webMutex);
         }
         
         webState = WEB_IDLE;
         return;
    }
    
    if (webState == WEB_READ_WAIT) {
        Serial.println("Processing WebUI Read...");
        CardData data = read_card(uid, uidSize, piccType);
        
        String json = "{";
        json += "\"type\": " + String(data.type) + ",";
        json += "\"payload\": \"" + escapeJson(data.payload) + "\""; 
        json += "}";
        
        if (xSemaphoreTake(webMutex, portMAX_DELAY)) {
            lastReadResult = json; 
            if (data.type != TYPE_UNKNOWN) {
                 webStatus = "Read Complete";
            } else {
                 webStatus = "Read Failed (Unknown/Auth Error)";
            }
            xSemaphoreGive(webMutex);
        }
        
        webState = WEB_IDLE;
        return;
    }
    
    // --- Normal Operation ---
    Serial.println("Normal Read...");
    
    // Flash scanning color?
    // set_led(COLOR_SCANNING); 
    
    CardData data = read_card(uid, uidSize, piccType);
    
    if (data.type == TYPE_UNKNOWN) {
        Serial.println("Unknown Card / Read Failed");
        flash_led(COLOR_ERROR, 500); // Red Flash
        return;
    }
    
    // Success!
    flash_led(COLOR_SUCCESS, 200); // Green Flash
    
    log_msg("Card Type: " + String(data.type));
    
    if (data.type == TYPE_PASS) {
        Keyboard.print(data.payload);
        Keyboard.write(KEY_RETURN);
    } else if (data.type == TYPE_USER) {
        int split = data.payload.indexOf('\n');
        if (split != -1) {
            String user = data.payload.substring(0, split);
            String pass = data.payload.substring(split+1);
            Keyboard.print(user);
            Keyboard.write(KEY_TAB);
            Keyboard.print(pass);
            Keyboard.write(KEY_RETURN);
        }
    } else if (data.type == TYPE_MACRO) {
        execute_macro(data.payload);
    } else if (data.type == TYPE_TOTP) {
        if (!timeSynced) {
            Serial.println("Error: Time not synced yet! Cannot generate TOTP.");
            // Optional: Keyboard.print("Time Error");
            return;
        }
        // Generate TOTP
        String code = generate_totp(data.payload);
        log_msg("TOTP: " + code);
        Keyboard.print(code);
        Keyboard.write(KEY_RETURN);
    }
}

void loop() {
  cli_check(); // Check for Serial Commands
  // WebUI is now on Core 0. Core 1 (this loop) only handles RFID.

  // RFID Loop
  static unsigned long lastLog = 0;
  if (millis() - lastLog > 5000) {
      lastLog = millis();
      Serial.println("Loop running... Scanning for cards...");
  }

  // Debounce Globals (static inside loop for simplicity or global)
  static byte lastUid[10];
  static byte lastUidSize = 0;
  static int missingCount = 0;
  const int MISSING_THRESHOLD = 2; // Reduced for snapping re-scans (~100ms gap)

  // Detect New Card using WakeupA (more aggressive than IsNewCardPresent's RequestA)
  byte bufferATQA[2];
  byte bufferSize = sizeof(bufferATQA);
  
  // Try WUPA (0x52)
  MFRC522::StatusCode statusRequest = mfrc522.PICC_WakeupA(bufferATQA, &bufferSize);
  
  if (statusRequest != MFRC522::STATUS_OK && statusRequest != MFRC522::STATUS_COLLISION) {
      // Try Normal REQA (0x26)
        if (!mfrc522.PICC_IsNewCardPresent()) {
            // No card detected
            missingCount++;
            if (missingCount > MISSING_THRESHOLD) {
                lastUidSize = 0; // Clear debounce
            }
            delay(50); // Faster polling
            set_led(COLOR_READY); // Back to Idle
            return;
        }
  }
  
  // Serial.println("Card Detected! Selecting...");
  
  // Select Card
  MFRC522::StatusCode status = mfrc522.PICC_Select(&mfrc522.uid);
  if (status == MFRC522::STATUS_OK) {
      // Check Debounce
      bool sameCard = false;
      if (mfrc522.uid.size == lastUidSize) {
          if (memcmp(mfrc522.uid.uidByte, lastUid, lastUidSize) == 0) {
              sameCard = true;
          }
      }

      if (!sameCard) {
          log_msg("New Card Selected!");
  set_led(COLOR_SCANNING); // Indicate active processing
          // Update Debounce State
          lastUidSize = mfrc522.uid.size;
          memcpy(lastUid, mfrc522.uid.uidByte, lastUidSize);
          missingCount = 0; // Reset missing count

          handle_card_read();
      } else {
          // Serial.println("Same Card - Debouncing");
          missingCount = 0; // Card is still here, keep alive
          // set_led(COLOR_READY); // Optional: Revert to idle
      }
      
      mfrc522.PICC_HaltA();
      mfrc522.PCD_StopCrypto1();
      set_led(COLOR_READY); // Back to Idle
  } else {
      Serial.print("Selection Failed. Status: ");
      String errorName = mfrc522.GetStatusCodeName(status);
      Serial.println(errorName);
      
      // Update WebUI if we were waiting
      if (webState != WEB_IDLE) {
          if (xSemaphoreTake(webMutex, 10 / portTICK_PERIOD_MS)) {
              webStatus = "Scan Failed: " + errorName;
              xSemaphoreGive(webMutex);
          }
      }
      
      // Count as missing? 
      // If we fail to select, we assume we lost it or it's glitching.
      // Incrementing missingCount allows eventual reset if it stays broken.
      missingCount++; 
      
      // If Timeout/Error, it might mean the card is not responsive or power is low or Reader confused
      Serial.println("Hard Resetting Reader to Recover...");
      flash_led(COLOR_ERROR, 100); // Short red blip
      mfrc522.PCD_Init(); 
      mfrc522.PCD_SetAntennaGain(mfrc522.RxGain_48dB);
  }
  
  // Debounce / Delay
  delay(50); 
}
