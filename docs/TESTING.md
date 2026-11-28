# Testing

## The built-in `-DEBD_TEST` harness

`source/test.c` is compiled in only when `EBD_TEST` is defined. It has two
parts:

1. **`testLogic()`** — a set of in-process assertions (via a `CHECK()`
   macro) against pure gameplay logic: reputation clamping at ±100,
   reputation-tiered dialogue line counts, the cap on reputation gained
   from killing gang members (so it can't be farmed), and more. It prints
   `PASS`/`FAIL` per check to stdout, keeps a running failure count, and
   never aborts early — the whole suite always runs, and the program
   prints a final `==== logic: N failure(s)` summary.

2. **`testStep()`** — called once per frame from `app_main.c`'s main loop.
   It drives a scripted "tour" through the entire game by frame number:
   teleporting the player, forcing specific weather/time-of-day/
   reputation/wanted-level states, triggering missions, heists and the
   ending cutscene, entering/exiting cars, opening every shop and modal
   screen, and resizing the window — calling raylib's `TakeScreenshot()`
   at scripted points to produce numbered reference images
   (`00_title.png` through `32_end_screen.png`). It finishes by printing
   `==== tour finished, N logic failure(s)` and transitioning to the end
   screen.

### Building and running it

```sh
gcc -DEBD_TEST source/main.c -o ebd_test -lraylib -lm
./ebd_test
```

This opens a real window and plays through the whole scripted tour in a
few seconds (it runs at normal frame rate, just with inputs/state forced
by the harness instead of read from the keyboard/mouse). Screenshots are
written to the working directory you run it from.

### Running headlessly (CI / no display)

Use a virtual framebuffer such as [Xvfb](https://www.x.org/releases/X11R7.6/doc/man/man1/Xvfb.1.xhtml):

```sh
gcc -DEBD_TEST source/main.c -o ebd_test -lraylib -lm
xvfb-run -a -s "-screen 0 1280x720x24" ./ebd_test
grep "tour finished" <(./ebd_test 2>&1)   # look for "0 logic failure(s)"
```

Exit status is `0` either way (the harness never calls `exit()` on
failure — it logs failures and keeps going so you get the whole report in
one run); check the printed failure count, not the process exit code.

## Refactor verification

When this codebase was split from a single `ebd.c` file into `source/`,
the split was verified rather than just assumed correct:

1. **Textual equivalence**: the reassembled `source/` files, concatenated
   back together, diff byte-for-byte identical to the original single
   file (aside from incidental blank-line whitespace from the split
   points, and later the added documentation comments, which were
   re-verified the same way after being added).
2. **Syntax check**: both the normal build and the `-DEBD_TEST` build were
   compiled with `gcc -fsyntax-only` against the real `raylib.h` (built
   from raylib's own source) with no new warnings or errors beyond what
   the original file already produced.
3. **Build and link**: both the original single-file version and the
   `source/` version were compiled and linked against a from-source
   raylib build, producing byte-identical binary sizes.
4. **Headless execution**: both binaries were run under Xvfb through the
   full `-DEBD_TEST` tour. Logs matched exactly, including
   `0 logic failure(s)` in both.
5. **Screenshot comparison**: the 32 captured screenshots were compared
   pixel-by-pixel between the original and refactored binaries. Early,
   mostly-static screens (title, dialogue, shops, HUD states) matched to
   within ~1% pixel difference — consistent with ordinary anti-aliasing/
   font-rendering noise. Later, simulation-heavy screenshots (car chases,
   wanted-level combat, particle-heavy scenes) showed larger differences —
   but running the **unmodified original binary against itself twice**
   reproduced the same magnitude of divergence at the same screenshots.
   That confirmed the divergence comes from the game's own real-time,
   wall-clock-dependent simulation (frame-timing-sensitive physics/AI/
   particles under software rendering), not from the file reorganization.

If you want to repeat this verification after making further changes, the
same approach works: build both versions against the same raylib, run
both under `-DEBD_TEST`, diff the stdout logs, and compare the early
(static) screenshots pixel-by-pixel — expect near-exact matches there,
and treat large differences in the later (simulation-heavy) screenshots
as inconclusive on their own unless they also show up comparing a binary
against a second run of itself.
