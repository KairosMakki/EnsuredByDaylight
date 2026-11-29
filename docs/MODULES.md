# Module reference

Each file also has a block comment at its top with the same information —
this document collects them in one place for browsing. See
[ARCHITECTURE.md](ARCHITECTURE.md) for how these files fit together as a
unity build.

## `header.h`

Shared includes (`raylib.h` and the standard library headers used
throughout), the tunable capacity `#define`s (`MAXCAR`, `MAXPED`, map size,
etc.), and the small set of enums that multiple modules need to agree on:
tile kinds, building district kinds, pedestrian kinds, top-level screen
state, modal/overlay state, and mission stage types. Everything else
(structs, globals, most function declarations) lives in the module that
owns it.

## `math_util.c`

Vector2 arithmetic, scalar helpers (`clampf`, `lerpf`, `angDiff`), the
xorshift-based deterministic RNG (`rnd`/`ri`/`rf`), a small 2D value-noise
function (`noise2`), and `shade()` for simple Color lighting. Has no
dependency on game state — these are pure utility functions.

## `world.c`

Procedural city generation and tile/collision queries. Owns the tile grids
(`tile[MH][MW]` outdoors, `itile[IH][IW]` for heist interiors) and the
building list (`bl[]`). `genWorld(seed)` is the entry point that builds the
whole map deterministically from a seed: it carves roads, recursively
subdivides blocks into building lots, and marks water/parks/bridges.
Also provides the collision primitives (`tileAt`, `solidT`, `solidPx`,
`pushOut`) used by every moving entity, and placement helpers
(`nearRoad`, `laneSpot`, `doorOf`) used for spawning things in valid
locations.

## `entities.c`

Struct definitions for every spawnable thing (`Car`, `Ped`, `Bullet`,
`Part`/particle, `Pickup`, `FireZ`, `Spike`, `Heli`, `Weapon`), their
backing storage arrays, the weapon stat table (`W[NW]`), the player struct
(`pl`) and its default state, the reputation system (`rep`, `repCol`,
`repTier`, `addRep`), the cheat-menu key sequence and labels, a dialogue
helper (`sayl`), and the particle/pickup spawners. This is the project's
"schema" file — almost every other module uses its types and globals
directly.

## `audio.c`

Fully procedural audio. No assets are loaded from disk: every sound
effect is synthesised once at startup from oscillators and filtered noise
(see `genShot`, `genBoom`, `genPunch`, `genCrash`, `genSiren`, etc., all
driven by `buildSfx()`), and the music is a generative sequencer whose
key, mode, chord progression, arpeggio and tempo are derived from the
world seed (`audioSeedMusic`). Also hosts `spawnPed`/`spawnCar`, which
scan the fixed-size entity pools in `entities.c` for a free slot (grouped
here in the original source alongside other "system setup" code, though
they logically belong with `entities.c`/`world.c`).

## `combat.c`

Turns "something got shot/hit/burned" into a game-state change: damage
application and death/wreck handling (`hitPed`, `killPed`, `carDamage`,
`wreckCar`), area damage (`explode`, used by RPGs/grenades/wrecked cars),
player damage and death (`hurtPlayer`), and bullet spawning/simulation
(`fireBullet`, `updBullets`), including hit resolution against peds, cars,
and buildings.

## `cars.c`

Vehicle physics (`carPhys`), traffic AI (`aiLane` for lane-following,
`aiChase` for direct pursuit — used by cops and gang cars), collision
resolution (`carCollisions`), and a full taxi subsystem: `callTaxi` /
`cancelTaxi` let the player summon a cab to a map-picked waypoint, and
`taxiPlan` / `taxiDrive` / `taxiMove` / `taxiSteer` drive it there via a
sequence of road-tile waypoints. `updCars()` is the per-frame dispatcher
that advances every car slot through the right AI branch.

## `peds.c`

Pedestrian and NPC AI. `updPed()` is a single state machine covering every
ped kind (civilian, cop, gang, scripted hitman/boss, heist ally/invitee):
idle wandering, fleeing, chasing/attacking the player, mission-scripted
behaviour, and death timing all branch out of this one function based on
the ped's `kind`/`mission`/`hostile`/`wake` flags.

## `player.c`

Player movement and combat input: entering/exiting cars (`enterCar`,
`exitCar`, `nearestCar`), firing the equipped weapon (`playerFire`), the
weapon-wheel selection logic (`wheelPick`, driven by mouse angle while `Q`
is held), healing (consumes a medkit), and `playerUpdate()`, the main
per-frame player controller tying all of it together.

## `missions.c`

The procedural narrative layer. `buildStory()` generates the entire
24-chapter campaign — character names, targets, locations, and each
chapter's sequence of mission `Stage`s (go-to / steal-a-car / deliver /
arson / kill / escape / survive / timed / stealth / escort / rig /
stakeout) — from the world seed, using the name tables defined in
`entities.c`/`world.c`. Also generates ambient pedestrian dialogue
(`makeTalk`), handles mission-stage lifecycle (`startStage`,
`finishMission`, `clearMissionEnts`), the job-offer and case-file text
(`openOffer`, `openDossier`), and the save-file format
(`saveGame`/`readSave`: chapter index, reputation, and seed).

