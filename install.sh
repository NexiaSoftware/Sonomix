#!/usr/bin/env bash
set -e
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
sudo install -Dm755 build/Sonomix /usr/local/bin/sonomix
echo "Installed Sonomix by NEXIA!"
