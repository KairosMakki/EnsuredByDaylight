/* =====================================================================
   world.c -- procedural city generation and tile/collision queries
   =====================================================================
   Owns the tile grids (outdoor `tile[MH][MW]` and the single interior grid
   `itile[IH][IW]` used while inside a heist building) and the building
   list `bl[]`.

   Key pieces:
     * genWorld(seed)   builds the whole city from a 32-bit seed: carves
                        roads, recursively subdivides blocks into lots
                        (lot()), places buildings (mkBuilding()), and marks
                        water/parks/bridges. Deterministic -- the same seed
                        always produces the same map, matching the RNG in
                        math_util.c.
     * tileAt/solidT/solidPx/isRoad   tile classification and collision
                        queries used by every moving entity (player, cars,
                        peds, bullets).
     * pushOut()        circle-vs-tile-grid resolution; keeps any circular
                        entity out of solid tiles.
     * losClear()       simple line-of-sight raymarch against solid tiles,
                        used by AI (peds/cops) and some combat checks.
     * doorOf()         picks the road-facing door tile of a building; used
                        for heist entry points, shop fronts, etc.
     * nearRoad/laneSpot/pickB   placement helpers for spawning cars in a
                        valid lane near a point.

   Depends on: header.h (TILE/MW/MH/tile-kind enum), math_util.c (rnd/rf/ri,
   noise2). Used by: entities.c (Building instances live in `bl[]`, defined
   here), render.c (drawBuilding/drawWorld read tile[]/bl[] directly), and
   nearly every AI/physics routine for collision. */
typedef struct { int x, y, w, h, kind, special; Color col; bool burning, burnt; float fireT; char name[56]; bool owned, insured, claimPaid; int policyPayout; float incomeRate; } Building;
static uint8_t tile[MH][MW];
static int8_t rv[MH][MW], rh[MH][MW];
static uint16_t bidx[MH][MW];
static bool inInt = false;
static uint8_t itile[IH][IW];
static Building bl[MAXB];
static int nb;
static uint32_t worldSeed;
static uint32_t titleSeed = WORLD_SEED;
static int hqB = 0;
static Texture2D miniTex;

static const char *FN[20] = { "Mara","Jonah","Lena","Cass","Rafi","Odette","Tobias","Imani","Gus","Priya","Dmitri","Wren","Hollis","Nico","Salma","Bram","Yuki","Teo","Ines","Cormac" };
static const char *LN[20] = { "Voss","Calloway","Mercer","Okafor","Brandt","Lindqvist","Marlowe","Quill","Castellan","Ashby","Navarro","Pike","Sorensen","Thorne","Abara","Delacroix","Hargrove","Ito","Kowalski","Vance" };

static int tileAt(int x, int y) { if (inInt) { if (x < 0 || y < 0 || x >= IW || y >= IH) return T_BUILD; return itile[y][x]; } if (x < 0 || y < 0 || x >= MW || y >= MH) return T_BUILD; return tile[y][x]; }
static bool solidT(int t) { return t == T_BUILD || t == T_WATER; }
static bool solidPx(float x, float y) { return solidT(tileAt((int)floorf(x / TILE), (int)floorf(y / TILE))); }
static bool isRoad(int t) { return t == T_ROAD || t == T_BRIDGE; }

static bool pushOut(Vector2 *p, float r) {
    bool hit = false;
    int x0 = (int)floorf((p->x - r) / TILE), x1 = (int)floorf((p->x + r) / TILE);
    int y0 = (int)floorf((p->y - r) / TILE), y1 = (int)floorf((p->y + r) / TILE);
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        if (!solidT(tileAt(x, y))) continue;
        float cx = clampf(p->x, (float)(x * TILE), (float)((x + 1) * TILE)), cy = clampf(p->y, (float)(y * TILE), (float)((y + 1) * TILE));
        float dx = p->x - cx, dy = p->y - cy, d2 = dx * dx + dy * dy;
        if (d2 < r * r) {
            if (d2 > 0.0001f) { float d = sqrtf(d2); p->x += dx / d * (r - d); p->y += dy / d * (r - d); }
            else { Vector2 n = vnorm(V(p->x - (x + .5f) * TILE, p->y - (y + .5f) * TILE)); if (vlen(n) < .1f) n = V(0, -1); p->x += n.x * (r + 16); p->y += n.y * (r + 16); }
            hit = true;
        }
    }
    return hit;
}
static bool losClear(Vector2 a, Vector2 b) {
    float d = vdist(a, b); int n = (int)(d / 14) + 1;
    for (int i = 1; i < n; i++) { Vector2 p = vadd(a, vmul(vsub(b, a), (float)i / n)); if (solidPx(p.x, p.y) && tileAt((int)(p.x / TILE), (int)(p.y / TILE)) != T_WATER) return false; }
    return true;
}

