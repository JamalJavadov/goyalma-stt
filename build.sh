#!/bin/bash
set -euo pipefail
app="build/GöyAlma Speech to Text.app"
contents="$app/Contents"
resources="$contents/Resources"
icons=build/AppIcon.iconset
mkdir -p "$contents/MacOS" "$resources" "$icons"
cp Info.plist "$contents/"
cp LICENSE Whisper-LICENSE Apache-2.0.txt ready.wav "$resources/"
cp build/engine/LICENSE "$resources/whisper.cpp-LICENSE"
echo 'Whisper Turbo AZ by hasan0v, converted to FP16 GGML. https://huggingface.co/hasan0v/whisper-turbo-az (Apache 2.0)' > "$resources/Model.txt"
for n in 16 32 128 256 512; do
  rsvg-convert -w "$n" logo.svg > "$icons/icon_${n}x${n}.png"
  rsvg-convert -w "$((n*2))" logo.svg > "$icons/icon_${n}x${n}@2x.png"
done
iconutil -c icns "$icons" -o "$resources/AppIcon.icns"
if [[ ${1:-} != --ci ]]; then
  echo '9ce5570e6b99bb5634b4aa688edc43ad7ebaf8f4b95f5f99ba911a382addd98e  build/model.bin' | shasum -a 256 -c -
  cp -c build/model.bin "$resources/model.bin"
fi
swiftc -O -target arm64-apple-macos14.0 -import-objc-header build/engine/include/whisper.h \
  -I build/engine/ggml/include ./*.swift build/static/src/libwhisper.a \
  build/static/ggml/src/*.a build/static/ggml/src/*/*.a -lc++ -framework Accelerate \
  -framework Metal -framework MetalKit -o "$contents/MacOS/GoyAlmaSTT"
# Fixed designated requirement: macOS keeps the Accessibility and microphone grants across updates.
codesign --force --sign - -r='designated => identifier "com.itsgoyalma.stt"' "$app"
codesign --verify --strict "$app"
"$contents/MacOS/GoyAlmaSTT" --test
