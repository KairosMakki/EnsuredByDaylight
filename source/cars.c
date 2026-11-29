/* =====================================================================
   cars.c -- vehicle physics, AI driving, and the taxi system
   =====================================================================
     * carPhys()              throttle/steering/handbrake integration for
                               any car (player-driven or AI).
     * aiLane()/aiChase()     lane-following traffic AI and direct pursuit
                               AI (used by cops/gang cars chasing a target).
     * carCollisions()        car-vs-car and car-vs-world resolution.
     * copNear()               helper for cop-car AI/heat logic.
     * Taxi system            callTaxi/cancelTaxi/taxiPlan/taxiDrive/
                               taxiMove/taxiSteer/taxiBlocked: an A*-free
                               waypoint taxi that drives the player to a
                               map-picked destination (see taxiPlan's road-
                               tile pathing) and charges a fare.
     * updCars()               per-frame update for every car slot: picks
                               the right AI branch per car kind, steps
                               physics, and retires wrecks.

   Depends on: entities.c (Car struct/cars[]), world.c (tile queries,
   nearRoad/pushOut), combat.c (carDamage/wreckCar are called from here on
   collision). */
static void carPhys(Car *c, float thr, float str, bool hb, float dt) {
    Vector2 f = vang(c->ang), s = V(-f.y, f.x);
    float vf = vdot(c->v, f), vs = vdot(c->v, s);
    if (thr > 0) vf += thr * c->accel * dt; else if (thr < 0) vf += thr * c->accel * (vf > 10 ? 1.8f : 0.6f) * dt;
    vf -= vf * 0.45f * dt; if (fabsf(thr) < .01f) vf -= vf * 0.9f * dt;
    { float mxs = c->flat ? c->maxSpd * 0.55f : c->maxSpd; vf = clampf(vf, -mxs * 0.4f, mxs); }
    vs -= vs * clampf((hb ? 1.2f : 8.0f) * dt, 0, 1); if (hb) vf -= vf * 2.0f * dt;
    c->ang += str * clampf(fabsf(vf) / 90.f, 0, 1) * 2.6f * c->handling * (vf < 0 ? -1.f : 1.f) * dt;
    f = vang(c->ang); s = V(-f.y, f.x);
    c->v = vadd(vmul(f, vf), vmul(s, vs)); c->speed = vf;
    c->p = vadd(c->p, vmul(c->v, dt));
}
static bool obstructed(Car *c) {
    Vector2 f = vang(c->ang), s = V(-f.y, f.x);
    for (int i = 0; i < MAXCAR; i++) { Car *o = &cars[i]; if (!o->on || o == c) continue; Vector2 r = vsub(o->p, c->p); float fd = vdot(r, f), sd = fabsf(vdot(r, s)); if (fd > 0 && fd < c->len * .5f + o->len * .5f + 34 && sd < 21) return true; }
    for (int i = 0; i < MAXPED; i++) { Ped *q = &peds[i]; if (!q->on || q->dead) continue; Vector2 r = vsub(q->p, c->p); float fd = vdot(r, f), sd = fabsf(vdot(r, s)); if (fd > 0 && fd < c->len * .5f + 34 && sd < 16) return true; }
    if (pl.car < 0 && pl.hp > 0) { Vector2 r = vsub(pl.p, c->p); float fd = vdot(r, f), sd = fabsf(vdot(r, s)); if (fd > 0 && fd < c->len * .5f + 34 && sd < 16) return true; }
    return false;
}
static void aiLane(Car *c, float dt, bool cop) {
    float want = cop ? 290 : (c->model == 1 ? 180 : (c->model >= 8 && c->model <= 9 ? 110 : 140));
    int tx = (int)floorf(c->p.x / TILE), ty = (int)floorf(c->p.y / TILE);
    Vector2 dv = DV[c->dir]; bool hz = (c->dir & 1) == 0;
    if (!isRoad(tileAt(tx, ty))) { c->mode = 1; c->v = vmul(dv, c->speed); return; }
    if (hz && rh[ty][tx] >= 0) { int top = ty - rh[ty][tx], lane = (c->dir == 0) ? 2 : 0; c->p.y += ((top + lane + .5f) * TILE - c->p.y) * clampf(5 * dt, 0, 1); }
    else if (!hz && rv[ty][tx] >= 0) { int left = tx - rv[ty][tx], lane = (c->dir == 1) ? 0 : 2; c->p.x += ((left + lane + .5f) * TILE - c->p.x) * clampf(5 * dt, 0, 1); }
    if (rv[ty][tx] >= 0 && rh[ty][tx] >= 0) {
        int ix = tx - rv[ty][tx], iy = ty - rh[ty][tx], id = iy * MW + ix + 1;
        if (c->inter != id) {
            c->inter = id; c->nd = c->dir; float wsum = 0, ws[4]; int ok[4];
            for (int d = 0; d < 4; d++) {
                ws[d] = 0; ok[d] = 0; if (d == ((c->dir + 2) & 3)) continue;
                int ex = ix + 1 + (int)DV[d].x * 2, ey = iy + 1 + (int)DV[d].y * 2; if (!isRoad(tileAt(ex, ey))) continue;
                ok[d] = 1; if (cop) { float dd = vdist(V((ex + .5f) * TILE, (ey + .5f) * TILE), pl.p); ws[d] = 1000.f / (dd + 20); ws[d] *= ws[d]; } else ws[d] = (d == c->dir) ? 6.f : 2.f;
                wsum += ws[d];
            }
            if (wsum > 0) { float r = rf(0, wsum); for (int d = 0; d < 4; d++) { if (!ok[d]) continue; r -= ws[d]; if (r <= 0) { c->nd = d; break; } } }
        }
        if (c->nd != c->dir && c->nd != ((c->dir + 2) & 3)) {
            bool go = false;
            if (hz) { float lx = (ix + (c->nd == 1 ? 0 : 2) + .5f) * TILE; go = (c->dir == 0) ? c->p.x >= lx : c->p.x <= lx; }
            else { float ly = (iy + (c->nd == 0 ? 2 : 0) + .5f) * TILE; go = (c->dir == 1) ? c->p.y >= ly : c->p.y <= ly; }
            if (go) { c->dir = c->nd; dv = DV[c->dir]; }
        }
    } else c->inter = 0;
    Vector2 ah = vadd(c->p, vmul(dv, TILE * 0.8f));
    if (!isRoad(tileAt((int)floorf(ah.x / TILE), (int)floorf(ah.y / TILE)))) { c->dir = (c->dir + 2) & 3; c->speed *= 0.5f; dv = DV[c->dir]; }
    float target = obstructed(c) ? 0 : want;
    c->speed += clampf(target - c->speed, -520 * dt, 150 * dt);
    c->p = vadd(c->p, vmul(dv, c->speed * dt)); c->v = vmul(dv, c->speed);
    c->ang += angDiff(c->ang, c->dir * PI_F / 2) * clampf(8 * dt, 0, 1);
}
static void aiChase(Car *c, Vector2 target, float dt) {
    Vector2 f = vang(c->ang);
    float da = angDiff(c->ang, atan2f(target.y - c->p.y, target.x - c->p.x)), steer = clampf(da * 2, -1, 1);
    Vector2 L = vadd(c->p, vmul(vang(c->ang - 0.6f), 64)), R = vadd(c->p, vmul(vang(c->ang + 0.6f), 64)), S = vadd(c->p, vmul(f, 72));
    bool sl = solidPx(L.x, L.y), sr = solidPx(R.x, R.y), ss = solidPx(S.x, S.y);
    if (sl && !sr) steer = 1; else if (sr && !sl) steer = -1; else if (ss || (sl && sr)) steer = da > 0 ? 1.f : -1.f;
    float thr = 1;
    if (c->stuck > 1) { thr = -1; steer = -steer; if (c->stuck > 2.4f) c->stuck = 0; }
    if (vdist(c->p, target) < 70) thr = 0;
    carPhys(c, thr, steer, false, dt);
    if (fabsf(c->speed) < 25 && thr != 0) c->stuck += dt; else c->stuck = fmaxf(0, c->stuck - dt);
}
static void carPost(int i, float dt) {
    Car *c = &cars[i]; Vector2 f = vang(c->ang), push = V(0, 0), hitPt = c->p; bool hit = false;
    for (int k = -1; k <= 1; k += 2) { Vector2 q = vadd(c->p, vmul(f, k * c->len * 0.25f)), q0 = q; if (pushOut(&q, c->wid * 0.52f)) { push = vadd(push, vsub(q, q0)); hitPt = q0; hit = true; } }
    if (hit) {
        c->p = vadd(c->p, push); Vector2 n = vnorm(push); float vn = vdot(c->v, n);
        if (vn < 0) { if (-vn > 100) { carDamageAt(i, -vn * 0.1f, c->driver == 1, hitPt); sparks(c->p, 5); if (c->driver == 1) shake = fmaxf(shake, 5); } c->v = vsub(c->v, vmul(n, vn * 1.4f)); }
    }
    (void)dt;
}
static void carCollisions(void) {
    for (int i = 0; i < MAXCAR; i++) { Car *a = &cars[i]; if (!a->on) continue;
        for (int j = i + 1; j < MAXCAR; j++) { Car *b = &cars[j]; if (!b->on) continue;
            Vector2 d = vsub(b->p, a->p); float dist = vlen(d), lim = (a->len + b->len) * 0.3f; if (dist >= lim || dist < .01f) continue;
            Vector2 n = vmul(d, 1 / dist); float ov = lim - dist; a->p = vsub(a->p, vmul(n, ov * .5f)); b->p = vadd(b->p, vmul(n, ov * .5f));
            float closing = vdot(vsub(a->v, b->v), n);
            if (closing > 30) { if (closing > 90) { Vector2 cp = vadd(a->p, vmul(n, lim / 2)); sfxAt(SFX_CRASH, a->p, clampf(closing / 220.f, 0.2f, 1.f)); sparks(cp, 4); carDamageAt(i, closing * 0.07f, a->driver == 1, cp); carDamageAt(j, closing * 0.07f, a->driver == 1, cp); if (a->driver == 1 || b->driver == 1) shake = fmaxf(shake, 6); }
                a->v = vsub(a->v, vmul(n, closing * .6f)); b->v = vadd(b->v, vmul(n, closing * .6f));
                if (a->mode == 0) { a->mode = 2; a->t = 0; } if (b->mode == 0) { b->mode = 2; b->t = 0; } }
        } }
}
static bool copNear(float r) {
    for (int i = 0; i < MAXPED; i++) if (peds[i].on && !peds[i].dead && peds[i].kind == P_COP && vdist(peds[i].p, pl.p) < r) return true;
    for (int i = 0; i < MAXCAR; i++) if (cars[i].on && !cars[i].wreck && cars[i].kind == 1 && vdist(cars[i].p, pl.p) < r) return true;
    return false;
}
/* ---- phone, taxis and waypoints.
   Phone (P): call a taxi, cancel it. Map (M): left-click to drop a waypoint.
   A taxi comes to you; press F to get in. If a waypoint is set, it drives you there and
   charges a fare on arrival. The car's ap field: 0 idle, 1 coming to the player, 2 driving the player. */
