#!/bin/sh
# Compila app + instalador proprio (sem NSIS/Inno/WiX). MinGW-w64/LLVM-MinGW no PATH.
set -e
cd "$(dirname "$0")"
mkdir -p dist
CXX="${CXX:-x86_64-w64-mingw32-g++}"
WINDRES="${WINDRES:-x86_64-w64-mingw32-windres}"
STRIP="${STRIP:-x86_64-w64-mingw32-strip}"
$WINDRES src/app.rc -O coff -o dist/app.res.o
$CXX -O2 -std=c++17 -finput-charset=UTF-8 -municode -mwindows -static src/main.cpp dist/app.res.o \
  -o dist/VelkynsMouse.exe -lgdiplus -lshell32 -lgdi32 -luser32 -ladvapi32 \
  -lole32 -luuid -lwinhttp -lbcrypt -lpsapi -ldwmapi
$STRIP dist/VelkynsMouse.exe
$WINDRES src/installer.rc -O coff -o dist/installer.res.o
$CXX -O2 -std=c++17 -finput-charset=UTF-8 -municode -mwindows -static src/installer.cpp dist/installer.res.o \
  -o dist/VelkynsMouse-Instalador.exe -lgdiplus -lshell32 -lgdi32 -luser32 -ladvapi32 -lole32 -luuid -ldwmapi
$STRIP dist/VelkynsMouse-Instalador.exe
ls -lh dist/*.exe
