/* =====================================================================
   heist_render.c -- heist state machine, world/HUD composition, modals
   =====================================================================
   The largest module: it owns both the heist gameplay loop and (somewhat
   incidentally, by original file layout) the top-level per-frame drawing
   for the whole game.

   Heist state machine (a heist job inside a real building interior,
   gated on $13,000 cash + owning body armor; see entities.c for `pl`):
     * heistLayout()/spawnCrew()/heistEnter()    set up an interior, crew
                                                  AI, and objectives.
     * heistUpdate()                              advances phase: approach
                                                  -> breach -> objectives
                                                  -> escape, handling the
                                                  alarm (raiseAlarm),
                                                  "near death" save/retry
                                                  moment (heistNearDeath/
                                                  heistSaveMoment), and
                                                  payout (heistPayout).
     * updAlly()/foeTarget()                      crew-mate and heist-foe
                                                  targeting AI.
     * heistLeave()/heistFail()/heistRemoveVan()   cleanup paths (success,
                                                  failure, abandon).

   Frame composition (draws the whole game, not just heists):
     * drawWorld()/drawHeistWorld()   world/interior tile + entity pass.
     * drawHUD()/drawHeistHUD()       health/armor/money/wanted-level/
                                      minimap/weapon HUD, and the heist-
                                      specific objective HUD.
     * drawModal()                    dispatches to the active modal
                                      screen (dialogue, shop, map, phone,
                                      pause, cheat menu, property, house)
                                      by `modal` (see entities.c's enum in
                                      header.h).
     * drawInterior()                 interior-specific tile rendering.

   Depends on essentially everything: entities.c, world.c, cars.c, peds.c,
   combat.c, missions.c, shop_ui.c (word-wrap/rep bar), render.c (per-
   entity sprites), audio.c (sfx on heist events). */
