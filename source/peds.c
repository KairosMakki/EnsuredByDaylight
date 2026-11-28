/* =====================================================================
   peds.c -- pedestrian / NPC AI
   =====================================================================
   updPed() is the single per-ped state machine covering every ped kind
   (P_CIV, P_COP, P_GANG, P_HIT, P_INV -- see header.h): idle wandering,
   fleeing, chasing/attacking the player, mission-scripted behaviour, and
   death/ragdoll timing. Civilians, cops, gang members, hitmen and heist
   allies/enemies (see heist_render.c's updAlly) all funnel through this
   one function, branching on `kind`/`mission`/`hostile`/`wake`.

   Depends on: entities.c (Ped struct/peds[]), world.c (pedFreeAt/
   collision), combat.c (hitPed/killPed on resolution). */
static bool pedFreeAt(Vector2 p) { return !solidPx(p.x, p.y); }
static void updAlly(int i, float dt);
static Vector2 foeTarget(const Ped *q);
static Vector2 escDest;
static void updPed(int i, float dt) {
    Ped *q = &peds[i];
    if (q->dead) { q->deadT += dt; if (q->deadT > 25 && vdist(q->p, pl.p) > 300 && !q->mission) q->on = false; return; }
    q->cd -= dt; q->t -= dt; q->v = vmul(q->v, 1 - clampf(6 * dt, 0, 1));
    float dp = vdist(q->p, pl.p);
    if (q->ally) { updAlly(i, dt); return; }
    if (q->escort) {
        Vector2 d = vnorm(vsub(escDest, q->p)); float sp2 = q->flee > 0 ? 150 : 95; if (q->flee > 0) q->flee -= dt;
        q->ang = vlen(d) > .01f ? atan2f(d.y, d.x) : q->ang;
        q->v = vadd(q->v, vmul(d, sp2 * dt * 8)); float l2 = vlen(q->v); if (l2 > sp2) q->v = vmul(q->v, sp2 / l2);
        q->p = vadd(q->p, vmul(q->v, dt)); pushOut(&q->p, 6.5f); return;
    }
    bool combat = q->hostile || (q->kind == P_COP && stars() > 0);
    if (q->mission && !q->wake && (q->kind == P_GANG || q->kind == P_HIT)) { float wd = q->wakeDist > 0 ? q->wakeDist : 340; if (dp < wd || q->hp < 60) q->wake = true; else { q->ang += 0; return; } }
    if ((q->kind == P_GANG || q->kind == P_HIT) && q->wake) combat = true;
    if (pl.hp <= 0) combat = false;
    Vector2 mv = V(0, 0); float sp = 0;
    if (combat) {
        int w = q->kind == P_COP ? (stars() < 3 ? 1 : stars() < 4 ? 2 : 4) : q->wep; if (w < 1) w = 1;
        Vector2 tg = foeTarget(q); float dg = vdist(q->p, tg); float range = W[w].range * 0.45f; Vector2 d = vnorm(vsub(tg, q->p));
        q->ang = atan2f(d.y, d.x);
        bool los = losClear(q->p, tg);
        if (dg > range || !los) { mv = d; sp = 105; } else if (dg < 90) { mv = vmul(d, -1); sp = 70; } else { mv = V(-d.y, d.x); if ((i & 1)) mv = vmul(mv, -1); sp = 35; }
        if (los && dg < W[w].range * 0.8f && q->cd <= 0) { q->cd = 1.0f / (W[w].rate * 0.45f) + rf(0, 0.35f); fireBullet(q->p, q->ang, w, 1, 0.45f, 0.75f, 1.f); }
    } else if (q->flee > 0) {
        q->flee -= dt; Vector2 d = vnorm(vsub(q->p, pl.p)); if (vlen(d) < .01f) d = vang(rf(0, 6.28f)); mv = d; sp = 165; q->ang = atan2f(d.y, d.x);
        if (q->hostile) { q->flee = 0; }
    } else {
        sp = 42; Vector2 dv = DV[q->dir]; q->ang = q->dir * PI_F / 2; mv = dv;
        Vector2 ah = vadd(q->p, vmul(dv, 14)); int tt = tileAt((int)floorf(ah.x / TILE), (int)floorf(ah.y / TILE)); int cur = tileAt((int)floorf(q->p.x / TILE), (int)floorf(q->p.y / TILE));
        bool blocked = solidT(tt) || (isRoad(tt) && !isRoad(cur) && q->t < 0 && rnd() % 4 != 0);
        if (blocked || (q->t < 0 && !isRoad(cur))) {
            for (int tries = 0; tries < 4; tries++) { int nd = (int)(rnd() % 4); Vector2 a2 = vadd(q->p, vmul(DV[nd], 14)); int t2 = tileAt((int)floorf(a2.x / TILE), (int)floorf(a2.y / TILE)); if (!solidT(t2) && !(isRoad(t2) && !isRoad(cur) && rnd() % 3 != 0)) { q->dir = nd; break; } }
            q->t = rf(2, 7);
        }
        if (q->kind == P_COP && !combat) sp = 30;
    }
    if (sp > 0) { q->v = vadd(q->v, vmul(mv, sp * dt * 8)); float l = vlen(q->v); float mxs = sp; if (l > mxs) q->v = vmul(q->v, mxs / l); }
    q->p = vadd(q->p, vmul(q->v, dt)); pushOut(&q->p, 6.5f);
}

