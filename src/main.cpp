/**
 * ============================================================================
 * Project: Smart Parking System using Ultrasonic Sensors (ESP32)
 * Framework: Arduino Core (ESP32 DevKit V1)
 * Features:
 *   - 4-Bay Ultrasonic Time-of-Flight Sensing (Time-Division Multiplexed)
 *   - Trimmed-Mean Outlier Filtering + 800ms Temporal Debounce State Machine
 *   - SSD1306 128x64 I2C Graphic OLED Dashboard
 *   - Hardware LEDC PWM SG90 Servo Barrier Gate Controller
 *   - Embedded Responsive Dark-Mode Web Telemetry Server
 *   - Dual Indicator LEDs per Slot + Acoustic Full-Lot Buzzer Alarm
 * ============================================================================
 */

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// --- OLED CONFIGURATION ---
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// --- WIFI & SERVER ---
const char* WIFI_SSID = "SMART_PARKING_NODE";
const char* WIFI_PASS = "embed1234";
WebServer server(80);

// --- ACTUATOR PINS & TIMERS ---
const int SERVO_PIN  = 18;
const int SERVO_CH   = 3;
const int SERVO_FREQ = 50;
const int SERVO_RES  = 10;
const int BUZZER_PIN = 19;

// --- HARDWARE PIN STRUCTURES ---
struct SensorPair {
    uint8_t trig;
    uint8_t echo;
};

struct IndicatorPair {
    uint8_t green;
    uint8_t red;
};

struct BaySlot {
    bool occupied;
    bool pendingState;
    unsigned long stateChangeTimestamp;
    float filteredDistanceCm;
};

const SensorPair SENSORS[4] = {
    {5, 17},   // Slot 1
    {16, 4},   // Slot 2
    {26, 33},  // Slot 3
    {32, 35}   // Slot 4
};

const IndicatorPair LEDS[4] = {
    {14, 2},   // Slot 1
    {27, 12},  // Slot 2
    {25, 23},  // Slot 3
    {15, 13}   // Slot 4
};

BaySlot slots[4];
const float OCCUPANCY_THRESHOLD_CM = 35.0f;
const int FILTER_SAMPLES           = 5;
const unsigned long DEBOUNCE_MS    = 800;

int angleToDuty(int angle) {
    float pulseMs = 0.5f + ((float)angle / 180.0f) * 2.0f;
    return (int)((pulseMs / 20.0f) * ((1 << SERVO_RES) - 1));
}

void setGateAngle(int angle) {
    ledcWrite(SERVO_CH, angleToDuty(angle));
}

long acquireRawEchoTime(uint8_t trig, uint8_t echo) {
    digitalWrite(trig, LOW);
    delayMicroseconds(4);
    digitalWrite(trig, HIGH);
    delayMicroseconds(10);
    digitalWrite(trig, LOW);
    return pulseIn(echo, HIGH, 30000);
}

float getFilteredDistance(uint8_t slotIdx) {
    float samples[FILTER_SAMPLES];
    uint8_t validCount = 0;

    for (int i = 0; i < FILTER_SAMPLES; i++) {
        long duration = acquireRawEchoTime(SENSORS[slotIdx].trig, SENSORS[slotIdx].echo);
        if (duration > 0) {
            samples[validCount++] = (float)duration / 58.3f;
        } else {
            samples[validCount++] = 400.0f;
        }
        delay(25);
    }

    float minVal = samples[0], maxVal = samples[0], sum = 0;
    for (int i = 0; i < FILTER_SAMPLES; i++) {
        if (samples[i] < minVal) minVal = samples[i];
        if (samples[i] > maxVal) maxVal = samples[i];
        sum += samples[i];
    }
    sum -= (minVal + maxVal);
    return (sum / (FILTER_SAMPLES - 2));
}

void updateBayIndicators(uint8_t slotIdx, bool isOccupied) {
    digitalWrite(LEDS[slotIdx].green, isOccupied ? LOW : HIGH);
    digitalWrite(LEDS[slotIdx].red,   isOccupied ? HIGH : LOW);
}