## `heist_state.c`

Side-job state machines and world/police escalation that run continuously
regardless of what the player is doing: `missionUpdate()` advances the
current main-story stage; `sjSpawn`/`sjStart`/`sjFinish`/`sjFail`/
`sjUpdate` run the independent side jobs; `spawners()` maintains ambient
traffic/pedestrian density; `layRoadblock`/`laySpikes`/`updSpikes` and
`heliUpdate` implement police countermeasures; `copManager()` ties it all
together, scaling the response to the player's current wanted level
(`pl.heat`, see `stars()` in `entities.c`).

> The actual multi-stage **heist** gameplay loop (entering a building,
> crew AI, payout) lives in `heist_render.c`, not here — see below. This
> file's name reflects its position in the original source's section
> ordering more than a strict "heists only" scope.

## `shop_ui.c`

Shop transactions (`buyItem`, using the reputation-adjusted pricing from
`entities.c`'s `priced()`) and small drawing helpers reused by several
different modal screens: greedy word-wrap (`wrapRun`/`drawWrap`), the
reputation bar (`drawRepLine`), and wanted-level stars (`drawStar`).

## `render.c`

Per-entity sprite drawing: cars, pedestrians, the player, and buildings
are all drawn from primitive shapes (no textures) using `shade()` for
simple lighting. Also hosts the title-screen character-appearance
customiser (`cycleApp`/`drawAppear`) and the pulsing objective marker
(`drawMarker`).

## `heist_render.c`

The largest module — both the heist gameplay loop and the top-level
per-frame drawing for the whole game:

- **Heist state machine**: entering a building (`heistEnter`, gated on
  `HEIST_GATE` cash + owning armor), crew setup (`spawnCrew`), phase
  progression (`heistUpdate`: approach → breach → interior objectives →
  escape), the alarm (`raiseAlarm`), the "near death" save/retry moment
  (`heistNearDeath`/`heistSaveMoment`), payout (`heistPayout`), and the
  success/fail/abandon cleanup paths (`heistLeave`/`heistFail`).
- **Crew & foe AI**: `updAlly`/`foeTarget`.
- **Frame composition**: `drawWorld`/`drawHeistWorld` (the whole visible
  scene), `drawHUD`/`drawHeistHUD` (health/armor/money/wanted-level/
  minimap/weapon HUD plus heist objectives), and `drawModal` (dispatches
  to whichever modal screen is active — dialogue, shop, map, phone,
  pause, cheat menu, property, house).

## `gameflow.c`

Top-level game state and the title screen. `startGame`/`loadGame` set up
a new run or restore a save; `updateGame()` is the single per-frame
dispatcher while playing — routing input by active modal, updating the
player/cars/peds/bullets, running cop escalation and mission/side-job
ticking, and following the camera. `gangsAndEvents()` adds ambient crime
independent of the main story. The cheat menu (`cheatApply`,
`cheatTeleportToMission`, unlocked by the `4-5-6-2` key sequence) also
lives here. `drawTitle()` draws the title screen, including the seed
picker and the character customiser entry point.

## `cutscene.c`

The scripted ending cutscene (`cutStart`/`cutUpdate`/`cutDraw`/
`cutChoose`/`drawEnd`: a scrolling epilogue over a jazz sting, ending in a
choice menu), the weapon-wheel's drawing (`drawWheel`; selection logic is
in `player.c`), per-frame audio parameter updates and the `F1` mute
toggle (`audioFrame`), and the weather/post-processing overlays
(`drawWeather`, `drawPost`).

## `test.c` *(compiled only with `-DEBD_TEST`)*

The automated test harness — see [TESTING.md](TESTING.md) for how to
build and run it. `testLogic()` asserts on pure gameplay logic (reputation
clamping, rep-gated dialogue, the gang-kill reputation farming cap, etc.).
`testStep()` runs once per frame and drives a scripted tour through the
entire game by frame number, forcing states (weather, time of day,
reputation, wanted level) and capturing the numbered reference
screenshots. Not part of normal release builds.

## `discord_rpc.c`

A hand-rolled, dependency-free client for Discord's local Rich Presence
IPC protocol (Unix domain socket on Linux/macOS, a named pipe on
Windows — no library, no network access). `discordInit()`/
`discordShutdown()` open and close the connection; `discordTick(dt)`
runs once a frame, reads the current game state (title screen, story
chapter/stage, heist phase, side job, wanted level, pause/shop/map/phone
modal) and pushes an updated status to Discord whenever it changes,
throttled so updates aren't spammed. Entirely read-only and optional —
if Discord isn't running, or isn't installed, every call is a no-op and
the game behaves exactly the same.

## `app_main.c`

`main()` and the top-level frame loop: raylib window/audio lifecycle, the
state machine for the four top-level screens (title / cutscene / playing
/ end), the per-frame call into `discord_rpc.c`'s `discordTick()`, and
(under `-DEBD_TEST`) the title-screen auto-advance plus the per-frame
call into `test.c`'s `testStep()`.

## `main.c`

The unity-build driver — see [ARCHITECTURE.md](ARCHITECTURE.md). Just
`#include`s `header.h` and every module above, in the order their
inter-dependencies require. This is the file you actually compile.
