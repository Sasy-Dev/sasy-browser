# Sasy-Browser

<p align="center"><img src="data/screenshot.png" alt="Sasy-Browser Screenshot" width="850"></p>

An ultra-lightweight, privacy-first desktop web browser for Linux written in **C++17** (`GTK3`, `WebKit2GTK 4.1`, `libsoup-3.0`, `SQLite3`, `OpenSSL`).

[![Watch the Sasy-Browser Trailer](https://img.youtube.com/vi/5LeCJuuTxk0/0.jpg)](https://www.youtube.com/watch?v=5LeCJuuTxk0)

## Key Features (v1.4.0)

- **Low-RAM Systems Engineering:** Live multi-process **Real PSS** monitor (`/proc/<pid>/smaps_rollup`), **Silent Tab Sleeping** (frees background `WebKitWebProcess` RAM automatically), optional **Low-RAM No-JIT** (`JSC_useJIT=0`), **Mini Mode** (No-JS, blocks scripts/fonts/media), **Block Images**, and **Clear Cache**.
- **Instant Element Zapper (`Ctrl+E`):** Click any cookie banner, popup, or clutter on a webpage to hide it permanently per domain in SQLite (works even in Mini Mode), with interactive checkboxes to restore elements anytime.
- **Privacy Controls:** **In-Place Incognito** (`INC` / `INC:ON` on the current tab without opening extra windows), **Zero Persistent Cookies**, third-party cookie blocking, native compiled **Adblock** + per-domain whitelist, and **AES-256-GCM + PBKDF2** encrypted password storage.
- **Clean Chrome-Style UI:** Floating Settings overlay (`⋮` / `Ctrl+,`), **Reader View**, **Command Palette** (`Ctrl+P`), global Find (`Ctrl+F`), per-site zoom, and `720p` viewport capping.
- **Unified Info Hub (`info://sasy.browser/`):**
  - `info://sasy.browser/` — Browser information
  - `info://sasy.browser/helps` — Settings guide & shortcuts
  - `info://sasy.browser/zapper.settings` — Zapped sites & elements manager
  - `info://sasy.browser/adblock.settings` — Adblock toggle & domain whitelist

## Dependencies

**Ubuntu / Debian:**
```bash
sudo apt install build-essential clang cmake pkg-config dpkg-dev \
  libgtk-3-dev libwebkit2gtk-4.1-dev libsoup-3.0-dev libsqlite3-dev libssl-dev
Arch Linux:
sudo pacman -S base-devel clang cmake pkgconf gtk3 webkit2gtk-4.1 libsoup3 sqlite openssl
Fedora:
sudo dnf install gcc-c++ clang cmake pkgconf-pkg-config \
  gtk3-devel webkit2gtk4.1-devel libsoup3-devel sqlite-devel openssl-devel
Build & Test
# Quick build & run
./build.sh && ./run.sh

# CMake build + system install
cmake -B build -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
sudo cmake --install build

# Run unit tests
clang++ -std=c++17 -Isrc src/utils.cpp src/json.cpp src/config.cpp src/db.cpp src/passwords.cpp src/blocker.cpp src/session.cpp tests/test_suite.cpp -o run_tests $(pkg-config --cflags --libs glib-2.0 sqlite3 libcrypto webkit2gtk-4.1 libsoup-3.0) && ./run_tests
Search Tag Note: form=SASYBR1 in src/config.cpp is only a custom client identifier/placeholder, not an active paid partner or revenue-share code.
License
Licensed under the GNU General Public License v3.0 or later (GPL-3.0-or-later). See LICENSE for full terms.
