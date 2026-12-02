#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_tray.h>
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>
#if !defined(_WIN32)
#include <csignal>
#endif
#include "layout_engine.hpp"
#include "native_hotkeys.hpp"

namespace fs = std::filesystem;

#if !defined(_WIN32)
static volatile sig_atomic_t g_sig_convert = 0;
static volatile sig_atomic_t g_sig_toggle = 0;
static void on_sigusr1(int) { g_sig_convert = 1; }
static void on_sigusr2(int) { g_sig_toggle = 1; }
#endif

enum TrayAction : Sint32 {
    TRAY_ACTION_OPEN_SETTINGS = 1,
    TRAY_ACTION_CONVERT_CLIPBOARD = 2,
    TRAY_ACTION_TOGGLE_ACTIVE = 3,
    TRAY_ACTION_CHECK_UPDATES = 4,
    TRAY_ACTION_QUIT = 5
};

struct AppState {
    bool running = true;
    bool active = true;
    bool dark_theme = true;
    bool window_open = false;
    bool has_tray = false;
    bool clipboard_restore = true;
    int clipboard_delay_ms = 35;

    int layout_idx = 0;
    std::string base_dir = "./";
    std::string convert_hotkey = "Alt+Shift+R";
    std::string toggle_hotkey = "Ctrl+Alt+P";
    std::string cycle_hotkey = "Alt+Shift+L";
    std::vector<std::string> layout_pairs = {"en-ru", "en-uk", "en-be", "en-de", "en-fr"};
    std::vector<OwlRule> rules;
    LayoutMap active_map;

    std::array<char, 4096> input_buf{};
    std::array<char, 4096> output_buf{};
    std::string status_msg = "Ready";

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Tray* tray = nullptr;
    SDL_TrayEntry* toggle_entry = nullptr;
    Uint32 custom_event_type = 0;
};

static std::string resolve_resource_dir() {
    const char* sdl_base = SDL_GetBasePath();
    if (sdl_base) {
        fs::path base(sdl_base);
        if (fs::exists(base / "layouts")) {
            return base.string();
        }
    }
    if (fs::exists("layouts")) {
        return "./";
    }
    return sdl_base ? std::string(sdl_base) : "./";
}

static std::vector<std::string> discover_layout_pairs(const std::string& base_dir) {
    std::vector<std::string> found;
    fs::path dir = fs::path(base_dir) / "layouts";
    std::error_code ec;
    if (fs::exists(dir, ec) && fs::is_directory(dir, ec)) {
        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (entry.is_regular_file() && entry.path().extension() == ".map") {
                found.push_back(entry.path().stem().string());
            }
        }
        std::sort(found.begin(), found.end());
    }
    if (found.empty()) {
        found = {"en-ru", "en-uk", "en-be", "en-de", "en-fr"};
    }
    return found;
}

static void reload_active_layout(AppState& state) {
    const std::string& pair = state.layout_pairs[state.layout_idx];
    fs::path map_path = fs::path(state.base_dir) / "layouts" / (pair + ".map");
    state.active_map = load_layout_map(map_path.string());
    state.status_msg = "Loaded " + pair + " (" + std::to_string(state.active_map.forward.size()) + " keys)";
}

static void convert_text_buffer(AppState& state) {
    std::string input(state.input_buf.data());
    std::string result = transform_text(input, state.rules, state.active_map);
    std::snprintf(state.output_buf.data(), state.output_buf.size(), "%s", result.c_str());
}

static void pump_delay_ms(int total_ms) {
    Uint64 start = SDL_GetTicks();
    while (static_cast<int>(SDL_GetTicks() - start) < total_ms) {
        SDL_PumpEvents();
        SDL_Delay(5);
    }
}