static void bname(int dk, char *o) {
    const char *l = LN[ri(0, 19)];
    if (dk == D_DOWN) { switch (ri(0, 4)) { case 0: snprintf(o, 56, "%s Tower", l); break; case 1: snprintf(o, 56, "%s Trust Bank", l); break; case 2: snprintf(o, 56, "Meridian Plaza"); break; case 3: snprintf(o, 56, "Grand %s Hotel", l); break; default: snprintf(o, 56, "%s & Sons, Attorneys", l); } }
    else if (dk == D_RES) { switch (ri(0, 3)) { case 0: snprintf(o, 56, "%s Apartments", l); break; case 1: snprintf(o, 56, "Elm Court"); break; case 2: snprintf(o, 56, "Willow Flats"); break; default: snprintf(o, 56, "%s Row Houses", l); } }
    else { switch (ri(0, 3)) { case 0: snprintf(o, 56, "%s Warehouse", l); break; case 1: snprintf(o, 56, "%s Cold Storage", l); break; case 2: snprintf(o, 56, "Dockside Foundry"); break; default: snprintf(o, 56, "%s Freight Co.", l); } }
}
static void mkBuilding(int x, int y, int w, int h, int dk) {
    if (nb >= MAXB) return;
    int m = (w >= 6 && h >= 6) ? ri(0, 1) : 0; x += m; y += m; w -= 2 * m; h -= 2 * m;
    Building *b = &bl[nb]; memset(b, 0, sizeof *b); b->x = x; b->y = y; b->w = w; b->h = h; b->kind = dk;
    if (dk == D_DOWN) { int g = ri(70, 130); b->col = (Color){ (unsigned char)g, (unsigned char)(g + ri(5, 25)), (unsigned char)(g + ri(20, 50)), 255 }; }
    else if (dk == D_RES) { Color pal[6] = { {176,96,78,255},{196,164,120,255},{150,110,90,255},{120,130,150,255},{200,190,170,255},{160,80,70,255} }; b->col = pal[ri(0, 5)]; }
    else { int g = ri(95, 140); b->col = (Color){ (unsigned char)(g + 10), (unsigned char)g, (unsigned char)(g - 15), 255 }; }
    for (int yy = y; yy < y + h; yy++) for (int xx = x; xx < x + w; xx++) { tile[yy][xx] = T_BUILD; bidx[yy][xx] = (uint16_t)(nb + 1); }
    bname(dk, b->name); nb++;
}
static void lot(int x, int y, int w, int h, int dk, int depth) {
    if (w < 4 || h < 4 || nb >= MAXB) return;
    int big = (dk == D_DOWN) ? 9 : 8; bool sp = false;
    if (depth < 4) { if (w >= big * 2 || h >= big * 2) sp = true; else if ((w >= big || h >= big) && rnd() % 3 == 0) sp = true; }
    if (sp) {
        bool hz = (w >= h);
        if (hz && w < 8) hz = false; if (!hz && h < 8) hz = true;
        if (hz && w >= 8) { int s = ri(4, w - 4); lot(x, y, s, h, dk, depth + 1); lot(x + s, y, w - s, h, dk, depth + 1); return; }
        if (!hz && h >= 8) { int s = ri(4, h - 4); lot(x, y, w, s, dk, depth + 1); lot(x, y + s, w, h - s, dk, depth + 1); return; }
    }
    mkBuilding(x, y, w, h, dk);
}

