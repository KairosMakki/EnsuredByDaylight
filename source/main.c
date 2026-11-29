/* Ensured by Daylight - unity build driver.
   This project is split into logical modules under source/ for readability,
   but compiles as a single translation unit (all modules share the same
   static globals/functions, exactly as the original single-file version did).
   Build:
     Linux:   gcc source/main.c -o ebd -lraylib -lm
     macOS:   gcc source/main.c -o ebd -lraylib -lm -framework IOKit -framework Cocoa -framework OpenGL
     Windows: gcc source/main.c -o ebd.exe -lraylib -lopengl32 -lgdi32 -lwinmm
*/
#include "header.h"
/* module order matters: later files use functions/globals declared or
   defined by earlier ones, exactly as they did when this was one file. */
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
#include "splash.c"
#include "app_main.c"
