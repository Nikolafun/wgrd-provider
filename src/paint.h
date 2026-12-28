// Paints open ground into one tile of the far picture of the map. A tile is a DXT1 picture with its smaller copies behind it, as the game keeps it in memory before it goes to the graphics card.
// Nothing of Windows or the game in here, so it can be tried on any computer.
#pragma once
#include <string.h>
namespace paint {
enum { NOTHING, YARD, WOOD, HOUSE, SCORCH, KEEP, LEFT }; // one per pixel. KEEP: something that still stands, its colour is not taken for the ground. LEFT: next to it something is gone, what is dark there was a crown or a shadow
struct Rgb { float c[3]; };
static inline unsigned Dice(unsigned x, unsigned y) { unsigned h = x * 374761393u + y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return h ^ (h >> 16); }
static inline float Wave(float x, float y, unsigned seed) { // smooth, 0 to 1
    const int i = (int)x, j = (int)y; float a = x - i, b = y - j; a *= a * (3 - 2 * a); b *= b * (3 - 2 * b); auto at = [&](int u, int v) { return (Dice((unsigned)(i + u) + seed, (unsigned)(j + v)) & 1023) / 1023.0f; }; return (at(0, 0) * (1 - a) + at(1, 0) * a) * (1 - b) + (at(0, 1) * (1 - a) + at(1, 1) * a) * b;
}
static inline void Open(unsigned short v, int* c) { const int r = v >> 11, g = v >> 5 & 63, b = v & 31; c[0] = r << 3 | r >> 2; c[1] = g << 2 | g >> 4; c[2] = b << 3 | b >> 2; }
static inline unsigned short Close(const float* c) { int v[3]; for (int k = 0; k < 3; ++k) { const float f = c[k] < 0 ? 0 : c[k] > 255 ? 255 : c[k]; v[k] = (int)(f * (k == 1 ? 63 : 31) / 255 + 0.5f); } return (unsigned short)(v[0] << 11 | v[1] << 5 | v[2]); }
static void Four(const unsigned char* b, int c[4][3]) {
    unsigned short e[2]; memcpy(e, b, 4); Open(e[0], c[0]); Open(e[1], c[1]);
    for (int k = 0; k < 3; ++k) if (e[0] > e[1]) { c[2][k] = (2 * c[0][k] + c[1][k]) / 3; c[3][k] = (c[0][k] + 2 * c[1][k]) / 3; } else { c[2][k] = (c[0][k] + c[1][k]) / 2; c[3][k] = 0; }
}
static void Read(const unsigned char* from, int n, Rgb* to) {
    for (int y = 0; y < n; y += 4) for (int x = 0; x < n; x += 4, from += 8) { int c[4][3]; Four(from, c); unsigned bits; memcpy(&bits, from + 4, 4); for (int i = 0; i < 16; ++i, bits >>= 2) for (int k = 0; k < 3; ++k) to[(y + i / 4) * n + x + i % 4].c[k] = (float)c[bits & 3][k]; }
}
static void Block(const Rgb* p, int n, int x, int y, unsigned char* to) { // 4 x 4 pixels. n under 4: the pixels repeat
    const float* q[16]; float lo[3] = {255, 255, 255}, hi[3] = {0, 0, 0}, mid[3] = {}; for (int i = 0; i < 16; ++i) { q[i] = p[(y + i / 4) % n * n + (x + i % 4) % n].c; for (int k = 0; k < 3; ++k) { const float v = q[i][k]; if (v < lo[k]) lo[k] = v; if (v > hi[k]) hi[k] = v; mid[k] += v / 16; } }
    float cov[2] = {}; for (auto e : q) for (int k = 0; k < 2; ++k) cov[k] += (e[k * 2] - mid[k * 2]) * (e[1] - mid[1]); // red and blue: with green or against it
    for (int k = 0; k < 2; ++k) if (cov[k] < 0) { const float t = lo[k * 2]; lo[k * 2] = hi[k * 2]; hi[k * 2] = t; } for (int k = 0; k < 3; ++k) { const float in = (hi[k] - lo[k]) / 16; hi[k] -= in; lo[k] += in; }
    unsigned short e[2] = {Close(hi), Close(lo)}; if (e[0] < e[1]) { const unsigned short t = e[0]; e[0] = e[1]; e[1] = t; } memcpy(to, e, 4); unsigned bits = 0; if (e[0] != e[1]) { int c[4][3]; Four(to, c); for (int i = 15; i >= 0; --i) { int best = 0; float least = 1e30f; for (int j = 0; j < 4; ++j) { float d = 0; for (int k = 0; k < 3; ++k) d += (q[i][k] - c[j][k]) * (q[i][k] - c[j][k]); if (d < least) { least = d; best = j; } } bits = bits << 2 | best; } } memcpy(to + 4, &bits, 4);
}
// mask: n x n kinds. room: 3 * n * n colours and 2 * n * n weights. size: bytes of each copy, the biggest first.
struct Room { Rgb* colour; float* weight; unsigned char* touched; };
static void Tile(unsigned char* data, const unsigned* size, int copies, int n, const unsigned char* mask, float fine, float x0, float y0, const Room& r) { // fine: pixels of the finest tiles in one of these; x0, y0: where the tile begins, in such pixels
    Rgb *const p = r.colour, *const pile = p + n * n; float* const w = r.weight; Read(data, n, p);
    // What does open ground look like here? Its middle brightness, and a piece of it with nothing else in it: from there comes the fine pattern, so the new ground is as sharp as the old one
    static int many[256]; memset(many, 0, sizeof many); int all = 0; auto light = [&](int i) { return (p[i].c[0] + p[i].c[1] + p[i].c[2]) / 3; }; for (int pass = 0; pass < 2 && all < n * n / 200; ++pass) for (int i = 0; i < n * n; ++i) if (mask[i] == NOTHING || (pass && mask[i] != KEEP)) { const int l = (int)light(i); if (l > 34 && l < 96) { ++many[l]; ++all; } }
    float middle = 58; { int sum = 0; for (int l = 0; l < 256; ++l) if ((sum += many[l]) * 2 > all) { if (all) middle = (float)l; break; } } const float dark = middle * 0.68f, bright = middle * 1.4f; auto ground = [&](int i) { const float l = light(i); return l > dark && l < bright; };
    static const int W = 32, PATTERNS = 14; static float fine_[PATTERNS][W][W][3]; static float worth[PATTERNS]; static int from[PATTERNS]; int patterns = 0; // the best clean pieces of ground
    for (int y = 0; y + W <= n; y += 16) for (int x = 0; x + W <= n; x += 16) {
        int bad = 0, c = 0; float sum = 0, square = 0; for (int j = 0; j < W; j += 2) for (int i = 0; i < W; i += 2) { const int q = (y + j) * n + x + i; if ((mask[q] != NOTHING && mask[q] != LEFT) || !ground(q)) { ++bad; continue; } const float l = light(q); sum += l; square += l * l; ++c; } if (bad > W * W / 4 / 9) continue;
        const float d = square / c - sum / c * (sum / c), good = (d < 40 ? d : d < 80 ? 40 : 120 - d) - bad; if (good < 2) continue; int at = patterns < PATTERNS ? patterns++ : 0; if (patterns == PATTERNS && at == 0) { for (int k = 1; k < PATTERNS; ++k) if (worth[k] < worth[at]) at = k; if (good <= worth[at]) continue; } worth[at] = good; from[at] = y * n + x; }
    for (int k = 0; k < patterns; ++k) for (int y = 0; y < W; ++y) for (int x = 0; x < W; ++x) { float sum[3] = {}; int c = 0; for (int j = y - 7; j <= y + 7; j += 2) for (int i = x - 7; i <= x + 7; i += 2) if (i >= 0 && j >= 0 && i < W && j < W && ground(from[k] + j * n + i)) { const float* q = p[from[k] + j * n + i].c; for (int e = 0; e < 3; ++e) sum[e] += q[e]; ++c; }
        const int at = from[k] + y * n + x; for (int e = 0; e < 3; ++e) { const float d = c ? p[at].c[e] - sum[e] / c : 0; fine_[k][y][x][e] = d < -18 ? -18 : d > 18 ? 18 : d; } }
    // the colour of the ground around: the open pixels are gathered into smaller and smaller pictures, and what is missing is taken from the smaller one. Roads, crowns and shadows do not count
    for (int i = 0; i < n * n; ++i) { w[i] = (mask[i] == NOTHING || mask[i] == YARD || mask[i] == LEFT) && ground(i) ? 1.0f : 0.0f; pile[i] = p[i]; if (w[i] == 0) pile[i] = {}; }
    int at = 0, s = n; int start[12], side[12], levels = 0; for (;; s /= 2) { start[levels] = at; side[levels++] = s; if (s == 1) break; Rgb *a = pile + at, *b = a + s * s; float *u = w + at, *v = u + s * s; const int h = s / 2;
        for (int y = 0; y < h; ++y) for (int x = 0; x < h; ++x) { Rgb c = {}; float all = 0; for (int k = 0; k < 4; ++k) { const int i = (y * 2 + k / 2) * s + x * 2 + k % 2; all += u[i]; for (int e = 0; e < 3; ++e) c.c[e] += a[i].c[e] * u[i]; } if (all > 0) for (float& e : c.c) e /= all; b[y * h + x] = c; v[y * h + x] = all > 1 ? 1 : all; } at += s * s; }
    for (int l = levels - 2; l >= 0; --l) { const int m = side[l], h = side[l + 1]; Rgb *a = pile + start[l], *b = pile + start[l + 1]; float* u = w + start[l]; for (int y = 0; y < m; ++y) for (int x = 0; x < m; ++x) { const int i = y * m + x; if (u[i] >= 1) continue;
        const float fx = (x - 0.5f) / 2, fy = (y - 0.5f) / 2; int x0 = (int)(fx + 1) - 1, y0 = (int)(fy + 1) - 1; const float tx = fx - x0, ty = fy - y0; int x1 = x0 + 1, y1 = y0 + 1; if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 >= h) x1 = h - 1; if (y1 >= h) y1 = h - 1;
        for (int e = 0; e < 3; ++e) { const float v = (b[y0 * h + x0].c[e] * (1 - tx) + b[y0 * h + x1].c[e] * tx) * (1 - ty) + (b[y1 * h + x0].c[e] * (1 - tx) + b[y1 * h + x1].c[e] * tx) * ty; a[i].c[e] = a[i].c[e] * u[i] + v * (1 - u[i]); } } }
    static const float SOIL[7][3] = {{0, 0, 0}, {68, 61, 45}, {58, 58, 36}, {68, 61, 45}, {50, 46, 33}, {0, 0, 0}, {58, 58, 36}}, SHARE[7] = {0, 0.3f, 0.35f, 0.3f, 0.3f, 0, 0.35f}; memset(r.touched, 0, n * n / 16);
    for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) { const int i = y * n + x, k = mask[i]; if (k == NOTHING || k == KEEP || (k == YARD && light(i) >= bright) || (k == LEFT && (light(i) >= dark || p[i].c[2] > p[i].c[1]))) continue; r.touched[y / 4 * (n / 4) + x / 4] = 1; const bool own = k == SCORCH && light(i) >= dark; const float *under = own ? p[i].c : pile[i].c, part = SHARE[k];
        const float X = x0 + x * fine, Y = y0 + y * fine, grain = own ? 1 : 0.9f + Wave(X / 9, Y / 9, 7) * 0.08f + Wave(X / 31, Y / 31, 99) * 0.12f;
        float calm[3]; if (k == YARD && levels > 3) { // the yards of a fallen block: gardens, walls and shadows between the houses melt into each other
            const int m = side[2]; const Rgb* a = pile + start[2]; const float fx = (x + 0.5f) / 4 - 0.5f, fy = (y + 0.5f) / 4 - 0.5f; int u = (int)(fx < 0 ? 0 : fx), v = (int)(fy < 0 ? 0 : fy); if (u > m - 2) u = m - 2; if (v > m - 2) v = m - 2; const float s = fx < u ? 0 : fx - u > 1 ? 1 : fx - u, t = fy < v ? 0 : fy - v > 1 ? 1 : fy - v;
            for (int e = 0; e < 3; ++e) calm[e] = ((a[v * m + u].c[e] * (1 - s) + a[v * m + u + 1].c[e] * s) * (1 - t) + (a[(v + 1) * m + u].c[e] * (1 - s) + a[(v + 1) * m + u + 1].c[e] * s) * t); under = calm; }
        float out[3]; for (int e = 0; e < 3; ++e) out[e] = (under[e] * (1 - part) + SOIL[k][e] * part) * grain;
        if (patterns && !own) { // pieces of real ground side by side, each corner of a net has its own; where two meet they change over within a few pixels
            const int gx = (int)X / 20, gy = (int)Y / 20; float fx = X / 20 - gx, fy = Y / 20 - gy; fx = (fx - 0.5f) * 3 + 0.5f + (Wave(X / 6, Y / 6, 3) - 0.5f) * 1.6f; fy = (fy - 0.5f) * 3 + 0.5f + (Wave(X / 6, Y / 6, 4) - 0.5f) * 1.6f; fx = fx < 0 ? 0 : fx > 1 ? 1 : fx; fy = fy < 0 ? 0 : fy > 1 ? 1 : fy;
            for (int c = 0; c < 4; ++c) { const float part = (c & 1 ? fx : 1 - fx) * (c & 2 ? fy : 1 - fy); if (part <= 0) continue; const unsigned d = Dice((unsigned)(gx + (c & 1)), (unsigned)(gy + (c >> 1))); int u = (int)((unsigned)x + (d >> 8)) & (2 * W - 1), v = (int)((unsigned)y + (d >> 16)) & (2 * W - 1); if (u >= W) u = 2 * W - 1 - u; if (v >= W) v = 2 * W - 1 - v; const float* f = fine_[d % (unsigned)patterns][v][u]; for (int e = 0; e < 3; ++e) out[e] += f[e] * part; } } for (int e = 0; e < 3; ++e) p[i].c[e] = out[e]; }
    unsigned char* to = data; int m = n; for (int c = 0; c < copies && m >= 1; ++c) {
        const int blocks = m > 4 ? m / 4 : 1; if (size[c] < (unsigned)(blocks * blocks * 8)) return;
        for (int y = 0; y < blocks; ++y) for (int x = 0; x < blocks; ++x) if (r.touched[y * blocks + x]) Block(p, m, x * 4, y * 4, to + (y * blocks + x) * 8);
        to += size[c]; if (m == 1) break; const int h = m / 2; for (int y = 0; y < h; ++y) for (int x = 0; x < h; ++x) { Rgb v; for (int e = 0; e < 3; ++e) v.c[e] = (p[y * 2 * m + x * 2].c[e] + p[y * 2 * m + x * 2 + 1].c[e] + p[(y * 2 + 1) * m + x * 2].c[e] + p[(y * 2 + 1) * m + x * 2 + 1].c[e]) / 4; p[y * h + x] = v; }
        const int half = blocks > 1 ? blocks / 2 : 1; if (blocks > 1) for (int y = 0; y < half; ++y) for (int x = 0; x < half; ++x) r.touched[y * half + x] = r.touched[y * 2 * blocks + x * 2] | r.touched[y * 2 * blocks + x * 2 + 1] | r.touched[(y * 2 + 1) * blocks + x * 2] | r.touched[(y * 2 + 1) * blocks + x * 2 + 1]; m = h;
    }
}
static void Wider(const unsigned char* mask, unsigned char* to, int n, int by) { // crowns and shadows reach over their ground
    memcpy(to, mask, n * n); for (int y = 0; y < n; ++y) for (int x = 0; x < n; ++x) { const int k = mask[y * n + x]; if (k != WOOD && k != HOUSE) continue; for (int j = y - by; j <= y + by; ++j) for (int i = x - by; i <= x + by; ++i) if (i >= 0 && j >= 0 && i < n && j < n) { unsigned char& t = to[j * n + i]; if (t != KEEP && t < k) t = (unsigned char)k; else if (t == SCORCH) t = (unsigned char)k; } }
}
}
