#!/bin/bash
set -e

cd lib
echo "[+] Cloning vcpkg... "
git clone https://github.com/microsoft/vcpkg.git

echo "[+] Bootstrapping vcpkg..."
./vcpkg/bootstrap-vcpkg.sh

echo "[+] Installing vcpkg dependencies..."
./vcpkg/vcpkg install boost-asio boost-beast boost-filesystem boost-lockfree
./vcpkg/vcpkg install ffmpeg
./vcpkg/vcpkg install spdlog
./vcpkg/vcpkg install nlohmann-json
./vcpkg/vcpkg install fmt
./vcpkg/vcpkg install concurrentqueue

cd ../

echo "[+] Setup complete!"

