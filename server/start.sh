#!/bin/bash
set -e

CMAKE="/c/msys64/ucrt64/bin/cmake"
CXX="/c/msys64/ucrt64/bin/g++.exe"
MAKE="/c/msys64/ucrt64/bin/mingw32-make.exe"

command -v "$CMAKE" >/dev/null || { echo "[build] cmake not found at $CMAKE"; exit 1; }
command -v "$CXX" >/dev/null || { echo "[build] g++ not found at $CXX"; exit 1; }
command -v "$MAKE" >/dev/null || { echo "[build] mingw32-make not found"; exit 1; }

mkdir -p include/nlohmann

if [ ! -f include/httplib.h ]; then
  curl -sL --fail https://raw.githubusercontent.com/yhirose/cpp-httplib/master/httplib.h -o include/httplib.h
fi

if [ ! -f include/nlohmann/json.hpp ]; then
  curl -sL --fail https://raw.githubusercontent.com/nlohmann/json/develop/single_include/nlohmann/json.hpp -o include/nlohmann/json.hpp
fi

"$CMAKE" -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER="$CXX" -DCMAKE_MAKE_PROGRAM="$MAKE" -Wno-dev
"$CMAKE" --build build --parallel

BINARY="build/kgp_nav.exe"
[ -f "$BINARY" ] || { echo "[build] Binary not found: $BINARY"; exit 1; }

PORT=${1:-8080}
"$BINARY" "$PORT"
