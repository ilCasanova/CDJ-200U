/* Descrittori della console USB-C (CDC). */
#include "tusb.h"
#include "pico/unique_id.h"
#include <string.h>

static tusb_desc_device_t const desc_device = {
    .bLength = sizeof(tusb_desc_device_t), .bDescriptorType = TUSB_DESC_DEVICE, .bcdUSB = 0x0200,
    .bDeviceClass = TUSB_CLASS_MISC, .bDeviceSubClass = MISC_SUBCLASS_COMMON, .bDeviceProtocol = MISC_PROTOCOL_IAD,
    .bMaxPacketSize0 = CFG_TUD_ENDPOINT0_SIZE, .idVendor = 0x2E8A, .idProduct = 0x000A, .bcdDevice = 0x0200,
    .iManufacturer = 1, .iProduct = 2, .iSerialNumber = 3, .bNumConfigurations = 1 };
uint8_t const *tud_descriptor_device_cb(void) { return (uint8_t const *)&desc_device; }

enum { ITF_CDC = 0, ITF_CDC_DATA, ITF_MIDI, ITF_MIDI_STR, ITF_TOTAL };
#define CONFIG_LEN (TUD_CONFIG_DESC_LEN + TUD_CDC_DESC_LEN + TUD_MIDI_DESC_LEN)
static uint8_t const desc_cfg[] = {
    TUD_CONFIG_DESCRIPTOR(1, ITF_TOTAL, 0, CONFIG_LEN, 0x00, 100),
    TUD_CDC_DESCRIPTOR(ITF_CDC, 4, 0x81, 8, 0x02, 0x82, 64),
    TUD_MIDI_DESCRIPTOR(ITF_MIDI, 5, 0x03, 0x83, 64),
};
uint8_t const *tud_descriptor_configuration_cb(uint8_t index) { (void)index; return desc_cfg; }

static char serial[17];
static char const *strs[] = { (const char[]){ 0x09, 0x04 }, "CDJ-200U", "CDJ-200U USB player (RP2350)", serial, "Console", "CDJ-200 MIDI" };
static uint16_t desc_str[32 + 1];
uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid)
{
    (void)langid;
    size_t n;
    if (index == 0) { memcpy(&desc_str[1], strs[0], 2); n = 1; }
    else {
        if (index == 3 && !serial[0]) pico_get_unique_board_id_string(serial, sizeof serial);
        if (index >= sizeof strs / sizeof strs[0]) return NULL;
        const char *s = strs[index]; n = strlen(s); if (n > 31) n = 31;
        for (size_t i = 0; i < n; i++) desc_str[1 + i] = (uint8_t)s[i];
    }
    desc_str[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * n + 2));
    return desc_str;
}
