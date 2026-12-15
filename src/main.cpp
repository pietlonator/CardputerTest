#include <Arduino.h>
#include <M5Cardputer.h>
#include "USB.h"
#include "USBCDC.h"
// USB-CDC device test: Photon is assumed to be USB host.
// USB CDC compatibility with the Photon has not yet been verified.
USBCDC PhotonUSB;
String rxLine;
String lastRx = "(noch keine Daten)";
String lastTx = "(noch nichts gesendet)";
uint32_t rxBytes = 0;
uint32_t txBytes = 0;
bool dirty = true;
uint32_t lastDraw = 0;
void redraw() {
 M5Cardputer.Display.fillScreen(TFT_BLACK);
 M5Cardputer.Display.setTextSize(1);
 M5Cardputer.Display.setTextColor(TFT_CYAN, TFT_BLACK);
 M5Cardputer.Display.setCursor(2, 2);
 M5Cardputer.Display.println("Photon USB-CDC Test v0.1");
 M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
 M5Cardputer.Display.printf("USB: %s RX:%lu TX:%lu\n", PhotonUSB ? "offen" : "wartet", (unsigned long)rxBytes, (unsigned long)txBytes);
 M5Cardputer.Display.println("RX zuletzt:");
 M5Cardputer.Display.setTextColor(TFT_GREEN, TFT_BLACK);
 M5Cardputer.Display.println(lastRx.substring(0, 70));
 M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
 M5Cardputer.Display.println("TX zuletzt:");
 M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
 M5Cardputer.Display.println(lastTx.substring(0, 55));
 M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
 M5Cardputer.Display.println("ENTER: PING senden");
 M5Cardputer.Display.println("USB-CDC Device, kein Host");
 dirty = false;
 lastDraw = millis();
}
void setup() {
 auto cfg = M5.config();
 M5Cardputer.begin(cfg, true);
 M5Cardputer.Display.setRotation(1);
 M5Cardputer.Display.setTextWrap(true);
 PhotonUSB.begin(115200);
 USB.begin();
 redraw();
}
void loop() {
 M5Cardputer.update();
 for (int i = 0; i < 256 && PhotonUSB.available(); ++i) {
 int c = PhotonUSB.read();
 if (c < 0) break;
 ++rxBytes;
 if (c == '\n' || c == '\r') {
 if (rxLine.length()) { lastRx = rxLine; rxLine = ""; dirty = true; }
 } else if (c >= 32 && c <= 126) {
 if (rxLine.length() < 120) rxLine += char(c);
 dirty = true;
 } else {
 if (rxLine.length() < 110) {
 char tmp[6]; snprintf(tmp, sizeof(tmp), "<%02X>", (unsigned)c);
 rxLine += tmp;
 }
 dirty = true;
 }
 }
 if (M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed()) {
 if (M5Cardputer.Keyboard.isKeyPressed(KEY_ENTER)) {
 const char msg[] = "PING\n";
 size_t n = PhotonUSB.write((const uint8_t*)msg, sizeof(msg) - 1);
 lastTx = n ? "PING" : "PING (nicht gesendet)";
 txBytes += n;
 dirty = true;
 }
 }
 if (dirty && millis() - lastDraw > 80) {
 if (rxLine.length()) lastRx = rxLine;
 redraw();
 }
 delay(5);
}
