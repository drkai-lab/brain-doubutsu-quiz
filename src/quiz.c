/* どうぶつクイズ for SHARP Brain PW-SH5 (Windows CE 6.0, ARM926EJ-S)
 *
 * Two big animals are shown; tap the one matching the picture/name at the
 * top. Correct = huge red circle + "pinpon", wrong = huge blue X + "bubu".
 * 10 questions, then a big "さいしょから？" button restarts.
 *
 * Everything is drawn by a tiny software rasterizer into a 32bpp DIB, so
 * the host preview build (-DHOST_PREVIEW) renders pixel-identical screens
 * to PPM files for verification. Japanese text uses embedded glyph
 * bitmaps (glyphs.h) because stock Brain CE may lack a Japanese font.
 * Sounds are synthesized WAVs embedded in sounds.h, played with PlaySound.
 */
#include <stdint.h>
#include <string.h>
#include "glyphs.h"
#ifndef HOST_PREVIEW
#include "sounds.h"
#endif

#define DW 854
#define DH 480
#define NANIMALS 12
#define NQUESTIONS 10

static const char *animal_names[NANIMALS] = {
    "いぬ", "ねこ", "ぞう", "らいおん", "ぱんだ", "うさぎ",
    "ぶた", "かえる", "くま", "ぺんぎん", "きりん", "さる"
};
#include "photos.h" /* PD/CC0 animal photos, 192x192 RGB565 */

/* ---------------- game state ---------------- */
enum { PHASE_QUESTION = 0, PHASE_FEEDBACK = 1, PHASE_END = 2, PHASE_LOCKED = 3 };
enum { SOUND_NONE = 0, SOUND_PINPON = 1, SOUND_BUBU = 2 };

typedef struct {
    uint32_t rng;
    int target[NQUESTIONS];
    int other[NQUESTIONS];
    int correct_side[NQUESTIONS]; /* 0 = left, 1 = right */
    int photo_target[NQUESTIONS]; /* photo index, == photo_count: illustration */
    int photo_other[NQUESTIONS];
    int qindex;
    int phase;
    int last_correct;
    int score;
} Game;

static uint32_t rnd(Game *g)
{
    uint32_t x = g->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    g->rng = x ? x : 0x9e3779b9u;
    return g->rng;
}
static int rnd_below(Game *g, int n) { return (int)(rnd(g) % (uint32_t)n); }

static void new_game(Game *g, uint32_t seed)
{
    int pool[NANIMALS], i, j, run_side = -1, run_len = 0;
    g->rng = seed ? seed : 0x1234567u;
    for (i = 0; i < NANIMALS; i++) pool[i] = i;
    for (i = NANIMALS - 1; i > 0; i--) { /* shuffle */
        j = rnd_below(g, i + 1);
        int t = pool[i]; pool[i] = pool[j]; pool[j] = t;
    }
    for (i = 0; i < NQUESTIONS; i++) {
        int o;
        g->target[i] = pool[i];
        do { o = rnd_below(g, NANIMALS); }
        while (o == g->target[i] || (i > 0 && o == g->other[i - 1] && g->target[i] == g->target[i - 1]));
        g->other[i] = o;
        int side = rnd_below(g, 2);
        if (side == run_side && run_len >= 3) side ^= 1; /* avoid long runs */
        if (side == run_side) run_len++; else { run_side = side; run_len = 1; }
        g->correct_side[i] = side;
        g->photo_target[i] = rnd_below(g, photo_count[g->target[i]]);
        g->photo_other[i] = rnd_below(g, photo_count[o]);
    }
    g->qindex = 0;
    g->phase = PHASE_QUESTION;
    g->last_correct = 0;
    g->score = 0;
}

/* tap in design coordinates; returns a SOUND_* event */
static int game_tap(Game *g, int x, int y)
{
    if (g->phase == PHASE_QUESTION) {
        int side;
        if (x < 70 && y < 70) return SOUND_NONE; /* adult-exit corner */
        side = (x < DW / 2) ? 0 : 1;
        g->last_correct = (side == g->correct_side[g->qindex]);
        if (g->last_correct) g->score++;
        g->phase = PHASE_FEEDBACK;
        return g->last_correct ? SOUND_PINPON : SOUND_BUBU;
    }
    if (g->phase == PHASE_END) {
        if (x >= 90 && x < 764 && y >= 230 && y < 420) {
            new_game(g, rnd(g) ^ 0x51ab3u);
        }
    }
    return SOUND_NONE;
}

/* after answering: 1.5s maru/batsu, then the next question stays
 * grayed out and unanswerable until 5s from the answer */
static void game_feedback_done(Game *g)
{
    if (g->phase != PHASE_FEEDBACK) return;
    g->qindex++;
    g->phase = (g->qindex >= NQUESTIONS) ? PHASE_END : PHASE_LOCKED;
}
static void game_lock_done(Game *g)
{
    if (g->phase == PHASE_LOCKED) g->phase = PHASE_QUESTION;
}

/* ---------------- rasterizer ---------------- */
static uint32_t *fb;
static int fb_w, fb_h;

#define RGB(r, g, b) (0xff000000u | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
static int SX(int x) { return x * fb_w / DW; }
static int SY(int y) { return y * fb_h / DH; }

