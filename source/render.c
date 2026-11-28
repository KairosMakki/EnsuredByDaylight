/* =====================================================================
   render.c -- sprite-level drawing for cars, peds, the player, buildings
   =====================================================================
     * drawCar()/drawPedAt()/drawPlayer()   procedural top-down sprites
                                            (no textures -- shapes built
                                            from primitives + shade()).
     * drawBuilding()                       building footprint + roof/
                                            windows, including burning/
                                            burnt states.
     * drawMarker()                         the pulsing objective/waypoint
                                            marker used by missions and the
                                            map.
     * cycleApp()/drawAppear()               the title-screen character
                                            appearance customiser.

   This file draws individual entities; drawWorld()/drawHUD() (which call
   into these) live in heist_render.c alongside the rest of the frame
   composition, since the heist interior/exterior views share that draw
   path. Depends on: entities.c/world.c for the data being drawn,
   math_util.c (shade). */
/* protagonist look (customisable on the title screen with C). Default: deep-brown skin.
   Declared up here (rather than down by drawPlayer/drawAppear, where they used to live) so
   drawBike() can also reach them to render the player riding a motorcycle. */
static const Color APP_SKIN[5] = { { 70, 44, 30, 255 }, { 92, 58, 40, 255 }, { 120, 80, 55, 255 }, { 150, 105, 72, 255 }, { 180, 130, 95, 255 } };
static const Color APP_TOP[6] = { { 235, 195, 40, 255 }, { 40, 90, 200, 255 }, { 200, 40, 40, 255 }, { 230, 230, 230, 255 }, { 60, 160, 90, 255 }, { 35, 35, 40, 255 } };
static const Color APP_JACKET[6] = { { 0, 0, 0, 0 }, { 30, 30, 35, 255 }, { 120, 40, 40, 255 }, { 70, 90, 60, 255 }, { 160, 120, 60, 255 }, { 50, 60, 90, 255 } };
static const char *APP_HAIR[4] = { "Short", "Afro", "Cornrows", "Bald" };
static struct { int skin, hair, top, jacket; } app = { 0, 0, 0, 0 };
static bool appearOn = false; static int appRow = 0;
/* a seated rider sketched on top of a bike: helmeted head, torso leaning into the handlebars,
   knees tucked against the tank. driver==1 uses the player's customised look; driver==2 (an
   NPC bike in traffic/pursuit) gets a stable per-instance look hashed from the car's own
   address, so the same bike keeps the same rider from frame to frame without needing to
   store extra state on Car. */
static void drawBikeRider(const Car *c) {
    Vector2 f = vang(c->ang), s = V(-f.y, f.x), seat = vadd(c->p, vmul(f, -c->len * .04f)); float deg = c->ang * RAD2DEG;
    Color shirt, skin, helmet;
    if (c->driver == 1) { shirt = pl.hurt > 0 ? (Color){ 255, 255, 255, 255 } : (app.jacket > 0 ? APP_JACKET[app.jacket] : APP_TOP[app.top]); skin = APP_SKIN[app.skin]; helmet = shade(shirt, -50); }
    else { uint32_t h = hsh((int)((uintptr_t)c & 0xFFFF), (int)(((uintptr_t)c >> 16) & 0xFFFF), 303);
        static const Color jk[5] = { { 35, 35, 40, 255 }, { 120, 30, 30, 255 }, { 40, 60, 110, 255 }, { 60, 90, 60, 255 }, { 90, 70, 40, 255 } };
        shirt = jk[h % 5]; skin = APP_SKIN[(h >> 4) % 5]; helmet = shade(jk[(h >> 8) % 5], 20); }
    DrawEllipse((int)seat.x + 2, (int)seat.y + 2, c->wid * .34f, c->wid * .22f, (Color){ 0, 0, 0, 70 }); /* rider's own ground shadow, separate from the bike's */
    for (int k = -1; k <= 1; k += 2) { Vector2 knee = vadd(vadd(seat, vmul(f, c->len * .14f)), vmul(s, k * c->wid * .22f)); DrawCircleV(knee, 2.2f, shade(shirt, -25)); } /* tucked knees either side of the tank */
    DrawRectanglePro((Rectangle){ seat.x, seat.y, c->len * .34f, c->wid * .4f }, V(c->len * .1f, c->wid * .2f), deg, shirt); /* torso, leaned slightly forward over the bars */
    DrawCircleV(vadd(seat, vmul(f, c->len * .2f)), c->wid * .22f, helmet); /* helmeted head */
    DrawCircleV(vadd(seat, vmul(f, c->len * .26f)), c->wid * .1f, ColorAlpha((Color){ 140, 180, 210, 255 }, 200)); /* visor glint */
    (void)skin;
}
/* shared by drawCar/drawBike: the accumulated impact marks, drawn last (local car space ->
   world) so they read as scuffed paint/body creases on top of everything else. A dent only
   starts showing once there's some visible damage overall, so a single graze on an otherwise
   healthy car doesn't look like a hailstorm hit it. */