void triggerAlarmBuzzer() {
    digitalWrite(BUZZER_PIN, HIGH);
    delay(100);
    digitalWrite(BUZZER_PIN, LOW);
    delay(80);
    digitalWrite(BUZZER_PIN, HIGH);
    delay(100);
    digitalWrite(BUZZER_PIN, LOW);
}

void renderOLED(uint8_t availableCount) {
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);

    display.setCursor(18, 2);
    display.print(F("SMART PARKING"));
    display.drawFastHLine(0, 12, 128, SSD1306_WHITE);

    display.setCursor(4, 18);
    if (availableCount == 0) {
        display.print(F("STATUS: LOT FULL!"));
    } else {
        display.print(F("FREE SLOTS: "));
        display.print(availableCount);
        display.print(F(" / 4"));
    }

    for (int i = 0; i < 4; i++) {
        int x = (i % 2) * 64 + 4;
        int y = (i / 2) * 16 + 32;
        display.setCursor(x, y);
        display.print(F("S"));
        display.print(i + 1);
        display.print(F(": "));
        display.print(slots[i].occupied ? F("[OCC]") : F("[FREE]"));
    }
    display.display();
}

String buildDashboardHTML(uint8_t freeSlots) {
    String page = F("<!DOCTYPE html><html><head><meta charset='UTF-8'><meta http-equiv='refresh' content='2'/>"
                    "<meta name='viewport' content='width=device-width,initial-scale=1.0'>"
                    "<title>Live Parking Telemetry</title><style>"
                    "* { box-sizing: border-box; margin: 0; padding: 0; }"
                    "body{font-family:'Segoe UI',Roboto,sans-serif;background:#0d1117;color:#c9d1d9;display:flex;justify-content:center;align-items:center;min-height:100vh;padding:20px;}"
                    ".card{background:#161b22;border:1px solid #30363d;border-radius:16px;padding:28px;max-width:440px;width:100%;box-shadow:0 12px 30px rgba(0,0,0,0.6);text-align:center;}"
                    "h2{color:#58a6ff;margin-bottom:8px;font-size:24px;font-weight:700;}"
                    ".subtitle{color:#8b949e;font-size:13px;margin-bottom:20px;letter-spacing:0.5px;}"
                    ".metric-box{background:#21262d;border:1px solid #30363d;border-radius:12px;padding:16px;margin-bottom:24px;}"
                    ".metric-val{font-size:32px;font-weight:800;color:");
    page += (freeSlots == 0 ? F("#f85149;") : F("#3fb950;"));
    page += F("} .metric-label{font-size:12px;color:#8b949e;text-transform:uppercase;margin-top:4px;}"
              ".slot-grid{display:grid;grid-template-columns:1fr 1fr;gap:12px;}"
              ".slot{border-radius:10px;padding:16px;display:flex;flex-direction:column;align-items:center;font-weight:600;transition:transform 0.2s;}"
              ".slot:hover{transform:translateY(-2px);}"
              ".free{background:rgba(46,160,67,0.15);border:1px solid #2ea043;color:#3fb950;}"
              ".occ{background:rgba(248,81,73,0.15);border:1px solid #da3633;color:#f85149;}"
              ".dist{font-size:11px;opacity:0.8;margin-top:6px;font-family:monospace;}"
              "</style></head><body><div class='card'>"
              "<h2>SMART PARKING NODE</h2>"
              "<div class='subtitle'>Real-Time Edge Sensor Telemetry</div>"
              "<div class='metric-box'><div class='metric-val'>");
    page += String(freeSlots) + F(" / 4</div><div class='metric-label'>");
    page += (freeSlots == 0 ? F("LOT CAPACITY FULL - GATE LOCKED") : F("AVAILABLE PARKING BAYS"));
    page += F("</div></div><div class='slot-grid'>");

    for (int i = 0; i < 4; i++) {
        page += F("<div class='slot ");
        page += (slots[i].occupied ? F("occ'><div>Slot ") : F("free'><div>Slot "));
        page += String(i + 1) + F("</div><div style='font-size:18px;margin-top:4px;'>") + (slots[i].occupied ? F("OCCUPIED") : F("FREE")) + F("</div>");
        page += F("<div class='dist'>Dist: ") + String(slots[i].filteredDistanceCm, 1) + F(" cm</div></div>");
    }
    page += F("</div></div></body></html>");
    return page;
}

