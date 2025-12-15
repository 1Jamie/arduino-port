#ifndef SERIAL_CLI_H
#define SERIAL_CLI_H

#include "config_storage.h"
#include <WiFi.h>

// Process a single command line
void process_command(String cmd) {
    cmd.trim();
    if (cmd.length() == 0) return;
    
    int spaceIndex = cmd.indexOf(' ');
    String action = (spaceIndex == -1) ? cmd : cmd.substring(0, spaceIndex);
    String args = (spaceIndex == -1) ? "" : cmd.substring(spaceIndex + 1);
    
    // Command Router
    if (action == "info") {
        Serial.println("--- Device Info ---");
        Serial.print("WiFi SSID: "); Serial.println(Config.wifi_ssid);
        Serial.print("WiFi Pass: "); Serial.println("******");
        Serial.print("Web User:  "); Serial.println(Config.web_user);
        Serial.print("Master Key: "); Serial.println("****** (Len: " + String(Config.master_secret.length()) + ")");
        Serial.print("IP Address: "); Serial.println(WiFi.localIP());
        Serial.println("-------------------");
    } 
    else if (action == "reboot") {
        Serial.println("Rebooting...");
        delay(100);
        ESP.restart();
    }
    else if (action == "reset") {
        Serial.println("Resetting Config to Defaults...");
        resetConfig();
        Serial.println("Done. Rebooting...");
        delay(1000);
        ESP.restart();
    }
    else if (action == "set_wifi") {
        // Format: set_wifi SSID PASSWORD
        int split = args.indexOf(' ');
        if (split == -1) {
            Serial.println("Error: Usage set_wifi <ssid> <password>");
            return;
        }
        String ssid = args.substring(0, split);
        String pass = args.substring(split+1);
        
        // Basic Quote Removal (lazy parsing)
        ssid.replace("\"", "");
        pass.replace("\"", "");
        
        Config.wifi_ssid = ssid;
        Config.wifi_pass = pass;
        saveConfig();
        Serial.println("WiFi Config Saved. Reboot to apply.");
    }
    else if (action == "set_auth") {
        int split = args.indexOf(' ');
        if (split == -1) {
            Serial.println("Error: Usage set_auth <user> <password>");
            return;
        }
        String user = args.substring(0, split);
        String pass = args.substring(split+1);
        Config.web_user = user;
        Config.web_pass = pass;
        saveConfig();
        Serial.println("Web Auth Config Saved. Reboot to apply.");
    }
    else if (action == "set_secret") {
        // Format: set_secret KEY
        String key = args;
        key.replace("\"", ""); // Trim quotes
        
        if (key.length() < 8) {
            Serial.println("Error: Secret too short!");
            return;
        }
        
        Config.master_secret = key;
        saveConfig();
        Serial.print("Master Secret Updated (Len: ");
        Serial.print(key.length());
        Serial.println("). WARNING: Old cards may be unreadable.");
        Serial.println("Reboot to apply.");
    }
    else {
        Serial.println("Unknown command: " + action);
        Serial.println("Commands: info, reboot, reset, set_wifi, set_auth, set_secret");
    }
}

void cli_check() {
    if (Serial.available()) {
        String line = Serial.readStringUntil('\n');
        process_command(line);
    }
}

#endif