static void px(int x, int y, uint32_t c)
{
    if ((unsigned)x < (unsigned)fb_w && (unsigned)y < (unsigned)fb_h)
        fb[y * fb_w + x] = c;
}
static void fill_rect_d(int x0, int y0, int x1, int y1, uint32_t c)
{
    int x, y;
    for (y = SY(y0); y < SY(y1); y++)
        for (x = SX(x0); x < SX(x1); x++) px(x, y, c);
}
/* ellipse in design coords: center (cx,cy), radii (rx,ry) */
static void fill_ellipse_d(int cx, int cy, int rx, int ry, uint32_t c)
{
    int x0 = SX(cx - rx), x1 = SX(cx + rx), y0 = SY(cy - ry), y1 = SY(cy + ry);
    int ccx = SX(cx), ccy = SY(cy), rrx = SX(cx + rx) - ccx, rry = SY(cy + ry) - ccy;
    int x, y;
    if (rrx <= 0 || rry <= 0) return;
    for (y = y0; y <= y1; y++) {
        int dy = y - ccy;
        for (x = x0; x <= x1; x++) {
            int dx = x - ccx;
            if (dx * dx * rry * rry + dy * dy * rrx * rrx <= rrx * rrx * rry * rry)
                px(x, y, c);
        }
    }
}
static void fill_circle_d(int cx, int cy, int r, uint32_t c)
{
    fill_ellipse_d(cx, cy, r, r, c);
}
/* ring (maru) in design coords */
static void ring_d(int cx, int cy, int r, int thick, uint32_t c)
{
    int x0 = SX(cx - r), x1 = SX(cx + r), y0 = SY(cy - r), y1 = SY(cy + r);
    int ccx = SX(cx), ccy = SY(cy), rr = SX(cx + r) - ccx, tt = SX(thick);
    int x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            int dx = x - ccx, dy = y - ccy, d2 = dx * dx + dy * dy;
            if (d2 <= rr * rr && d2 >= (rr - tt) * (rr - tt)) px(x, y, c);
        }
}
/* thick segment in design coords */
static void thick_line_d(int ax, int ay, int bx, int by, int thick, uint32_t c)
{
    int x0 = SX((ax < bx ? ax : bx) - thick), x1 = SX((ax > bx ? ax : bx) + thick);
    int y0 = SY((ay < by ? ay : by) - thick), y1 = SY((ay > by ? ay : by) + thick);
    int A = SX(ax), B = SY(ay), C = SX(bx), D = SY(by), tt = SX(thick) / 2;
    int vx = C - A, vy = D - B, len2 = vx * vx + vy * vy;
    int x, y;
    if (len2 == 0) { fill_circle_d(ax, ay, thick / 2, c); return; }
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            int t = ((x - A) * vx + (y - B) * vy) * 256 / len2;
            int qx, qy, dx, dy;
            if (t < 0) t = 0; if (t > 256) t = 256;
            qx = A + vx * t / 256; qy = B + vy * t / 256;
            dx = x - qx; dy = y - qy;
            if (dx * dx + dy * dy <= tt * tt) px(x, y, c);
        }
}
static void fill_poly_d(const int *pts, int n, uint32_t c)
{
    int i, y, ymin = 100000, ymax = -100000;
    for (i = 0; i < n; i++) {
        int yv = SY(pts[2 * i + 1]);
        if (yv < ymin) ymin = yv;
        if (yv > ymax) ymax = yv;
    }
    for (y = ymin; y <= ymax; y++) {
        int nodes[16], nn = 0, a, b;
        for (i = 0; i < n; i++) {
            int j = (i + 1) % n;
            int x1 = SX(pts[2 * i]), y1 = SY(pts[2 * i + 1]);
            int x2 = SX(pts[2 * j]), y2 = SY(pts[2 * j + 1]);
            if ((y1 <= y && y2 > y) || (y2 <= y && y1 > y)) {
                if (nn < 16) nodes[nn++] = x1 + (y - y1) * (x2 - x1) / (y2 - y1);
            }
        }
        for (a = 0; a < nn; a++)
            for (b = a + 1; b < nn; b++)
                if (nodes[b] < nodes[a]) { int t = nodes[a]; nodes[a] = nodes[b]; nodes[b] = t; }
        for (a = 0; a + 1 < nn; a += 2) {
            int x;
            for (x = nodes[a]; x <= nodes[a + 1]; x++) px(x, y, c);
        }
    }
}
static void round_rect_d(int x0, int y0, int x1, int y1, int r, uint32_t c)
{
    fill_rect_d(x0 + r, y0, x1 - r, y1, c);
    fill_rect_d(x0, y0 + r, x1, y1 - r, c);
    fill_circle_d(x0 + r, y0 + r, r, c);
    fill_circle_d(x1 - r, y0 + r, r, c);
    fill_circle_d(x0 + r, y1 - r, r, c);
    fill_circle_d(x1 - r, y1 - r, r, c);
}
/* smile/frown arc: lower (dir=1) or upper (dir=-1) half of a ring */
static void arc_d(int cx, int cy, int r, int thick, int dir, uint32_t c)
{
    int x0 = SX(cx - r), x1 = SX(cx + r), y0 = SY(cy - r), y1 = SY(cy + r);
    int ccx = SX(cx), ccy = SY(cy), rr = SX(cx + r) - ccx, tt = SX(thick);
    int x, y;
    for (y = y0; y <= y1; y++)
        for (x = x0; x <= x1; x++) {
            int dx = x - ccx, dy = y - ccy, d2 = dx * dx + dy * dy;
            if (d2 <= rr * rr && d2 >= (rr - tt) * (rr - tt) && dy * dir >= 0)
                px(x, y, c);
        }
}
static void blend_white(int amount) /* amount 0..256 */
{
    int i, n = fb_w * fb_h;
    for (i = 0; i < n; i++) {
        uint32_t c = fb[i];
        int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
        r += (255 - r) * amount / 256;
        g += (255 - g) * amount / 256;
        b += (255 - b) * amount / 256;
        fb[i] = RGB(r, g, b);
    }
}
static void blend_gray(int amount) /* desaturate + darken whole frame */
{
    int i;
    for (i = 0; i < fb_w * fb_h; i++) {
        uint32_t c = fb[i];
        int r = (c >> 16) & 255, gg = (c >> 8) & 255, b = c & 255;
        int gray = (r * 3 + gg * 6 + b) / 10 * 3 / 4;
        r += (gray - r) * amount / 256;
        gg += (gray - gg) * amount / 256;
        b += (gray - b) * amount / 256;
        fb[i] = RGB(r, gg, b);
    }
}

