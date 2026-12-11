#!/usr/bin/env bash
# Packs the built firmware into
#   <out>/site/     web flasher for GitHub Pages (page, ESP Web Tools manifest, flash parts)
#   <out>/release/  files for a GitHub release (factory image + app image)
# Run after "pio run".
#   tools/make_flasher.sh <version> [out-dir]
set -euo pipefail
cd "$(dirname "$0")/.."

VERSION="${1:?usage: tools/make_flasher.sh <version> [out-dir]}"
OUT="${2:-dist}"
BUILD=.pio/build/ai-camera
CORE="${PLATFORMIO_CORE_DIR:-$HOME/.platformio}"
BOOT_APP0="$CORE/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin"

for f in "$BUILD/bootloader.bin" "$BUILD/partitions.bin" "$BUILD/firmware.bin" \
         "$BUILD/firmware.factory.bin" "$BOOT_APP0"; do
  [ -f "$f" ] || { echo "missing: $f (run 'pio run' first)" >&2; exit 1; }
done

rm -rf "$OUT"
mkdir -p "$OUT/site/firmware" "$OUT/release"

cp flasher/index.html "$OUT/site/"
cp "$BUILD/bootloader.bin" "$BUILD/partitions.bin" "$BUILD/firmware.bin" "$BOOT_APP0" \
   "$OUT/site/firmware/"

# Separate parts instead of the merged image: the gap between them (NVS = settings,
# saved printer, Wi-Fi password) stays untouched unless "Erase device" is ticked.
cat > "$OUT/site/manifest.json" <<EOF
{
  "name": "ThermoCam",
  "version": "$VERSION",
  "new_install_prompt_erase": true,
  "new_install_improv_wait_time": 0,
  "builds": [
    {
      "chipFamily": "ESP32-S3",
      "parts": [
        { "path": "firmware/bootloader.bin", "offset": 0 },
        { "path": "firmware/partitions.bin", "offset": 32768 },
        { "path": "firmware/boot_app0.bin", "offset": 57344 },
        { "path": "firmware/firmware.bin", "offset": 65536 }
      ]
    }
  ]
}
EOF

# Release: one image for esptool at 0x0 (erases the settings) and the app alone at 0x10000
cp "$BUILD/firmware.factory.bin" "$OUT/release/thermocam-$VERSION-factory.bin"
cp "$BUILD/firmware.bin" "$OUT/release/thermocam-$VERSION-app.bin"

echo "web flasher: $OUT/site   release files: $OUT/release"