static void handle_convert_hotkey(AppState& state) {
    if (!state.active) {
        state.status_msg = "Paused — resume OWL to convert selection";
        return;
    }

    // 1. save current clipboard contents (SDL_GetClipboardText)
    char* prev_raw = SDL_GetClipboardText();
    std::string prev_clip = prev_raw ? std::string(prev_raw) : "";
    if (prev_raw) SDL_free(prev_raw);

    // 2. wait briefly for hotkey modifiers to settle, then simulate Copy
    pump_delay_ms(45);
    owl_simulate_copy();
    pump_delay_ms(80);

    char* sel_raw = SDL_GetClipboardText();
    std::string selected = sel_raw ? std::string(sel_raw) : "";
    if (sel_raw) SDL_free(sel_raw);

    if (selected.empty()) {
        state.status_msg = "No text selected or clipboard empty";
        return;
    }

    // 3. transform text via transform_text(selected, rules, active_map)
    std::string converted = transform_text(selected, state.rules, state.active_map);
    std::snprintf(state.input_buf.data(), state.input_buf.size(), "%s", selected.c_str());
    std::snprintf(state.output_buf.data(), state.output_buf.size(), "%s", converted.c_str());

    // 4. write result (SDL_SetClipboardText) and simulate Paste
    SDL_SetClipboardText(converted.c_str());
    pump_delay_ms(25);
    owl_simulate_paste();

    // 5. restore original clipboard after delay
    if (state.clipboard_restore && !prev_clip.empty()) {
        pump_delay_ms(std::max(90, state.clipboard_delay_ms));
        SDL_SetClipboardText(prev_clip.c_str());
    }
    state.status_msg = "Converted selection via hotkey";
}

static void convert_clipboard_now(AppState& state) {
    if (!state.active) {
        state.status_msg = "Paused — resume OWL to convert clipboard";
        return;
    }
    char* clip = SDL_GetClipboardText();
    if (!clip || clip[0] == '\0') {
        if (clip) SDL_free(clip);
        state.status_msg = "Clipboard is empty";
        return;
    }
    std::string src(clip);
    SDL_free(clip);

    std::string converted = transform_text(src, state.rules, state.active_map);
    SDL_SetClipboardText(converted.c_str());
    std::snprintf(state.input_buf.data(), state.input_buf.size(), "%s", src.c_str());
    std::snprintf(state.output_buf.data(), state.output_buf.size(), "%s", converted.c_str());
    state.status_msg = "Clipboard converted and updated";
}

static SDL_Surface* create_tray_icon_surface() {
    SDL_Surface* surf = SDL_CreateSurface(32, 32, SDL_PIXELFORMAT_RGBA32);
    if (!surf) return nullptr;
    SDL_FillSurfaceRect(surf, nullptr, SDL_MapSurfaceRGBA(surf, 37, 99, 235, 255));
    SDL_Rect inner{4, 6, 24, 20};
    SDL_FillSurfaceRect(surf, &inner, SDL_MapSurfaceRGBA(surf, 255, 255, 255, 255));
    SDL_Rect eye_l{8, 11, 5, 5};
    SDL_Rect eye_r{19, 11, 5, 5};
    SDL_Rect beak{14, 17, 4, 4};
    SDL_FillSurfaceRect(surf, &eye_l, SDL_MapSurfaceRGBA(surf, 15, 23, 42, 255));
    SDL_FillSurfaceRect(surf, &eye_r, SDL_MapSurfaceRGBA(surf, 15, 23, 42, 255));
    SDL_FillSurfaceRect(surf, &beak, SDL_MapSurfaceRGBA(surf, 245, 158, 11, 255));
    return surf;
}

static void load_cyrillic_capable_font(ImGuiIO& io) {
    const std::vector<const char*> candidates = {
        "/usr/share/fonts/noto/NotoSans-Regular.ttf",
        "/usr/share/fonts/TTF/DejaVuSans.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
        "/usr/share/fonts/liberation/LiberationSans-Regular.ttf",
        "/usr/local/share/fonts/dejavu/DejaVuSans.ttf",
        "/System/Library/Fonts/Supplemental/Arial.ttf",
        "/Library/Fonts/Arial.ttf",
        "C:/Windows/Fonts/segoeui.ttf",
        "C:/Windows/Fonts/arial.ttf"
    };
    for (const char* path : candidates) {
        if (fs::exists(path)) {
            if (io.Fonts->AddFontFromFileTTF(path, 16.0f, nullptr, io.Fonts->GetGlyphRangesCyrillic())) {
                return;
            }
        }
    }
    io.Fonts->AddFontDefault();
}

static void apply_imgui_theme(bool dark) {
    if (dark) ImGui::StyleColorsDark();
    else ImGui::StyleColorsLight();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.FrameRounding = 6.0f;
    style.GrabRounding = 6.0f;
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.ItemSpacing = ImVec2(10.0f, 8.0f);
}

