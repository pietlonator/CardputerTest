#include <Arduino.h>
#include <M5Cardputer.h>
#include <WiFi.h>
#include "USB.h"
#include "USBCDC.h"
#include "tusb.h"
#include "daplink_compat.h"

// Photon AI Bridge v0.8: USB raw bytes -> TCP, including 0xFF.
USBCDC PhotonUSB;
constexpr char AP_SSID[] = "Photon-AI";
constexpr char AP_PASSWORD[] = "Photon1234";
constexpr uint16_t TCP_PORT = 5000;
constexpr uint8_t CDC_INSTANCE = 0;
constexpr size_t USB_QUEUE_SIZE = 512;
WiFiServer server(TCP_PORT);
WiFiClient client;

volatile bool usbStarted = false, cdcConnected = false, dtr = false, rts = false;
volatile uint32_t usbEvents = 0, cdcEvents = 0;
String lastRx = "(keine Daten)", lastHex = "(keine Daten)";
String lastTx = "(nichts)", lastNet = "(keine Daten)";
String rxLine, tcpLine;
uint32_t rxBytes = 0, txBytes = 0, lastDraw = 0;
uint32_t droppedBytes = 0;
uint8_t usbQueue[USB_QUEUE_SIZE];
size_t usbHead = 0, usbTail = 0, usbCount = 0;

void usbCallback(void*, esp_event_base_t base, int32_t id, void* eventData) {
  if (base == ARDUINO_USB_EVENTS) {
    ++usbEvents;
    if (id == ARDUINO_USB_STARTED_EVENT) usbStarted = true;
    if (id == ARDUINO_USB_STOPPED_EVENT) {
      usbStarted = false; cdcConnected = false; dtr = false; rts = false;
    }
  }
  if (base == ARDUINO_USB_CDC_EVENTS) {
    ++cdcEvents;
    if (id == ARDUINO_USB_CDC_CONNECTED_EVENT) cdcConnected = true;
    if (id == ARDUINO_USB_CDC_DISCONNECTED_EVENT) {
      cdcConnected = false; dtr = false; rts = false;
    }
    if (id == ARDUINO_USB_CDC_LINE_STATE_EVENT && eventData) {
      auto* data = (arduino_usb_cdc_event_data_t*)eventData;
      dtr = data->line_state.dtr;
      rts = data->line_state.rts;
    }
  }
}

bool queueUsb(const String& message) {
  // All-or-nothing: avoid silently cutting a response in half.
  size_t len = message.length() + 1;
  if (len > USB_QUEUE_SIZE - usbCount) return false;
  for (size_t i = 0; i < message.length(); ++i) {
    usbQueue[usbHead] = (uint8_t)message[i];
    usbHead = (usbHead + 1) % USB_QUEUE_SIZE;
  }
  usbQueue[usbHead] = '\n';
  usbHead = (usbHead + 1) % USB_QUEUE_SIZE;
  usbCount += len;
  return true;
}

void pumpUsbTx() {
  if (!tud_ready()) return;
  while (usbCount && tud_cdc_n_write_available(CDC_INSTANCE)) {
    size_t contiguous = min(usbCount, USB_QUEUE_SIZE - usbTail);
    size_t available = tud_cdc_n_write_available(CDC_INSTANCE);
    size_t count = min(contiguous, available);
    size_t sent = tud_cdc_n_write(CDC_INSTANCE, usbQueue + usbTail, count);
    if (!sent) break;
    usbTail = (usbTail + sent) % USB_QUEUE_SIZE;
    usbCount -= sent;
    txBytes += sent;
  }
  // Photon leaves DTR low, so use TinyUSB directly.
  tud_cdc_n_write_flush(CDC_INSTANCE);
}

