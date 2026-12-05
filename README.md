# Samplerboy

A small SDL3 application, intended as a starting point for a TrimUI Brick sampler. It includes separate Audio and Sampler soundmakers, a sequencer, and a mixer.

See [ARCHITECTURE.md](ARCHITECTURE.md) for the planned application structure, screens, audio engine, simulation, and open design decisions.

## Desktop build on Windows

Install CMake and the Visual Studio Build Tools with the **Desktop development with C++** workload (including the MSVC compiler and Windows SDK). Visual Studio Community with the same workload also works. CMake downloads SDL 3.2.10 during the first configure, so an internet connection is needed; a separate SDL installation is not required.

From PowerShell, in this directory:

```powershell
cmake -S . -B build
cmake --build build --config Debug
.\build\Debug\samplerboy.exe
```

The Windows keyboard uses **W/A/S/D** for the D-pad, **J/K/L/;** for A/B/X/Y, **U/I/O/P** for L1/L2/R2/R1, **,** for Select, and **.** for Start. Tap Select to open the current page's menu; hold it for half a second to open the global page navigation menu. Use B to close a menu. Hold **P** (R1) and press **A**, **W**, **D**, or **S** to open Soundmaker, Sequencer, Effects / Mixer, or File Explorer respectively. In the explorer, use W/S to select, hold **L** (X) to preview an audio file, J to open a folder or show an audio file's load menu, and K to go to the parent folder or cancel. Choose Audio or Sampler in the load menu. WAV, MP3, MP4, M4A, and WebM audio can be loaded or previewed; compressed formats are decoded by FFmpeg, which must be installed and on PATH. MP4 and WebM import their first audio track and ignore video. Conversion uses a temporary WAV that is removed after loading. The explorer starts in the working directory, and there is no soundmaker until audio is loaded.

Hold Select and choose Settings to edit Show controls. Press A to edit, Left/Right to change it, and A or B to finish. It is off by default; turn it on for on-screen button hints. This setting lasts for the current session.

Tap Select in the file explorer to choose alphabetical, creation date, modification date, or random sorting and ascending or descending direction. Select a setting with Up/Down, press A to edit, use Left/Right to change it, and press A or B to finish. Folders stay ahead of files. Random order is reshuffled when entering or refreshing a folder; changing direction reverses it. Creation dates depend on filesystem support.

On the soundmaker, use W/S to select a parameter and J to enter or finish editing. Use **U** (L1) to zoom out and **I** (L2) to zoom in around the selected start or end marker. When another parameter is selected, the waveform fits the start-to-end range with padding; selecting a marker restores the previous zoom. While editing a numeric parameter, A/D makes fine adjustments and W/S makes 10 times larger adjustments; the step size follows the visible waveform range, down to one frame when zoomed in. Holding a direction accelerates to a maximum speed. Start and end are nonnegative frame indices in the original WAV; start is inclusive and end is exclusive. Green S and red E markers show their positions on the waveform. Press **L** (X) to play; in gated mode, hold it to keep playing. One shot plays through the selected range after release. A recognized SDL gamepad uses the right shoulder and D-pad, south for A, east for B, and west for X. Actual Brick mappings still need verification. Close the window or press Escape to exit.

Tap Select on either soundmaker page, then choose Switch soundmaker to select Audio or Sampler. Switching copies the current audio into the chosen soundmaker and resets its sample range and chops. Loading an audio file from the explorer creates a new soundmaker. Hold R2 + Up/Down to select a soundmaker across pages.

Pitch is adjustable on both soundmaker pages in semitones from -24 to +24; it changes playback speed as well as pitch. When End is selected, X previews the last second of the selected range (or the whole range if shorter). The blue waveform playhead follows the active sample voice while it plays.

