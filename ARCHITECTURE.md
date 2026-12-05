# Samplerboy architecture plan

This document describes the proposed direction. The current program has Audio and Sampler soundmakers, a file explorer, a basic looping sequencer, project save/load, and a mixer with track and master gain. Effects remain planned. Audio imports support WAV directly and MP3, MP4, M4A, and WebM through an FFmpeg command-line conversion to a temporary WAV.

## Goals

- Build a self-contained sampler and music-making application for the TrimUI Brick running Knulli, using C++, SDL2, and CMake.
- Provide a minimal interface made of screens that are easy to add and change by hand. Use concise comments where they clarify intent or a non-obvious constraint.
- Support projects, multiple kinds of sound-producing objects, reorderable effect chains, and a sequencer organized by sound producer, inspired by FL Studio's arrangement view.
- Support desktop development, an interactive simulator, and headless integration tests. Validate latency, hardware input, and compatibility on the Brick.

## Proposed structure

Private data members use a leading underscore followed by a lowercase name, such as `_page`. Avoid leading underscores for names at global namespace scope, and avoid double underscores and underscore-uppercase names, which C++ reserves.

```text
Physical controls / desktop keyboard        SDL display
                |                              ^
           Input mapping --> navigation --> screens
                                |              |
                                v              v
                         application commands / state
                           |               |
                     project storage    audio engine
                           |               |
                      project files    SDL audio output

Headless tests --> same commands and core --> in-memory audio / test storage
```

Keep dependencies directed toward the application and domain: the project model and audio rendering should not depend on SDL windows, individual screens, or physical controls. Platform adapters translate SDL events and output to and from the core. Avoid a plugin framework or elaborate abstractions until a concrete second implementation needs them.

Separate distinct responsibilities into their own files when doing so makes the code easier to find, test, or change. Revisit the organization as features grow instead of accumulating unrelated behavior in the main loop or renderer. For example, settings state and its behavior may deserve dedicated files as settings expand; a single small setting does not require a separate module on its own. Prefer focused, useful boundaries over splitting every function into a file.

Suggested modules, which can start as ordinary files and be split as they grow:

- **Domain:** project, sound sources, effects, arrangement, settings, and validation rules.
- **Application:** operations such as opening a project, changing a parameter, reordering effects, and starting playback. This is the shared entry point for screens and integration tests.
- **Audio:** prepare and render sources and effects, schedule events against an audio clock, and mix output. Keep rendering independent of the device backend.
- **UI:** screens, menu components, editing controls, and navigation. Screens present application state and dispatch operations rather than owning project data.
- **Platform:** SDL window, drawing, input, audio device, and filesystem adapters; desktop simulator mappings live here too.
- **Persistence:** project serialization, migration, and asset resolution, outside the real-time audio path.

## Screens and navigation

Use a small screen interface with lifecycle hooks, input handling, update, and rendering as needed. A screen registry maps stable screen IDs to factories or simple constructors. A navigation controller owns the active screen and a back stack for nested menus and editors. Give screens an application context rather than direct ownership of global project state. Add a custom screen by implementing the interface and registering it; avoid requiring edits throughout the application.

The initial shortcuts are R1 + Left for Soundmaker, R1 + Up for Sequencer, R1 + Right for Effects / Mixer, and R1 + Down for File Explorer. The desktop keyboard uses P for R1 and WASD for directions; SDL gamepad shoulder and D-pad events are also supported. A direction must be pressed after R1; key repeats do not switch pages. Focus loss clears held modifiers. Validate actual device button mapping on Knulli.

The soundmaker page's Menu contains Switch soundmaker, which opens an Audio/Sampler chooser; switching copies the current audio into the selected type. Keep this explicit menu interaction instead of a shortcut that can change types accidentally.

As screens gain behavior, translate device buttons and desktop keys into logical actions before delivering them to screens. Support shared defaults and screen-specific overrides, and consume successful chords before ordinary directional actions. Define behavior for unbound chords.

