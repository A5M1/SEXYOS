/**
 * @file src/include/lp/hid.h
 * @brief hid module for SexyOS.
 */
#ifndef LP_HID_H
#define LP_HID_H

#include "lp/types.h"

#define HID_USAGE_A            0x04
#define HID_USAGE_Z            0x1D
#define HID_USAGE_1            0x1E
#define HID_USAGE_0            0x27
#define HID_USAGE_ENTER        0x28
#define HID_USAGE_ESCAPE       0x29
#define HID_USAGE_BACKSPACE    0x2A
#define HID_USAGE_TAB          0x2B
#define HID_USAGE_SPACE        0x2C
#define HID_USAGE_MINUS        0x2D
#define HID_USAGE_EQUALS       0x2E
#define HID_USAGE_LEFTBRACE    0x2F
#define HID_USAGE_RIGHTBRACE   0x30
#define HID_USAGE_BACKSLASH    0x31
#define HID_USAGE_SEMICOLON    0x33
#define HID_USAGE_APOSTROPHE   0x34
#define HID_USAGE_GRAVE        0x35
#define HID_USAGE_COMMA        0x36
#define HID_USAGE_DOT          0x37
#define HID_USAGE_SLASH        0x38
#define HID_USAGE_CAPSLOCK     0x39
#define HID_USAGE_F1           0x3A
#define HID_USAGE_F12          0x45
#define HID_USAGE_PRINTSCREEN  0x46
#define HID_USAGE_SCROLLLOCK   0x47
#define HID_USAGE_PAUSE        0x48
#define HID_USAGE_INSERT       0x49
#define HID_USAGE_HOME         0x4A
#define HID_USAGE_PAGEUP       0x4B
#define HID_USAGE_DELETE       0x4C
#define HID_USAGE_END          0x4D
#define HID_USAGE_PAGEDOWN     0x4E
#define HID_USAGE_RIGHT        0x4F
#define HID_USAGE_LEFT         0x50
#define HID_USAGE_DOWN         0x51
#define HID_USAGE_UP           0x52
#define HID_USAGE_NUMLOCK      0x53
#define HID_USAGE_KP_DIVIDE    0x54
#define HID_USAGE_KP_MULTIPLY  0x55
#define HID_USAGE_KP_SUBTRACT  0x56
#define HID_USAGE_KP_ADD       0x57
#define HID_USAGE_KP_ENTER     0x58
#define HID_USAGE_KP1          0x59
#define HID_USAGE_KP0          0x62
#define HID_USAGE_KP_DOT       0x63
#define HID_USAGE_MENU         0x65

#define HID_USAGE_LEFTCTRL     0xE0
#define HID_USAGE_LEFTSHIFT    0xE1
#define HID_USAGE_LEFTALT      0xE2
#define HID_USAGE_LEFTGUI      0xE3
#define HID_USAGE_RIGHTCTRL    0xE4
#define HID_USAGE_RIGHTSHIFT   0xE5
#define HID_USAGE_RIGHTALT     0xE6
#define HID_USAGE_RIGHTGUI     0xE7

#define HID_USAGE_Q            0x14
#define HID_USAGE_W            0x1A
#define HID_USAGE_A_KEY        0x04
#define HID_USAGE_S            0x16
#define HID_USAGE_U            0x18
#define HID_USAGE_I            0x0C
#define HID_USAGE_K            0x0E

#define LP_MOD_LCTRL   0x01
#define LP_MOD_LSHIFT  0x02
#define LP_MOD_LALT    0x04
#define LP_MOD_LGUI    0x08
#define LP_MOD_RCTRL   0x10
#define LP_MOD_RSHIFT  0x20
#define LP_MOD_RALT    0x40
#define LP_MOD_RGUI    0x80
#define LP_MOD_SHIFT   (LP_MOD_LSHIFT | LP_MOD_RSHIFT)
#define LP_MOD_CTRL    (LP_MOD_LCTRL  | LP_MOD_RCTRL)
#define LP_MOD_ALT     (LP_MOD_LALT   | LP_MOD_RALT)
#define LP_MOD_GUI     (LP_MOD_LGUI   | LP_MOD_RGUI)

typedef struct {
    UINT8  Usage;
    UINT8  Modifiers;
    CHAR16 Unicode;
    UINT16 ScanCode;
} HIDKey;

typedef struct {
    INT32  DeltaX;
    INT32  DeltaY;
    INT32  DeltaZ;
    UINT8  Buttons;
} HIDMouse;

LP_API void hid_init(void *efi_system_table);
LP_API void hid_mouse_init(void);
LP_API int  hid_read_key(HIDKey *key);
LP_API int  hid_wait_key(HIDKey *key, UINT64 timeout_ms);
LP_API int  hid_read_mouse(HIDMouse *mouse);
LP_API UINT8 hid_usage_from_scan(UINT16 scan_code);
LP_API UINT8 hid_usage_from_unicode(CHAR16 c, UINT8 *modifiers);

#endif