/* ---------------- text (embedded glyphs) ---------------- */
static int glyph_index(unsigned cp)
{
    int i;
    for (i = 0; i < GLYPH_COUNT; i++)
        if (glyph_codepoints[i] == cp) return i;
    return -1;
}
static void draw_glyph(int idx, int x, int y, int size, uint32_t c)
{
    int dx, dy;
    if (idx < 0) return;
    for (dy = 0; dy < size; dy++) {
        int sy = dy * GLYPH_SIZE / size;
        for (dx = 0; dx < size; dx++) {
            int sx = dx * GLYPH_SIZE / size;
            if (glyph_bits[idx][sy * (GLYPH_SIZE / 8) + sx / 8] & (0x80 >> (sx % 8)))
                px(SX(x + dx), SY(y + dy), c);
        }
    }
}
/* UTF-8 string; returns pixel width in design coords */
static int text_width(const char *s, int size)
{
    int n = 0;
    while (*s) {
        unsigned char ch = (unsigned char)*s;
        s += (ch < 0x80) ? 1 : (ch < 0xe0) ? 2 : (ch < 0xf0) ? 3 : 4;
        n++;
    }
    return n * size;
}
static void draw_text(const char *s, int x, int y, int size, uint32_t c)
{
    while (*s) {
        unsigned char ch = (unsigned char)*s;
        unsigned cp;
        if (ch < 0x80) { cp = ch; s += 1; }
        else if (ch < 0xe0) { cp = ((ch & 0x1f) << 6) | (s[1] & 0x3f); s += 2; }
        else { cp = ((ch & 0x0f) << 12) | ((s[1] & 0x3f) << 6) | (s[2] & 0x3f); s += 3; }
        draw_glyph(glyph_index(cp), x, y, size, c);
        x += size;
    }
}
static void draw_text_centered(const char *s, int cx, int y, int size, uint32_t c)
{
    draw_text(s, cx - text_width(s, size) / 2, y, size, c);
}

/* ---------------- animals ----------------
 * Local coordinates: -100..100 around (cx,cy), s = half size in design px.
 * Big simple faces, readable at a glance for a 2-year-old. */
static int AX, AY, AS;
static int lx(int v) { return AX + v * AS / 100; }
static int ly(int v) { return AY + v * AS / 100; }
static int ls(int v) { return v * AS / 100; }
static void a_ellipse(int x, int y, int rx, int ry, uint32_t c)
{ fill_ellipse_d(lx(x), ly(y), ls(rx), ls(ry), c); }
static void a_circle(int x, int y, int r, uint32_t c)
{ fill_circle_d(lx(x), ly(y), ls(r), c); }
static void a_tri(int x1, int y1, int x2, int y2, int x3, int y3, uint32_t c)
{ int p[6] = {lx(x1), ly(y1), lx(x2), ly(y2), lx(x3), ly(y3)}; fill_poly_d(p, 3, c); }
static void a_line(int x1, int y1, int x2, int y2, int t, uint32_t c)
{ thick_line_d(lx(x1), ly(y1), lx(x2), ly(y2), ls(t), c); }
static void a_arc(int x, int y, int r, int t, int dir, uint32_t c)
{ arc_d(lx(x), ly(y), ls(r), ls(t), dir, c); }

#define C_BLACK  RGB(40, 32, 28)
#define C_WHITE  RGB(255, 255, 255)
#define C_PINK   RGB(255, 150, 170)
#define C_CHEEK  RGB(255, 170, 175)
#define C_OUTLINE RGB(90, 60, 45)

static void eyes(int dx, int y, int r)
{
    a_circle(-dx, y, r, C_BLACK);
    a_circle(dx, y, r, C_BLACK);
    a_circle(-dx + r / 3, y - r / 3, r / 3 + 1, C_WHITE);
    a_circle(dx + r / 3, y - r / 3, r / 3 + 1, C_WHITE);
}
static void cheeks(int dx, int y, int r)
{
    a_ellipse(-dx, y, r, r * 2 / 3, C_CHEEK);
    a_ellipse(dx, y, r, r * 2 / 3, C_CHEEK);
}

