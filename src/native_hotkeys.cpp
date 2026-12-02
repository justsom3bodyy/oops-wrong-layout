#include "native_hotkeys.hpp"
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

struct ParsedHotkey {
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    bool super = false;
    std::string key;
};

static std::string to_upper_ascii(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    return s;
}

static ParsedHotkey parse_hotkey(const std::string& combo) {
    ParsedHotkey out;
    std::stringstream ss(combo);
    std::string tok;
    while (std::getline(ss, tok, '+')) {
        std::string u = to_upper_ascii(tok);
        if (u == "CTRL" || u == "CONTROL") out.ctrl = true;
        else if (u == "ALT" || u == "OPTION") out.alt = true;
        else if (u == "SHIFT") out.shift = true;
        else if (u == "SUPER" || u == "WIN" || u == "CMD" || u == "META") out.super = true;
        else out.key = u;
    }
    return out;
}

static void sleep_ms(int ms) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
}

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static UINT win_vk_from_key(const std::string& k) {
    if (k.size() == 1 && ((k[0] >= 'A' && k[0] <= 'Z') || (k[0] >= '0' && k[0] <= '9'))) {
        return static_cast<UINT>(k[0]);
    }
    if (k.size() >= 2 && k[0] == 'F') {
        int fn = std::atoi(k.c_str() + 1);
        if (fn >= 1 && fn <= 12) return static_cast<UINT>(VK_F1 + fn - 1);
    }
    if (k == "SPACE") return VK_SPACE;
    if (k == "PAUSE") return VK_PAUSE;
    return 'R';
}

static bool reg_win_hk(int id, const std::string& combo) {
    ParsedHotkey hk = parse_hotkey(combo);
    UINT mods = MOD_NOREPEAT;
    if (hk.ctrl) mods |= MOD_CONTROL;
    if (hk.alt) mods |= MOD_ALT;
    if (hk.shift) mods |= MOD_SHIFT;
    if (hk.super) mods |= MOD_WIN;
    return RegisterHotKey(nullptr, id, mods, win_vk_from_key(hk.key)) != 0;
}

static void win_release_modifiers() {
    WORD keys[] = {VK_MENU, VK_LMENU, VK_RMENU, VK_SHIFT, VK_LSHIFT, VK_RSHIFT, VK_CONTROL, VK_LCONTROL, VK_RCONTROL, VK_LWIN, VK_RWIN};
    INPUT inputs[11]{};
    for (int i = 0; i < 11; ++i) {
        inputs[i].type = INPUT_KEYBOARD;
        inputs[i].ki.wVk = keys[i];
        inputs[i].ki.dwFlags = KEYEVENTF_KEYUP;
    }
    SendInput(11, inputs, sizeof(INPUT));
}

