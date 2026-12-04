# Samplerboy

A small SDL3 application, intended as a starting point for a TrimUI Brick sampler. It currently shows placeholder Soundmaker, Sequencer, and Effects / Mixer pages.

See [ARCHITECTURE.md](ARCHITECTURE.md) for the planned application structure, screens, audio engine, simulation, and open design decisions.

## Desktop build on Windows

Install CMake and the Visual Studio Build Tools with the **Desktop development with C++** workload (including the MSVC compiler and Windows SDK). Visual Studio Community with the same workload also works. CMake downloads SDL 3.2.10 during the first configure, so an internet connection is needed; a separate SDL installation is not required.

From PowerShell, in this directory:

```powershell
cmake -S . -B build
cmake --build build --config Debug
.\build\Debug\samplerboy.exe
```

Hold **E** (simulated R1) and press **Left**, **Up**, or **Right** to open Soundmaker, Sequencer, or Effects / Mixer respectively. A recognized SDL gamepad can use its right shoulder and D-pad. Actual Brick mappings still need verification. Close the window or press Escape to exit.

Run the headless simulator input tests with:

```powershell
ctest --test-dir build -C Debug --output-on-failure
```

These commands build a Windows desktop executable; running on the Brick will require a separate ARM Linux cross-compilation and Knulli deployment setup.

## Development tasks

With [Task](https://taskfile.dev/) installed, run `task` to list the available commands. Use `task build`, `task test`, or `task run` to configure and build as needed; `task clean` removes generated build outputs through CMake, and `task rebuild` cleans and builds again. The tasks default to the Windows Visual Studio Debug configuration; pass `CONFIG=Release` (for example, `task test CONFIG=Release`) to use another configuration. The run task uses the Visual Studio build output layout.

Install clang-format and run `task format` to format the C and C++ files in `src` and `tests` using the root `.clang-format` configuration.