static void close_settings_window(AppState& state) {
    if (!state.window_open) return;
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    if (state.renderer) {
        SDL_DestroyRenderer(state.renderer);
        state.renderer = nullptr;
    }
    if (state.window) {
        SDL_DestroyWindow(state.window);
        state.window = nullptr;
    }
    state.window_open = false;
}

static void open_settings_window(AppState& state) {
    if (state.window_open && state.window) {
        SDL_RaiseWindow(state.window);
        return;
    }
    state.window = SDL_CreateWindow(
        "oops! wrong layout — Settings",
        780, 520,
        SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );
    if (!state.window) return;

    state.renderer = SDL_CreateRenderer(state.window, nullptr);
    if (!state.renderer) {
        SDL_DestroyWindow(state.window);
        state.window = nullptr;
        return;
    }
    SDL_SetRenderVSync(state.renderer, 1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    load_cyrillic_capable_font(io);
    apply_imgui_theme(state.dark_theme);

    ImGui_ImplSDL3_InitForSDLRenderer(state.window, state.renderer);
    ImGui_ImplSDLRenderer3_Init(state.renderer);
    state.window_open = true;
}

static void push_tray_action(void* userdata, SDL_TrayEntry*, TrayAction action) {
    auto* state = static_cast<AppState*>(userdata);
    SDL_Event ev{};
    ev.type = state->custom_event_type;
    ev.user.code = action;
    SDL_PushEvent(&ev);
}

static void on_tray_open(void* u, SDL_TrayEntry* e) { push_tray_action(u, e, TRAY_ACTION_OPEN_SETTINGS); }
static void on_tray_clip(void* u, SDL_TrayEntry* e) { push_tray_action(u, e, TRAY_ACTION_CONVERT_CLIPBOARD); }
static void on_tray_toggle(void* u, SDL_TrayEntry* e) { push_tray_action(u, e, TRAY_ACTION_TOGGLE_ACTIVE); }
static void on_tray_updates(void* u, SDL_TrayEntry* e) { push_tray_action(u, e, TRAY_ACTION_CHECK_UPDATES); }
static void on_tray_quit(void* u, SDL_TrayEntry* e) { push_tray_action(u, e, TRAY_ACTION_QUIT); }

static void render_ui_frame(AppState& state) {
    ImGui_ImplSDLRenderer3_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::Begin("##owl_root", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);

    ImGui::Text("oops! wrong layout (owl)");
    ImGui::SameLine();
    ImGui::TextDisabled("| %s | Rules: %zu", state.active ? "Active" : "Paused", state.rules.size());

    if (ImGui::Button(state.active ? "Pause OWL" : "Resume OWL")) {
        state.active = !state.active;
        if (state.toggle_entry) {
            SDL_SetTrayEntryLabel(state.toggle_entry, state.active ? "Pause OWL" : "Resume OWL");
        }
    }
    ImGui::SameLine();
    if (ImGui::Button(state.dark_theme ? "Light Theme" : "Dark Theme")) {
        state.dark_theme = !state.dark_theme;
        apply_imgui_theme(state.dark_theme);
    }
    bool hide_requested = false;
    if (state.has_tray) {
        ImGui::SameLine();
        if (ImGui::Button("Hide to Tray")) {
            hide_requested = true;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Quit")) {
        state.running = false;
    }

    ImGui::Separator();

    // language pair selector
    if (ImGui::BeginCombo("Layout Pair", state.layout_pairs[state.layout_idx].c_str())) {
        for (int i = 0; i < static_cast<int>(state.layout_pairs.size()); ++i) {
            bool selected = (state.layout_idx == i);
            if (ImGui::Selectable(state.layout_pairs[i].c_str(), selected)) {
                state.layout_idx = i;
                reload_active_layout(state);
                convert_text_buffer(state);
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    ImGui::Separator();
    ImGui::Text("Input text:");
    if (ImGui::InputTextMultiline("##input", state.input_buf.data(), state.input_buf.size(),
        ImVec2(-FLT_MIN, 110.0f))) {
        convert_text_buffer(state);
        }

        if (ImGui::Button("Convert Text")) {
            convert_text_buffer(state);
        }
        ImGui::SameLine();
    if (ImGui::Button("Convert Clipboard")) {
        convert_clipboard_now(state);
    }
    ImGui::SameLine();
    if (ImGui::Button("Copy Result")) {
        SDL_SetClipboardText(state.output_buf.data());
        state.status_msg = "Result copied to clipboard";
    }

    ImGui::Text("Converted result:");
    ImGui::InputTextMultiline("##output", state.output_buf.data(), state.output_buf.size(),
                              ImVec2(-FLT_MIN, 110.0f), ImGuiInputTextFlags_ReadOnly);

    ImGui::Separator();
    ImGui::TextDisabled("Hotkeys: convert=%s | toggle=%s | cycle=%s",
                        state.convert_hotkey.c_str(),
                        state.toggle_hotkey.c_str(),
                        state.cycle_hotkey.c_str());
    ImGui::TextDisabled("Backend: %s", owl_hotkeys_backend_name());
    ImGui::TextDisabled("Status: %s", state.status_msg.c_str());

    ImGui::End();
    ImGui::Render();

    if (state.dark_theme) SDL_SetRenderDrawColor(state.renderer, 18, 20, 26, 255);
    else SDL_SetRenderDrawColor(state.renderer, 245, 247, 250, 255);
    SDL_RenderClear(state.renderer);
    ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), state.renderer);
    SDL_RenderPresent(state.renderer);

    if (hide_requested) {
        close_settings_window(state);
    }
}

int main(int argc, char** argv) {
    SDL_SetAppMetadata("Oops Wrong Layout", "1.0.0", "com.oopswronglayout.owl");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        return 1;
    }

    #if !defined(_WIN32)
    std::signal(SIGUSR1, on_sigusr1);
    std::signal(SIGUSR2, on_sigusr2);
    #endif

    AppState state;
    state.custom_event_type = SDL_RegisterEvents(1);
    state.base_dir = resolve_resource_dir();
    state.layout_pairs = discover_layout_pairs(state.base_dir);
    std::string ini_path = (fs::path(state.base_dir) / "owl.ini").string();
    state.rules = load_rules_from_ini(ini_path);

    OwlIniConfig defaults;
    defaults.active = state.active;
    defaults.dark_theme = state.dark_theme;
    defaults.active_layout_pair = "en-ru";
    defaults.clipboard_restore = state.clipboard_restore;
    defaults.clipboard_delay_ms = state.clipboard_delay_ms;
    defaults.convert_hotkey = state.convert_hotkey;
    defaults.toggle_hotkey = state.toggle_hotkey;
    defaults.cycle_hotkey = state.cycle_hotkey;

    OwlIniConfig cfg = load_owl_ini_config(ini_path, defaults);
    state.active = cfg.active;
    state.dark_theme = cfg.dark_theme;
    state.clipboard_restore = cfg.clipboard_restore;
    state.clipboard_delay_ms = cfg.clipboard_delay_ms;
    state.convert_hotkey = cfg.convert_hotkey;
    state.toggle_hotkey = cfg.toggle_hotkey;
    state.cycle_hotkey = cfg.cycle_hotkey;

    auto it = std::find(state.layout_pairs.begin(), state.layout_pairs.end(), cfg.active_layout_pair);
    if (it != state.layout_pairs.end()) {
        state.layout_idx = static_cast<int>(std::distance(state.layout_pairs.begin(), it));
    }
    reload_active_layout(state);

    // register global OS hotkeys (Win32 RegisterHotKey / macOS Carbon / Linux X11 XGrabKey)
    owl_hotkeys_init(state.convert_hotkey, state.toggle_hotkey, state.cycle_hotkey);

    SDL_Surface* tray_icon = create_tray_icon_surface();
    state.tray = SDL_CreateTray(tray_icon, "oops! wrong layout");
    if (tray_icon) SDL_DestroySurface(tray_icon);
    state.has_tray = (state.tray != nullptr);

    if (state.tray) {
        SDL_TrayMenu* menu = SDL_CreateTrayMenu(state.tray);
        if (menu) {
            SDL_TrayEntry* open_entry = SDL_InsertTrayEntryAt(menu, -1, "Open Settings", SDL_TRAYENTRY_BUTTON);
            SDL_TrayEntry* clip_entry = SDL_InsertTrayEntryAt(menu, -1, "Convert Clipboard", SDL_TRAYENTRY_BUTTON);
            state.toggle_entry = SDL_InsertTrayEntryAt(
                menu, -1, state.active ? "Pause / Resume" : "Resume OWL", SDL_TRAYENTRY_BUTTON);
            SDL_TrayEntry* updates_entry = SDL_InsertTrayEntryAt(menu, -1, "Check GitHub Updates", SDL_TRAYENTRY_BUTTON);
            SDL_InsertTrayEntryAt(menu, -1, nullptr, 0);
            SDL_TrayEntry* quit_entry = SDL_InsertTrayEntryAt(menu, -1, "Quit", SDL_TRAYENTRY_BUTTON);

            if (open_entry) SDL_SetTrayEntryCallback(open_entry, on_tray_open, &state);
            if (clip_entry) SDL_SetTrayEntryCallback(clip_entry, on_tray_clip, &state);
            if (state.toggle_entry) SDL_SetTrayEntryCallback(state.toggle_entry, on_tray_toggle, &state);
            if (updates_entry) SDL_SetTrayEntryCallback(updates_entry, on_tray_updates, &state);
            if (quit_entry) SDL_SetTrayEntryCallback(quit_entry, on_tray_quit, &state);
        }
    }

    // auto-update check via https://api.github.com/repos/justsom3bodyy/oops-wrong-layout/releases/latest
    bool start_in_tray = (argc > 1 && std::string(argv[1]) == "--tray") && state.has_tray;
    if (!start_in_tray) {
        open_settings_window(state);
    }

    while (state.running) {
        SDL_Event ev;
        if (SDL_WaitEventTimeout(&ev, state.window_open ? 16 : 35)) {
            do {
                if (state.window_open) {
                    ImGui_ImplSDL3_ProcessEvent(&ev);
                }
                if (ev.type == SDL_EVENT_QUIT) {
                    state.running = false;
                } else if (ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED &&
                    state.window &&
                    ev.window.windowID == SDL_GetWindowID(state.window)) {
                    if (state.has_tray) {
                        close_settings_window(state);
                    } else {
                        state.running = false;
                    }
                    } else if (ev.type == state.custom_event_type) {
                        switch (ev.user.code) {
                            case TRAY_ACTION_OPEN_SETTINGS:
                                open_settings_window(state);
                                break;
                            case TRAY_ACTION_CONVERT_CLIPBOARD:
                                convert_clipboard_now(state);
                                break;
                            case TRAY_ACTION_TOGGLE_ACTIVE:
                                state.active = !state.active;
                                if (state.toggle_entry) {
                                    SDL_SetTrayEntryLabel(
                                        state.toggle_entry, state.active ? "Pause / Resume" : "Resume OWL");
                                }
                                break;
                            case TRAY_ACTION_CHECK_UPDATES:
                                SDL_OpenURL("https://github.com/justsom3bodyy/oops-wrong-layout/releases");
                                break;
                            case TRAY_ACTION_QUIT:
                                state.running = false;
                                break;
                            default:
                                break;
                        }
                    }
            } while (SDL_PollEvent(&ev));
        }

        OwlHotkeyAction hk_action = owl_hotkeys_poll();
        #if !defined(_WIN32)
        if (g_sig_convert) {
            g_sig_convert = 0;
            hk_action = OwlHotkeyAction::CONVERT;
        }
        if (g_sig_toggle) {
            g_sig_toggle = 0;
            hk_action = OwlHotkeyAction::TOGGLE;
        }
        #endif
        if (hk_action == OwlHotkeyAction::CONVERT) {
            handle_convert_hotkey(state);
        } else if (hk_action == OwlHotkeyAction::TOGGLE) {
            state.active = !state.active;
            state.status_msg = state.active ? "OWL active" : "OWL paused";
            if (state.toggle_entry) {
                SDL_SetTrayEntryLabel(state.toggle_entry, state.active ? "Pause / Resume" : "Resume OWL");
            }
        } else if (hk_action == OwlHotkeyAction::CYCLE_LAYOUT && !state.layout_pairs.empty()) {
            state.layout_idx = (state.layout_idx + 1) % static_cast<int>(state.layout_pairs.size());
            reload_active_layout(state);
        }

        if (state.window_open && state.running) {
            render_ui_frame(state);
        }
    }

    owl_hotkeys_shutdown();
    close_settings_window(state);
    if (state.tray) SDL_DestroyTray(state.tray);
    SDL_Quit();
    return 0;
}
