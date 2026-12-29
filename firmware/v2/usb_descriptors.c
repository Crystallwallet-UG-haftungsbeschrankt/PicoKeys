// SPDX-License-Identifier: AGPL-3.0-only
// Two independent HID interfaces. No keyboard, serial console, or disk.
#include "tusb.h"
#include "hid.h"

static const tusb_desc_device_t device = {
    .bLength = sizeof(tusb_desc_device_t),
    .bDescriptorType = TUSB_DESC_DEVICE,
    .bcdUSB = 0x0200,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor = 0x2e8a,
    .idProduct = 0x10fe,
    .bcdDevice = 0x0200,
    .iManufacturer = 1,
    .iProduct = 2,
    .bNumConfigurations = 1
};

static const uint8_t fido_report[] = {
    0x06, 0xd0, 0xf1, 0x09, 0x01, 0xa1, 0x01,   // FIDO usage page, authenticator
    0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08,   // unsigned bytes
    0x95, PK_HID_FRAME, 0x09, 0x20, 0x81, 0x02, // data in
    0x95, PK_HID_FRAME, 0x09, 0x21, 0x91, 0x02, // data out
    0xc0
};

static const uint8_t companion_report[] = {
    0x06, 0x42, 0xff, 0x09, 0x01, 0xa1, 0x01,   // vendor-specific button
    0x15, 0x00, 0x26, 0xff, 0x00, 0x75, 0x08,
    0x95, 0x08, 0x09, 0x02, 0x81, 0x02, 0xc0    // 8-byte input only
};

enum { CONFIG_LEN = TUD_CONFIG_DESC_LEN + TUD_HID_INOUT_DESC_LEN + TUD_HID_DESC_LEN };
static const uint8_t configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, 2, 0, CONFIG_LEN, 0, 100),
    TUD_HID_INOUT_DESCRIPTOR(0, 3, HID_ITF_PROTOCOL_NONE, sizeof fido_report,
                             0x01, 0x81, PK_HID_FRAME, 5),
    TUD_HID_DESCRIPTOR(1, 4, HID_ITF_PROTOCOL_NONE, sizeof companion_report, 0x82, 8, 10)
};
_Static_assert(sizeof configuration == CONFIG_LEN, "USB configuration length");

uint8_t const *tud_descriptor_device_cb(void) {
    return (const uint8_t *)&device;
}

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
    return index == 0 ? configuration : NULL;
}

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) {
    if (instance == 0) return fido_report;
    return instance == 1 ? companion_report : NULL;
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t language) {
    (void)language;
    static const char *const text[] = {
        NULL, "Crystallwallet", "PicoKeys 2", "FIDO2", "PicoKeys Button"
    };
    static uint16_t buffer[32];
    if (index >= sizeof text / sizeof text[0]) return NULL;
    uint8_t count = 1;
    if (index == 0) {
        buffer[count++] = 0x0409;
    } else {
        for (const char *p = text[index]; *p && count < 32; ++p)
            buffer[count++] = (uint8_t)*p;
    }
    buffer[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (count * 2u));
    return buffer;
}
