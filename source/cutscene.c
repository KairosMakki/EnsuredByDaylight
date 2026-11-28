/* =====================================================================
   cutscene.c -- ending cutscene, weapon wheel UI, weather/post-fx, F1 mute
   =====================================================================
     * cutStart()/cutUpdate()/cutDraw()/cutChoose()/drawEnd()   the ending
                            cutscene: a scrolling epilogue (lines queued
                            with cutAdd()) over the jazz music sting (see
                            audio.c's jazzSample), ending in a choice menu.
     * drawWheel()          the radial weapon-wheel overlay (selection
                            logic is player.c's wheelPick(); this just
                            draws it).
     * audioFrame()         per-frame audio parameter update (ducking,
                            engine sound, music intensity) and the F1 mute
                            toggle.
     * drawWeather()/drawPost()   screen-space weather overlay (rain/fog)
                            and post-processing (vignette/flash effects).

   Depends on: audio.c (music/sfx hooks), entities.c (pl, gtime/wx for
   weather state), player.c (wheelOn/wheelPick for the wheel). */
static char cutL[64][240]; static int cutType[64], cutN = 0;
static float cutY = 0, cutH = 0, cutClock = 0; static bool cutDone = false; static int cutSel = 0;
static void cutAdd(int type, const char *fmt, ...) {
    if (cutN >= 64) return;
    va_list a; va_start(a, fmt); vsnprintf(cutL[cutN], 240, fmt, a); va_end(a);
    cutType[cutN++] = type;
}
static void cutStart(void) {
    cutN = 0; cutDone = false; cutSel = 0; cutClock = 0; cutH = 0; cutY = (float)GetScreenHeight();
    cutMode = true; st = ST_CUT; modal = MO_NONE;
    const char *endT = fKeep ? (fPress ? "THE TRUTH GOES PUBLIC" : "QUIET DEAL") : (fPress ? "ASHES AND HEADLINES" : "SCORCHED EARTH");
    const char *endD = fKeep ? (fPress ? "The ledger is on the front page. Daylight's name is on the wrong side of the paper." : "Lt. Hale locks the copy in a safe. Nobody prosecutes a man who signs his own check.")
                             : (fPress ? "The ledger burned, but the witness talked. The story is true, and nobody can prove it." : "Every page is gone. The fires stop, the sirens stop, and Daylight writes a new policy.");
    cutAdd(1, "ENSURED BY DAYLIGHT");
    cutAdd(0, "");
    cutAdd(2, "EPILOGUE");
    cutAdd(0, "");
    cutAdd(3, "Fire. Flood. Theft. Death. Daylight Assurance promised to cover all of it, and for a while %s believed the slogan.", CITY);
    cutAdd(3, "%s came to %s as an adjuster and learned what the company really sold: a claim waiting for a fire, and the men who would light it.", PN, CITY);
    cutAdd(3, "The ledger named the men behind the fires. What became of it depended on the choices made along the way.");
    cutAdd(3, "%s, Daylight's man at the top, lost his tower and his policies. %s kept his badge, and his patrols kept looking away.", BOSS, LT);
    cutAdd(3, "The Ashen Kings and Julian Vance fell with the money they had stolen. Their war chests burned, and so did their last strongholds.");
    cutAdd(3, "Then came the last job: a crew, a van, a drop-off on a quiet street, and a city that finally had to cover its own risks.");
    cutAdd(3, "Vincent Morrow walked out of the city with a claims file and a clear conscience, which is more than most people in his department can say.");
    cutAdd(3, "Lt. Hale kept his badge and his quiet. The city never asked him to explain the patrols that looked away.");
    cutAdd(3, "Mags Kell kept the trucks running. She never did get that insurance she was owed.");
    cutAdd(0, "");
    cutAdd(5, "%s", endT);
    cutAdd(3, "%s", endD);
    cutAdd(0, "");
    cutAdd(2, "THE RECORD");
    cutAdd(4, "Cash: $%d", pl.money);
    cutAdd(4, "Bodies: %d", pl.kills);
    cutAdd(4, "Reputation: %s (%+d)", repTier(), (int)floorf(rep + .5f));
    cutAdd(4, "Ledger: %s", !kDone ? "-" : (fKeep ? "copy kept" : "burned"));
    cutAdd(4, "Witness: %s", !pDone ? "-" : (fPress ? "to the press" : "to Lt. Hale"));
    cutAdd(4, "Heists completed: %d of %d", hIdx < NHE ? hIdx : NHE, NHE);
    cutAdd(0, ""); cutAdd(0, "");
    cutAdd(1, "THE END");
    cutAdd(0, ""); cutAdd(0, ""); cutAdd(0, ""); cutAdd(0, "");
}
static void cutChoose(int c) {
    cutMode = false;
    if (c == 0) { chap = NCH; mstate = 0; stage = 0; modal = MO_NONE; st = ST_PLAY; pushMsg("Free roam. The city is yours."); }
    else if (c == 1) startGame((uint32_t)(time(NULL) ^ (rnd() << 1) ^ (uint32_t)GetTime()));
    else if (c == 2) {
        int money = pl.money + stash; float reputation = rep; int medkits = pl.medkits; int kills = pl.kills;
        bool own[NW]; int ammo[NW]; for (int k = 0; k < NW; k++) { own[k] = pl.own[k]; ammo[k] = pl.ammo[k]; }
        uint32_t ns = (uint32_t)(time(NULL) ^ (rnd() << 1) ^ (uint32_t)GetTime());
        startGame(ns);
        pl.money = money; pl.medkits = medkits; pl.kills = kills; rep = reputation; repTierLast = repTierOf(rep);
        for (int k = 0; k < NW; k++) { pl.own[k] = own[k]; pl.ammo[k] = ammo[k]; }
        if (pl.money < 1000) pl.money = 1000;
        pushMsg("New Game+: your cash, arsenal and reputation carry over.");
    }
    else st = ST_TITLE;
}
static void cutUpdate(float dt) {
    cutClock += dt;
    if (!cutDone) {
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE)) cutY = -cutH - 1;   /* skip to the menu */
        else cutY -= (IsKeyDown(KEY_ENTER) || IsKeyDown(KEY_SPACE) ? 180.f : 48.f) * dt;
        if (cutY + cutH < 0) cutDone = true;
        return;
    }
    if (IsKeyPressed(KEY_DOWN) || IsKeyPressed(KEY_RIGHT)) cutSel = (cutSel + 1) % 4;
    if (IsKeyPressed(KEY_UP) || IsKeyPressed(KEY_LEFT)) cutSel = (cutSel + 3) % 4;
    if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_E) || IsKeyPressed(KEY_SPACE)) cutChoose(cutSel);
}
static void cutDraw(void) {
    int W_ = GetScreenWidth(), H_ = GetScreenHeight();
    ClearBackground(BLACK);
    DrawCircleGradientV(V(W_ / 2.f, H_ / 2.f), H_ * 0.7f, (Color){ 34, 24, 14, 255 }, (Color){ 0, 0, 0, 255 });
    float y = cutY, total = 0;
    for (int i = 0; i < cutN; i++) {
        float h = 0; int fs = 20; Color col = (Color){ 220, 220, 230, 255 };
        switch (cutType[i]) {
        case 0: h = 26; break;
        case 1: fs = 64; col = (Color){ 255, 200, 70, 255 }; h = 90; break;
        case 2: fs = 32; col = (Color){ 255, 210, 110, 255 }; h = 56; break;
        case 4: fs = 22; col = WHITE; h = 34; break;
        case 5: fs = 56; col = (Color){ 255, 190, 90, 255 }; h = 90; break;
        default: { int lines = wrapRun(cutL[i], W_ / 2 - 380, 0, 760, 20, WHITE, false); h = lines * 24 + 18;
                   if (y > -200 && y < H_ + 200) wrapRun(cutL[i], W_ / 2 - 380, (int)y, 760, 20, col, true); } break;
        }
        if (cutType[i] != 3 && cutType[i] != 0 && y > -200 && y < H_ + 200)
            DrawText(cutL[i], W_ / 2 - MeasureText(cutL[i], fs) / 2, (int)y, fs, col);
        y += h; total += h;
    }
    cutH = total;
    DrawRectangle(0, 0, W_, 70, BLACK); DrawRectangle(0, H_ - 70, W_, 70, BLACK);
    float fade = clampf(1 - cutClock / 2.f, 0, 1);
    if (fade > 0) DrawRectangle(0, 0, W_, H_, (Color){ 0, 0, 0, (unsigned char)(255 * fade) });
    if (!cutDone) { DrawText("ENTER to skip", W_ - 190, H_ - 104, 16, (Color){ 150, 150, 160, 255 }); return; }
    const char *opt[4] = { "Free roam", "New game", "New game+", "Title screen" };
    DrawText("What now?", W_ / 2 - MeasureText("What now?", 26) / 2, H_ - 225, 26, (Color){ 255, 210, 110, 255 });
    for (int i = 0; i < 4; i++) {
        Color c = i == cutSel ? (Color){ 255, 220, 120, 255 } : WHITE;
        char lab[48]; snprintf(lab, sizeof lab, "%s%s", i == cutSel ? "> " : "  ", opt[i]);
        DrawText(lab, W_ / 2 - MeasureText(lab, 24) / 2, H_ - 185 + i * 32, 24, c);
    }
}

