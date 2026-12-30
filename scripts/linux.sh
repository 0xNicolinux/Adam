#!/bin/bash
# Compila a Adam para entregar no Linux, em build/linux, dentro de um contêiner do Ubuntu 24.04. O executável daqui
# abre nele e no que for mais novo; o de build/release só abre em sistemas tão novos quanto o seu.
set -euo pipefail
cd "$(dirname "$0")/.."
docker build -q -t adam-linux - < scripts/linux.Dockerfile
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$PWD:$PWD" -w "$PWD" adam-linux sh -c '
  cmake --preset release -B build/linux -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc" &&
  nice cmake --build build/linux --parallel "${1:-$(($(nproc) / 2))}" --target adam' sh "$@"