static Vector2 wp; static bool wpSet = false; static int taxiI = -1;
static Vector2 mapToWorld(Vector2 m) {
    int W_ = GetScreenWidth(), H_ = GetScreenHeight(); float sz = (float)(H_ - 80 < W_ - 80 ? H_ - 80 : W_ - 80), ox = (W_ - sz) / 2, oy = 40;
    return V((m.x - ox) / sz * MW * TILE, (m.y - oy) / sz * MH * TILE);
}
static bool taxiLive(void) { return taxiI >= 0 && taxiI < MAXCAR && cars[taxiI].on && cars[taxiI].kind == 3 && !cars[taxiI].wreck; }
/* ---- taxi road routing: BFS over road tiles, then follow the tile centres.
   Taxis never steer straight through blocks, so they don't drive into buildings. */
static int tpath[MW * MH], tpathN = 0, tpathI = 0;
static Vector2 tgtLast; static int tgtMode = -1;
static Vector2 tileCtr(int ci) { return V((ci % MW + .5f) * TILE, (ci / MW + .5f) * TILE); }
static bool nearRoadTile(Vector2 p, int *ox, int *oy) {
    int cx = (int)floorf(p.x / TILE), cy = (int)floorf(p.y / TILE);
    for (int r = 0; r <= 8; r++) for (int y = cy - r; y <= cy + r; y++) for (int x = cx - r; x <= cx + r; x++) {
        if (abs(x - cx) != r && abs(y - cy) != r) continue;
        if (x < 0 || y < 0 || x >= MW || y >= MH) continue;
        if (isRoad(tile[y][x])) { *ox = x; *oy = y; return true; }
    }
    return false;
}
static void taxiPlan(Vector2 from, Vector2 to) {
    static uint32_t vis[MH * MW], stamp = 0; static int par[MH * MW], q[MH * MW];
    int sx, sy, gx, gy; tpathN = 0; tpathI = 0;
    if (!nearRoadTile(from, &sx, &sy) || !nearRoadTile(to, &gx, &gy)) return;
    stamp++;
    int s = sy * MW + sx, g = gy * MW + gx, h = 0, t = 0; bool found = (s == g);
    q[t++] = s; vis[s] = stamp; par[s] = -1;
    while (h < t && !found) {
        int c = q[h++], cx = c % MW, cy = c / MW;
        for (int d = 0; d < 4 && !found; d++) {
            int nx = cx + (int)DV[d].x, ny = cy + (int)DV[d].y, n;
            if (nx < 0 || ny < 0 || nx >= MW || ny >= MH) continue;
            n = ny * MW + nx;
            if (vis[n] == stamp || !isRoad(tile[ny][nx])) continue;
            vis[n] = stamp; par[n] = c; q[t++] = n; if (n == g) found = true;
        }
    }
    if (!found) return;
    int len = 0; for (int c = g; c != -1; c = par[c]) len++;
    tpathN = len; int k = len - 1; for (int c = g; c != -1; c = par[c]) tpath[k--] = c;
}
/* taxi safety: the car's footprint must never overlap a building, and it stops for anything in its path */
static bool footSolid(Vector2 p, float ang, float len, float wid) {
    Vector2 f = vang(ang), s = V(-f.y, f.x);
    for (int a = -1; a <= 1; a += 2) for (int b = -1; b <= 1; b += 2) {
        Vector2 q = vadd(p, vadd(vmul(f, a * len * .48f), vmul(s, b * wid * .45f)));
        if (solidPx(q.x, q.y)) return true;
    }
    Vector2 mid[2] = { vadd(p, vmul(f, len * .5f)), vadd(p, vmul(f, -len * .5f)) };
    return solidPx(mid[0].x, mid[0].y) || solidPx(mid[1].x, mid[1].y);
}
static bool taxiBlocked(Car *c) {
    Vector2 f = vang(c->ang), s = V(-f.y, f.x);
    for (int i = 0; i < MAXCAR; i++) { Car *o = &cars[i]; if (!o->on || o == c) continue;
        Vector2 r = vsub(o->p, c->p); float fd = vdot(r, f), sd = fabsf(vdot(r, s));
        if (fd > 0 && fd < c->len * .5f + o->len * .5f + 60 && sd < c->wid * .5f + o->wid * .5f + 6) return true; }
    for (int i = 0; i < MAXPED; i++) { Ped *q = &peds[i]; if (!q->on || q->dead) continue;
        Vector2 r = vsub(q->p, c->p); float fd = vdot(r, f), sd = fabsf(vdot(r, s));
        if (fd > 0 && fd < c->len * .5f + 50 && sd < 20) return true; }
    if (pl.car < 0 && pl.hp > 0) { Vector2 r = vsub(pl.p, c->p); float fd = vdot(r, f), sd = fabsf(vdot(r, s));
        if (fd > 0 && fd < c->len * .5f + 50 && sd < 20) return true; }
    return false;
}
/* move the taxi, then undo the move if it would put the footprint into a building */
static void taxiMove(Car *c, float thr, float str, float dt) {
    Vector2 old = c->p;
    carPhys(c, thr, str, false, dt);
    if (footSolid(c->p, c->ang, c->len, c->wid)) { c->p = old; c->v = vmul(c->v, .2f); c->speed *= .2f; }
}
/* steer and throttle toward a point on the road; reverses out of jams.
   Taxis take corners slowly so they can't orbit a waypoint at speed. */