static void drawDents(const Car *c, float dr) {
    if (dr <= .08f) return;
    Vector2 f = vang(c->ang), s = V(-f.y, f.x); int nd = c->dentN < MAXDENT ? c->dentN : MAXDENT;
    for (int k = 0; k < nd; k++) {
        Vector2 dp = vadd(vadd(c->p, vmul(f, c->dent[k].x)), vmul(s, c->dent[k].y)); float sev = c->dentSev[k];
        DrawEllipse((int)dp.x, (int)dp.y, 3.5f + 3.5f * sev, 2.5f + 2.5f * sev, ColorAlpha(shade(c->col, -70), (int)(150 + 60 * sev)));
        DrawEllipse((int)(dp.x - 1), (int)(dp.y - 1), 1.3f + sev, 1.f + sev, ColorAlpha(shade(c->col, 55), (int)(90 * sev))); /* a sliver of bare metal catching the light on the crease's high side */
    }
}
static void drawBike(const Car *c) {
    float deg = c->ang * RAD2DEG; Vector2 f = vang(c->ang), s = V(-f.y, f.x);
    float dr = clampf(1.f - c->hp / c->maxHp, 0.f, 1.f);
    DrawCircleV(vadd(c->p, V(2, 2)), c->wid * .5f, (Color){ 0, 0, 0, 55 });
    DrawCircleV(vadd(c->p, vmul(f, c->len * .36f)), c->wid * .4f, (Color){ 0, 0, 0, 160 });
    DrawCircleV(vsub(c->p, vmul(f, c->len * .36f)), c->wid * .4f, (Color){ 0, 0, 0, 160 });
    DrawRectanglePro((Rectangle){ c->p.x + 2, c->p.y + 2, c->len * .78f, c->wid * .5f }, V(c->len * .39f, c->wid * .25f), deg, (Color){ 0, 0, 0, 70 });
    DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len * .78f, c->wid * .5f }, V(c->len * .39f, c->wid * .25f), deg, c->col);
    { Vector2 hp = vsub(c->p, vmul(s, c->wid * .14f)); DrawRectanglePro((Rectangle){ hp.x, hp.y, c->len * .72f, c->wid * .14f }, V(c->len * .36f, c->wid * .07f), deg, ColorAlpha(shade(c->col, 55), 140)); }
    if (c->wreck) { DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len * .5f, c->wid * .4f }, V(c->len * .25f, c->wid * .2f), deg, (Color){ 15, 15, 15, 255 }); return; }
    if (c->driver != 0) drawBikeRider(c); /* only an occupied bike (player or NPC) shows a rider -- a parked/empty one stays bare */
    DrawCircleV(vadd(c->p, vmul(f, c->len * .36f)), 3, (Color){ 20, 20, 20, 255 });
    DrawCircleV(vsub(c->p, vmul(f, c->len * .36f)), 3, (Color){ 20, 20, 20, 255 });
    bool frontLampOut = dr > .55f && (hsh((int)((uintptr_t)c & 0xFFFF), (int)(((uintptr_t)c >> 16) & 0xFFFF), 707) % 2 == 0);
    DrawCircleV(vadd(c->p, vmul(f, c->len * .5f - 1)), 1.8f, frontLampOut ? (Color){ 40, 38, 36, 255 } : (Color){ 255, 245, 190, 255 });
    DrawCircleV(vsub(c->p, vmul(f, c->len * .5f - 1)), 1.6f, (Color){ 200, 30, 30, 255 });
    if (c->flat) { Vector2 fw = vadd(c->p, vmul(f, c->len * .36f)); DrawCircleV(fw, c->wid * .22f, (Color){ 60, 55, 50, 255 }); } /* a flat front tire shows as a squashed, duller front wheel */
    drawDents(c, dr);
    (void)s;
}
static void drawCar(const Car *c) {
    if (c->bike) { drawBike(c); return; }
    float deg = c->ang * RAD2DEG; Vector2 f = vang(c->ang), s = V(-f.y, f.x), o = V(c->len / 2, c->wid / 2); float na = nightAmt();
    /* dr: 0 = showroom fresh, 1 = about to wreck. Drives every damage-state visual below --
       crumpled nose, spidered windshield, blown headlight, hanging bumper -- all read off this
       one ratio so a beat-up muscle car and a beat-up van look equally beat up at equal % hp. */
    float dr = clampf(1.f - c->hp / c->maxHp, 0.f, 1.f);
    uint32_t dh = hsh((int)((uintptr_t)c & 0xFFFF), (int)(((uintptr_t)c >> 16) & 0xFFFF), 707); /* stable per-slot pick of which headlight/corner gives out first */
    DrawEllipse((int)(c->p.x + 2), (int)(c->p.y + 2), c->len * .52f, c->wid * .46f, (Color){ 0, 0, 0, 65 });
    DrawRectanglePro((Rectangle){ c->p.x + 3, c->p.y + 3, c->len, c->wid }, o, deg, (Color){ 0, 0, 0, 80 });
    DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len, c->wid }, o, deg, c->col);
    /* body gradient: brighter crown, darker rocker panel, so the flat rect reads as a rounded shell */
    DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len * .94f, c->wid * .3f }, V(c->len * .47f, c->wid * .62f), deg, ColorAlpha(shade(c->col, 50), 130));
    DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len * .94f, c->wid * .16f }, V(c->len * .47f, c->wid * -.42f), deg, ColorAlpha(shade(c->col, -55), 110));
    if (c->wreck) { DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len * .6f, c->wid * .6f }, V(c->len * .3f, c->wid * .3f), deg, (Color){ 15, 15, 15, 255 }); return; }
    /* past half damage the nose is visibly caved in, growing with dr; drawn before the glass/
       trim so the crumple reads as part of the bodywork rather than a decal on top of it */
    if (dr > .5f) { Vector2 nose = vadd(c->p, vmul(f, c->len * .40f)); float nw = c->len * .18f * dr; DrawRectanglePro((Rectangle){ nose.x, nose.y, nw, c->wid * .88f }, V(nw * .5f, c->wid * .44f), deg, ColorAlpha(shade(c->col, -60), 210)); }
    Color glass = { 30, 40, 55, 255 };
    DrawRectanglePro((Rectangle){ c->p.x - f.x * 2, c->p.y - f.y * 2, c->len * .42f, c->wid * .78f }, V(c->len * .21f, c->wid * .39f), deg, shade(c->col, -45));
    DrawRectanglePro((Rectangle){ c->p.x + f.x * c->len * .2f, c->p.y + f.y * c->len * .2f, c->len * .1f, c->wid * .72f }, V(c->len * .05f, c->wid * .36f), deg, glass);
    DrawRectanglePro((Rectangle){ c->p.x - f.x * 1, c->p.y - f.y * 1, c->len * .14f, c->wid * .2f }, V(c->len * .24f, c->wid * .3f), deg, ColorAlpha(WHITE, 90));
    /* spiderwebbed windshield once the body's taken a real beating: a few cracks radiating
       out from the same stable point, longer the worse off the car is */
    if (dr > .35f) {
        Vector2 wc = vadd(c->p, vmul(f, c->len * .22f)); int nc = 2 + (int)(dh % 3);
        for (int k = 0; k < nc; k++) { float a0 = c->ang + (float)k * (2 * PI_F / nc) + 0.3f; Vector2 e = vadd(wc, vmul(V(cosf(a0), sinf(a0)), c->wid * .3f * dr)); DrawLineEx(wc, e, 1.f, ColorAlpha(WHITE, 150)); }
    }
    /* wheels peeking out at the corners; a flat tire (see cars.c's Car.flat) shows as one
       specific, stable corner squashed down to a duller stub */
    for (int k = -1; k <= 1; k += 2) for (int j = -1; j <= 1; j += 2) {
        Vector2 wp = vadd(vadd(c->p, vmul(f, j * c->len * .32f)), vmul(s, k * c->wid * .46f));
        bool flatHere = c->flat && j > 0 && ((dh >> 3) & 1) == (k > 0 ? 1u : 0u);
        float wh = flatHere ? c->wid * .08f : c->wid * .13f;
        DrawRectanglePro((Rectangle){ wp.x, wp.y, c->len * .16f, wh }, V(c->len * .08f, wh * .5f), deg, flatHere ? (Color){ 75, 65, 58, 255 } : (Color){ 18, 18, 20, 255 });
    }
    for (int k = -1; k <= 1; k += 2) {
        Vector2 hpos = vadd(vadd(c->p, vmul(f, c->len / 2 - 1)), vmul(s, k * c->wid * .33f));
        bool lampOut = dr > .6f && (dh % 2 == (uint32_t)(k > 0 ? 0 : 1));
        if (lampOut) DrawCircleV(hpos, 2, (Color){ 40, 38, 36, 255 });
        else { DrawCircleV(hpos, 2, (Color){ 255, 245, 190, 255 }); if (na > .1f) DrawCircleV(hpos, 5, ColorAlpha((Color){ 255, 240, 180, 255 }, na * 110)); }
        Vector2 tpos = vadd(vsub(c->p, vmul(f, c->len / 2 - 1)), vmul(s, k * c->wid * .33f));
        DrawCircleV(tpos, 1.6f, (Color){ 200, 30, 30, 255 }); if (na > .1f) DrawCircleV(tpos, 3.5f, ColorAlpha((Color){ 220, 30, 30, 255 }, na * 130));
    }
    if (c->kind == 1) { bool a = sinf((float)GetTime() * 14) > 0; DrawRectanglePro((Rectangle){ c->p.x, c->p.y, 5, c->wid * .8f }, V(2.5f, c->wid * .4f), deg, (Color){ 20, 20, 25, 255 }); DrawCircleV(vadd(c->p, vmul(s, -4)), 3, a ? (Color){ 255, 40, 40, 255 } : (Color){ 90, 20, 20, 255 }); DrawCircleV(vadd(c->p, vmul(s, 4)), 3, a ? (Color){ 20, 20, 100, 255 } : (Color){ 60, 100, 255, 255 }); }
    if (c->model == 8) { Vector2 cc = vadd(c->p, vmul(f, c->len * .3f)); DrawRectanglePro((Rectangle){ cc.x, cc.y, c->len * .2f, c->wid * .85f }, V(c->len * .1f, c->wid * .425f), deg, shade(c->col, -25)); }
    if (c->model == 9) for (int k = 0; k < 6; k++) { Vector2 wc = vadd(c->p, vmul(f, c->len * (-.36f + .14f * k))); DrawRectanglePro((Rectangle){ wc.x, wc.y, c->len * .08f, c->wid * .7f }, V(c->len * .04f, c->wid * .35f), deg, (Color){ 40, 50, 70, 255 }); }
    if (c->model == 4) DrawRectanglePro((Rectangle){ c->p.x, c->p.y, 6, 4 }, V(3, 2), deg, (Color){ 30, 30, 30, 255 });
    if (c->kind == 3) DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len * .22f, c->wid * .4f }, V(c->len * .11f, c->wid * .2f), deg, (Color){ 255, 255, 255, 255 });
    /* a rear bumper hanging by a thread once the car's nearly wrecked, swaying a little so it
       doesn't read as a static decal */
    if (dr > .78f) { Vector2 tail = vsub(c->p, vmul(f, c->len * .52f)); float sway = sinf((float)GetTime() * 3 + (float)(dh % 100)) * 6; DrawRectanglePro((Rectangle){ tail.x, tail.y, c->len * .16f, c->wid * .22f }, V(c->len * .08f, c->wid * .11f), deg + sway, shade(c->col, -65)); }
    drawDents(c, dr); /* on top of everything else: scuffed paint/body creases from specific impacts */
}
/* ---- walk cycle -------------------------------------------------------
   Top-down, so the "walk" is read from the feet and arms: shoes alternate forward/back along
   the facing direction (lifting slightly as they swing through), hands swing opposite to the
   leg on the same side, and the torso rolls a touch side to side. `g->amp` scales everything,
   so a standing figure falls back to the old static pose and a sprint takes longer strides. */
