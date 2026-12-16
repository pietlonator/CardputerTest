#include <Arduino.h>
#include <M5Cardputer.h>
#include "USB.h"
#include "USBCDC.h"
#include "tusb.h"
#include "daplink_compat.h"

USBCDC PhotonUSB;

// USB-Status
volatile bool usbStarted = false;
volatile bool cdcConnected = false;
volatile bool dtr = false;
volatile bool rts = false;

volatile uint32_t usbEvents = 0;
volatile uint32_t cdcEvents = 0;

volatile int32_t lastUsbEvent = -1;
volatile int32_t lastCdcEvent = -1;

// Empfang / Senden
String rxLine = "";
String lastRx = "(keine Daten)";
String lastHex = "(keine Daten)";
String lastTx = "(nichts gesendet)";

uint32_t rxBytes = 0;
uint32_t txBytes = 0;
uint32_t lastDraw = 0;

bool previousMounted = false;
uint32_t mountChanges = 0;

// USB-Ereignisse
void usbCallback(
    void* arg,
    esp_event_base_t event_base,
    int32_t event_id,
    void* event_data
) {
    if (event_base == ARDUINO_USB_EVENTS) {

        usbEvents++;
        lastUsbEvent = event_id;

        switch (event_id) {

            case ARDUINO_USB_STARTED_EVENT:
                usbStarted = true;
                break;

            case ARDUINO_USB_STOPPED_EVENT:
                usbStarted = false;
                cdcConnected = false;
                dtr = false;
                rts = false;
                break;
        }
    }

    if (event_base == ARDUINO_USB_CDC_EVENTS) {

        cdcEvents++;
        lastCdcEvent = event_id;

        switch (event_id) {

            case ARDUINO_USB_CDC_CONNECTED_EVENT:
                cdcConnected = true;
                break;

            case ARDUINO_USB_CDC_DISCONNECTED_EVENT:
                cdcConnected = false;
                dtr = false;
                rts = false;
                break;

            case ARDUINO_USB_CDC_LINE_STATE_EVENT: {

                auto* data =
                    (arduino_usb_cdc_event_data_t*)event_data;

                if (data != nullptr) {
                    dtr = data->line_state.dtr;
                    rts = data->line_state.rts;
                }

                break;
            }
        }
    }
}

void drawScreen() {

    auto &d = M5Cardputer.Display;

    bool mounted = tud_mounted();
    bool suspended = tud_suspended();
    bool connected = tud_connected();

    d.fillScreen(TFT_BLACK);
    d.setTextSize(1);
    d.setTextWrap(false);
    d.setCursor(2, 2);

    d.setTextColor(TFT_CYAN);
    d.println("PHOTON DAP TEST v0.6");

    d.setTextColor(usbStarted ? TFT_GREEN : TFT_RED);
    d.printf("USB Stack: %s\n",
             usbStarted ? "STARTED" : "STOPPED");

    d.setTextColor(connected ? TFT_GREEN : TFT_RED);
    d.printf("Connected: %s\n",
             connected ? "YES" : "NO");

    d.setTextColor(mounted ? TFT_GREEN : TFT_RED);
    d.printf("Mounted: %s\n",
             mounted ? "YES" : "NO");

    d.setTextColor(TFT_WHITE);
    d.printf("Suspended: %s\n",
             suspended ? "YES" : "NO");

    d.setTextColor(cdcConnected ? TFT_GREEN : TFT_RED);
    d.printf("CDC: %s\n",
             cdcConnected ? "CONNECTED" : "WAITING");

    d.setTextColor(TFT_WHITE);
    d.printf("DTR:%d RTS:%d\n", dtr, rts);

    d.printf("USB Ev:%lu CDC Ev:%lu\n",
             (unsigned long)usbEvents,
             (unsigned long)cdcEvents);

    d.printf("Last USB:%ld CDC:%ld\n",
             (long)lastUsbEvent,
             (long)lastCdcEvent);

    d.printf("Mount changes:%lu\n",
             (unsigned long)mountChanges);

    d.printf("RX:%lu TX:%lu\n",
             (unsigned long)rxBytes,
             (unsigned long)txBytes);

    d.setTextColor(TFT_GREEN);
    d.print("RX: ");
    d.println(lastRx.substring(0, 30));

    d.setTextColor(TFT_CYAN);
    d.print("HEX: ");
    d.println(lastHex.substring(0, 30));

    d.setTextColor(TFT_YELLOW);
    d.print("TX: ");
    d.println(lastTx.substring(0, 30));

    d.setTextColor(TFT_WHITE);
    d.println("ENTER = PING");

    lastDraw = millis();
}

void sendPing() {
    const char msg[] = "PING\n";
    constexpr uint8_t cdcInstance = 0; // First CDC function, NOT USB interface 1.
    const size_t len = sizeof(msg) - 1;

    if (!tud_ready()) {
        lastTx = "USB nicht bereit";
        return;
    }
    if (tud_cdc_n_write_available(cdcInstance) < len) {
        tud_cdc_n_write_flush(cdcInstance);
        lastTx = "TX-Puffer voll";
        return;
    }

    // Photon leaves DTR low. Arduino USBCDC::write refuses that case.
    // TinyUSB can queue and submit bulk data without requiring DTR.
    const size_t n = tud_cdc_n_write(cdcInstance, msg, len);
    tud_cdc_n_write_flush(cdcInstance);
    txBytes += n; // Queued bytes, not an acknowledgement from the Photon app.
    if (n == len) {
        lastTx = "PING gepuffert";
    } else {
        lastTx = "Teilweise: " + String((unsigned int)n);
    }
}

void setup() {

    auto cfg = M5.config();

    M5Cardputer.begin(cfg, true);

    M5Cardputer.Display.setRotation(1);
    M5Cardputer.Display.setTextWrap(false);

    USB.onEvent(usbCallback);
    PhotonUSB.onEvent(usbCallback);

    beginDAPLinkCompatibility();
    PhotonUSB.begin(115200);
    USB.begin();

    previousMounted = tud_mounted();

    drawScreen();
}

void loop() {

    M5Cardputer.update();

    // TinyUSB-Enumeration überwachen
    bool mounted = tud_mounted();

    if (mounted != previousMounted) {
        previousMounted = mounted;
        mountChanges++;
    }

    // Retry queued USB IN transfers; do not gate on DTR or CDC CONNECTED.
    if (tud_ready()) tud_cdc_n_write_flush(0);

    // USB-Daten empfangen
    for (int i = 0;
         i < 256 && PhotonUSB.available();
         i++) {

        int c = PhotonUSB.read();

        if (c < 0) break;

        rxBytes++;

        char hex[5];

        snprintf(
            hex,
            sizeof(hex),
            "%02X ",
            c & 0xFF
        );

        lastHex += hex;

        if (lastHex.length() > 100) {
            lastHex.remove(
                0,
                lastHex.length() - 100
            );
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

                snprintf(
                    tmp,
                    sizeof(tmp),
                    "<%02X>",
                    c & 0xFF
                );

                rxLine += tmp;
            }
        }
    }

    // PING senden
    if (M5Cardputer.Keyboard.isChange() &&
        M5Cardputer.Keyboard.isPressed()) {

        if (M5Cardputer.Keyboard.isKeyPressed(KEY_ENTER)) {
            sendPing();
        }
    }

    // Anzeige aktualisieren
    if (millis() - lastDraw > 250) {

        if (rxLine.length()) {
            lastRx = rxLine;
        }

        drawScreen();
    }

    delay(5);
}