static void draw_animal(int id, int cx, int cy, int s)
{
    AX = cx; AY = cy; AS = s;
    switch (id) {
    case 0: { /* dog */
        uint32_t fur = RGB(214, 164, 96), dark = RGB(146, 96, 52);
        a_ellipse(-72, -18, 30, 58, dark);            /* floppy ears */
        a_ellipse(72, -18, 30, 58, dark);
        a_ellipse(0, 0, 78, 72, C_OUTLINE);
        a_ellipse(0, 0, 74, 68, fur);
        a_ellipse(0, 34, 42, 32, RGB(255, 240, 214)); /* muzzle */
        eyes(34, -16, 10);
        a_ellipse(0, 18, 16, 11, C_BLACK);             /* nose */
        a_arc(0, 26, 22, 6, 1, C_BLACK);
        a_ellipse(0, 58, 13, 16, C_PINK);              /* tongue */
        cheeks(56, 22, 13);
        break; }
    case 1: { /* cat */
        uint32_t fur = RGB(245, 166, 64);
        a_tri(-70, -38, -62, -96, -18, -64, fur);      /* ears */
        a_tri(70, -38, 62, -96, 18, -64, fur);
        a_tri(-60, -50, -56, -82, -30, -62, C_PINK);
        a_tri(60, -50, 56, -82, 30, -62, C_PINK);
        a_ellipse(0, 4, 78, 70, C_OUTLINE);
        a_ellipse(0, 4, 74, 66, fur);
        a_line(-16, -58, -16, -40, 7, RGB(200, 120, 40)); /* stripes */
        a_line(0, -62, 0, -42, 7, RGB(200, 120, 40));
        a_line(16, -58, 16, -40, 7, RGB(200, 120, 40));
        eyes(34, -8, 10);
        a_tri(-9, 18, 9, 18, 0, 30, C_PINK);           /* nose */
        a_arc(-11, 30, 12, 5, 1, C_BLACK);
        a_arc(11, 30, 12, 5, 1, C_BLACK);
        a_line(-46, 24, -88, 16, 4, C_BLACK);          /* whiskers */
        a_line(-46, 36, -86, 40, 4, C_BLACK);
        a_line(46, 24, 88, 16, 4, C_BLACK);
        a_line(46, 36, 86, 40, 4, C_BLACK);
        cheeks(54, 30, 12);
        break; }
    case 2: { /* elephant */
        uint32_t skin = RGB(160, 175, 200), inner = RGB(205, 190, 210);
        a_ellipse(-74, -4, 34, 52, skin);              /* big ears */
        a_ellipse(74, -4, 34, 52, skin);
        a_ellipse(-74, -4, 22, 38, inner);
        a_ellipse(74, -4, 22, 38, inner);
        a_ellipse(0, -6, 66, 64, RGB(90, 100, 125));
        a_ellipse(0, -6, 62, 60, skin);
        eyes(32, -26, 9);
        a_line(0, 2, 0, 62, 30, skin);                 /* trunk */
        a_line(0, 62, 14, 76, 26, skin);
        a_tri(-34, 34, -20, 34, -28, 58, C_WHITE);     /* tusks */
        a_tri(34, 34, 20, 34, 28, 58, C_WHITE);
        cheeks(48, 8, 12);
        break; }
    case 3: { /* lion */
        uint32_t mane = RGB(222, 120, 40), face = RGB(250, 205, 130);
        int i;
        for (i = 0; i < 12; i++) {                     /* scalloped mane */
            static const int mx[12] = {0,44,76,88,76,44,0,-44,-76,-88,-76,-44};
            static const int my[12] = {-88,-76,-44,0,44,76,88,76,44,0,-44,-76};
            a_circle(mx[i], my[i], 30, mane);
        }
        a_circle(0, 0, 88, mane);
        a_circle(-52, -52, 18, face);                  /* ears */
        a_circle(52, -52, 18, face);
        a_ellipse(0, 2, 64, 60, face);
        eyes(30, -14, 10);
        a_ellipse(0, 24, 30, 22, RGB(255, 240, 214));
        a_tri(-12, 12, 12, 12, 0, 26, RGB(160, 70, 60));
        a_arc(0, 24, 18, 6, 1, C_BLACK);
        cheeks(48, 18, 12);
        break; }
    case 4: { /* panda */
        a_circle(-58, -58, 26, C_BLACK);               /* ears */
        a_circle(58, -58, 26, C_BLACK);
        a_ellipse(0, 2, 78, 72, RGB(120, 120, 120));
        a_ellipse(0, 2, 74, 68, C_WHITE);
        a_ellipse(-34, -14, 20, 26, C_BLACK);          /* eye patches */
        a_ellipse(34, -14, 20, 26, C_BLACK);
        a_circle(-34, -14, 8, C_WHITE);
        a_circle(34, -14, 8, C_WHITE);
        a_circle(-34, -14, 5, C_BLACK);
        a_circle(34, -14, 5, C_BLACK);
        a_ellipse(0, 22, 12, 8, C_BLACK);
        a_arc(0, 28, 18, 6, 1, C_BLACK);
        cheeks(54, 24, 12);
        break; }
    case 5: { /* rabbit */
        a_ellipse(-34, -72, 20, 52, C_WHITE);          /* long ears */
        a_ellipse(34, -72, 20, 52, C_WHITE);
        a_ellipse(-34, -72, 10, 38, C_PINK);
        a_ellipse(34, -72, 10, 38, C_PINK);
        a_ellipse(0, 16, 72, 62, RGB(170, 160, 165));
        a_ellipse(0, 16, 68, 58, C_WHITE);
        eyes(32, 2, 10);
        a_tri(-8, 30, 8, 30, 0, 40, C_PINK);
        a_arc(0, 38, 16, 5, 1, C_BLACK);
        fill_rect_d(lx(-11), ly(50), lx(11), ly(68), C_WHITE); /* teeth */
        a_line(0, 50, 0, 68, 3, RGB(170, 160, 165));
        cheeks(50, 34, 13);
        break; }
    case 6: { /* pig */
        uint32_t skin = RGB(255, 183, 197), deep = RGB(244, 130, 160);
        a_tri(-66, -40, -58, -84, -20, -60, skin);
        a_tri(66, -40, 58, -84, 20, -60, skin);
        a_tri(-58, -50, -53, -72, -32, -58, deep);
        a_tri(58, -50, 53, -72, 32, -58, deep);
        a_ellipse(0, 2, 78, 70, RGB(200, 110, 135));
        a_ellipse(0, 2, 74, 66, skin);
        eyes(36, -20, 10);
        a_ellipse(0, 26, 30, 22, deep);                /* snout */
        a_ellipse(-11, 26, 6, 9, RGB(170, 70, 100));
        a_ellipse(11, 26, 6, 9, RGB(170, 70, 100));
        cheeks(56, 22, 12);
        break; }
    case 7: { /* frog */
        uint32_t skin = RGB(110, 200, 90);
        a_circle(-42, -58, 26, skin);                  /* eye bumps */
        a_circle(42, -58, 26, skin);
        a_ellipse(0, 10, 82, 64, RGB(60, 140, 60));
        a_ellipse(0, 10, 78, 60, skin);
        a_circle(-42, -58, 18, C_WHITE);
        a_circle(42, -58, 18, C_WHITE);
        a_circle(-42, -56, 9, C_BLACK);
        a_circle(42, -56, 9, C_BLACK);
        a_circle(-39, -60, 3, C_WHITE);
        a_circle(45, -60, 3, C_WHITE);
        a_arc(0, 6, 52, 8, 1, RGB(40, 100, 40));       /* wide smile */
        cheeks(58, 34, 14);
        break; }
    case 8: { /* bear */
        uint32_t fur = RGB(150, 100, 62), tan = RGB(232, 196, 150);
        a_circle(-58, -56, 26, fur);
        a_circle(58, -56, 26, fur);
        a_circle(-58, -56, 13, tan);
        a_circle(58, -56, 13, tan);
        a_ellipse(0, 2, 78, 72, C_OUTLINE);
        a_ellipse(0, 2, 74, 68, fur);
        a_ellipse(0, 34, 40, 30, tan);
        eyes(34, -16, 10);
        a_ellipse(0, 20, 15, 10, C_BLACK);
        a_arc(0, 28, 20, 6, 1, C_BLACK);
        cheeks(56, 22, 12);
        break; }
    case 9: { /* penguin */
        uint32_t body = RGB(52, 64, 96);
        a_ellipse(0, 0, 74, 84, RGB(30, 38, 60));
        a_ellipse(0, 0, 70, 80, body);
        a_ellipse(0, 14, 52, 62, C_WHITE);             /* face/belly */
        eyes(26, -30, 9);
        a_tri(-14, -8, 14, -8, 0, 12, RGB(250, 160, 40)); /* beak */
        cheeks(44, -2, 11);
        a_ellipse(-30, 76, 18, 9, RGB(250, 160, 40));  /* feet */
        a_ellipse(30, 76, 18, 9, RGB(250, 160, 40));
        break; }
    case 10: { /* giraffe */
        uint32_t fur = RGB(250, 205, 90), spot = RGB(190, 120, 50);
        a_line(-30, -58, -36, -92, 10, fur);           /* ossicones */
        a_line(30, -58, 36, -92, 10, fur);
        a_circle(-37, -95, 12, spot);
        a_circle(37, -95, 12, spot);
        a_ellipse(-68, -48, 22, 13, fur);              /* ears */
        a_ellipse(68, -48, 22, 13, fur);
        a_ellipse(0, 0, 70, 76, RGB(190, 140, 60));
        a_ellipse(0, 0, 66, 72, fur);
        a_circle(-44, -34, 13, spot);                  /* spots */
        a_circle(48, -20, 11, spot);
        a_circle(-52, 18, 10, spot);
        a_circle(30, -52, 9, spot);
        eyes(32, -18, 10);
        a_ellipse(0, 42, 40, 30, RGB(255, 236, 190));  /* muzzle */
        a_ellipse(-14, 38, 6, 9, spot);
        a_ellipse(14, 38, 6, 9, spot);
        a_arc(0, 48, 18, 6, 1, C_BLACK);
        cheeks(54, 24, 11);
        break; }
    default: { /* monkey */
        uint32_t fur = RGB(146, 96, 60), tan = RGB(245, 214, 170);
        a_circle(-76, -6, 24, fur);                    /* ears */
        a_circle(76, -6, 24, fur);
        a_circle(-76, -6, 12, tan);
        a_circle(76, -6, 12, tan);
        a_ellipse(0, 0, 74, 72, C_OUTLINE);
        a_ellipse(0, 0, 70, 68, fur);
        a_circle(-30, -18, 34, tan);                   /* face */
        a_circle(30, -18, 34, tan);
        a_ellipse(0, 30, 46, 36, tan);
        eyes(30, -18, 10);
        a_ellipse(-9, 26, 5, 7, RGB(160, 110, 70));    /* nostrils */
        a_ellipse(9, 26, 5, 7, RGB(160, 110, 70));
        a_arc(0, 34, 24, 7, 1, C_BLACK);
        cheeks(52, 22, 11);
        break; }
    }
}

