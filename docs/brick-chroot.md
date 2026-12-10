# Build the Brick version in a WSL chroot

This guide creates an Ubuntu 24.04 ARM64 root filesystem under WSL, enters it
with QEMU user-mode emulation, and builds Samplerboy for the TrimUI Brick. The
root filesystem lives in WSL's Linux filesystem; the project may remain under
`/mnt/c` as in the examples below.

## 1. Create the ARM64 root filesystem

Run these commands in an Ubuntu WSL shell. They install debootstrap and QEMU on
the WSL host, then create a Noble (24.04) ARM64 root filesystem at the location
expected by `enter-brick-chroot.sh`:

```sh
sudo apt update
sudo apt install -y debootstrap qemu-user-static

ROOTFS="$HOME/brick-arm64/rootfs"
sudo debootstrap --arch=arm64 --foreign noble "$ROOTFS" \
  http://ports.ubuntu.com/ubuntu-ports
sudo cp /usr/bin/qemu-aarch64-static "$ROOTFS/usr/bin/"
sudo chroot "$ROOTFS" /usr/bin/qemu-aarch64-static \
  /debootstrap/debootstrap --second-stage
```

The first debootstrap stage downloads and unpacks ARM64 packages. The second
stage runs their configuration scripts under QEMU. Keep
`/usr/bin/qemu-aarch64-static` in the root filesystem: the project helper uses
it every time it starts the chroot.

## 2. Enter the chroot

From WSL, change to the Samplerboy checkout and start the helper:

```sh
cd /mnt/c/Users/Matti/localdocs/projects/samplerboy
bash enter-brick-chroot.sh
```

The helper bind-mounts the checkout at `/mnt/samplerboy` in the rootfs and
opens an ARM64 shell there. If the rootfs is somewhere else, pass its path:

```sh
bash enter-brick-chroot.sh /path/to/brick-arm64/rootfs
```

The script asks for `sudo` because mounting and entering a chroot require root
privileges. It verifies that the rootfs contains the executable
`usr/bin/qemu-aarch64-static` before entering.

## 3. Install build dependencies

Inside the chroot, install the native ARM64 build tools and SDL2 development
libraries once:

```sh
apt update
apt install -y cmake ninja-build libsdl2-dev libsdl2-gfx-dev
```

## 4. Build and inspect the executable

Still inside the chroot, build from the bind-mounted checkout:

```sh
cd /mnt/samplerboy
cmake -S . -B build/brick-arm64-sdl2 -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build/brick-arm64-sdl2 --target samplerboy
readelf -d build/brick-arm64-sdl2/samplerboy | grep NEEDED
```

The executable is `build/brick-arm64-sdl2/samplerboy`. Its dynamic dependencies
should include `libSDL2-2.0.so.0` and `libSDL2_gfx-1.0.so.0`; it should not link
directly to X11 or Wayland. The shared SDL2 library lets the Brick use Knulli's
SDL2 runtime.

## 5. Leave and unmount

Type `exit` to leave the chroot. The helper leaves its bind mount in place so
the next entry is faster. When finished, unmount it from WSL:

```sh
sudo umount "$HOME/brick-arm64/rootfs/mnt/samplerboy"
```

Use the corresponding `mnt/samplerboy` path if you passed a custom rootfs.
Unmount before deleting or moving the rootfs or project checkout.

## Troubleshooting

- **`ARM64 rootfs not found`**: check that the path passed to the helper
  contains an executable `usr/bin/qemu-aarch64-static`.
- **The helper opens the wrong checkout**: run it from the checkout you want;
  the helper mounts the directory containing the script.
- **A later entry fails at the bind mount**: check for a stale mount with
  `mountpoint "$HOME/brick-arm64/rootfs/mnt/samplerboy"` and unmount it before
  retrying.
- **The build cannot find SDL2_gfx**: confirm `libsdl2-gfx-dev` was installed
  inside the chroot, then rerun the CMake configure command.

This is a desktop cross-architecture build environment, not a full Brick
emulator. It does not verify device controls, audio stability, or graphics
behavior on the hardware.

For details on the foreign-architecture bootstrap stages, see Ubuntu's
[debootstrap manual](https://manpages.ubuntu.com/manpages/noble/man8/debootstrap.8.html)
and the [Noble qemu-user-static package](https://packages.ubuntu.com/noble/qemu-user-static).