static void drawEnd(void) {
    int W_ = GetScreenWidth(), H_ = GetScreenHeight(); ClearBackground((Color){ 255, 190, 90, 255 });
    DrawCircleGradientV(V(W_ / 2.f, H_ / 2.f), H_ * .8f, (Color){ 255, 255, 220, 255 }, (Color){ 255, 190, 90, 255 });
    const char *l1 = fKeep ? (fPress ? "THE TRUTH GOES PUBLIC" : "QUIET DEAL") : (fPress ? "ASHES AND HEADLINES" : "SCORCHED EARTH");
    const char *ld = fKeep ? (fPress ? "The ledger is on the front page. Daylight's name is on the wrong side of the paper." : "Lt. Hale locks the copy in a safe. Nobody prosecutes a man who signs his own check.") : (fPress ? "The ledger burned, but the witness talked. The story is true, and nobody can prove it." : "Every page is gone. The fires stop, the sirens stop, and Daylight writes a new policy.");
    DrawText(l1, W_ / 2 - MeasureText(l1, 64) / 2, 130, 64, (Color){ 40, 30, 20, 255 }); DrawText(ld, W_ / 2 - MeasureText(ld, 22) / 2, 210, 22, (Color){ 60, 40, 20, 255 });
    char buf[240]; snprintf(buf, sizeof buf, "%s '%s' %s walked out of the ashes of Daylight Assurance and into %s's morning.", PN, PNICK, PLN, CITY); DrawText(buf, W_ / 2 - MeasureText(buf, 22) / 2, 260, 22, (Color){ 60, 40, 20, 255 });
    snprintf(buf, sizeof buf, "Cash: $%d    Bodies: %d", pl.money, pl.kills); DrawText(buf, W_ / 2 - MeasureText(buf, 26) / 2, 320, 26, (Color){ 60, 40, 20, 255 });
    snprintf(buf, sizeof buf, "Reputation: %s (%+d)", repTier(), (int)floorf(rep + .5f)); DrawText(buf, W_ / 2 - MeasureText(buf, 22) / 2, 356, 22, (Color){ 90, 55, 20, 255 });
    snprintf(buf, sizeof buf, "Ledger: %s     Witness: %s", !kDone ? "-" : (fKeep ? "copy kept" : "burned"), !pDone ? "-" : (fPress ? "to the press" : "to Lt. Hale")); DrawText(buf, W_ / 2 - MeasureText(buf, 18) / 2, 378, 18, (Color){ 90, 55, 20, 255 });
    const char *l2 = "ENSURED BY DAYLIGHT"; DrawText(l2, W_ / 2 - MeasureText(l2, 40) / 2, 400, 40, (Color){ 120, 70, 20, 255 });
    const char *l3 = "[C] keep roaming the city      [ENTER] play again"; DrawText(l3, W_ / 2 - MeasureText(l3, 22) / 2, 500, 22, (Color){ 60, 40, 20, 255 });
}

