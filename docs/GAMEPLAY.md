# Gameplay reference

## Controls

| Input | Action |
|---|---|
| `W A S D` / Arrow keys | Move (on foot or drive, depending on context) |
| `Left Shift` | Sprint on foot |
| Mouse move | Aim |
| Mouse left click (hold for automatic weapons) | Fire |
| `F` | Enter nearest car / exit current car |
| `E` | Interact / talk / advance dialogue / confirm in several modals |
| `H` | Use a medkit (only when hurt and you have one) |
| `Q` (hold) + mouse or scroll wheel | Open the weapon wheel; release `Q` to equip the selected weapon |
| `M` | Open the map (click to set a waypoint, then call a taxi) |
| `P` | Open your phone (call a taxi, check missions) |
| `Esc` | Pause / back out of most modals |
| `Enter` / `Space` | Advance dialogue, confirm menu choices |
| `F1` | Mute/unmute audio |

### Title screen

| Input | Action |
|---|---|
| `Left` / `Right` | Change the world seed |
| `R` | Randomize the seed |
| `Enter` | Start a new game with the current seed |
| `L` | Continue from your last save (if one exists) |
| `C` | Open the character-appearance customiser |
| `Esc` | Quit |

In the appearance customiser: `Up`/`Down` select a row, `Left`/`Right`
cycle options, `C`/`Enter`/`Esc` close it.

### Cheat menu

Press the key sequence **`4`, `5`, `6`, `2`** during play to open the cheat
menu. `Up`/`Down` to navigate, `Enter` or `E` to apply the highlighted
entry. Entries include: add $10,000, full armor, add 5 medkits, heal to
full, clear wanted level, unlock all weapons with 999 ammo, max
reputation, reset reputation to 0, and instant-teleport to any heist or
story mission.

## Core systems

### Reputation

A single `-100..100` value shown as a labeled bar in the HUD, changed by
`addRep()` in `entities.c` (clamped to that range). It's split into seven
named tiers:

| Reputation range | Tier |
|---|---|
| < -70 | Menace |
| -70 to -35 | Notorious |
| -35 to -10 | Shady |
| -10 to 10 | Unknown |
| 10 to 35 | Reliable |
| 35 to 70 | Respected |
| ≥ 70 | Trusted Fixer |

Reputation affects:
- **Shop prices** (`priceMul()`/`priced()` in `entities.c`): higher
  reputation gets better prices, within a ±25–30% band.
- **Job payouts** (`rewardMul()`): higher reputation pays more.
- **Dialogue content**: job offers and NPC dialogue read differently at
  different tiers (see `missions.c`'s `openOffer`/`makeTalk`).
- **Mission guard counts** (`repGuards()`): a very low reputation adds
  extra guards to kill-missions; a very high reputation removes them.
- Killing gang members raises reputation, but the gain is capped (see
  `test.c`'s `testLogic` for the exact farming-cap assertion) so it can't
  be exploited by repeatedly killing low-threat gang spawns.

### Wanted level / heat

`pl.heat` (in `entities.c`) rises when you commit crimes in view of police
and decays over time (`pl.unseen`). It's shown as 0–5 stars (`stars()` in
`entities.c`). As heat rises, `copManager()` in `heist_state.c` escalates
the police response: more cop cars, roadblocks (`layRoadblock`), spike
strips (`laySpikes`), and eventually a pursuit helicopter
(`heliUpdate`).

### Weapons

Seven weapons, defined in `entities.c`'s `W[NW]` table, each with its own
damage, fire rate, bullet speed, spread, pellet count (for shotgun-style
weapons), price, ammo capacity, and range: fists, a pistol, an SMG, a
shotgun, an assault rifle, a firebomb/arson kit, and a rocket launcher.
Buy ammo and weapons at the gun shop; buy medkits/armor at the pharmacy —
both are reputation-priced (see above).

### Missions and story

The whole 24-chapter campaign is generated from the world seed in
`missions.c`'s `buildStory()` — names, targets, locations and twists are
all derived, not hand-written per playthrough. Each chapter is a sequence
of **stages** of various types (go to a location, steal/deliver a car,
burn a building, assassinate a target, escape pursuers, survive for a
duration, a timed objective, avoid detection, escort an NPC, rig/plant
something, or stake out a location). Progress is tracked per-chapter and
saved via `missions.c`'s `saveGame`/`readSave` (chapter index, reputation,
and world seed).

### Heists

Once you have at least `$13,000` cash on hand and own body armor, you can
start a heist (gated by `HEIST_GATE` in `header.h`). Heists take place
inside a real building's generated interior and run through distinct
phases — approach, breach, interior objectives, escape — with a hired
crew that follows and fights alongside you. See `heist_render.c` for the
full state machine (`heistEnter`/`heistUpdate`/`heistPayout`/`heistLeave`)
and `heist_state.c` for the surrounding side-job and police-escalation
systems that keep running in parallel.

### Side jobs

Independent of the main story, a handful of smaller optional jobs
(`NSJ` of them, `heist_state.c`'s `sj*` functions) spawn and can be
completed for quick cash without touching the main campaign.

### Taxis

Open the map (`M`), click a destination to set a waypoint, then call a
taxi (`P`, or as prompted). The taxi drives itself to you, then to your
waypoint, charging a fare based on distance (see `cars.c`'s `startRide`).

### Weather and time of day

A day/night cycle (`gtime` in `entities.c`) affects lighting
(`drawDark()` in `gameflow.c`) and enemy/ambient behaviour; weather
(clear/rain/fog, `wx` in `cutscene.c`) is purely visual/atmospheric
(`drawWeather`).

## Endings and Little Getos

Chapter 30, **Topping Out**, is the last story chapter in Tigrisidas. After its
payout the game checks your cash (`crossroadsStart()` in `cutscene.c`):

- **Under $25,000** (`LUXURY_COST` in `header.h`): Dre is stuck in Tigrisidas.
  The stuck ending plays with the usual after-cutscene options.
- **$25,000 or more**: you choose to stay in Tigrisidas (the aftermath-of-staying
  ending) or head north to Little Getos.

Little Getos is a separate, busier city with its own seed (`travelGetos()`). Your
cash, arsenal, reputation and progress carry over. On arrival you choose:

- **Get out of crime**: the game ends with the usual after-cutscene options.
- **Stay in crime**: 20 coda chapters (31-50) with Mike Zillmann. The last one,
  "Dre's Last Job", ends with a scripted scene where Dre is shot and dies
  (`deathCutStart()`). That deletes the save and leaves only a restart option.
