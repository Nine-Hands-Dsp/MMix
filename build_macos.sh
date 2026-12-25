#!/bin/sh
# LoudMix (Nine Hands DSP) : compilation locale du VST3 sous macOS (binaire universel Apple Silicon + Intel)
# Prerequis : Xcode (outils en ligne de commande) et CMake 3.22+
set -e
cd "$(dirname "$0")"
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel 4
rm -rf dist && mkdir -p dist
for b in build/Loudmix_artefacts/VST3/LoudMix.vst3 build/Loudmix_artefacts/Release/VST3/LoudMix.vst3; do
  [ -e "$b" ] && cp -R "$b" dist/ && break
done
codesign --force --deep --sign - dist/LoudMix.vst3
echo "Termine : dist/LoudMix.vst3 (a copier dans ~/Library/Audio/Plug-Ins/VST3)"
if [ "$1" = "install" ]; then mkdir -p ~/Library/Audio/Plug-Ins/VST3 && cp -R dist/LoudMix.vst3 ~/Library/Audio/Plug-Ins/VST3/; fi
