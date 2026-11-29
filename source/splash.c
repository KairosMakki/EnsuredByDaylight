/* =====================================================================
   splash.c -- boot splash: "Produced by Moonshot Studios" logo bumper
   =====================================================================
   Runs once, right after the window/audio device come up and before the
   title screen, in its own tiny frame loop -- it never touches `st`/
   ST_TITLE, so it doesn't disturb the EBD_TEST frame-counted screenshot
   harness (runSplash() is simply skipped in -DEBD_TEST builds, same as
   it would be skipped by any CI run that wants deterministic frames).

   The logo is baked in as PNG bytes (logo_data.h) so the game still
   builds and ships from this one source file, no asset directory
   required. The music bed is generated the same way everything else in
   audio.c is: a short cue synthesised sample-by-sample into a streamed
   AudioStream, nothing read from disk. */
#include "logo_data.h"

#define SPL_DUR     3.6f   /* total on-screen time, seconds                */
#define SPL_FADEIN  0.9f
#define SPL_FADEOUT 0.8f

/* a slow, softly detuned pad chord that swells in under the logo */
static float splPad(float t, float f, float phOff) { return sinf(TAU * (f * t + phOff)); }

/* one bell/chime hit at time t0: sine + a couple of quiet harmonics,
   near-instant attack, slow exponential decay -- a classic "logo sting" note */
static float splBell(float t, float t0, float f) {
    float dt = t - t0; if (dt < 0) return 0;
    float env = fminf(1.f, dt * 400.f) * expf(-dt * 2.2f);
    return (sinf(TAU * f * dt) + .5f * sinf(TAU * 2.f * f * dt) + .25f * sinf(TAU * 3.f * f * dt)) * env;
}

static float splashSample(float t) {
    /* soft pad swell underneath everything: a gentle major-9th stack */
    float swell = clampf(t / 1.6f, 0, 1); swell *= swell;
    float pad = 0;
    pad += splPad(t, mtof(48), 0.f)  * .5f;
    pad += splPad(t, mtof(55), .07f) * .4f;
    pad += splPad(t, mtof(60), .13f) * .35f;
    pad += splPad(t, mtof(64), .21f) * .3f;
    pad *= swell * .22f;
    /* a small rising three-note chime, then a higher accent as it settles -- the "logo" motif */
    float bells = 0;
    bells += splBell(t, .55f, mtof(67)) * .26f;
    bells += splBell(t, .95f, mtof(72)) * .24f;
    bells += splBell(t, 1.35f, mtof(76)) * .30f;
    bells += splBell(t, 2.60f, mtof(79)) * .34f;
    /* a very light airy shimmer that rises in then fades with the swell */
    static float shimLP = 0; shimLP += .01f * (arf() - shimLP);
    float shim = shimLP * clampf((t - .5f) * 2.f, 0, 1) * clampf(.18f - t * .02f, 0, .18f);
    return sclip(pad + bells + shim);
}

static void runSplash(void) {
    Image img = LoadImageFromMemory(".png", MOONSHOT_LOGO_PNG, (int)MOONSHOT_LOGO_PNG_LEN);
    Texture2D logo = LoadTextureFromImage(img);
    SetTextureFilter(logo, TEXTURE_FILTER_BILINEAR);
    SetWindowIcon(img);
    UnloadImage(img);

    bool haveAudio = IsAudioDeviceReady();
    AudioStream splS = { 0 };
    static short sabuf[AFR];
    float sClock = 0;
    if (haveAudio) { splS = LoadAudioStream(AR, 16, 1); PlayAudioStream(splS); }

    float t = 0; bool skipReq = false;
    while (!WindowShouldClose() && t < SPL_DUR) {
        float dt = GetFrameTime(); if (dt > .05f) dt = .05f;
        if (!skipReq && t > .3f && (GetKeyPressed() != 0 || GetCharPressed() != 0 ||
            IsMouseButtonPressed(MOUSE_BUTTON_LEFT) || IsGestureDetected(GESTURE_TAP))) skipReq = true;
        t += dt;
        if (skipReq && t < SPL_DUR - SPL_FADEOUT) t = SPL_DUR - SPL_FADEOUT;

        if (haveAudio) {
            while (IsAudioStreamProcessed(splS)) {
                for (int i = 0; i < AFR; i++) { sabuf[i] = toS16(splashSample(sClock)); sClock += 1.f / AR; }
                UpdateAudioStream(splS, sabuf, AFR);
            }
        }

        float alpha;
        if (t < SPL_FADEIN) alpha = t / SPL_FADEIN;
        else if (t > SPL_DUR - SPL_FADEOUT) alpha = clampf((SPL_DUR - t) / SPL_FADEOUT, 0, 1);
        else alpha = 1.f;

        int sw = GetScreenWidth(), sh = GetScreenHeight();
        float targetH = sh * 0.30f;
        float scale = targetH / (float)logo.height;
        Vector2 pos = { sw / 2.f - logo.width * scale / 2.f, sh / 2.f - targetH / 2.f - 34.f };

        BeginDrawing();
        ClearBackground(BLACK);
        DrawTextureEx(logo, pos, 0, scale, Fade(WHITE, alpha));
        const char *top = "PRODUCED BY", *bot = "MOONSHOT STUDIOS";
        int fs1 = 22, fs2 = 32;
        int yTop = (int)(pos.y + targetH + 22);
        DrawText(top, sw / 2 - MeasureText(top, fs1) / 2, yTop, fs1, Fade(GRAY, alpha));
        DrawText(bot, sw / 2 - MeasureText(bot, fs2) / 2, yTop + fs1 + 10, fs2, Fade(RAYWHITE, alpha));
        EndDrawing();
    }

    /* one solid black frame as a clean handoff into the title screen */
    BeginDrawing(); ClearBackground(BLACK); EndDrawing();

    if (haveAudio) { StopAudioStream(splS); UnloadAudioStream(splS); }
    UnloadTexture(logo);
}
