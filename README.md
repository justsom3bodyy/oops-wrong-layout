# oops! wrong layout

> [eq... wait wrong layout again

***Your personal text fixer if you forgot to change your layout again***

tiny native utility written in C++20 + SDL3 + Dear ImGui so you dont have to retype  half a paragraph just becuase you were looking at the keyboard instead of the screen (again) .

no electron, no chromium, no webview eating 400mb of ram just to sit in your tray. when the settings window is closed it uses like ~2mb of ram  and literally 0% CPU becuase it doesnt spy on every keystroke like Max *if ykyk* — it only wakes up when you press your hotkey.

## why SDL3 tho??
*I do it 'cause i like it and i like it 'cause its mine* 

It is the most compatible and lovely thing i know which is friendly with every architecture i know and every OS i know. I didnt even forget abt BSD

## what it actually does

- **fixes broken text & clipboard** — converts text from the tray menu or the Dear ImGui window using your chosen layout map
- **custom rules** in `owl.ini` (like `-->` -> `→`)
- **you pick the languages** — keymaps live separately in `layouts/` (`en-ru.map`, `en-uk.map`, `en-be.map`, `en-de.map`, `en-fr.map`), so you can edit them or drop in your own without recompiling anything
- **system tray + lightweight window** via `SDL_Tray` & Dear ImGui, with light & dark theme (obviously)
- **global hotkeys & background update check** (WIP — currently window, tray & clipboard conversion work out of the box; global OS hotkeys and silent auto-updates are in progress)

## layout files (`layouts/*.map`)

each language pair is just a plain text file:

```ini
# format: source=target
[=х
e=у
q=й
```

want another language? copy any `.map` file, rename it, drop it into `layouts/` and thats basically it.

## building it yourself

you need a C++20 compiler, CMake 3.22+ and `git` (SDL3 and Dear ImGui are fetched automatically if SDL3 isnt already installed).

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

or just grab a prebuilt archive from [Releases](https://github.com/justsom3bodyy/oops-wrong-layout/releases) for Windows, macOS, Linux or BSD (separate builds for each OS, bc cross-platform shouldn't mean one giant messy installer).

---
*js3 made ts lol*
