# VisionTrace

Modern C++17 (`vtrace`) development scaffold with strict core/render separation, Modern CMake Presets, vcpkg Manifest dependency management, GoogleTest, MSVC AddressSanitizer, Qt5 OpenGL 3.3 Core Profile, and Tracy Profiler instrumentation.

## Directory Structure

- `core/` — Pure C++17 static library (`vtrace_core`). Zero Qt dependencies (Linux-portable boundary).
- `render/` — Qt5 + OpenGL rendering library (`vtrace_render`), links `vtrace_core`, `Qt5::Widgets`, `Qt5::Gui`.
- `app/` — Minimal executable entry point (`vision_trace`), links `vtrace_render`.
- `tests/` — GoogleTest suite registered with CTest (`vtrace_tests`).

## Prerequisites (Windows MSVC x64)

- Visual Studio 2019 (`>= 16.9`) with **C++ AddressSanitizer** component
- CMake `>= 3.21` & Ninja
- `vcpkg` (Manifest mode: `spdlog`, `gtest`, `tracy`)
- Qt `5.14.2` (`msvc2017_64` 64-bit MSVC kit)

## Local Setup (`CMakeUserPresets.json`)

`CMakePresets.json` is portable and contains no machine-specific paths. Create a git-ignored `CMakeUserPresets.json` in the repository root pointing to your local `vcpkg`, Qt 5.14.2 (`msvc2017_64`), and `ninja` (if not in `PATH`):

```json
{
  "version": 3,
  "configurePresets": [
    {
      "name": "local-base",
      "hidden": true,
      "environment": {
        "VCPKG_ROOT": "D:/path/to/vcpkg"
      },
      "cacheVariables": {
        "CMAKE_PREFIX_PATH": "D:/path/to/Qt5.14.2/5.14.2/msvc2017_64",
        "CMAKE_MAKE_PROGRAM": "D:/path/to/ninja.exe"
      }
    },
    {
      "name": "local-debug",
      "inherits": ["debug", "local-base"],
      "binaryDir": "${sourceDir}/build/debug"
    },
    {
      "name": "local-debug-asan",
      "inherits": ["debug-asan", "local-base"],
      "binaryDir": "${sourceDir}/build/debug-asan"
    },
    {
      "name": "local-relwithdebinfo",
      "inherits": ["relwithdebinfo", "local-base"],
      "binaryDir": "${sourceDir}/build/relwithdebinfo"
    }
  ]
}
```

## Build & Test

Run from an **x64 Native Tools Command Prompt for VS 2019** (or after invoking `vcvars64.bat`):

```powershell
cmake --preset local-debug
cmake --build --preset local-debug
ctest --preset local-debug --output-on-failure
```

Replace `local-debug` with `local-debug-asan` (AddressSanitizer) or `local-relwithdebinfo` (`TRACY_ENABLE`).
