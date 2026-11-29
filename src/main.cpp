#include <SDL3/SDL.h>
#include <SDL3/SDL_tray.h>
#include <atomic>
#include <string>
#include "layout_engine.hpp"

static std::atomic<bool> g_active{true};
static std::atomic<bool> g_window_open{false};
static std::string g_layout_pair = "en-ru";

std::string convert_selected_text(const std::string& input, const std::vector<OwlRule>& rules) {
    for (const auto& r : rules) {
        if (input == r.trigger) return r.replacement;
    }
    return convert_qwerty_to_jcuken(input);
}

void handle_convert_hotkey(const std::vector<OwlRule>& rules) {
    if (!g_active.load()) return;
    // 1. save current clipboard contents (SDL_GetClipboardText)
    // 2. simulate Copy (cctrl+C / cmd+C) for the selected text
    // 3. transform text via convert_selected_text(text, rules)
    // 4. write result (SDL_SetClipboardText) and simulate Paste
    // 5.restore original clipboard after 35 ms
    (void)rules;
}

void open_imgui_sdl3_settings(bool dark_theme) {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return;
    SDL_Window* win = SDL_CreateWindow(
        "Oops Wrong Layout — Settings",
        860, 560,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );
    SDL_Renderer* ren = SDL_CreateRenderer(win, nullptr);
    // ImGui_ImplSDL3 + ImGui_ImplSDLRenderer3 init
    // event-driven SDL_WaitEventTimeout(100) loop for minimal idle CPU usage
    (void)dark_theme;
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    g_window_open = false;
}

int main(int argc, char** argv) {
    SDL_Init(0);
    auto rules = default_owl_rules();

    SDL_Tray* tray = SDL_CreateTray(nullptr, "Oops Wrong Layout");
    SDL_TrayMenu* menu = SDL_CreateTrayMenu(tray);
    SDL_InsertTrayEntryAt(menu, -1, "Open Settings", SDL_TRAYENTRY_BUTTON);
    SDL_InsertTrayEntryAt(menu, -1, "Pause / Resume", SDL_TRAYENTRY_BUTTON);
    SDL_InsertTrayEntryAt(menu, -1, "Check GitHub Updates", SDL_TRAYENTRY_BUTTON);

    // register global OS hotkeys:
    // convert=Alt+Shift+R, toggle=Ctrl+Alt+P, rules=3
    // auto-update check via https://api.github.com/repos/justsom3bodyy/oops-wrong-layout/releases/latest
    if (!(argc > 1 && std::string(argv[1]) == "--tray")) {
        g_window_open = true;
        open_imgui_sdl3_settings(true);
    }

    SDL_DestroyTray(tray);
    SDL_Quit();
    return 0;
}
