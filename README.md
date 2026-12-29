# Sasy-Browser

<p align="center"><img src="data/screenshot.png" alt="Sasy-Browser Screenshot" width="850"></p>

An ultra-lightweight, privacy-first **Dual-Engine** desktop web browser for Linux written in **C++17** (`GTK3`, `WebKit2GTK 4.1`, `libsoup-3.0`, `SQLite3`, `OpenSSL`).

## Dual-Engine Comparison (Web vs Mini)

Sasy-Browser lets you switch engines instantly on the same tab to balance functionality and extreme RAM efficiency:

| Full WebKit Engine (Web) | MiniEngine (Mini / Reader) |
| :---: | :---: ||
| ![Web Engine](data/screenshot1.png) | ![Mini Engine](data/screenshot2.png) |
| *Full JS, heavy apps, media (~250–350 MB PSS)* | *Pure text, images, forms, zero JS (~40–75 MB PSS)* |

## Architecture & Vision

- **Conception & Direction:** Conceived, architected, and system-directed by `Sasy-Dev`. The dual-engine design, aggressive memory-lifecycle management, and feature specifications were guided through iterative AI-assisted systems engineering.
- **MiniEngine (Reader Engine):** Pure C++ HTML parser & GTK3 renderer with zero JavaScript, async resized inline images (`GdkPixbufLoader`), basic inline CSS, `GtkGrid` tables, interactive `GET`/`POST` forms, right-click search, and SPA detection (~25–60 MB real PSS RAM).
- **WebKit2GTK 4.1 (Full Engine):** Starts lazily *only* when modern web applications require it. When the last WebKit tab is closed or put to sleep, `Sasy-Browser` completely destroys the `WebKitWebContext`, terminates helper processes (`WebKitWebProcess` / `WebKitNetworkProcess`), and releases memory back to the operating system via `malloc_trim`.
- **Auto-Engine per Domain:** Automatically routes reading sites (Wikipedia, documentation, news) to `MiniEngine` and heavy web apps (YouTube, social networks) to `WebKit`, remembering user preferences per domain.

## Key Features

- **Low-RAM Systems Engineering:** Multi-process `PSS` monitor (`/proc/<pid>/smaps_rollup`), automatic **Tab Sleeping** (`[Zzz]`), viewport culling & off-screen image unloading with overscan buffer, `No-JIT` mode (`JSC_useJIT=false`), and external hardware-accelerated **`mpv`** video playback (`Ctrl+M`).
- **SQLite3 Persistence (WAL):** Bookmarks (searchable), History (searchable), Search Index, Download queue, Site Zoom, Site Permissions, and Local AI cache stored in `~/.config/sasy-browser/sasybrowser.db`.
- **Encrypted Password Manager (`sasy://passwords`):** **AES-256-GCM + PBKDF2-HMAC-SHA256** (`OpenSSL libcrypto`) with automatic login autofill (disabled in Incognito).
- **Download Manager (`sasy://downloads`):** 32 KB chunked streaming async downloads with **Pause / Resume (`HTTP Range`)**, desktop notifications (`notify-send`), `Open Folder`, and `Delete File`.
- **Local AI Assistant (`sasy://ai`):** Compatible with local OpenAI-compatible endpoints (**Ollama** / **`llama-server`** running e.g. `qwen2.5:1.5b`) with SQLite answer caching and optional current-page context.
- **Desktop Chrome-Style UI:** Tab strip with drag-and-drop reordering, middle-click close, audio indicators (`🔊`/`🔇`) + Mute, `Move to New Window`, global `Ctrl+F` Find bar, Incognito (`Ctrl+Shift+N`), per-domain cookies (`sasy://cookies`), Userscripts/UserStyles (`sasy://extensions`), and `.tar.gz` Backup/Restore (`sasy://backup`).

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
(Optional runtime tools: mpv for video playback, libnotify / notify-send for desktop notifications, ollama for Local AI.)
Build, Test & Install
# Quick build
./build.sh && ./run.sh

# CMake build + system install
cmake -B build -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j
sudo cmake --install build

# Build .deb and .tar.gz packages
cd build && cpack -G "DEB;TGZ"

# Run unit tests
clang++ -std=c++17 -Isrc src/utils.cpp src/config.cpp src/db.cpp src/passwords.cpp tests/test_suite.cpp -o run_tests $(pkg-config --cflags --libs glib-2.0 sqlite3 libcrypto) && ./run_tests
Shortcuts & Internal Pages
Ctrl+L Omnibox | Ctrl+T New Tab | Ctrl+Shift+N Incognito | Ctrl+W Close | Ctrl+F Find | Ctrl+D Bookmark | Ctrl+M Play in mpv | Ctrl++/-/0 Zoom
sasy://home, sasy://search, sasy://bookmarks, sasy://history, sasy://downloads, sasy://passwords, sasy://cookies, sasy://ai, sasy://extensions, sasy://permissions, sasy://backup, sasy://settings
License
Copyright (c) 2026 Sasy-Dev. All Rights Reserved.
Free to download, compile, and use for personal or internal browsing. Modification, redistribution, derivative works, and commercial sale are strictly reserved exclusively to the author (Sasy-Dev). See LICENSE.

> **Search Tag Note:** `form=SASYBR1` in `src/config.cpp` is only a custom client identifier/placeholder, not an active paid partner or revenue-share code.
