#!/usr/bin/env bash
set -euo pipefail

sudo apt-get update
# Core toolchain
sudo apt-get install -y build-essential gcc g++ gdb clang clang-format cmake ninja-build pkg-config

# (Optional) utilities
sudo apt-get install -y valgrind lcov

# Clean
sudo apt-get clean -y
