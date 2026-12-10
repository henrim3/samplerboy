#!/bin/sh
set -eu

project_dir=$(CDPATH= cd "$(dirname "$0")" && pwd)
rootfs=${1:-"$HOME/brick-arm64/rootfs"}
case "$rootfs" in
  /*) ;;
  *) rootfs="$PWD/$rootfs" ;;
esac

if [ "$(id -u)" -ne 0 ]; then
  exec sudo -- sh "$0" "$rootfs"
fi

if [ ! -x "$rootfs/usr/bin/qemu-aarch64-static" ]; then
  echo "ARM64 rootfs not found at: $rootfs" >&2
  echo "Usage: $0 [/path/to/brick-arm64/rootfs]" >&2
  exit 1
fi

mount_dir="$rootfs/mnt/samplerboy"
mkdir -p "$mount_dir"
if ! mountpoint -q "$mount_dir"; then
  mount --bind "$project_dir" "$mount_dir"
fi

cd "$mount_dir"
exec chroot "$rootfs" /usr/bin/qemu-aarch64-static /bin/bash