static Vector2 walkSway(Vector2 p, Vector2 s, const Gait *g) { return vadd(p, vmul(s, sinf(g->phase) * .7f * g->amp)); }
static void drawWalkLegs(Vector2 p, Vector2 f, Vector2 s, float deg, const Gait *g) {
    Color pants = { 44, 42, 54, 255 }, shoe = { 30, 26, 24, 235 };
    for (int k = -1; k <= 1; k += 2) {
        float ph = g->phase + (k > 0 ? 0.f : PI_F), sw = sinf(ph) * 4.8f * g->amp, lift = fmaxf(0.f, cosf(ph)) * g->amp;
        Vector2 foot = vadd(vadd(p, vmul(f, -3.5f + sw)), vmul(s, k * 2.2f));
        if (g->amp > .05f) DrawLineEx(vadd(p, vmul(s, k * 1.8f)), foot, 2.4f, pants);
        DrawRectanglePro((Rectangle){ foot.x, foot.y, 4.4f + lift * .8f, 2.8f + lift * .5f }, V((4.4f + lift * .8f) / 2, (2.8f + lift * .5f) / 2), deg, shoe);
    }
}
static void drawWalkArms(Vector2 p, Vector2 f, Vector2 s, Color sleeve, Color skin, bool gun, const Gait *g) {
    for (int k = -1; k <= 1; k += 2) {
        Vector2 sh = vadd(p, vmul(s, k * 5.5f)), hand;
        if (gun && k > 0) hand = vadd(vadd(p, vmul(f, 9.f)), vmul(s, 1.8f)); /* trigger arm stays out front, steady */
        else { float sw = sinf(g->phase + (k > 0 ? PI_F : 0.f)) * 3.6f * g->amp; hand = vadd(vadd(p, vmul(f, sw)), vmul(s, k * (7.6f - .15f * fabsf(sw)))); }
        DrawLineEx(sh, hand, 2.6f, sleeve); DrawCircleV(hand, 1.7f, skin);
    }
}
static void drawPedAt(Vector2 p, float ang, Color shirt, Color skin, bool gun, bool dead, const Gait *g) {
    if (dead) { DrawEllipse((int)p.x, (int)p.y, 9, 6, (Color){ 120, 10, 10, 200 }); DrawEllipse((int)p.x, (int)p.y, 6, 4, shirt); DrawCircleV(vadd(p, V(5, 0)), 3, skin); return; }
    Vector2 f = vang(ang), s = V(-f.y, f.x); float deg = ang * RAD2DEG;
    DrawEllipse((int)p.x + 2, (int)p.y + 2, 7, 4, (Color){ 0, 0, 0, 60 });
    drawWalkLegs(p, f, s, deg, g);
    Vector2 b = walkSway(p, s, g); /* everything above the legs shares the swayed centre */
    DrawRectanglePro((Rectangle){ b.x, b.y, 7, 14 }, V(3.5f, 7), deg, shirt);
    DrawRectanglePro((Rectangle){ b.x, b.y, 7, 7 }, V(3.5f, 10.3f), deg, ColorAlpha(shade(shirt, -35), 160)); /* shadowed lower torso = cheap depth */
    drawWalkArms(b, f, s, shade(shirt, -15), skin, gun, g);
    DrawCircleV(b, 4.2f, skin); DrawCircleV(b, 4.2f, (Color){ 0, 0, 0, 25 }); /* subtle head shading (ColorAlpha takes 0..1, so the old ColorAlpha(BLACK, 25) was opaque black) */
    if (gun) DrawRectanglePro((Rectangle){ b.x + cosf(ang) * 5, b.y + sinf(ang) * 5, 12, 3 }, V(0, 1.5f), deg, (Color){ 30, 30, 30, 255 });
}
static void cycleApp(int row, int d) {
    int *f[4] = { &app.skin, &app.hair, &app.top, &app.jacket }; int n[4] = { 5, 4, 6, 6 };
    *f[row] = (*f[row] + d + n[row]) % n[row];
}
static void drawPlayer(void) {
    /* every part is centred on b (pl.p plus the walk sway) and drawn in a fixed order, so nothing drifts off the head */
    Vector2 p = pl.p, f = vang(pl.ang), s = V(-f.y, f.x); float deg = pl.ang * RAD2DEG;
    Color top = pl.hurt > 0 ? (Color){ 255, 255, 255, 255 } : APP_TOP[app.top];
    Color skin = APP_SKIN[app.skin], hair = { 20, 16, 14, 255 };
    DrawEllipse((int)p.x + 2, (int)p.y + 2, 7, 4, (Color){ 0, 0, 0, 60 });
    drawWalkLegs(p, f, s, deg, &pl.gt);
    Vector2 b = walkSway(p, s, &pl.gt);
    DrawRectanglePro((Rectangle){ b.x, b.y, 7, 14 }, V(3.5f, 7), deg, top);
    DrawRectanglePro((Rectangle){ b.x, b.y, 7, 7 }, V(3.5f, 10.3f), deg, ColorAlpha(shade(top, -35), 150));
    if (app.jacket > 0) DrawRectanglePro((Rectangle){ b.x, b.y, 7, 14 }, V(2.5f, 5.5f), deg, APP_JACKET[app.jacket]);
    drawWalkArms(b, f, s, app.jacket > 0 ? APP_JACKET[app.jacket] : shade(top, -15), skin, pl.wep != 0, &pl.gt);
    if (app.hair == 1) DrawCircleV(b, 7.0f, hair);
    else if (app.hair == 0 || app.hair == 2) DrawCircleV(b, 5.0f, hair);
    if (app.hair == 2) { /* three cornrow lines running back from the crown */
        for (int k = -1; k <= 1; k++) DrawLineEx(vadd(b, vmul(s, k * 2.2f)), vsub(b, vmul(f, 4.5f)), 1.0f, (Color){ 60, 50, 45, 255 });
    }
    DrawCircleV(b, 4.2f, skin);
    if (pl.wep != 0) DrawRectanglePro((Rectangle){ b.x + f.x * 5, b.y + f.y * 5, 12, 3 }, V(0, 1.5f), deg, (Color){ 30, 30, 30, 255 });
}
static void drawAppear(int row) {
    int W_ = GetScreenWidth(), H_ = GetScreenHeight(), bx = W_ / 2 - 360, by = H_ / 2 - 190;
    DrawRectangle(bx, by, 720, 380, (Color){ 10, 12, 18, 245 });
    DrawRectangleLinesEx((Rectangle){ (float)bx, (float)by, 720, 380 }, 2, (Color){ 255, 210, 80, 255 });
    DrawText("CHARACTER", bx + 20, by + 14, 26, (Color){ 255, 220, 120, 255 });
    const char *lab[4] = { "Skin", "Hair", "Top", "Jacket" };
    char val[4][24];
    snprintf(val[0], 24, "tone %d", app.skin + 1);
    snprintf(val[1], 24, "%s", APP_HAIR[app.hair]);
    snprintf(val[2], 24, "colour %d", app.top + 1);
    if (app.jacket == 0) snprintf(val[3], 24, "none"); else snprintf(val[3], 24, "colour %d", app.jacket);
    for (int r = 0; r < 4; r++) {
        int y = by + 70 + r * 60; Color c = r == row ? (Color){ 255, 220, 120, 255 } : WHITE;
        DrawText(r == row ? ">" : " ", bx + 20, y, 24, c); DrawText(lab[r], bx + 46, y, 22, c);
        DrawText("<   >", bx + 230, y, 22, c); DrawText(val[r], bx + 300, y, 22, c);
    }
    int px = bx + 560, py = by + 210;
    DrawCircleV(V((float)px, (float)py - 80), 40, APP_SKIN[app.skin]);
    if (app.hair == 1) DrawCircleV(V((float)px, (float)py - 92), 40, (Color){ 20, 16, 14, 255 });
    DrawRectangle(px - 55, py - 30, 110, 120, APP_TOP[app.top]);
    if (app.jacket > 0) DrawRectangle(px - 40, py - 30, 80, 110, APP_JACKET[app.jacket]);
    DrawCircleV(V((float)px, (float)py - 80), 40, APP_SKIN[app.skin]);
    if (app.hair == 0 || app.hair == 2) DrawRectangle(px - 34, py - 112, 68, 16, (Color){ 20, 16, 14, 255 });
    DrawText("LEFT/RIGHT change   UP/DOWN pick   C close", bx + 20, by + 330, 16, (Color){ 200, 200, 210, 255 });
}
static void drawBuilding(const Building *b) {
    float x = (float)(b->x * TILE), y = (float)(b->y * TILE), w = (float)(b->w * TILE), h = (float)(b->h * TILE); int off = b->kind == D_DOWN ? 10 : 6;
    float na = nightAmt();
    drawSoftShadowRect(x + off, y + off, w, h, 3, b->kind == D_DOWN ? 150 : 100);
    Color c = b->burnt ? (Color){ 48, 44, 42, 255 } : b->col;
    /* base facade: subtle top-lit gradient instead of a flat fill, plus a darker footing band for weight */
    drawVGradient(x, y, w, h, shade(c, b->kind == D_DOWN ? 20 : 10), shade(c, -16));
    DrawRectangle((int)x, (int)(y + h - 6), (int)w, 6, shade(c, -34));
    DrawRectangleLinesEx((Rectangle){ x, y, w, h }, 2, shade(c, -45));
    /* corner highlight (AO-ish: light catches the near/top edges, shadow pools opposite) */
    DrawRectangle((int)x, (int)y, (int)w, 2, ColorAlpha(shade(c, 60), .5f));
    DrawRectangle((int)x, (int)y, 2, (int)h, ColorAlpha(shade(c, 60), .4f));
    DrawRectangle((int)(x + w - 2), (int)y, 2, (int)h, ColorAlpha(BLACK, .22f));
    Color r2 = shade(c, 18); DrawRectangle((int)x + 5, (int)y + 5, (int)w - 10, (int)h - 10, ColorAlpha(r2, 160));
    if (b->kind == D_DOWN) {
        DrawRectangle((int)x + 12, (int)y + 12, (int)w - 24, (int)h - 24, shade(c, 28));
        DrawRectangleLines((int)x + 12, (int)y + 12, (int)w - 24, (int)h - 24, shade(c, -30));
        /* a real window grid: glass tint by day, warm lit squares at night, scattered dark (closed blinds) */
        int cols = (int)clampf((w - 24) / 14.f, 2, 40), rows = (int)clampf((h - 24) / 14.f, 2, 40);
        float gw = (w - 28) / cols, gh = (h - 28) / rows;
        Color glassDay = shade(c, -34), glassLit = (Color){ 255, 205, 110, 255 };
        for (int ry = 0; ry < rows; ry++) for (int rx = 0; rx < cols; rx++) {
            uint32_t hh = hsh(b->x * 31 + rx, b->y * 17 + ry, 77);
            float wx = x + 16 + rx * gw, wy = y + 16 + ry * gh, ww = gw - 4, wh = gh - 4; if (ww < 2 || wh < 2) continue;
            bool lit = na > .08f && (hh % 5 == 0);
            Color wc = lit ? ColorAlpha(glassLit, 170 + 80 * na) : ColorAlpha(glassDay, (hh % 9 == 0) ? 255 : 210);
            DrawRectangle((int)wx, (int)wy, (int)ww, (int)wh, wc);
            if (!lit) DrawRectangle((int)wx, (int)wy, (int)ww, 1, ColorAlpha(shade(c, 60), 90));
        }
        /* rooftop clutter: AC units / water tank, seeded so it's stable per building */
        uint32_t rh2 = hsh(b->x, b->y, 201);
        if (b->h >= 5 && rh2 % 3 == 0) { float tx = x + 10 + (rh2 % (unsigned)(w > 24 ? (int)w - 20 : 4)); DrawRectangle((int)tx, (int)y - 6, 10, 8, shade(c, -50)); DrawCircleV(V(tx + 5, y - 6), 5, shade(c, -40)); }
    }
    else if (b->kind == D_RES) {
        /* pitched roof cap + a proper door + a handful of windows instead of a plain X */
        DrawTriangle(V(x - 2, y), V(x + w + 2, y), V(x + w / 2, y - 12), shade(c, -20));
        DrawTriangleLines(V(x - 2, y), V(x + w + 2, y), V(x + w / 2, y - 12), shade(c, -55));
        int cols = (int)clampf((w - 16) / 18.f, 1, 10);
        for (int k = 0; k < cols; k++) {
            float wx = x + 8 + k * (w - 16) / cols, ww = (w - 16) / cols - 6;
            if (ww < 4) continue;
            uint32_t hh = hsh(b->x + k, b->y, 44); bool lit = na > .08f && hh % 3 != 0;
            DrawRectangle((int)wx, (int)y + 10, (int)ww, 12, lit ? ColorAlpha((Color){ 255, 205, 110, 255 }, 170 + 80 * na) : shade(c, -32));
            DrawRectangleLines((int)wx, (int)y + 10, (int)ww, 12, shade(c, -45));
        }
        float dw = clampf(w * .22f, 10, 22); DrawRectangle((int)(x + w / 2 - dw / 2), (int)(y + h - 20), (int)dw, 20, shade(c, -42));
        DrawCircleV(V(x + w / 2 + dw * .3f, y + h - 10), 1.6f, shade(c, 60));
    }
    else { /* industrial: corrugated siding + loading-dock stripe + roof vents */
        for (float k = x + 16; k < x + w - 6; k += 16) DrawLine((int)k, (int)y + 6, (int)k, (int)(y + h - 6), shade(c, -28));
        DrawRectangle((int)x, (int)(y + h * .72f), (int)w, 6, (Color){ 230, 190, 40, 220 });
        for (int k = 0; k < (int)(w / 40); k++) DrawRectangle((int)(x + 20 + k * 40), (int)y + 4, 14, 10, shade(c, -45));
    }
    if (b->special == 1) { int tw = MeasureText("GUNS", 20); DrawRectangle((int)(x + w / 2) - tw / 2 - 6, (int)(y + h / 2) - 13, tw + 12, 26, (Color){ 20, 20, 24, 200 }); DrawText("GUNS", (int)(x + w / 2 - tw / 2), (int)(y + h / 2 - 10), 20, (Color){ 255, 210, 90, 255 }); }
    if (b->special == 2) { DrawText("DAYLIGHT", (int)(x + w / 2 - MeasureText("DAYLIGHT", 26) / 2), (int)(y + h / 2 - 22), 26, (Color){ 255, 220, 120, 255 }); DrawText("ASSURANCE", (int)(x + w / 2 - MeasureText("ASSURANCE", 14) / 2), (int)(y + h / 2 + 6), 14, (Color){ 230, 230, 230, 255 }); }
    if (b->special == 5) { int tw = MeasureText("+ PHARMACY", 14); DrawRectangle((int)(x + w / 2) - tw / 2 - 6, (int)(y + h / 2) - 10, tw + 12, 20, (Color){ 10, 40, 25, 210 }); DrawText("+ PHARMACY", (int)(x + w / 2 - tw / 2), (int)(y + h / 2 - 7), 14, (Color){ 160, 255, 190, 255 }); }
    if (b->special == 4) DrawText("HOME", (int)(x + w / 2 - MeasureText("HOME", 14) / 2), (int)(y + h / 2 - 7), 14, (Color){ 255, 255, 255, 200 });
    if (b->burning) { float t = (float)GetTime(); DrawRectangle((int)x, (int)y, (int)w, (int)h, (Color){ 255, 90, 0, (unsigned char)(50 + 30 * sinf(t * 8)) }); for (int k = 0; k < 2; k++) DrawCircleV(V(x + w * (0.25f + 0.5f * (k)), y + 4), 6 + 3 * sinf(t * 9 + k), (Color){ 60, 55, 50, (unsigned char)(90 * (0.5f + 0.5f * sinf(t * 3 + k))) }); }
    if (b->kind != D_IND && !b->burnt && na <= .05f) for (int yy = (int)y + 12; yy < (int)(y + h) - 8; yy += 24) for (int xx = (int)x + 12; xx < (int)(x + w) - 8; xx += 24) if (hsh(xx, yy, 31) % 9 == 0) DrawRectangle(xx, yy, 3, 3, ColorAlpha(shade(c, -60), 70)); /* faint day-side grime speckle so facades aren't perfectly flat */
}
static void drawMarker(Vector2 p, Color c, float r) {
    float t = (float)GetTime(); float pr = r + 4 * sinf(t * 4);
    DrawCircleV(p, pr, ColorAlpha(c, 0.18f)); DrawCircleLines((int)p.x, (int)p.y, pr, ColorAlpha(c, 0.9f)); DrawCircleV(p, 5, c);
}
