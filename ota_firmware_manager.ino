#include <Preferences.h>
#include <LittleFS.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <Update.h>
#include "esp_system.h"

Preferences prefs;

//////////////////////////////////////////////////////////////
// CONFIGURATION
//////////////////////////////////////////////////////////////

const char* WIFI_SSID = "YOUR_WIFI";
const char* WIFI_PASS = "YOUR_PASSWORD";

const char* FW_URL = "http://YOUR_SERVER/firmware.bin";

// Replace with checksum computed from EXACT firmware.bin
uint32_t expectedChecksum = 347812349;

//////////////////////////////////////////////////////////////
// OTA STATE MACHINE
//////////////////////////////////////////////////////////////

enum OTAState {
    IDLE,
    DOWNLOADING,
    VERIFYING,
    SWITCHING,
    PENDING_VERIFY,
    VALID,
    INVALID,
    ROLLBACK,
    SAFE_MODE
};

OTAState otaState = IDLE;

int failureCounter = 0;
const int FAILURE_THRESHOLD = 3;

//////////////////////////////////////////////////////////////
// LOGGING (LittleFS)
//////////////////////////////////////////////////////////////

void logEvent(String msg) {
    File file = LittleFS.open("/log.txt", "a");
    if (!file) return;
    file.println(msg);
    file.close();
}

//////////////////////////////////////////////////////////////
// NVS STORAGE
//////////////////////////////////////////////////////////////

void saveFailureCounter() {
    prefs.begin("sys", false);
    prefs.putInt("fail", failureCounter);
    prefs.end();
}

void loadFailureCounter() {
    prefs.begin("sys", true);
    failureCounter = prefs.getInt("fail", 0);
    prefs.end();
}

void saveOTAState() {
    prefs.begin("sys", false);
    prefs.putInt("state", (int)otaState);
    prefs.end();
}

void loadOTAState() {
    prefs.begin("sys", true);
    otaState = (OTAState)prefs.getInt("state", IDLE);
    prefs.end();
}

//////////////////////////////////////////////////////////////
// RESET LOGIC
//////////////////////////////////////////////////////////////

bool isFailureReset(esp_reset_reason_t reason) {
    return (reason == ESP_RST_PANIC || reason == ESP_RST_WDT);
}

//////////////////////////////////////////////////////////////
// WIFI CONNECT
//////////////////////////////////////////////////////////////

bool connectWiFi() {
    WiFi.begin(WIFI_SSID, WIFI_PASS);

    Serial.print("Connecting WiFi");
    for (int i = 0; i < 20; i++) {
        if (WiFi.status() == WL_CONNECTED) {
            Serial.println(" → Connected");
            return true;
        }
        delay(500);
        Serial.print(".");
    }

    Serial.println(" → Failed");
    return false;
}

//////////////////////////////////////////////////////////////
// PENDING_VERIFY BOOT LOGIC (NEW)
//////////////////////////////////////////////////////////////

void handlePendingVerify() {

    if (otaState != PENDING_VERIFY)
        return;

    Serial.println("Pending Verification Firmware Boot");

    // Deterministic demo behavior (always healthy for now)
    bool firmwareHealthy = true;

    if (firmwareHealthy) {
        otaState = VALID;
        saveOTAState();

        Serial.println("Firmware Verified → VALID");
        logEvent("STATE → VALID");
    } else {
        otaState = INVALID;
        saveOTAState();

        Serial.println("Firmware Verification Failed → INVALID");
        logEvent("STATE → INVALID");
    }
}

//////////////////////////////////////////////////////////////
// OTA ENGINE WITH CHECKSUM
//////////////////////////////////////////////////////////////

void performOTA() {

    if (!connectWiFi()) {
        Serial.println("OTA Abort → WiFi Failed");
        logEvent("OTA FAILED: WIFI");
        return;
    }

    HTTPClient http;
    http.begin(FW_URL);

    int httpCode = http.GET();
    if (httpCode != HTTP_CODE_OK) {
        Serial.println("OTA Abort → HTTP Error");
        logEvent("OTA FAILED: HTTP");
        http.end();
        return;
    }

    int contentLength = http.getSize();
    WiFiClient * stream = http.getStreamPtr();

    if (!Update.begin(contentLength)) {
        Serial.println("OTA Abort → Update Begin Failed");
        logEvent("OTA FAILED: UPDATE BEGIN");
        http.end();
        return;
    }

    Serial.println("Downloading firmware...");

    uint32_t checksum = 0;
    uint8_t buffer[256];

    while (http.connected() && (contentLength > 0 || contentLength == -1)) {

        size_t size = stream->available();
        if (size) {

            int c = stream->readBytes(buffer, min(size, sizeof(buffer)));

            for (int i = 0; i < c; i++)
                checksum += buffer[i];

            Update.write(buffer, c);

            if (contentLength > 0)
                contentLength -= c;
        }

        delay(1);
    }

    checksum &= 0xFFFFFFFF;

    Serial.print("Computed Checksum → ");
    Serial.println(checksum);

    if (checksum != expectedChecksum) {
        Serial.println("OTA Rejected → Checksum Mismatch");
        logEvent("OTA FAILED: CHECKSUM");
        Update.abort();
        http.end();
        return;
    }

    if (!Update.end()) {
        Serial.println("OTA Abort → Update End Failed");
        logEvent("OTA FAILED: END");
        http.end();
        return;
    }

    Serial.println("OTA Success → Rebooting");
    logEvent("OTA SUCCESS");

    otaState = PENDING_VERIFY;
    saveOTAState();
    logEvent("STATE → PENDING_VERIFY");

    delay(500);
    ESP.restart();
}

//////////////////////////////////////////////////////////////
// SETUP
//////////////////////////////////////////////////////////////

void setup() {
    Serial.begin(115200);
    delay(1000);

    LittleFS.begin();

    Serial.println("\n=== System Boot ===");

    loadOTAState();
    loadFailureCounter();

    handlePendingVerify();

    esp_reset_reason_t reason = esp_reset_reason();

    Serial.print("Reset Reason → ");
    Serial.println(reason);

    if (isFailureReset(reason)) {
        failureCounter++;
        logEvent("FAILURE RESET");
    }

    saveFailureCounter();

    Serial.print("Failure Counter → ");
    Serial.println(failureCounter);

    if (failureCounter >= FAILURE_THRESHOLD) {
        otaState = SAFE_MODE;
        saveOTAState();
        logEvent("ENTER SAFE MODE");
    }
}

//////////////////////////////////////////////////////////////
// LOOP
//////////////////////////////////////////////////////////////

void loop() {

    if (Serial.available()) {
        char c = Serial.read();

        if (c == 'u') {
            Serial.println("Starting OTA...");
            otaState = DOWNLOADING;
            saveOTAState();

            performOTA();
        }

        if (c == 'c') {
            Serial.println("Crash Triggered");
            abort();
        }
    }
}
