#ifndef MACRO_UTILS_H
#define MACRO_UTILS_H

#include <Arduino.h>
#include <USBHIDKeyboard.h>

extern USBHIDKeyboard Keyboard;

// Helper to find key from string
uint8_t get_keycode(String keyName) {
    keyName.toUpperCase();
    if (keyName == "ENTER") return KEY_RETURN;
    if (keyName == "TAB") return KEY_TAB;
    if (keyName == "SPACE") return ' '; 
    if (keyName == "BACKSPACE") return KEY_BACKSPACE;
    if (keyName == "DELETE") return KEY_DELETE;
    if (keyName == "ESCAPE") return KEY_ESC;
    if (keyName == "UP") return KEY_UP_ARROW;
    if (keyName == "DOWN") return KEY_DOWN_ARROW;
    if (keyName == "LEFT") return KEY_LEFT_ARROW;
    if (keyName == "RIGHT") return KEY_RIGHT_ARROW;
    // ... add more as needed
    return 0; // Unknown
}

void execute_macro(String macroText) {
    int len = macroText.length();
    int i = 0;
    
    while (i < len) {
        if (macroText[i] == '{') {
            int end = macroText.indexOf('}', i);
            if (end == -1) break;
            
            String cmdContent = macroText.substring(i+1, end);
            i = end + 1;
            
            if (cmdContent.indexOf(':') != -1) {
                int split = cmdContent.indexOf(':');
                String type = cmdContent.substring(0, split);
                String val = cmdContent.substring(split+1);
                type.toUpperCase();
                
                if (type == "KEY") {
                    uint8_t k = get_keycode(val);
                    if (k) Keyboard.write(k);
                }
                else if (type == "DELAY") {
                    delay(val.toInt());
                }
                else if (type == "STRING") {
                    Keyboard.print(val);
                }
                // COMBO is trickier in Arduino USBHID, skipping for MVP unless strictly needed.
                // CircuitPython uses press(), this lib has press().
            }
        } else {
            // Regular char
            Keyboard.write(macroText[i]);
            i++;
        }
    }
}

#endif
