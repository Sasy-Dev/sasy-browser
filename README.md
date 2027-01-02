# Sasy-Browser (v1.5.1)

<p align="center"><img src="system/data/screenshot.png" alt="Sasy-Browser Screenshot" width="850"></p>

An ultra-lightweight, privacy-first desktop web browser for Linux (and Termux/X11) written in **C++17** (`GTK3`, `WebKit2GTK 4.1`, `libsoup-3.0`, `SQLite3`, `OpenSSL`). Happy 2027!

[![Watch the Sasy-Browser Trailer](https://img.youtube.com/vi/5LeCJuuTxk0/0.jpg)](https://www.youtube.com/watch?v=5LeCJuuTxk0)

## Directory Layout

- `system/` — Source code, `CMakeLists.txt`, `build.sh`, `data/`, `packaging/`, `tests/`, `tools/`, `LICENSE`, and `README.md`.
- `user/` — Local user data (git-ignored; never pushed to GitHub): `download/`, `favorites.txt`, `zapped.txt`.  
  *(When installed system-wide or via Flatpak, falls back to `~/.config/sasy-browser/user/`, while Flatpak downloads go directly to `~/Downloads`.)*

## Key Features (v1.5.1)

- **Global Silent Launcher:** `build.sh` installs `sasy-browser` into `$BIN` (`$PREFIX/bin` on Termux, or `/usr/local/bin` / `/bin` / `~/.local/bin` on Linux). Running `sasy-browser` detaches silently and returns to your prompt immediately.
- **Low-RAM Engineering:** Live multi-process **Real PSS** monitor (`/proc/<pid>/smaps_rollup`), **Silent Tab Sleeping**, optional **Low-RAM No-JIT** (`JSC_useJIT=0`), **Mini Mode** (No-JS, blocks scripts/fonts/media), **Block Images**, **720p viewport cap**, and **Clear Cache**.
- **Element Zapper v2.0:** `Ctrl+E`, Settings button, or right-click → **Zap Element** to hide clutter permanently per domain (works even in Mini Mode via native CSS), with a 4.5s **Undo** toast and per-domain **Clear All Zaps** on `info://sasy.browser/zapper.settings`.
- **Native GTK3 Popovers:** Click **`☆`** to manage and open **Favorites** (`user/favorites.txt`), or **`↓`** for the live-updating **Downloads** manager (`user/download/`, Pause/Resume HTTP Range, direct URL input, Open Folder).
- **Privacy & Adblock:** **In-Place Incognito** (`INC` / `INC:ON` on the current tab), **Zero Persistent Cookies**, native compiled **Adblock** with right-click per-site **Pause/Resume Adblock**.
- **Optional Update Checker:** Non-blocking async check against `version.json` on GitHub (silent when offline; toggleable anytime in **Settings → Check for Updates**).
- **Unified Info Hub (`info://sasy.browser/`):** `/` (Browser Info), `/helps` (Settings & Shortcuts), `/zapper.settings` (Zapped Elements), `/adblock.settings` (Adblock & Whitelist).

## Dependencies

- **Ubuntu / Debian:** `sudo apt install build-essential clang cmake pkg-config dpkg-dev libgtk-3-dev libwebkit2gtk-4.1-dev libsoup-3.0-dev libsqlite3-dev libssl-dev`
- **Arch Linux:** `sudo pacman -S base-devel clang cmake pkgconf gtk3 webkit2gtk-4.1 libsoup3 sqlite openssl`
- **Fedora:** `sudo dnf install gcc-c++ clang cmake pkgconf-pkg-config gtk3-devel webkit2gtk4.1-devel libsoup3-devel sqlite-devel openssl-devel`

## Build, Flatpak & Test

```bash
cd system

# Build & install global silent command
./build.sh
sasy-browser

# CMake build + system install
cmake -B build -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
sudo cmake --install build

# Run unit tests
clang++ -std=c++17 -Isrc src/utils.cpp src/json.cpp src/config.cpp src/db.cpp src/passwords.cpp src/blocker.cpp src/session.cpp tests/test_suite.cpp -o run_tests $(pkg-config --cflags --libs glib-2.0 sqlite3 libcrypto webkit2gtk-4.1 libsoup-3.0) && ./run_tests
Flatpak manifest lives in system/packaging/flatpak/io.github.sasydev.SasyBrowser.yml (points path: ../.. to system/, skipping user/).
Search Tag Note: form=SASYBR1 in src/config.cpp is only a custom client identifier/placeholder, not an active paid partner or revenue-share code.
License
Licensed under the GNU General Public License v3.0 or later (GPL-3.0-or-later). See LICENSE.