static Vector2 doorOf(const Building *b) {
    float best = 1e9f; int bx = b->x + b->w / 2, by = b->y + b->h;
    for (int y = b->y - 3; y <= b->y + b->h + 2; y++) for (int x = b->x - 3; x <= b->x + b->w + 2; x++) {
        int t = tileAt(x, y); if (solidT(t) || isRoad(t)) continue;
        int dx = x < b->x ? b->x - x : (x >= b->x + b->w ? x - (b->x + b->w - 1) : 0);
        int dy = y < b->y ? b->y - y : (y >= b->y + b->h ? y - (b->y + b->h - 1) : 0);
        float sc = (float)(dx + dy) * 10 + fabsf(x - (b->x + b->w * .5f)) + (y < b->y + b->h ? 30 : 0) + (t == T_SIDE ? 0 : 25);
        if (sc < best) { best = sc; bx = x; by = y; }
    }
    return V((bx + .5f) * TILE, (by + .5f) * TILE);
}

static void genWorld(uint32_t seed) {
    worldSeed = seed;
    rs = 0x9E3779B97F4A7C15ULL ^ ((uint64_t)seed * 0xD1B54A32D192ED03ULL); if (!rs) rs = 1; for (int i = 0; i < 8; i++) rnd();
    memset(tile, 0, sizeof tile); memset(rv, -1, sizeof rv); memset(rh, -1, sizeof rh); memset(bidx, 0, sizeof bidx); nb = 0;
    float rx = MW * rf(0.58f, 0.72f), ph = rf(0, 6.28f), amp = rf(4, 9);
    for (int y = 0; y < MH; y++) { float cx = rx + sinf(y * 0.07f + ph) * amp; for (int x = 0; x < MW; x++) if (fabsf(x - cx) < 2.8f) tile[y][x] = T_WATER; }
    int vx[40], hy[40], nvx = 0, nhy = 0;
    for (int x = ri(5, 8); x < MW - 8 && nvx < 36; x += ri(13, 19)) vx[nvx++] = x;
    for (int y = ri(5, 8); y < MH - 8 && nhy < 36; y += ri(13, 19)) hy[nhy++] = y;
    for (int i = 0; i < nvx; i++) for (int y = 0; y < MH; y++) for (int d = 0; d < 3; d++) { int x = vx[i] + d; tile[y][x] = (tile[y][x] == T_WATER || tile[y][x] == T_BRIDGE) ? T_BRIDGE : T_ROAD; rv[y][x] = (int8_t)d; }
    for (int j = 0; j < nhy; j++) for (int x = 0; x < MW; x++) for (int d = 0; d < 3; d++) { int y = hy[j] + d; tile[y][x] = (tile[y][x] == T_WATER || tile[y][x] == T_BRIDGE) ? T_BRIDGE : T_ROAD; rh[y][x] = (int8_t)d; }
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) if (tile[y][x] == T_GRASS) {
        if (isRoad(tileAt(x + 1, y)) || isRoad(tileAt(x - 1, y)) || isRoad(tileAt(x, y + 1)) || isRoad(tileAt(x, y - 1))) tile[y][x] = T_SIDE;
    }
    for (int i = -1; i < nvx; i++) for (int j = -1; j < nhy; j++) {
        int bx0 = (i < 0) ? 1 : vx[i] + 4, bx1 = (i + 1 < nvx) ? vx[i + 1] - 2 : MW - 2;
        int by0 = (j < 0) ? 1 : hy[j] + 4, by1 = (j + 1 < nhy) ? hy[j + 1] - 2 : MH - 2;
        int w = bx1 - bx0 + 1, h = by1 - by0 + 1; if (w < 4 || h < 4) continue;
        bool wet = false;
        for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) if (tile[y][x] == T_WATER) wet = true;
        float cx = bx0 + w * .5f - MW * .5f, cy = by0 + h * .5f - MH * .5f, d = sqrtf(cx * cx + cy * cy);
        int dk = d < 44 ? D_DOWN : (noise2(bx0 / 18.f, by0 / 18.f, worldSeed) > 0.58f ? D_IND : D_RES);
        if (wet || rnd() % 100 < 8) { for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) if (tile[y][x] != T_WATER) tile[y][x] = T_PARK; continue; }
        if (dk != D_RES) for (int y = by0; y <= by1; y++) for (int x = bx0; x <= bx1; x++) tile[y][x] = T_SIDE;
        lot(bx0, by0, w, h, dk, 0);
    }
    /* special buildings */
    int bestA = 0; for (int i = 0; i < nb; i++) if (bl[i].kind == D_DOWN && bl[i].w * bl[i].h > bestA && abs(bl[i].x - MW / 2) < 40) { bestA = bl[i].w * bl[i].h; hqB = i; }
    bl[hqB].special = 2; snprintf(bl[hqB].name, 56, "Daylight Assurance & Indemnity"); bl[hqB].col = (Color){ 60, 70, 95, 255 };
    const char *sn[3] = { "Lead Balloon Arms", "Hot Brass Pawn & Guns", "Dry Powder Surplus" };
    for (int s = 0, tries = 0; s < 3 && tries < 800; tries++) { int i = ri(0, nb - 1); if (bl[i].special == 0 && bl[i].kind != D_IND && bl[i].w >= 4) { bl[i].special = 1; snprintf(bl[i].name, 56, "%s", sn[s]); s++; } }
    for (int tries = 0; tries < 800; tries++) { int i = ri(0, nb - 1); if (bl[i].special == 0 && bl[i].kind == D_RES) { bl[i].special = 4; snprintf(bl[i].name, 56, "Your Safehouse"); break; } }
    /* minimap */
    Image im = GenImageColor(MW, MH, BLACK);
    for (int y = 0; y < MH; y++) for (int x = 0; x < MW; x++) {
        Color c;
        switch (tile[y][x]) { case T_ROAD: case T_BRIDGE: c = (Color){ 90, 90, 96, 255 }; break; case T_SIDE: c = (Color){ 130, 130, 125, 255 }; break; case T_BUILD: c = shade(bl[bidx[y][x] - 1].col, -30); break; case T_WATER: c = (Color){ 40, 90, 150, 255 }; break; case T_PARK: c = (Color){ 50, 120, 60, 255 }; break; default: c = (Color){ 80, 130, 70, 255 }; }
        ImageDrawPixel(&im, x, y, c);
    }
    if (miniTex.id) UnloadTexture(miniTex);
    miniTex = LoadTextureFromImage(im); UnloadImage(im); SetTextureFilter(miniTex, TEXTURE_FILTER_POINT);
}
static int pickB(int kind, int minw) {
    for (int t = 0; t < 600; t++) { int i = ri(0, nb - 1); if (bl[i].kind == kind && bl[i].special == 0 && bl[i].w >= minw && bl[i].h >= minw) { bl[i].special = 3; return i; } }
    for (int i = 0; i < nb; i++) if (bl[i].kind == kind && bl[i].special == 0) { bl[i].special = 3; return i; }
    return 0;
}
static bool laneSpot(int tx, int ty, int pick, Vector2 *o, int *d) {
    int t = tileAt(tx, ty); if (!isRoad(t)) return false;
    bool v = rv[ty][tx] >= 0, h = rh[ty][tx] >= 0; if (v == h) return false;
    if (v) { int left = tx - rv[ty][tx]; *d = (pick & 1) ? 3 : 1; int lane = (*d == 1) ? 0 : 2; *o = V((left + lane + .5f) * TILE, (ty + .5f) * TILE); }
    else { int top = ty - rh[ty][tx]; *d = (pick & 1) ? 2 : 0; int lane = (*d == 0) ? 2 : 0; *o = V((tx + .5f) * TILE, (top + lane + .5f) * TILE); }
    return true;
}
static bool nearRoad(Vector2 near, Vector2 *o, int *d) {
    int cx = (int)(near.x / TILE), cy = (int)(near.y / TILE);
    for (int r = 0; r < 20; r++) for (int y = cy - r; y <= cy + r; y++) for (int x = cx - r; x <= cx + r; x++) {
        if (abs(x - cx) != r && abs(y - cy) != r) continue;
        if (laneSpot(x, y, (int)rnd(), o, d)) return true;
    }
    return false;
}