void drawScreen() {
  auto& d = M5Cardputer.Display;
  d.fillScreen(TFT_BLACK);
  d.setTextSize(1); d.setTextWrap(false); d.setCursor(2, 2);
  d.setTextColor(TFT_CYAN); d.println("PHOTON AI BRIDGE v0.8");
  d.setTextColor(TFT_WHITE);
  d.printf("AP: %s\n", AP_SSID);
  d.printf("IP: %s :%u\n", WiFi.softAPIP().toString().c_str(), TCP_PORT);
  d.printf("WLAN Clients: %d\n", WiFi.softAPgetStationNum());
  d.setTextColor(client && client.connected() ? TFT_GREEN : TFT_RED);
  d.printf("TCP: %s\n", client && client.connected() ? "ONLINE" : "WAIT");
  d.setTextColor(tud_mounted() ? TFT_GREEN : TFT_RED);
  d.printf("USB: %s DTR:%d\n", tud_mounted() ? "MOUNTED" : "WAIT", dtr);
  d.setTextColor(TFT_WHITE);
  d.printf("RX:%lu TX:%lu Drop:%lu\n", (unsigned long)rxBytes,
           (unsigned long)txBytes, (unsigned long)droppedBytes);
  d.setTextColor(TFT_GREEN); d.print("RX: "); d.println(lastRx.substring(0, 30));
  d.setTextColor(TFT_CYAN); d.print("HEX: "); d.println(lastHex.substring(0, 30));
  d.print("NET: "); d.println(lastNet.substring(0, 30));
  d.setTextColor(TFT_YELLOW); d.print("TX: "); d.println(lastTx.substring(0, 30));
  d.setTextColor(TFT_WHITE); d.println("ENTER=TEST -> PC");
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
  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(IPAddress(192,168,4,1), IPAddress(192,168,4,1),
                    IPAddress(255,255,255,0));
  if (WiFi.softAP(AP_SSID, AP_PASSWORD)) {
    server.begin(); server.setNoDelay(true);
  } else lastNet = "AP Start fehlgeschlagen";
  drawScreen();
}

void loop() {
  M5Cardputer.update();
  if (server.hasClient()) {
    WiFiClient incoming = server.available();
    if (!client || !client.connected()) {
      client.stop(); client = incoming; client.setNoDelay(true);
      tcpLine = ""; lastNet = "PC verbunden";
    } else incoming.stop();
  }

  // Read all received USB bytes, including binary/non-ASCII bytes.
  // Send them as uppercase hexadecimal to preserve every byte losslessly.
  for (int i = 0; i < 256 && PhotonUSB.available(); ++i) {
    int value = PhotonUSB.read();
    if (value < 0) break;
    ++rxBytes;
    uint8_t b = (uint8_t)value;
    char hex[4]; snprintf(hex, sizeof(hex), "%02X", b);
    lastHex = String(hex);
    if (client && client.connected()) {
      client.print("USBHEX:"); client.println(hex);
    } else ++droppedBytes;

    if (b == '\n' || b == '\r') {
      if (rxLine.length()) {
        lastRx = rxLine;
        if (client && client.connected() && rxLine == "takePhoto") {
          client.println("takePhoto");
          lastNet = "takePhoto -> PC";
        }
        rxLine = "";
      }
    } else if (b >= 32 && b <= 126) {
      if (rxLine.length() < 120) rxLine += (char)b;
    } else {
      if (rxLine.length() < 110) {
        rxLine += '<'; rxLine += hex; rxLine += '>';
      }
    }
  }

  // Receive PC result as newline-terminated text and forward to Photon.
  if (client && client.connected()) {
    for (int i = 0; i < 256 && client.available(); ++i) {
      int c = client.read();
      if (c < 0) break;
      if (c == '\n') {
        tcpLine.trim();
        if (tcpLine.length()) {
          if (queueUsb(tcpLine)) {
            lastTx = tcpLine;
            lastNet = "PC -> USB";
          } else lastNet = "USB TX Queue voll";
        }
        tcpLine = "";
      } else if (c != '\r') {
        if (tcpLine.length() < 120) tcpLine += (char)c;
        else { tcpLine = ""; lastNet = "TCP Zeile zu lang"; }
      }
    }
  }

  if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed() &&
      M5Cardputer.Keyboard.isKeyPressed(KEY_ENTER)) {
    if (client && client.connected()) {
      client.println("TEST:Cardputer");
      lastNet = "TEST -> PC";
    } else lastNet = "Kein PC verbunden";
  }
  pumpUsbTx();
  if (millis() - lastDraw > 250) drawScreen();
  delay(5);
}