static void heistReset(void) { hIdx = 0; hPhase = 0; hObj = 0; hBld = hContactB = -1; hWave = 0; inInt = false; hAlarm = hSaved = hComp = hCutDone = false; hPen = 0; hCrewN = 0; }
static int heistGate(void) { if (pl.money < HEIST_GATE) return 1; if (pl.armor <= 0) return 2; return 0; }
static bool heistNearContact(void) { return hIdx < NHE && hContactB >= 0 && hPhase == 0 && mstate == 0 && sjActiveI < 0 && pl.car < 0 && vdist(pl.p, doorOf(&bl[hContactB])) < 56; }
static void clearHeistEnts(void) { for (int i = 0; i < MAXPED; i++) if (peds[i].on && (peds[i].mission || peds[i].ally)) peds[i].on = false; hWave = 0; }
/* the crew rides in the van while the player is in it during the getaway */
static bool crewRiding(void) { return hPhase == 3 && hVan >= 0 && pl.car == hVan; }
static void heistRemoveVan(void) {
    if (hVan < 0) return;
    if (pl.car == hVan) { pl.car = -1; pl.p = vadd(cars[hVan].p, V(0, 30)); }
    cars[hVan].on = false; cars[hVan].keep = false; hVan = -1;
}
static void heistFail(const char *why) {
    if (!hPhase) return;
    sfxUI(SFX_FAIL, 1.f); heistRemoveVan(); clearHeistEnts(); inInt = false; hPhase = 0;
    pushMsgf("HEIST BLOWN: %s", why); addRep(-4.f); pushMsg("Your crew went to ground. Talk to the contact to try again.");
}
static void heistLayout(void) {
    for (int y = 0; y < IH; y++) for (int x = 0; x < IW; x++) itile[y][x] = (x == 0 || y == 0 || x == IW - 1 || y == IH - 1) ? T_BUILD : T_SIDE;
    for (int x = 1; x < IW - 1; x++) itile[11][x] = T_BUILD;
    itile[11][7] = itile[11][21] = itile[11][35] = T_SIDE;
    for (int y = 1; y < 11; y++) { itile[y][14] = T_BUILD; itile[y][28] = T_BUILD; }
    itile[6][14] = itile[6][28] = T_SIDE;
    for (int x = 16; x <= 26; x++) itile[17][x] = T_BUILD;
    itile[17][21] = T_SIDE;
    itile[22][9] = itile[22][33] = itile[26][9] = itile[26][33] = T_BUILD;
    hIn = V(21 * TILE + 16.f, 29 * TILE + 16.f);
    hVault = V(35 * TILE + 16.f, 13 * TILE + 16.f);
    hSafe = V(38 * TILE + 16.f, 4 * TILE + 16.f);
}
static Vector2 interiorSpot(void) {
    for (int t = 0; t < 400; t++) {
        int x = ri(1, IW - 2), y = ri(1, IH - 3);
        if (itile[y][x] != T_SIDE) continue;
        Vector2 p = V(x * TILE + 16.f, y * TILE + 16.f);
        if (vdist(p, hIn) > 140) return p;
    }
    return hIn;
}
static void spawnCrew(Vector2 at) {
    hCrewN = 0; const HeistDef *h = &HD[hIdx];
    for (int i = 0; i < h->crewN; i++) {
        int pi = spawnPed(vadd(at, V(-24.f - 20.f * i, 22.f)), P_GANG); if (pi < 0) continue;
        Ped *q = &peds[pi]; q->ally = true; q->wake = true; q->hp = 130;
        q->wep = (h->climax && i == h->crewN - 1) ? 4 : 2;
        q->shirt = (Color){ 50, 110, 200, 255 };
        if (i == 0 && PARTNER[0]) snprintf(q->name, 40, "%s", PARTNER); else snprintf(q->name, 40, "%s", FN[ri(0, 19)]);
        hCrewN++;
    }
}
static void clearExterior(void) {
    for (int i = 0; i < MAXPED; i++) if (peds[i].on && !peds[i].ally) peds[i].on = false;
    for (int i = 0; i < MAXCAR; i++) cars[i].on = false;
    for (int i = 0; i < MAXBUL; i++) bul[i].on = false;
    pl.car = -1;
}
static void heistEnter(void) {
    clearExterior(); heistLayout(); inInt = true; hPhase = 2; hObj = 0; hCrack = 0; hShots0 = shotsFired; hAlarm = false;
    pl.p = hIn; cam.target = hIn;
    int k = 0;
    for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].ally) { peds[i].p = vadd(hIn, V(-24.f - 20.f * k, 22.f)); peds[i].v = V(0, 0); k++; }
    for (int g = 0; g < HD[hIdx].guards; g++) { int pi = spawnPed(interiorSpot(), HD[hIdx].climax ? P_HIT : P_GANG); if (pi >= 0) { peds[pi].mission = true; peds[pi].wakeDist = 150; } }
    pushMsg("Inside. The guards are asleep. Keep it quiet until the vault.");
    pushMsg("OBJECTIVE: Reach the vault.");
}
static void heistNearDeath(void) {
    hCutDone = true; pl.hp = 3; pl.hurt = 0.5f; shake = 22; blood(pl.p, 22); sfxUI(SFX_HURT, 1.f);
    char ln[4][240]; int n = 0;
    sayl(ln, &n, "Crew", "A guard rolls out from behind the teller line with a shotgun. Point-blank.");
    sayl(ln, &n, "Narration", "%s hits the marble and doesn't move for one long, terrible second.", PN);
    sayl(ln, &n, "Crew", "Your crew drops the guard, then drags %s behind the counter. Breathing, barely.", PN);
    sayl(ln, &n, "Crew", "Open the safe, %s. We are not dying in a bank over one bad angle.", PN);
    openDlg(ln, n, 0);
}
static bool heistSaveMoment(void) {
    if (hPhase != 4 || hSaved) return false;
    hSaved = true; shake = 20; sfxUI(SFX_HURT, 1.f);
    char ln[3][240]; int n = 0;
    sayl(ln, &n, "Narration", "%s goes down behind the van, and the street goes white.", PN);
    sayl(ln, &n, "Crew", "Your crew gets a tourniquet on %s and drags him through the last of the gunfire.", PN);
    sayl(ln, &n, "Crew", "Get up, %s. The van's right there.", PN);
    openDlg(ln, n, 0);
    return true;
}
static void heistStart(void) {
    if (hIdx >= NHE || heistGate() || hPhase != 0 || mstate != 0) return;
    hBld = pickB(D_IND, 3); hVan = -1;
    hPhase = 1; hObj = 0; hCutDone = hSaved = hAlarm = hComp = false; hPen = 0; hWave = 0;
    spawnCrew(pl.p);
    pushMsgf("HEIST: %s. Get to %s and go in.", HD[hIdx].name, bl[hBld].name);
    pushMsgf("Crew on your side: %d. Stay in the shadows until the vault.", hCrewN);
}
static void heistOffer(void) {
    if (hIdx >= NHE) { char ln[2][240]; int n = 0; sayl(ln, &n, "Contact", "Nothing left to take from this city. You already took it all."); openDlg(ln, n, 0); return; }
    const HeistDef *h = &HD[hIdx]; char ln[6][240]; int n = 0; int g = heistGate();
    sayl(ln, &n, h->giver, "%s. %s", h->name, h->blurb);
    sayl(ln, &n, h->giver, "A clean run pays about $%d. Every mistake takes a bite out of it.", (int)floorf(h->reward * rewardMul() + 0.5f));
    if (g == 1) sayl(ln, &n, h->giver, "Come back with $%d cash on you. You've got $%d.", HEIST_GATE, pl.money);
    else if (g == 2) sayl(ln, &n, h->giver, "Not walking in without a vest. Armor first, from Arms & Supply.");
    else sayl(ln, &n, h->giver, "Crew's ready. Say the word.");
    openDlg(ln, n, g == 0 ? 6 : 0);
}
static void heistPayout(void) {
    const HeistDef *h = &HD[hIdx]; int alive = 0;
    for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].ally && !peds[i].dead) alive++;
    int lost = hCrewN - alive; if (lost < 0) lost = 0;
    float pen = clampf(hPen + 0.15f * lost, 0, 0.85f);
    int pay = (int)floorf(h->reward * rewardMul() * (1.f - pen) + 0.5f);
    pl.money += pay; sfxUI(SFX_DONE, 1.f);
    pushMsgf("HEIST PAID: $%d (%d%% taken out by mistakes).", pay, (int)roundf(pen * 100));
    if (lost) pushMsgf("You lost %d crew in the job.", lost);
    addRep(hAlarm ? 3.f : 8.f);
    heistRemoveVan(); clearHeistEnts(); inInt = false; hPhase = 0; hIdx++;
    if (hIdx >= NHE) {
        char ol[4][240]; int n = 0;
        sayl(ol, &n, "Narration", "The van clears the last bridge at ninety. Nobody is following.");
        sayl(ol, &n, "Narration", "%s wakes in the back with the money under him and blood in his mouth.", PN);
        sayl(ol, &n, "Narration", "Seven of the city's best guns are dead on that street. Nobody will say who ordered them.");
        openDlg(ol, n, 0);
    } else pushMsgf("Next job: %s. Talk to %s.", HD[hIdx].name, HD[hIdx].giver);
}
static void raiseAlarm(const char *msg) {
    hAlarm = true; hPen += 0.20f; addHeat(2.5f); pushMsg(msg); pushMsg("Alarm tripped: your cut just dropped.");
    for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission && !peds[i].dead) peds[i].wake = true;
}
static void heistLeave(void) {
    inInt = false; hPhase = 3;
    for (int i = 0; i < MAXPED; i++) if (peds[i].on && !peds[i].ally) peds[i].on = false;
    Vector2 door = doorOf(&bl[hBld]); pl.p = door; cam.target = door;
    Vector2 rp; int dd; Vector2 raw = vadd(door, vmul(vang(rf(0, 6.28f)), 460.f));
    hGetaway = nearRoad(raw, &rp, &dd) ? rp : raw;
    /* drop-off: the road by the contact's building */
    if (hContactB < 0) hContactB = pickB(D_RES, 3);
    Vector2 dr; int ddd; Vector2 dAt = doorOf(&bl[hContactB]);
    hDrop = nearRoad(dAt, &dr, &ddd) ? dr : dAt;
    /* the getaway van */
    int vi = spawnCar(hGetaway, 0, 8, 2);
    if (vi >= 0) { hVan = vi; Car *v = &cars[vi]; v->keep = true; v->driver = 0; v->mode = 2; v->speed = 0; v->v = V(0, 0); v->col = (Color){ 235, 235, 240, 255 }; }
    if (rnd() % 100 < 40) { hComp = true; hPen += 0.15f; layRoadblock(hDrop); pushMsg("Something went wrong: cops set a roadblock on your route. Your cut takes a hit."); }
    pushMsg("Your van is outside. Press F to get in, then drive the crew to the drop-off marker.");
}
static void updAlly(int i, float dt) {
    Ped *q = &peds[i];
    if (crewRiding()) { q->p = cars[pl.car].p; q->v = V(0, 0); return; }
    int tgt = -1; float bd = 460.f;
    for (int k = 0; k < MAXPED; k++) {
        Ped *e = &peds[k];
        if (!e->on || e->dead || e->ally || e->kind == P_CIV) continue;
        if (e->mission && !e->wake) continue;
        float d = vdist(q->p, e->p);
        if (d < bd && losClear(q->p, e->p)) { bd = d; tgt = k; }
    }
    float dp = vdist(q->p, pl.p);
    Vector2 mv = V(0, 0); float sp = 0;
    if (tgt >= 0) {
        Vector2 d = vsub(peds[tgt].p, q->p); q->ang = atan2f(d.y, d.x);
        if (bd > 170) { mv = vnorm(d); sp = 120; }
    } else if (dp > 64) {
        Vector2 d = vsub(pl.p, q->p); q->ang = atan2f(d.y, d.x); mv = vnorm(d); sp = dp > 300 ? 200 : 150;
    }
    if (sp > 0) { q->v = vadd(q->v, vmul(mv, sp * dt * 8)); float l = vlen(q->v); if (l > sp) q->v = vmul(q->v, sp / l); }
    q->p = vadd(q->p, vmul(q->v, dt)); pushOut(&q->p, 6.5f);
    if (tgt < 0 && dp > 700) { Vector2 o = vadd(pl.p, V(-20, 20)); if (pedFreeAt(o)) q->p = o; }
    if (tgt >= 0 && bd < 420 && q->cd <= 0) {
        int w = q->wep < 1 ? 2 : q->wep;
        q->cd = 1.0f / (W[w].rate * 0.5f) + rf(0, 0.25f);
        fireBullet(q->p, q->ang, w, 2, 0.7f, 0.9f, 1.f);
    }
}
static Vector2 foeTarget(const Ped *q) {
    Vector2 best = pl.p; float bd = vdist(q->p, pl.p);
    for (int k = 0; k < MAXPED; k++) {
        const Ped *a = &peds[k];
        if (!a->on || a->dead || !a->ally) continue;
        float d = vdist(q->p, a->p);
        if (d < bd && d < 300) { bd = d; best = a->p; }
    }
    return best;
}
static void heistUpdate(float dt) {
    if (hContactB < 0 && nb > 0) hContactB = pickB(D_RES, 3);
    if (hPhase == 0 || pl.hp <= 0) return;
    if (hPhase == 1) {
        Vector2 door = doorOf(&bl[hBld]);
        if (pl.car < 0 && vdist(pl.p, door) < 30) heistEnter();
        return;
    }
    if (hPhase == 2) {
        if (!hAlarm) {
            if (shotsFired > hShots0) raiseAlarm("Gunfire inside. The whole place is awake.");
            else for (int i = 0; i < MAXPED && !hAlarm; i++) if (peds[i].on && !peds[i].dead && peds[i].mission && peds[i].wake) raiseAlarm("A guard spotted you. The quiet part is over.");
        }
        if (hObj == 0 && vdist(pl.p, hVault) < 30) { hObj = 1; pushMsg("OBJECTIVE: Crack the safe. Stay alive."); }
        if (hObj == 1) {
            if (vdist(pl.p, hSafe) < 26) {
                if (HD[hIdx].climax && !hCutDone && hCrack > 1.f) heistNearDeath();
                hCrack += dt;
                if (hCrack >= HD[hIdx].crackT) { hObj = 2; hCrack = 0; pushMsg("Safe's open. Bags in hand. OBJECTIVE: Get out."); }
            } else hCrack = fmaxf(0, hCrack - dt * 2);
        }
        if (hObj == 2 && vdist(pl.p, hIn) < 26) heistLeave();
        return;
    }
    if (hPhase == 3) {
        if (hVan < 0 || !cars[hVan].on || cars[hVan].wreck) { heistFail("Your van was destroyed."); return; }
        if (pl.car == hVan && vdist(cars[hVan].p, hDrop) < 80 && fabsf(cars[hVan].speed) < 60) {
            if (HD[hIdx].climax) {
                hPhase = 4; hWave = 0; pushMsg("They're on you at the drop! Hold the street!");
                for (int g = 0; g < 7; g++) {
                    Vector2 p = vadd(hDrop, vmul(vang(rf(0, 6.28f)), rf(140, 260)));
                    if (solidPx(p.x, p.y)) continue;
                    int pi = spawnPed(p, P_HIT);
                    if (pi >= 0) { peds[pi].mission = true; peds[pi].wake = true; hWave++; }
                }
            } else heistPayout();
        }
        return;
    }
    if (hPhase == 4) {
        int alive = 0;
        for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission && !peds[i].dead) alive++;
        if (hWave > 0 && alive == 0) heistPayout();
    }
}
static void drawInterior(void) {
    for (int y = 0; y < IH; y++) for (int x = 0; x < IW; x++) {
        bool wall = itile[y][x] == T_BUILD;
        DrawRectangle(x * TILE, y * TILE, TILE, TILE, wall ? (Color){ 52, 46, 42, 255 } : (Color){ 92, 84, 72, 255 });
        if (wall) DrawRectangle(x * TILE + 2, y * TILE + 2, TILE - 4, TILE - 4, (Color){ 36, 32, 30, 255 });
    }
    DrawRectangle(29 * TILE, TILE, 13 * TILE, 10 * TILE, (Color){ 74, 70, 50, 255 });
    DrawRectangle((int)hSafe.x - 12, (int)hSafe.y - 12, 24, 24, (Color){ 40, 40, 44, 255 });
    for (int i = 0; i < MAXPED; i++) { Ped *q = &peds[i]; if (!q->on) continue; drawPedAt(q->p, q->ang, q->shirt, (Color){ 220, 180, 150, 255 }, true, q->dead, &q->gt); }
    for (int i = 0; i < MAXBUL; i++) if (bul[i].on) DrawCircleV(bul[i].p, 2.5f, (Color){ 255, 240, 160, 255 });
    drawPlayer();
}
static void drawHeistWorld(void) {
    Color red = { 230, 60, 60, 255 };
    if (hIdx < NHE && hContactB >= 0 && hPhase == 0 && mstate == 0) drawMarker(doorOf(&bl[hContactB]), red, 24);
    if (hPhase == 1) drawMarker(doorOf(&bl[hBld]), red, 26);
    if (hPhase == 2) {
        Vector2 g = hObj == 0 ? hVault : hObj == 1 ? hSafe : hIn;
        drawMarker(g, red, 24);
        if (hObj == 1) {
            DrawRectangle((int)g.x - 30, (int)g.y - 40, 60, 8, (Color){ 0, 0, 0, 160 });
            DrawRectangle((int)g.x - 30, (int)g.y - 40, (int)(60 * clampf(hCrack / HD[hIdx].crackT, 0, 1)), 8, (Color){ 255, 180, 60, 255 });
        }
    }
    if (hPhase == 3) drawMarker(hDrop, (Color){ 80, 200, 255, 255 }, 26);
}
static void drawHeistHUD(void) {
    if (hPhase == 0) return;
    int alive = 0, foes = 0;
    for (int i = 0; i < MAXPED; i++) { if (!peds[i].on || peds[i].dead) continue; if (peds[i].ally) alive++; else if (peds[i].mission) foes++; }
    char b1[96], b2[96], b3[96];
    snprintf(b1, sizeof b1, "%s", HD[hIdx].name);
    if (hPhase == 1) snprintf(b2, sizeof b2, "Get inside %s", bl[hBld].name);
    else if (hPhase == 2) snprintf(b2, sizeof b2, "%s", hObj == 0 ? "Get past the guards to the vault" : hObj == 1 ? "Crack the safe" : "Grab the bags and get out");
    else if (hPhase == 3) snprintf(b2, sizeof b2, "%s", pl.car == hVan ? "Drive the crew to the drop-off" : "Get in the van outside (F)");
    else snprintf(b2, sizeof b2, "Hold the street: %d left", foes);
    snprintf(b3, sizeof b3, "Crew %d    %s", alive, hAlarm ? "ALARM TRIPPED" : "quiet");
    int w = MeasureText(b2, 16) + 40; if (w < 300) w = 300;
    DrawRectangle(12, 150, w, 74, (Color){ 0, 0, 0, 150 });
    DrawText(b1, 22, 156, 18, (Color){ 255, 120, 90, 255 });
    DrawText(b2, 22, 180, 16, WHITE);
    DrawText(b3, 22, 200, 14, hAlarm ? (Color){ 255, 90, 90, 255 } : (Color){ 150, 230, 170, 255 });
}

