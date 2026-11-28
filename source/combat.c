/* =====================================================================
   combat.c -- damage, death, explosions, bullets
   =====================================================================
   Everything that turns "something got shot/hit/burned" into a game-state
   change:
     * killPed/hitPed/carDamage/wreckCar   apply damage, trigger death/
                                            wreck VFX and drop loot.
     * explode()                           radial damage + fire + shake,
                                            used by RPG/grenades/car wrecks.
     * hurtPlayer()                        player damage, armor absorption,
                                            screen shake, death handling.
     * fireBullet()/updBullets()           spawns/simulates bullets using
                                            the Weapon table (entities.c)
                                            and resolves hits against peds/
                                            cars/buildings (world.c).

   Depends on: entities.c (Car/Ped/Bullet/Weapon, pl), world.c (collision),
   audio.c (sfxAt for impact sounds). heliDown() lives here because a
   downed helicopter is just another "something died" case. */
static void hurtPlayer(float d);
static void explode(Vector2 p, float r, float dmg, int owner);
static void failMission(const char *why);
static bool heistSaveMoment(void);
static void heliDown(void) {
    if (!heli.on) return;
    heli.on = false; heliT = 40; Vector2 p = heli.p;
    explode(p, 70, 45, 0); pushMsg("Helicopter down.");
}

static void killPed(int i, bool byP) {
    Ped *q = &peds[i]; if (q->dead) return; q->dead = true; q->deadT = 0; q->hp = 0; blood(q->p, 14); sfxAt(SFX_DIE, q->p, 0.8f);
    if (q->kind == P_CIV) { if (rnd() % 100 < 70) dropPickup(q->p, 0, ri(8, 70), 0); if (byP) addHeat(1.0f); }
    if (q->kind == P_COP) { dropPickup(q->p, 0, ri(30, 90), 0); dropPickup(q->p, 1, W[1].ammoN, 1); if (byP) addHeat(2.5f); }
    if (q->kind == P_GANG || q->kind == P_HIT) { dropPickup(q->p, 0, ri(40, 160), 0); dropPickup(q->p, 1, W[q->wep].ammoN, q->wep); if (rnd() % 5 == 0) dropPickup(q->p, 2, 35, 0); }
    if (byP) {
        pl.kills++;
        if (q->kind == P_CIV && !q->hostile) addRep(PRESS_LOVE ? -1.5f : -3.f);
        else if (q->kind == P_COP) addRep(-2.5f);
        else if ((q->kind == P_GANG || q->kind == P_HIT) && !q->mission && rep < 25.f) addRep(fminf(0.4f, 25.f - rep));
    }
}
static void hitPed(int i, float d, Vector2 dir, bool byP) {
    Ped *q = &peds[i]; if (!q->on || q->dead) return;
    q->hp -= d; q->v = vadd(q->v, vmul(dir, 40)); blood(q->p, 4); q->wake = true;
    if (q->kind == P_CIV) { q->flee = 6; if (byP) { addHeat(0.35f); if (rnd() % 100 < 14) { q->hostile = true; q->wep = 1; } } }
    if (q->kind == P_COP && byP) addHeat(1.5f);
    if (q->hp <= 0) killPed(i, byP);
}
static void wreckCar(int i);
/* record where an impact landed, in the car's own facing-relative space, so the dent rides
   along (and rotates) with the body afterwards instead of staying pinned to a world point.
   Only a real hit leaves a mark (see carDamageAt's threshold) -- grazes and DOT-style damage
   (fire zones, slow burning) don't spam the panel with scratches. */
static void addDent(Car *c, Vector2 atWorld, float sev) {
    Vector2 f = vang(c->ang), s = V(-f.y, f.x), d = vsub(atWorld, c->p);
    int slot = c->dentN % MAXDENT; c->dentN++;
    c->dent[slot] = V(clampf(vdot(d, f), -c->len * .46f, c->len * .46f), clampf(vdot(d, s), -c->wid * .46f, c->wid * .46f));
    c->dentSev[slot] = clampf(sev, .3f, 1.f);
}
/* carDamageAt: the real damage path, taking the world-space point the hit landed at (bullet
   impact, explosion centre, collision contact point...) so the resulting dent shows up in the
   right place on the body. carDamage() is the old position-agnostic call (used wherever no
   better point is known) and just dents the car's own centre. */
