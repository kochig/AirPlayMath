#!/bin/bash
set -euo pipefail
export MACOSX_DEPLOYMENT_TARGET=15.0
openssl=$(brew --prefix openssl@3)
cmake -S macos -B build/native -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$PWD/build/sdk/qt" -DOPENSSL_ROOT_DIR="$openssl"
cmake --build build/native --parallel 3
if test -f macos/bundle.py; then
  python3 macos/bundle.py "$openssl"
  bash macos/test.sh
fi
