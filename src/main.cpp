#include <Arduino.h>
#include <M5Cardputer.h>
#include <WiFi.h>
#include "USB.h"
#include "USBCDC.h"
#include "tusb.h"
#include "daplink_compat.h"

USBCDC PhotonUSB;

// Photon AI Bridge v0.7: Cardputer is USB CDC device and WiFi TCP server.
constexpr char AP_SSID[] = "Photon-AI";
constexpr char AP_PASSWORD[] = "Photon1234"; // Change before regular use.
constexpr uint16_t TCP_PORT = 5000;
constexpr uint8_t CDC_INSTANCE = 0;
WiFiServer server(TCP_PORT);
WiFiClient client;

volatile bool usbStarted = false;
volatile bool cdcConnected = false;
volatile bool dtr = false;
volatile bool rts = false;
volatile uint32_t usbEvents = 0;
volatile uint32_t cdcEvents = 0;
volatile int32_t lastUsbEvent = -1;
volatile int32_t lastCdcEvent = -1;

String rxLine;
String tcpLine;
String lastRx = "(keine Daten)";
String lastHex = "(keine Daten)";
String lastTx = "(nichts gesendet)";
String lastNet = "(keine Daten)";
uint32_t rxBytes = 0;
uint32_t txBytes = 0;
uint32_t lastDraw = 0;
bool previousMounted = false;
uint32_t mountChanges = 0;

// One pending response; never silently truncate it on the USB endpoint.
String usbPending;
size_t usbOffset = 0;

void usbCallback(void* arg, esp_event_base_t event_base,
                 int32_t event_id, void* event_data) {
  if (event_base == ARDUINO_USB_EVENTS) {
    usbEvents++;
    lastUsbEvent = event_id;
    switch (event_id) {
      case ARDUINO_USB_STARTED_EVENT: usbStarted = true; break;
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
      case ARDUINO_USB_CDC_CONNECTED_EVENT: cdcConnected = true; break;
      case ARDUINO_USB_CDC_DISCONNECTED_EVENT:
        cdcConnected = false;
        dtr = false;
        rts = false;
        break;
      case ARDUINO_USB_CDC_LINE_STATE_EVENT: {
        auto* data = (arduino_usb_cdc_event_data_t*)event_data;
        if (data) {
          dtr = data->line_state.dtr;
          rts = data->line_state.rts;
        }
        break;
      }
    }
  }
}

bool queueUsb(const String& message) {
  if (usbPending.length() != 0) return false;
  usbPending = message + "\n";
  usbOffset = 0;
  return true;
}

void pumpUsbTx() {
  if (!tud_ready()) return;
  if (usbPending.length()) {
    const size_t remaining = usbPending.length() - usbOffset;
    const uint32_t available = tud_cdc_n_write_available(CDC_INSTANCE);
    if (available && remaining) {
      size_t count = remaining < available ? remaining : available;
      size_t n = tud_cdc_n_write(CDC_INSTANCE,
                                  usbPending.c_str() + usbOffset, count);
      usbOffset += n;
      txBytes += n;
      if (usbOffset == usbPending.length()) {
        lastTx = usbPending.substring(0, usbPending.length() - 1);
        usbPending = "";
        usbOffset = 0;
      }
    }
  }
  // Photon leaves DTR low: TinyUSB direct write instead of USBCDC::write.
  tud_cdc_n_write_flush(CDC_INSTANCE);
}

void handlePhotonLine(const String& line) {
  lastRx = line;
  if (line == "takePhoto") {
    if (client && client.connected()) {
      client.print("takePhoto\n");
      lastNet = "takePhoto -> PC";
    } else {
      lastNet = "PC nicht verbunden";
      // No fabricated AI result; Photon can retry the request.
    }
  }
}

void handlePcLine(String line) {
  line.trim();
  if (line.length() == 0) return;
  lastNet = line;
  if (!queueUsb(line)) lastNet = "USB TX belegt (Antwort verworfen)";
}