static void drawWorld(void) {
    if (inInt) { drawInterior(); return; }
    Vector2 tl = GetScreenToWorld2D(V(0, 0), cam), br = GetScreenToWorld2D(V((float)GetScreenWidth(), (float)GetScreenHeight()), cam);
    int x0 = (int)floorf(tl.x / TILE) - 1, y0 = (int)floorf(tl.y / TILE) - 1, x1 = (int)floorf(br.x / TILE) + 1, y1 = (int)floorf(br.y / TILE) + 1; float tt = (float)GetTime();
    DrawRectangle(-2000, -2000, MW * TILE + 4000, MH * TILE + 4000, (Color){ 12, 16, 15, 255 });
    DrawRectangleLinesEx((Rectangle){ -14, -14, MW * TILE + 28, MH * TILE + 28 }, 14, (Color){ 58, 60, 66, 255 });
    DrawRectangleLinesEx((Rectangle){ -2, -2, MW * TILE + 4, MH * TILE + 4 }, 3, (Color){ 220, 190, 60, 255 });
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        if (x < 0 || y < 0 || x >= MW || y >= MH) continue; int t = tile[y][x]; int px = x * TILE, py = y * TILE; uint32_t h = hsh(x, y, 5);
        Color c;
        switch (t) {
        case T_GRASS: c = (Color){ (unsigned char)(78 + h % 10), (unsigned char)(128 + h % 14), (unsigned char)(68 + h % 8), 255 }; DrawRectangle(px, py, TILE, TILE, c);
            for (int k = 0; k < 3; k++) { uint32_t g = hsh(x * 5 + k, y * 11, 61); DrawLine(px + (int)(g % TILE), py + (int)((g >> 6) % TILE), px + (int)(g % TILE) - 1, py + (int)((g >> 6) % TILE) - 3, shade(c, g % 2 ? 18 : -18)); } break;
        case T_PARK: c = (Color){ (unsigned char)(56 + h % 8), (unsigned char)(112 + h % 14), (unsigned char)(60 + h % 8), 255 }; DrawRectangle(px, py, TILE, TILE, c);
            for (int k = 0; k < 4; k++) { uint32_t g = hsh(x * 7 + k, y * 13, 62); DrawLine(px + (int)(g % TILE), py + (int)((g >> 6) % TILE), px + (int)(g % TILE), py + (int)((g >> 6) % TILE) - 4, shade(c, g % 2 ? 22 : -22)); } break;
        case T_SIDE: DrawRectangle(px, py, TILE, TILE, (Color){ 168, 166, 160, 255 }); DrawRectangleLines(px, py, TILE, TILE, (Color){ 148, 146, 140, 255 });
            DrawLine(px + TILE / 2, py, px + TILE / 2, py + TILE, (Color){ 150, 148, 142, 180 });
            if (h % 11 == 0) DrawLine(px + 4 + (int)(h % 10), py + 2, px + (int)(h % 6), py + TILE - 3, (Color){ 120, 118, 112, 160 }); break;
        case T_WATER: { Color deep = (Color){ 22, 62, 108, 255 }, shal = (Color){ 54, 118, 176, 255 }; Color wc = lerpColor(deep, shal, 0.4f + 0.25f * sinf(x * .3f + y * .2f)); DrawRectangle(px, py, TILE, TILE, wc);
            if (((int)(tt * 2) + x + y * 3) % 7 == 0) DrawLine(px + 6, py + 10, px + 22, py + 10, (Color){ 150, 205, 235, 170 });
            if (((int)(tt * 1.6f) + x * 2 + y) % 11 == 0) DrawLine(px + 2, py + 22, px + 18, py + 22, (Color){ 120, 180, 220, 120 });
            if (tileAt(x, y - 1) != T_WATER) DrawRectangle(px, py, TILE, 4, (Color){ 210, 230, 240, 90 }); } break;
        case T_BRIDGE: DrawRectangle(px, py, TILE, TILE, (Color){ 70, 70, 76, 255 }); break;
        default: DrawRectangle(px, py, TILE, TILE, (Color){ 62, 62, 68, 255 }); break;
        }
        if (isRoad(t)) {
            bool inter = rv[y][x] >= 0 && rh[y][x] >= 0;
            if (!inter) {
                if (rv[y][x] == 1 && (y & 1)) DrawRectangle(px + 14, py, 3, TILE, (Color){ 220, 190, 60, 255 });
                if (rh[y][x] == 1 && (x & 1)) DrawRectangle(px, py + 14, TILE, 3, (Color){ 220, 190, 60, 255 });
                if (rv[y][x] == 0) DrawRectangle(px, py, 2, TILE, (Color){ 200, 200, 200, 120 }); if (rv[y][x] == 2) DrawRectangle(px + TILE - 2, py, 2, TILE, (Color){ 200, 200, 200, 120 });
                if (rh[y][x] == 0) DrawRectangle(px, py, TILE, 2, (Color){ 200, 200, 200, 120 }); if (rh[y][x] == 2) DrawRectangle(px, py + TILE - 2, TILE, 2, (Color){ 200, 200, 200, 120 });
            }
            if (t == T_BRIDGE) { if (!isRoad(tileAt(x - 1, y)) && rv[y][x] == 0) DrawRectangle(px, py, 4, TILE, (Color){ 120, 100, 80, 255 }); if (!isRoad(tileAt(x + 1, y)) && rv[y][x] == 2) DrawRectangle(px + TILE - 4, py, 4, TILE, (Color){ 120, 100, 80, 255 }); }
        }
        if (isRoad(t) && !(rv[y][x] >= 0 && rh[y][x] >= 0)) for (int k = 0; k < 3; k++) { uint32_t g = hsh(x * 7 + k, y * 3, 9); DrawRectangle(px + (int)(g % 30), py + (int)((g >> 8) % 30), 2, 2, (Color){ 0, 0, 0, 55 }); }
        if (isRoad(t) && rv[y][x] >= 0 && rh[y][x] >= 0) { /* intersection crosswalk hatching on the two approach edges */
            for (int k = 0; k < 6; k++) DrawRectangle(px + 2, py + 3 + k * 5, TILE - 4, 2, (Color){ 225, 225, 220, 70 });
        }
        if (t == T_PARK && h % 5 == 0) {
            int tx = px + 16 + (int)(h % 7) - 3, ty = py + 16;
            DrawEllipse(tx + 2, ty + 10, 10, 4, (Color){ 0, 0, 0, 55 });
            DrawRectangle(tx - 2, ty + 2, 4, 9, (Color){ 70, 48, 30, 255 });
            DrawCircle(tx, ty, 11, (Color){ 26, 70, 36, 255 });
            DrawCircle(tx - 3, ty - 3, 8, (Color){ 40, 98, 48, 255 });
            DrawCircle(tx + 2, ty - 5, 6, (Color){ 58, 128, 64, 255 });
        }
    }
    for (int i = 0; i < nb; i++) { Building *b = &bl[i]; if (b->x * TILE > br.x + 40 || (b->x + b->w) * TILE < tl.x - 40 || b->y * TILE > br.y + 40 || (b->y + b->h) * TILE < tl.y - 40) continue; drawBuilding(b); }
    for (int i = 0; i < MAXPK; i++) { Pickup *p = &pk[i]; if (!p->on) continue; float bob = sinf(tt * 4 + i) * 2;
        if (p->kind == 0) { DrawCircleV(V(p->p.x, p->p.y + bob), 6, (Color){ 60, 200, 80, 255 }); DrawText("$", (int)p->p.x - 3, (int)(p->p.y + bob) - 5, 10, WHITE); }
        else if (p->kind == 1) { DrawRectangle((int)p->p.x - 6, (int)(p->p.y + bob) - 4, 12, 8, (Color){ 200, 170, 60, 255 }); }
        else if (p->kind == 2) { DrawRectangle((int)p->p.x - 6, (int)(p->p.y + bob) - 6, 12, 12, WHITE); DrawRectangle((int)p->p.x - 1, (int)(p->p.y + bob) - 5, 3, 10, RED); DrawRectangle((int)p->p.x - 5, (int)(p->p.y + bob) - 1, 10, 3, RED); }
        else DrawCircleV(V(p->p.x, p->p.y + bob), 6, (Color){ 80, 130, 230, 255 }); }
    for (int i = 0; i < MAXFZ; i++) if (fz[i].on) { DrawCircleV(fz[i].p, fz[i].r * 0.8f, (Color){ 255, 90, 0, 60 }); }
    for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].dead) drawPedAt(peds[i].p, peds[i].ang, peds[i].shirt, (Color){ 220, 180, 150, 255 }, false, true, &peds[i].gt);
    for (int i = 0; i < MAXSPK; i++) if (spk[i].on) { Spike *s = &spk[i]; Vector2 a = vang(s->ang), n = V(-a.y, a.x); unsigned char al = (unsigned char)(255 * clampf(s->t / 3.f, 0, 1));
        DrawLineEx(vsub(s->p, vmul(a, 45)), vadd(s->p, vmul(a, 45)), 5, (Color){ 20, 20, 24, al });
        for (int k = -4; k <= 4; k++) { Vector2 q = vadd(s->p, vmul(a, k * 10.f)); DrawLineEx(vadd(q, vmul(n, -4)), vadd(q, vmul(n, 4)), 1.5f, (Color){ 215, 215, 220, al }); } }
    for (int i = 0; i < MAXCAR; i++) if (cars[i].on) drawCar(&cars[i]);
    for (int i = 0; i < MAXPED; i++) { Ped *q = &peds[i]; if (!q->on || q->dead || (q->ally && crewRiding())) continue; bool armed = q->hostile || q->kind == P_GANG || q->kind == P_HIT || (q->kind == P_COP && stars() > 0); drawPedAt(q->p, q->ang, q->shirt, (Color){ 220, 180, 150, 255 }, armed, false, &q->gt); if (q->named) DrawText(q->name, (int)q->p.x - MeasureText(q->name, 10) / 2, (int)q->p.y - 20, 10, (Color){ 255, 80, 80, 255 }); }
    if (pl.car < 0 && pl.hp > 0) drawPlayer(); else if (pl.car < 0) drawPedAt(pl.p, pl.ang, APP_TOP[app.top], APP_SKIN[app.skin], false, true, &pl.gt);
    if (heli.on) {
        Vector2 p = heli.p; float fa = vlen(heli.v) > 30 ? atan2f(heli.v.y, heli.v.x) : heli.ang, deg = fa * RAD2DEG; Vector2 f = vang(fa);
        DrawEllipse((int)p.x + 22, (int)p.y + 34, 22, 9, (Color){ 0, 0, 0, 70 });
        DrawRectanglePro((Rectangle){ p.x - f.x * 30, p.y - f.y * 30, 28, 4 }, V(14, 2), deg, (Color){ 30, 38, 60, 255 });
        DrawRectanglePro((Rectangle){ p.x, p.y, 40, 13 }, V(20, 6.5f), deg, (Color){ 35, 45, 70, 255 });
        DrawCircleV(vadd(p, vmul(f, 12)), 5, (Color){ 120, 170, 220, 255 });
        for (int k = 0; k < 2; k++) { Vector2 r = vang(heli.rot + k * PI_F / 2); DrawLineEx(vsub(p, vmul(r, 34)), vadd(p, vmul(r, 34)), 2.5f, (Color){ 210, 210, 215, 150 }); }
        DrawCircleV(p, 3, (Color){ 60, 60, 70, 255 });
        if (sinf((float)GetTime() * 8) > 0) DrawCircleV(vsub(p, vmul(f, 42)), 2.5f, (Color){ 255, 50, 50, 255 });
    }
    for (int i = 0; i < MAXBUL; i++) { Bullet *b = &bul[i]; if (!b->on) continue; if (b->kind == 0) DrawLineEx(b->p, vsub(b->p, vmul(vnorm(b->v), 12)), 2, (Color){ 255, 235, 150, 255 }); else if (b->kind == 1) { DrawCircleV(b->p, 4, (Color){ 220, 220, 220, 255 }); flameAt(b->p); } else DrawCircleV(b->p, 3.5f, (Color){ 255, 140, 40, 255 }); }
    for (int i = 0; i < MAXPAR; i++) { Part *p = &par[i]; if (!p->on) continue; float a = clampf(p->life / p->max, 0, 1); Color c = p->c; c.a = (unsigned char)(c.a * a); float sz = p->type == 2 ? p->size * (2.2f - a) : p->size * (p->type == 3 ? (0.5f + a) : 1); DrawCircleV(p->p, sz, c); }
    /* markers */
    if (chap < NCH) {
        if (mstate == 0) { drawMarker(ms[chap].gpos, (Color){ 255, 220, 60, 255 }, 24); DrawText(ms[chap].giver, (int)ms[chap].gpos.x - MeasureText(ms[chap].giver, 12) / 2, (int)ms[chap].gpos.y - 40, 12, (Color){ 255, 230, 100, 255 }); }
        else { Stage *s = &ms[chap].s[stage];
            if (s->type == S_GOTO || s->type == S_DELIVER) drawMarker(s->pos, (Color){ 255, 220, 60, 255 }, 34);
            if (s->type == S_TORCH) { drawMarker(s->pos, (Color){ 255, 110, 30, 255 }, 40); DrawRectangle((int)s->pos.x - 30, (int)s->pos.y - 52, 60, 8, (Color){ 0, 0, 0, 160 }); DrawRectangle((int)s->pos.x - 30, (int)s->pos.y - 52, (int)(60 * clampf(pprog / 4, 0, 1)), 8, (Color){ 255, 120, 30, 255 }); }
            if (s->type == S_CAR && mcar >= 0) drawMarker(cars[mcar].p, (Color){ 255, 220, 60, 255 }, 30);
            if (s->type == S_KILL) for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission && !peds[i].dead) DrawCircleLines((int)peds[i].p.x, (int)peds[i].p.y, 12 + 2 * sinf((float)GetTime() * 6), (Color){ 255, 60, 60, 255 });
            if (s->type == S_STEALTH) { drawMarker(s->pos, (Color){ 120, 220, 255, 255 }, 34); for (int i = 0; i < MAXPED; i++) if (peds[i].on && peds[i].mission && !peds[i].dead && !peds[i].wake) DrawCircleLines((int)peds[i].p.x, (int)peds[i].p.y, 20, (Color){ 120, 220, 255, 140 }); }
            if (s->type == S_ESCORT && escPedI >= 0 && peds[escPedI].on) { drawMarker(peds[escPedI].p, (Color){ 120, 220, 255, 255 }, 26); drawMarker(s->pos2, (Color){ 255, 220, 60, 255 }, 20); }
            if (s->type == S_RIG) for (int k = 0; k < rigN; k++) if (!rigDone[k]) { drawMarker(rigPts[k], (Color){ 255, 160, 40, 255 }, 26); if (vdist(pl.p, rigPts[k]) < 60) { DrawRectangle((int)rigPts[k].x - 26, (int)rigPts[k].y - 48, 52, 7, (Color){ 0, 0, 0, 160 }); DrawRectangle((int)rigPts[k].x - 26, (int)rigPts[k].y - 48, (int)(52 * clampf(pprog / 2.5f, 0, 1)), 7, (Color){ 255, 160, 40, 255 }); } }
            if (s->type == S_STAKEOUT) { drawMarker(s->pos, (Color){ 170, 140, 255, 255 }, s->rad); DrawRectangle((int)s->pos.x - 30, (int)s->pos.y - 52, 60, 8, (Color){ 0, 0, 0, 160 }); DrawRectangle((int)s->pos.x - 30, (int)s->pos.y - 52, (int)(60 * clampf(pprog / s->count, 0, 1)), 8, (Color){ 170, 140, 255, 255 }); }
            if (s->type == S_CHASE && mcar >= 0 && cars[mcar].on) drawMarker(cars[mcar].p, (Color){ 230, 50, 50, 255 }, 32);
            if (s->type == S_DEFEND) { drawMarker(s->pos, (Color){ 255, 190, 60, 255 }, 50); DrawRectangle((int)s->pos.x - 34, (int)s->pos.y - 60, 68, 8, (Color){ 0, 0, 0, 170 }); DrawRectangle((int)s->pos.x - 34, (int)s->pos.y - 60, (int)(68 * clampf(defendHp / 100.f, 0, 1)), 8, (Color){ 255, 190, 60, 255 }); }
        }
    }
    if (wpSet) drawMarker(wp, (Color){ 200, 80, 255, 255 }, 26);
    for (int i = 0; i < nb; i++) if (bl[i].special == 5) { Vector2 d = doorOf(&bl[i]); drawMarker(d, (Color){ 120, 255, 160, 255 }, 18); DrawText("+", (int)d.x - 4, (int)d.y - 8, 18, WHITE); }
    for (int i = 0; i < nb; i++) if (bl[i].special == 1) { Vector2 d = doorOf(&bl[i]); drawMarker(d, (Color){ 80, 220, 110, 255 }, 18); DrawText("$", (int)d.x - 4, (int)d.y - 7, 14, WHITE); }
    drawMarker(spawnPos, (Color){ 110, 170, 255, 255 }, 18); DrawText("H", (int)spawnPos.x - 4, (int)spawnPos.y - 7, 14, WHITE);
    for (int i = 0; i < NSJ; i++) if (sj[i].active && i != sjActiveI) { drawMarker(sj[i].giverPos, (Color){ 80, 170, 255, 255 }, 20); DrawText("!", (int)sj[i].giverPos.x - 3, (int)sj[i].giverPos.y - 9, 18, WHITE); }
    if (sjActiveI >= 0) {
        SideJob *j = &sj[sjActiveI]; Vector2 tgp = sjTarget(); drawMarker(tgp, (Color){ 80, 170, 255, 255 }, 30);
        if (j->type == SJ_TORCH) { DrawRectangle((int)j->pos.x - 30, (int)j->pos.y - 52, 60, 8, (Color){ 0, 0, 0, 160 }); DrawRectangle((int)j->pos.x - 30, (int)j->pos.y - 52, (int)(60 * clampf(sjProg / 4, 0, 1)), 8, (Color){ 80, 170, 255, 255 }); }
        if (j->type == SJ_HIT) for (int k = 0; k < MAXPED; k++) if (peds[k].on && peds[k].sj && !peds[k].dead) DrawCircleLines((int)peds[k].p.x, (int)peds[k].p.y, 12 + 2 * sinf((float)GetTime() * 6), (Color){ 80, 170, 255, 255 });
    }
}

