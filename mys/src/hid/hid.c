/**
 * @file src/hid/hid.c
 * @brief hid module for SexyOS.
 */
#include "efi_types.h"
#include "kernel_api.h"
#include "lp/hid.h"
#include "lp/hal.h"

static void hid_hex(UINT64 value)
{
    char buf[19];
    int i;
    buf[0] = '0'; buf[1] = 'x';
    for (i = 0; i < 16; ++i)
        buf[2 + i] = "0123456789abcdef"[(value >> ((15 - i) * 4)) & 0xF];
    buf[18] = 0;
    serial_write(buf);
}

EFI_GUID gEfiSimpleTextInputExProtocolGuid =
    {0xdd9e7534, 0x7762, 0x4698, {0x8c, 0x14, 0xf5, 0x85, 0x17, 0xa6, 0x25, 0xaa}};
EFI_GUID gEfiSimplePointerProtocolGuid =
    {0x31878c87, 0x0b75, 0x11d5, {0x9a, 0x4f, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d}};

static EFI_GUID SimpleTextInputGuid =
    {0x387477c1, 0x69c7, 0x11d2, {0x8e, 0x39, 0x00, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};

#define MAX_INPUT_HANDLES 16

static EFI_SYSTEM_TABLE *gST;
static EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL *gEx[MAX_INPUT_HANDLES];
static EFI_SIMPLE_TEXT_INPUT_PROTOCOL *gBasic[MAX_INPUT_HANDLES];
static UINTN gExCount;
static UINTN gBasicCount;
static int gExValidSeen;
static EFI_SIMPLE_POINTER_PROTOCOL *gPointer;

static int gPs2Ready;
static UINT8 gPacket[4];
static int gPacketLen = 3;
static int gGot;
static int gAccX, gAccY;
static UINT8 gButtons, gReportedButtons;

static int ps2_wait_write(void)
{
    UINTN i;
    for (i = 0; i < 100000; ++i)
        if (!(cpu_inb(0x64) & 0x02)) return 1;
    return 0;
}

static int ps2_wait_read(void)
{
    UINTN i;
    for (i = 0; i < 100000; ++i)
        if (cpu_inb(0x64) & 0x01) return 1;
    return 0;
}

static void ps2_write_cmd(UINT8 c)
{
    if (ps2_wait_write()) cpu_outb(0x64, c);
}

static void ps2_write_data(UINT8 b)
{
    if (ps2_wait_write()) cpu_outb(0x60, b);
}

static int ps2_read_data(UINT8 *out)
{
    if (!ps2_wait_read()) return 0;
    *out = cpu_inb(0x60);
    return 1;
}

static int ps2_mouse_cmd(UINT8 cmd)
{
    UINT8 ack;
    ps2_write_cmd(0xD4);
    ps2_write_data(cmd);
    if (!ps2_read_data(&ack)) return 0;
    return ack == 0xFA;
}

static void ps2_drain(void)
{
    int i;
    for (i = 0; i < 64; ++i) {
        if (!(cpu_inb(0x64) & 0x01)) break;
        cpu_inb(0x60);
    }
}

static void ps2_mouse_init(void)
{
    UINT8 cfg, id = 0;
    int rate;

    gPs2Ready = 0;
    ps2_write_cmd(0xA8);
    ps2_write_cmd(0x20);
    if (!ps2_read_data(&cfg)) return;
    cfg &= (UINT8)~(0x01 | 0x02);
    cfg &= (UINT8)~0x20;
    ps2_write_cmd(0x60);
    ps2_write_data(cfg);
    ps2_drain();

    if (!ps2_mouse_cmd(0xF6)) return;
    for (rate = 0; rate < 3; ++rate) {
        static const UINT8 rates[3] = { 200, 100, 80 };
        if (!ps2_mouse_cmd(0xF3)) return;
        if (!ps2_mouse_cmd(rates[rate])) return;
    }
    if (ps2_mouse_cmd(0xF2)) {
        UINT8 got;
        if (ps2_read_data(&got)) id = got;
    }
    gPacketLen = (id == 3 || id == 4) ? 4 : 3;
    if (!ps2_mouse_cmd(0xF4)) return;

    gGot = 0;
    gAccX = gAccY = 0;
    gButtons = gReportedButtons = 0;
    gPs2Ready = 1;
    serial_write("[hid] ps2 mouse ready id=");
    hid_hex(id);
    serial_write(" len=");
    hid_hex((UINT64)gPacketLen);
    serial_write("\n");
}

static void ps2_mouse_poll(void)
{
    int guard;
    if (!gPs2Ready) return;

    for (guard = 0; guard < 64; ++guard) {
        UINT8 st = cpu_inb(0x64);
        UINT8 b;
        if (!(st & 0x01)) break;
        if (!(st & 0x20)) break;
        b = cpu_inb(0x60);

        if (gGot == 0 && !(b & 0x08)) continue;
        gPacket[gGot++] = b;
        if (gGot < gPacketLen) continue;
        gGot = 0;

        {
            UINT8 b0 = gPacket[0];
            int sx = (b0 & 0x10) ? -256 : 0;
            int sy = (b0 & 0x20) ? -256 : 0;
            int dx = (int)gPacket[1] + sx;
            int dy = -((int)gPacket[2] + sy);
            gAccX += dx;
            gAccY += dy;
            gButtons = b0 & 0x07;
        }
    }
}

static const char gKbLower[128] = {
    [0x02] = '1', [0x03] = '2', [0x04] = '3', [0x05] = '4', [0x06] = '5',
    [0x07] = '6', [0x08] = '7', [0x09] = '8', [0x0A] = '9', [0x0B] = '0',
    [0x0C] = '-', [0x0D] = '=', [0x10] = 'q', [0x11] = 'w', [0x12] = 'e',
    [0x13] = 'r', [0x14] = 't', [0x15] = 'y', [0x16] = 'u', [0x17] = 'i',
    [0x18] = 'o', [0x19] = 'p', [0x1A] = '[', [0x1B] = ']', [0x1E] = 'a',
    [0x1F] = 's', [0x20] = 'd', [0x21] = 'f', [0x22] = 'g', [0x23] = 'h',
    [0x24] = 'j', [0x25] = 'k', [0x26] = 'l', [0x27] = ';', [0x28] = '\'',
    [0x29] = '`', [0x2B] = '\\', [0x2C] = 'z', [0x2D] = 'x', [0x2E] = 'c',
    [0x2F] = 'v', [0x30] = 'b', [0x31] = 'n', [0x32] = 'm', [0x33] = ',',
    [0x34] = '.', [0x35] = '/', [0x39] = ' '
};

static const char gKbUpper[128] = {
    [0x02] = '!', [0x03] = '@', [0x04] = '#', [0x05] = '$', [0x06] = '%',
    [0x07] = '^', [0x08] = '&', [0x09] = '*', [0x0A] = '(', [0x0B] = ')',
    [0x0C] = '_', [0x0D] = '+', [0x10] = 'Q', [0x11] = 'W', [0x12] = 'E',
    [0x13] = 'R', [0x14] = 'T', [0x15] = 'Y', [0x16] = 'U', [0x17] = 'I',
    [0x18] = 'O', [0x19] = 'P', [0x1A] = '{', [0x1B] = '}', [0x1E] = 'A',
    [0x1F] = 'S', [0x20] = 'D', [0x21] = 'F', [0x22] = 'G', [0x23] = 'H',
    [0x24] = 'J', [0x25] = 'K', [0x26] = 'L', [0x27] = ':', [0x28] = '"',
    [0x29] = '~', [0x2B] = '|', [0x2C] = 'Z', [0x2D] = 'X', [0x2E] = 'C',
    [0x2F] = 'V', [0x30] = 'B', [0x31] = 'N', [0x32] = 'M', [0x33] = '<',
    [0x34] = '>', [0x35] = '?', [0x39] = ' '
};

static HIDKey gKbQueue[32];
static int gKbHead;
static int gKbTail;
static int gKbShift;
static int gKbCtrl;
static int gKbAlt;
static int gKbExtended;

static void kb_push(const HIDKey *key)
{
    int next = (gKbTail + 1) % 32;
    if (next == gKbHead) return;
    gKbQueue[gKbTail] = *key;
    gKbTail = next;
}

static void ps2_keyboard_poll(void)
{
    int guard;
    ps2_mouse_poll();
    for (guard = 0; guard < 64; ++guard) {
        UINT8 st = cpu_inb(0x64);
        UINT8 sc;
        HIDKey key;

        if (!(st & 0x01)) break;
        if (st & 0x20) break;
        sc = cpu_inb(0x60);

        if (sc == 0xE0) { gKbExtended = 1; continue; }
        if (sc == 0xE1) { continue; }

        if (sc & 0x80) {
            UINT8 make = sc & 0x7F;
            if (!gKbExtended) {
                if (make == 0x2A || make == 0x36) gKbShift = 0;
                if (make == 0x1D) gKbCtrl = 0;
                if (make == 0x38) gKbAlt = 0;
            }
            gKbExtended = 0;
            continue;
        }

        key.Unicode = 0;
        key.ScanCode = sc;
        key.Usage = 0;
        key.Modifiers = (UINT8)((gKbShift ? LP_MOD_LSHIFT : 0) |
                                (gKbCtrl ? LP_MOD_LCTRL : 0) |
                                (gKbAlt ? LP_MOD_LALT : 0));

        if (gKbExtended) {
            if (sc == 0x1C) key.Unicode = 0x0D;
            else if (sc == 0x48) key.Usage = HID_USAGE_UP;
            else if (sc == 0x50) key.Usage = HID_USAGE_DOWN;
            else if (sc == 0x4B) key.Usage = HID_USAGE_LEFT;
            else if (sc == 0x4D) key.Usage = HID_USAGE_RIGHT;
            else if (sc == 0x53) key.Usage = HID_USAGE_DELETE;
            else if (sc == 0x47) key.Usage = HID_USAGE_HOME;
            else if (sc == 0x4F) key.Usage = HID_USAGE_END;
            else if (sc == 0x49) key.Usage = HID_USAGE_PAGEUP;
            else if (sc == 0x51) key.Usage = HID_USAGE_PAGEDOWN;
            gKbExtended = 0;
        } else if (sc == 0x2A || sc == 0x36) {
            gKbShift = 1;
            continue;
        } else if (sc == 0x1D) {
            gKbCtrl = 1;
            continue;
        } else if (sc == 0x38) {
            gKbAlt = 1;
            continue;
        } else if (sc == 0x01) {
            key.Usage = HID_USAGE_ESCAPE;
            key.Unicode = 0x1B;
        } else if (sc == 0x0E) {
            key.Usage = HID_USAGE_BACKSPACE;
            key.Unicode = 0x08;
        } else if (sc == 0x0F) {
            key.Usage = HID_USAGE_TAB;
            key.Unicode = 0x09;
        } else if (sc == 0x1C) {
            key.Usage = HID_USAGE_ENTER;
            key.Unicode = 0x0D;
        } else {
            char c = gKbShift ? gKbUpper[sc] : gKbLower[sc];
            key.Unicode = (CHAR16)(UINT8)c;
            if (gKbCtrl && c >= 'a' && c <= 'z')
                key.Unicode = (CHAR16)(c - 'a' + 1);
        }
        if (!key.Usage && key.Unicode)
            key.Usage = hid_usage_from_unicode(key.Unicode, &key.Modifiers);
        kb_push(&key);
    }
}

static UINT8 modifiers_from_efi(EFI_KEY_SHIFT_STATE state)
{
    UINT8 mods = 0;
    if (state & EFI_LEFT_CONTROL_PRESSED)  mods |= LP_MOD_LCTRL;
    if (state & EFI_LEFT_SHIFT_PRESSED)    mods |= LP_MOD_LSHIFT;
    if (state & EFI_LEFT_ALT_PRESSED)      mods |= LP_MOD_LALT;
    if (state & EFI_LEFT_LOGO_PRESSED)     mods |= LP_MOD_LGUI;
    if (state & EFI_RIGHT_CONTROL_PRESSED) mods |= LP_MOD_RCTRL;
    if (state & EFI_RIGHT_SHIFT_PRESSED)   mods |= LP_MOD_RSHIFT;
    if (state & EFI_RIGHT_ALT_PRESSED)     mods |= LP_MOD_RALT;
    if (state & EFI_RIGHT_LOGO_PRESSED)    mods |= LP_MOD_RGUI;
    return mods;
}

UINT8 hid_usage_from_scan(UINT16 scan)
{
    if (scan >= 0x0B && scan <= 0x16)
        return (UINT8)(HID_USAGE_F1 + (scan - 0x0B));
    if (scan >= 0x18 && scan <= 0x1C)
        return (UINT8)(0x68 + (scan - 0x18));

    switch (scan) {
    case 0x01: return HID_USAGE_UP;
    case 0x02: return HID_USAGE_DOWN;
    case 0x03: return HID_USAGE_RIGHT;
    case 0x04: return HID_USAGE_LEFT;
    case 0x05: return HID_USAGE_HOME;
    case 0x06: return HID_USAGE_END;
    case 0x07: return HID_USAGE_INSERT;
    case 0x08: return HID_USAGE_DELETE;
    case 0x09: return HID_USAGE_PAGEUP;
    case 0x0A: return HID_USAGE_PAGEDOWN;
    case 0x17: return HID_USAGE_ESCAPE;
    case 0x1D: return HID_USAGE_LEFTCTRL;
    case 0x1E: return HID_USAGE_LEFTSHIFT;
    case 0x1F: return HID_USAGE_LEFTALT;
    case 0x20: return HID_USAGE_LEFTGUI;
    case 0x21: return HID_USAGE_RIGHTCTRL;
    case 0x22: return HID_USAGE_RIGHTSHIFT;
    case 0x23: return HID_USAGE_RIGHTALT;
    case 0x24: return HID_USAGE_RIGHTGUI;
    case 0x25: return HID_USAGE_MENU;
    case 0x26: return HID_USAGE_PRINTSCREEN;
    case 0x27: return HID_USAGE_PAUSE;
    case 0x48: return HID_USAGE_UP;
    case 0x4B: return HID_USAGE_LEFT;
    case 0x4D: return HID_USAGE_RIGHT;
    case 0x50: return HID_USAGE_DOWN;
    default:   return 0;
    }
}

UINT8 hid_usage_from_unicode(CHAR16 c, UINT8 *modifiers)
{
    UINT8 usage = 0;
    UINT8 shift = 0;

    if (c >= L'a' && c <= L'z') {
        usage = (UINT8)(HID_USAGE_A + (c - L'a'));
    } else if (c >= L'A' && c <= L'Z') {
        usage = (UINT8)(HID_USAGE_A + (c - L'A'));
        shift = 1;
    } else if (c >= L'1' && c <= L'9') {
        usage = (UINT8)(HID_USAGE_1 + (c - L'1'));
    } else {
        switch (c) {
        case L'0':       usage = HID_USAGE_0; break;
        case L'\r':
        case L'\n':      usage = HID_USAGE_ENTER; break;
        case 0x1B:       usage = HID_USAGE_ESCAPE; break;
        case L'\b':      usage = HID_USAGE_BACKSPACE; break;
        case L'\t':      usage = HID_USAGE_TAB; break;
        case L' ':       usage = HID_USAGE_SPACE; break;
        case L'-':       usage = HID_USAGE_MINUS; break;
        case L'_':       usage = HID_USAGE_MINUS; shift = 1; break;
        case L'=':       usage = HID_USAGE_EQUALS; break;
        case L'+':       usage = HID_USAGE_EQUALS; shift = 1; break;
        case L'[':       usage = HID_USAGE_LEFTBRACE; break;
        case L'{':       usage = HID_USAGE_LEFTBRACE; shift = 1; break;
        case L']':       usage = HID_USAGE_RIGHTBRACE; break;
        case L'}':       usage = HID_USAGE_RIGHTBRACE; shift = 1; break;
        case L'\\':      usage = HID_USAGE_BACKSLASH; break;
        case L'|':       usage = HID_USAGE_BACKSLASH; shift = 1; break;
        case L';':       usage = HID_USAGE_SEMICOLON; break;
        case L':':       usage = HID_USAGE_SEMICOLON; shift = 1; break;
        case L'\'':      usage = HID_USAGE_APOSTROPHE; break;
        case L'"':       usage = HID_USAGE_APOSTROPHE; shift = 1; break;
        case L'`':       usage = HID_USAGE_GRAVE; break;
        case L'~':       usage = HID_USAGE_GRAVE; shift = 1; break;
        case L',':       usage = HID_USAGE_COMMA; break;
        case L'<':       usage = HID_USAGE_COMMA; shift = 1; break;
        case L'.':       usage = HID_USAGE_DOT; break;
        case L'>':       usage = HID_USAGE_DOT; shift = 1; break;
        case L'/':       usage = HID_USAGE_SLASH; break;
        case L'?':       usage = HID_USAGE_SLASH; shift = 1; break;
        case L'!':       usage = HID_USAGE_1; shift = 1; break;
        case L'@':       usage = 0x1F; shift = 1; break;
        case L'#':       usage = 0x20; shift = 1; break;
        case L'$':       usage = 0x21; shift = 1; break;
        case L'%':       usage = 0x22; shift = 1; break;
        case L'^':       usage = 0x23; shift = 1; break;
        case L'&':       usage = 0x24; shift = 1; break;
        case L'*':       usage = 0x25; shift = 1; break;
        case L'(':       usage = 0x26; shift = 1; break;
        case L')':       usage = HID_USAGE_0; shift = 1; break;
        default:         usage = 0; break;
        }
    }

    if (modifiers && shift)
        *modifiers |= LP_MOD_LSHIFT;
    return usage;
}

void hid_init(void *efi_system_table)
{
    EFI_HANDLE *handles = 0;
    UINTN count = 0;
    UINTN i;
    EFI_STATUS s;

    gST = (EFI_SYSTEM_TABLE*)efi_system_table;
    gExCount = 0;
    gBasicCount = 0;
    gExValidSeen = 0;
    gPointer = 0;
    if (!gST || !gST->BootServices) return;

    s = gST->BootServices->LocateHandleBuffer(2 ,
                                              &gEfiSimpleTextInputExProtocolGuid,
                                              0, &count, &handles);
    if (!EFI_ERROR(s) && handles) {
        for (i = 0; i < count && gExCount < MAX_INPUT_HANDLES; ++i) {
            EFI_SIMPLE_TEXT_INPUT_EX_PROTOCOL *ex = 0;
            if (!EFI_ERROR(gST->BootServices->HandleProtocol(handles[i],
                    &gEfiSimpleTextInputExProtocolGuid, (void**)&ex)) && ex)
                gEx[gExCount++] = ex;
        }
        gST->BootServices->FreePool(handles);
    }

    handles = 0;
    count = 0;
    s = gST->BootServices->LocateHandleBuffer(2 ,
                                              &SimpleTextInputGuid,
                                              0, &count, &handles);
    if (!EFI_ERROR(s) && handles) {
        for (i = 0; i < count && gBasicCount < MAX_INPUT_HANDLES; ++i) {
            EFI_SIMPLE_TEXT_INPUT_PROTOCOL *basic = 0;
            if (!EFI_ERROR(gST->BootServices->HandleProtocol(handles[i],
                    &SimpleTextInputGuid, (void**)&basic)) && basic)
                gBasic[gBasicCount++] = basic;
        }
        gST->BootServices->FreePool(handles);
    }

    if (gBasicCount == 0 && gST->ConIn)
        gBasic[gBasicCount++] = gST->ConIn;

    gST->BootServices->LocateProtocol(&gEfiSimplePointerProtocolGuid, 0,
                                      (void**)&gPointer);
    serial_write("[hid] pointer="); hid_hex((UINT64)(UINTN)gPointer);
    serial_write(" ex="); hid_hex(gExCount);
    serial_write(" basic="); hid_hex(gBasicCount);
    serial_write("\n");
}

void hid_mouse_init(void)
{
    ps2_mouse_init();
}

static int fill_key(HIDKey *key, EFI_INPUT_KEY *basic, EFI_KEY_SHIFT_STATE shift)
{
    key->Unicode = basic->UnicodeChar;
    key->ScanCode = (UINT16)basic->ScanCode;
    key->Modifiers = modifiers_from_efi(shift);
    key->Usage = hid_usage_from_scan(key->ScanCode);
    if (!key->Usage && key->Unicode)
        key->Usage = hid_usage_from_unicode(key->Unicode, &key->Modifiers);
    return 0;
}

int hid_read_key(HIDKey *key)
{
    UINTN i;

    if (!key) return -1;

    if (!gST) {
        CHAR16 unicode = 0;
        UINT16 scan = 0;
        if (kapi_read_key(&unicode, &scan) != 0) return -1;
        key->Unicode = unicode;
        key->ScanCode = scan;
        key->Modifiers = 0;
        key->Usage = 0;
        if (unicode)
            key->Usage = hid_usage_from_unicode(unicode, &key->Modifiers);
        if (!key->Usage) {
            if (scan == 0x01) key->Usage = HID_USAGE_ESCAPE;
            else if (scan == 0x1C) key->Usage = HID_USAGE_ENTER;
            else if (scan == 0x0E) key->Usage = HID_USAGE_BACKSPACE;
        }
        return 0;
    }

    ps2_keyboard_poll();
    if (gKbHead != gKbTail) {
        *key = gKbQueue[gKbHead];
        gKbHead = (gKbHead + 1) % 32;
        return 0;
    }

    for (i = 0; i < gExCount; ++i) {
        EFI_KEY_DATA data;
        if (!EFI_ERROR(gEx[i]->ReadKeyStrokeEx(gEx[i], &data))) {
            if (data.Key.UnicodeChar != 0 ||
                (data.Key.ScanCode > 0 && data.Key.ScanCode < 0x80)) {
                gExValidSeen = 1;
                return fill_key(key, &data.Key, data.KeyState.KeyShiftState);
            }
        }
    }

    if (!gExValidSeen) {
        for (i = 0; i < gBasicCount; ++i) {
            EFI_INPUT_KEY basic;
            if (!EFI_ERROR(gBasic[i]->ReadKeyStroke(gBasic[i], &basic))) {
                if (basic.UnicodeChar != 0 ||
                    (basic.ScanCode > 0 && basic.ScanCode < 0x80))
                    return fill_key(key, &basic, 0);
            }
        }
    }

    return -1;
}

int hid_wait_key(HIDKey *key, UINT64 timeout_ms)
{
    UINT64 waited = 0;

    for (;;) {
        if (hid_read_key(key) == 0) return 0;
        if (timeout_ms && waited >= timeout_ms) return -1;
        cpu_idle();
        if (timeout_ms) waited++;
    }
}

int hid_read_mouse(HIDMouse *mouse)
{
    EFI_SIMPLE_POINTER_STATE state;

    if (!mouse) return -1;

    if (gPs2Ready) {
        ps2_mouse_poll();
        if (gAccX || gAccY || gButtons != gReportedButtons) {
            mouse->DeltaX = gAccX;
            mouse->DeltaY = gAccY;
            mouse->DeltaZ = 0;
            mouse->Buttons = gButtons;
            gAccX = gAccY = 0;
            gReportedButtons = gButtons;
            return 0;
        }
        return -1;
    }

    if (!gPointer) return -1;
    if (EFI_ERROR(gPointer->GetState(gPointer, &state))) return -1;

    mouse->DeltaX = state.RelativeMovementX;
    mouse->DeltaY = state.RelativeMovementY;
    mouse->DeltaZ = state.RelativeMovementZ;
    mouse->Buttons = (UINT8)((state.LeftButton ? 1 : 0) | (state.RightButton ? 2 : 0));
    return 0;
}
