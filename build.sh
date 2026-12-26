#!/usr/bin/env bash
set -e

CXX="${CXX:-clang++}"
"$CXX" -std=c++17 -O2 -Wall -Wextra -Isrc src/*.cpp -o sasy-browser \
    $(pkg-config --cflags --libs gtk+-3.0 webkit2gtk-4.1 libsoup-3.0 sqlite3 libcrypto)

echo "Build complete: ./sasy-browser"
