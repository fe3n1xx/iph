#!/usr/bin/env bash
set -e

cd "$(dirname "$0")"

echo "Starting compile.sh..."

cmake -B build
cmake --build build --clean-first
sudo cmake --install build

echo "Compile and install of iph compiler complete!"
echo "Thank you for using iph!"
