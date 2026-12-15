# USB phone sampling on KNULLI

The optional phone launcher exposes the Brick as a USB Audio Class 2 output to
the phone. Samplerboy reads the resulting ALSA capture device at 48 kHz, stereo,
16-bit. The phone sends its media playback over a USB data cable. No phone app
is required for normal Android USB audio routing. Individual apps may restrict
their output, so test the apps you want to sample.

## Compatibility and setup

This is an experimental integration for the original TrimUI Brick. The
community USB tools used by the launcher require kernel `4.9.191`. On the Brick,
check `uname -r` before installing. KNULLI Gladiator II dated 2025/08/12 has
not been verified with this integration on hardware. A matching release string
alone does not guarantee a matching module. The upstream tool also checks the
module's version magic when `modinfo` is available. If the kernel differs,
stop here and obtain a module built for that kernel.

The launcher uses the USB IN tools and capture module from
[m8-headless-trimui](https://github.com/oskar-szulc/m8-headless-trimui),
checked against the source layout at commit
`72965048b550caeb13cceff7befa7624ea30fac7`. The scripts are MIT licensed and
the kernel module is GPL-2.0. They are installed separately from an upstream
checkout. Samplerboy does not distribute kernel binaries. Review the upstream
tools before running them as root. They change the USB device role and audio
routing temporarily.

## Taskfile deployment

Build the ARM64 executable using the [README](../README.md) instructions, then
from PowerShell in the project directory run the following with your Brick's
SSH address:

```powershell
task deploy-brick-phone BRICK_IP=192.168.1.42
```

The task checks the kernel, fetches the pinned upstream tools, copies the
existing ARM64 build and launchers, and installs the USB tools. It requires
working `git`, `ssh`, and `scp` commands and root SSH access to the Brick.
Use `task --dry deploy-brick-phone BRICK_IP=192.168.1.42` to preview the commands.
The task does not build the ARM64 executable. Rebuild it in the ARM64 chroot
after code changes before deploying. The manual steps below are an alternative.

1. On a computer, obtain the upstream checkout at the commit above and copy it
   to the Brick, for example through the KNULLI SHARE network share. Git can
   check out the commit with `git checkout 72965048b550caeb13cceff7befa7624ea30fac7`.
2. Build Samplerboy for the Brick using the README instructions. Place the
   `samplerboy` executable, `scripts/samplerboy-phone.sh`,
   `scripts/install-phone-usb.sh`, and `words/` in
   `/userdata/roms/ports/samplerboy/`. Place `scripts/Samplerboy Phone.sh` in
   `/userdata/roms/ports/`. Ensure the executable and launcher scripts have
   execute permission on the Brick.
3. As root on the Brick, run the installer with the path to the upstream
   checkout. For example, run `bash /userdata/roms/ports/samplerboy/install-phone-usb.sh /userdata/roms/m8-headless-trimui`.
   The installer refuses to overwrite differing existing tools. It preserves
   existing settings, which the launcher checks for compatibility.
4. In KNULLI, set **Device Settings → USB Mode → Off**. Connect the phone to the
   Brick's bottom USB-C port with a data-capable cable. Keep the top port free
   for other USB peripherals.
5. Launch **Samplerboy Phone** from Ports. Update game lists if the new entry
   is missing. The normal Samplerboy launcher remains available for use without
   changing USB mode.

## Record

1. Open a project, hold Select, then choose **Pages → USB Phone Sample**.
2. Play audio on the OnePlus 15. Check the input meter. In Android Developer
   options, **Disable USB audio routing** should be off if that option is set.
3. Press A to start and stop. Press X to audition the take and Y to create a
   Sampler. Save the project to keep the embedded audio. Takes are limited to
   120 seconds. Starting another take replaces the current unsaved take.
4. Exit Samplerboy normally. The launcher asks the upstream tool to restore the
   USB and audio state. If cleanup fails or the process was killed, run
   `bash '/userdata/roms/tools/USB Audio IN OFF.sh'` as root and inspect
   `/userdata/roms/tools/usb-audio-log.txt`. The upstream tool may refuse to
   unbind while an application still holds the device. Close that application
   first. Use the upstream USB Audio Status tool for further diagnosis.

If the input is missing, check the launcher log and kernel version. If the
meter stays silent, check the phone's media output selection, volume, cable,
and the source app. The launcher does not change KNULLI's USB Mode setting for
you. If the input reports an overrun, the take stops and the partial audio is
available for audition. Reconnect from the page menu before trying again.

Device enumeration, audio quality, simultaneous playback, and cleanup still
need verification on the actual Brick and OnePlus 15.
