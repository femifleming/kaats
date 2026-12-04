#!/usr/bin/env bash
# Collects the plug-in into dist/Kaats-<os>/ and zips it.
# usage: ci/package.sh <macOS|Windows|Linux> <build dir>
set -euo pipefail
OS="$1"; B="$2"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/dist/Kaats-$OS"
rm -rf "$OUT"; mkdir -p "$OUT"

A=""
for d in "$B/Kaats_artefacts/Release" "$B/Kaats_artefacts"; do
    if [ -d "$d/VST3" ]; then A="$d"; break; fi
done
[ -n "$A" ] || { echo "missing artefacts" >&2; exit 1; }

cp -R "$A/VST3/Kaats.vst3" "$OUT/"
if [ "$OS" = "macOS" ]; then
    cp -R "$A/AU/Kaats.component" "$OUT/"
    for f in "$OUT"/Kaats.*; do codesign --force --deep -s - "$f"; done
fi
cp "$ROOT/README.md" "$ROOT/LICENSE" "$OUT/"
cat > "$OUT/INSTALL.txt" <<TXT
Kaats

macOS
  Kaats.vst3       -> ~/Library/Audio/Plug-Ins/VST3
  Kaats.component  -> ~/Library/Audio/Plug-Ins/Components   (Audio Unit)
  The build is not notarised: if your DAW refuses to load it, run
  xattr -dr com.apple.quarantine <the file>
  (brew install --cask femifleming/tap/kaats does all of this for you)

Windows
  Kaats.vst3       -> C:\Program Files\Common Files\VST3

Linux
  Kaats.vst3       -> ~/.vst3
TXT

cd "$ROOT/dist"
case "$OS" in
    macOS)   ditto -c -k --keepParent "Kaats-$OS" "Kaats-$OS.zip" ;;
    Windows) 7z a -tzip -r "Kaats-$OS.zip" "Kaats-$OS" > /dev/null ;;
    Linux)   tar -czf "Kaats-$OS.tar.gz" "Kaats-$OS" ;;
esac
ls -la "$ROOT/dist"
