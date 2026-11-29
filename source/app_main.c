#ifdef _WIN32
#include <windows.h>
/* Paints the native Win10/11 title bar black (dark mode) instead of the
   default white/light one. Loaded dynamically so this keeps building with
   the plain `-lgdi32 -lwinmm` link line from BUILDING.md -- no extra
   -ldwmapi needed. No-op (and harmless) on older Windows that lacks it.
   There's no portable way to recolour the OS-drawn title bar on Linux/macOS
   from raylib, so this only applies on Windows. */
static void darkenTitleBar(void) {
    HWND hwnd = (HWND)GetWindowHandle();
    if (!hwnd) return;
    HMODULE dwm = LoadLibraryA("dwmapi.dll");
    if (!dwm) return;
    typedef HRESULT (WINAPI *SetAttrFn)(HWND, DWORD, LPCVOID, DWORD);
    SetAttrFn setAttr = (SetAttrFn)GetProcAddress(dwm, "DwmSetWindowAttribute");
    if (setAttr) {
        BOOL dark = TRUE;
        setAttr(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
        setAttr(hwnd, 19 /* same attr, pre-20H1 builds */, &dark, sizeof(dark));
    }
    FreeLibrary(dwm);
}
#endif

/* =====================================================================
   app_main.c -- entry point and the top-level frame loop
   =====================================================================
   Owns the raylib window/audio device lifecycle and the state machine for
   the four top-level screens (ST_TITLE/ST_CUT/ST_PLAY/ST_END, see
   header.h). Per-frame, for ST_PLAY, it calls into gameflow.c's
   updateGame()/updateCamera() and then the draw pass in heist_render.c/
   cutscene.c. When built with -DEBD_TEST it also drives the title-screen
   auto-advance and calls test.c's testStep() once per frame. */
int main(void) {
    SetConfigFlags(FLAG_VSYNC_HINT | FLAG_WINDOW_RESIZABLE | FLAG_MSAA_4X_HINT);
    InitWindow(1280, 720, "Ensured by Daylight"); SetExitKey(KEY_NULL); SetTargetFPS(60);
#ifdef _WIN32
    darkenTitleBar();
#endif
    snprintf(savePath, sizeof savePath, "%sebd_save.dat", GetApplicationDirectory());
    InitAudioDevice(); audioInit();
#ifndef EBD_TEST
    runSplash();
#endif
    discordInit();
    cam.zoom = 1;
    while (!WindowShouldClose()) {
        float dt = GetFrameTime(); if (dt > 0.05f) dt = 0.05f;
        audioFrame(dt); discordTick(dt);
        if (st == ST_TITLE) {
            { static int chk = 0; if (chk-- <= 0) { chk = 45; SaveData sd; titleSaveChap = readSave(&sd) ? sd.chap : -1; } }
#ifdef EBD_TEST
            { static int tf = 0; tf++; if (tf == 6) TakeScreenshot("00_title.png"); if (tf == 8) appearOn = true; if (tf == 16) TakeScreenshot("00_title_customise.png"); if (tf == 18) { appearOn = false; startGame(titleSeed); } }
#endif
            if (appearOn) {
                if (IsKeyPressed(KEY_UP)) appRow = (appRow + 3) % 4;
                if (IsKeyPressed(KEY_DOWN)) appRow = (appRow + 1) % 4;
                if (IsKeyPressed(KEY_RIGHT)) cycleApp(appRow, 1);
                if (IsKeyPressed(KEY_LEFT)) cycleApp(appRow, -1);
                if (IsKeyPressed(KEY_C) || IsKeyPressed(KEY_ESCAPE) || IsKeyPressed(KEY_ENTER)) appearOn = false;
            } else {
                if (IsKeyPressed(KEY_C)) appearOn = true;
                if (IsKeyPressed(KEY_LEFT)) { titleSeed--; }
                if (IsKeyPressed(KEY_RIGHT)) { titleSeed++; }
                if (IsKeyPressed(KEY_R)) { titleSeed = (uint32_t)(time(NULL) ^ (rnd() << 1)); }
                if (IsKeyPressed(KEY_ENTER)) startGame(titleSeed);
                if (IsKeyPressed(KEY_L) && titleSaveChap >= 0) { if (!loadGame()) titleSaveChap = -1; }
                if (IsKeyPressed(KEY_ESCAPE)) break;
            }
            BeginDrawing(); drawTitle(titleSeed); if (appearOn) drawAppear(appRow); EndDrawing(); continue;
        }
        if (st == ST_CUT) { cutUpdate(dt); BeginDrawing(); cutDraw(); EndDrawing(); continue; }
        if (st == ST_END) {
#ifdef EBD_TEST
            { static int ef = 0; ef++; if (ef == 6) TakeScreenshot("32_end_screen.png"); if (ef == 8) break; }
#endif
            if (!finalDeath && IsKeyPressed(KEY_C)) { st = ST_PLAY; modal = MO_NONE; }
            if (IsKeyPressed(KEY_ENTER)) startGame(titleSeed);
            BeginDrawing(); drawEnd(); EndDrawing(); continue;
        }
        updateGame(wheelOn ? dt * .25f : dt); updateCamera(dt);
#ifdef EBD_TEST
        testStep();
#endif
        BeginDrawing(); ClearBackground(BLACK);
        BeginMode2D(cam); drawWorld(); drawHeistWorld(); EndMode2D();
        drawDark(); drawPost(); drawWeather(); drawHUD(); drawHeistHUD(); drawWheel(); drawModal();
        EndDrawing();
    }
    discordShutdown(); audioShutdown(); CloseAudioDevice(); CloseWindow(); return 0;
}
