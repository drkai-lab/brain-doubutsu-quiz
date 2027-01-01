/* どうぶつくいず for SHARP Brain PW-SH5 (Windows CE 6.0, ARM926EJ-S)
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
#define NQUESTIONS 10
#include "species.h" /* Ueno Zoo species + photo index */
#include "species_fish.h" /* Oarai Aquarium fish + photo index */
/* mode 0 = animal quiz, 1 = fish quiz */
static int sp_n(int mode) { return mode ? F_N : A_N; }
static const char *sp_name(int mode, int i) { return mode ? F_names[i] : A_names[i]; }
static int sp_count(int mode, int i) { return mode ? F_count[i] : A_count[i]; }
static int sp_offset(int mode, int i) { return mode ? F_offset[i] : A_offset[i]; }
static int sp_tier(int mode, int i) { return mode ? F_tier[i] : A_tier[i]; }

/* ---------------- game state ---------------- */
enum { PHASE_QUESTION = 0, PHASE_FEEDBACK = 1, PHASE_END = 2, PHASE_LOCKED = 3, PHASE_LEVEL = 4, PHASE_MENU = 5 };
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
    int level;
    int mode; /* 0 animal, 1 fish */
} Game;

static uint32_t rnd(Game *g)
{
    uint32_t x = g->rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    g->rng = x ? x : 0x9e3779b9u;
    return g->rng;
}
static int rnd_below(Game *g, int n) { return (int)(rnd(g) % (uint32_t)n); }

