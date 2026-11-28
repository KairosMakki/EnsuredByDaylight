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
static void drawBike(const Car *c) {
    float deg = c->ang * RAD2DEG; Vector2 f = vang(c->ang), s = V(-f.y, f.x);
    DrawCircleV(vadd(c->p, vmul(f, c->len * .36f)), c->wid * .4f, (Color){ 0, 0, 0, 160 });
    DrawCircleV(vsub(c->p, vmul(f, c->len * .36f)), c->wid * .4f, (Color){ 0, 0, 0, 160 });
    DrawRectanglePro((Rectangle){ c->p.x + 2, c->p.y + 2, c->len * .78f, c->wid * .5f }, V(c->len * .39f, c->wid * .25f), deg, (Color){ 0, 0, 0, 70 });
    DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len * .78f, c->wid * .5f }, V(c->len * .39f, c->wid * .25f), deg, c->col);
    if (c->wreck) { DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len * .5f, c->wid * .4f }, V(c->len * .25f, c->wid * .2f), deg, (Color){ 15, 15, 15, 255 }); return; }
    DrawCircleV(vadd(c->p, vmul(f, c->len * .36f)), 3, (Color){ 20, 20, 20, 255 });
    DrawCircleV(vsub(c->p, vmul(f, c->len * .36f)), 3, (Color){ 20, 20, 20, 255 });
    DrawCircleV(vadd(c->p, vmul(f, c->len * .5f - 1)), 1.8f, (Color){ 255, 245, 190, 255 });
    DrawCircleV(vsub(c->p, vmul(f, c->len * .5f - 1)), 1.6f, (Color){ 200, 30, 30, 255 });
    (void)s;
}
static void drawCar(const Car *c) {
    if (c->bike) { drawBike(c); return; }
    float deg = c->ang * RAD2DEG; Vector2 f = vang(c->ang), s = V(-f.y, f.x), o = V(c->len / 2, c->wid / 2);
    DrawRectanglePro((Rectangle){ c->p.x + 3, c->p.y + 3, c->len, c->wid }, o, deg, (Color){ 0, 0, 0, 80 });
    DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len, c->wid }, o, deg, c->col);
    if (c->wreck) { DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len * .6f, c->wid * .6f }, V(c->len * .3f, c->wid * .3f), deg, (Color){ 15, 15, 15, 255 }); return; }
    Color glass = { 30, 40, 55, 255 };
    DrawRectanglePro((Rectangle){ c->p.x - f.x * 2, c->p.y - f.y * 2, c->len * .42f, c->wid * .78f }, V(c->len * .21f, c->wid * .39f), deg, shade(c->col, -45));
    DrawRectanglePro((Rectangle){ c->p.x + f.x * c->len * .2f, c->p.y + f.y * c->len * .2f, c->len * .1f, c->wid * .72f }, V(c->len * .05f, c->wid * .36f), deg, glass);
    for (int k = -1; k <= 1; k += 2) { DrawCircleV(vadd(vadd(c->p, vmul(f, c->len / 2 - 1)), vmul(s, k * c->wid * .33f)), 2, (Color){ 255, 245, 190, 255 }); DrawCircleV(vadd(vsub(c->p, vmul(f, c->len / 2 - 1)), vmul(s, k * c->wid * .33f)), 1.6f, (Color){ 200, 30, 30, 255 }); }
    if (c->kind == 1) { bool a = sinf((float)GetTime() * 14) > 0; DrawRectanglePro((Rectangle){ c->p.x, c->p.y, 5, c->wid * .8f }, V(2.5f, c->wid * .4f), deg, (Color){ 20, 20, 25, 255 }); DrawCircleV(vadd(c->p, vmul(s, -4)), 3, a ? (Color){ 255, 40, 40, 255 } : (Color){ 90, 20, 20, 255 }); DrawCircleV(vadd(c->p, vmul(s, 4)), 3, a ? (Color){ 20, 20, 100, 255 } : (Color){ 60, 100, 255, 255 }); }
    if (c->model == 8) { Vector2 cc = vadd(c->p, vmul(f, c->len * .3f)); DrawRectanglePro((Rectangle){ cc.x, cc.y, c->len * .2f, c->wid * .85f }, V(c->len * .1f, c->wid * .425f), deg, shade(c->col, -25)); }
    if (c->model == 9) for (int k = 0; k < 6; k++) { Vector2 wc = vadd(c->p, vmul(f, c->len * (-.36f + .14f * k))); DrawRectanglePro((Rectangle){ wc.x, wc.y, c->len * .08f, c->wid * .7f }, V(c->len * .04f, c->wid * .35f), deg, (Color){ 40, 50, 70, 255 }); }
    if (c->model == 4) DrawRectanglePro((Rectangle){ c->p.x, c->p.y, 6, 4 }, V(3, 2), deg, (Color){ 30, 30, 30, 255 });
    if (c->kind == 3) DrawRectanglePro((Rectangle){ c->p.x, c->p.y, c->len * .22f, c->wid * .4f }, V(c->len * .11f, c->wid * .2f), deg, (Color){ 255, 255, 255, 255 });
}
static void drawPedAt(Vector2 p, float ang, Color shirt, Color skin, bool gun, bool dead) {
    if (dead) { DrawEllipse((int)p.x, (int)p.y, 9, 6, (Color){ 120, 10, 10, 200 }); DrawEllipse((int)p.x, (int)p.y, 6, 4, shirt); DrawCircleV(vadd(p, V(5, 0)), 3, skin); return; }
    DrawCircleV(vadd(p, V(2, 2)), 7, (Color){ 0, 0, 0, 60 });
    DrawRectanglePro((Rectangle){ p.x, p.y, 7, 14 }, V(3.5f, 7), ang * RAD2DEG, shirt);
    DrawCircleV(p, 4.2f, skin);
    if (gun) DrawRectanglePro((Rectangle){ p.x + cosf(ang) * 5, p.y + sinf(ang) * 5, 12, 3 }, V(0, 1.5f), ang * RAD2DEG, (Color){ 30, 30, 30, 255 });
}
/* ---- protagonist look (customisable on the title screen with C). Default: deep-brown skin. */
static const Color APP_SKIN[5] = { { 70, 44, 30, 255 }, { 92, 58, 40, 255 }, { 120, 80, 55, 255 }, { 150, 105, 72, 255 }, { 180, 130, 95, 255 } };
static const Color APP_TOP[6] = { { 235, 195, 40, 255 }, { 40, 90, 200, 255 }, { 200, 40, 40, 255 }, { 230, 230, 230, 255 }, { 60, 160, 90, 255 }, { 35, 35, 40, 255 } };
static const Color APP_JACKET[6] = { { 0, 0, 0, 0 }, { 30, 30, 35, 255 }, { 120, 40, 40, 255 }, { 70, 90, 60, 255 }, { 160, 120, 60, 255 }, { 50, 60, 90, 255 } };
static const char *APP_HAIR[4] = { "Short", "Afro", "Cornrows", "Bald" };
static struct { int skin, hair, top, jacket; } app = { 0, 0, 0, 0 };
static bool appearOn = false; static int appRow = 0;
static void cycleApp(int row, int d) {
    int *f[4] = { &app.skin, &app.hair, &app.top, &app.jacket }; int n[4] = { 5, 4, 6, 6 };
    *f[row] = (*f[row] + d + n[row]) % n[row];
}
static void drawPlayer(void) {
    /* every part is centred on pl.p and drawn in a fixed order, so nothing drifts off the head */
    Vector2 p = pl.p, f = vang(pl.ang), s = V(-f.y, f.x); float deg = pl.ang * RAD2DEG;
    Color top = pl.hurt > 0 ? (Color){ 255, 255, 255, 255 } : APP_TOP[app.top];
    Color skin = APP_SKIN[app.skin], hair = { 20, 16, 14, 255 };
    DrawCircleV(vadd(p, V(2, 2)), 7, (Color){ 0, 0, 0, 60 });
    DrawRectanglePro((Rectangle){ p.x, p.y, 7, 14 }, V(3.5f, 7), deg, top);
    if (app.jacket > 0) DrawRectanglePro((Rectangle){ p.x, p.y, 7, 14 }, V(2.5f, 5.5f), deg, APP_JACKET[app.jacket]);
    if (app.hair == 1) DrawCircleV(p, 7.0f, hair);
    else if (app.hair == 0 || app.hair == 2) DrawCircleV(p, 5.0f, hair);
    if (app.hair == 2) { /* three cornrow lines running back from the crown */
        for (int k = -1; k <= 1; k++) DrawLineEx(vadd(p, vmul(s, k * 2.2f)), vsub(p, vmul(f, 4.5f)), 1.0f, (Color){ 60, 50, 45, 255 });
    }
    DrawCircleV(p, 4.2f, skin);
    if (pl.wep != 0) DrawRectanglePro((Rectangle){ p.x + f.x * 5, p.y + f.y * 5, 12, 3 }, V(0, 1.5f), deg, (Color){ 30, 30, 30, 255 });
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
    DrawRectangle((int)x + off, (int)y + off, (int)w, (int)h, (Color){ 0, 0, 0, 75 });
    Color c = b->burnt ? (Color){ 48, 44, 42, 255 } : b->col;
    DrawRectangle((int)x, (int)y, (int)w, (int)h, c); DrawRectangleLinesEx((Rectangle){ x, y, w, h }, 2, shade(c, -40));
    Color r2 = shade(c, 18); DrawRectangle((int)x + 5, (int)y + 5, (int)w - 10, (int)h - 10, r2);
    if (b->kind == D_DOWN) { DrawRectangle((int)x + 12, (int)y + 12, (int)w - 24, (int)h - 24, shade(c, 32)); DrawRectangleLines((int)x + 12, (int)y + 12, (int)w - 24, (int)h - 24, shade(c, -30)); for (int k = 0; k < (b->w * b->h) / 6; k++) { uint32_t hh = hsh(b->x + k, b->y, 77); DrawRectangle((int)x + 16 + (int)(hh % (unsigned)(w > 40 ? (int)w - 40 : 4)), (int)y + 16 + (int)((hh >> 8) % (unsigned)(h > 40 ? (int)h - 40 : 4)), 8, 6, shade(c, -22)); } }
    else if (b->kind == D_RES) { DrawLineEx(V(x + 5, y + 5), V(x + w - 5, y + h - 5), 2, shade(c, -35)); DrawLineEx(V(x + w - 5, y + 5), V(x + 5, y + h - 5), 2, shade(c, -35)); }
    else { for (float k = x + 16; k < x + w - 6; k += 16) DrawLine((int)k, (int)y + 6, (int)k, (int)(y + h - 6), shade(c, -28)); }
    if (b->special == 1) { int tw = MeasureText("GUNS", 20); DrawRectangle((int)(x + w / 2) - tw / 2 - 6, (int)(y + h / 2) - 13, tw + 12, 26, (Color){ 20, 20, 24, 200 }); DrawText("GUNS", (int)(x + w / 2 - tw / 2), (int)(y + h / 2 - 10), 20, (Color){ 255, 210, 90, 255 }); }
    if (b->special == 2) { DrawText("DAYLIGHT", (int)(x + w / 2 - MeasureText("DAYLIGHT", 26) / 2), (int)(y + h / 2 - 22), 26, (Color){ 255, 220, 120, 255 }); DrawText("ASSURANCE", (int)(x + w / 2 - MeasureText("ASSURANCE", 14) / 2), (int)(y + h / 2 + 6), 14, (Color){ 230, 230, 230, 255 }); }
    if (b->special == 5) { int tw = MeasureText("+ PHARMACY", 14); DrawRectangle((int)(x + w / 2) - tw / 2 - 6, (int)(y + h / 2) - 10, tw + 12, 20, (Color){ 10, 40, 25, 210 }); DrawText("+ PHARMACY", (int)(x + w / 2 - tw / 2), (int)(y + h / 2 - 7), 14, (Color){ 160, 255, 190, 255 }); }
    if (b->special == 4) DrawText("HOME", (int)(x + w / 2 - MeasureText("HOME", 14) / 2), (int)(y + h / 2 - 7), 14, (Color){ 255, 255, 255, 200 });
    if (b->burning) DrawRectangle((int)x, (int)y, (int)w, (int)h, (Color){ 255, 90, 0, (unsigned char)(50 + 30 * sinf((float)GetTime() * 8)) });
    if (b->kind != D_IND && !b->burnt) { float na = nightAmt(); if (na > .05f) for (int yy = (int)y + 12; yy < (int)(y + h) - 8; yy += 24) for (int xx = (int)x + 12; xx < (int)(x + w) - 8; xx += 24) if (hsh(xx, yy, 31) % 5 == 0) DrawRectangle(xx, yy, 3, 3, (Color){ 255, 205, 120, (unsigned char)(na * 220) }); }
}
static void drawMarker(Vector2 p, Color c, float r) {
    float t = (float)GetTime(); float pr = r + 4 * sinf(t * 4);
    DrawCircleV(p, pr, ColorAlpha(c, 0.18f)); DrawCircleLines((int)p.x, (int)p.y, pr, ColorAlpha(c, 0.9f)); DrawCircleV(p, 5, c);
}
