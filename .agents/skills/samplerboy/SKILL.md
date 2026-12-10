---
name: samplerboy
description: Develop and maintain Samplerboy, the C++ and SDL3 sampler intended for the TrimUI Brick running Knulli.
---

# Samplerboy

Build a self-contained sampler for the TrimUI Brick running Knulli. It has separate WAV Audio and Sampler soundmakers; recording inputs and device deployment are not implemented. Treat proposed features as suggestions, not requirements.

- Keep Audio and Sampler as distinct soundmaker types with separate files and tests; share playback where useful. Switch via the soundmaker menu without unloading the WAV. Sampler has a main range and equal-sized chops, navigated with R2 + Left/Right. See README.md for controls.
- Preserve compatibility when project files evolve by defaulting or migrating new fields so older projects still load.
- Use the existing C++/SDL3/CMake stack unless asked otherwise. Keep the audio engine independent of SDL UI where practical so other backends remain possible.
- Design for the Brick's small screen, D-pad, face buttons, and shoulders. Verify button mappings on-device.
- Select behavior: tap Select to open the current page's menu; hold Select for half a second to open the global page navigation menu. Put page-specific actions in the tap-Select menu, not the global menu.
- Confirm before deleting tracks, soundmakers, or sequences; afterward preserve valid routing and selection.
- Settings: Up/Down selects, A edits, Left/Right changes the value, and A or B finishes. Show edit state and relevant hints consistently. For fields with more than two values, Left/Right adjust finely and Up/Down coarsely while editing; otherwise Up/Down selects.
- Show button prompts only when Show controls is enabled, consistently across pages, menus, and overlays.
- Repeat held controls for useful continuous actions (such as adjustments or option navigation), with a comfortable delay/rate. Do not repeat one-shot or toggle actions.
- Prioritize responsive triggering and stable playback. Keep file I/O, allocations, and blocking work out of time-sensitive audio processing; measure on the target before claiming real-time performance.
- Desktop builds help development but do not prove Knulli compatibility. Validate the ARM toolchain, SDL backends, launcher, deployment, mappings, latency, stability, graphics, and performance on the Brick when available.
- After C/C++ changes, run `task format` with the root `.clang-format`. Check README and CMake for build instructions/dependencies; report missing tools and distinguish unavailable or failed checks from passing ones.

## Simulation and testing

- Add focused tests for meaningful behavior and risk, especially state, persistence, and audio; run relevant tests before reporting completion. Trivial changes need no tests.
- Keep playback, sequencing, and project state usable without hardware or an SDL window. Separate platform input/output from core behavior so tests can simulate controls and capture rendered audio in memory.
- Add headless desktop integration tests through the CMake test workflow as features warrant—for example, load a sample, trigger a pad through the app command path, and check deterministic audio output. Cover state and persistence workflows too.
- As the interface develops, support an SDL desktop simulator with explicit keyboard-to-Brick mappings; validate real mappings separately on-device. Simulation cannot establish target compatibility, latency, stability, or performance.
