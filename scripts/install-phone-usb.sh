#!/bin/bash
# Install only the phone-input tools from a local upstream checkout.
# Usage on the Brick: bash install-phone-usb.sh /path/to/m8-headless-trimui
set -eu
src=${1:?Pass the path to the m8-headless-trimui checkout}
tools=${2:-/userdata/roms/tools}
base="$src/usb-audio"
for f in "$base/USB Audio IN ON.sh" "$base/USB Audio IN OFF.sh" \
         "$base/modules/usb_f_uac2_capture.ko" "$src/LICENSE"; do
  [ -f "$f" ] || { echo "Missing $f" >&2; exit 1; }
done
mkdir -p "$tools/usb-audio"
install_file() {
  if [ -e "$2" ]; then
    cmp -s "$1" "$2" || { echo "Refusing to overwrite $2" >&2; exit 1; }
  else
    cp "$1" "$2"
  fi
}
install_script() {
  # A Windows checkout may have CRLF line endings. Normalize shell scripts
  # before installing them on Linux, and compare the normalized content.
  if [ -e "$2" ]; then
    cmp -s <(tr -d '\r' < "$1") "$2" || { echo "Refusing to overwrite $2" >&2; exit 1; }
  else
    tr -d '\r' < "$1" > "$2"
  fi
}
install_script "$base/USB Audio IN ON.sh" "$tools/USB Audio IN ON.sh"
install_script "$base/USB Audio IN OFF.sh" "$tools/USB Audio IN OFF.sh"
install_file "$base/modules/usb_f_uac2_capture.ko" "$tools/usb-audio/usb_f_uac2_capture.ko"
install_file "$src/LICENSE" "$tools/usb-audio/samplerboy-upstream-LICENSE"
if [ ! -e "$tools/usb-audio/settings.txt" ]; then
  printf '%s\n' rate=48000 bits=16 in_target=apps in_sync=adaptive in_default_source=0 \
    > "$tools/usb-audio/settings.txt"
fi
echo "Phone input tools installed in $tools."
