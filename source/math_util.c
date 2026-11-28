/* =====================================================================
   math_util.c -- vector, RNG and noise helpers
   =====================================================================
   Small, dependency-free building blocks used by every other module:

     * Vector2 helpers    V/vadd/vsub/vmul/vlen/vdot/vnorm/vdist/vang
     * Scalar helpers     clampf, lerpf, angDiff (shortest signed angle)
     * Deterministic RNG  rnd()/ri()/rf() -- xorshift64, seeded via `rs`.
                          The world seed (see world.c/genWorld) reseeds
                          this so a given seed always rebuilds the same
                          city, NPCs and story.
     * Value noise        hsh()/noise2() -- a tiny hashed/smoothed noise
                          function used for terrain variation.
     * shade()            darkens/lightens a Color by a flat delta; used
                          throughout rendering for simple lighting.

   Nothing here touches raylib's window/audio/input or any game state, so
   this file has no dependency on the rest of the project. */
static Vector2 V(float x, float y) { Vector2 v = { x, y }; return v; }
static Vector2 vadd(Vector2 a, Vector2 b) { return V(a.x + b.x, a.y + b.y); }
static Vector2 vsub(Vector2 a, Vector2 b) { return V(a.x - b.x, a.y - b.y); }
static Vector2 vmul(Vector2 a, float s) { return V(a.x * s, a.y * s); }
static float vlen(Vector2 a) { return sqrtf(a.x * a.x + a.y * a.y); }
static float vdot(Vector2 a, Vector2 b) { return a.x * b.x + a.y * b.y; }
static Vector2 vnorm(Vector2 a) { float l = vlen(a); return l > 1e-5f ? vmul(a, 1 / l) : V(0, 0); }
static float vdist(Vector2 a, Vector2 b) { return vlen(vsub(a, b)); }
static Vector2 vang(float a) { return V(cosf(a), sinf(a)); }
static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float angDiff(float a, float b) { float d = fmodf(b - a + PI_F, 2 * PI_F); if (d < 0) d += 2 * PI_F; return d - PI_F; }
static const Vector2 DV[4] = { {1,0},{0,1},{-1,0},{0,-1} };

static uint64_t rs = 88172645463325252ULL;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; return (uint32_t)(rs >> 16); }
static int ri(int a, int b) { return a + (int)(rnd() % (uint32_t)(b - a + 1)); }
static float rf(float a, float b) { return a + (rnd() & 0xFFFF) / 65535.0f * (b - a); }
static uint32_t hsh(int x, int y, uint32_t s) { uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + s * 2246822519u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
static float noise2(float x, float y, uint32_t s) {
    int xi = (int)floorf(x), yi = (int)floorf(y); float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy);
    float a = (hsh(xi, yi, s) & 1023) / 1023.f, b = (hsh(xi + 1, yi, s) & 1023) / 1023.f;
    float c = (hsh(xi, yi + 1, s) & 1023) / 1023.f, d = (hsh(xi + 1, yi + 1, s) & 1023) / 1023.f;
    return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy);
}
static Color shade(Color c, int d) {
    int r = (int)clampf((float)(c.r + d), 0, 255), g = (int)clampf((float)(c.g + d), 0, 255), b = (int)clampf((float)(c.b + d), 0, 255);
    Color o = { (unsigned char)r, (unsigned char)g, (unsigned char)b, c.a }; return o;
}
/* lerpColor/lerpColorA: simple per-channel colour interpolation, used for gradients (sky, water, building faces). */
static Color lerpColor(Color a, Color b, float t) {
    t = clampf(t, 0, 1);
    Color o = { (unsigned char)lerpf(a.r, b.r, t), (unsigned char)lerpf(a.g, b.g, t), (unsigned char)lerpf(a.b, b.b, t), (unsigned char)lerpf(a.a, b.a, t) };
    return o;
}
/* soft drop shadow: a handful of shrinking, fading rectangles instead of one hard-edged offset copy */
static void drawSoftShadowRect(float x, float y, float w, float h, float off, int alpha) {
    int N = 4;
    for (int i = N; i >= 1; i--) {
        float o = off * i / N, grow = (N - i) * 0.9f;
        DrawRectangle((int)(x + o - grow * .5f), (int)(y + o - grow * .5f), (int)(w + grow), (int)(h + grow), (Color){ 0, 0, 0, (unsigned char)(alpha / (N + 1 - i)) });
    }
}
/* vertical gradient fill approximated with horizontal bands -- cheap "lit from above" look for flat raylib rectangles */
static void drawVGradient(float x, float y, float w, float h, Color top, Color bot) {
    int bands = (int)clampf(h / 6.0f, 4, 24);
    for (int i = 0; i < bands; i++) {
        float t0 = (float)i / bands, t1 = (float)(i + 1) / bands;
        Color c = lerpColor(top, bot, (t0 + t1) * .5f);
        DrawRectangle((int)x, (int)(y + h * t0), (int)w, (int)(h * (t1 - t0)) + 1, c);
    }
}

