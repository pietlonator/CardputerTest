#include <Arduino.h>
#include <M5Cardputer.h>
#include "USB.h"
#include "USBCDC.h"

USBCDC PhotonUSB;

String rxLine;
String lastRx = "(keine Daten)";
String lastHex = "(keine Daten)";
String lastTx = "(nichts gesendet)";
String usbEvent = "START";

uint32_t rxBytes = 0;
uint32_t txBytes = 0;
uint32_t lastDraw = 0;

bool usbConnected = false;
bool dirty = true;

void usbEventCallback(
    void* arg,
    esp_event_base_t event_base,
    int32_t event_id,
    void* event_data
) {
    if (event_base == ARDUINO_USB_EVENTS) {
        switch (event_id) {
            case ARDUINO_USB_STARTED_EVENT:
                usbEvent = "USB STARTED";
                break;

            case ARDUINO_USB_STOPPED_EVENT:
                usbEvent = "USB STOPPED";
                usbConnected = false;
                break;

            case ARDUINO_USB_SUSPEND_EVENT:
                usbEvent = "USB SUSPEND";
                break;

            case ARDUINO_USB_RESUME_EVENT:
                usbEvent = "USB RESUME";
                break;
        }
    }

    if (event_base == ARDUINO_USB_CDC_EVENTS) {
        switch (event_id) {
            case ARDUINO_USB_CDC_CONNECTED_EVENT:
                usbEvent = "CDC CONNECTED";
                break;

            case ARDUINO_USB_CDC_DISCONNECTED_EVENT:
                usbEvent = "CDC DISCONNECTED";
                usbConnected = false;
                break;

            case ARDUINO_USB_CDC_LINE_STATE_EVENT:
                usbEvent = "CDC LINE STATE";
                break;
        }
    }

    dirty = true;
}

void redraw() {
    auto &d = M5Cardputer.Display;

    d.fillScreen(TFT_BLACK);
    d.setTextSize(1);
    d.setTextWrap(true);
    d.setCursor(2, 2);

    d.setTextColor(TFT_CYAN);
    d.println("PHOTON USB DIAG v0.2");

    d.setTextColor(usbConnected ? TFT_GREEN : TFT_RED);
    d.printf("USB: %s\n",
             usbConnected ? "OFFEN" : "WARTET");

    d.setTextColor(TFT_YELLOW);
    d.print("Event: ");
    d.println(usbEvent.substring(0, 26));

    d.setTextColor(TFT_WHITE);
    d.printf("RX: %lu  TX: %lu\n",
             (unsigned long)rxBytes,
             (unsigned long)txBytes);

    d.setTextColor(TFT_GREEN);
    d.println("RX ASCII:");
    d.println(lastRx.substring(0, 55));

    d.setTextColor(TFT_CYAN);
    d.println("RX HEX:");
    d.println(lastHex.substring(0, 55));

    d.setTextColor(TFT_YELLOW);
    d.print("TX: ");
    d.println(lastTx.substring(0, 28));

    d.setTextColor(TFT_WHITE);
    d.println("ENTER = PING senden");

    dirty = false;
    lastDraw = millis();
}

void sendPing() {
    const char msg[] = "PING\n";

    size_t n = PhotonUSB.write(
        (const uint8_t*)msg,
        sizeof(msg) - 1
    );

    txBytes += n;

    if (n == sizeof(msg) - 1) {
        lastTx = "PING gesendet";
    } else {
        lastTx = "PING nicht gesendet";
    }

    dirty = true;
}

void setup() {
    auto cfg = M5.config();

    M5Cardputer.begin(cfg, true);

    M5Cardputer.Display.setRotation(1);
    M5Cardputer.Display.setTextWrap(true);

    USB.onEvent(usbEventCallback);
    PhotonUSB.onEvent(usbEventCallback);

    PhotonUSB.begin(115200);
    USB.begin();

    redraw();
}

void loop() {
    M5Cardputer.update();

    bool connectedNow = (bool)PhotonUSB;

    if (connectedNow != usbConnected) {
        usbConnected = connectedNow;
        dirty = true;
    }

    for (int i = 0;
         i < 256 && PhotonUSB.available();
         i++) {

        int c = PhotonUSB.read();

        if (c < 0) break;

        rxBytes++;

        char hex[5];
        snprintf(hex, sizeof(hex), "%02X ", c & 0xFF);

        lastHex += hex;

        if (lastHex.length() > 100) {
            lastHex.remove(0, lastHex.length() - 100);
        }

        if (c == '\n' || c == '\r') {
            if (rxLine.length()) {
                lastRx = rxLine;
                rxLine = "";
            }
        } else if (c >= 32 && c <= 126) {
            if (rxLine.length() < 120) {
                rxLine += (char)c;
            }
        } else {
            if (rxLine.length() < 110) {
                char tmp[7];
                snprintf(tmp, sizeof(tmp),
                         "<%02X>", c & 0xFF);
                rxLine += tmp;
            }
        }

        dirty = true;
    }

    if (M5Cardputer.Keyboard.isChange() &&
        M5Cardputer.Keyboard.isPressed()) {

        if (M5Cardputer.Keyboard.isKeyPressed(KEY_ENTER)) {
            sendPing();
        }
    }

    if (dirty && millis() - lastDraw > 100) {
        if (rxLine.length()) {
            lastRx = rxLine;
        }

        redraw();
    }

    delay(5);
}
