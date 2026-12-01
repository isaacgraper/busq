# Building

## Requirements

- CMake 3.25 or newer
- A C++20 compiler (MSVC 19.40+, GCC 13+, or Clang 16+)
- vcpkg, used in manifest mode

`vcpkg.json` pins the third-party dependencies: CLI11, doctest, nlohmann-json,
and yaml-cpp.

## Windows

The `windows-x64` preset generates a Visual Studio 2026 solution for x64 and
builds a debug binary.

```powershell
$env:VCPKG_ROOT = "C:\Users\you\Tools\vcpkg"
cmake --preset windows-x64
cmake --build --preset windows-x64
ctest --preset windows-x64
```

The executable is written to `build/windows-x64/Debug/busq.exe`.

### The vcpkg bundled with Visual Studio

Visual Studio ships a read-only vcpkg under `VC\vcpkg`. The snapshot bundled with
VS 18 predates the VS 18 toolset and fails during compiler detection with:

```text
Unable to find a valid Visual Studio instance
```

Use a standalone vcpkg instead:

```powershell
git clone --depth 1 https://github.com/microsoft/vcpkg C:\Users\you\Tools\vcpkg
C:\Users\you\Tools\vcpkg\bootstrap-vcpkg.bat -disableMetrics
$env:VCPKG_ROOT = "C:\Users\you\Tools\vcpkg"
```

The manifest pins `builtin-baseline`, so vcpkg fetches the matching registry
revision automatically.

The preset resolves the toolchain as `$env{VCPKG_ROOT}/...` at configure time.
If you change `VCPKG_ROOT` afterwards, delete `build/` so CMake does not reuse
the cached toolchain path.

## Other platforms

No presets ship for other platforms yet. Configure with the vcpkg toolchain
file directly:

```bash
cmake -B build -S . \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake"
cmake --build build
ctest --test-dir build
```

## Tests

Tests use doctest and are registered with CTest. Pass
`-DBUSQ_BUILD_TESTS=OFF` to configure without them.