static void carDamageAt(int i, float d, bool byP, Vector2 atWorld) {
    Car *c = &cars[i]; if (!c->on || c->wreck) return; c->hp -= d;
    if (c->driver == 1) hurtPlayer(d * (c->bike ? 0.5f : 0.2f)); /* a bike's rider has no bodywork between them and the impact */
    if (byP && c->kind == 1) addHeat(0.3f);
    if (d > 3.f) addDent(c, atWorld, d / 40.f); /* small continuous damage (fire ticks etc) stays below this and leaves no mark */
    if (c->hp <= 0) wreckCar(i);
}
static void carDamage(int i, float d, bool byP) { carDamageAt(i, d, byP, cars[i].p); }
static void wreckCar(int i) {
    Car *c = &cars[i]; if (c->wreck) return; c->wreck = true; c->wreckT = 0; c->hp = 0;
    if (c->driver == 1) { pl.car = -1; pl.p = vadd(c->p, V(0, 24)); hurtPlayer(c->bike ? 55 : 35); }
    c->driver = 0; c->mode = 2; c->col = (Color){ 30, 28, 26, 255 };
    explode(c->p, 80, 90, 0);
}
static void explode(Vector2 p, float r, float dmg, int owner) {
    for (int i = 0; i < 26; i++) { flameAt(p); spawnPart(3, p, vmul(vang(rf(0, 6.28f)), rf(40, 220)), rf(0.3f, 0.8f), rf(5, 10), (Color){ 255, 160, 30, 230 }); }
    for (int i = 0; i < 10; i++) smokeAt(vadd(p, V(rf(-14, 14), rf(-14, 14))));
    sparks(p, 12); shake = fmaxf(shake, 14); sfxAt(SFX_EXPLO, p, 1.1f);
    for (int i = 0; i < MAXPED; i++) { Ped *q = &peds[i]; if (!q->on || q->dead) continue; float d = vdist(p, q->p); if (d < r) hitPed(i, dmg * (1 - d / r), vnorm(vsub(q->p, p)), owner == 0); }
    for (int i = 0; i < MAXCAR; i++) { Car *c = &cars[i]; if (!c->on || c->wreck) continue; float d = vdist(p, c->p); if (d < r * 1.1f) { c->v = vadd(c->v, vmul(vnorm(vsub(c->p, p)), 140 * (1 - d / r))); if (c->mode == 0) { c->mode = 2; c->t = 0; } carDamageAt(i, dmg * (1 - d / (r * 1.1f)) + 4, owner == 0, p); } }
    if (pl.car < 0 && pl.hp > 0) { float d = vdist(p, pl.p); if (d < r) hurtPlayer(dmg * (1 - d / r) * (owner == 0 ? 0.6f : 1)); }
    if (heli.on) { float d = vdist(p, heli.p); if (d < r * 1.2f) { heli.hp -= dmg * (1 - d / (r * 1.2f)) * 1.5f + 4; if (heli.hp <= 0) heliDown(); } }
}
static void hurtPlayer(float d) {
    if (pl.hp <= 0 || d <= 0) return;
    if (pl.armor > 0) { float a = fminf(pl.armor, d * 0.6f); pl.armor -= a; d -= a; }
    if (pl.hurt <= 0) sfxUI(SFX_HURT, 0.7f);
    pl.hp -= d; pl.hurt = 0.25f;
    if (pl.hp <= 0 && heistSaveMoment()) pl.hp = 6;
    if (pl.hp <= 0) {
        pl.hp = 0; pl.respawn = 3.5f; if (pl.car >= 0) { cars[pl.car].driver = 0; cars[pl.car].mode = 2; pl.car = -1; }
        failMission("You got wasted.");
    }
}
static void fireBullet(Vector2 o, float ang, int w, int owner, float dmgScale, float spdScale, float spreadScale) {
    const Weapon *wp = &W[w];
    for (int k = 0; k < wp->pellets; k++) for (int i = 0; i < MAXBUL; i++) if (!bul[i].on) {
        float a = ang + rf(-1, 1) * wp->spread * spreadScale; Vector2 d = vang(a);
        bul[i] = (Bullet){ vadd(o, vmul(d, 14)), vmul(d, wp->spd * spdScale), wp->range / (wp->spd * spdScale), wp->dmg * dmgScale, owner, wp->kind, true }; break;
    }
    sfxAt(WSFX[w], o, owner == 0 ? 1.f : .5f);
    spawnPart(1, vadd(o, vmul(vang(ang), 16)), V(0, 0), 0.06f, 5, (Color){ 255, 240, 160, 255 });
    if (wp->kind == 0) for (int i = 0; i < MAXPED; i++) { Ped *q = &peds[i]; if (q->on && !q->dead && q->kind == P_CIV && vdist(q->p, o) < 380) { if (q->flee <= 0) q->flee = 6; } }
    if (owner == 0 && wp->kind == 0) { for (int i = 0; i < MAXPED; i++) { Ped *q = &peds[i]; if (q->on && !q->dead && q->kind == P_COP && vdist(q->p, o) < 420) addHeat(0.02f); } }
}
static void igniteBuildingAt(Vector2 p);
static void updBullets(float dt) {
    for (int i = 0; i < MAXBUL; i++) {
        Bullet *b = &bul[i]; if (!b->on) continue;
        int steps = (int)(vlen(b->v) * dt / 8) + 1; float sd = dt / steps;
        for (int s = 0; s < steps && b->on; s++) {
            b->p = vadd(b->p, vmul(b->v, sd)); b->life -= sd;
            if (b->kind == 2 && rnd() % 3 == 0) flameAt(b->p);
            if (solidPx(b->p.x, b->p.y)) {
                if (tileAt((int)(b->p.x / TILE), (int)(b->p.y / TILE)) == T_WATER && b->kind == 0) { b->on = false; break; }
                sparks(b->p, 3); if (b->kind == 1) explode(b->p, 90, b->dmg, b->owner); if (b->kind == 2) { addFire(b->p, 55, 6); igniteBuildingAt(b->p); explode(b->p, 50, 25, b->owner); } b->on = false; break;
            }
            if (b->life <= 0) { if (b->kind == 1) explode(b->p, 90, b->dmg, b->owner); if (b->kind == 2) { addFire(b->p, 55, 6); igniteBuildingAt(b->p); explode(b->p, 50, 25, b->owner); } b->on = false; break; }
            bool hit = false;
            if (b->kind == 2) continue;
            if (b->owner <= 2) {
                for (int k = 0; k < MAXPED && !hit; k++) { Ped *q = &peds[k]; if (!q->on || q->dead || vdist(q->p, b->p) > 10) continue; if (b->owner == 0 && q->ally) continue; if (b->owner == 1 && !q->ally) continue; if (b->owner == 2 && (q->ally || q->kind == P_CIV)) continue; hitPed(k, b->dmg, vnorm(b->v), b->owner == 0); hit = true; }
                for (int k = 0; k < MAXCAR && !hit; k++) { Car *c = &cars[k]; if (!c->on || c->wreck || (b->owner == 0 && k == pl.car) || (b->owner == 1 && k != pl.car) || b->owner == 2) continue; if (vdist(c->p, b->p) > c->len * 0.45f) continue; sparks(b->p, 3); carDamageAt(k, b->dmg * 0.6f, b->owner == 0, b->p); if (b->owner == 0 && c->driver == 2 && c->mode == 0) { c->mode = 2; c->t = 0; } hit = true; }
                if (b->owner == 1 && !hit && pl.hp > 0 && pl.car < 0 && vdist(pl.p, b->p) < 9) { hurtPlayer(b->dmg); blood(pl.p, 3); hit = true; }
                if (b->owner == 0 && !hit && heli.on && vdist(b->p, heli.p) < 22) { heli.hp -= b->dmg; sparks(b->p, 3); hit = true; if (heli.hp <= 0 && b->kind != 1) heliDown(); }
            }
            if (hit) { if (b->kind == 1) explode(b->p, 90, b->dmg, b->owner); b->on = false; }
        }
    }
}

