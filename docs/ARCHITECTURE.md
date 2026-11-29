# Architecture

## Unity build, not separate compilation

`Ensured by Daylight` started life as a single ~3,000-line `.c` file. This
refactor splits that file into the logically-named files under `source/`,
but **does not** turn it into a traditionally linked multi-translation-unit
C project. Instead, `source/main.c` simply `#include`s every module in a
fixed order:

```c
#include "header.h"
#include "math_util.c"
#include "world.c"
#include "entities.c"
#include "audio.c"
#include "combat.c"
#include "cars.c"
#include "peds.c"
#include "player.c"
#include "missions.c"
#include "heist_state.c"
#include "shop_ui.c"
#include "render.c"
#include "heist_render.c"
#include "gameflow.c"
#include "cutscene.c"
#include "test.c"
#include "discord_rpc.c"
#include "app_main.c"
```

That means the whole game still compiles as **one translation unit**, and
you still build it with a single `gcc` invocation against a single file:

```sh
gcc source/main.c -o ebd -lraylib -lm
```

### Why a unity build, deliberately

The original file relies heavily on:

- File-scope `static` globals shared across "sections" (the player struct,
  the city tile grid, entity pools, RNG state, UI/modal state, etc.).
- Forward declarations of `static` functions used before their definition
  (e.g. `hurtPlayer`, `explode`, `failMission`, `heistSaveMoment`,
  `taxiLive`, `wreckCar`, `igniteBuildingAt` are all declared once and
  defined later, sometimes in what is now a different file).
- A specific top-to-bottom ordering where later code depends on earlier
  definitions already being visible.

Turning this into real separate `.c`/`.o` translation units would require:

1. Deciding, symbol by symbol, which of the hundreds of `static` globals
   and functions need to become non-`static` + `extern`-declared in a
   shared header (because they're used across the new file boundaries),
   and which can stay `static`/file-local.
2. Reconciling the existing forward declarations (several of which are
   mid-file, not in a header) with the new file boundaries.
3. Re-validating every one of those decisions by building and running the
   game, since a missed `extern` or an accidentally-duplicated `static`
   definition fails at link time or — worse — silently compiles into two
   independent copies of what should be one shared global.

That's a meaningfully riskier refactor for a 3,000-line single-author game
with no existing test coverage beyond its own `-DEBD_TEST` harness. The
unity-build approach gets the organizational benefit (you can open
`cars.c` and see only car code, `audio.c` and see only audio code) with
**zero behavioral risk**: every `static` keyword, every forward
declaration, and every ordering dependency keeps working exactly as it did
in the single-file version, because the preprocessor reassembles the exact
same token stream before the compiler ever sees it.

This was verified empirically, not just assumed — see
[TESTING.md](TESTING.md#refactor-verification) for how the split version
was built against real raylib and diffed against the original, screenshot
for screenshot.

### Trade-offs of this approach

**You get:**
- Readable, single-purpose files organized by subsystem.
- A per-file doc comment describing what that subsystem owns and what it
  depends on (see [MODULES.md](MODULES.md)).
- Zero risk of introducing a linkage bug during the split.
- The same single-command build as before.

**You don't get:**
- Incremental compilation (editing `audio.c` still recompiles the whole
  game, because it's one translation unit).
- Enforced encapsulation — nothing stops `cars.c`'s code from reaching
  into `peds.c`'s globals directly, because they're still all file-scope
  `static` symbols in the same translation unit. The file boundaries are
  an organizational convention, not a compiler-enforced module boundary.

If the project grows significantly and incremental build times or module
boundaries become a real problem, the natural next step is a proper header
(`ebd.h`) declaring the genuinely cross-module symbols as `extern`, with
each `.c` file compiled separately and linked. The module breakdown in
`source/` is already structured to make that split easier later (each file
groups a coherent subsystem), but that migration itself is **not** part of
this refactor.

## Module dependency sketch

Rough "depends on" relationships (not a strict DAG — in a unity build with
shared globals, most later files can technically reach anything already
defined, but this reflects the *intended* ownership):

```
header.h  (constants/enums shared by everyone)
   |
math_util.c  (no game-state dependencies)
   |
world.c  (uses math_util)
   |
entities.c  (uses header.h, world.c's Building; defines the shared pools)
   |
   +-- audio.c       (uses entities.c for spawnPed/spawnCar's pools)
   +-- combat.c       (uses entities.c, world.c)
   +-- cars.c          (uses entities.c, world.c)
   +-- peds.c          (uses entities.c, world.c, combat.c)
   +-- player.c        (uses entities.c, combat.c, world.c)
   +-- missions.c      (uses entities.c, world.c)
   +-- heist_state.c  (uses entities.c, world.c, cars.c, peds.c, combat.c)
   +-- shop_ui.c       (uses entities.c)
   +-- render.c         (uses entities.c, world.c, math_util.c)
         |
      heist_render.c  (uses nearly all of the above; also does the
                         top-level draw pass for the whole game)
         |
      gameflow.c  (ties everything together per-frame)
         |
      cutscene.c  (uses audio.c, entities.c, player.c)
         |
      test.c  (EBD_TEST only; exercises entities.c/missions.c/etc.)
         |
      discord_rpc.c  (reads entities.c/missions.c/heist_state.c state
                        to post a Discord Rich Presence status; read-only
                        and optional, never affects gameplay)
         |
      app_main.c  (the raylib window/event loop)
```