static void drawHUD(void) {
    int W_ = GetScreenWidth(), H_ = GetScreenHeight();
    /* minimap */
    int mx = 12, my = H_ - 196, ms_ = 184; DrawRectangle(mx - 3, my - 3, ms_ + 6, ms_ + 6, (Color){ 0, 0, 0, 200 });
    float vw = 60; float sx = clampf(pl.p.x / TILE - vw / 2, 0, MW - vw), sy = clampf(pl.p.y / TILE - vw / 2, 0, MH - vw);
    DrawTexturePro(miniTex, (Rectangle){ sx, sy, vw, vw }, (Rectangle){ (float)mx, (float)my, (float)ms_, (float)ms_ }, V(0, 0), 0, WHITE);
    #define MM(p) V(mx + ((p).x / TILE - sx) / vw * ms_, my + ((p).y / TILE - sy) / vw * ms_)
    #define INMM(q) ((q).x > mx && (q).x < mx + ms_ && (q).y > my && (q).y < my + ms_)
    for (int i = 0; i < MAXPED; i++) if (peds[i].on && !peds[i].dead && (peds[i].kind == P_COP || peds[i].mission)) { Vector2 q = MM(peds[i].p); if (INMM(q)) DrawCircleV(q, 2.5f, peds[i].kind == P_COP ? (Color){ 80, 130, 255, 255 } : (Color){ 255, 60, 60, 255 }); }
    for (int i = 0; i < MAXCAR; i++) if (cars[i].on && cars[i].kind == 1 && !cars[i].wreck) { Vector2 q = MM(cars[i].p); if (INMM(q)) DrawCircleV(q, 3, (sinf((float)GetTime() * 10) > 0) ? (Color){ 255, 60, 60, 255 } : (Color){ 60, 100, 255, 255 }); }
    for (int i = 0; i < nb; i++) if (bl[i].special == 1) { Vector2 q = MM(doorOf(&bl[i])); if (INMM(q)) DrawText("$", (int)q.x - 3, (int)q.y - 5, 10, (Color){ 80, 255, 120, 255 }); }
    { Vector2 q = MM(spawnPos); if (INMM(q)) DrawText("H", (int)q.x - 3, (int)q.y - 5, 11, (Color){ 130, 190, 255, 255 }); }
    if (heli.on) { Vector2 q = MM(heli.p); if (INMM(q)) DrawCircleV(q, 4, (sinf((float)GetTime() * 10) > 0) ? (Color){ 255, 60, 60, 255 } : (Color){ 60, 100, 255, 255 }); }
    for (int i = 0; i < nb; i++) if (bl[i].special == 5) { Vector2 q = MM(doorOf(&bl[i])); if (INMM(q)) DrawText("+", (int)q.x - 3, (int)q.y - 5, 12, (Color){ 170, 255, 200, 255 }); }
    for (int i = 0; i < NSJ; i++) if (sj[i].active && i != sjActiveI) { Vector2 q = MM(sj[i].giverPos); if (INMM(q)) DrawCircleV(q, 3, (Color){ 80, 170, 255, 255 }); }
    if (sjActiveI >= 0) { Vector2 q = MM(sjTarget()); q.x = clampf(q.x, (float)mx + 4, (float)mx + ms_ - 4); q.y = clampf(q.y, (float)my + 4, (float)my + ms_ - 4); DrawCircleV(q, 3.5f, (Color){ 80, 170, 255, 255 }); }
    if (chap < NCH) { Vector2 tp = mstate == 0 ? ms[chap].gpos : ms[chap].s[stage].pos; if (mstate == 1 && (ms[chap].s[stage].type == S_CAR || ms[chap].s[stage].type == S_CHASE) && mcar >= 0) tp = cars[mcar].p; if (!(mstate == 1 && (ms[chap].s[stage].type == S_ESCAPE || ms[chap].s[stage].type == S_SURVIVE))) { Vector2 q = MM(tp); q.x = clampf(q.x, (float)mx + 4, (float)mx + ms_ - 4); q.y = clampf(q.y, (float)my + 4, (float)my + ms_ - 4); DrawCircleV(q, 4, (Color){ 255, 220, 60, 255 }); } }
    { Vector2 q = MM(pl.p); DrawCircleV(q, 3.5f, WHITE); DrawCircleLines((int)q.x, (int)q.y, 4.5f, BLACK); }
    /* bars */
    int bx = 210, by = H_ - 56; DrawRectangle(bx, by, 220, 16, (Color){ 0, 0, 0, 170 }); DrawRectangle(bx + 2, by + 2, (int)(216 * clampf(pl.hp / 100, 0, 1)), 12, (Color){ 220, 50, 50, 255 }); DrawText("HEALTH", bx + 6, by + 2, 12, WHITE);
    if (pl.armor > 0) { DrawRectangle(bx, by - 20, 220, 16, (Color){ 0, 0, 0, 170 }); DrawRectangle(bx + 2, by - 18, (int)(216 * clampf(pl.armor / 100, 0, 1)), 12, (Color){ 70, 120, 230, 255 }); DrawText("ARMOR", bx + 6, by - 18, 12, WHITE); }
    { char mk[40]; snprintf(mk, sizeof mk, "MEDKITS x%d  [H] use", pl.medkits); DrawText(mk, 210, H_ - 100, 16, (Color){ 120, 255, 160, 255 }); }
    if (pl.healT > 0 && pl.hp > 0) DrawRectangle(210, H_ - 120, (int)(220 * (1 - pl.healT / 1.5f)), 8, (Color){ 80, 220, 140, 255 });
    /* weapon */
    char buf[200]; snprintf(buf, sizeof buf, "%s%s", W[pl.wep].name, ""); int tw = MeasureText(buf, 22); DrawText(buf, W_ - tw - 20, H_ - 62, 22, WHITE);
    if (pl.wep > 0) snprintf(buf, sizeof buf, "AMMO %d", pl.ammo[pl.wep]); else snprintf(buf, sizeof buf, "FISTS"); DrawText(buf, W_ - MeasureText(buf, 18) - 20, H_ - 34, 18, (Color){ 255, 220, 120, 255 });
    /* money, clock, stars */
    snprintf(buf, sizeof buf, "$%d", pl.money); DrawText(buf, W_ - MeasureText(buf, 30) - 20, 14, 30, (Color){ 100, 230, 120, 255 });
    int hh = (int)gtime % 24, mm = (int)((gtime - floorf(gtime)) * 60); snprintf(buf, sizeof buf, "%02d:%02d", hh, mm); DrawText(buf, W_ - MeasureText(buf, 20) - 20, 48, 20, WHITE);
    int sc = stars(); for (int i = 0; i < 5; i++) { bool on = i < sc; Color c = on ? ((pl.unseen > 0 && ((int)(GetTime() * 4) & 1)) ? (Color){ 255, 255, 255, 255 } : (Color){ 255, 220, 40, 255 }) : (Color){ 0, 0, 0, 120 }; drawStar(V((float)(W_ - 36 - i * 30), 90), 12, c); }
    /* reputation: bar centred on zero, tier name, and a +/- popup when it moves */
    { int rw = 170, rx = W_ - rw - 20, ry = 118; Color rc = repCol();
      const char *tn = repTier(); DrawText("REP", rx, ry, 14, (Color){ 190, 190, 200, 255 }); DrawText(tn, W_ - 20 - MeasureText(tn, 16), ry - 1, 16, rc);
      DrawRectangle(rx, ry + 20, rw, 8, (Color){ 0, 0, 0, 160 }); float half = rw / 2.f, fw = clampf(fabsf(rep) / 100.f, 0, 1) * half;
      if (rep >= 0) DrawRectangle(rx + (int)half, ry + 21, (int)fw, 6, rc); else DrawRectangle(rx + (int)(half - fw), ry + 21, (int)fw, 6, rc);
      DrawRectangle(rx + (int)half - 1, ry + 18, 2, 12, WHITE);
      if (repFlashT > 0 && fabsf(repFlashD) >= 0.5f) { char fb[24]; snprintf(fb, sizeof fb, "%+d REP", (int)floorf(repFlashD + (repFlashD >= 0 ? .5f : -.5f))); float a = clampf(repFlashT / 0.8f, 0, 1); Color fc = repFlashD >= 0 ? (Color){ 110, 235, 140, 255 } : (Color){ 255, 95, 80, 255 }; fc.a = (unsigned char)(255 * a); DrawText(fb, W_ - 20 - MeasureText(fb, 18), ry + 34 + (int)((1 - a) * -4), 18, fc); } }
    /* mission */
    if (chap < NCH) {
        if (mstate == 1) { Stage *s = &ms[chap].s[stage]; int pw = MeasureText(s->text, 16) + 44 + ((s->type == S_TIMER || s->type == S_CHASE) ? 70 : 0); if (pw < 480) pw = 480; DrawRectangle(12, 12, pw, 52, (Color){ 0, 0, 0, 150 }); DrawText(ms[chap].title, 22, 16, 18, (Color){ 255, 220, 100, 255 }); DrawText(s->text, 22, 40, 16, WHITE); if (s->type == S_TIMER || s->type == S_CHASE) { char tb[32]; snprintf(tb, sizeof tb, "%d s", (int)fmaxf(0, s->count - pprog)); DrawText(tb, 12 + pw - 10 - MeasureText(tb, 16), 40, 16, (Color){ 255, 120, 80, 255 }); } }
        else { snprintf(buf, sizeof buf, "Next job: %s - talk to %s (yellow marker)  -  pays $%d", ms[chap].title, ms[chap].giver, (int)floorf(ms[chap].reward * rewardMul() + .5f)); int pw = MeasureText(buf, 16) + 20; DrawRectangle(12, 12, pw, 30, (Color){ 0, 0, 0, 150 }); DrawText(buf, 22, 18, 16, (Color){ 255, 220, 100, 255 }); }
    } else DrawText("Free roam. The city is yours.", 22, 18, 16, (Color){ 255, 220, 100, 255 });
    if (sjActiveI >= 0) {
        SideJob *j = &sj[sjActiveI];
        const char *st = j->type == SJ_TORCH ? "Hold the marker to torch it" : j->type == SJ_HIT ? "Eliminate the target" : j->type == SJ_HEIST ? (sjPhase == 0 ? "Steal the car" : "Deliver the car") : "Reach the drop before time runs out";
        snprintf(buf, sizeof buf, "Side job: %s - %s", j->title, st);
        int sy = (chap < NCH) ? (mstate == 1 ? 70 : 48) : 40; int pw = MeasureText(buf, 14) + 20; DrawRectangle(12, sy, pw, 24, (Color){ 0, 0, 0, 140 });
        DrawText(buf, 22, sy + 4, 14, (Color){ 150, 200, 255, 255 });
        if (j->type == SJ_COURIER) { char tb[32]; snprintf(tb, sizeof tb, "%d s", (int)fmaxf(0, 90 - sjProg)); DrawText(tb, 12 + pw - 10 - MeasureText(tb, 14), sy + 4, 14, (Color){ 255, 150, 150, 255 }); }
    }
    /* prompts */
    const char *prompt = NULL; char pb[160];
    if (modal == MO_NONE && pl.hp > 0) {
        if (chap < NCH && mstate == 0 && vdist(pl.p, ms[chap].gpos) < 56 && pl.car < 0) { snprintf(pb, sizeof pb, "[E] Talk to %s", ms[chap].giver); prompt = pb; }
        else if (pl.car < 0 && sjActiveI < 0 && sjNearGiver() >= 0) { int si = sjNearGiver(); snprintf(pb, sizeof pb, "[E] Side job: %s ($%d)", sj[si].title, (int)floorf(sj[si].reward * rewardMul() + .5f)); prompt = pb; }
        else if (pl.car < 0 && nearShop() >= 0) prompt = "[E] Shop";
        else if (atHome()) prompt = "[E] Safehouse: sleep, save, stash cash";
        else if (pl.car < 0) { int ni = -1; float bd = 38; for (int i = 0; i < MAXPED; i++) if (peds[i].on && !peds[i].dead && peds[i].kind == P_CIV && !peds[i].hostile) { float d = vdist(peds[i].p, pl.p); if (d < bd) { bd = d; ni = i; } } if (ni >= 0) prompt = "[E] Talk   [F] Enter car"; else if (nearestCar(46) >= 0) prompt = "[F] Enter car"; }
        else prompt = "[F] Exit car";
    }
    int msgTop = H_ - 130;
    if (mqn > 0) { int w2 = 760, x0 = (W_ - w2) / 2; if (x0 < 208) { x0 = 208; w2 = W_ - 208 - 24; if (w2 > 760) w2 = 760; } int ln = wrapRun(mq[0], 0, 0, w2 - 20, 16, WHITE, false); int bh = ln * 20 + 12; msgTop = H_ - 130 - bh; DrawRectangle(x0, msgTop, w2, bh, (Color){ 0, 0, 0, 180 }); wrapRun(mq[0], x0 + 10, msgTop + 6, w2 - 20, 16, WHITE, true); if (mqn > 1) { char mb[16]; snprintf(mb, sizeof mb, "+%d", mqn - 1); DrawText(mb, x0 + w2 - 8 - MeasureText(mb, 12), msgTop + bh - 16, 12, (Color){ 170, 170, 180, 255 }); } }
    if (prompt) { int py = mqn > 0 ? msgTop - 32 : H_ - 160; int pw = MeasureText(prompt, 20); DrawRectangle(W_ / 2 - pw / 2 - 10, py - 4, pw + 20, 28, (Color){ 0, 0, 0, 140 }); DrawText(prompt, W_ / 2 - pw / 2, py, 20, WHITE); }
    if (hintT > 0 && modal == MO_NONE) { const char *ht = "WASD move  Shift sprint  LMB shoot  1-7 / wheel weapons  F car  E talk/shop  M map  P phone  ESC pause"; DrawText(ht, 12, 74, 14, ColorAlpha(WHITE, clampf(hintT / 3.f, 0, 1) * 0.75f)); }
    if (pl.hp <= 0) { DrawRectangle(0, 0, W_, H_, (Color){ 0, 0, 0, (unsigned char)(150 * deadFade) }); DrawText("WASTED", W_ / 2 - MeasureText("WASTED", 80) / 2, H_ / 2 - 50, 80, (Color){ 200, 30, 30, 255 }); }
    if (pl.hurt > 0) DrawRectangleLinesEx((Rectangle){ 0, 0, (float)W_, (float)H_ }, 14, (Color){ 200, 0, 0, 90 });
}