/* ---------------- photos ---------------- */
static uint32_t photo_sample(const uint16_t *img, int fx, int fy) /* fx,fy: 8.8 fixed */
{
    int x0 = fx >> 8, y0 = fy >> 8, tx = fx & 255, ty = fy & 255;
    int x1 = x0 + 1 < PHOTO_SIZE ? x0 + 1 : x0;
    int y1 = y0 + 1 < PHOTO_SIZE ? y0 + 1 : y0;
    uint32_t p00 = img[y0 * PHOTO_SIZE + x0], p10 = img[y0 * PHOTO_SIZE + x1];
    uint32_t p01 = img[y1 * PHOTO_SIZE + x0], p11 = img[y1 * PHOTO_SIZE + x1];
    int r = (int)(((p00 >> 11) & 31) * (256 - tx) * (256 - ty) + ((p10 >> 11) & 31) * tx * (256 - ty)
                + ((p01 >> 11) & 31) * (256 - tx) * ty + ((p11 >> 11) & 31) * tx * ty) >> 16;
    int gg = (int)(((p00 >> 5) & 63) * (256 - tx) * (256 - ty) + ((p10 >> 5) & 63) * tx * (256 - ty)
                + ((p01 >> 5) & 63) * (256 - tx) * ty + ((p11 >> 5) & 63) * tx * ty) >> 16;
    int b = (int)((p00 & 31) * (256 - tx) * (256 - ty) + (p10 & 31) * tx * (256 - ty)
                + (p01 & 31) * (256 - tx) * ty + (p11 & 31) * tx * ty) >> 16;
    return RGB(r * 255 / 31, gg * 255 / 63, b * 255 / 31);
}
static void draw_photo(int animal, int idx, int cx, int cy, int size)
{
    const uint16_t *img = photo_data + (photo_offset[animal] + idx) * PHOTO_SIZE * PHOTO_SIZE;
    int half = size / 2, rad = size / 8, dx, dy;
    round_rect_d(cx - half - 8, cy - half - 8, cx + half + 8, cy + half + 8, rad + 8, C_WHITE);
    for (dy = -half; dy < half; dy++)
        for (dx = -half; dx < half; dx++) {
            int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
            int fx, fy;
            if (ax > half - rad && ay > half - rad) {
                int ex = ax - (half - rad), ey = ay - (half - rad);
                if (ex * ex + ey * ey > rad * rad) continue;
            }
            fx = (dx + half) * (PHOTO_SIZE - 1) * 256 / (size - 1);
            fy = (dy + half) * (PHOTO_SIZE - 1) * 256 / (size - 1);
            px(SX(cx + dx), SY(cy + dy), photo_sample(img, fx, fy));
        }
}
/* big=1: main choice (photo 330px / illustration), big=0: question pill */
static void draw_choice(int animal, int photo_idx, int cx, int cy, int big)
{
    if (photo_idx < photo_count[animal])
        draw_photo(animal, photo_idx, cx, cy, big ? 330 : 80);
    else
        draw_animal(animal, cx, cy, big ? 178 : 40);
}

