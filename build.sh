#!/bin/sh
# Testy logiki i zbudowanie SystemRepair.exe (mingw-w64, bez zależności poza systemem).
set -e
cd "$(dirname "$0")"
mkdir -p build
g++ -std=c++17 -Wall -o build/test src/core.cpp src/banners.cpp test/test.cpp && build/test
g++ -std=c++17 -Wall -o build/assistant-test src/assistant.cpp test/assistant_test.cpp && build/assistant-test
g++ -std=c++17 -Wall -Wextra -o build/connect-preview-test src/connect_preview.cpp test/connect_preview_test.cpp && build/connect-preview-test
g++ -std=c++17 -Wall -Wextra -o build/connect-preview-peer src/connect_preview.cpp test/connect_preview_peer.cpp
x86_64-w64-mingw32-windres -I res res/app.rc build/res.o
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Os -s -static -municode -mwindows -finput-charset=utf-8 \
  src/main.cpp src/assistant.cpp src/i18n.cpp src/sys.cpp src/core.cpp src/ad.cpp src/banners.cpp build/res.o -o build/SystemRepair.exe \
  -lcomctl32 -lcomdlg32 -lshell32 -lversion -ladvapi32 -lgdi32 -lole32
