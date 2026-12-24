#!/bin/bash
set -euo pipefail
export MACOSX_DEPLOYMENT_TARGET=15.0
openssl="$PWD/build/sdk/gst"
cmake -S macos -B build/native -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="x86_64;arm64" -DCMAKE_PREFIX_PATH="$PWD/build/sdk/qt" \
  -DOPENSSL_ROOT_DIR="$openssl" -DOPENSSL_INCLUDE_DIR="$openssl/include" \
  -DOPENSSL_CRYPTO_LIBRARY="$openssl/lib/libcrypto.3.dylib"
cmake --build build/native --parallel 3
python3 macos/bundle.py "$openssl"
bash macos/test.sh