static void win_send_ctrl_char(WORD vk) {
    win_release_modifiers();
    sleep_ms(20);
    INPUT inputs[4]{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = VK_CONTROL;
    inputs[1].type = INPUT_KEYBOARD;
    inputs[1].ki.wVk = vk;
    inputs[2].type = INPUT_KEYBOARD;
    inputs[2].ki.wVk = vk;
    inputs[2].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[3].type = INPUT_KEYBOARD;
    inputs[3].ki.wVk = VK_CONTROL;
    inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(4, inputs, sizeof(INPUT));
}

static bool g_win_ok = false;

bool owl_hotkeys_init(const std::string& c, const std::string& t, const std::string& y) {
    bool a = reg_win_hk(1, c);
    bool b = reg_win_hk(2, t);
    bool d = reg_win_hk(3, y);
    g_win_ok = (a || b || d);
    return g_win_ok;
}

OwlHotkeyAction owl_hotkeys_poll() {
    MSG msg{};
    if (PeekMessageW(&msg, nullptr, WM_HOTKEY, WM_HOTKEY, PM_REMOVE)) {
        if (msg.wParam == 1) return OwlHotkeyAction::CONVERT;
        if (msg.wParam == 2) return OwlHotkeyAction::TOGGLE;
        if (msg.wParam == 3) return OwlHotkeyAction::CYCLE_LAYOUT;
    }
    return OwlHotkeyAction::NONE;
}

void owl_simulate_copy() { win_send_ctrl_char('C'); }
void owl_simulate_paste() { win_send_ctrl_char('V'); }
const char* owl_hotkeys_backend_name() { return g_win_ok ? "Win32 (RegisterHotKey + SendInput)" : "Win32 (hotkey conflict)"; }
void owl_hotkeys_shutdown() {
    UnregisterHotKey(nullptr, 1);
    UnregisterHotKey(nullptr, 2);
    UnregisterHotKey(nullptr, 3);
}

#elif defined(__APPLE__)
#include <ApplicationServices/ApplicationServices.h>
#include <Carbon/Carbon.h>

static std::mutex g_mac_mu;
static std::vector<OwlHotkeyAction> g_mac_queue;
static EventHandlerRef g_mac_handler = nullptr;
static EventHotKeyRef g_mac_refs[3]{};
static bool g_mac_ok = false;

static UInt32 mac_keycode_from_key(const std::string& k) {
    if (k.size() == 1) {
        switch (k[0]) {
            case 'A': return kVK_ANSI_A; case 'B': return kVK_ANSI_B; case 'C': return kVK_ANSI_C;
            case 'D': return kVK_ANSI_D; case 'E': return kVK_ANSI_E; case 'F': return kVK_ANSI_F;
            case 'G': return kVK_ANSI_G; case 'H': return kVK_ANSI_H; case 'I': return kVK_ANSI_I;
            case 'J': return kVK_ANSI_J; case 'K': return kVK_ANSI_K; case 'L': return kVK_ANSI_L;
            case 'M': return kVK_ANSI_M; case 'N': return kVK_ANSI_N; case 'O': return kVK_ANSI_O;
            case 'P': return kVK_ANSI_P; case 'Q': return kVK_ANSI_Q; case 'R': return kVK_ANSI_R;
            case 'S': return kVK_ANSI_S; case 'T': return kVK_ANSI_T; case 'U': return kVK_ANSI_U;
            case 'V': return kVK_ANSI_V; case 'W': return kVK_ANSI_W; case 'X': return kVK_ANSI_X;
            case 'Y': return kVK_ANSI_Y; case 'Z': return kVK_ANSI_Z;
            case '0': return kVK_ANSI_0; case '1': return kVK_ANSI_1; case '2': return kVK_ANSI_2;
            case '3': return kVK_ANSI_3; case '4': return kVK_ANSI_4; case '5': return kVK_ANSI_5;
            case '6': return kVK_ANSI_6; case '7': return kVK_ANSI_7; case '8': return kVK_ANSI_8;
            case '9': return kVK_ANSI_9;
            default: break;
        }
    }
    if (k == "SPACE") return kVK_Space;
    return kVK_ANSI_R;
}

static OSStatus owl_mac_handler(EventHandlerCallRef next, EventRef ev, void*) {
    if (GetEventClass(ev) == kEventClassKeyboard && GetEventKind(ev) == kEventHotKeyPressed) {
        EventHotKeyID hk_id{};
        GetEventParameter(ev, kEventParamDirectObject, typeEventHotKeyID, nullptr, sizeof(hk_id), nullptr, &hk_id);
        if (hk_id.signature == 'OWL1') {
            std::lock_guard<std::mutex> lk(g_mac_mu);
            if (hk_id.id == 1) g_mac_queue.push_back(OwlHotkeyAction::CONVERT);
            else if (hk_id.id == 2) g_mac_queue.push_back(OwlHotkeyAction::TOGGLE);
            else if (hk_id.id == 3) g_mac_queue.push_back(OwlHotkeyAction::CYCLE_LAYOUT);
        }
    }
    return CallNextEventHandler(next, ev);
}

static bool reg_mac_hk(UInt32 id, const std::string& combo, EventHotKeyRef* out_ref) {
    ParsedHotkey hk = parse_hotkey(combo);
    UInt32 mods = 0;
    if (hk.ctrl) mods |= controlKey;
    if (hk.alt) mods |= optionKey;
    if (hk.shift) mods |= shiftKey;
    if (hk.super) mods |= cmdKey;
    EventHotKeyID hk_id{'OWL1', id};
    return RegisterEventHotKey(mac_keycode_from_key(hk.key), mods, hk_id, GetApplicationEventTarget(), 0, out_ref) == noErr;
}

static void mac_send_cmd_key(CGKeyCode key) {
    CGEventSourceRef src = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);
    if (!src) return;
    CGEventRef down = CGEventCreateKeyboardEvent(src, key, true);
    CGEventRef up = CGEventCreateKeyboardEvent(src, key, false);
    CGEventSetFlags(down, kCGEventFlagMaskCommand);
    CGEventSetFlags(up, kCGEventFlagMaskCommand);
    CGEventPost(kCGHIDEventTap, down);
    CGEventPost(kCGHIDEventTap, up);
    CFRelease(down);
    CFRelease(up);
    CFRelease(src);
}

