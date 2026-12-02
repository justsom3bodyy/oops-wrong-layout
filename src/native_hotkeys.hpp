#pragma once
#include <string>

enum class OwlHotkeyAction {
    NONE = 0,
    CONVERT = 1,
    TOGGLE = 2,
    CYCLE_LAYOUT = 3
};

bool owl_hotkeys_init(
    const std::string& convert_combo,
    const std::string& toggle_combo,
    const std::string& cycle_combo
);

OwlHotkeyAction owl_hotkeys_poll();
void owl_simulate_copy();
void owl_simulate_paste();
const char* owl_hotkeys_backend_name();
void owl_hotkeys_shutdown();
