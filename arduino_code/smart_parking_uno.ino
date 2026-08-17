#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>

#define PIN_PIR             2
#define PIN_DHT             4
#define PIN_LDR             A0
#define PIN_BTN_LIGHT       7
#define PIN_BTN_FAN         8
#define PIN_SW_SECURITY     9
#define PIN_RELAY_LIGHT     10
#define PIN_RELAY_FAN       11
#define PIN_BUZZER          12
#define PIN_LED_SECURITY    13

#define DHTTYPE             DHT11

const int   DARKNESS_THRESHOLD  = 400;
const float TEMP_HIGH_THRESHOLD = 30.0;
const float TEMP_HYSTERESIS     = 2.0;
const unsigned long LIGHT_TIMEOUT_MS = 10000;

LiquidCrystal_I2C lcd(0x27, 16, 2);
DHT dht(PIN_DHT, DHTTYPE);

struct SystemSensors {
    int   ldrRaw;
    bool  isDark;
    bool  motionDetected;
    float temperature;
    float humidity;
    bool  sensorReadSuccess;
};

struct SystemOutputs {
    bool lightState;
    bool fanState;
    bool securityAlarmActive;
    bool manualOverrideActive;
};

SystemSensors sensors;
SystemOutputs outputs;

unsigned long lastSensorReadTime = 0;
unsigned long lastDisplayTime    = 0;
unsigned long lastMotionTime     = 0;
const unsigned long SENSOR_INTERVAL_MS  = 1000;
const unsigned long DISPLAY_INTERVAL_MS = 500;

void readSensors() {
    sensors.ldrRaw = analogRead(PIN_LDR);
    sensors.isDark = (sensors.ldrRaw <= DARKNESS_THRESHOLD);

    sensors.motionDetected = (digitalRead(PIN_PIR) == HIGH);
    if (sensors.motionDetected) {
        lastMotionTime = millis();
    }

    float t = dht.readTemperature();
    float h = dht.readHumidity();

    if (isnan(t) || isnan(h)) {
        sensors.sensorReadSuccess = false;
    } else {
        sensors.temperature = t;
        sensors.humidity = h;
        sensors.sensorReadSuccess = true;
    }
}

void evaluateControlLogic() {
    bool securityArmed = (digitalRead(PIN_SW_SECURITY) == LOW);

    if (securityArmed && sensors.motionDetected) {
        outputs.securityAlarmActive = true;
    } else if (!securityArmed) {
        outputs.securityAlarmActive = false;
    }

    bool manualLightPressed = (digitalRead(PIN_BTN_LIGHT) == LOW);
    bool manualFanPressed   = (digitalRead(PIN_BTN_FAN) == LOW);

    if (manualLightPressed || manualFanPressed) {
        outputs.manualOverrideActive = true;
        if (manualLightPressed) outputs.lightState = true;
        if (manualFanPressed)   outputs.fanState   = true;
    } else {
        outputs.manualOverrideActive = false;

        if (sensors.isDark && sensors.motionDetected) {
            outputs.lightState = true;
        } else if (millis() - lastMotionTime > LIGHT_TIMEOUT_MS) {
            outputs.lightState = false;
        }

        if (sensors.sensorReadSuccess) {
            if (sensors.temperature >= TEMP_HIGH_THRESHOLD) {
                outputs.fanState = true;
            } else if (sensors.temperature <= (TEMP_HIGH_THRESHOLD - TEMP_HYSTERESIS)) {
                outputs.fanState = false;
            }
        }
    }
}

void writePhysicalOutputs() {
    digitalWrite(PIN_RELAY_LIGHT, outputs.lightState ? HIGH : LOW);
    digitalWrite(PIN_RELAY_FAN, outputs.fanState ? HIGH : LOW);
    digitalWrite(PIN_BUZZER, outputs.securityAlarmActive ? HIGH : LOW);
    digitalWrite(PIN_LED_SECURITY, outputs.securityAlarmActive ? HIGH : LOW);
}

void updateDisplay() {
    if (outputs.securityAlarmActive) {
        lcd.setCursor(0, 0);
        lcd.print("** INTRUSION! **");
        lcd.setCursor(0, 1);
        lcd.print("ALARM ACTIVATED ");
        return;
    }

    lcd.setCursor(0, 0);
    lcd.print("T:");
    if (sensors.sensorReadSuccess) {
        lcd.print((int)sensors.temperature);
        lcd.print((char)223);
        lcd.print("C ");
    } else {
        lcd.print("ERR ");
    }

    lcd.print("L:");
    lcd.print(sensors.isDark ? "DARK " : "BRT  ");

    lcd.setCursor(0, 1);
    if (outputs.manualOverrideActive) {
        lcd.print("MAN: ");
    } else {
        lcd.print("AUT: ");
    }
    lcd.print("L:");
    lcd.print(outputs.lightState ? "ON " : "OF ");
    lcd.print("F:");
    lcd.print(outputs.fanState ? "ON" : "OF");
}

void setup() {
    Serial.begin(115200);

    pinMode(PIN_PIR, INPUT);
    pinMode(PIN_LDR, INPUT);
    pinMode(PIN_BTN_LIGHT, INPUT_PULLUP);
    pinMode(PIN_BTN_FAN, INPUT_PULLUP);
    pinMode(PIN_SW_SECURITY, INPUT_PULLUP);

    pinMode(PIN_RELAY_LIGHT, OUTPUT);
    pinMode(PIN_RELAY_FAN, OUTPUT);
    pinMode(PIN_BUZZER, OUTPUT);
    pinMode(PIN_LED_SECURITY, OUTPUT);

    digitalWrite(PIN_RELAY_LIGHT, LOW);
    digitalWrite(PIN_RELAY_FAN, LOW);
    digitalWrite(PIN_BUZZER, LOW);
    digitalWrite(PIN_LED_SECURITY, LOW);

    dht.begin();
    
    lcd.init();
    lcd.backlight();
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Smart Home Ctrl");
    lcd.setCursor(0, 1);
    lcd.print("Booting v1.0.0..");
    delay(1500);
    lcd.clear();
}

void loop() {
    unsigned long currentMillis = millis();

    if (currentMillis - lastSensorReadTime >= SENSOR_INTERVAL_MS) {
        lastSensorReadTime = currentMillis;
        readSensors();
    }

    evaluateControlLogic();
    writePhysicalOutputs();

    if (currentMillis - lastDisplayTime >= DISPLAY_INTERVAL_MS) {
        lastDisplayTime = currentMillis;
        updateDisplay();
    }
}