# RFID Pass - Arduino Port (ESP32-S3)

**High-Performance, Dual-Core RFID Password Manager & Authenticator**

This project is a robust Arduino/C++ port of the RFID Pass system, specifically optimized for the **ESP32-S3**. It leverages the dual-core architecture to run RFID scanning logic entirely independently of the WiFi and Web Interface, ensuring zero-latency card detection even while hosting a rich web dashboard.

## ✨ Key Features

### 🚀 Performance & Architecture
-   **Dual-Core Split**:
    -   **Core 1 (RFID Task)**: Dedicated tight loop for MFRC522 interaction. Polling is never interrupted by network traffic.
    -   **Core 0 (Web/System)**: Handles WiFi, HTTP Server, WebSockets, and Config management.
-   **Robustness**: includes automatic hardware recovery (re-init) if the RFID reader glitches or experiences brownouts.

### 🌐 Enhanced Web Interface 
The device hosts a modern, responsive **Single Page Application (SPA)** stored in program memory:
-   **Dashboard**: Tabs for **Write**, **Read**, **Settings**, and **Console**.
-   **Real-Time Console**: View device logs instantly in your browser via **WebSockets** (no USB connection required).
-   **Device Configuration**: Change **WiFi SSID/Password** and **Web Admin Credentials** directly from the "Settings" tab without recompiling code.
-   **Visual Feedback**: The UI updates in real-time to show scan status ("Waiting for card...", "Success", "Error").