static void taxiSteer(Car *c, Vector2 tg, float dt) {
    float da = angDiff(c->ang, atan2f(tg.y - c->p.y, tg.x - c->p.x));
    float steer = clampf(da * 3.f, -1, 1), thr = fabsf(da) > .5f ? .3f : .75f;
    if (fabsf(c->speed) > 170) thr = 0;
    bool blocked = taxiBlocked(c);
    if (blocked) thr = 0;
    if (fabsf(c->speed) < 12 && (thr > 0 || blocked)) c->stuck += dt; else c->stuck = fmaxf(0, c->stuck - dt);
    if (c->stuck > 1.2f && !blocked) { thr = -1; steer = -steer; if (c->stuck > 2.2f) c->stuck = 0; }
    taxiMove(c, thr, steer, dt);
}
static bool taxiLive(void);
static void taxiDrive(int i, float dt) {
    Car *c = &cars[i]; Vector2 tg = (c->ap == 1) ? pl.p : wp; float d = vdist(c->p, tg);
    if (tgtMode != c->ap || vdist(tgtLast, tg) > 96 || tpathN == 0) { tgtLast = tg; tgtMode = c->ap; taxiPlan(c->p, tg); }
    /* advance past every route tile the taxi has reached or driven past */
    Vector2 fw = vang(c->ang);
    while (tpathI < tpathN) {
        Vector2 n = tileCtr(tpath[tpathI]); float dd = vdist(c->p, n);
        if (dd < 26 || (dd < 64 && vdot(vsub(n, c->p), fw) < 0)) tpathI++; else break;
    }
    bool done = tpathI >= tpathN;
    if (!done) {
        /* pure-pursuit style: aim one tile further along the route so corners are cut smoothly */
        int la = tpathI + 1 < tpathN ? tpathI + 1 : tpathI;
        taxiSteer(c, tileCtr(tpath[la]), dt);
    } else if (c->ap == 1 && d > 50) {
        /* route ended near the player: close the last gap, replanning to the player's road */
        taxiPlan(c->p, pl.p); tpathI = 0; tgtLast = pl.p; tgtMode = c->ap;
        if (tpathN == 0) taxiSteer(c, pl.p, dt);
        else taxiSteer(c, tileCtr(tpath[0]), dt);
    } else taxiMove(c, 0, 0, dt);
    carPost(i, dt); c->mode = 1;
    if (c->ap == 1 && d < 50 && fabsf(c->speed) < 60) {
        c->ap = 0; c->speed = 0; c->mode = 2; c->driver = 0; c->keep = false; pushMsg("Taxi's here. Press F to get in.");
    } else if (c->ap == 2 && done && fabsf(c->speed) < 40) {
        /* route finished and the taxi has stopped: drop the player at the nearest road (the waypoint may be inside a block) */
        int pay = c->fare < pl.money ? c->fare : pl.money; pl.money -= pay; wpSet = false;
        c->ap = 0; c->speed = 0; c->mode = 2; c->driver = 0; c->keep = false; pl.car = -1; pl.p = vadd(c->p, V(0, 30));
        pushMsgf("You've arrived. Fare paid: $%d.", pay);
    }
}
static void startRide(Car *c) { c->ap = 2; tpathN = 0; c->fare = (int)floorf((20.f + fminf(vdist(c->p, wp), 4000.f) / 35.f) * priceMul() + 0.5f); pushMsgf("Taxi: driving to your waypoint. Fare $%d.", c->fare); }
static void callTaxi(void) {
    if (pl.car >= 0) { pushMsg("Get out of the car first."); return; }
    if (taxiLive() && cars[taxiI].driver == 1) { pushMsg("You're already in the taxi."); return; }
    if (taxiLive()) { cars[taxiI].ap = 1; cars[taxiI].keep = true; cars[taxiI].driver = 0; pushMsg("Taxi dispatched. Wait at the curb, then press F."); return; }
    Vector2 rp; int d; if (!nearRoad(pl.p, &rp, &d)) { pushMsg("No road nearby for a taxi."); return; }
    int ci = spawnCar(rp, d, 4, 3); if (ci < 0) { pushMsg("Taxi network busy. Try again."); return; }
    Car *c = &cars[ci]; c->driver = 0; c->mode = 2; c->ap = 1; c->keep = true; c->col = (Color){ 240, 200, 30, 255 }; c->speed = 0; taxiI = ci;
    pushMsg("Taxi dispatched. Wait at the curb, then press F.");
}
static void cancelTaxi(void) {
    if (!taxiLive()) { pushMsg("No taxi to cancel."); return; }
    if (cars[taxiI].driver == 1) { pushMsg("Can't cancel with you in the taxi."); return; }
    cars[taxiI].ap = 0; cars[taxiI].keep = false; pushMsg("Taxi cancelled.");
}
static void updCars(float dt) {
    for (int i = 0; i < MAXCAR; i++) {
        Car *c = &cars[i]; if (!c->on) continue;
        if (c->wreck) { c->wreckT += dt; if (rnd() % 4 == 0) smokeAt(c->p); if (rnd() % 6 == 0) flameAt(vadd(c->p, V(rf(-8, 8), rf(-5, 5)))); c->v = vmul(c->v, 1 - clampf(3 * dt, 0, 1)); c->p = vadd(c->p, vmul(c->v, dt)); carPost(i, dt); if (c->wreckT > 45 && vdist(c->p, pl.p) > 500 && !c->keep) c->on = false; continue; }
        /* smoke/fire kick in at a *fraction* of max health, not a flat hp count, so a 45hp
           bike and a 170hp van hit the same visual damage states at the same relative beating
           (c->hp<35 used to mean "nearly dead" for a bike but "barely scratched" for a van). */
        { float dmgR = 1.f - c->hp / c->maxHp;
          if (dmgR > 0.65f && rnd() % 6 == 0) smokeAt(c->p);
          if (dmgR > 0.85f) { c->hp -= 6 * dt; if (rnd() % 4 == 0) flameAt(c->p); if (c->hp <= 0) { wreckCar(i); continue; } } }
        c->t += dt;
        if (c->block) { /* parked across the road; the officers get out when you get close, or stand down when the heat is gone */
            carPhys(c, 0, 0, true, dt); carPost(i, dt); c->mode = 2;
            if (pl.hp > 0 && stars() == 0) c->block = false;
            else if (pl.hp > 0 && vdist(c->p, pl.p) < 260) { c->block = false; for (int k = 0; k < 2; k++) { int pi = spawnPed(vadd(c->p, V(rf(-26, 26), rf(-26, 26))), P_COP); if (pi >= 0) { peds[pi].hostile = true; peds[pi].wake = true; } } }
            continue;
        }
        if (c->kind == 3 && c->ap) { taxiDrive(i, dt); continue; }
        if (c->driver == 1) {
            float thr = (IsKeyDown(KEY_W) || IsKeyDown(KEY_UP) ? 1.f : 0.f) - (IsKeyDown(KEY_S) || IsKeyDown(KEY_DOWN) ? 1.f : 0.f);
            float str = (IsKeyDown(KEY_D) || IsKeyDown(KEY_RIGHT) ? 1.f : 0.f) - (IsKeyDown(KEY_A) || IsKeyDown(KEY_LEFT) ? 1.f : 0.f);
            if (modal != MO_NONE) { thr = 0; str = 0; }
            carPhys(c, thr, str, IsKeyDown(KEY_SPACE) && modal == MO_NONE, dt); carPost(i, dt); c->mode = 1;
            if (c->flat && fabsf(c->speed) > 40) { if (rnd() % 4 == 0) sparks(vadd(c->p, vmul(vang(c->ang), -c->len * .4f)), 1); if (rnd() % 12 == 0) smokeAt(c->p); }
        } else if (c->kind == 1 && stars() > 0 && c->driver == 2) {
            float d = vdist(c->p, pl.p);
            if (c->mode == 0 && d > 330) aiLane(c, dt, true);
            else {
                c->mode = 1; aiChase(c, pl.p, dt); carPost(i, dt);
                if (pl.car < 0 && d < 150 && fabsf(c->speed) < 140) {
                    c->driver = 0; c->mode = 2; for (int k = 0; k < 2; k++) { int pi = spawnPed(vadd(c->p, V(rf(-20, 20), rf(-20, 20))), P_COP); if (pi >= 0) { peds[pi].hostile = true; peds[pi].wake = true; } }
                }
            }
        } else if (c->kind == 5 && c->driver == 2) {
            /* S_CHASE mission target: always runs away from the player along the road network,
               using the same pursuit steering as a cop car but aimed at a point behind it. */
            Vector2 away = vadd(c->p, vmul(vnorm(vsub(c->p, pl.p)), 700));
            c->mode = 1; aiChase(c, away, dt); carPost(i, dt);
        } else if (c->driver == 2 && c->mode == 0) aiLane(c, dt, c->kind == 1);
        else {
            if (c->mode == 0) c->mode = 2;
            carPhys(c, 0, 0, true, dt); carPost(i, dt);
            if (c->driver == 2 && c->mode == 2 && c->t > 3.5f && fabsf(c->speed) < 20) {
                int tx = (int)(c->p.x / TILE), ty = (int)(c->p.y / TILE);
                if (isRoad(tileAt(tx, ty)) && c->kind != 1) { float a = c->ang / (PI_F / 2); c->dir = ((int)floorf(a + 0.5f) % 4 + 4) % 4; c->mode = 0; c->speed = 0; c->inter = 0; }
            }
        }
        /* car-vs-pedestrian/player impact: runs for every on-screen car, not just ones already
           chasing/crashed/player-driven -- ordinary lane traffic has to be able to run someone
           over too. The speed gate (sp>70/90, "somewhat fast") is what keeps parked/idling/
           slow-crawling cars from ever tripping this, so no extra mode check is needed. */
        { float sp = fabsf(c->speed);
            if (sp > 70) {
                for (int k = 0; k < MAXPED; k++) { Ped *q = &peds[k]; if (!q->on || q->dead || vdist(q->p, c->p) > c->len * .42f) continue; hitPed(k, sp * 0.35f, vnorm(c->v), c->driver == 1); c->v = vmul(c->v, 0.97f); if (c->driver == 1) addHeat(0.2f); }
                if (pl.car < 0 && pl.hp > 0 && c->driver != 1 && sp > 90 && vdist(pl.p, c->p) < c->len * .42f) { hurtPlayer(sp * 0.12f); pl.p = vadd(pl.p, vmul(vnorm(c->v), 10)); }
            }
        }
    }
    carCollisions();
}

