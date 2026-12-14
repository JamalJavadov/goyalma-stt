#!/bin/bash
set -euo pipefail
mkdir -p build
cd build
revision=c331e9ca30b539cb5104150cabd654b6d6cd011c
if [[ ! -f source.tar.gz ]]; then
  curl -fsSL --retry 3 "https://codeload.github.com/ggml-org/whisper.cpp/tar.gz/$revision" -o source.tar.gz
fi
echo 'eb9477674d4688b6ceb2681730b1ebb7967c14330e951a8dd30a925feaa11643  source.tar.gz' | shasum -a 256 -c -
mkdir -p engine
tar xzf source.tar.gz -C engine --strip-components=1
cmake -S engine -B static -DBUILD_SHARED_LIBS=OFF -DGGML_METAL_EMBED_LIBRARY=ON \
  -DWHISPER_BUILD_TESTS=OFF -DWHISPER_BUILD_EXAMPLES=OFF -DCMAKE_OSX_DEPLOYMENT_TARGET=14.0 -DGGML_NATIVE=OFF
cmake --build static -j 6 --target whisper
