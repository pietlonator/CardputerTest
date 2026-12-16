#pragma once
// Diagnostic compatibility profile, NOT a micro:bit/DAPLink implementation.
// Matches the legacy MSC + CDC + HID layout. No WebUSB/CMSIS-DAP v2.
#include "USBMSC.h"
#include "USBHID.h"

USBMSC CompatDisk;
USBHID CompatHID;
static const uint8_t dapReport[] = {
  0x06,0x00,0xFF, 0x09,0x01, 0xA1,0x01,
  0x15,0x00, 0x26,0xFF,0x00, 0x75,0x08,
  0x95,0x40,0x09,0x01,0x81,0x02,
  0x95,0x40,0x09,0x01,0x91,0x02,
  0x95,0x01,0x09,0x01,0xB1,0x02,0xC0
};
class CompatHIDDevice : public USBHIDDevice {
public:
  CompatHIDDevice() { USBHID::addDevice(this, sizeof(dapReport)); }
  uint16_t _onGetDescriptor(uint8_t *buffer) override {
    memcpy(buffer, dapReport, sizeof(dapReport));
    return sizeof(dapReport);
  }
  // No debugger commands implemented. HID exists solely for layout testing.
};
CompatHIDDevice CompatHIDReport;

// Override Arduino's weak configuration descriptor callback. This is necessary:
// simply adding HID/MSC changes neither the fixed CDC endpoints nor CDC fields.
static const uint8_t compatConfiguration[] = {
  TUD_CONFIG_DESCRIPTOR(1, 4, 0, 9 + 23 + 66 + 32, 0, 300),
  TUD_MSC_DESCRIPTOR(0, 4, 0x02, 0x82, 64),
  // CDC IAD + control interface 1: match DAPLink's protocol and capabilities.
  8, 11, 1, 2, 2, 2, 1, 5,
  9, 4, 1, 0, 1, 2, 2, 1, 5,
  5, 0x24, 0, 0x10, 0x01,             // CDC 1.10
  5, 0x24, 1, 3, 2,                   // call management, data interface 2
  4, 0x24, 2, 6,                      // ACM capabilities
  5, 0x24, 6, 1, 2,                   // union: control 1, data 2
  7, 5, 0x83, 3, 16, 0, 32,          // interrupt IN
  9, 4, 2, 0, 2, 0x0A, 0, 0, 5,     // data interface 2
  7, 5, 0x04, 2, 64, 0, 0,           // bulk OUT
  7, 5, 0x84, 2, 64, 0, 0,           // bulk IN
  TUD_HID_INOUT_DESCRIPTOR(3, 6, HID_ITF_PROTOCOL_NONE,
                          sizeof(dapReport), 0x01, 0x81, 64, 1)
};
static_assert(sizeof(compatConfiguration) == 130, "Descriptor length mismatch");
extern "C" const uint8_t *tud_descriptor_configuration_cb(uint8_t index) {
  return index == 0 ? compatConfiguration : nullptr;
}
extern "C" const uint16_t *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
  static uint16_t result[64];
  static const char *strings[] = {
    "", "Arm", "BBC micro:bit CMSIS-DAP", "99040000CARDPUTER0001",
    "USB_MSC", "mbed Serial Port", "CMSIS-DAP v1"
  };
  if (index == 0) { result[0] = 0x0304; result[1] = 0x0409; return result; }
  if (index >= sizeof(strings)/sizeof(strings[0])) return nullptr;
  size_t len = strlen(strings[index]);
  if (len > 63) len = 63;
  result[0] = (uint16_t)(0x0300 | (2 + 2 * len));
  for (size_t i = 0; i < len; ++i) result[i+1] = (uint8_t)strings[index][i];
  return result;
}
static void beginDAPLinkCompatibility() {
  USB.VID(0x0D28);
  USB.PID(0x0204);
  USB.manufacturerName("Arm");
  USB.productName("BBC micro:bit CMSIS-DAP");
  USB.serialNumber("99040000CARDPUTER0001");
  USB.usbClass(0xEF);
  USB.usbSubClass(0x02);
  USB.usbProtocol(0x01);
  USB.usbVersion(0x0200);
  USB.firmwareVersion(0x1000);
  USB.usbAttributes(0x80);
  USB.usbPower(300);
  USB.webUSB(false);
  // No access to SD/flash; report an absent disk, never a writable volume.
  CompatDisk.vendorID("MBED");
  CompatDisk.productID("microbit probe");
  CompatDisk.productRevision("1.0");
  CompatDisk.onRead([](uint32_t, uint32_t, void*, uint32_t)->int32_t { return -1; });
  CompatDisk.onWrite([](uint32_t, uint32_t, uint8_t*, uint32_t)->int32_t { return -1; });
  CompatDisk.begin(16, 512);
  CompatDisk.mediaPresent(false);
  CompatHID.begin();
}