On the sampler's main page, tap Select and choose Chop, choose a region count with A/D (or W/S for larger steps), then press J to divide the current start-to-end range into equal regions. Hold a direction to repeat the adjustment, or press K to cancel it. Hold **O** (R2) and press A/D to move between the main page and chops. Each chop can be played and its start and end adjusted independently. In the sampler menu, select Link chops and press A to edit it, Left/Right to change it, and A or B to finish. When enabled, changing a chop's start or end also moves the adjacent chop's end or start, within both ranges. Existing gaps or overlaps remain until a boundary is edited. Re-chopping replaces the existing chops; the count is limited to 64 and to the number of frames in the selected range.

The main waveform shows chop boundaries in yellow. Opening a chop shows its number in the header and fits its range in the waveform with padding where available. The main page remains to the left of chop 1 and plays or edits the whole selected range.

Choose Cherry Pick from the soundmaker menu to mark interesting regions in the source audio. Press X to play or pause, Left/Right to seek while hearing a fast preview, and Up/Down to seek faster. A marks a start and then an end. B stops playback and returns the playhead to where playback began. Select opens the region menu below the waveform. Completed regions are shaded, and the selected region is highlighted. Hold R2 and press Left/Right to jump among region starts; R2 + X deletes the selected region. In the menu, choose Create Samplers to make one Sampler soundmaker per marked region. Each sampler keeps the complete source audio and uses its region for the main start/end range. They inherit the current track assignment. Choose Exit Cherry Pick to open the exit confirmation.

In Cherry Pick, press Select to open the region menu below the waveform. Choose a region's Start or End row with Up/Down and press A to edit it; Left/Right adjusts the boundary with an audible preview. B ends parameter editing; press B again to close the menu. Select Create Samplers and press A to create the sampler soundmakers. On the Sampler page, editing Start or End also previews the audio around the adjusted boundary.

Open the sequencer with R1 + Up. It loops one to 128 4/4 bars on a 64th-note grid, initially four bars at 88 BPM. Tap Select, choose a setting with Up/Down, then press A to edit it. Use Left/Right for fine BPM and bar changes; press and hold to repeat. Use Up/Down for larger 10-step changes to BPM and bars. Choose New sequence to create an empty sequence. Hold R2 and press Left/Right to switch sequences for the selected soundmaker. Sequences share that soundmaker's tempo and loop length. Press A or B to finish editing; B again closes the menu. Events past the loop end remain editable and are preserved when the length changes; the area outside the loop is shaded. Use the D-pad to move the cursor; press and hold A while moving right or left to set a new event's length, or up and down to move it between rows, then release A to finish. Press A on an existing event to delete it. Events cannot overlap on the same row; a move into an occupied range is blocked. L1 zooms out and L2 zooms in; bright vertical lines mark bars and dim lines mark beats. Press Start (. on the keyboard) on any page to start or stop and restart at the beginning. Audio has one row; the Sampler has one row per chop, or one row for its main range when it has no chops. In gated mode, an event plays until its length ends, the loop wraps, or the sample finishes. In one-shot mode, it plays through the sample range, even across a loop boundary. A new event retriggers the monophonic soundmaker; if multiple rows trigger together, the last row wins. Loading an audio file clears that soundmaker's sequences and stops it; re-chopping clears its sequences.

The sequencer menu also offers Snap: Free (64th-note resolution), 1/32, 1/16, 1/8, 1/4, 1/2, or one bar. Snap controls cursor movement and the start and length of new events; existing events are unchanged when the setting changes. Choose Free to reach events between coarser grid lines. The blue sequencer playhead marks the current step while playing; it is shown when the step is in the visible zoomed range.

Open the Mixer with R1 + Right. Left/Right selects one of four tracks or the master bus; Up/Down adjusts its gain from -60 to +12 dB. Press A on a track to route the selected soundmaker to it. Multiple soundmakers can share a track. Stereo meters show peak levels after each gain stage. The mixer has no effects.

