/* =====================================================================
   player.c -- player movement, shooting, and the weapon wheel
   =====================================================================
     * nearestCar()/enterCar()/exitCar()   getting in and out of vehicles.
     * playerFire()                        fires the currently-equipped
                                            weapon (see entities.c's W[]).
     * wheelPick()                         maps the mouse angle to a
                                            weapon-wheel slice while Q is
                                            held.
     * playerUpdate()                      the main per-frame player
                                            controller: WASD movement
                                            (or driving input while in a
                                            car), aiming, firing, healing
                                            (H, consumes a medkit), and
                                            the weapon wheel (Q + mouse,
                                            scroll to pick, release to
                                            equip).

   Depends on: entities.c (pl, cars[]), combat.c (fireBullet), world.c
   (collision for on-foot movement). */
static int nearestCar(float r) { int b = -1; float bd = r; for (int i = 0; i < MAXCAR; i++) { Car *c = &cars[i]; if (!c->on || c->wreck) continue; float d = vdist(c->p, pl.p); if (d < bd) { bd = d; b = i; } } return b; }
static void enterCar(void) {
    int i = nearestCar(46); if (i < 0) return; Car *c = &cars[i];
    if (c->driver == 2) {
        Vector2 side = V(-vang(c->ang).y, vang(c->ang).x);
        int pi = spawnPed(vadd(c->p, vmul(side, 26)), P_CIV); if (pi >= 0) { peds[pi].flee = 8; peds[pi].p = vadd(c->p, vmul(side, 26)); }
        addHeat(c->kind == 1 ? 2.5f : 0.6f); addRep(c->kind == 1 ? -1.5f : -0.5f);
    }
    if (c->kind == 3) { c->ap = 0; c->keep = false; }
    sfxUI(SFX_CLICK, 0.8f);
    c->driver = 1; c->mode = 1; c->v = (c->mode == 0) ? vmul(DV[c->dir], c->speed) : c->v; pl.car = i;
}
static void exitCar(void) {
    Car *c = &cars[pl.car]; Vector2 f = vang(c->ang), s = V(-f.y, f.x); Vector2 cand[4] = { vadd(c->p, vmul(s, 28)), vsub(c->p, vmul(s, 28)), vadd(c->p, vmul(f, 34)), vsub(c->p, vmul(f, 34)) };
    pl.p = c->p; for (int k = 0; k < 4; k++) if (pedFreeAt(cand[k])) { pl.p = cand[k]; break; }
    c->driver = 0; c->mode = 2; pl.car = -1; if (c->kind == 3) { c->ap = 0; c->keep = false; }
}
static int shotsFired = 0, stakeoutBaseShots = 0;
static void playerFire(void) {
    shotsFired++;
    int w = pl.wep; const Weapon *wp = &W[w];
    if (wp->kind == 0 && w == 0) {
        pl.cd = 1.0f / wp->rate; Vector2 f = vang(pl.ang);
        for (int i = 0; i < MAXPED; i++) { Ped *q = &peds[i]; if (!q->on || q->dead) continue; Vector2 r = vsub(q->p, pl.p); if (vlen(r) < 30 && vdot(vnorm(r), f) > 0.3f) { hitPed(i, wp->dmg, f, true); break; } }
        sfxAt(SFX_PUNCH, pl.p, 0.8f); sparks(vadd(pl.p, vmul(f, 18)), 2); return;
    }
    if (pl.ammo[w] <= 0) { pl.cd = 0.3f; return; }
    float spreadScale = pl.sight[w] ? 0.45f : 1.f;        /* laser/sight: tighter grouping */
    float dmgScale = pl.suppr[w] ? 0.85f : 1.f;            /* suppressor: a little less punch */
    float hearRange = pl.suppr[w] ? 180.f : 450.f;         /* suppressor: cops only notice up close */
    float heatPerShot = (pl.suppr[w] ? 0.008f : 0.03f);
    pl.ammo[w]--; pl.cd = 1.0f / wp->rate; fireBullet(pl.p, pl.ang, w, 0, dmgScale, 1, spreadScale); if (wp->kind != 2) shake = fmaxf(shake, (wp->kind == 1 ? 7 : 2) * (pl.suppr[w] ? 0.4f : 1.f));
    for (int i = 0; i < MAXPED; i++) { Ped *q = &peds[i]; if (q->on && !q->dead && q->kind == P_COP && vdist(q->p, pl.p) < hearRange && wp->kind != 2) addHeat(heatPerShot); }
}
/* ---- weapon wheel: hold Q, point the mouse at a slice, release to equip.
   Time slows while the wheel is open. Fists are always on the wheel. */