Pressing A on an editable value enters a locked editing mode. While locked, input belongs to the editor rather than page navigation; the user must finish or cancel editing before moving away. Provide a clear visual indication and explicit confirm/cancel behavior. Exact buttons and the treatment of any exceptional shortcuts remain to be decided. For normal navigation, use a screen override when present and otherwise fall back to the default shortcut.

### Standard menu screens

Provide a reusable list screen with selection, scrolling, labels, value display, and optional disabled/help state. A menu item can:

- Open a submenu or another screen when activated.
- Perform an application action when activated.
- Show a value and, after A enters its locked editing mode, change it with left/right or a dedicated editor as appropriate.

Define menu items in straightforward C++ data or small builders, with handlers and value bindings; avoid requiring a new screen class for each ordinary list. Keep model validation in the application/domain layer so all entry points obey it. Screen-local state such as selection and scroll position stays in the UI.

### Values and editors

Use typed value descriptors and reusable editors. Cover signed integers, nonnegative integers, strictly positive integers, signed decimals, nonnegative decimals, strictly positive decimals, strings, booleans, and enumerated choices. Descriptors may specify minimum and maximum bounds, inclusive/exclusive endpoints, step size, display format, and default value. For strictly positive decimals, define a meaningful minimum or validation rule; do not rely on an arbitrary floating-point epsilon. Decide case by case whether out-of-range adjustments clamp or reject, and display validation feedback. Use exact integral types for integer values and a suitable numerical representation for decimals.

String editing needs a controller-friendly on-screen editor and explicit confirm/cancel behavior; desktop keyboard input can supplement it. The same approach can later support paths, names, time values, and other custom types without forcing all editing into a list. Define how values commit or cancel so a modal editor does not leave unintended partial changes.

Provide a controller-friendly file explorer to select and import existing audio files. It should support directory navigation, a clear selection and cancel path, and useful feedback for unreadable or unsupported files. The precise supported formats and asset-copying policy remain open. External audio recording is not an initial requirement.

## Project model

A project owns persistent settings and stable identifiers for its sound sources, their ordered effect chains, arrangement data, and references to audio assets. Use stable IDs rather than pointers or list positions for cross-references so renaming or reordering does not break them. UI selection, open screens, runtime voices, audio buffers, and device handles are runtime state, not required project data.

Save and load via a versioned project format with explicit validation and future migration support. Decide the format and layout when implementing persistence; favor a human-inspectable manifest and separate audio assets if they fit actual needs. Define whether assets are copied into the project or linked externally before implementing import. Detect missing assets and malformed or unsupported versions and report actionable errors; never silently discard unknown or invalid content. Write saves safely, for example to a temporary file followed by replacement where supported, and preserve the previous valid save on failure. Confirm platform-specific replacement semantics. Loading, decoding, and saving occur away from the audio callback.

## Sound sources and effects

Use **soundmaker** in the UI. Audio and Sampler are distinct types with their own files and tests; shared playback behavior can be reused. Both load WAV files and compressed MP3, MP4, M4A, and WebM files through FFmpeg, and support start, end, and gated or one-shot playback. The Sampler can divide its selected main range into equal regions, show their boundaries, and navigate from the main page to individual chops with R2 + Left/Right. A chop's range can be edited independently. Choosing a new chop count applies on confirmation; cancel restores the applied count, and holding a direction repeats integer adjustments.

The planned project model gives each soundmaker a stable ID, type, editable parameters, and rendering implementation. An instrument/synth is also planned. Soundmakers expose their own sequencer rows and event semantics; do not assume every type accepts notes, streams files, or generates audio in the same way.

Use a type registry or similarly simple factory for built-in sources, with per-type default state, validation, serialization, and editor creation where needed. Keep type-specific data explicit. New types should not require changing the sequencer's core scheduling logic. Start with built-in C++ types; dynamically loaded third-party plugins are not a requirement.

Each source can have an ordered chain of effects. Each effect has a type, parameters, persistent state, and a processing implementation. A shared effect registry can provide creation and editing, analogous to source types. Reordering changes the processing order and is saved with the project. Define bypass and deletion behavior as features are added; do not imply a mixing/routing graph, sends, or master effects until designed. Plan safe handoff of parameter and chain changes to audio processing so edits cannot invalidate objects in use.

