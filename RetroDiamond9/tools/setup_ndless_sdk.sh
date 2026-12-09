#!/bin/sh
# RETRO DIAMOND 9 - build the Ndless SDK from source (Debian/Ubuntu, including
# the Linux development environment on a Chromebook).
#
# You only need this to REBUILD the game. A ready-to-run dist/RetroDiamond9.tns
# is already in the repository.
#
# What it does (the same steps as the SDK's own Dockerfiles):
#   1. installs the build dependencies with apt
#   2. clones https://github.com/ndless-nspire/Ndless with its submodules
#   3. builds the arm-none-eabi GCC toolchain (ndless-sdk/toolchain/build_toolchain.sh)
#   4. builds the SDK (libndls, libsyscalls, genzehn, make-prg, ...)
#
# Expect 1-3 hours and ~6 GB of free disk space for step 3 (GCC, binutils,
# newlib and GDB are compiled from source).
#
# usage: tools/setup_ndless_sdk.sh [install-dir]      (default: $HOME/ndless)
# then:  make NDLESS_SDK=$HOME/ndless/ndless-sdk
#
# Alternative without compiling: the Ndless project publishes the SDK as a
# Docker image (ndless/ndless-sdk, see ndless-sdk/README in the Ndless repo).
set -eu

DEST="${1:-$HOME/ndless}"
# Commit this game was built and tested against; set NDLESS_REF=master for the newest.
NDLESS_REF="${NDLESS_REF:-37d61aa}"

echo "== Installing build dependencies (sudo)"
sudo apt-get update
sudo apt-get install -y build-essential git curl wget xz-utils bzip2 texinfo bison flex \
    libgmp-dev libmpfr-dev libmpc-dev zlib1g-dev libtinfo-dev libboost-program-options-dev \
    python3 python3-dev php-cli

if [ ! -d "$DEST/.git" ]; then
    echo "== Cloning Ndless into $DEST"
    git clone --recursive https://github.com/ndless-nspire/Ndless.git "$DEST"
fi
cd "$DEST"
git fetch --all --tags || true
git checkout "$NDLESS_REF"
git submodule update --init --recursive

echo "== Building the ARM toolchain (this is the long part)"
cd "$DEST/ndless-sdk/toolchain"
PARALLEL="-j$(nproc)" ./build_toolchain.sh

echo "== Building the Ndless SDK"
export PATH="$DEST/ndless-sdk/toolchain/install/bin:$DEST/ndless-sdk/bin:$PATH"
cd "$DEST/ndless-sdk"
make

echo
echo "Done. Build the game with:"
echo "  make NDLESS_SDK=$DEST/ndless-sdk"
echo "or add this to your PATH:"
echo "  $DEST/ndless-sdk/toolchain/install/bin:$DEST/ndless-sdk/bin"