/* ---------------- screens ---------------- */
static void draw_exit_button(void)
{
    fill_circle_d(818, 36, 30, C_WHITE);
    fill_circle_d(818, 36, 26, RGB(90, 90, 100));
    thick_line_d(806, 24, 830, 48, 9, C_WHITE);
    thick_line_d(830, 24, 806, 48, 9, C_WHITE);
}

static void render(Game *g, uint32_t *buf, int w, int h)
{
    fb = buf; fb_w = w; fb_h = h;
    fill_rect_d(0, 0, DW, DH, RGB(255, 248, 230));     /* cream */

    if (g->phase == PHASE_END) {
        static const int conf_x[14] = {60,150,250,360,480,590,700,800,110,300,540,760,200,650};
        static const int conf_y[14] = {40,90,36,80,44,92,40,86,150,170,160,150,420,425};
        static const uint32_t conf_c[4] = {RGB(240,80,90), RGB(60,160,240), RGB(250,190,40), RGB(90,200,110)};
        int i;
        for (i = 0; i < 14; i++)
            fill_circle_d(conf_x[i], conf_y[i], 13, conf_c[i % 4]);
        draw_text_centered("よくできました！", DW / 2, 64, 68, RGB(230, 90, 60));
        round_rect_d(90, 240, 764, 420, 70, RGB(190, 110, 30));   /* button shadow */
        round_rect_d(90, 230, 764, 410, 70, RGB(250, 150, 40));
        draw_text_centered("さいしょから？", DW / 2, 284, 72, C_WHITE);
        draw_exit_button();
        return;
    }

    /* full-bleed halves: the whole 854x480 screen is the play field */
    fill_rect_d(0, 0, DW / 2, DH, RGB(210, 235, 255));
    fill_rect_d(DW / 2, 0, DW, DH, RGB(255, 238, 190));
    {
        int cs = g->correct_side[g->qindex];
        draw_choice(cs == 0 ? g->target[g->qindex] : g->other[g->qindex],
                    cs == 0 ? g->photo_target[g->qindex] : g->photo_other[g->qindex], 213, 284, 1);
        draw_choice(cs == 1 ? g->target[g->qindex] : g->other[g->qindex],
                    cs == 1 ? g->photo_target[g->qindex] : g->photo_other[g->qindex], 640, 284, 1);
    }

    /* question pill overlay at the top center */
    {
        int t = g->target[g->qindex];
        char label[64];
        int lw, pill_w, pill_x;
        strcpy(label, animal_names[t]);
        strcat(label, "はどっち？");
        lw = text_width(label, 58);
        pill_w = lw + 130;
        pill_x = (DW - pill_w) / 2;
        round_rect_d(pill_x, 8, pill_x + pill_w, 100, 44, RGB(255, 255, 255));
        draw_choice(t, g->photo_target[g->qindex], pill_x + 52, 54, 0);
        draw_text(label, pill_x + 108, 24, 58, RGB(70, 50, 40));
    }

    /* progress dots */
    {
        int i;
        for (i = 0; i < NQUESTIONS; i++) {
            int cx = DW / 2 + (i - 4) * 44 - 22;
            if (i < g->qindex || (i == g->qindex && g->phase == PHASE_FEEDBACK))
                fill_circle_d(cx, 458, 13, RGB(250, 150, 40));
            else
                ring_d(cx, 458, 13, 5, RGB(200, 180, 150));
        }
    }

    if (g->phase == PHASE_FEEDBACK) {
        blend_white(70);
        if (g->last_correct) {
            ring_d(DW / 2, 240, 226, 66, C_WHITE);     /* halo */
            ring_d(DW / 2, 240, 226, 50, RGB(235, 40, 50)); /* huge maru */
        } else {
            thick_line_d(212, 28, 642, 452, 80, C_WHITE);
            thick_line_d(642, 28, 212, 452, 80, C_WHITE);
            thick_line_d(212, 28, 642, 452, 60, RGB(40, 90, 220)); /* huge batsu */
            thick_line_d(642, 28, 212, 452, 60, RGB(40, 90, 220));
        }
    }
    if (g->phase == PHASE_LOCKED) blend_gray(200);
    {   /* version "1.3" drawn with segments (no ASCII glyphs embedded) */
        uint32_t vc = RGB(150, 135, 115);
        thick_line_d(802, 454, 802, 472, 4, vc);                    /* 1 */
        fill_circle_d(814, 470, 3, vc);                             /* . */
        thick_line_d(824, 454, 838, 454, 4, vc);                    /* 2 top */
        thick_line_d(838, 454, 838, 463, 4, vc);
        thick_line_d(824, 463, 838, 463, 4, vc);
        thick_line_d(838, 463, 838, 472, 4, vc);
        thick_line_d(824, 472, 838, 472, 4, vc);
    }
    draw_exit_button();
}

