#!/bin/sh
# Builds the game on Linux, as build.bat does on Windows. Needs clang, lld, cmake, ninja, git and, for SDL's window and
# sound, the development packages of X11 or Wayland and of PulseAudio, PipeWire or ALSA:
#   Debian, Ubuntu: clang lld cmake ninja-build git libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev
#                   libxi-dev libxss-dev libxtst-dev libwayland-dev libxkbcommon-dev libegl-dev libdecor-0-dev
#                   libasound2-dev libpulse-dev libpipewire-0.3-dev libudev-dev libdbus-1-dev
# The game needs a graphics driver with Vulkan 1.3. Files go where build.bat wants them: the game's in assets, and the
# first USA release's default.xbe in assets/rev0 for its own executable.
set -e
cd "$(dirname "$0")"
for tool in clang++ ld.lld cmake ninja git; do
    command -v "$tool" > /dev/null || { echo "$tool was not found. Install the packages named at the top of build.sh."; exit 1; }
done
[ -f assets/default.xbe ] || { echo "Put the game's files in $PWD/assets first (default.xbe, in small letters)."; exit 1; }
cmake --preset linux
cmake --build --preset linux "$@"
echo "Built: $PWD/out/build/linux/EnterTheMatrix"