bool owl_hotkeys_init(const std::string& c, const std::string& t, const std::string& y) {
    EventTypeSpec spec{kEventClassKeyboard, kEventHotKeyPressed};
    if (InstallEventHandler(GetApplicationEventTarget(), NewEventHandlerUPP(owl_mac_handler), 1, &spec, nullptr, &g_mac_handler) != noErr) {
        return false;
    }
    bool a = reg_mac_hk(1, c, &g_mac_refs[0]);
    bool b = reg_mac_hk(2, t, &g_mac_refs[1]);
    bool d = reg_mac_hk(3, y, &g_mac_refs[2]);
    g_mac_ok = (a || b || d);
    return g_mac_ok;
}

OwlHotkeyAction owl_hotkeys_poll() {
    std::lock_guard<std::mutex> lk(g_mac_mu);
    if (g_mac_queue.empty()) return OwlHotkeyAction::NONE;
    OwlHotkeyAction act = g_mac_queue.front();
    g_mac_queue.erase(g_mac_queue.begin());
    return act;
}

void owl_simulate_copy() { mac_send_cmd_key((CGKeyCode)kVK_ANSI_C); }
void owl_simulate_paste() { mac_send_cmd_key((CGKeyCode)kVK_ANSI_V); }
const char* owl_hotkeys_backend_name() { return g_mac_ok ? "macOS Carbon + CGEvent" : "macOS (grant Accessibility permission)"; }
void owl_hotkeys_shutdown() {
    for (int i = 0; i < 3; ++i) {
        if (g_mac_refs[i]) { UnregisterEventHotKey(g_mac_refs[i]); g_mac_refs[i] = nullptr; }
    }
    if (g_mac_handler) { RemoveEventHandler(g_mac_handler); g_mac_handler = nullptr; }
}

#elif defined(OWL_HAS_X11)
#include <X11/Xlib.h>
#include <X11/keysym.h>
#include <X11/extensions/XTest.h>

struct X11Grab {
    KeyCode keycode = 0;
    unsigned int mods = 0;
    OwlHotkeyAction action = OwlHotkeyAction::NONE;
};

static Display* g_dpy = nullptr;
static Window g_root = 0;
static unsigned int g_numlock_mask = 0;
static std::vector<X11Grab> g_grabs;
static bool g_x11_conflict = false;
static bool g_is_wayland = false;

static int owl_x11_err_handler(Display*, XErrorEvent* ev) {
    if (ev && ev->error_code == BadAccess) {
        g_x11_conflict = true;
    }
    return 0;
}

static unsigned int detect_numlock_mask(Display* dpy) {
    XModifierKeymap* modmap = XGetModifierMapping(dpy);
    if (!modmap) return Mod2Mask;
    KeyCode nl = XKeysymToKeycode(dpy, XK_Num_Lock);
    unsigned int mask = 0;
    for (int i = 0; i < 8; ++i) {
        for (int j = 0; j < modmap->max_keypermod; ++j) {
            if (modmap->modifiermap[i * modmap->max_keypermod + j] == nl && nl != 0) {
                mask = (1u << i);
            }
        }
    }
    XFreeModifiermap(modmap);
    return mask ? mask : Mod2Mask;
}

static void reg_x11_hk(const std::string& combo, OwlHotkeyAction act) {
    if (!g_dpy) return;
    ParsedHotkey hk = parse_hotkey(combo);
    std::string sym_name = hk.key;
    if (sym_name.size() == 1 && sym_name[0] >= 'A' && sym_name[0] <= 'Z') {
        sym_name[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(sym_name[0])));
    } else if (sym_name == "SPACE") {
        sym_name = "space";
    }
    KeySym ks = XStringToKeysym(sym_name.c_str());
    if (ks == NoSymbol) return;
    KeyCode kc = XKeysymToKeycode(g_dpy, ks);
    if (kc == 0) return;

    unsigned int mods = 0;
    if (hk.ctrl) mods |= ControlMask;
    if (hk.alt) mods |= Mod1Mask;
    if (hk.shift) mods |= ShiftMask;
    if (hk.super) mods |= Mod4Mask;

    unsigned int locks[4] = {0, LockMask, g_numlock_mask, LockMask | g_numlock_mask};
    auto prev = XSetErrorHandler(owl_x11_err_handler);
    for (unsigned int lm : locks) {
        XGrabKey(g_dpy, kc, mods | lm, g_root, True, GrabModeAsync, GrabModeAsync);
    }
    XSync(g_dpy, False);
    XSetErrorHandler(prev);

    g_grabs.push_back({kc, mods, act});
}

