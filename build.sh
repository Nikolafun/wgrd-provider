#!/bin/sh
# Needs Python 3. The compiler version is pinned, so the same source gives the same file.
set -e
cd "$(dirname "$0")"
python3 -m pip install --quiet ziglang==0.17.1 ${PIP_ARGS:-}
mkdir -p out
python3 -m ziglang c++ -target x86-windows-gnu -shared -O2 -s -std=c++20 -Wall -o out/wgrd_provider.dll src/main.cpp src/loadouts.cpp src/airfield.cpp src/showroom.cpp src/schema.cpp src/cargo.cpp src/command.cpp src/specs.cpp src/menu.cpp src/weather.cpp src/afar.cpp src/card.cpp src/check.cpp src/sounds.cpp src/profile.cpp -luser32 -lgdi32
# The Epic game is another build of the program: the same source with its places (tools/epic).
python3 tools/epic/translate.py out/src_epic
python3 -m ziglang c++ -target x86-windows-gnu -shared -O2 -s -std=c++20 -Wall -o out/wgrd_provider_epic.dll out/src_epic/main.cpp out/src_epic/loadouts.cpp out/src_epic/airfield.cpp out/src_epic/showroom.cpp out/src_epic/schema.cpp out/src_epic/cargo.cpp out/src_epic/command.cpp out/src_epic/specs.cpp out/src_epic/menu.cpp out/src_epic/weather.cpp out/src_epic/afar.cpp out/src_epic/card.cpp out/src_epic/check.cpp out/src_epic/sounds.cpp out/src_epic/profile.cpp -luser32 -lgdi32
python3 -c "import hashlib;print(hashlib.sha256(open('out/wgrd_provider.dll','rb').read()).hexdigest())"
python3 -c "import hashlib;print('Epic', hashlib.sha256(open('out/wgrd_provider_epic.dll','rb').read()).hexdigest())"
