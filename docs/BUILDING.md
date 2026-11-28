# Building

The game compiles as a single translation unit (see
[ARCHITECTURE.md](ARCHITECTURE.md)) via `source/main.c`, which `#include`s
every other file in `source/`. You only ever invoke the compiler on
`source/main.c` itself.

## Dependency: raylib

This project depends on [raylib](https://www.raylib.com/) (zlib/libpng
license). It is not vendored in this repository and must be available on
your system (either installed system-wide so `-lraylib` resolves, or built
from source and pointed at with `-I`/`-L`).

- Linux (Debian/Ubuntu): no official `apt` package at the time of writing;
  the simplest path is building from source:

  ```sh
  git clone --depth 1 https://github.com/raysan5/raylib.git
  cd raylib
  mkdir build && cd build
  cmake -DCMAKE_BUILD_TYPE=Release -DBUILD_EXAMPLES=OFF -DPLATFORM=Desktop ..
  make -j$(nproc)
  # then point the game's build at raylib/src (headers) and
  # raylib/build/raylib (libraylib.a)
  ```

  Build prerequisites for raylib itself on a fresh Debian/Ubuntu system:
  `cmake`, `libasound2-dev`, `libxrandr-dev`, `libxinerama-dev`,
  `libxcursor-dev`, `libxi-dev`, `libgl1-mesa-dev`, `libglu1-mesa-dev`.

- macOS: `brew install raylib`.
- Windows: see raylib's own
  [Windows build instructions](https://github.com/raysan5/raylib/wiki),
  or use MSYS2/w64devkit as raylib's README recommends.

## Build commands

From the repository root:

```sh
# Linux (raylib installed system-wide)
gcc source/main.c -o ebd -lraylib -lm

# Linux (raylib built from source, as above)
gcc source/main.c -o ebd -I/path/to/raylib/src -L/path/to/raylib/build/raylib \
    -lraylib -lm -lpthread -ldl -lrt -lX11

# macOS
gcc source/main.c -o ebd -lraylib -lm -framework IOKit -framework Cocoa -framework OpenGL

# Windows (MinGW)
gcc source/main.c -o ebd.exe -lraylib -lopengl32 -lgdi32 -lwinmm
```

Then run it:

```sh
./ebd
```

## Test build

An automated, headless-friendly test/smoke-test build is available via
`-DEBD_TEST` — see [TESTING.md](TESTING.md) for what it does and how to
run it under a virtual display (e.g. `xvfb-run` on Linux):

```sh
gcc -DEBD_TEST source/main.c -o ebd_test -lraylib -lm
xvfb-run -a ./ebd_test
```

## Notes

- There is no separate `make`/`CMakeLists.txt` for the game itself — a
  single `gcc` invocation is all that's needed, by design (see
  [ARCHITECTURE.md](ARCHITECTURE.md) for why the project intentionally
  stays a unity build).
- Compiler warnings: a couple of pre-existing `-Wformat-truncation`
  warnings from `gcc` appear in `missions.c` and `shop_ui.c` (long
  generated names/dialogue lines being `snprintf`'d into fixed buffers).
  These are cosmetic — the destination buffers are large enough for every
  value the game actually produces — and were present in the original
  single-file source before this reorganization; they're noted here so
  they're not mistaken for something the refactor introduced.
