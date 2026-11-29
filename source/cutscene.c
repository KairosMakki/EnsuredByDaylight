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
static bool cutDeath = false, shotFired = false;   /* the scripted death of Dre (Little Getos) */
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
    const char *endTitle = endT, *endDesc = endD; int ek = endKind; endKind = 0;
    if (ek == 1) { endTitle = "STUCK IN TIGRISIDAS"; endDesc = "Dre never had the $25,000 to leave. Tigrisidas kept the money, the name and every street Dre still walks."; }
    if (ek == 2) { endTitle = "THE AFTERMATH OF STAYING"; endDesc = "Dre chose the city that made the name. The fires cooled, Daylight rebuilt its billboards, and Dre never left the same streets."; }
    if (ek == 3) { endTitle = "CLEAN HANDS"; endDesc = "Dre walked out of the crime for good. Little Getos never learned what its view cost."; }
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
    cutAdd(5, "%s", endTitle);
    cutAdd(3, "%s", endDesc);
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
    if (cutDeath) {   /* the death scene plays out, then the restart-only screen */
        if (cutClock > 1.5f && (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_SPACE))) cutClock = 14.f;
        if (cutClock > 14.f) { cutDeath = false; cutMode = false; finalDeath = true; st = ST_END; }
        return;
    }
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
/* ---- Little Getos: the crossroads, the trip north, and the death of Dre ---- */
/* after Topping Out: not enough cash is the stuck ending; enough cash gives the stay / go north choice */
static void crossroadsStart(void) {
    if (pl.money < LUXURY_COST) { endKind = 1; cutStart(); return; }
    crossOn = 1; modal = MO_CHOICE; pushMsgf("Cash on hand: $%d. The road north is open.", pl.money);
}
/* drive north: a new, busier city with its own seed, keeping cash, arsenal, reputation and progress */
static void travelGetos(void) {
    int money = pl.money, medkits = pl.medkits, kills = pl.kills, st0 = stash; float reputation = rep;
    int f1 = fKeep, f2 = fPress, f3 = kDone, f4 = pDone;
    bool own[NW]; int ammo[NW]; for (int k = 0; k < NW; k++) { own[k] = pl.own[k]; ammo[k] = pl.ammo[k]; }
    pendingGetos = true;
    startGame(worldSeed * 2654435761u ^ 0x47455453u);
    pl.money = money; pl.medkits = medkits; pl.kills = kills; rep = reputation; repTierLast = repTierOf(rep); stash = st0;
    fKeep = f1; fPress = f2; kDone = f3; pDone = f4;
    for (int k = 0; k < NW; k++) { pl.own[k] = own[k]; pl.ammo[k] = ammo[k]; }
    chap = CODA0; mstate = 0; stage = 0;
    char b[8][240]; int n = 0;
    sayl(b, &n, "Narrator", "Little Getos sits on the north shore: glass towers, private marinas, and money that never has to raise its voice.");
    sayl(b, &n, "Narrator", "%s grew up on the wrong side of Tigrisidas, the kid who learned to read a policy the way other kids read street signs.", PN);
    sayl(b, &n, "Narrator", "Every claim %s ever handled came back to one question: who gets to keep what the city lost? Up here, the answer is always the richest man in the room.", PN);
    sayl(b, &n, "Narrator", "A man in a linen jacket waits at the marina. He says his name is Mike Zillmann, and he knows exactly who you are.");
    sayl(b, &n, MIKE, "Tigrisidas let you walk away from the fire. Up here there's nobody left to walk away from. Go clean, or come work with me.");
    openDlg(b, n, 8);
    if (saveGame()) pushMsg("Progress saved.");
}
/* the death scene: dark street, a shot from the rooftop, Dre falls, Mike's last words, then black */
static void deathCutStart(void) {
    cutDeath = true; shotFired = false; cutClock = 0; cutN = 0; cutMode = true; st = ST_CUT; modal = MO_NONE;
    remove(savePath);   /* the run is over for good: no Continue */
}
/* ---- shared look and scenery: the death scene, the endings and the final card ----
   Dre is drawn from the customiser look the player picked (app.* in render.c), so skin,
   hair, top and jacket match what the player chose. Mike wears a suit. */