## Sequencer

Provide a custom sequencer view divided by sound source, inspired by FL Studio. Time runs horizontally; the vertical rows within each source depend on its type. Edit individual notes and audio events directly in the initial version:

- **Sampler:** one row per chop, with events triggering the selected chop.
- **Instrument/synth:** rows represent different notes, with events triggering those notes.
- **Audio:** one row containing events that specify when playback starts.

Allow each source type to describe its rows and supported events so additional source types can be added without hard-coding every type into the screen or scheduler. Keep events associated with stable source and row identifiers. The exact event properties, note duration, sample playback behavior, and handling of deleted chops remain to be designed. The view should support navigation and editing using the Brick's controls, with scrolling and zoom as needed. Separate sequencer data and transport from drawing and input so the same scheduling can be tested headlessly.

Represent musical time independently from screen coordinates; define tempo, beat positions, and conversion to sample frames in the transport. Schedule events against the audio timeline, not UI frame timing. Keep source references stable if sources are reordered or renamed. Pattern clips and a separate song mode are possible future additions, not initial requirements; avoid designing the first sequencer around clips. The first editing operations beyond placing individual events remain open.

## Audio and concurrency

The SDL audio backend supplies output buffers to a core renderer. The core mixes active sources and their ordered effects; its rendering path can also write to an in-memory test buffer. Keep file access, decoding, allocations, blocking locks, and UI work off the time-sensitive audio path. Prepare samples, effect instances, and other resources ahead of use, and use a bounded, well-defined command or snapshot handoff at safe boundaries. Define ownership and lifetime across threads before implementing live editing; do not mutate data in use by the audio thread.

Aim for responsive playback, but treat buffer sizing, actual latency, available audio backends, memory use, and achievable polyphony as measurements to make on the Brick. Don't promise real-time guarantees from the desktop simulator.

## Simulation and tests

- **Interactive desktop simulator:** run the SDL UI and core on a desktop, mapping keyboard controls to the same logical actions as the Brick. Make mappings visible and editable. It is a development aid, not an emulator of Knulli hardware or timing.
- **Headless integration tests:** use application commands, deterministic input events, a controllable transport/clock, in-memory audio output, and temporary project storage. Run without a window, physical audio device, or Brick, using CMake/CTest.
- **Representative scenarios as features arrive:** import a known sample through the file explorer and trigger it; compare rendered output within an appropriate tolerance; change and reorder effects and verify observable output; save and reload a project and verify references and ordering; exercise default and overridden shortcuts, locked editing, validation, and chord consumption; schedule source-specific events across audio buffer boundaries.
- **Target checks:** verify launch and exit, controller mappings and chords, display, audio routing and latency, performance under realistic loads, and save/load on Knulli. Desktop success alone is not device validation.

## Incremental implementation

1. Resolve the current SDL dependency download and establish a repeatable desktop build. Verify a minimal launch on Knulli early; cross-compilation, runtime libraries, graphics backend, and launcher are not yet established.
2. Introduce logical input, a screen controller, a basic menu, keyboard simulation, and headless navigation tests. Keep the existing hello world runnable throughout.
3. Add a minimal project model and versioned persistence, with save/load integration tests.
4. Add one simple sample-playing source, an offline renderer and SDL audio adapter. Test triggering and output, then measure device latency.
5. Add one effect and reorderable chains, followed by additional source and effect types as needed.
6. Introduce transport and source-specific event data, then the sequencer screen and direct event editing. Consider pattern clips only for a future song mode.

These are milestones, not a commitment to every product feature or a rigid delivery order. Choose the smallest useful slice at each step and adjust the design based on actual device behavior.

## Open decisions

- What are the desired default shortcut bindings, editing confirm/cancel buttons, and back behavior? Are any shortcuts allowed while editing is locked?
- What properties should sampler, instrument, and audio events expose, and what happens to events when a chop is removed? What synth capabilities matter first?
- Which audio file formats should the explorer initially support?
- How should projects handle sample assets: copy them into a project, link to shared files, or offer both?
- What are the initial scope and limits for polyphony, simultaneous effects, tempo, sample duration, and project size?
