// The Pico SDK's USB reset interface, next to MIDI, so that `picotool load -f` can
// reboot a running DevKit into BOOTSEL. The SDK only has it as part of pico_stdio_usb,
// which stays off here because it brings its own CDC descriptors.
#include "tusb.h"
#include "device/usbd_pvt.h"
#include "hardware/watchdog.h"
#include "pico/bootrom.h"
#include "pico/usb_reset_interface.h"
#include "usb_itf.h"

// ── Windows: ask for the WinUSB driver (Microsoft OS 2.0 descriptors) ────────

#define MS_OS_20_VENDOR_CODE 1
#define MS_OS_20_DESC_LEN    166
#define BOS_TOTAL_LEN        (TUD_BOS_DESC_LEN + TUD_BOS_MICROSOFT_OS_DESC_LEN)

static uint8_t const desc_bos[] = {
    TUD_BOS_DESCRIPTOR(BOS_TOTAL_LEN, 1),
    TUD_BOS_MS_OS_20_DESCRIPTOR(MS_OS_20_DESC_LEN, MS_OS_20_VENDOR_CODE)
};
TU_VERIFY_STATIC(sizeof(desc_bos) == BOS_TOTAL_LEN, "Incorrect size");

uint8_t const *tud_descriptor_bos_cb(void) {
    return desc_bos;
}

#define W(c) (c), 0 // one UTF-16 character

static uint8_t const desc_ms_os_20[] = {
    // Set header: length, type, Windows version (8.1), total length
    U16_TO_U8S_LE(0x000A), U16_TO_U8S_LE(MS_OS_20_SET_HEADER_DESCRIPTOR),
    U32_TO_U8S_LE(0x06030000), U16_TO_U8S_LE(MS_OS_20_DESC_LEN),

    // Function subset header: length, type, first interface, reserved, subset length
    U16_TO_U8S_LE(0x0008), U16_TO_U8S_LE(MS_OS_20_SUBSET_HEADER_FUNCTION),
    ITF_NUM_RESET, 0, U16_TO_U8S_LE(MS_OS_20_DESC_LEN - 0x0A),

    // Compatible ID: length, type, ID, sub-ID
    U16_TO_U8S_LE(0x0014), U16_TO_U8S_LE(MS_OS_20_FEATURE_COMPATBLE_ID),
    'W', 'I', 'N', 'U', 'S', 'B', 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0,

    // Registry property: length, type, data type, name length, name, data length, data
    U16_TO_U8S_LE(0x0080), U16_TO_U8S_LE(MS_OS_20_FEATURE_REG_PROPERTY),
    U16_TO_U8S_LE(0x0001), U16_TO_U8S_LE(0x0028),
    W('D'), W('e'), W('v'), W('i'), W('c'), W('e'), W('I'), W('n'), W('t'), W('e'),
    W('r'), W('f'), W('a'), W('c'), W('e'), W('G'), W('U'), W('I'), W('D'), W(0),
    U16_TO_U8S_LE(0x004E),
    // The SDK's own GUID for this interface: {bc7398c1-73cd-4cb7-98b8-913a8fca7bf6}
    W('{'), W('b'), W('c'), W('7'), W('3'), W('9'), W('8'), W('c'), W('1'), W('-'),
    W('7'), W('3'), W('c'), W('d'), W('-'), W('4'), W('c'), W('b'), W('7'), W('-'),
    W('9'), W('8'), W('b'), W('8'), W('-'), W('9'), W('1'), W('3'), W('a'), W('8'),
    W('f'), W('c'), W('a'), W('7'), W('b'), W('f'), W('6'), W('}'), W(0)
};
TU_VERIFY_STATIC(sizeof(desc_ms_os_20) == MS_OS_20_DESC_LEN, "Incorrect size");

bool tud_vendor_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request) {
    if (stage != CONTROL_STAGE_SETUP)
        return true;
    if (request->bRequest == MS_OS_20_VENDOR_CODE && request->wIndex == 7)
        return tud_control_xfer(rhport, request, (void *)(uintptr_t)desc_ms_os_20, sizeof(desc_ms_os_20));
    return false; // stall
}

// ── The interface itself: no endpoints, only control requests ────────────────

static void reset_init(void) {}

static void reset_reset(uint8_t rhport) {
    (void)rhport;
}

static uint16_t reset_open(uint8_t rhport, tusb_desc_interface_t const *itf, uint16_t max_len) {
    (void)rhport;
    TU_VERIFY(itf->bInterfaceClass == TUSB_CLASS_VENDOR_SPECIFIC &&
              itf->bInterfaceSubClass == RESET_INTERFACE_SUBCLASS &&
              itf->bInterfaceProtocol == RESET_INTERFACE_PROTOCOL, 0);
    TU_VERIFY(max_len >= sizeof(tusb_desc_interface_t), 0);
    return sizeof(tusb_desc_interface_t);
}

static bool reset_control_xfer_cb(uint8_t rhport, uint8_t stage, tusb_control_request_t const *request) {
    (void)rhport;
    if (stage != CONTROL_STAGE_SETUP)
        return true;
    if (request->wIndex != ITF_NUM_RESET)
        return false;

    if (request->bRequest == RESET_REQUEST_BOOTSEL) {
        // No activity LED: the DevKit has none, so any GPIO in wValue is ignored.
        rom_reset_usb_boot_extra(-1, request->wValue & 0x7f, false); // does not return
    }
    if (request->bRequest == RESET_REQUEST_FLASH) {
        watchdog_reboot(0, 0, 100);
        return true;
    }
    return false;
}

static bool reset_xfer_cb(uint8_t rhport, uint8_t ep_addr, xfer_result_t result, uint32_t bytes) {
    (void)rhport; (void)ep_addr; (void)result; (void)bytes;
    return true;
}

static usbd_class_driver_t const reset_driver = {
#if CFG_TUSB_DEBUG >= 2
    .name            = "RESET",
#endif
    .init            = reset_init,
    .reset           = reset_reset,
    .open            = reset_open,
    .control_xfer_cb = reset_control_xfer_cb,
    .xfer_cb         = reset_xfer_cb,
    .sof             = NULL
};

usbd_class_driver_t const *usbd_app_driver_get_cb(uint8_t *driver_count) {
    *driver_count = 1;
    return &reset_driver;
}
