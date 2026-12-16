#pragma once
// USB interface numbers, shared by usb_descriptors.c and usb_reset.c.
enum {
    ITF_NUM_MIDI = 0,
    ITF_NUM_MIDI_STREAMING,
    ITF_NUM_RESET, // picotool -f, see usb_reset.c
    ITF_NUM_TOTAL
};
