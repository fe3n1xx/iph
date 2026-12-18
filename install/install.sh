#!/usr/bin/env bash
set -e

cd "$(dirname "$0")/../compiler"

echo "========================================"
echo "  IPH Compiler Cross-Platform Installer"
echo "========================================"

OS="$(uname -s)"
echo "[1/4] Detected OS: $OS"

install_deps() {
    case "$OS" in
        Linux)
            if command -v pacman >/dev/null 2>&1; then
                echo "[2/4] Arch Linux detected -> checking gcc & cmake..."
                sudo pacman -S --needed --noconfirm gcc cmake
            elif command -v apt-get >/dev/null 2>&1; then
                echo "[2/4] Debian/Ubuntu detected -> checking build-essential & cmake..."
                sudo apt-get update && sudo apt-get install -y build-essential cmake
            elif command -v dnf >/dev/null 2>&1; then
                echo "[2/4] Fedora/RHEL detected -> checking gcc & cmake..."
                sudo dnf install -y gcc cmake
            elif command -v apk >/dev/null 2>&1; then
                echo "[2/4] Alpine Linux detected -> checking build-base & cmake..."
                sudo apk add --no-cache build-base cmake
            else
                echo "Warning: Unknown Linux package manager. Ensure 'gcc' and 'cmake' are installed."
            fi
            ;;
        Darwin)
            echo "[2/4] macOS detected -> checking Xcode CLI tools & cmake..."
            if ! xcode-select -p >/dev/null 2>&1; then
                xcode-select --install
                echo "Please complete the Xcode Command Line Tools prompt and re-run this script."
                exit 1
            fi
            if ! command -v cmake >/dev/null 2>&1; then
                if command -v brew >/dev/null 2>&1; then
                    brew install cmake
                else
                    echo "Error: Homebrew not found. Install Homebrew or CMake manually."
                    exit 1
                fi
            fi
            ;;
        FreeBSD)
            echo "[2/4] FreeBSD detected -> checking cmake & gcc..."
            sudo pkg install -y cmake gcc
            ;;
        OpenBSD)
            echo "[2/4] OpenBSD detected -> checking cmake..."
            doas pkg_add cmake
            ;;
        *)
            echo "Warning: Unsupported OS '$OS'. Attempting build with existing cc & cmake..."
            ;;
    esac
}

install_deps

echo "[3/4] Configuring and building iphc with CMake..."
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --clean-first

echo "[4/4] Installing iphc to /usr/local/bin..."
if command -v sudo >/dev/null 2>&1; then
    sudo cmake --install build
elif command -v doas >/dev/null 2>&1; then
    doas cmake --install build
else
    cmake --install build
fi

echo "========================================"
echo "  Success! Type 'iphc' anywhere to run."
echo "========================================"
