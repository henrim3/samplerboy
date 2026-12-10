# Samplerboy

A small SDL2 application for a TrimUI Brick running Knulli. It includes sampler soundmakers, a sequencer, and a mixer.

See [ARCHITECTURE.md](ARCHITECTURE.md) for the planned application structure, screens, audio engine, simulation, and open design decisions.

## Desktop build on Windows

Install CMake, Task, and the Visual Studio Build Tools with the **Desktop development with C++** workload. Install [vcpkg](https://learn.microsoft.com/en-us/vcpkg/get_started/get-started), then install SDL2_gfx:

```powershell
C:\vcpkg\vcpkg.exe install sdl2-gfx:x64-windows-static
```

Set your local paths in `.env` (copy `.env.example` as a starting point), then run from PowerShell in this directory:

```powershell
task run
```

The startup screen lets you create a new project, open one from `projects/`, recover an autosave when available, or Exit. The global menu includes Settings, a theme picker, Save project, New project, Quit, and Start screen. Select Theme and use Left/Right or A to cycle Classic and Retro Green LCD. The Windows keyboard uses **W/A/S/D** for the D-pad, **J/K/L/;** for A/B/X/Y, **U/I/O/P** for L1/L2/R2/R1, **,** for Select, and **.** for Start. Tap Select to open the current page's menu; hold it for half a second to open the global menu. When a parameter is in edit mode, B ends editing and keeps the value; press B again to leave the menu or page. The File Explorer's Select menu includes sorting options, an Audition mode setting (Play/Pause, One shot, or Gated), and Add current dir to favorites. Hold **R2** and press **A** or **D** (Left/Right) to cycle tabs: the regular Explorer location is always tab 1, followed by one tab per favorite directory. The current tab and total are shown at the top of the explorer. Favorites persist in `.samplerboy_favorites` in the working directory. Hold **P** (R1) and press **A**, **W**, **D**, or **S** to open Soundmaker, Sequencer, Effects / Mixer, or File Explorer respectively. In the explorer, use W/S to select and press **X** to audition the selected audio file. Play/Pause mode toggles playback; One shot starts or retriggers playback from the beginning and runs to the end; Gated plays while X is held and stops on release. Use Left/Right to seek; holding a direction accelerates, and U/I (L1/L2) zoom around the playhead. Its waveform and playhead appear below the file list. Press J to open a folder or show an audio file's load menu, and K to go to the parent folder or cancel. Open existing project only loads `.samplerboy` files; audio files there do not offer Sampler or Multisampler load options. In the audio explorer, choose Sampler or Multisampler to load an audio file. WAV, MP3, MP4, M4A, and WebM audio can be loaded or previewed; compressed formats are decoded by FFmpeg, which must be installed and on PATH. MP4 and WebM import their first audio track and ignore video. Conversion uses a temporary WAV that is removed after loading. The audio explorer starts in the working directory, and there is no soundmaker until audio is loaded. The Soundmaker menu also offers Play/Stop, One shot, or Gated audition; One shot retriggers the selected range from its beginning, while Gated fades playback when X is released.

Hold Select and choose Settings to edit Show controls or Autosave. Press A to edit, Left/Right to change the selected setting, and A or B to finish. Show controls is off by default; turn it on for on-screen button hints. Autosave is on by default and saves a separate recovery snapshot after edits have settled, at most once a minute. File writing runs in the background; collecting a snapshot locks audio while embedded samples are copied, so large projects may briefly interrupt playback. A saved snapshot appears as Recover autosave on the startup screen. The snapshot is kept in `projects/.recovery/Autosave.samplerboy`; the Autosave preference and selected theme persist in `.samplerboy_settings` in the working directory.

Tap Select in the file explorer to choose alphabetical, creation date, modification date, or random sorting and ascending or descending direction, or add or remove the current directory from favorites. In a favorite folder, choose Move favorite earlier or Move favorite later to change its tab order. When a file is selected, the menu also offers Delete selected file and asks for confirmation. Select a setting with Up/Down, press A to edit, use Left/Right to change it, and press A or B to finish. Folders stay ahead of files. Random order is reshuffled when entering or refreshing a folder; changing direction reverses it. SDL2 has no portable creation-time API, so Created currently sorts by modification time too.

On the soundmaker, use W/S to select a parameter and J to enter or finish editing. Use **U** (L1) to zoom out and **I** (L2) to zoom in around the selected start or end marker. When another parameter is selected, the waveform fits the start-to-end range with padding; selecting a marker restores the previous zoom. While editing a numeric parameter, A/D makes fine adjustments and W/S makes 10 times larger adjustments; the step size follows the visible waveform range, down to one frame when zoomed in. Holding a direction accelerates to a maximum speed. Start and end are nonnegative frame indices in the original WAV; start is inclusive and end is exclusive. Green S and red E markers show their positions on the waveform. Press **L** (X) to play; in gated mode, hold it to keep playing. One shot plays through the selected range after release. A recognized SDL gamepad uses the right shoulder and D-pad, south for A, east for B, and west for X. Actual Brick mappings still need verification. Close the window or press Escape to exit.

Loading an audio file from the explorer creates a new Sampler soundmaker. Hold R2 + Up/Down to select a soundmaker across pages. Existing projects with Audio soundmakers remain supported.

To build a drum kit, load an audio file as a Multisampler in the explorer. When a multisampler is selected, the load menu can add the file to that kit or create another multisampler. On a kit's soundmaker menu choose Add sample to load each additional drum file. A multisampler with pads opens to the Multisampler Grid. Use the D-pad to select a pad, A to open its page, and X to audition it. The grid shows every pad, its pitch, and whether it is playing. Press Y to return to the overview or reopen the grid from the overview or an individual pad page. The selection stays on the same pad when switching multisamplers and returning to the grid. Use R2 + Left/Right to cycle from the overview through each pad page and back. Select All pitch on the overview to set every pad to the same pitch. Hold A and press Up/Down on the overview to move the selected pad; its sequencer events move with it across all sequences. Each pad has its own Start, End, and Pitch values. The sequencer shows one named row per pad, and events on different rows can play together. A multisampler supports up to 64 pads and is saved with the project.

To play a sample chromatically, load an audio file and choose New chromatic. The sample is treated as C3; the sequencer has one row for every semitone from C0 through B7, ordered high to low so higher notes are above lower notes. C3 is selected by default at the sample's original pitch. The project stores the sample once and restores all 96 note rows when loaded.

Rename soundmakers from the Soundmaker menu or projects from Save project with the shared QWERTY keyboard. Use the D-pad to move, A to type, Shift to change letter case, Space / _ / - for those characters, and Del or B to erase. Press X to apply or save, and Y to cancel. Names can be up to 32 characters. Confirm soundmaker deletion with A or cancel with B.

In the soundmaker menu, set Voices to Mono or Poly. Poly is the default and lets overlapping triggers play together, up to eight voices. For a Multisampler, the overview page controls whether different samples can play together; each sample page separately controls whether repeated triggers of that sample overlap. For a Sampler, the main page controls voices across chops, and each chop can have its own voice setting.

In the Sampler soundmaker menu, set Sample rate to Original, 24, 12, 8, 6, 4, or 2 kHz (choices above the source rate are hidden). Lower rates hold each sample value for longer, adding the stepped, lo-fi character of older samplers while keeping pitch and playback length unchanged. The setting is saved with the project.

Sampler pitch is adjustable in semitones from -24 to +24 and changes playback speed as well as pitch. On the main range, Pitch transposes all chops together. On a chop, Pitch offset adjusts that chop relative to the main pitch; new chops start at a 0-semitone offset. Press X to start the selected range from its beginning, then press X again to stop. The blue waveform playhead follows the active sample voice while it plays. Samplers with chops open on the Chop Grid: use the D-pad to choose a chop, A to open its sampler page, and X to audition it. Press Y to switch between the grid and the main sampler page. The selected chop stays highlighted when switching soundmakers and returning to the grid. The grid has 8 columns and displays up to 64 chops at once.

Each soundmaker has a Gain parameter from -60 to +12 dB. Sampler ranges and individual chops, plus each multisampler or chromatic pad, keep their own gain. Edit Gain with Left/Right for 1 dB steps or Up/Down for 10 dB steps; older projects load at 0 dB.

Choose Time Stretch in the soundmaker menu to configure the selected soundmaker, sampler range, chop, or multisampler pad. Set Mode to Off, Percentage, or Beats. Percentage sets the duration from 25% to 400% of the selected range's original length. Beats mode has separate Bars and Beats fields for a custom duration up to 4 bars at the sequencer tempo. Choose Varispeed, WSOLA, or OLA as the algorithm. Varispeed changes pitch with playback speed; WSOLA overlaps short grains and aligns them against the audio to change duration while preserving pitch; OLA overlaps fixed-position grains without alignment. In Percentage mode, Left/Right changes by 1% and Up/Down by 10%; in Beats mode, the arrow keys adjust the selected field. Press X to preview and B to return. A Sampler's main-range stretch applies to the whole chopped sample, with each chop taking its proportional share of that duration; for example, four equal chops of a one-bar sample each play for one beat. Editing a chop's Mode switches to per-chop stretch and turns off main-range stretch. Enabling main-range stretch clears per-chop stretch modes. Stretch settings are saved in projects, and older project files load with their stretch lengths preserved.

Choose Chop in the sampler menu while on the main range. Equal divides the selected range evenly; Transient places cuts at strong rises in audio level. Their waveform preview updates as you change the method or region count. Transient detection falls back to equal divisions when it cannot find enough onsets. Lazy opens a listening editor: press X to play or pause, use Left/Right to seek and Up/Down to seek faster, and L1/L2 to zoom around the playhead. Select opens the Lazy Chop menu. Chop chooses a chop number, including the selected range's start as chop 1; Start is a frame value that can be adjusted with Left/Right for fine steps and Up/Down for coarse steps. In the editor, use Select to choose a chop; A adds a new start at the playhead, and R2 + X removes the selected chop. Change an existing start through the Start field in the Lazy Chop menu. Press B to return to the Chop page with a draft preview, then choose Apply chops to commit it. Select an individual chop with R2 + Left/Right, then choose Delete chop from its soundmaker menu and confirm. Choose Delete all chops from the soundmaker menu to remove every chop. Re-chopping or deleting chops clears that soundmaker's sequences. The count is limited to 64 and to the number of frames in the selected range. Link chops is on by default; change it from the sampler menu.

The main waveform shows chop boundaries in yellow. Opening a chop shows its number in the header and fits its range in the waveform with padding where available. The main page remains to the left of chop 1 and plays or edits the whole selected range. On a chop, open the sampler menu and choose Extract chop to create a new Sampler containing just that chop; it keeps the current track routing. Choose Bounce to new soundmaker to render the current sample, chop, or active multisampler / chromatic pad into a new Sampler, Multisampler, or Chromatic soundmaker. Bounce can include the routed track and master effects, and the new soundmaker stays on the same track.

On the Sampler main range, choose Select chops from the soundmaker menu to batch edit a subset. Use Left/Right to move through chops and A to toggle one. Tap Select for Select all, Clear selection, or Done; Y also toggles all chops. Press B to leave the selection page; the selection stays active, appears on the waveform, and is listed on the Sampler page. To edit the selected chops, choose Time Stretch from the Sampler menu; the menu shows how many chops are selected. Settings marked Mixed differ among them. Edit the fields you want to change, then choose Apply to N chops. Only edited fields are applied. Press B to cancel and restore the original settings. With no chops selected, Time Stretch edits the current range as before.

Choose Cherry Pick from the soundmaker menu to mark interesting regions in the source audio. Press X to play or pause, Left/Right to seek while hearing a fast preview, and Up/Down to seek faster. A marks a start and then an end. B stops playback and returns the playhead to where playback began. Select opens the region menu below the waveform. Completed regions are shaded, and the selected region is highlighted. Hold R2 and press Left/Right to jump among region starts. In the region menu, choose Delete region to remove the selected region. Set Output to Grouped Samplers to make one Sampler soundmaker per region, or Chops to replace the chops on the current Sampler with the marked regions. Chops output is available from the Sampler's main range. Grouped Samplers from one Cherry Pick session share a numbered group. Choose Exit Cherry Pick to open the exit confirmation.

Samplers created by one Cherry Pick session are automatically assigned to the same numbered group. On a sampler's soundmaker menu, edit Group to assign it to None or step through group numbers; choosing an unused number creates a new group. On samplers without chops, press Y (semicolon on the keyboard) on the soundmaker page to toggle between editing one sampler and its whole group. On samplers with chops, Y toggles between the main sampler page and the Chop Grid. Group edits copy pitch, playback mode, and track changes across group members. Start and End, chop count, chop boundaries, and chop linking can only be edited in single-sampler mode. Press Y again to return to editing one sampler. Group assignments are saved with the project.

In Cherry Pick, press Select to open the region menu below the waveform. The Region row selects which region is being edited; Start and End each have one row for that region. Press A to edit a value, use Left/Right for fine adjustment and Up/Down for coarse adjustment, then press A or B to finish. Edit Output with Left/Right to choose Grouped Samplers or Chops. Boundary edits preview the audio. Press B again to close the menu. Choose Create Samplers or Apply Chops to finish; Apply Chops replaces the current Sampler's chop list and clears its sequences. Chops are limited to 64 regions. On the Sampler page, editing Start or End also previews the audio around the adjusted boundary.

Open the sequencer with R1 + Up. It loops one to 128 4/4 bars on a 128th-note grid, initially four bars at 88 BPM. Tap Select, choose a setting with Up/Down, then press A to edit it. Use Left/Right for fine BPM and bar changes; press and hold to repeat. Use Up/Down for larger 10-step changes to BPM and bars. Choose New sequence to create an empty sequence. Hold R2 and press Left/Right to switch sequences for the selected soundmaker. Sequences share that soundmaker's tempo and loop length. Press A or B to finish editing; B again closes the menu. Events past the loop end remain editable and are preserved when the length changes; the area outside the loop is shaded. Use the D-pad to move the cursor; press and hold A while moving right or left to set a new event's length, or up and down to move it between rows, then release A to finish. Hold A while the cursor is over an existing event and move the D-pad to move it; release A without moving to delete it. Press Y to enter marquee mode; D-pad movement changes the selection area and the cursor outline is hidden; notes overlapping the area are selected, except notes starting on its right edge. Hold A and move the D-pad to move selected events while keeping marquee mode open. Press X to delete the selected events and exit marquee mode. Press B to exit marquee mode and clear the selection, returning the cursor to the marquee origin, or press Y to copy the overlapping notes, return the cursor to the origin, and exit. R2 + Y pastes copied events at the cursor. Moves that overlap an unselected event or leave the sequence bounds are blocked; paste skips events that do not fit or would overlap. R2 + X toggles Free snap mode. Events cannot overlap on the same row. L1 zooms out and L2 zooms in; bright vertical lines mark bars and dim lines mark beats. Press Start (. on the keyboard) on any page to start or stop and restart at the beginning. Audio has one row; the Sampler has one row per chop, or one row for its main range when it has no chops. In gated mode, an event plays until its length ends, the loop wraps, or the sample finishes. In one-shot mode, it plays through the sample range, even across a loop boundary. Mono mode retriggers the soundmaker so the last row wins when events coincide; Poly mode mixes overlapping rows up to the eight-voice limit. Loading an audio file clears that soundmaker's sequences and stops it; re-chopping clears its sequences.

The sequencer menu also offers Snap: Free (128th-note resolution), 1/32, 1/16, 1/8, 1/4, 1/2, or one bar; it starts at 1/16. R2 + X toggles between Free and the last selected grid option. Snap controls cursor movement and the start and length of new events; existing events are unchanged when the setting changes. Press R2 + B to undo the previous sequencer edit; only one edit can be undone. Choose Free to reach events between coarser grid lines. With no selection, press X to audition the selected row's sound or chop. Set X audition to Play/Stop to toggle playback, One shot to retrigger and play to the end, or Gated to play while X is held. The blue sequencer playhead marks the current step while playing; it is shown when the step is in the visible zoomed range.

Tap Select on the Sequencer to manage sequences. Choose Bounce sequence to new soundmaker to render the active sequences across the project through the mixer, then select a Sampler, Multisampler, or Chromatic destination and whether to include effects. The new soundmaker is routed to the selected soundmaker's track. Double length copies the active pattern into the next half and doubles the loop length; Half length removes events in the second half while keeping first-half timing unchanged. An event that crosses the new loop end is shortened to fit. Duplicate sequence creates and selects a copy. To append, choose Append to sequence, use Left/Right to select a destination other than the active source, then press A; the source stays intact. Length changes are limited to 128 bars, and doubling or appending is skipped if events overlap or exceed the available sequence space. Delete sequence removes the active sequence after confirmation, and each soundmaker keeps at least one sequence.

Open the Mixer with R1 + Right. Projects start with one track; tap Select on the Mixer page and choose Add track to add up to 64. Choose Delete track to remove the selected track after confirming; soundmakers routed to it move to track 1, and the mixer keeps at least one track. Left/Right selects a track or the master bus. Press A to edit its gain, then Left/Right adjusts it by 1 dB and Up/Down by 10 dB from -60 to +12 dB; press A or B to finish. Hold R2 and press A to toggle solo or B to toggle mute for the selected track. Track labels indicate active solo (S) and mute (M) states. Solo silences other tracks; the master bus has no Solo control. Press X to open the selected bus's four effect slots. Choose a slot, then select Limiter, Compressor, 3-Band EQ, Sidechain, Drive, Clipper, Maximizer, or None to clear it. Tap Y on a slot to bypass or enable its effect; hold A and press Up/Down to move the selected effect in the chain. Press X on an effect slot to open its page. The Limiter page provides Pre-gain from -24 to +24 dB and input, reduction, and output meters. The Compressor page puts Pre-gain before the compressor and Post-gain after it; edit Threshold (-60 to 0 dB), Ratio (1:1 to 20:1), Attack (1 to 100 ms), and Release (10 to 1000 ms) between them. The Compressor meters show the signal after pre-gain, compressor gain reduction, and the signal after post-gain. The Clipper page provides Input gain (-24 to +24 dB), a Ceiling (-24 to 0 dBFS, default -1 dBFS), and Output gain (-24 to +24 dB). Its meters show the input peak, clipping reduction, and output peak. The Maximizer page provides Threshold (-40 to 0 dB, default -20 dB), Ceiling (-20 to 0 dBFS, default -5 dBFS), Hard or Soft knee, Make-up gain (0 to +24 dB), and Release (10 ms to 10 s, default 316 ms), with stereo-linked gain reduction and input, reduction, and output meters. Make-up gain boosts the compressed signal before the ceiling catches peaks immediately. Settings are saved in projects; look-ahead and LF Mono controls are not included. The 3-Band EQ page shows Low, Mid, and High gain sliders from -12 to +12 dB with adjustable frequencies; select a band and press A to edit, then Up/Down adjusts gain and Left/Right moves its frequency. All three bands start in Pass. While editing Low or High, press X to cycle Peak, Cut, and Pass; for Mid, X toggles Peak and Pass. Low Cut is a high-pass filter; High Cut is a low-pass filter. Pass bypasses that band. Soundmaker routing is available from the soundmaker menu's Track setting. Multiple soundmakers can share a track. Stereo meters show peak levels after each gain stage. The mixer scrolls through tracks when they do not all fit on screen. Gain, mute, solo, and effect settings are saved with the project.

Hold Select and choose Save project in the global menu. New projects start with a random two-word name from `words/adjectives.txt` and `words/nouns.txt` in the working directory; loaded projects retain their name. Use Left/Right to choose a character, Up/Down to jump through the character list, A to append, B to erase, X to save, and Y to return. The name is limited to 32 letters, digits, spaces, hyphens, or underscores. Saving writes `projects/<name>.samplerboy` under the working directory and replaces a project with the same name. Each save keeps the previous version in a `.bak` file. When opening a project, Samplerboy restores a complete interrupted save from `.tmp`, or tries the `.bak` file if the main project is unreadable. The save screen reports success or an error. Open a `.samplerboy` file in the file explorer to load it. Projects embed every soundmaker audio file, its type and settings, its track assignment, track gains, mutes and solos, the selected soundmaker, and master gain and mute, so the original source audio is no longer needed. Older single-soundmaker projects remain supported. Embedded audio is limited to 1 GiB. Older projects still reference their original WAV; load and save them again to embed it. A missing or invalid audio file or project leaves the current soundmaker unchanged. Transport and interface settings are not saved.

Run the headless simulator tests with:

```sh
task test
```

## Build and install on the TrimUI Brick

For first-time setup of the Ubuntu ARM64 root filesystem and chroot, see the
[Brick chroot guide](docs/brick-chroot.md).

The verified build uses the Ubuntu ARM64 chroot under WSL. From WSL, enter the project directory and run the helper. It binds the project into the chroot and opens a shell at `/mnt/samplerboy`:

```sh
cd /mnt/c/Users/Matti/localdocs/projects/samplerboy
bash enter-brick-chroot.sh
cd /mnt/samplerboy
```

The helper expects the rootfs at `~/brick-arm64/rootfs`. Pass a different rootfs path as its first argument if needed.

Install the build dependencies in the chroot once:

```sh
apt update
apt install -y cmake ninja-build libsdl2-dev libsdl2-gfx-dev
```

Then build the ARM64 executable:

```sh
task build-brick-arm64
```

or

```sh
cmake -S . -B build/brick-arm64-sdl2 -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
cmake --build build/brick-arm64-sdl2 --target samplerboy
readelf -d build/brick-arm64-sdl2/samplerboy | grep NEEDED
```

The output binary is `build/brick-arm64-sdl2/samplerboy`. The `NEEDED` list should include `libSDL2-2.0.so.0` and `libSDL2_gfx-1.0.so.0`, with no direct X11 or Wayland libraries. CMake prefers the shared SDL2 target so the Brick uses Knulli's SDL2 runtime instead of pulling in the Ubuntu chroot's desktop backends. The ARM64 build does not require Task; `task build-brick-arm64` is also available if Go Task is installed in the chroot.

From Windows PowerShell in the project directory, deploy the binary and `words` directory, set the executable bit, and check linked libraries. Pass the Brick's SSH address as `BRICK_IP`:

```powershell
task deploy-brick BRICK_IP=192.168.1.42
```

Check that the `ldd` output reports no `not found` libraries, then launch Samplerboy from the Knulli Ports menu using the existing launcher. Startup and SDL2 graphics were confirmed on a TrimUI Brick running KNULLI Gladiator II 2025/08/12. Hardware control mappings and long-duration audio behavior still need separate device checks. Compressed audio import requires FFmpeg on the Brick's `PATH`.

The task uses `scp` and `ssh`, so those commands must be available on Windows. It deploys the existing ARM64 build; build it first with `task build-brick-arm64` from the chroot.

## Development tasks

With [Task](https://taskfile.dev/) installed, run `task` to list the available commands. Task loads optional local settings from the ignored `.env` file; copy `.env.example` for the Windows vcpkg path. Linux desktop builds use `build/`; Windows desktop builds use `build/windows`. Set `BUILD_DIR` to choose another path. Brick builds use `build/brick` and `build/brick-arm64-sdl2`, and accept `BRICK_BUILD_DIR` or `BRICK_ARM64_BUILD_DIR` overrides.

On Linux, install CMake, a C++ compiler, SDL2, SDL2_gfx, and clang-format. On Arch Linux:

```sh
sudo pacman -S --needed base-devel cmake ninja sdl2-compat sdl2_gfx clang
```

On Ubuntu or Debian:

```sh
sudo apt install cmake g++ libsdl2-dev libsdl2-gfx-dev clang-format
```

Run `task build`, `task test`, or `task run` to configure and build; `task clean` removes generated outputs through CMake, and `task rebuild` cleans and builds again. The default configuration is Debug; pass `CONFIG=Release` (for example, `task test CONFIG=Release`) to use another configuration. `task format` formats C and C++ files in `src` and `tests` using the root `.clang-format` configuration. On Linux, `task build-brick-arm64` builds the Brick executable, while `task deploy-brick BRICK_IP=192.168.1.42` copies it to the device and checks its linked libraries.