### 🔐 Security & Storage
The system uses a security model based on **Anti-Cloning UID Binding**:
-   **Encryption**: Data stored on cards is encrypted using a cryptographic XOR stream cipher.
-   **Key Derivation**: The encryption key is dynamically derived from the unique **Card UID** and a device-specific **MASTER_SECRET**.
-   **The Result**: If a card is cloned to a new tag (which will inherently have a different UID, unless it's a special "Magic" card), the derived key will be incorrect. The cloned card will decrypt to garbage.
-   **Magic Header**: Every card includes a validation header (`PfId`, `PfUs`, `PfMc`, `Pf2F`) to verify successful decryption before attempting to type output.

### 🛠 Versatile Card Types
1.  **Password**: Types a static password.
2.  **Username + Password**: Types `Username` -> `TAB` -> `Password` -> `ENTER`.
3.  **TOTP Authenticator**: Generates a valid Time-based One-Time Password (2FA) using the device's NTP-synced clock.
    -   *Note*: Requires active WiFi connection to sync time on boot.
4.  **Macro**: Executes keyboard command sequences (Rubby Ducky style).

---

## 🔌 Hardware Setup

**Target Board**: ESP32-S3 (e.g., Freenove ESP32-S3, DevKitC-1).
**RFID Module**: MFRC522 (RC522).

| ESP32-S3 Pin | MFRC522 Pin | Function |
| :--- | :--- | :--- |
| **GPIO 10** | SDA (SS) | SPI Chip Select |
| **GPIO 11** | MOSI | SPI Data In |
| **GPIO 12** | SCK | SPI Clock |
| **GPIO 13** | MISO | SPI Data Out |
| **GPIO 9** | RST | Reset |
| **GPIO 48** | - | **Status LED** (Built-in NeoPixel) |
| 3.3V | 3.3V | VCC |
| GND | GND | Ground |

---

## 📦 Dependencies

You must install the following libraries via the **Arduino Library Manager** or `arduino-cli`:

| Library Name | Author | Purpose |
| :--- | :--- | :--- |
| **MFRC522** | GithubCommunity | RFID Reader communication |
| **Adafruit NeoPixel** | Adafruit | Status LED control |
| **WebSockets** | Markus Sattler | Real-time console logs in WebUI |

*Note: `WiFi`, `WebServer`, `USB`, `Preferences` are built-in to the ESP32 Core.*

---

## 🛠 Compilation & Upload

> [!IMPORTANT]
> **Partition Scheme**: The firmware includes a rich WebUI and libraries that exceed the default app partition size (1.25MB). You **MUST** compile with the `huge_app` partition scheme (3MB App, No OTA).

### 1. Configure Secrets (Defaults)
Open `rfid_pass/secrets.h` and set your **fallback** credentials. These are used if the device is reset or has no config in flash.
```c
#define SECRET_SSID "MyWiFi"
#define SECRET_PASS "MyPassword"
#define MASTER_SECRET "ChangeThisToSomethingRandomAndSecure" 
```

### 2. Compile
Use the `PartitionScheme=huge_app` flag:
```bash
arduino-cli compile --fqbn esp32:esp32:esp32s3:PartitionScheme=huge_app ./rfid_pass.ino
```

### 3. Upload
```bash
arduino-cli upload -p /dev/ttyACM0 --fqbn esp32:esp32:esp32s3:PartitionScheme=huge_app ./rfid_pass.ino
```

---

## 📖 User Guide

### Status LED Color Codes
| Color | Status |
| :--- | :--- |
| 🔵 **Blue** | Booting / Initializing |
| 🟡 **Yellow** | Connecting to WiFi |
| 🟣 **Magenta** | **Idle / Ready** (Waiting for card) |
| 🟢 **Green (Flash)** | **Success** (Read/Write OK) |
| 🔴 **Red (Flash)** | **Error** (Read fail, Auth fail, WiFi fail) |
| 🟣 **Purple** | **Write Mode Active** (WebUI waiting for card) |
| 🟠 **Orange** | **Wipe Mode Active** (WebUI waiting for card) |

### Web Interface
1.  Connect to the same WiFi as the device.
2.  Open your browser to `http://<DEVICE_IP>/` (Find IP in Serial Monitor or Router).
3.  Login (Default: `admin` / `password`).
4.  **Use Tabs**:
    -   **Write**: Select a type (Pass, User, TOTP, Macro), fill fields, click "Burn", then tap card.
    -   **Read**: Click "Scan", tap card to view decrypted data.
    -   **Settings**: Update WiFi or Web Admin credentials. **Requires Restart**.
    -   **Console**: Watch live debug logs.

### Serial CLI
You can also manage the device via USB Serial (Baud: 115200):
-   `help`: Show commands.
-   `status`: Show current IP and Time status.
-   `set_wifi <ssid> <pass>`: Update WiFi creds.
-   `set_admin <user> <pass>`: Update WebUI creds.
-   `reboot`: Restart device.

---

## ⌨️ Advanced Macro Format (Rubber Ducky)

The system supports advanced macros. Macros can include plain text, key presses, key combinations, and delays.

### Syntax
*   **Plain Text**: Type text directly (e.g., `hello world`)
*   **Single Keys**: `{KEY:ENTER}`, `{KEY:TAB}`, `{KEY:SPACE}`
*   **Combinations**: `{COMBO:CTRL+C}`, `{COMBO:ALT+TAB}`, `{COMBO:WIN+R}`
*   **Delays**: `{DELAY:500}` (milliseconds)

### Supported Keys
*   `ENTER`, `TAB`, `SPACE`, `BACKSPACE`, `DELETE`, `ESCAPE`
*   `UP`, `DOWN`, `LEFT`, `RIGHT`
*   `F1` - `F12`
*   Modifiers: `CTRL` (or `CONTROL`), `SHIFT`, `ALT`, `GUI` (or `WIN`/`CMD`)

### Examples
**Open Command Prompt (Windows)**:
```
{COMBO:WIN+R}{DELAY:200}cmd{KEY:ENTER}
```

**Type a long command**:
```
echo "Hello World" > test.txt{KEY:ENTER}
```

---

## 🔐 2FA (TOTP) Details

The device can act as a physical hardware 2FA token.

1.  **Usage**: When setting up 2FA, choose "enter key manually" to get the Base32 secret (e.g., `JBSWY3DPEHPK3PXP`).
2.  **Write**: Use the WebUI (Type: TOTP) to write this secret to a card.
3.  **Scan**: Scanning the card types the current 6-digit code.

**Crucial Requirement**: The ESP32 **must have a valid WiFi connection** to sync its internal clock via NTP. If the time is wrong or not synced (e.g., no WiFi), the generated codes will be invalid.