static void drawModal(void) {
    int W_ = GetScreenWidth(), H_ = GetScreenHeight();
    if (modal == MO_DLG) {
        int bw = W_ - 232 > 860 ? 860 : W_ - 232, bx = (W_ - bw) / 2; if (bx < 208) { bx = 208; bw = W_ - 208 - 24; if (bw > 860) bw = 860; } int by = H_ - 220; DrawRectangle(bx, by, bw, 180, (Color){ 12, 12, 20, 235 }); DrawRectangleLinesEx((Rectangle){ (float)bx, (float)by, (float)bw, 180 }, 2, (Color){ 255, 210, 80, 255 });
        char *ln = dl[di]; char *col = strchr(ln, ':'); char sp[40] = ""; const char *tx = ln;
        if (col && col - ln < 38) { int n = (int)(col - ln); memcpy(sp, ln, n); sp[n] = 0; tx = col + 2; }
        Color sc = (strcmp(sp, PN) == 0) ? (Color){ 120, 220, 255, 255 } : (strcmp(sp, "Narrator") == 0 ? (Color){ 190, 190, 190, 255 } : (Color){ 255, 210, 80, 255 });
        DrawText(sp, bx + 20, by + 14, 22, sc); drawWrap(tx, bx + 20, by + 50, bw - 40, 22, WHITE);
        DrawText("[E] / [Space] continue", bx + bw - 230, by + 152, 16, (Color){ 160, 160, 170, 255 });
    } else if (modal == MO_SHOP && shopKind == 5) {
        int bw = 640, bx = (W_ - bw) / 2, by = H_ / 2 - 150; DrawRectangle(bx, by, bw, 300, (Color){ 12, 20, 16, 240 }); DrawRectangleLinesEx((Rectangle){ (float)bx, (float)by, (float)bw, 300 }, 2, (Color){ 120, 255, 160, 255 });
        DrawText("MERCY PHARMACY", bx + 20, by + 14, 28, (Color){ 160, 255, 190, 255 }); char b[160]; snprintf(b, sizeof b, "Cash: $%d", pl.money); DrawText(b, bx + bw - 170, by + 20, 22, WHITE);
        drawRepLine(bx + 20, by + 50);
        snprintf(b, sizeof b, "[1] Medkit  -  $%d   (heals up to 90 over 1.5 s)", priced(120)); DrawText(b, bx + 24, by + 80, 20, WHITE);
        snprintf(b, sizeof b, "[2] Med bag (3 medkits)  -  $%d", priced(300)); DrawText(b, bx + 24, by + 120, 20, WHITE);
        snprintf(b, sizeof b, "You carry %d medkit(s). Press H in a fight to use one.", pl.medkits); DrawText(b, bx + 24, by + 180, 18, (Color){ 200, 255, 220, 255 });
        DrawText("[ESC] / [E] leave", bx + 24, by + 260, 16, (Color){ 170, 170, 180, 255 });
    } else if (modal == MO_SHOP) {
        int bw = 640, bx = (W_ - bw) / 2, by = H_ / 2 - 260; DrawRectangle(bx, by, bw, 520, (Color){ 12, 14, 20, 240 }); DrawRectangleLinesEx((Rectangle){ (float)bx, (float)by, (float)bw, 520 }, 2, (Color){ 80, 220, 110, 255 });
        DrawText("ARMS & SUPPLY", bx + 20, by + 14, 28, (Color){ 120, 240, 150, 255 }); char b[160]; snprintf(b, sizeof b, "Cash: $%d", pl.money); DrawText(b, bx + bw - 170, by + 20, 22, WHITE);
        for (int k = 1; k < NW; k++) { bool sel = (pl.wep == k); snprintf(b, sizeof b, "%s[%d] %s  -  %s", sel ? "> " : "", k, W[k].name, pl.own[k] ? "ammo" : "buy"); DrawText(b, bx + 24, by + 76 + (k - 1) * 40, 20, sel ? (Color){ 255, 230, 140, 255 } : WHITE); snprintf(b, sizeof b, "$%d  (+%d rounds $%d)", priced(pl.own[k] ? W[k].ammoP : W[k].price), (int)(W[k].ammoN * (pl.extMag[k] ? 1.5f : 1.f)), priced(W[k].ammoP)); DrawText(b, bx + 380, by + 78 + (k - 1) * 40, 16, (Color){ 255, 220, 120, 255 }); }
        snprintf(b, sizeof b, "[8] Body armor  $%d", priced(300)); DrawText(b, bx + 24, by + 76 + 6 * 40, 20, WHITE); snprintf(b, sizeof b, "[9] Medkit  $%d  (use with H)", priced(120)); DrawText(b, bx + 24, by + 76 + 7 * 40, 20, WHITE);
        drawRepLine(bx + 24, by + 46);
        if (attachAvailable(pl.wep)) {
            snprintf(b, sizeof b, "Attachments for your equipped %s:", W[pl.wep].name); DrawText(b, bx + 24, by + 76 + 8 * 40 - 4, 15, (Color){ 180, 220, 255, 255 });
            DrawText(pl.extMag[pl.wep] ? "[Z] Extended mag - fitted" : "[Z] Extended mag", bx + 24, by + 76 + 8 * 40 + 16, 16, pl.extMag[pl.wep] ? (Color){ 120, 255, 160, 255 } : WHITE);
            DrawText(pl.suppr[pl.wep] ? "[X] Suppressor - fitted" : "[X] Suppressor", bx + 260, by + 76 + 8 * 40 + 16, 16, pl.suppr[pl.wep] ? (Color){ 120, 255, 160, 255 } : WHITE);
            DrawText(pl.sight[pl.wep] ? "[C] Laser sight - fitted" : "[C] Laser sight", bx + 24, by + 76 + 8 * 40 + 36, 16, pl.sight[pl.wep] ? (Color){ 120, 255, 160, 255 } : WHITE);
        } else DrawText("Equip a firearm (press 1-4) to see its attachments.", bx + 24, by + 76 + 8 * 40 - 4, 15, (Color){ 150, 150, 160, 255 });
        DrawText("[ESC] / [E] leave", bx + 24, by + 480, 16, (Color){ 170, 170, 180, 255 });
    } else if (modal == MO_PHONE) {
        int bw = 450, bh = 400, bx = W_ - bw - 30, by = H_ / 2 - bh / 2; DrawRectangle(bx, by, bw, bh, (Color){ 12, 14, 22, 240 }); DrawRectangleLinesEx((Rectangle){ (float)bx, (float)by, (float)bw, (float)bh }, 2, (Color){ 120, 200, 255, 255 });
        DrawText("PHONE", bx + 20, by + 14, 26, (Color){ 120, 220, 255, 255 });
        const char *ts = "No taxi on the way";
        if (taxiLive()) { Car *c = &cars[taxiI]; ts = c->driver == 1 ? "Taxi: you're riding" : c->ap == 1 ? "Taxi: on its way to you" : c->ap == 2 ? "Taxi: driving you" : "Taxi: waiting for a call"; }
        DrawText(ts, bx + 20, by + 56, 16, (Color){ 200, 230, 255, 255 });
        { char tb[80]; snprintf(tb, sizeof tb, "[1] Call a taxi   (about $%d + distance)", priced(20)); DrawText(tb, bx + 20, by + 100, 20, WHITE); }
        DrawText("[2] Cancel taxi", bx + 20, by + 140, 20, WHITE);
        DrawText("[3] Hang up", bx + 20, by + 180, 20, WHITE);
        { bool wanted = stars() > 0 || pl.heat > 0; char tb[96];
          if (wanted) snprintf(tb, sizeof tb, "[4] Bribe the cops  -  $%d  (~%d%% to work)", (int)bribeCost(), (int)roundf(bribeChance() * 100));
          else snprintf(tb, sizeof tb, "[4] Bribe the cops  -  no heat to shake off");
          DrawText(tb, bx + 20, by + 216, 18, wanted ? (Color){ 255, 210, 120, 255 } : GRAY); }
        DrawText("Costs cash either way. Fail and the heat gets worse.", bx + 20, by + 240, 14, (Color){ 190, 190, 200, 255 });
        DrawText(wpSet ? "Waypoint: set (M to change it)" : "No waypoint. Open the map (M) and click.", bx + 20, by + 292, 14, (Color){ 200, 200, 210, 255 });
        DrawText("Get in the taxi (F) and it drives you there.", bx + 20, by + 316, 14, (Color){ 200, 200, 210, 255 });
    } else if (modal == MO_HOUSE) {
        int bw = 640, bh = 340, bx = (W_ - bw) / 2, by = H_ / 2 - bh / 2; char hb[200]; bool cops = stars() > 0;
        DrawRectangle(bx, by, bw, bh, (Color){ 12, 16, 26, 242 }); DrawRectangleLinesEx((Rectangle){ (float)bx, (float)by, (float)bw, (float)bh }, 2, (Color){ 130, 190, 255, 255 });
        DrawText("YOUR SAFEHOUSE", bx + 20, by + 14, 28, (Color){ 150, 205, 255, 255 });
        { int hh = (int)gtime % 24, mm = (int)((gtime - floorf(gtime)) * 60); snprintf(hb, sizeof hb, "%02d:%02d", hh, mm); DrawText(hb, bx + bw - 20 - MeasureText(hb, 20), by + 20, 20, WHITE); }
        snprintf(hb, sizeof hb, "Cash: $%d     Stash: $%d", pl.money, stash); DrawText(hb, bx + 20, by + 52, 20, WHITE);
        DrawText(cops ? "[1] Sleep until morning  (cops are outside)" : "[1] Sleep until morning (08:00) and heal fully", bx + 24, by + 96, 20, cops ? GRAY : WHITE);
        DrawText(mstate == 1 ? "[2] Save game  (not during a job)" : "[2] Save game", bx + 24, by + 132, 20, mstate == 1 ? GRAY : WHITE);
        snprintf(hb, sizeof hb, "[3] Stash all cash  ($%d)", pl.money); DrawText(hb, bx + 24, by + 168, 20, WHITE);
        snprintf(hb, sizeof hb, "[4] Take out the stash  ($%d)", stash); DrawText(hb, bx + 24, by + 204, 20, WHITE);
        DrawText("[5] Read the case files", bx + 24, by + 236, 20, WHITE);
        if (houseNote[0]) DrawText(houseNote, bx + 24, by + 264, 18, (Color){ 255, 220, 120, 255 });
        DrawText("Stashed cash is safe if you get wasted. The game also autosaves after every job.", bx + 24, by + 292, 15, (Color){ 190, 200, 215, 255 });
        DrawText("[ESC] / [E] leave", bx + 24, by + 310, 16, (Color){ 170, 170, 180, 255 });
    } else if (modal == MO_PROPERTY) {
        int bw = 600, bh = 300, bx = (W_ - bw) / 2, by = H_ / 2 - bh / 2; char hb[240];
        DrawRectangle(bx, by, bw, bh, (Color){ 16, 18, 28, 242 }); DrawRectangleLinesEx((Rectangle){ (float)bx, (float)by, (float)bw, (float)bh }, 2, (Color){ 220, 180, 120, 255 });
        int bi = (propertyB >= 0 && propertyB < nb) ? propertyB : nearBuilding();
        if (bi < 0) { modal = MO_NONE; }
        else {
            Building *b = &bl[bi]; int price = (b->w * b->h + 1) * 150; int polCost = price / 5; int payout = price * 2;
            snprintf(hb, sizeof hb, "PROPERTY: %s", b->name); DrawText(hb, bx + 20, by + 14, 24, (Color){ 230, 200, 140, 255 });
            snprintf(hb, sizeof hb, "Cash: $%d", pl.money); DrawText(hb, bx + bw - 160, by + 20, 20, WHITE);
            snprintf(hb, sizeof hb, "Size %dx%d  %s", b->w, b->h, b->owned ? "OWNED" : "not owned"); DrawText(hb, bx + 20, by + 50, 18, b->owned ? (Color){ 120, 255, 160, 255 } : GRAY);
            if (b->owned) { snprintf(hb, sizeof hb, "Income: $%.0f/day  %s", b->incomeRate * 86400, b->burnt ? "BURNT" : "intact"); DrawText(hb, bx + 20, by + 80, 18, WHITE); }
            if (!b->owned) { snprintf(hb, sizeof hb, "[1] Buy property  -  $%d", price); DrawText(hb, bx + 24, by + 120, 20, WHITE); }
            else { snprintf(hb, sizeof hb, "[2] Buy fire policy  -  $%d  (payout $%d)", polCost, payout); DrawText(hb, bx + 24, by + 120, 20, b->insured ? GRAY : WHITE); }
            if (b->insured) { snprintf(hb, sizeof hb, "Policy active. Payout if torched."); DrawText(hb, bx + 24, by + 156, 18, (Color){ 255, 220, 120, 255 }); }
            if (b->burnt && b->insured && !b->claimPaid) { snprintf(hb, sizeof hb, "[3] Collect payout  -  $%d", payout); DrawText(hb, bx + 24, by + 192, 20, (Color){ 255, 200, 80, 255 }); }
            snprintf(hb, sizeof hb, "Investigator suspicion: %d%%", invSuspicion); DrawText(hb, bx + 24, by + 230, 16, invSuspicion > 60 ? (Color){ 255, 90, 90, 255 } : (Color){ 200, 200, 210, 255 });
            DrawText("[ESC] / [E] leave", bx + 24, by + bh - 24, 16, (Color){ 170, 170, 180, 255 });
        }
    } else if (modal == MO_CHEAT) {
        int rows = CHEAT_FIXED + cheatMisN, visible = 16, bw = 560, bh = 480;
        int bx = W_ / 2 - bw / 2, by = H_ / 2 - bh / 2; if (by < 10) by = 10;
        DrawRectangle(bx, by, bw, bh, (Color){ 10, 10, 16, 245 });
        DrawRectangleLinesEx((Rectangle){ (float)bx, (float)by, (float)bw, (float)bh }, 2, (Color){ 255, 80, 200, 255 });
        DrawText("CHEAT MENU", bx + 20, by + 12, 26, (Color){ 255, 120, 220, 255 });
        int top = cheatSel - visible / 2; if (top > rows - visible) top = rows - visible; if (top < 0) top = 0;
        for (int i = 0; i < visible && top + i < rows; i++) {
            int r = top + i; char lab[96];
            if (r < CHEAT_ACTS) snprintf(lab, sizeof lab, "%s", CHEAT_ACT[r]);
            else if (r < CHEAT_FIXED) { int hr = r - CHEAT_ACTS; snprintf(lab, sizeof lab, "%s: %s", hr % 2 ? "Start heist now" : "Place on map", HD[hr / 2].name); }
            else { int m = cheatMis[r - CHEAT_FIXED]; snprintf(lab, sizeof lab, "Go to mission %d: %s", m + 1, ms[m].title); }
            Color c = r == cheatSel ? (Color){ 255, 220, 120, 255 } : WHITE;
            int y = by + 50 + i * 22;
            DrawText(r == cheatSel ? ">" : " ", bx + 16, y, 20, c);
            DrawText(lab, bx + 40, y, 20, c);
        }
        DrawText("UP/DOWN select   ENTER apply   ESC close", bx + 20, by + bh - 30, 16, (Color){ 200, 200, 210, 255 });
    } else if (modal == MO_CHOICE) {
        int bw = 820, bx = (W_ - bw) / 2, by = H_ / 2 - 120; DrawRectangle(bx, by, bw, 240, (Color){ 12, 12, 20, 245 }); DrawRectangleLinesEx((Rectangle){ (float)bx, (float)by, (float)bw, 240 }, 2, (Color){ 255, 210, 80, 255 });
        const char *q = crossOn == 1 ? "Your cash is enough to leave. Stay in Tigrisidas, or head north?" : crossOn == 2 ? "Little Getos is watching. Do you get out of crime, or stay in?" : chap == 9 ? "The case is open. What do you do with the ledger?" : "The witness has spoken. Where does her statement go?";
        const char *o1 = crossOn == 1 ? "[1] Stay in Tigrisidas. Let the city keep what it has." : crossOn == 2 ? "[1] Get out of crime. Walk away clean." : chap == 9 ? "[1] Keep one copy. Someone has to remember." : "[1] Give it to the newspapers. Let the city read it.";
        const char *o2 = crossOn == 1 ? "[2] Head north to Little Getos. Money stays quiet up there." : crossOn == 2 ? "[2] Stay in crime. Mike has work for you." : chap == 9 ? "[2] Burn it all. Ask no more questions." : "[2] Hand it to Lt. Hale. Quiet, and paid for.";
        DrawText(q, bx + 20, by + 30, 22, WHITE); DrawText(o1, bx + 30, by + 100, 20, (Color){ 255, 220, 120, 255 }); DrawText(o2, bx + 30, by + 140, 20, (Color){ 255, 220, 120, 255 });
    } else if (modal == MO_PAUSE) {
        DrawRectangle(0, 0, W_, H_, (Color){ 0, 0, 0, 150 }); DrawText("PAUSED", W_ / 2 - MeasureText("PAUSED", 60) / 2, H_ / 2 - 80, 60, WHITE);
        DrawText("[ESC] resume    [Q] quit to title", W_ / 2 - MeasureText("[ESC] resume    [Q] quit to title", 22) / 2, H_ / 2, 22, (Color){ 220, 220, 220, 255 });
    } else if (modal == MO_MAP) {
        DrawRectangle(0, 0, W_, H_, (Color){ 0, 0, 0, 210 }); float sz = (float)(H_ - 80 < W_ - 80 ? H_ - 80 : W_ - 80); float ox = (W_ - sz) / 2, oy = 40;
        DrawTexturePro(miniTex, (Rectangle){ 0, 0, MW, MH }, (Rectangle){ ox, oy, sz, sz }, V(0, 0), 0, WHITE); DrawRectangleLines((int)ox, (int)oy, (int)sz, (int)sz, WHITE);
        #define BM(p) V(ox + (p).x / (MW * TILE) * sz, oy + (p).y / (MH * TILE) * sz)
        for (int i = 0; i < nb; i++) if (bl[i].special == 1) { Vector2 q = BM(doorOf(&bl[i])); DrawText("$", (int)q.x - 4, (int)q.y - 8, 18, (Color){ 80, 255, 120, 255 }); }
        for (int i = 0; i < nb; i++) if (bl[i].special == 5) { Vector2 q = BM(doorOf(&bl[i])); DrawText("+", (int)q.x - 5, (int)q.y - 9, 20, (Color){ 170, 255, 200, 255 }); }
        { Vector2 q = BM(spawnPos); DrawText("H", (int)q.x - 5, (int)q.y - 9, 20, (Color){ 130, 190, 255, 255 }); }
        for (int i = 0; i < NSJ; i++) if (sj[i].active && i != sjActiveI) { Vector2 q = BM(sj[i].giverPos); DrawCircleV(q, 5, (Color){ 80, 170, 255, 255 }); }
        if (sjActiveI >= 0) { Vector2 q = BM(sjTarget()); DrawCircleV(q, 6, (Color){ 80, 170, 255, 255 }); }
        { Vector2 q = BM(bl[hqB].special == 2 ? doorOf(&bl[hqB]) : pl.p); DrawText("D", (int)q.x - 5, (int)q.y - 26, 18, (Color){ 255, 220, 80, 255 }); }
        if (chap < NCH) { Vector2 tp = mstate == 0 ? ms[chap].gpos : ms[chap].s[stage].pos; Vector2 q = BM(tp); DrawCircleV(q, 6, (Color){ 255, 220, 60, 255 }); }
        if (wpSet) { Vector2 q = BM(wp); DrawCircleV(q, 6, (Color){ 200, 80, 255, 255 }); }
        if (hIdx < NHE && hPhase == 0 && hContactB >= 0) { Vector2 q = BM(doorOf(&bl[hContactB])); DrawCircleV(q, 6, (Color){ 230, 60, 60, 255 }); DrawText("!", (int)q.x - 3, (int)q.y - 10, 16, (Color){ 230, 60, 60, 255 }); }
        if (hPhase == 1) { Vector2 q = BM(doorOf(&bl[hBld])); DrawCircleV(q, 6, (Color){ 230, 60, 60, 255 }); DrawText("!", (int)q.x - 3, (int)q.y - 10, 16, (Color){ 230, 60, 60, 255 }); }
        if (hPhase == 3) { Vector2 q = BM(hDrop); DrawCircleV(q, 6, (Color){ 80, 200, 255, 255 }); }
        { Vector2 q = BM(pl.p); DrawCircleV(q, 5, WHITE); DrawCircleLines((int)q.x, (int)q.y, 7, BLACK); }
        DrawText("[M] close   click = waypoint   D = Daylight HQ   H = safehouse   $ = gun shops   + = pharmacy   yellow dot = objective", 20, H_ - 28, 18, WHITE);
    }
}