static void x11_release_modifiers() {
    if (!g_dpy) return;
    const KeySym mod_syms[] = {
        XK_Alt_L, XK_Alt_R, XK_Shift_L, XK_Shift_R,
        XK_Control_L, XK_Control_R, XK_Super_L, XK_Super_R
    };
    for (KeySym sym : mod_syms) {
        KeyCode kc = XKeysymToKeycode(g_dpy, sym);
        if (kc != 0) XTestFakeKeyEvent(g_dpy, kc, False, CurrentTime);
    }
    XFlush(g_dpy);
}

static void x11_send_ctrl_key(KeySym sym) {
    if (!g_dpy) return;
    x11_release_modifiers();
    sleep_ms(20);
    KeyCode ctrl = XKeysymToKeycode(g_dpy, XK_Control_L);
    KeyCode key = XKeysymToKeycode(g_dpy, sym);
    if (!ctrl || !key) return;
    XTestFakeKeyEvent(g_dpy, ctrl, True, CurrentTime);
    XTestFakeKeyEvent(g_dpy, key, True, CurrentTime);
    XTestFakeKeyEvent(g_dpy, key, False, CurrentTime);
    XTestFakeKeyEvent(g_dpy, ctrl, False, CurrentTime);
    XFlush(g_dpy);
}

bool owl_hotkeys_init(const std::string& c, const std::string& t, const std::string& y) {
    g_is_wayland = (std::getenv("WAYLAND_DISPLAY") != nullptr);
    g_dpy = XOpenDisplay(nullptr);
    if (!g_dpy) return false;
    g_root = DefaultRootWindow(g_dpy);
    g_numlock_mask = detect_numlock_mask(g_dpy);
    reg_x11_hk(c, OwlHotkeyAction::CONVERT);
    reg_x11_hk(t, OwlHotkeyAction::TOGGLE);
    reg_x11_hk(y, OwlHotkeyAction::CYCLE_LAYOUT);
    return !g_grabs.empty();
}

OwlHotkeyAction owl_hotkeys_poll() {
    if (!g_dpy) return OwlHotkeyAction::NONE;
    OwlHotkeyAction found = OwlHotkeyAction::NONE;
    while (XPending(g_dpy) > 0) {
        XEvent ev{};
        XNextEvent(g_dpy, &ev);
        if (ev.type == KeyPress && !ev.xkey.send_event) {
            unsigned int clean = ev.xkey.state & (ControlMask | Mod1Mask | ShiftMask | Mod4Mask);
            for (const auto& g : g_grabs) {
                if (ev.xkey.keycode == g.keycode && clean == g.mods) {
                    found = g.action;
                }
            }
        }
    }
    return found;
}

void owl_simulate_copy() { x11_send_ctrl_key(XK_c); }
void owl_simulate_paste() { x11_send_ctrl_key(XK_v); }

const char* owl_hotkeys_backend_name() {
    if (!g_dpy) return "No X11 display (bind compositor key -> pkill -USR1 owl)";
    if (g_is_wayland) return "XWayland XGrabKey (native Wayland: bind pkill -USR1 owl)";
    if (g_x11_conflict) return "X11 (some hotkey conflicted with WM - edit owl.ini)";
    return "X11 (XGrabKey + XTest active)";
}

void owl_hotkeys_shutdown() {
    if (!g_dpy) return;
    unsigned int locks[4] = {0, LockMask, g_numlock_mask, LockMask | g_numlock_mask};
    for (const auto& g : g_grabs) {
        for (unsigned int lm : locks) {
            XUngrabKey(g_dpy, g.keycode, g.mods | lm, g_root);
        }
    }
    g_grabs.clear();
    XCloseDisplay(g_dpy);
    g_dpy = nullptr;
}

#else
bool owl_hotkeys_init(const std::string&, const std::string&, const std::string&) { return false; }
OwlHotkeyAction owl_hotkeys_poll() { return OwlHotkeyAction::NONE; }
void owl_simulate_copy() {}
void owl_simulate_paste() {}
const char* owl_hotkeys_backend_name() { return "Stub backend (use tray or pkill -USR1 owl)"; }
void owl_hotkeys_shutdown() {}
#endif
