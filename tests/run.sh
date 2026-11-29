#!/bin/sh
# Pruebas de la lógica que no depende del juego (Linux / WSL2). Necesita g++ 12 o más nuevo.
set -e
cd "$(dirname "$0")/.."
mkdir -p build-tests
g++ -std=c++20 -Wall -Wextra -Wno-missing-field-initializers -g ${SANITIZE:+-fsanitize=$SANITIZE} src/core/*.cpp tests/test_core.cpp -lpthread -o build-tests/test_core
timeout 60 ./build-tests/test_core