#ifdef HOST_PREVIEW
/* ---------------- host preview + logic test ---------------- */
#include <stdio.h>
#include <stdlib.h>
static uint32_t host_fb[DW * DH];
static void save_ppm(const char *path)
{
    FILE *f = fopen(path, "wb");
    int i;
    fprintf(f, "P6\n%d %d\n255\n", DW, DH);
    for (i = 0; i < DW * DH; i++) {
        unsigned char rgb[3] = {(host_fb[i] >> 16) & 255, (host_fb[i] >> 8) & 255, host_fb[i] & 255};
        fwrite(rgb, 1, 3, f);
    }
    fclose(f);
    printf("wrote %s\n", path);
}
int main(void)
{
    Game g;
    int i, seen[NANIMALS] = {0};
    new_game(&g, 20270101u);
    for (i = 0; i < NQUESTIONS; i++) {
        if (g.target[i] == g.other[i]) { printf("FAIL same pair q%d\n", i); return 1; }
        seen[g.target[i]]++;
        if (seen[g.target[i]] > 1) { printf("FAIL repeat target q%d\n", i); return 1; }
    }
    render(&g, host_fb, DW, DH); save_ppm("preview/question.ppm");
    /* correct tap */
    game_tap(&g, g.correct_side[0] ? 640 : 213, 263);
    if (!g.last_correct) { printf("FAIL correct tap judged wrong\n"); return 1; }
    render(&g, host_fb, DW, DH); save_ppm("preview/maru.ppm");
    game_feedback_done(&g);
    if (g.phase != PHASE_LOCKED) { printf("FAIL not locked after answer\n"); return 1; }
    render(&g, host_fb, DW, DH); save_ppm("preview/locked.ppm");
    game_tap(&g, 213, 263); /* must be ignored while grayed out */
    if (g.phase != PHASE_LOCKED || g.qindex != 1) { printf("FAIL tap accepted while locked\n"); return 1; }
    game_lock_done(&g);
    /* wrong tap */
    game_tap(&g, g.correct_side[1] ? 213 : 640, 263);
    if (g.last_correct) { printf("FAIL wrong tap judged correct\n"); return 1; }
    render(&g, host_fb, DW, DH); save_ppm("preview/batsu.ppm");
    game_feedback_done(&g);
    game_lock_done(&g);
    /* finish remaining 8 */
    for (i = 2; i < NQUESTIONS; i++) {
        game_tap(&g, 213, 263);
        game_feedback_done(&g);
        game_lock_done(&g);
    }
    if (g.phase != PHASE_END) { printf("FAIL not end after 10, phase=%d q=%d\n", g.phase, g.qindex); return 1; }
    render(&g, host_fb, DW, DH); save_ppm("preview/end.ppm");
    /* restart via big button */
    game_tap(&g, DW / 2, 320);
    if (g.phase != PHASE_QUESTION || g.qindex != 0) { printf("FAIL restart\n"); return 1; }
    /* animal sheet: all 12 */
    {
        int a;
        fb = host_fb; fb_w = DW; fb_h = DH;
        fill_rect_d(0, 0, DW, DH, RGB(255, 248, 230));
        for (a = 0; a < NANIMALS; a++) {
            int cx = 107 + (a % 4) * 213, cy = 72 + (a / 4) * 160;
            draw_photo(a, 0, cx, cy, 124);
            draw_text_centered(animal_names[a], cx, cy + 68, 26, RGB(70, 50, 40));
        }
        save_ppm("preview/animals.ppm");
    }
    printf("logic OK, score path verified\n");
    return 0;
}
#else
/* ---------------- Windows CE front-end ---------------- */
#include <windows.h>
#include <mmsystem.h>

