/* TinyUSB: USB-C nativo = dispositivo (console CDC), USB-A su PIO (GPIO12/13) = host per la chiavetta. */
#ifndef TUSB_CONFIG_H_
#define TUSB_CONFIG_H_
#define BOARD_TUD_RHPORT      0
#define BOARD_TUH_RHPORT      1
#ifndef CFG_TUSB_MCU
#error CFG_TUSB_MCU must be defined
#endif
#ifndef CFG_TUSB_OS
#define CFG_TUSB_OS           OPT_OS_PICO
#endif
#define CFG_TUSB_DEBUG        0
#define CFG_TUD_ENABLED       1
#define CFG_TUH_ENABLED       1
#define CFG_TUH_RPI_PIO_USB   1
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN    __attribute__ ((aligned(4)))
/* dispositivo */
#define CFG_TUD_ENDPOINT0_SIZE 64
#define CFG_TUD_CDC           1
#define CFG_TUD_MSC           0
#define CFG_TUD_HID           0
#define CFG_TUD_MIDI          1
#define CFG_TUD_MIDI_RX_BUFSIZE 64
#define CFG_TUD_MIDI_TX_BUFSIZE 64
#define CFG_TUD_MIDI_EP_BUFSIZE 64
#define CFG_TUD_VENDOR        0
#define CFG_TUD_CDC_RX_BUFSIZE 256
#define CFG_TUD_CDC_TX_BUFSIZE 2048
#define CFG_TUD_CDC_EP_BUFSIZE 64
/* host */
#define CFG_TUH_ENUMERATION_BUFSIZE 256
#define CFG_TUH_HUB           1
#define CFG_TUH_DEVICE_MAX    (CFG_TUH_HUB ? 4 : 1)
#define CFG_TUH_MSC           1
#define CFG_TUH_MSC_MAXLUN    4
#define CFG_TUH_HID           0
#define CFG_TUH_CDC           0
#define CFG_TUH_VENDOR        0
#endif
