@echo off
rem Needs Python 3 from python.org. The compiler version is pinned, so the same source gives the same file.
cd /d "%~dp0"
py -3 -m pip install --quiet ziglang==0.17.1 || exit /b 1
if not exist out mkdir out
py -3 -m ziglang c++ -target x86-windows-gnu -shared -O2 -s -std=c++20 -Wall -o out/wgrd_provider.dll src/main.cpp src/loadouts.cpp src/airfield.cpp src/showroom.cpp src/schema.cpp src/cargo.cpp src/command.cpp src/specs.cpp src/menu.cpp src/weather.cpp src/afar.cpp src/card.cpp src/check.cpp src/sounds.cpp src/profile.cpp -luser32 -lgdi32 || exit /b 1
certutil -hashfile out\wgrd_provider.dll SHA256