static void drawWheel(void) {
    if (!wheelOn || pl.hp <= 0 || modal != MO_NONE || wheelN == 0) return;
    float cx = GetScreenWidth() / 2.f, cy = GetScreenHeight() / 2.f, R = 170, step = 360.f / wheelN;
    int hover = wheelPick();
    DrawCircleV(V(cx, cy), R + 12, (Color){ 8, 10, 16, 200 });
    for (int i = 0; i < wheelN; i++) {
        int k = wheelList[i];
        float a0 = -90 + i * step, a1 = a0 + step;
        Color col = (k == hover) ? (Color){ 255, 200, 60, 235 } : (k == pl.wep ? (Color){ 70, 90, 120, 230 } : (Color){ 30, 34, 44, 225 });
        DrawCircleSector(V(cx, cy), R, a0, a1, 32, col);
        float mid = (a0 + step / 2) * DEG2RAD, tx = cx + cosf(mid) * R * .66f, ty = cy + sinf(mid) * R * .66f;
        const char *nm = W[k].name; int tw = MeasureText(nm, 18);
        DrawText(nm, (int)(tx - tw / 2), (int)(ty - 18), 18, (k == hover) ? BLACK : WHITE);
        char am[24]; if (k == 0) snprintf(am, sizeof am, "bare hands"); else snprintf(am, sizeof am, "ammo %d", pl.ammo[k]);
        int aw = MeasureText(am, 14); DrawText(am, (int)(tx - aw / 2), (int)(ty + 4), 14, (k == hover) ? (Color){ 40, 30, 10, 255 } : (Color){ 200, 200, 210, 255 });
    }
    DrawRingLines(V(cx, cy), R - 2, R + 2, 0, 360, 96, (Color){ 255, 255, 255, 60 });
    const char *cur = W[pl.wep].name; int cw = MeasureText(cur, 22);
    DrawCircleV(V(cx, cy), 60, (Color){ 12, 14, 20, 240 });
    DrawText(cur, (int)(cx - cw / 2), (int)(cy - 11), 22, (Color){ 255, 220, 120, 255 });
    const char *hint = "release Q to equip"; int hw = MeasureText(hint, 16);
    DrawText(hint, (int)(cx - hw / 2), (int)(cy + R + 24), 16, (Color){ 230, 230, 230, 220 });
}
/* audio + post-processing, called once per frame */
static void audioFrame(float dt) {
    static float sirenT = 0; static bool muted = false;
    if (IsKeyPressed(KEY_F1)) { muted = !muted; SetMasterVolume(muted ? 0.f : 1.f); }
    int sc = stars(); bool play = st == ST_PLAY;
    bool inCar = play && pl.car >= 0 && pl.hp > 0;
    float spd = inCar ? fabsf(cars[pl.car].speed) : 0.f;
    bool gas = IsKeyDown(KEY_W) || IsKeyDown(KEY_UP), brk = IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN);
    float thr = (gas && modal == MO_NONE) ? 1.f : (brk ? .5f : .15f);
    float vol = !play ? .6f : (modal == MO_PAUSE ? .15f : .5f);
    audioUpdate(inCar, spd, thr, play ? sc / 5.f : 0.f, nightAmt(), vol);
    if (play && sc > 0) {
        sirenT -= dt;
        if (sirenT <= 0) {
            sirenT = 1.6f; float bd = 900.f; Vector2 at = pl.p; bool any = false;
            for (int i = 0; i < MAXCAR; i++) if (cars[i].on && !cars[i].wreck && cars[i].kind == 1) { float d = vdist(cars[i].p, pl.p); if (d < bd) { bd = d; at = cars[i].p; any = true; } }
            if (any) sfxAt(SFX_SIREN, at, .7f);
        }
    } else sirenT = 0;
}
static void drawWeather(void) {
    int W_ = GetScreenWidth(), H_ = GetScreenHeight(); float tt = (float)GetTime();
    if (wx == 1) for (int i = 0; i < 170; i++) {
        float x = fmodf(i * 53.7f + tt * 380.f * (.8f + .4f * (i % 3)), (float)W_);
        float y = fmodf(i * 91.3f + tt * 900.f, (float)H_);
        DrawLineEx((Vector2){ x, y }, (Vector2){ x - 6, y + 14 }, 1.4f, (Color){ 170, 190, 230, 110 });
    }
    if (wx == 2) DrawRectangle(0, 0, W_, H_, (Color){ 190, 195, 200, 70 });
}
static void drawPost(void) {
    int W_ = GetScreenWidth(), H_ = GetScreenHeight(); float n = nightAmt();
    Color edge = { 0, 0, 0, (unsigned char)(90 + 70 * n) }, clear = { 0, 0, 0, 0 };
    DrawRectangleGradientV(0, 0, W_, H_ / 4, edge, clear);
    DrawRectangleGradientV(0, H_ - H_ / 4, W_, H_ / 4, clear, edge);
    DrawRectangleGradientH(0, 0, W_ / 6, H_, edge, clear);
    DrawRectangleGradientH(W_ - W_ / 6, 0, W_ / 6, H_, clear, edge);
    DrawRectangle(0, 0, W_, H_, (Color){ 10, 20, 60, (unsigned char)(38 * n) });
}

