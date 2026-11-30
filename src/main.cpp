#include <SDL3/SDL.h>
#include <SDL3/SDL_tray.h>
#include <SDL3/SDL_main.h>
#include <atomic>
#include <string>
#include "layout_engine.hpp"

static std::atomic<bool> g_active{true};
static std::atomic<bool> g_window_open{false};
static std::string g_layout_pair = "en-ru";

std::string convert_selected_text(
    const std::string& input,
    const std::vector<OwlRule>& rules,
    const LayoutMap& active_map
) {
    for (const auto& r : rules) {
        if (input == r.trigger) return r.replacement;
    }
    return convert_by_layout_map(input, active_map, false);
}

void handle_convert_hotkey(const std::vector<OwlRule>& rules, const LayoutMap& active_map) {
    if (!g_active.load()) return;
    // 1. save current clipboard contents (SDL_GetClipboardText)
    // 2. simulate Copy (ctrl+c / cmd+c) for the selected text
    // 3. transform text via convert_selected_text(text, rules, active_map)
    // 4. write result (SDL_SetClipboardText) and simulate Paste
    // 5. restore original clipboard after 35 ms
    (void)rules;
    (void)active_map;
}

void open_imgui_sdl3_settings(bool dark_theme) {
    SDL_Window* win = SDL_CreateWindow(
        "oops! wrong layout — Settings",
        860, 560,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );
    if (!win) {
        g_window_open = false;
        return;
    }
    SDL_Renderer* ren = SDL_CreateRenderer(win, nullptr);
    // initialize ImGui_ImplSDL3 + ImGui_ImplSDLRenderer3
    // event-driven SDL_WaitEventTimeout(100) loop for minimal idle CPU usage
    (void)dark_theme;
    if (ren) SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    g_window_open = false;
}

int main(int argc, char** argv) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return 1;
    }
    auto rules = default_owl_rules();
    auto active_map = load_layout_map("layouts/" + g_layout_pair + ".map");

    SDL_Tray* tray = SDL_CreateTray(nullptr, "oops! wrong layout");
    SDL_TrayMenu* menu = tray ? SDL_CreateTrayMenu(tray) : nullptr;
    if (menu) {
        SDL_InsertTrayEntryAt(menu, -1, "Open Settings", SDL_TRAYENTRY_BUTTON);
        SDL_InsertTrayEntryAt(menu, -1, "Pause / Resume", SDL_TRAYENTRY_BUTTON);
        SDL_InsertTrayEntryAt(menu, -1, "Check GitHub Updates", SDL_TRAYENTRY_BUTTON);
    }

    // register global OS hotkeys:
    // convert=Alt+Shift+R, toggle=ctrl+alt+p, rules=3
    // auto-update check via https://api.github.com/repos/justsom3bodyy/oops-wrong-layout/releases/latest
    if (!(argc > 1 && std::string(argv[1]) == "--tray")) {
        g_window_open = true;
        open_imgui_sdl3_settings(true);
    }

    (void)active_map;
    if (tray) SDL_DestroyTray(tray);
    SDL_Quit();
    return 0;
}