static void new_game(Game *g, uint32_t seed, int mode, int level)
{
    int pool[128], i, j, run_side = -1, run_len = 0;
    g->rng = seed ? seed : 0x1234567u;
    {
        int np = 0;
        for (i = 0; i < sp_n(mode); i++)
            if (sp_count(mode, i) > 0 && sp_tier(mode, i) == level) pool[np++] = i;
        /* shuffle only the usable pool; targets come from pool[0..9] */
        for (i = np - 1; i > 0; i--) {
            j = rnd_below(g, i + 1);
            int t = pool[i]; pool[i] = pool[j]; pool[j] = t;
        }
        for (i = np; i < 128; i++) pool[i] = pool[i % np];
    }
    for (i = 0; i < NQUESTIONS; i++) {
        int o;
        g->target[i] = pool[i];
        do { o = pool[rnd_below(g, 128)]; }
        while (o == g->target[i]);
        g->other[i] = o;
        int side = rnd_below(g, 2);
        if (side == run_side && run_len >= 3) side ^= 1; /* avoid long runs */
        if (side == run_side) run_len++; else { run_side = side; run_len = 1; }
        g->correct_side[i] = side;
        g->photo_target[i] = rnd_below(g, sp_count(mode, g->target[i]));
        g->photo_other[i] = rnd_below(g, sp_count(mode, o));
    }
    g->mode = mode;
    g->level = level;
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
    if (g->phase == PHASE_MENU) {
        if (y >= 190 && y < 390) {
            if (x >= 67 && x < 407) { g->mode = 0; g->phase = PHASE_LEVEL; }
            else if (x >= 447 && x < 787) { g->mode = 1; g->phase = PHASE_LEVEL; }
        }
        return SOUND_NONE;
    }
    if (g->phase == PHASE_LEVEL) {
        int lv;
        for (lv = 0; lv < 3; lv++) {
            int bx = 67 + lv * 260;
            if (x >= bx && x < bx + 220 && y >= 190 && y < 390)
                new_game(g, rnd(g) ^ 0x51ab3u, g->mode, lv);
        }
        return SOUND_NONE;
    }
    if (g->phase == PHASE_END) {
        if (x >= 90 && x < 764 && y >= 230 && y < 420)
            g->phase = PHASE_MENU;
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
#define C_WHITE RGB(255, 255, 255)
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

/* ---------------- photos (photos.bin beside the exe) ----------------
 * 384x384 JPEG quality 93 (PD/CC0/CC BY/CC BY-SA, Wikimedia Commons),
 * decoded with stb_image (public domain). About 1/3 the size of raw
 * RGB565 at higher resolution than the 330px display size.
 * Header 16 bytes: "DBQJ", u32 species, u32 photo_size, u32 total,
 * then total index entries of {u32 offset, u32 length}, then JPEGs.
 * Only the two photos on screen are loaded. */
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_STDIO
#define STBI_NO_PNG
#define STBI_NO_BMP
#define STBI_NO_GIF
#define STBI_NO_PSD
#define STBI_NO_TGA
#define STBI_NO_HDR
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_NO_LINEAR
#include "stb_image.h"
#define PHOTO_SIZE 384
#define BIN_HEADER 16
static uint8_t photo_buf[4][PHOTO_SIZE * PHOTO_SIZE * 3];
static uint8_t jpeg_buf[512 * 1024];
static int photo_cache_animal[4] = {-1, -1, -1, -1};
static int photo_cache_idx[4] = {-1, -1, -1, -1};
static int photo_cache_lru;
#ifdef HOST_PREVIEW
#include <stdio.h>
static int read_bin(int mode, long off, void *dst, long len)
{
    FILE *f = fopen(mode ? "photos/photos_fish.bin" : "photos/photos.bin", "rb");
    if (!f) return 0;
    if (fseek(f, off, SEEK_SET) != 0 || fread(dst, 1, len, f) != (size_t)len) {
        fclose(f); return 0;
    }
    fclose(f);
    return 1;
}
#else
static int read_bin(int mode, long off, void *dst, long len);
#endif
static const uint8_t *get_photo(int mode, int animal, int idx)
{
    int slot;
    if (sp_count(mode, animal) <= 0) return 0;
    if (idx >= sp_count(mode, animal)) idx = 0;
    for (slot = 0; slot < 4; slot++)
        if (photo_cache_animal[slot] == animal + mode * 1000 && photo_cache_idx[slot] == idx) {
            photo_cache_lru = (slot + 1) & 3;
            return photo_buf[slot];
        }
    slot = photo_cache_lru;
    {
        uint32_t ent[2];
        int w, h, comp;
        unsigned char *dec;
        if (!read_bin(mode, BIN_HEADER + (long)(sp_offset(mode, animal) + idx) * 8, ent, 8))
            return 0;
        if (ent[1] > sizeof(jpeg_buf)) return 0;
        if (!read_bin(mode, ent[0], jpeg_buf, ent[1])) return 0;
        dec = stbi_load_from_memory(jpeg_buf, ent[1], &w, &h, &comp, 3);
        if (!dec) return 0;
        if (w == PHOTO_SIZE && h == PHOTO_SIZE)
            memcpy(photo_buf[slot], dec, PHOTO_SIZE * PHOTO_SIZE * 3);
        else {
            int x, y;
            for (y = 0; y < PHOTO_SIZE; y++)
                for (x = 0; x < PHOTO_SIZE; x++) {
                    const unsigned char *sp = dec + ((y * h / PHOTO_SIZE) * w + x * w / PHOTO_SIZE) * 3;
                    uint8_t *dp = photo_buf[slot] + (y * PHOTO_SIZE + x) * 3;
                    dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2];
                }
        }
        stbi_image_free(dec);
    }
    photo_cache_animal[slot] = animal + mode * 1000;
    photo_cache_idx[slot] = idx;
    photo_cache_lru = (slot + 1) & 3;
    return photo_buf[slot];
}

static uint32_t photo_sample(const uint8_t *img, int fx, int fy) /* fx,fy: 8.8 fixed */
{
    int x0 = fx >> 8, y0 = fy >> 8, tx = fx & 255, ty = fy & 255;
    int x1 = x0 + 1 < PHOTO_SIZE ? x0 + 1 : x0;
    int y1 = y0 + 1 < PHOTO_SIZE ? y0 + 1 : y0;
    const uint8_t *p00 = img + (y0 * PHOTO_SIZE + x0) * 3;
    const uint8_t *p10 = img + (y0 * PHOTO_SIZE + x1) * 3;
    const uint8_t *p01 = img + (y1 * PHOTO_SIZE + x0) * 3;
    const uint8_t *p11 = img + (y1 * PHOTO_SIZE + x1) * 3;
    int r = (p00[0] * (256 - tx) * (256 - ty) + p10[0] * tx * (256 - ty)
           + p01[0] * (256 - tx) * ty + p11[0] * tx * ty) >> 16;
    int gg = (p00[1] * (256 - tx) * (256 - ty) + p10[1] * tx * (256 - ty)
            + p01[1] * (256 - tx) * ty + p11[1] * tx * ty) >> 16;
    int b = (p00[2] * (256 - tx) * (256 - ty) + p10[2] * tx * (256 - ty)
           + p01[2] * (256 - tx) * ty + p11[2] * tx * ty) >> 16;
    return RGB(r, gg, b);
}
static void draw_photo(int mode, int animal, int idx, int cx, int cy, int size)
{
    const uint8_t *img = get_photo(mode, animal, idx);
    if (!img) { /* data file missing: name panel instead of a photo */
        int half = size / 2;
        round_rect_d(cx - half - 8, cy - half - 8, cx + half + 8, cy + half + 8, size / 8 + 8, C_WHITE);
        round_rect_d(cx - half, cy - half, cx + half, cy + half, size / 8, RGB(200, 200, 200));
        draw_text_centered(sp_name(mode, animal), cx, cy - 20, 40, RGB(70, 50, 40));
        return;
    }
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
static void draw_choice(int mode, int animal, int photo_idx, int cx, int cy, int big)
{
    draw_photo(mode, animal, photo_idx, cx, cy, big ? 330 : 80);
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

    if (g->phase == PHASE_MENU) {
        draw_text_centered("どっちであそぶ？", DW / 2, 40, 64, RGB(70, 50, 40));
        round_rect_d(67, 200, 407, 390, 40, RGB(190, 170, 150));
        round_rect_d(67, 190, 407, 380, 40, RGB(250, 150, 60));
        draw_text_centered("どうぶつ", 237, 232, 64, C_WHITE);
        draw_text_centered("くいず", 237, 306, 64, C_WHITE);
        round_rect_d(447, 200, 787, 390, 40, RGB(190, 170, 150));
        round_rect_d(447, 190, 787, 380, 40, RGB(60, 160, 220));
        draw_text_centered("おさかな", 617, 232, 64, C_WHITE);
        draw_text_centered("くいず", 617, 306, 64, C_WHITE);
        draw_exit_button();
        return;
    }
    if (g->phase == PHASE_LEVEL) {
        static const char *lv_name[3] = {"初級", "中級", "上級"};
        static const uint32_t lv_c[3] = {RGB(90, 200, 110), RGB(250, 170, 40), RGB(235, 80, 90)};
        int lv;
                draw_text_centered(g->mode ? "おさかなくいず" : "どうぶつくいず",
                           DW / 2, 40, 72, g->mode ? RGB(40, 120, 200) : RGB(230, 90, 60));
        draw_text_centered("どれにする？", DW / 2, 128, 44, RGB(70, 50, 40));
        for (lv = 0; lv < 3; lv++) {
            int bx = 67 + lv * 260;
            round_rect_d(bx, 200, bx + 220, 390, 40, RGB(190, 170, 150));
            round_rect_d(bx, 190, bx + 220, 380, 40, lv_c[lv]);
            draw_text_centered(lv_name[lv], bx + 110, 258, 72, C_WHITE);
        }
        draw_exit_button();
        return;
    }

    if (g->phase == PHASE_MENU) {
        draw_text_centered("どっちであそぶ？", DW / 2, 40, 64, RGB(70, 50, 40));
        round_rect_d(67, 200, 407, 390, 40, RGB(190, 170, 150));
        round_rect_d(67, 190, 407, 380, 40, RGB(250, 150, 60));
        draw_text_centered("どうぶつ", 237, 232, 64, C_WHITE);
        draw_text_centered("くいず", 237, 306, 64, C_WHITE);
        round_rect_d(447, 200, 787, 390, 40, RGB(190, 170, 150));
        round_rect_d(447, 190, 787, 380, 40, RGB(60, 160, 220));
        draw_text_centered("おさかな", 617, 232, 64, C_WHITE);
        draw_text_centered("くいず", 617, 306, 64, C_WHITE);
        draw_exit_button();
        return;
    }
    if (g->phase == PHASE_LEVEL) {
        static const char *lv_name[3] = {"初級", "中級", "上級"};
        static const uint32_t lv_c[3] = {RGB(90, 200, 110), RGB(250, 170, 40), RGB(235, 80, 90)};
        int lv;
                draw_text_centered(g->mode ? "おさかなくいず" : "どうぶつくいず",
                           DW / 2, 40, 72, g->mode ? RGB(40, 120, 200) : RGB(230, 90, 60));
        draw_text_centered("どれにする？", DW / 2, 128, 44, RGB(70, 50, 40));
        for (lv = 0; lv < 3; lv++) {
            int bx = 67 + lv * 260;
            round_rect_d(bx, 200, bx + 220, 390, 40, RGB(190, 170, 150));
            round_rect_d(bx, 190, bx + 220, 380, 40, lv_c[lv]);
            draw_text_centered(lv_name[lv], bx + 110, 258, 72, C_WHITE);
        }
        draw_exit_button();
        return;
    }
    if (g->phase == PHASE_END) {
        static const int conf_x[14] = {60,150,250,360,480,590,700,800,110,300,540,760,200,650};
        static const int conf_y[14] = {40,90,36,80,44,92,40,86,150,170,160,150,420,425};
        static const uint32_t conf_c[4] = {RGB(240,80,90), RGB(60,160,240), RGB(250,190,40), RGB(90,200,110)};
        int i;
        for (i = 0; i < 14; i++)
            fill_circle_d(conf_x[i], conf_y[i], 13, conf_c[i % 4]);
        draw_text_centered("よくできました！", DW / 2, 36, 64, RGB(230, 90, 60));
        {
            char line[64];
            /* "10もんちゅう Xもん せいかい！" built without printf */
            const char *pre = "10もんちゅう ";
            const char *post = "もん せいかい！";
            int n = 0;
            while (*pre) line[n++] = *pre++;
            if (g->score >= 10) line[n++] = '1';
            line[n++] = (char)('0' + g->score % 10);
            while (*post) line[n++] = *post++;
            line[n] = 0;
            draw_text_centered(line, DW / 2, 122, 44, RGB(70, 50, 40));
        }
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
        draw_choice(g->mode, cs == 0 ? g->target[g->qindex] : g->other[g->qindex],
                    cs == 0 ? g->photo_target[g->qindex] : g->photo_other[g->qindex], 213, 284, 1);
        draw_choice(g->mode, cs == 1 ? g->target[g->qindex] : g->other[g->qindex],
                    cs == 1 ? g->photo_target[g->qindex] : g->photo_other[g->qindex], 640, 284, 1);
    }

    /* question pill overlay at the top center */
    {
        int t = g->target[g->qindex];
        char label[96];
        int lw, pill_w, pill_x, fs = 58;
        strcpy(label, sp_name(g->mode, t));
        strcat(label, "はどっち？");
        while (fs > 24 && text_width(label, fs) > 560) fs -= 2;
        lw = text_width(label, fs);
        pill_w = lw + 130;
        if (pill_w > 760) pill_w = 760;
        pill_x = (DW - pill_w) / 2;
        round_rect_d(pill_x, 8, pill_x + pill_w, 100, 44, RGB(255, 255, 255));
        draw_choice(g->mode, t, g->photo_target[g->qindex], pill_x + 52, 54, 0);
        draw_text(label, pill_x + 108, 54 - fs / 2, fs, RGB(70, 50, 40));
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
            int cs = g->correct_side[g->qindex];
            int left_a = cs == 0 ? g->target[g->qindex] : g->other[g->qindex];
            int right_a = cs == 1 ? g->target[g->qindex] : g->other[g->qindex];
            thick_line_d(212, 28, 642, 452, 80, C_WHITE);
            thick_line_d(642, 28, 212, 452, 80, C_WHITE);
            thick_line_d(212, 28, 642, 452, 60, RGB(40, 90, 220)); /* huge batsu */
            thick_line_d(642, 28, 212, 452, 60, RGB(40, 90, 220));
            /* names under both photos so the child learns them */
            {
                int side;
                for (side = 0; side < 2; side++) {
                    const char *nm = sp_name(g->mode, side ? right_a : left_a);
                    int cx = side ? 640 : 213, fs = 44, w;
                    while (fs > 22 && text_width(nm, fs) > 330) fs -= 2;
                    w = text_width(nm, fs) + 36;
                    round_rect_d(cx - w / 2, 398, cx + w / 2, 398 + fs + 18, 24, C_WHITE);
                    draw_text_centered(nm, cx, 407, fs, RGB(40, 60, 160));
                }
            }
        }
    }
    if (g->phase == PHASE_FEEDBACK && g->qindex + 1 < NQUESTIONS) {
        /* preload next question so its photos are ready the moment it shows */
        get_photo(g->mode, g->target[g->qindex + 1], g->photo_target[g->qindex + 1]);
        get_photo(g->mode, g->other[g->qindex + 1], g->photo_other[g->qindex + 1]);
    }
    if (g->phase == PHASE_LOCKED) blend_gray(200);
    {   /* version "3.1" drawn with segments (no ASCII glyphs embedded) */
        uint32_t vc = RGB(150, 135, 115);
        thick_line_d(790, 454, 804, 454, 4, vc);                    /* 3 */
        thick_line_d(790, 463, 804, 463, 4, vc);
        thick_line_d(790, 472, 804, 472, 4, vc);
        thick_line_d(804, 454, 804, 472, 4, vc);
        fill_circle_d(812, 470, 3, vc);                             /* . */
        thick_line_d(829, 454, 829, 472, 4, vc);                    /* 1 */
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
    int i, seen[128] = {0};
    new_game(&g, 20270101u, 1, 0);
    render(&g, host_fb, DW, DH); /* level screen is rendered in main flow below */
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
    /* restart via big button -> menu, pick fish, then 上級 */
    game_tap(&g, DW / 2, 320);
    if (g.phase != PHASE_MENU) { printf("FAIL restart to menu\n"); return 1; }
    render(&g, host_fb, DW, DH); save_ppm("preview/menu.ppm");
    game_tap(&g, 617, 290);
    if (g.phase != PHASE_LEVEL || g.mode != 1) { printf("FAIL menu fish\n"); return 1; }
    render(&g, host_fb, DW, DH); save_ppm("preview/level.ppm");
    game_tap(&g, 67 + 2 * 260 + 110, 290);
    if (g.phase != PHASE_QUESTION || g.qindex != 0 || g.level != 2) { printf("FAIL level pick\n"); return 1; }
    for (i = 0; i < NQUESTIONS; i++)
        if (sp_tier(g.mode, g.target[i]) != 2) { printf("FAIL tier q%d\n", i); return 1; }
    render(&g, host_fb, DW, DH); save_ppm("preview/fish_question.ppm");
    /* animal sheet: first 12 species */
    {
        int a;
        fb = host_fb; fb_w = DW; fb_h = DH;
        fill_rect_d(0, 0, DW, DH, RGB(255, 248, 230));
        for (a = 0; a < 12; a++) {
            int cx = 107 + (a % 4) * 213, cy = 72 + (a / 4) * 160;
            draw_photo(0, a, 0, cx, cy, 124);
            draw_text_centered(sp_name(0, a), cx, cy + 68, 26, RGB(70, 50, 40));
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

static int read_bin(int mode, long off, void *dst, long len)
{
    WCHAR path[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, path, MAX_PATH);
    HANDLE fh;
    DWORD got = 0;
    if (!n) return 0;
    while (n > 0 && path[n - 1] != L'\\') n--;
    lstrcpyW(path + n, mode ? L"photos_fish.bin" : L"photos.bin");
    fh = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL,
                     OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (fh == INVALID_HANDLE_VALUE) return 0;
    if (SetFilePointer(fh, off, NULL, FILE_BEGIN) == INVALID_SET_FILE_POINTER ||
        !ReadFile(fh, dst, len, &got, NULL) || got != (DWORD)len) {
        CloseHandle(fh); return 0;
    }
    CloseHandle(fh);
    return 1;
}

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
    HDC dc;
    render(&game, dib_bits, scr_w, scr_h);
    dc = GetDC(hwnd_main);
    if (dc) {
        BitBlt(dc, 0, 0, scr_w, scr_h, mem_dc, 0, 0, SRCCOPY);
        ReleaseDC(hwnd_main, dc);
    }
    ValidateRect(hwnd_main, NULL);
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

    new_game(&game, GetTickCount() ^ 0x51ab3u, 0, 0);
    game.phase = PHASE_MENU;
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