Hold Select and choose Save project in the global menu. New projects start with a random four-character name; loaded projects retain their name. Use Left/Right to choose a character, Up/Down to jump through the character list, A to append, B to erase, X to save, and Y to return. The name is limited to 32 letters, digits, spaces, hyphens, or underscores. Saving writes `projects/<name>.samplerboy` under the working directory and replaces a project with the same name. The save screen reports success or an error. Open a `.samplerboy` file in the file explorer to load it. Projects embed every soundmaker audio file, its type and settings, its track assignment, each track gain, the selected soundmaker, and master gain, so the original source audio is no longer needed. Older single-soundmaker projects remain supported. Embedded audio is limited to 1 GiB. Older projects still reference their original WAV; load and save them again to embed it. A missing or invalid audio file or project leaves the current soundmaker unchanged. Transport and interface settings are not saved.

Run the headless simulator input tests with:

```powershell
ctest --test-dir build -C Debug --output-on-failure
```

These commands build a Windows desktop executable.

## Build for the TrimUI Brick

Build on Linux (or in WSL) with CMake, Ninja, Task, and a relocated Buildroot SDK built for the same Knulli A133 firmware version as the Brick. The SDK must include the target graphics and audio development libraries needed by SDL, including KMSDRM, EGL/GLES, and ALSA. A generic ARM compiler alone does not provide the matching target sysroot. See the [Knulli build guide](https://knulli.org/development/building-knulli-with-docker/) and the [Buildroot SDK documentation](https://buildroot.org/downloads/manual/manual.html#_using_buildroot_during_development) for building and exporting an SDK (`make sdk`); run its `relocate-sdk.sh` after extracting it.

From the project directory in Linux, point the task at the SDK's CMake toolchain file (use an absolute path):

```sh
task build-brick BRICK_TOOLCHAIN=/absolute/path/to/sdk/share/buildroot/toolchainfile.cmake
```

The executable is `build/brick/samplerboy`. The first configuration downloads SDL 3.2.10. Use a fresh `build/brick` directory when changing SDKs. Copying and launching the executable on Knulli, its runtime library dependencies, graphics/audio backends, and Brick controls have not yet been verified on hardware; this task does not create a launcher or deployment package.

Compressed audio import also needs an FFmpeg executable on the device's `PATH`. The build task does not package FFmpeg; its availability on Knulli needs to be checked on the Brick.

### Experimental Zig cross-build

On Linux or WSL, install Zig, CMake, Ninja, and Task, then run `task build-brick-zig`. This uses `zig cc` and `zig c++` with the `aarch64-linux-gnu.2.17` target, like BrickSampler's native library build. It cross-compiles on the development computer; it does not compile on the Brick. The output is `build/brick-zig/samplerboy`.

Zig supplies the compiler and C/C++ runtime, but SDL also needs target graphics and audio headers and libraries. The toolchain disables SDL's X11/Wayland requirement for console targets; this does not enable a device video backend. Without target dependencies, SDL can configure without usable KMSDRM or ALSA support, so a successful build alone is not a deployable device build. To try a matching target sysroot, configure a fresh build directory with `-DBRICK_SYSROOT=/absolute/path/to/sysroot` in addition to the arguments in the task. The sysroot must provide compatible KMSDRM, EGL/GLES, and ALSA development files and their dependencies. Check SDL's configuration summary and the executable's runtime dependencies, then test graphics, audio, and controls on the Brick. This experimental path and its ABI compatibility have not yet been verified; it does not create a launcher or package FFmpeg.

## Development tasks

With [Task](https://taskfile.dev/) installed, run `task` to list the available commands. Use `task build`, `task test`, or `task run` to configure and build as needed; `task clean` removes generated build outputs through CMake, and `task rebuild` cleans and builds again. The tasks default to the Windows Visual Studio Debug configuration; pass `CONFIG=Release` (for example, `task test CONFIG=Release`) to use another configuration. The run task uses the Visual Studio build output layout.

Install clang-format and run `task format` to format the C and C++ files in `src` and `tests` using the root `.clang-format` configuration.
