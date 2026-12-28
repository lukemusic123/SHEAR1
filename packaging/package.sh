#!/usr/bin/env bash
# Copies the finished plugin files into dist/Shear-<system>/ ready to be zipped.
# Used by the GitHub workflow.  Usage: packaging/package.sh Windows|macOS|Linux
set -euo pipefail

SYSTEM="${1:?usage: package.sh Windows|macOS|Linux}"
ART="${ARTEFACTS:-build/Shear_artefacts/Release}"
OUT="dist/Shear-${SYSTEM}"

echo "Files the build produced:"
find "$ART" -maxdepth 3 \( -name 'Shear*' \) -not -name '*.a' | sort

rm -rf "$OUT"
mkdir -p "$OUT"

cp -R "$ART/VST3/Shear.vst3" "$OUT/"

case "$SYSTEM" in
    Windows)
        cp "$ART/Standalone/Shear.exe" "$OUT/"
        ;;
    macOS)
        cp -R "$ART/AU/Shear.component" "$OUT/"
        cp -R "$ART/Standalone/Shear.app" "$OUT/"
        # Ad-hoc signature: not a developer signature, but Apple Silicon Macs refuse to load unsigned code
        codesign --force --deep --sign - "$OUT/Shear.vst3" "$OUT/Shear.component" "$OUT/Shear.app"
        ;;
    Linux)
        cp "$ART/Standalone/Shear" "$OUT/"
        chmod +x "$OUT/Shear"
        ;;
    *)
        echo "Unknown system: $SYSTEM" >&2
        exit 1
        ;;
esac

cp "packaging/INSTALL-${SYSTEM}.txt" "$OUT/INSTALL.txt"
cp README.md "$OUT/README.md"

echo "Packed:"
find "$OUT" -maxdepth 1 | sort
