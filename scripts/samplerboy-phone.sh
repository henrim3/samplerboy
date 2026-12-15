#!/bin/bash
# Optional KNULLI launcher. Run as root on the Brick. The upstream USB audio
# tools must be installed first with install-phone-usb.sh.
set -u
TOOLS=/userdata/roms/tools
STATE="$TOOLS/usb-audio-state.txt"
LOG="$TOOLS/usb-audio-log.txt"
ON="$TOOLS/USB Audio IN ON.sh"
OFF="$TOOLS/USB Audio IN OFF.sh"
APP_DIR=$(cd "$(dirname "$0")" && pwd) || exit 1

fail() { printf '%s\n' "$*" >&2; exit 1; }
[ "$(id -u)" = 0 ] || fail "Run the phone launcher as root on the Brick."
[ "$(uname -r)" = 4.9.191 ] || fail "This USB module requires kernel 4.9.191."
[ -f "$ON" ] && [ -f "$OFF" ] || fail "Install the USB audio tools first."
[ -f "$TOOLS/usb-audio/usb_f_uac2_capture.ko" ] || fail "USB capture module missing."
SETTINGS="$TOOLS/usb-audio/settings.txt"
if [ -f "$SETTINGS" ]; then
  if ! tr -d '\r' < "$SETTINGS" | awk -F= '
    $1 == "rate" && $2 != "48000" { bad=1 }
    $1 == "bits" && $2 != "16" { bad=1 }
    $1 == "in_target" && $2 != "apps" { bad=1 }
    $1 == "in_sync" && $2 != "adaptive" { bad=1 }
    $1 == "in_default_source" && $2 != "0" { bad=1 }
    $1 == "in_card_name" && $2 != "uac2" { bad=1 }
    END { exit bad ? 1 : 0 }'; then
    fail "USB audio settings must use 48000 Hz, 16 bits, apps and adaptive input without changing the default source."
  fi
fi
[ ! -e "$STATE" ] && [ ! -d /sys/kernel/config/usb_gadget/brickaudio ] || \
  fail "USB audio already has state. Check the upstream USB Audio Status tool."
[ -x "$APP_DIR/samplerboy" ] || fail "Place this launcher beside the samplerboy executable."

cleanup() {
  if [ -f "$STATE" ] && grep -qx 'DIRECTION=in' "$STATE"; then
    bash "$OFF" || true
    if [ -f "$STATE" ]; then
      printf '%s\n' "USB audio cleanup needs attention. Run USB Audio IN OFF and inspect $LOG." >&2
    fi
  fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

before=0
[ ! -f "$LOG" ] || before=$(wc -l < "$LOG")
bash "$ON" || fail "USB audio setup failed. See $LOG."
# The upstream launcher returns success even when its worker refuses setup.
if [ ! -f "$STATE" ] || ! grep -qx 'DIRECTION=in' "$STATE" || \
   ! tail -n "+$((before + 1))" "$LOG" | grep -q 'RESULT: USB audio is ON'; then
  fail "USB audio did not start. Check KNULLI Device Settings > USB Mode = Off and $LOG."
fi
cd "$APP_DIR" || exit 1
./samplerboy "$@"
