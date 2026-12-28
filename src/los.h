// What does a land unit at this place see? A disc of 3500 m around the mouse or around the own unit next to it: light where the ground is seen, black where it is not, also where only a wood is in between.
// No game code in here: the map comes as a grid of ground heights and of what stands on it, the test tool draws the same picture from a made-up map.
#pragma once
struct LosMap { const short* ground; const unsigned char* top; int nx, ny; float x0, y0, cell; }; // ground: height / 16, LOS_NONE not known yet; top: half metres above the ground, + 128 for walls (buildings)
static const short LOS_NONE = -32768; static const float LOS_METRE = 215, LOS_REACH = 260000 /* 3500 m as the game counts ranges, 74.286 for a metre */, LOS_EYE = 2.6f * LOS_METRE, LOS_AIM = 2.0f * LOS_METRE, LOS_DEEP = 40 * LOS_METRE; // so far one sees into a wood
static const int LOS_RAYS = 288, LOS_RINGS = 64, LOS_POINTS = LOS_RAYS * (LOS_RINGS + 4) + 1, LOS_NUMBERS = LOS_RAYS * (LOS_RINGS + 2) * 6;
static float g_los_way[LOS_RAYS][2], g_los_ring[LOS_RINGS + 1], g_los_now[LOS_RAYS][LOS_RINGS][3]; // now: hidden, through a wood, seen, 0..1 each
static float LosHeight(const LosMap& m, float x, float y) {
    float u = (x - m.x0) / m.cell - 0.5f, v = (y - m.y0) / m.cell - 0.5f; if (!(u > 0)) u = 0; if (!(v > 0)) v = 0; if (u > m.nx - 1.001f) u = m.nx - 1.001f; if (v > m.ny - 1.001f) v = m.ny - 1.001f;
    const int i = (int)u, j = (int)v; const short* g = m.ground + j * m.nx + i; const int a = g[0], b = g[1], c = g[m.nx], d = g[m.nx + 1]; if (a == LOS_NONE || b == LOS_NONE || c == LOS_NONE || d == LOS_NONE) return a != LOS_NONE ? a * 16.0f : -1e9f;
    u -= i; v -= j; return ((a * (1 - u) + b * u) * (1 - v) + (c * (1 - u) + d * u) * v) * 16;
}
static void LosReady() { // the directions by turning a small step again and again: no sine in here
    if (g_los_ring[1] > 0) return; double c = 1, s = 0; const double C = 0.99976202707990909, S = 0.021814885147169252; // cos and sin of 360 / 288 degrees
    for (int i = 0; i < LOS_RAYS; ++i) { g_los_way[i][0] = (float)c; g_los_way[i][1] = (float)s; const double t = c * C - s * S; s = c * S + s * C; c = t; }
    for (int j = 0; j <= LOS_RINGS; ++j) { const float f = (float)j / LOS_RINGS; g_los_ring[j] = LOS_REACH * f * (0.45f + 0.55f * f); } // finer near the unit
}
static float LosPart(float x) { return x < 0 ? 0 : x > 1 ? 1 : x; }
// A squad in a town block looks out of its windows: the houses of its own block are no walls for it, and it stands a floor higher. in: the fields of the block, from field x, y of the map on.
struct LosHome { int id, x, y; float middle[2]; bool any; unsigned char in[128][128]; }; static const float LOS_WINDOW = 3 * LOS_METRE;
static bool LosLook(const LosMap& m, float x, float y, float follow, const LosHome* home) { // follow: how much of the new view is taken, 1 all of it. Keeps the borders calm while the mouse moves
    LosReady(); const float ground = LosHeight(m, x, y); if (ground < -1e8f) return false; const float eye = ground + LOS_EYE + (home ? LOS_WINDOW : 0); static float fresh[LOS_RAYS][LOS_RINGS][3]; 
    for (int i = 0; i < LOS_RAYS; ++i) {
        float wall = -1e9f, wood = -1e9f, deep = 0, sum[3] = {}; int ring = 0, n = 0; const float dx = g_los_way[i][0], dy = g_los_way[i][1];
        for (float d = m.cell, step = m.cell; d <= LOS_REACH; d += step) { // twice as long steps from 1200 m on
            if (d > 90000) step = 2 * m.cell; const float px = x + dx * d, py = y + dy * d; while (ring < LOS_RINGS && d > g_los_ring[ring + 1]) { float* to = fresh[i][ring]; for (int q = 0; q < 3; ++q) to[q] = n ? sum[q] / n : ring ? to[q - 3] : q == 2; ++ring; if (n) { n = 0; sum[0] = sum[1] = sum[2] = 0; } } if (ring >= LOS_RINGS) break;
            const int cx = (int)((px - m.x0) / m.cell), cy = (int)((py - m.y0) / m.cell); if (px < m.x0 || py < m.y0 || cx >= m.nx || cy >= m.ny) { ++n; continue; } // beyond the map: nothing is drawn
            const float g = LosHeight(m, px, py); if (g < -1e8f) { ++n; continue; } const float aim = g + LOS_AIM - eye, clear = LosPart((aim - wall * d) / (1.6f * LOS_METRE) + 0.5f), open = LosPart((aim - wood * d) / (1.6f * LOS_METRE) + 0.5f);
            sum[0] += 1 - clear; sum[1] += clear * (1 - open); sum[2] += clear * open; ++n; const float low = (g - eye) / d; if (low > wall) wall = low;
            const int top = m.top[cy * m.nx + cx]; if (!top || d < 2.5f * m.cell) continue; if (home) { const int hx = cx - home->x, hy = cy - home->y; if (hx >= 0 && hy >= 0 && hx < 128 && hy < 128 && home->in[hy][hx]) continue; } const float high = (g + (top & 127) * 0.5f * LOS_METRE - eye) / d;
            if (top & 128) { if (high > wall) wall = high; } else if ((deep += step) > LOS_DEEP && high > wood) wood = high;
        }
        for (; ring < LOS_RINGS; ++ring) for (int q = 0; q < 3; ++q) { fresh[i][ring][q] = n ? sum[q] / n : fresh[i][ring - 1][q]; }
    }
    for (int i = 0; i < LOS_RAYS; ++i) { const auto &a = fresh[(i + LOS_RAYS - 1) % LOS_RAYS], &b = fresh[i], &c = fresh[(i + 1) % LOS_RAYS]; for (int j = 0; j < LOS_RINGS; ++j) for (int q = 0; q < 3; ++q) { float& now = g_los_now[i][j][q]; now += (0.25f * (a[j][q] + c[j][q]) + 0.5f * b[j][q] - now) * follow; } }
    return true;
}
static int LosBuild(const LosMap& m, const LampView& v, float x, float y, float show, RainPoint* out, unsigned* index, int& numbers) { // returns the points
    static const float COLOR[3][4] = {{0, 0, 0, 0.90f}, {0, 0, 0, 0.90f}, {150, 232, 140, 0.16f}}; static bool good[LOS_POINTS]; const float hw = v.width / 2, hh = v.height / 2; numbers = 0;
    auto put = [&](int at, float px, float py, float r, float g, float b, float a) {
        const float pz = LosHeight(m, px, py) + 60, d = v.away[0] * px + v.away[1] * py + v.away[2] * pz + v.away[3]; good[at] = d > 3000 && pz > -1e8f; if (!good[at]) { out[at] = {0, 0, 0, 0, 0, 0, 0, 0.5f, 0.5f}; return 0.0f; }
        out[at] = {hw + hw * (v.right[0] * px + v.right[1] * py + v.right[2] * pz + v.right[3]) / d, hh - hh * (v.up[0] * px + v.up[1] * py + v.up[2] * pz + v.up[3]) / d, 0, (unsigned char)b, (unsigned char)g, (unsigned char)r, (unsigned char)(LosPart(a * show) * 255), 0.5f, 0.5f}; return d;
    };
    put(0, x, y, COLOR[2][0], COLOR[2][1], COLOR[2][2], COLOR[2][3]);
    for (int i = 0; i < LOS_RAYS; ++i) for (int j = 0; j < LOS_RINGS; ++j) {
        const float r = j + 1 == LOS_RINGS ? LOS_REACH : (g_los_ring[j] + g_los_ring[j + 1]) / 2, *w = g_los_now[i][j]; float a = 0, c[3] = {}; for (int q = 0; q < 3; ++q) { const float part = w[q] * COLOR[q][3]; a += part; for (int k = 0; k < 3; ++k) c[k] += part * COLOR[q][k]; }
        if (a > 0.001f) for (float& k : c) k /= a; put(1 + i * LOS_RINGS + j, x + g_los_way[i][0] * r, y + g_los_way[i][1] * r, c[0], c[1], c[2], a);
    }
    const int line = 1 + LOS_RAYS * LOS_RINGS; for (int i = 0; i < LOS_RAYS; ++i) for (int e = 0; e < 2; ++e) { // two thin rings in the yellow of the game's own circles: the reach and the place
        const float r = e ? 1500 : LOS_REACH, dx = g_los_way[i][0], dy = g_los_way[i][1], px = x + dx * r, py = y + dy * r, d = v.away[0] * px + v.away[1] * py + v.away[2] * LosHeight(m, px, py) + v.away[3], half = (d > 3000 ? d : 3000) * 0.0011f;
        const bool on = px > m.x0 && py > m.y0 && px < m.x0 + m.nx * m.cell && py < m.y0 + m.ny * m.cell; for (int s = 0; s < 2; ++s) put(line + i * 4 + e * 2 + s, x + dx * (r + (s ? half : -half)), y + dy * (r + (s ? half : -half)), 255, 255, 117, on ? 0.75f : 0);
    }
    float turn = 0; auto cross = [&](unsigned a, unsigned b, unsigned c) { return (out[b].x - out[a].x) * (out[c].y - out[a].y) - (out[b].y - out[a].y) * (out[c].x - out[a].x); };
    for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < LOS_RAYS; ++i) { // pass 0: which way round is the ground on the screen? Slopes that look away from the camera are left out: a hill covers them
        const int n = (i + 1) % LOS_RAYS; auto face = [&](unsigned a, unsigned b, unsigned c) { if (!good[a] || !good[b] || !good[c] || !(out[a].alpha | out[b].alpha | out[c].alpha)) return; const float s = cross(a, b, c); if (!pass) { turn += s > 0 ? 1 : -1; return; } if (s * turn <= 0) return;
            const float lx = out[a].x < out[b].x ? (out[a].x < out[c].x ? out[a].x : out[c].x) : (out[b].x < out[c].x ? out[b].x : out[c].x), hx = out[a].x > out[b].x ? (out[a].x > out[c].x ? out[a].x : out[c].x) : (out[b].x > out[c].x ? out[b].x : out[c].x), ly = out[a].y < out[b].y ? (out[a].y < out[c].y ? out[a].y : out[c].y) : (out[b].y < out[c].y ? out[b].y : out[c].y), hy = out[a].y > out[b].y ? (out[a].y > out[c].y ? out[a].y : out[c].y) : (out[b].y > out[c].y ? out[b].y : out[c].y);
            if (hx < 0 || hy < 0 || lx > v.width || ly > v.height) return; index[numbers++] = a; index[numbers++] = b; index[numbers++] = c; };
        const unsigned A = 1 + i * LOS_RINGS, B = 1 + n * LOS_RINGS; face(0, A, B); for (int j = 0; j + 1 < LOS_RINGS; ++j) { face(A + j, A + j + 1, B + j + 1); face(A + j, B + j + 1, B + j); }
        for (int e = 0; e < 2; ++e) { const unsigned a = line + i * 4 + e * 2, b = line + n * 4 + e * 2; face(a, a + 1, b + 1); face(a, b + 1, b); }
    }
    return LOS_POINTS;
}
static bool LosSpot(const LosMap& m, const LampView& v, const float* eye, float mx, float my, float* to) { // the ground under the mouse
    const float X = mx / v.width * 2 - 1, Y = 1 - my / v.height * 2; float n[3] = {}, w[3]; for (int k = 0; k < 3; ++k) { n[0] += v.away[k] * v.away[k]; n[1] += v.right[k] * v.right[k]; n[2] += v.up[k] * v.up[k]; } for (int k = 0; k < 3; ++k) w[k] = v.away[k] / n[0] + v.right[k] * X / n[1] + v.up[k] * Y / n[2];
    if (w[2] > -0.02f) return false; float t = 0, step = 2500, last = 0; auto over = [&](float t) { const float g = LosHeight(m, eye[0] + w[0] * t, eye[1] + w[1] * t); return eye[2] + w[2] * t - (g < -1e8f ? 0 : g); };
    for (int i = 0; i < 1500; ++i) { const float o = over(t); if (o <= 0) { float a = last, b = t; for (int k = 0; k < 14; ++k) { const float c = (a + b) / 2; if (over(c) > 0) a = c; else b = c; } to[0] = eye[0] + w[0] * b; to[1] = eye[1] + w[1] * b; return to[0] > m.x0 && to[1] > m.y0 && to[0] < m.x0 + m.nx * m.cell && to[1] < m.y0 + m.ny * m.cell; } last = t; t += o > 40000 ? o * 0.5f : step; if (t > 6e6f) break; }
    return false;
}
// Rings and a line on the ground, for ranges and for the ruler. Points and numbers as above; most: room for so many points. Returns the points.
struct LosPen { const LosMap& m; const LampView& v; float show; RainPoint* out; unsigned* index; int most, points, numbers; };
static bool LosScreen(const LosMap& m, const LampView& v, float x, float y, float* to) { // where a place on the ground is in the window
    const float z = LosHeight(m, x, y) + 60, d = v.away[0] * x + v.away[1] * y + v.away[2] * z + v.away[3]; if (d < 3000 || z < -1e8f) return false; to[0] = v.width / 2 * (1 + (v.right[0] * x + v.right[1] * y + v.right[2] * z + v.right[3]) / d); to[1] = v.height / 2 * (1 - (v.up[0] * x + v.up[1] * y + v.up[2] * z + v.up[3]) / d); return true;
}
static bool LosOn(const LosMap& m, float x, float y) { return x > m.x0 && y > m.y0 && x < m.x0 + m.nx * m.cell && y < m.y0 + m.ny * m.cell; }
static void LosStroke(LosPen& p, const float* a, const float* b, float wide, const float* c) { // from a to b in the window
    if (p.points + 4 > p.most) return; float dx = b[0] - a[0], dy = b[1] - a[1], l = dx * dx + dy * dy; if (l < 0.01f || l > 1e8f) return; if ((a[0] < 0 && b[0] < 0) || (a[1] < 0 && b[1] < 0) || (a[0] > p.v.width && b[0] > p.v.width) || (a[1] > p.v.height && b[1] > p.v.height)) return;
    float r = l > 1 ? l : 1; for (int i = 0; i < 24; ++i) r = 0.5f * (r + l / r); dx *= wide / 2 / r; dy *= wide / 2 / r; const float q[4][2] = {{a[0] - dy, a[1] + dx}, {a[0] + dy, a[1] - dx}, {b[0] + dy, b[1] - dx}, {b[0] - dy, b[1] + dx}}; const int n = p.points;
    for (const auto& w : q) p.out[p.points++] = {w[0], w[1], 0, (unsigned char)c[2], (unsigned char)c[1], (unsigned char)c[0], (unsigned char)(LosPart(c[3] * p.show) * 255), 0.5f, 0.5f}; static const unsigned SIX[6] = {0, 1, 2, 0, 2, 3}; for (unsigned k : SIX) p.index[p.numbers++] = n + k;
}
static bool LosRing(LosPen& p, float x, float y, float r, float wide, const float* color, float* label) { // label: its highest place in the window
    float last[2]; bool had = false, any = false; label[1] = 1e9f; for (int i = 0; i <= LOS_RAYS; ++i) { const float px = x + g_los_way[i % LOS_RAYS][0] * r, py = y + g_los_way[i % LOS_RAYS][1] * r; float s[2]; const bool on = LosOn(p.m, px, py) && LosScreen(p.m, p.v, px, py, s); if (on && had) LosStroke(p, last, s, wide, color); had = on; if (!on) continue; last[0] = s[0]; last[1] = s[1];
        if (s[0] > p.v.width * 0.12f && s[0] < p.v.width * 0.78f && s[1] > p.v.height * 0.05f && s[1] < p.v.height * 0.9f && s[1] < label[1]) { label[0] = s[0]; label[1] = s[1]; any = true; } } return any;
}
static void LosLine(LosPen& p, const float* a, const float* b, float wide, const float* color) { float last[2]; bool had = false; for (int i = 0; i <= 64; ++i) { const float f = i / 64.0f, x = a[0] + (b[0] - a[0]) * f, y = a[1] + (b[1] - a[1]) * f; float s[2]; const bool on = LosOn(p.m, x, y) && LosScreen(p.m, p.v, x, y, s); if (on && had) LosStroke(p, last, s, wide, color); had = on; if (on) { last[0] = s[0]; last[1] = s[1]; } } }
