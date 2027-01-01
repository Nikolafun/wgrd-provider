#!/bin/sh
# Needs Python 3. The compiler version is pinned, so the same source gives the same file.
set -e
cd "$(dirname "$0")"
python3 -m pip install --quiet ziglang==0.17.1 ${PIP_ARGS:-}
mkdir -p out
python3 -m ziglang c++ -target x86-windows-gnu -shared -O2 -s -std=c++20 -Wall -o out/wgrd_provider.dll src/main.cpp src/loadouts.cpp src/airfield.cpp src/showroom.cpp src/schema.cpp src/cargo.cpp src/command.cpp src/specs.cpp src/menu.cpp src/weather.cpp src/afar.cpp src/card.cpp src/check.cpp src/sounds.cpp src/profile.cpp -luser32 -lgdi32
python3 -c "import hashlib;print(hashlib.sha256(open('out/wgrd_provider.dll','rb').read()).hexdigest())"