void drawScreen() {
  auto& d = M5Cardputer.Display;
  bool mounted = tud_mounted();
  bool connected = tud_connected();
  d.fillScreen(TFT_BLACK);
  d.setTextSize(1);
  d.setTextWrap(false);
  d.setCursor(2, 2);
  d.setTextColor(TFT_CYAN);
  d.println("PHOTON AI BRIDGE v0.7");
  d.setTextColor(WiFi.softAPgetStationNum() ? TFT_GREEN : TFT_YELLOW);
  d.printf("AP: %s  %s\n", AP_SSID, WiFi.softAPIP().toString().c_str());
  d.printf("Clients WLAN: %d\n", WiFi.softAPgetStationNum());
  d.setTextColor(client && client.connected() ? TFT_GREEN : TFT_RED);
  d.printf("TCP : %s  Port %u\n", client && client.connected() ? "ONLINE" : "WAIT", TCP_PORT);
  d.setTextColor(mounted ? TFT_GREEN : TFT_RED);
  d.printf("USB : %s  CDC:%s\n", mounted ? "MOUNTED" : "WAIT", cdcConnected ? "YES" : "NO");
  d.setTextColor(TFT_WHITE);
  d.printf("DTR:%d RTS:%d READY:%d\n", dtr, rts, tud_ready());
  d.printf("RX:%lu TX:%lu Mnt:%lu\n", (unsigned long)rxBytes,
           (unsigned long)txBytes, (unsigned long)mountChanges);
  d.setTextColor(TFT_GREEN);
  d.print("USB RX: "); d.println(lastRx.substring(0, 26));
  d.setTextColor(TFT_CYAN);
  d.print("HEX: "); d.println(lastHex.substring(0, 28));
  d.print("NET: "); d.println(lastNet.substring(0, 28));
  d.setTextColor(TFT_YELLOW);
  d.print("USB TX: "); d.println(lastTx.substring(0, 25));
  d.setTextColor(TFT_WHITE);
  d.println("ENTER = PING");
  lastDraw = millis();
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

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(IPAddress(192,168,4,1), IPAddress(192,168,4,1),
                    IPAddress(255,255,255,0));
  if (WiFi.softAP(AP_SSID, AP_PASSWORD)) {
    server.begin();
    server.setNoDelay(true);
  } else {
    lastNet = "Hotspot Start FEHLER";
  }
  drawScreen();
}

void loop() {
  M5Cardputer.update();
  bool mounted = tud_mounted();
  if (mounted != previousMounted) {
    previousMounted = mounted;
    mountChanges++;
  }

  // Allow a replacement PC connection after disconnect.
  if (server.hasClient()) {
    WiFiClient incoming = server.available();
    if (!client || !client.connected()) {
      client.stop();
      client = incoming;
      client.setNoDelay(true);
      tcpLine = "";
      lastNet = "PC verbunden";
    } else {
      incoming.stop();
    }
  }

  for (int i = 0; i < 256 && PhotonUSB.available(); ++i) {
    int c = PhotonUSB.read();
    if (c < 0) break;
    rxBytes++;
    char hex[5];
    snprintf(hex, sizeof(hex), "%02X ", c & 0xFF);
    if (lastHex == "(keine Daten)") lastHex = "";
    lastHex += hex;
    if (lastHex.length() > 100) lastHex.remove(0, lastHex.length() - 100);
    if (c == '\n' || c == '\r') {
      if (rxLine.length()) {
        handlePhotonLine(rxLine);
        rxLine = "";
      }
    } else if (c >= 32 && c <= 126) {
      if (rxLine.length() < 120) rxLine += (char)c;
    } else {
      if (rxLine.length() < 110) {
        char tmp[7];
        snprintf(tmp, sizeof(tmp), "<%02X>", c & 0xFF);
        rxLine += tmp;
      }
    }
  }

  if (client && client.connected()) {
    for (int i = 0; i < 256 && client.available(); ++i) {
      int c = client.read();
      if (c < 0) break;
      if (c == '\n') {
        handlePcLine(tcpLine);
        tcpLine = "";
      } else if (c != '\r') {
        if (tcpLine.length() < 120) tcpLine += (char)c;
        else { tcpLine = ""; lastNet = "TCP Zeile zu lang"; }
      }
    }
  }

  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed() &&
      M5Cardputer.Keyboard.isKeyPressed(KEY_ENTER)) {
    if (!queueUsb("PING")) lastNet = "USB TX belegt";
  }
  pumpUsbTx();
  if (millis() - lastDraw > 250) {
    if (rxLine.length()) lastRx = rxLine;
    drawScreen();
  }
  delay(5);
}
