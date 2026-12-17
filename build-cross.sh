#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
task_cxx="${CXX:-x86_64-w64-mingw32-g++}"
task_windres="${WINDRES:-x86_64-w64-mingw32-windres}"
"$task_windres" resources.rc -O coff -o resources.o
"$task_cxx" -std=c++17 -O2 -Wall -Wextra -Wno-misleading-indentation -Werror -municode -mwindows -s -static -static-libgcc -static-libstdc++ main.cpp resources.o -o ../BakstonClicker.exe -lgdiplus -lcomctl32 -lcomdlg32 -lshell32 -lshlwapi -lole32 -ladvapi32 -lgdi32 -luser32
rm -f resources.o