static bool wheelOn = false;
static int wheelList[NW], wheelN = 0;
static void wheelBuild(void) { wheelN = 0; for (int k = 0; k < NW; k++) if (pl.own[k]) wheelList[wheelN++] = k; }
static int wheelPick(void) {
    Vector2 m = GetMousePosition(); float cx = GetScreenWidth() / 2.f, cy = GetScreenHeight() / 2.f;
    float dx = m.x - cx, dy = m.y - cy;
    if (wheelN == 0 || dx * dx + dy * dy < 60.f * 60.f) return -1;
    float a = atan2f(dy, dx) + PI_F / 2; if (a < 0) a += 2 * PI_F; if (a >= 2 * PI_F) a -= 2 * PI_F;
    int i = (int)(a / (2 * PI_F / wheelN)); if (i >= wheelN) i = wheelN - 1;
    return wheelList[i];
}
static void playerUpdate(float dt) {
    if (pl.hp <= 0) {
        wheelOn = false; pl.respawn -= dt; deadFade = clampf(deadFade + dt, 0, 1);
        if (pl.respawn <= 0) { pl.hp = 100; pl.armor = 0; pl.p = spawnPos; pl.heat = 0; int fine = pl.money / 10 + 100; pl.money -= (fine > pl.money ? pl.money : fine); deadFade = 0; pushMsg("You wake up at your safehouse. Hospital bills: paid."); }
        return;
    }
    pl.hurt -= dt; pl.cd -= dt;
    Vector2 m = GetScreenToWorld2D(GetMousePosition(), cam);
    if (modal != MO_NONE) { wheelOn = false; if (pl.car >= 0) pl.p = cars[pl.car].p; return; }
    if (pl.car < 0) {
        Vector2 mv = V(0, 0);
        if (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP)) mv.y -= 1; if (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN)) mv.y += 1;
        if (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT)) mv.x -= 1; if (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT)) mv.x += 1;
        float sp = IsKeyDown(KEY_LEFT_SHIFT) ? 235.f : 150.f;
        if (vlen(mv) > 0) pl.p = vadd(pl.p, vmul(vnorm(mv), sp * dt));
        pushOut(&pl.p, 8);
        if (IsKeyPressed(KEY_F)) enterCar();
    } else {
        pl.p = cars[pl.car].p; if (IsKeyPressed(KEY_F)) exitCar();
    }
    if (pl.healT > 0) {
        if (pl.hp < pl.healLast - 0.5f || pl.hp <= 0) { pl.healT = 0; pushMsg("Treatment interrupted!"); }
        else { pl.healT -= dt; pl.hp = clampf(pl.hp + 60 * dt, 0, 100); if (pl.healT <= 0) pushMsg("Medkit used."); }
        pl.healLast = pl.hp;
    } else if (IsKeyPressed(KEY_H) && pl.medkits > 0 && pl.hp > 0 && pl.hp < 100) { pl.medkits--; pl.healT = 1.5f; pl.healLast = pl.hp; }
    pl.ang = atan2f(m.y - pl.p.y, m.x - pl.p.x);
    for (int k = 0; k < NW; k++) if (IsKeyPressed(KEY_ONE + k) && pl.own[k]) pl.wep = k;
    float wh = GetMouseWheelMove();
    if (wh != 0) { int d = wh > 0 ? 1 : -1; for (int t = 0; t < NW; t++) { pl.wep = (pl.wep + d + NW) % NW; if (pl.own[pl.wep]) break; } }
    if (IsKeyDown(KEY_Q)) { wheelOn = true; wheelBuild(); }
    else if (wheelOn) { int pick = wheelPick(); if (pick >= 0) pl.wep = pick; wheelOn = false; }
    bool trig = !wheelOn && (W[pl.wep].autof ? IsMouseButtonDown(MOUSE_BUTTON_LEFT) : IsMouseButtonPressed(MOUSE_BUTTON_LEFT));
    if (trig && pl.cd <= 0) playerFire();
    for (int i = 0; i < MAXPK; i++) { Pickup *p = &pk[i]; if (!p->on) continue; p->t += dt; if (vdist(p->p, pl.p) < 20) {
        if (p->kind == 0) pl.money += p->val; else if (p->kind == 1) { pl.ammo[p->wep] += p->val; pl.own[p->wep] = true; } else if (p->kind == 2) pl.medkits++; else pl.armor = clampf(pl.armor + p->val, 0, 100);
        sfxUI(p->kind == 0 ? SFX_CASH : SFX_PICK, 0.7f); p->on = false; } else if (p->t > 90) p->on = false; }
}

