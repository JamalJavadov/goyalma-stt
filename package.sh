#!/bin/bash
set -euo pipefail
app="GöyAlma Speech to Text.app"
test -f "build/$app/Contents/Resources/model.bin"
codesign --verify --strict "build/$app"
image=build/GoyAlma-Speech-to-Text-1.4.0-macOS.dmg
rsvg-convert art/dmg.svg > build/dmg.png
rsvg-convert -z 2 art/dmg.svg > build/dmg@2x.png
tiffutil -cathidpicheck build/dmg.png build/dmg@2x.png -out build/dmg.tiff
rm -f "$image"
${DMGBUILD:-dmgbuild} -s art/dmg.py -D app="build/$app" "GöyAlma Speech to Text" "$image"
hdiutil verify "$image"