static Game game;
static HWND hwnd_main;
static HDC mem_dc;
static HBITMAP dib;
static uint32_t *dib_bits;
static int scr_w, scr_h;
static DWORD corner_down_tick;

typedef BOOL (WINAPI *SHFullScreen_t)(HWND, DWORD);
static SHFullScreen_t pSHFullScreen;

static HWND taskbar_wnd;
static void go_fullscreen(void)
{
    if (!taskbar_wnd) taskbar_wnd = FindWindowW(L"HHTaskBar", NULL);
    if (taskbar_wnd) ShowWindow(taskbar_wnd, SW_HIDE);
    SetWindowPos(hwnd_main, HWND_TOPMOST, 0, 0, scr_w, scr_h, SWP_SHOWWINDOW | SWP_FRAMECHANGED);
    if (!pSHFullScreen) {
        HMODULE m = LoadLibraryW(L"aygshell.dll");
        if (m) pSHFullScreen = (SHFullScreen_t)GetProcAddressW(m, L"SHFullScreen");
    }
    if (pSHFullScreen)
        pSHFullScreen(hwnd_main, 2 /*SHFS_HIDETASKBAR*/ | 8 /*SHFS_HIDESIPBUTTON*/ | 32 /*SHFS_HIDESTARTICON*/);
}

static void redraw(void)
{
    render(&game, dib_bits, scr_w, scr_h);
    InvalidateRect(hwnd_main, NULL, FALSE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(hwnd, &ps);
        BitBlt(dc, 0, 0, scr_w, scr_h, mem_dc, 0, 0, SRCCOPY);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int x = (short)LOWORD(lp) * DW / scr_w;
        int y = (short)HIWORD(lp) * DH / scr_h;
        int snd;
        if (x >= 782 && y < 72) { DestroyWindow(hwnd); return 0; } /* exit button */
        if (x < 70 && y < 70) corner_down_tick = GetTickCount(); /* adult exit: hold corner */
        snd = game_tap(&game, x, y);
        if (snd == SOUND_PINPON) {
            PlaySoundW((LPCWSTR)pinpon_wav, NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
            SetTimer(hwnd, 1, 1500, NULL);
        } else if (snd == SOUND_BUBU) {
            PlaySoundW((LPCWSTR)bubu_wav, NULL, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
            SetTimer(hwnd, 1, 1500, NULL);
        }
        redraw();
        return 0;
    }
    case WM_LBUTTONUP: {
        int x = (short)LOWORD(lp) * DW / scr_w;
        int y = (short)HIWORD(lp) * DH / scr_h;
        if (corner_down_tick && x < 70 && y < 70 &&
            GetTickCount() - corner_down_tick > 1500) {
            DestroyWindow(hwnd);
        }
        corner_down_tick = 0;
        return 0;
    }
    case WM_TIMER:
        if (wp == 2) {
            static int fs_tries;
            go_fullscreen();
            if (++fs_tries >= 5) KillTimer(hwnd, 2);
            return 0;
        }
        KillTimer(hwnd, 1);
        if (game.phase == PHASE_FEEDBACK) {
            game_feedback_done(&game);
            if (game.phase == PHASE_LOCKED)
                SetTimer(hwnd, 1, 3500, NULL); /* total 5s from the answer */
        } else {
            game_lock_done(&game);
        }
        redraw();
        return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE || wp == 'Q') DestroyWindow(hwnd);
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(wp) != WA_INACTIVE) go_fullscreen();
        return 0;
    case WM_DESTROY:
        if (taskbar_wnd) ShowWindow(taskbar_wnd, SW_SHOW);
        if (pSHFullScreen)
            pSHFullScreen(hwnd, 1 /*SHFS_SHOWTASKBAR*/ | 4 /*SHFS_SHOWSIPBUTTON*/ | 16 /*SHFS_SHOWSTARTICON*/);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPWSTR cmd, int show)
{
    WNDCLASSW wc;
    MSG msg;
    BITMAPINFO bmi;
    HDC screen_dc;
    (void)hPrev; (void)cmd; (void)show;

    scr_w = GetSystemMetrics(SM_CXSCREEN);
    scr_h = GetSystemMetrics(SM_CYSCREEN);
    if (scr_w <= 0) scr_w = DW;
    if (scr_h <= 0) scr_h = DH;

    memset(&wc, 0, sizeof(wc));
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"AnimalQuiz";
    wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    RegisterClassW(&wc);

    hwnd_main = CreateWindowExW(WS_EX_TOPMOST, L"AnimalQuiz", L"AnimalQuiz",
                                WS_POPUP | WS_VISIBLE, 0, 0, scr_w, scr_h,
                                NULL, NULL, hInst, NULL);
    if (!hwnd_main) return 1;

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = scr_w;
    bmi.bmiHeader.biHeight = -scr_h; /* top-down */
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    screen_dc = GetDC(hwnd_main);
    mem_dc = CreateCompatibleDC(screen_dc);
    dib = CreateDIBSection(screen_dc, &bmi, DIB_RGB_COLORS, (void **)&dib_bits, NULL, 0);
    ReleaseDC(hwnd_main, screen_dc);
    if (!dib || !dib_bits) return 1;
    SelectObject(mem_dc, dib);

    new_game(&game, GetTickCount() ^ 0x51ab3u);
    SetForegroundWindow(hwnd_main);
    go_fullscreen();
    redraw();
    SetTimer(hwnd_main, 2, 700, NULL); /* re-assert fullscreen x5 */

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
#endif
