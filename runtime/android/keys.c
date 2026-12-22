/* External keyboards: USB HID usages (what UIKit reports) to Android key codes, and the meta state. */
#include "../android.h"
#include "henge/henge.h"

#include <stdint.h>

/* HID keyboard page -> KEYCODE_*; 0 = no Android key. */
static const uint8_t key_codes[256] = {
    [0x04] = 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41,     /* A-M */
    [0x11] = 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54,     /* N-Z */
    [0x1e] = 8, 9, 10, 11, 12, 13, 14, 15, 16, 7,                    /* 1-9, 0 */
    [0x28] = 66, 111, 67, 61, 62,                                    /* Enter Escape Backspace Tab Space */
    [0x2d] = 69, 70, 71, 72, 73, 73, 74, 75, 68, 55, 56, 76, 115,    /* - = [ ] \ (ISO \) ; ' ` , . / CapsLock */
    [0x3a] = 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, /* F1-F12 */
    [0x46] = 120, 116, 121, 124, 122, 92, 112, 123, 93,              /* PrtSc ScrLk Pause Insert Home PgUp Del End PgDn */
    [0x4f] = 22, 21, 20, 19,                                         /* right left down up */
    [0x53] = 143, 154, 155, 156, 157, 160,                           /* NumLock, keypad / * - + Enter */
    [0x59] = 145, 146, 147, 148, 149, 150, 151, 152, 153, 144, 158,  /* keypad 1-9 0 . */
    [0x65] = 82, [0x67] = 161,                                       /* Menu, keypad = */
    [0xe0] = 113, 59, 57, 117, 114, 60, 58, 118,                     /* left, then right: Ctrl Shift Alt Meta */
};

int henge_key_code(unsigned hid_usage) { return hid_usage < 256 ? key_codes[hid_usage] : 0; }

/* A modifier key's own META_* bit and the bit that stands for either side. */
static const struct { int key_code, own, either; } modifiers[] = {
    {57, 0x10, 0x2}, {58, 0x20, 0x2},                 /* Alt */
    {59, 0x40, 0x1}, {60, 0x80, 0x1},                 /* Shift */
    {113, 0x2000, 0x1000}, {114, 0x4000, 0x1000},     /* Ctrl */
    {117, 0x20000, 0x10000}, {118, 0x40000, 0x10000}, /* Meta */
};
#define KEY_CAPS_LOCK 115
#define META_CAPS_LOCK 0x100000

int hr_key_meta(int meta, int key_code, int down)
{
    if (key_code == KEY_CAPS_LOCK && down) return meta ^ META_CAPS_LOCK;
    int next = meta & META_CAPS_LOCK;
    for (size_t i = 0; i < sizeof modifiers / sizeof modifiers[0]; i++) {
        int held = modifiers[i].key_code == key_code ? down : (meta & modifiers[i].own) != 0;
        if (held) next |= modifiers[i].own | modifiers[i].either;
    }
    return next;
}
