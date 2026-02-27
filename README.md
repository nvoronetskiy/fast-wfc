# fast-wfc

An implementation of [Wave Function Collapse](https://github.com/mxgmn/WaveFunctionCollapse) with a focus on performance.
It was called fast-wfc because at the time it introduced optimizations improving the execution time by an order of magnitude.

[Rust bindings](https://github.com/rickyhan/fastwfc-rs)

# Requirements

- C++17 compiler
- CMake 3.14+
- [vcpkg](https://vcpkg.io/) (manifest mode) for dependencies: rapidxml, stb, catch2

# Build

```bash
# Set VCPKG_ROOT if vcpkg is not in PATH
# export VCPKG_ROOT=/path/to/vcpkg   # Linux/macOS
# set VCPKG_ROOT=C:\path\to\vcpkg    # Windows

git clone https://github.com/math-fehr/fast-wfc && cd fast-wfc
cmake --preset windows-vcpkg   # or linux-vcpkg
cmake --build build
```

Or manually with toolchain:

```bash
cmake -B build -DCMAKE_TOOLCHAIN_FILE=$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake
cmake --build build
```

# Run the demo

```bash
./build/bin/wfc_demo
```

Run from the project root; the demo reads `example/samples.xml` and writes outputs to `example/results`.

# Run tests

```bash
ctest --test-dir build
```

# Third-party libraries (vcpkg)

Dependencies are managed via `vcpkg.json` (manifest mode):

- [rapidxml](https://vcpkg.io/package/rapidxml)
- [stb](https://vcpkg.io/package/stb)
- [catch2](https://vcpkg.io/package/catch2) (tests only)

# Image samples

The image samples come from [https://github.com/mxgmn/WaveFunctionCollapse](https://github.com/mxgmn/WaveFunctionCollapse)

# Licence 

Copyright (c) 2018-2019 Mathieu Fehr and Nathanaëlle Courant.

MIT License, see `LICENSE` for further details.
