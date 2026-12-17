#!/bin/bash
set -euo pipefail
app="GöyAlma Speech to Text.app"
test -f "build/$app/Contents/Resources/model.bin"
codesign --verify --strict "build/$app"
stage=$(mktemp -d build/stage.XXXXXX)
cp -cR "build/$app" "$stage/"
ln -s /Applications "$stage/Applications"
image=build/GoyAlma-Speech-to-Text-1.1.0-macOS.dmg
hdiutil create -fs HFS+ -volname "GöyAlma Speech to Text" -srcfolder "$stage" -format ULFO "$image"
hdiutil verify "$image"
rm -rf "$stage"
