#ifndef EBD_HEADER_H
#define EBD_HEADER_H

/* =====================================================================
   ENSURED BY DAYLIGHT
   A top-down open-world crime sandbox in C (raylib).
   Everything is procedural: the city, traffic, pedestrians, dialogue,
   and the story (names, targets, locations and twists come from a seed).

   See the project README.md and docs/ for the full writeup. This header
   is shared by every module (it's included once, at the top of main.c's
   unity build -- see main.c and docs/ARCHITECTURE.md): engine includes,
   tunable capacity constants, and the small set of enums that several
   modules need to agree on. Everything else (structs, globals, function
   declarations) lives in the module that owns it, in source/.

   Build:
     Linux:   gcc source/main.c -o ebd -lraylib -lm
     macOS:   gcc source/main.c -o ebd -lraylib -lm -framework IOKit -framework Cocoa -framework OpenGL
     Windows: gcc source/main.c -o ebd.exe -lraylib -lopengl32 -lgdi32 -lwinmm
   ===================================================================== */
#include "raylib.h"
static inline void DrawCircleGradientV(Vector2 center, float radius, Color inner, Color outer) {
    DrawCircleGradient((int)center.x, (int)center.y, radius, inner, outer);
}
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <stdarg.h>
#include <time.h>

/* ---- tunable capacities -------------------------------------------
   Raise these if you need more of something; everything is a fixed-size
   array (no dynamic allocation for gameplay entities), so there is no
   other limit besides memory and iteration cost. */
#define TILE 32          /* pixel size of one world/interior tile */
#define MW 256           /* outdoor map width/height, in tiles */
#define MH 256
#define MAXB 2200        /* max buildings (world.c's bl[]) */
#define MAXCAR 140       /* max simultaneous cars (cars.c/entities.c) */
#define MAXDENT 5        /* max impact dents remembered per car (entities.c's
                             Car.dent[]/combat.c's addDent, drawn in render.c) */
#define MAXPED 360       /* max simultaneous peds */
#define MAXBUL 320       /* max simultaneous bullets */
#define MAXPAR 2200      /* max simultaneous particles (blood/sparks/smoke/flame) */
#define MAXPK 90         /* max simultaneous ground pickups */
#define MAXFZ 40         /* max simultaneous fire zones */
#define NW 7             /* number of weapons, see entities.c's W[NW] */
#define NCH 50           /* total chapters: 30 story + 20 Little Getos coda, see missions.c */
#define STORY_END 29     /* index of "Topping Out", the last story chapter */
#define CODA0 30         /* first Little Getos coda chapter (Mike Zillmann) */
#define LUXURY_COST 25000 /* cash needed to leave Tigrisidas for Little Getos */
#define NSJ 6            /* number of side jobs, see heist_state.c */
#define IW 44            /* interior grid width/height, in tiles */
#define IH 32
#define NHE 3            /* number of heist definitions, see heist_state.c's HeistDef */
#define HEIST_GATE 13000 /* cash-on-hand required to start a heist */
#define WORLD_SEED 4217u /* default title-screen seed */
#define PI_F 3.14159265f

/* ---- tile kinds (world.c's tile[]/itile[]) ------------------------- */
enum { T_GRASS, T_ROAD, T_SIDE, T_BUILD, T_WATER, T_PARK, T_BRIDGE };
/* ---- building district kinds (world.c's genWorld/mkBuilding) ------- */
enum { D_DOWN, D_RES, D_IND };
/* ---- pedestrian kinds (peds.c's updPed, entities.c's Ped.kind) ------
   P_CIV civilian, P_COP police, P_GANG hostile gang member,
   P_HIT scripted hitman/boss, P_INV heist ally/invitee. */
enum { P_CIV, P_COP, P_GANG, P_HIT, P_INV };
/* ---- top-level screen state (app_main.c's main loop) ---------------
   ST_TITLE title screen, ST_PLAY the game proper, ST_END game-over/
   ending screen, ST_CUT the scripted ending cutscene (cutscene.c). */
enum { ST_TITLE, ST_PLAY, ST_END, ST_CUT };
static void cutStart(void); /* defined in cutscene.c; forward-declared here
                                because gameflow.c's dialogue handler calls
                                it to kick off the ending cutscene. */
/* Ending/crossroads flow, defined in cutscene.c and missions.c (see the Topping Out ending). */
static void deathCutStart(void);  /* Dre is shot on the last coda job: scripted death, then restart-only screen */
static void crossroadsStart(void);/* after Topping Out: broke -> stuck ending; enough cash -> stay or go north */
static void travelGetos(void);    /* drive north to Little Getos and open the coda arrival */
/* ---- active modal/overlay screen (heist_render.c's drawModal) ------ */
enum { MO_NONE, MO_DLG, MO_SHOP, MO_PAUSE, MO_MAP, MO_PHONE, MO_CHOICE, MO_HOUSE, MO_CHEAT, MO_PROPERTY };
/* ---- mission stage types (missions.c's Stage.type / startStage) ----
   S_GOTO walk to a point, S_CAR steal/drive a specific car, S_DELIVER
   drop something off, S_TORCH arson, S_KILL eliminate a target,
   S_ESCAPE outrun pursuers, S_SURVIVE hold out for a duration,
   S_TIMER a plain countdown objective, S_STEALTH avoid detection,
   S_ESCORT protect/follow an NPC, S_RIG plant/rig an objective,
   S_STAKEOUT watch/wait at a location, S_CHASE run down a fleeing
   vehicle before it escapes, S_DEFEND protect a fixed point/asset with
   its own health bar against incoming waves. */
enum { S_GOTO, S_CAR, S_DELIVER, S_TORCH, S_KILL, S_ESCAPE, S_SURVIVE, S_TIMER, S_STEALTH, S_ESCORT, S_RIG, S_STAKEOUT, S_CHASE, S_DEFEND };

#endif /* EBD_HEADER_H */
