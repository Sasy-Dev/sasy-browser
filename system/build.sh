#!/usr/bin/env bash
set -e

CXX="${CXX:-clang++}"

if [ -n "${BIN:-}" ]; then
    BIN_DIR="$BIN"
elif [ -n "${PREFIX:-}" ] && [ -w "$PREFIX/bin" ]; then
    BIN_DIR="$PREFIX/bin"
elif [ -w /usr/local/bin ]; then
    BIN_DIR="/usr/local/bin"
elif [ -w /bin ]; then
    BIN_DIR="/bin"
else
    BIN_DIR="$HOME/.local/bin"
fi

mkdir -p "$BIN_DIR"
TMP_BIN="$BIN_DIR/.sasy-browser-bin.tmp"

"$CXX" -std=c++17 -O2 -Wall -Wextra -Isrc src/*.cpp -o "$TMP_BIN" \
    $(pkg-config --cflags --libs gtk+-3.0 webkit2gtk-4.1 libsoup-3.0 sqlite3 libcrypto)
mv -f "$TMP_BIN" "$BIN_DIR/sasy-browser-bin"
chmod +x "$BIN_DIR/sasy-browser-bin"

cat << WRAP > "$BIN_DIR/sasy-browser"
#!/usr/bin/env bash
if [ -z "\${DISPLAY:-}" ] && [ -z "\${WAYLAND_DISPLAY:-}" ]; then
    export DISPLAY=:1
fi
if [ -n "\${TERMUX_VERSION:-}" ]; then
    export WEBKIT_DISABLE_COMPOSITING_MODE="\${WEBKIT_DISABLE_COMPOSITING_MODE:-1}"
    export WEBKIT_DISABLE_DMABUF_RENDERER="\${WEBKIT_DISABLE_DMABUF_RENDERER:-1}"
fi
nohup "$BIN_DIR/sasy-browser-bin" "\$@" >/dev/null 2>&1 </dev/null &
WRAP
chmod +x "$BIN_DIR/sasy-browser"

rm -f ./sasy-browser ./run.sh

printf '\n\033[1;34m╔════════════════════════════════════════════════════════╗\033[0m\n'
printf '\033[1;34m║\033[0m  \033[1;32m✔ Sasy-Browser installed successfully!\033[0m                \033[1;34m║\033[0m\n'
printf '\033[1;34m╠════════════════════════════════════════════════════════╣\033[0m\n'
printf '\033[1;34m║\033[0m  \033[1mPath:\033[0m %s/sasy-browser\n' "$BIN_DIR"
printf '\033[1;34m║\033[0m                                                        \033[1;34m║\033[0m\n'
printf '\033[1;34m║\033[0m  \033[1;36mGlobal commands (silent, return to prompt):\033[0m           \033[1;34m║\033[0m\n'
printf '\033[1;34m║\033[0m    \033[1msasy-browser\033[0m                      Launch browser    \033[1;34m║\033[0m\n'
printf '\033[1;34m║\033[0m    \033[1msasy-browser https://example.com\033[0m  Open a URL        \033[1;34m║\033[0m\n'
printf '\033[1;34m║\033[0m    \033[1msasy-browser --incognito\033[0m          Incognito mode    \033[1;34m║\033[0m\n'
printf '\033[1;34m║\033[0m    \033[1msasy-browser info://sasy.browser/\033[0m Guide & Zapper    \033[1;34m║\033[0m\n'
printf '\033[1;34m╚════════════════════════════════════════════════════════╝\033[0m\n\n'