static Vector2 rotL(float x, float y, float th) { float c = cosf(th), s = sinf(th); return V(x * c - y * s, x * s + y * c); }
typedef struct { Color top, jac, skin, pants, hair; int style; bool suit; } Look;
static Look dreLook(void) {
    Look L = { APP_TOP[app.top], app.jacket > 0 ? APP_JACKET[app.jacket] : (Color){ 0, 0, 0, 0 }, APP_SKIN[app.skin],
               (Color){ 34, 36, 46, 255 }, (Color){ 20, 16, 14, 255 }, app.hair, false };
    return L;
}
static Look mikeLook(void) {
    Look L = { (Color){ 34, 40, 66, 255 }, (Color){ 0, 0, 0, 0 }, APP_SKIN[2], (Color){ 26, 28, 36, 255 }, (Color){ 52, 40, 32, 255 }, 0, true };
    return L;
}
/* a standing (or toppled, fall 0..1) person with feet at 'feet', scaled by k (1 unit = 1 px at k=1) */
static void drawHuman(Vector2 feet, float k, float fall, Look L) {
    float th = fall * (PI_F / 2.f), deg = th * RAD2DEG;
    Color body = L.jac.a > 0 ? L.jac : L.top, dark = shade(body, -45);
    DrawEllipse((int)feet.x + (int)(12 * k * fall), (int)feet.y + 2, 20 * k * (0.5f + fall), 5 * k, (Color){ 0, 0, 0, 120 });
#define PT(xo, yo, w, h, col) do { Vector2 P_ = vadd(feet, rotL((xo) * k, (yo) * k, th)); DrawRectanglePro((Rectangle){ P_.x, P_.y, (w) * k, (h) * k }, V((w) * k * .5f, (h) * k), deg, col); } while (0)
#define HP(xo, yo) vadd(feet, rotL((xo) * k, (yo) * k, th))
    PT(-3.5f, 0, 6.5f, 34, L.pants);            /* legs */
    PT( 3.5f, 0, 6.5f, 34, L.pants);
    PT(-13, -36, 6.5f, 30, body);               /* arms */
    PT( 13, -36, 6.5f, 30, body);
    PT(0, -34, 22, 38, body);                   /* torso */
    PT(7, -34, 7, 38, dark);                    /* shaded side */
    Color shirt = { 235, 235, 240, 255 };
    if (L.suit) PT(0, -34, 5, 36, shirt);       /* white shirt strip */
    DrawCircleV(HP(-13, -6), 3.4f * k, L.skin); /* hands */
    DrawCircleV(HP( 13, -6), 3.4f * k, L.skin);
    Vector2 hc = HP(0, -83);
    /* hair first, then the face on top of it */
    if (L.style == 1) DrawCircleV(HP(0, -88), 19 * k, L.hair);                       /* afro */
    else if (L.style == 0 || L.style == 2) DrawCircleV(HP(0, -85), 12 * k, L.hair);  /* short / cornrows cap */
    DrawCircleV(hc, 10.5f * k, L.skin);
    if (L.style == 2) for (int c = -1; c <= 1; c++) DrawLineEx(HP(c * 4, -95), HP(c * 4, -86), 1.5f * k, (Color){ 60, 50, 45, 255 });
    if (!L.suit || fall < .5f) { DrawCircleV(HP(-3.6f, -84), 1.2f * k, (Color){ 30, 22, 18, 255 }); DrawCircleV(HP(3.6f, -84), 1.2f * k, (Color){ 30, 22, 18, 255 }); }
    if (L.suit && fall < .5f) DrawLineEx(HP(-3, -76), HP(3, -76), 1.2f * k, (Color){ 120, 70, 60, 255 });
#undef PT
#undef HP
}
/* a night skyline with lit windows, a few neon signs and a slow flicker; sx/sy shift it (camera shake) */
static void skyline(int W, int H, float t, float sx, float sy, float horizon) {
    DrawCircleV(V(W * .82f + sx * .2f, H * .14f + sy * .2f), H * .07f, (Color){ 40, 44, 66, 120 });   /* moon glow */
    DrawCircleV(V(W * .82f + sx * .2f, H * .14f + sy * .2f), H * .045f, (Color){ 228, 226, 214, 255 });
    for (int i = 0; i < 40; i++) {
        float bw = W / 40.f * (0.9f + (hsh(i, 1, 5) % 40) / 100.f);
        float bx = i * (W / 40.f) - 8 + sx, hh = H * (0.10f + (hsh(i, 2, 5) % 100) / 100.f * 0.30f);
        float top = horizon - hh + sy;
        Color bc = { (unsigned char)(12 + hsh(i, 3, 5) % 10), (unsigned char)(14 + hsh(i, 4, 5) % 10), (unsigned char)(28 + hsh(i, 5, 5) % 14), 255 };
        DrawRectangle((int)bx, (int)top, (int)bw + 1, (int)(hh + 4), bc);
        for (int wy = (int)top + 10; wy < horizon - 10; wy += 12)
            for (int wx = (int)bx + 5; wx < bx + bw - 6; wx += 9) {
                uint32_t h = hsh(wx, wy, 9);
                if (h % 3 != 0) continue;
                if (h % 7 == 0 && sinf(t * 5.f + (float)(h & 255)) > .2f) continue;   /* a light that flickers off */
                DrawRectangle(wx, wy, 4, 6, (Color){ 255, (unsigned char)(196 + h % 40), (unsigned char)(110 + h % 50), (unsigned char)(150 + h % 80) });
            }
        if (hsh(i, 6, 5) % 9 == 0) {                                          /* neon sign */
            Color nc = (hsh(i, 7, 5) % 2) ? (Color){ 255, 60, 170, 255 } : (Color){ 60, 230, 255, 255 };
            DrawRectangle((int)(bx + bw * .15f), (int)(top + 14), (int)(bw * .7f), 4, nc);
            DrawRectangle((int)(bx + bw * .15f) - 2, (int)(top + 12), (int)(bw * .7f) + 4, 8, ColorAlpha(nc, .15f));
        }
    }
}
/* rain streaks; the whole frame is slanted and deterministic in t */
static void rain(int W, int H, float t, int alpha) {
    for (int i = 0; i < 140; i++) {
        float x = fmodf(i * 53.7f - t * 110.f + W * 4.f, (float)W), y = fmodf(i * 31.1f + t * 760.f, (float)H);
        DrawLineEx(V(x, y), V(x - 6, y + 15), 1.2f, (Color){ 170, 190, 230, (unsigned char)alpha });
    }
}
/* water between the skyline and the pier, with reflected light streaks and a wooden deck */
static void marina(int W, int H, float t, float horizon, float deck) {
    DrawRectangleGradientV(0, (int)horizon, W, (int)(deck - horizon), (Color){ 12, 18, 36, 255 }, (Color){ 6, 8, 18, 255 });
    for (int i = 0; i < 16; i++) {
        float x = (float)((hsh(i, 8, 3) % (uint32_t)W)), w = 3 + (hsh(i, 9, 3) % 6);
        float ripple = sinf(t * 2.f + i) * 2.f;
        DrawRectangle((int)x, (int)(horizon + 8 + ripple), (int)w, 26, (Color){ 230, 190, 120, 40 });
    }
    DrawRectangle(0, (int)deck, W, H - (int)deck, (Color){ 62, 52, 44, 255 });
    for (int y = (int)deck + 16; y < H; y += 18) DrawRectangle(0, y, W, 2, (Color){ 34, 28, 24, 255 });
    DrawRectangle(0, (int)deck, W, 3, (Color){ 90, 80, 72, 255 });
}
/* letterbox bars and a subtitle line with a speaker name */
static void sub(int W, int H, const char *who, const char *line, float t, float t0, float t1) {
    if (t < t0 || t > t1) return;
    float a = clampf(fminf((t - t0) / .35f, (t1 - t) / .35f), 0, 1);
    char buf[260]; if (who && who[0]) snprintf(buf, sizeof buf, "%s:  %s", who, line); else snprintf(buf, sizeof buf, "%s", line);
    int fs = H / 26; int tw = MeasureText(buf, fs);
    DrawText(buf, W / 2 - tw / 2 + 2, (int)(H * .9f) + 2, fs, (Color){ 0, 0, 0, (unsigned char)(220 * a) });
    DrawText(buf, W / 2 - tw / 2, (int)(H * .9f), fs, (Color){ 240, 236, 226, (unsigned char)(255 * a) });
}
static void letterbox(int W, int H) { DrawRectangle(0, 0, W, (int)(H * .1f), BLACK); DrawRectangle(0, (int)(H * .9f) - 6, W, H, BLACK); }
/* the scripted death: a rooftop shot on the marina pier, a toppling Dre in his own look, then black */
static void deathDraw(void) {
    int W = GetScreenWidth(), H = GetScreenHeight(); float t = cutClock;
    ClearBackground(BLACK);
    float shakeAmp = (t > 2.9f) ? 9.f * clampf(1.f - (t - 2.9f) / .7f, 0, 1) : 0.f;
    float sx = sinf(t * 61.f) * shakeAmp, sy = cosf(t * 47.f) * shakeAmp * .6f;
    float horizon = H * .56f, deck = H * .74f, k = H / 720.f * 1.5f;
    skyline(W, H, t, sx, sy, horizon);
    marina(W, H, t, horizon, deck);
    rain(W, H, t, 70);
    Vector2 dreF = V(W * .44f + sx, deck + sy), mikeF = V(W * .62f + sx, deck + sy);
    float fall = clampf((t - 3.0f) / .9f, 0, 1); fall = fall * fall * (3 - 2 * fall);   /* ease into the fall */
    /* blood spreads under Dre from the shot */
    float bg = clampf((t - 3.1f) / 2.2f, 0, 1);
    drawHuman(mikeF, k, 0, mikeLook());
    drawHuman(dreF, k, fall, dreLook());
    /* blood spreads on the deck under and around Dre, drawn over him so it reads */
    if (bg > 0) {
        DrawEllipse((int)(dreF.x + 30 * k * fall), (int)(deck + 5), 10 + 80 * bg * k, 4 + 7 * bg, (Color){ 120, 8, 16, 235 });
        DrawEllipse((int)(dreF.x + 30 * k * fall), (int)(deck + 4), 5 + 40 * bg * k, 2 + 3 * bg, (Color){ 190, 24, 34, 255 });
    }
    /* Mike's gun arm and the shot: muzzle flash at his hand, a tracer to Dre's chest */
    if (t > 2.35f && t < 3.2f) {
        Vector2 hand = vadd(mikeF, rotL(-13 * k, -40 * k, 0));
        Vector2 chest = vadd(dreF, rotL(0, -54 * k * (1 - fall), fall * (PI_F / 2.f)));
        DrawLineEx(hand, V(chest.x, chest.y), 1.6f, (Color){ 200, 200, 210, 200 });
        if (t >= 2.9f) {
            float f = clampf(1 - (t - 2.9f) / .3f, 0, 1);
            DrawCircleV(hand, 22 * k * f + 4, ColorAlpha((Color){ 255, 220, 120, 255 }, f));
            DrawCircleV(hand, 9 * k * f + 2, (Color){ 255, 255, 240, 255 });
        }
    }
    if (t > 2.9f && t < 3.25f) DrawRectangle(0, 0, W, H, (Color){ 255, 255, 255, (unsigned char)(200 * (1 - (t - 2.9f) / .35f)) });
    letterbox(W, H);
    if (!shotFired && t >= 2.9f) { shotFired = true; sfxUI(SFX_SHOTGUN, 1.f); }
    sub(W, H, "", "Last job. Marina pier, two in the morning.", t, .5f, 2.6f);
    sub(W, H, "Mike", "Stay with me, D. Look at me.", t, 5.0f, 8.2f);
    sub(W, H, "", "Dre.", t, 3.7f, 5.0f);
    sub(W, H, "", "The city kept its lights on.", t, 8.5f, 10.6f);
    if (t < .8f) DrawRectangle(0, 0, W, H, (Color){ 0, 0, 0, (unsigned char)(255 * (1 - t / .8f)) });   /* fade in */
    if (t > 10.8f) DrawRectangle(0, 0, W, H, (Color){ 0, 0, 0, (unsigned char)(255 * clampf((t - 10.8f) / 2.2f, 0, 1)) });
}
/* the final card: the pier after the shot, a restart and nothing else */
static void finalCard(int W, int H) {
    float t = (float)GetTime();
    ClearBackground(BLACK);
    float horizon = H * .56f, deck = H * .74f, k = H / 720.f * 1.5f;
    skyline(W, H, t, 0, 0, horizon);
    marina(W, H, t, horizon, deck);
    rain(W, H, t, 60);
    drawHuman(V(W * .44f, deck), k, 1.f, dreLook());
    DrawEllipse((int)(W * .44f + 30 * k), (int)(deck + 4), 78 * k, 9, (Color){ 120, 8, 16, 230 });
    DrawRectangle(0, 0, W, H, (Color){ 0, 0, 0, 140 });
    DrawRectangleGradientV(0, H / 2 - 140, W, 280, (Color){ 0, 0, 0, 0 }, (Color){ 0, 0, 0, 200 });
    const char *l1 = "DRE IS GONE"; int f1 = H / 9;
    DrawText(l1, W / 2 - MeasureText(l1, f1) / 2 + 3, H / 2 - f1 / 2 + 3, f1, (Color){ 60, 0, 0, 255 });
    DrawText(l1, W / 2 - MeasureText(l1, f1) / 2, H / 2 - f1 / 2, f1, (Color){ 210, 40, 45, 255 });
    const char *l2 = "The story of Dre ends in Little Getos.";
    DrawText(l2, W / 2 - MeasureText(l2, H / 32) / 2, H / 2 + f1 / 2 + 10, H / 32, (Color){ 210, 210, 220, 255 });
    unsigned char pulse = (unsigned char)(150 + 100 * (0.5f + 0.5f * sinf(t * 3.f)));
    const char *l3 = "[ENTER] restart";
    DrawText(l3, W / 2 - MeasureText(l3, H / 30) / 2, H / 2 + f1 / 2 + 60, H / 30, (Color){ 255, 220, 120, pulse });
}
static void cutDraw(void) {
    if (cutDeath) { deathDraw(); return; }
    int W_ = GetScreenWidth(), H_ = GetScreenHeight(), k = 0; (void)k;
    ClearBackground(BLACK);
    skyline(W_, H_, (float)GetTime(), 0, 0, H_ * .6f);
    rain(W_, H_, (float)GetTime(), 45);
    DrawRectangle(0, 0, W_, H_, (Color){ 0, 0, 0, 120 });
    DrawCircleGradientV(V(W_ / 2.f, H_ / 2.f), H_ * 0.7f, (Color){ 34, 24, 14, 90 }, (Color){ 0, 0, 0, 0 });
    /* Dre, in his own look, at the bottom left of the ending */
    drawHuman(V(W_ * .08f, H_ - 30), H_ / 720.f * 1.3f, 0, dreLook());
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
        if (cutType[i] != 3 && cutType[i] != 0 && y > -200 && y < H_ + 200) {   /* headings only: paragraphs are wrapped above */
            DrawText(cutL[i], W_ / 2 - MeasureText(cutL[i], fs) / 2 + 2, (int)y + 2, fs, (Color){ 0, 0, 0, 200 });
            DrawText(cutL[i], W_ / 2 - MeasureText(cutL[i], fs) / 2, (int)y, fs, col);
        }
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
    int W_ = GetScreenWidth(), H_ = GetScreenHeight();
    if (finalDeath) { finalCard(W_, H_); return; }
    ClearBackground((Color){ 255, 190, 90, 255 });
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

