---
name: samplerboy
description: Develop and maintain Samplerboy, the C++ and SDL3 sampler intended for the TrimUI Brick running Knulli.
---

# Samplerboy

Build a self-contained sampler for the TrimUI Brick running Knulli. The application includes separate WAV Audio and Sampler soundmakers; recording inputs and device deployment are not yet implemented. Avoid treating proposed features as established requirements.

- Treat Audio and Sampler as distinct soundmaker types, with their own files and tests; share playback behavior where useful. Switch types through the soundmaker menu and retain the loaded WAV when switching. The Sampler has a main range and equal-sized chops, navigated with R2 + Left/Right. See README.md for current controls.
- Keep project file loading backward compatible: when the project format evolves, continue loading existing saved projects by supplying defaults or migrations for new fields instead of making older files unreadable.
- Use the existing C++/SDL3/CMake stack unless the user requests a change. Keep the audio engine independent of the SDL user interface where practical, leaving room for other audio backends.
- Design interactions for the Brick's small screen, D-pad, face buttons, and shoulder buttons. Verify actual mappings on the device rather than assuming them.
- Select behavior: tap Select to open the current page's menu; hold Select for half a second to open the global page navigation menu. Put page-specific actions in the tap-Select menu, not the global menu.
- Require confirmation before deleting tracks, soundmakers, or sequences, and preserve valid routing and selection state afterward.
- Menu settings use the standard edit interaction: select with Up/Down, press A to edit, use Left/Right to change the value, and press A or B to finish. Show the edit state and matching control hints consistently with existing settings.
- Only show control hints and button prompts when the Show controls setting is enabled; apply this consistently across pages, menus, and overlays.
- For editable fields with more than two possible values, Left/Right make fine adjustments and Up/Down make larger adjustments, following the existing Start/End adjustment behavior. Keep Up/Down selection behavior when the field is not being edited.
- Support holding a control to repeat its action where repetition is useful, such as continuous adjustments or moving through options; choose a comfortable repeat delay and rate. Do not repeat one-shot or toggle actions where holding would cause surprising results.
- For audio work, prioritize responsive triggering and stable playback. Avoid file I/O, allocations, and blocking operations in time-sensitive audio processing; measure latency and behavior on the target before claiming real-time performance.
- Develop and verify on desktop when useful, but do not present a desktop build as proof of Knulli compatibility. The ARM Linux toolchain, SDL graphics and audio backends, launcher, and deployment still need device validation.
- After changing C or C++ files, run `task format` using the root `.clang-format` configuration; report if formatting cannot run.
- Check the current README and CMake configuration for build instructions and dependencies. Report missing tools and distinguish failed or unavailable checks from successful tests.

## Simulation and integration testing

- Add or update focused automated tests when the behavior or risk makes them useful; cover meaningful state, persistence, and audio paths, and run the relevant tests before reporting completion. Skip tests for trivial changes that have no meaningful failure mode.
- As sampler features are implemented, keep playback, sequencing, and project state usable independently of physical hardware and the SDL window. Separate platform input and audio output from core behavior so tests can supply simulated controls and capture rendered audio in memory.
- Add automated integration tests for meaningful end-to-end behavior as features warrant: for example, load a known sample, trigger a pad through the application command path, render audio deterministically, and check the output. Cover state and persistence workflows as they are added. Tests should run headlessly on a desktop without the Brick or a physical audio device, and be runnable through the project's CMake test workflow.
- Support a desktop SDL simulator as the interface develops, mapping keyboard controls to Brick actions. Keep simulated mappings explicit and test actual device mappings separately.
- Simulation does not establish target latency, audio stability, graphics compatibility, hardware input mappings, or performance. Verify those on the Brick when hardware and deployment are available.