void handleHTTPRoot() {
    uint8_t freeCount = 0;
    for (int i = 0; i < 4; i++) {
        if (!slots[i].occupied) freeCount++;
    }
    server.send(200, "text/html", buildDashboardHTML(freeCount));
}

void setup() {
    Serial.begin(115200);
    Wire.begin(21, 22);

    pinMode(BUZZER_PIN, OUTPUT);
    digitalWrite(BUZZER_PIN, LOW);

    if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
        Serial.println(F("[ERR] SSD1306 allocation failed"));
    }
    display.clearDisplay();
    display.display();

    for (uint8_t i = 0; i < 4; i++) {
        pinMode(SENSORS[i].trig, OUTPUT);
        pinMode(SENSORS[i].echo, INPUT);
        pinMode(LEDS[i].green, OUTPUT);
        pinMode(LEDS[i].red, OUTPUT);

        slots[i].occupied = false;
        slots[i].pendingState = false;
        slots[i].stateChangeTimestamp = 0;
        slots[i].filteredDistanceCm = 400.0f;
        updateBayIndicators(i, false);
    }

    ledcSetup(SERVO_CH, SERVO_FREQ, SERVO_RES);
    ledcAttachPin(SERVO_PIN, SERVO_CH);
    setGateAngle(0);

    WiFi.mode(WIFI_AP);
    WiFi.softAP(WIFI_SSID, WIFI_PASS);
    Serial.print(F("[INFO] SoftAP Online. Node IP: "));
    Serial.println(WiFi.softAPIP());

    server.on("/", handleHTTPRoot);
    server.begin();
    renderOLED(4);
    Serial.println(F("[SYSTEM] Initialization Complete."));
}

void loop() {
    server.handleClient();
    unsigned long currentMillis = millis();

    // 1. Sense and filter 4 bays
    for (uint8_t i = 0; i < 4; i++) {
        float distance = getFilteredDistance(i);
        slots[i].filteredDistanceCm = distance;
        bool rawDecision = (distance < OCCUPANCY_THRESHOLD_CM);

        if (rawDecision != slots[i].occupied) {
            if (!slots[i].pendingState) {
                slots[i].pendingState = true;
                slots[i].stateChangeTimestamp = currentMillis;
            } else if (currentMillis - slots[i].stateChangeTimestamp >= DEBOUNCE_MS) {
                slots[i].occupied = rawDecision;
                slots[i].pendingState = false;
                updateBayIndicators(i, slots[i].occupied);
                Serial.printf("[EVENT] Bay %d -> %s (%.1f cm)\n", i + 1, slots[i].occupied ? "OCCUPIED" : "FREE", distance);
            }
        } else {
            slots[i].pendingState = false;
        }
    }

    // 2. Count availability
    uint8_t freeCount = 0;
    for (uint8_t i = 0; i < 4; i++) {
        if (!slots[i].occupied) freeCount++;
    }

    // 3. Update OLED
    static unsigned long lastDisplayUpdate = 0;
    if (currentMillis - lastDisplayUpdate >= 400) {
        renderOLED(freeCount);
        lastDisplayUpdate = currentMillis;
    }

    // 4. Autonomous barrier actuation demo
    static unsigned long lastGateDecision = 0;
    if (currentMillis - lastGateDecision >= 4000) {
        if (freeCount > 0) {
            setGateAngle(90);
            delay(1500);
            setGateAngle(0);
        } else {
            setGateAngle(0);
            triggerAlarmBuzzer();
        }
        lastGateDecision = currentMillis;
    }
}