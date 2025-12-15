#ifndef CONFIG_STORAGE_H
#define CONFIG_STORAGE_H

#include <Preferences.h>
#include "secrets.h"

struct ConfigData {
    String wifi_ssid;
    String wifi_pass;
    String web_user;
    String web_pass;
    String master_secret;
};

ConfigData Config;
Preferences preferences;

void loadConfig() {
    preferences.begin("rfid-config", false); // Read/Write
    
    // Load or Default
    Config.wifi_ssid = preferences.getString("ssid", SECRET_SSID);
    Config.wifi_pass = preferences.getString("pass", SECRET_PASS);
    Config.web_user = preferences.getString("w_user", WEB_USER);
    Config.web_pass = preferences.getString("w_pass", WEB_PASS);
    Config.master_secret = preferences.getString("m_key", MASTER_SECRET);
    
    // Check for empty master secret (dangerous)
    if (Config.master_secret.length() == 0) {
        Config.master_secret = "ChangeMeThisIsUnsafe"; 
    }
    
    preferences.end();
}

void saveConfig() {
    preferences.begin("rfid-config", false);
    
    preferences.putString("ssid", Config.wifi_ssid);
    preferences.putString("pass", Config.wifi_pass);
    preferences.putString("w_user", Config.web_user);
    preferences.putString("w_pass", Config.web_pass);
    preferences.putString("m_key", Config.master_secret);
    
    preferences.end();
}

void resetConfig() {
    preferences.begin("rfid-config", false);
    preferences.clear();
    preferences.end();
    // Reload defaults
    loadConfig();
}

#endif
