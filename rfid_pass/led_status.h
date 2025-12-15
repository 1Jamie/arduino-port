#ifndef LED_STATUS_H
#define LED_STATUS_H

#include <Adafruit_NeoPixel.h>

#define LED_PIN 48
#define NUM_LEDS 1

Adafruit_NeoPixel strip(NUM_LEDS, LED_PIN, NEO_GRB + NEO_KHZ800);

// Colors (R, G, B)
const uint32_t COLOR_OFF = strip.Color(0, 0, 0);
const uint32_t COLOR_BOOT = strip.Color(0, 0, 100);       // Blue
const uint32_t COLOR_WIFI_CONNECT = strip.Color(50, 50, 0); // Yellow
const uint32_t COLOR_WIFI_OK = strip.Color(0, 50, 0);       // Green
const uint32_t COLOR_READY = strip.Color(10, 0, 20);        // Dim Magenta/Purple
const uint32_t COLOR_SCANNING = strip.Color(20, 20, 20);    // Dim White
const uint32_t COLOR_SUCCESS = strip.Color(0, 255, 0);      // Bright Green
const uint32_t COLOR_ERROR = strip.Color(255, 0, 0);        // Red
const uint32_t COLOR_WRITE = strip.Color(100, 0, 100);      // Purple
const uint32_t COLOR_WIPE = strip.Color(255, 100, 0);       // Orange

void setup_led() {
    strip.begin();
    strip.show(); // Initialize all pixels to 'off'
    strip.setBrightness(50); // Moderate brightness
}

void set_led(uint32_t color) {
    strip.setPixelColor(0, color);
    strip.show();
}

void flash_led(uint32_t color, int duration_ms) {
    strip.setPixelColor(0, color);
    strip.show();
    delay(duration_ms);
    strip.setPixelColor(0, COLOR_READY); // Revert to Ready
    strip.show();
}

#endif
