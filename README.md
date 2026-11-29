# Ensured by Daylight

A top-down, open-world crime sandbox written in C with [raylib](https://www.raylib.com/).
Everything is procedural and seed-driven: the city layout, traffic, pedestrians,
dialogue, the weapon economy, and the entire story campaign (character names,
targets, locations, and plot twists) are all generated from a single 32-bit
world seed. Two seeds the same number, you get the same game.

There are no external art or audio assets. Buildings, roads, cars and
pedestrians are drawn from primitive shapes; every sound effect and the
background music are synthesised at startup from raw oscillators and filtered
noise.

## Features

- A procedurally generated city (roads, blocks, buildings, parks, water) that
  regenerates deterministically from a seed.
- A 24-chapter procedural story campaign with named characters and a rotating
  cast of mission types (go-to, steal a car, deliver, arson, assassination,
  escape, survive, timed objectives, stealth, escort, rig/plant, stakeout).
- A reputation system that shades prices, dialogue, and mission rewards.
- A police "wanted level" / heat system with roadblocks, spike strips, and a
  pursuit helicopter.
- Multi-stage heists inside real building interiors, with a hired crew that
  follows and fights alongside you.
- Side jobs, a taxi service, a weapon shop and pharmacy, weather (rain/fog),
  a day/night cycle, and a title-screen character customiser.
- Fully procedural audio: synthesised SFX plus a generative music sequencer
  whose key, chords and tempo are also derived from the world seed.
- A built-in automated test harness (`-DEBD_TEST`) that drives a scripted
  tour through the game, asserts on core gameplay logic, and captures
  reference screenshots — useful for regression testing and headless CI.
- Discord Rich Presence: a dependency-free status that updates live as
  you play — the title screen, your current chapter and objective, a
  heist phase, a side job, or your wanted level — with no library and no
  network access, just a local connection to a running Discord client.

## Project layout

```
.
├── README.md             <- you are here
├── docs/                 <- in-depth documentation
│   ├── ARCHITECTURE.md   <- how the codebase is organized and why
│   ├── MODULES.md        <- per-file reference of what lives where
│   ├── BUILDING.md       <- build instructions for Linux/macOS/Windows
│   ├── GAMEPLAY.md       <- controls and game-mechanics reference
│   └── TESTING.md        <- the automated test/screenshot harness
└── source/               <- all source code (see docs/MODULES.md)
    ├── header.h          <- shared includes, constants, enums
    ├── main.c            <- unity-build entry point (#includes everything)
    ├── math_util.c       <- vectors, RNG, noise
    ├── world.c           <- procedural city generation, tile queries
    ├── entities.c        <- entity types, player state, reputation, fx
    ├── audio.c           <- procedural sound effects and music
    ├── combat.c          <- damage, death, explosions, bullets
    ├── cars.c            <- vehicle physics, traffic AI, taxis
    ├── peds.c             <- pedestrian/NPC AI
    ├── player.c          <- player movement, shooting, weapon wheel
    ├── missions.c        <- story generation, dialogue, mission stages
    ├── heist_state.c     <- side jobs, cop escalation, roadblocks/spikes
    ├── shop_ui.c         <- shop transactions, small UI helpers
    ├── render.c          <- per-entity sprite drawing
    ├── heist_render.c    <- heist state machine, world/HUD drawing, modals
    ├── gameflow.c        <- top-level game state, title screen, cheat menu
    ├── cutscene.c        <- ending cutscene, weapon wheel UI, weather fx
    ├── test.c            <- automated test harness (`-DEBD_TEST` only)
    ├── discord_rpc.c     <- Discord Rich Presence status (IPC client)
    └── app_main.c        <- `main()` and the top-level frame loop
```

See **[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md)** for why the project is
structured as a "unity build" (one translation unit, many files) rather than
separately-compiled modules, and **[docs/MODULES.md](docs/MODULES.md)** for a
fuller reference of what each file owns. Every file in `source/` also has an
explanatory block comment at the top.

## Quick start

```sh
# Linux
gcc source/main.c -o ebd -lraylib -lm
./ebd
```

See **[docs/BUILDING.md](docs/BUILDING.md)** for macOS/Windows build
commands, dependencies, and the test-build variant.

## Controls

See **[docs/GAMEPLAY.md](docs/GAMEPLAY.md)** for the full controls and
mechanics reference. The short version: WASD to move, mouse to aim/shoot,
`F` to enter/exit a car, `E` to interact/advance dialogue, `H` to use a
medkit, `Q` + mouse (or scroll) for the weapon wheel, `M` for the map,
`P` for your phone (taxi/missions), `Esc` to pause.

## License / attribution

This repository contains only the game's own source code. It depends on
[raylib](https://www.raylib.com/) (zlib/libpng license), which is **not**
included here and must be installed separately — see `docs/BUILDING.md`.
