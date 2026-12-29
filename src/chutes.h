// Parachutes, drawn as shaded triangles in screen pixels with the same tool as the rain. No game code in here: the preview draws the same ones.
// A squad comes down as five soldiers under round canopies, a vehicle as one block with tracks and a turret under a cluster of five. Picture only: where a unit lands is worked out in drop.h.
#pragma once
struct ChuteRow { float from[3], to[3], hx, hy; int step, dive; unsigned char big, seed; }; // the door of the plane, the place on the ground, the way of the plane, the step of the jump, the steps of free fall before the canopy opens
static const int CHUTES = 48, CHUTE_POINTS = 30000, CHUTE_FALL = 60; static const float CHUTE_METRE = 215; // models: 215 units are a metre
struct ChutePen { RainPoint* p; unsigned* n; int points, numbers; const LampView* v; float light; };
static bool ChuteAt(const ChutePen& c, const float* a, float* s) {
    const LampView& v = *c.v; s[2] = v.away[0] * a[0] + v.away[1] * a[1] + v.away[2] * a[2] + v.away[3]; if (s[2] < 2500) return false; const float hw = v.width / 2, hh = v.height / 2;
    s[0] = hw + hw * (v.right[0] * a[0] + v.right[1] * a[1] + v.right[2] * a[2] + v.right[3]) / s[2]; s[1] = hh - hh * (v.up[0] * a[0] + v.up[1] * a[1] + v.up[2] * a[2] + v.up[3]) / s[2]; return true;
}
static void ChutePoint(ChutePen& c, float x, float y, const float* rgb, float shade, float alpha) {
    unsigned char k[3]; for (int i = 0; i < 3; ++i) { const float q = rgb[i] * shade * c.light; k[i] = (unsigned char)(q < 0 ? 0 : q > 255 ? 255 : q); } c.p[c.points++] = {x, y, 0, k[2], k[1], k[0], (unsigned char)(alpha * 255), 0.5f, 0.5f};
}
static void ChuteFace(ChutePen& c, const float (*s)[3], int corners, const float* rgb, float shade, float alpha, int side) { // side: 1 only if it is seen from in front, -1 only from behind, 0 always
    if (c.points + corners > CHUTE_POINTS) return; const float turn = (s[1][0] - s[0][0]) * (s[2][1] - s[0][1]) - (s[1][1] - s[0][1]) * (s[2][0] - s[0][0]); if (side && (turn < 0) != (side > 0)) return;
    const int b = c.points; for (int i = 0; i < corners; ++i) ChutePoint(c, s[i][0], s[i][1], rgb, shade, alpha); for (int i = 2; i < corners; ++i) { c.n[c.numbers++] = b; c.n[c.numbers++] = b + i - 1; c.n[c.numbers++] = b + i; }
}
static void ChuteLine(ChutePen& c, const float* a, const float* b, float metres, const float* rgb, float alpha) {
    float s[2][3]; if (!ChuteAt(c, a, s[0]) || !ChuteAt(c, b, s[1])) return; float dx = s[1][0] - s[0][0], dy = s[1][1] - s[0][1]; const float l = RainRoot(dx * dx + dy * dy); if (l < 0.5f) return; dx /= l; dy /= l;
    const LampView& v = *c.v; float w = metres * CHUTE_METRE * 0.5f * v.height / 2 * RainRoot(v.up[0] * v.up[0] + v.up[1] * v.up[1] + v.up[2] * v.up[2]) / s[0][2]; if (w < 0.4f) { alpha *= w / 0.4f; w = 0.4f; } if (alpha < 0.04f) return;
    const float q[4][3] = {{s[0][0] - dy * w, s[0][1] + dx * w}, {s[0][0] + dy * w, s[0][1] - dx * w}, {s[1][0] + dy * w, s[1][1] - dx * w}, {s[1][0] - dy * w, s[1][1] + dx * w}}; ChuteFace(c, q, 4, rgb, 1, alpha, 0);
}
static const float CHUTE_RING[13][2] = {{1, 0}, {0.866f, 0.5f}, {0.5f, 0.866f}, {0, 1}, {-0.5f, 0.866f}, {-0.866f, 0.5f}, {-1, 0}, {-0.866f, -0.5f}, {-0.5f, -0.866f}, {0, -1}, {0.5f, -0.866f}, {0.866f, -0.5f}, {1, 0}};
static void ChuteDome(ChutePen& c, const float* middle, const float* load, float radius, const float* rgb, float alpha, float turn, const LampView& v) { // middle: of its rim. It hangs over the load, so it leans with the lines
    float ax[3] = {middle[0] - load[0], middle[1] - load[1], middle[2] - load[2]}; const float al = RainRoot(ax[0] * ax[0] + ax[1] * ax[1] + ax[2] * ax[2]); if (al < 1) return; for (float& q : ax) q /= al;
    float e[3] = {ax[2], 0, -ax[0]}; const float el = RainRoot(e[0] * e[0] + e[2] * e[2]); if (el < 0.01f) return; e[0] /= el; e[2] /= el; const float f[3] = {ax[1] * e[2], ax[2] * e[0] - ax[0] * e[2], -ax[1] * e[0]};
    static const float R[4][2] = {{1, 0}, {0.88f, 0.34f}, {0.55f, 0.60f}, {0.10f, 0.70f}}; float s[4][13][3], at[4][13][3]; const float tx = 1 - turn * turn * 0.5f, ty = turn;
    for (int r = 0; r < 4; ++r) for (int k = 0; k < 13; ++k) { const float u = (CHUTE_RING[k][0] * tx - CHUTE_RING[k][1] * ty) * R[r][0] * radius, w = (CHUTE_RING[k][0] * ty + CHUTE_RING[k][1] * tx) * R[r][0] * radius, up = R[r][1] * radius; for (int i = 0; i < 3; ++i) at[r][k][i] = middle[i] + e[i] * u + f[i] * w + ax[i] * up; if (!ChuteAt(c, at[r][k], s[r][k])) return; }
    static const float CORD[3] = {205, 200, 185}; for (int k = 0; k < 12; k += 2) ChuteLine(c, load, at[0][k], 0.05f, CORD, 0.6f * alpha);
    static const float SUN[3] = {0.45f, 0.35f, 0.82f};
    for (int pass = 0; pass < 2; ++pass) for (int r = 0; r < 3; ++r) for (int k = 0; k < 12; ++k) { // first the inside, as far as it is seen, then the outside
        const float q[4][3] = {{s[r][k][0], s[r][k][1]}, {s[r][k + 1][0], s[r][k + 1][1]}, {s[r + 1][k + 1][0], s[r + 1][k + 1][1]}, {s[r + 1][k][0], s[r + 1][k][1]}}; float a[3], b[3], n[3]; for (int i = 0; i < 3; ++i) { a[i] = at[r][k + 1][i] - at[r][k][i]; b[i] = at[r + 1][k][i] - at[r][k][i]; }
        n[0] = a[1] * b[2] - a[2] * b[1]; n[1] = a[2] * b[0] - a[0] * b[2]; n[2] = a[0] * b[1] - a[1] * b[0]; const float l = RainRoot(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]); float lit = l > 0 ? (n[0] * SUN[0] + n[1] * SUN[1] + n[2] * SUN[2]) / l : 0; if (lit < 0) lit = 0;
        const float gore = k & 1 ? 0.93f : 1.0f; if (pass) ChuteFace(c, q, 4, rgb, (0.56f + 0.44f * lit) * gore, alpha, 1); else ChuteFace(c, q, 4, rgb, 0.42f * gore, alpha, -1);
    }
    float cap[12][3]; for (int k = 0; k < 12; ++k) { cap[k][0] = s[3][k][0]; cap[k][1] = s[3][k][1]; } ChuteFace(c, cap, 12, rgb, 0.8f, alpha, 1); (void)v;
}
static void ChuteBox(ChutePen& c, const float* at, float hx, float hy, float x0, float x1, float wide, float z0, float z1, float slope, const float* rgb, float alpha) { // along the way x0..x1, its front is cut off by slope
    float s[8][3]; for (int i = 0; i < 8; ++i) { const bool front = i & 1, right = i & 2, top = i & 4; const float x = front ? (top ? x1 - slope : x1) : x0, y = right ? -wide : wide, z = top ? z1 : z0, p[3] = {at[0] + (hx * x - hy * y) * CHUTE_METRE, at[1] + (hy * x + hx * y) * CHUTE_METRE, at[2] + z * CHUTE_METRE}; if (!ChuteAt(c, p, s[i])) return; }
    static const int F[6][4] = {{0, 2, 3, 1}, {0, 1, 5, 4}, {3, 2, 6, 7}, {2, 0, 4, 6}, {1, 3, 7, 5}, {4, 5, 7, 6}}; static const float LIT[6] = {0.35f, 0.62f, 0.72f, 0.6f, 0.8f, 1.0f}; // below, left, right, back, front, top
    for (int k = 0; k < 6; ++k) { float q[4][3]; for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) q[i][j] = s[F[k][i]][j]; ChuteFace(c, q, 4, rgb, LIT[k], alpha, 1); }
}
static float ChuteWave(float x) { x -= (int)x; return RainWave(x); }
static void ChuteOne(ChutePen& c, const ChuteRow& r, float steps) { // steps since the jump, with parts
    const float all = steps * 0.2f; steps -= r.dive; const bool free_ = steps < 0; if (all < 0) return; const float t = free_ ? 0 : steps / CHUTE_FALL; if (t > 1.09f) return; const float sec = free_ ? 0 : steps * 0.2f, down = t < 1 ? t : 1, high = r.from[2], opens = r.dive ? r.to[2] + 15000 : high, M = CHUTE_METRE; static const float WHITE[3] = {226, 222, 204}, GREEN[3] = {150, 152, 112}, CLOTH[3] = {92, 98, 66}, STEEL[3] = {140, 146, 106}, DARK[3] = {74, 74, 64};
    float open = (sec - 0.9f) / 1.3f; if (open < 0) open = 0; if (open > 1) open = 1; open = open * open * (3 - 2 * open); const float gone = t > 1 ? (t - 1) / 0.09f : 0, alpha = gone > 0.3f ? (1 - gone) / 0.7f : 1; float early = all / 2.2f; if (early > 1) early = 1; const float slide = early * (2 - early); // thrown forward first, then straight down
    const int men = r.big ? 1 : 5; const bool crate = r.big == 2; for (int i = 0; i < men; ++i) {
        const float odd = ((r.seed * 37 + i * 91) % 64) / 64.0f, sway = ChuteWave(all * 0.21f + odd) * (1 - gone), sway2 = ChuteWave(all * 0.17f + odd * 3); float late = men > 1 ? i * 0.35f : 0; if (all - late < 0) continue;
        const float a = (odd + i) * 1.2566f, ring = men > 1 ? (i ? 11.0f : 0) * M * slide : 0, ox = CHUTE_RING[(i * 5 + r.seed) % 12][0] * ring, oy = CHUTE_RING[(i * 5 + r.seed) % 12][1] * ring; (void)a;
        const float ground = r.to[2], z = free_ ? high - (high - opens) * all / (r.dive * 0.2f) : opens - (opens - ground) * down; const float load[3] = {r.from[0] + (r.to[0] - r.from[0]) * slide + ox + sway * 0.7f * M, r.from[1] + (r.to[1] - r.from[1]) * slide + oy + sway2 * 0.7f * M, (z < ground ? ground : z) + (men > 1 ? (odd * 9 * (1 - down)) * M : 0)};
        const float sink = 1 - gone; // on the ground the canopy falls together
        if (crate) {
            static const float WOOD[3] = {150, 122, 78}, TARP[3] = {96, 104, 66}; const float hang[3] = {load[0], load[1], load[2] + 2.9f * M}, m[3] = {hang[0] + sway * 1.2f * M, hang[1] + sway2 * 1.2f * M, hang[2] + 9.5f * M * sink * (0.6f + 0.4f * open) + 0.4f * M};
            ChuteBox(c, load, r.hx, r.hy, -1.3f, 1.3f, 1.1f, 0, 0.2f, 0, DARK, alpha); ChuteBox(c, load, r.hx, r.hy, -1.2f, 1.2f, 1.0f, 0.2f, 1.2f, 0, WOOD, alpha); ChuteBox(c, load, r.hx, r.hy, -1.22f, 1.22f, 1.02f, 1.2f, 1.55f, 0.1f, TARP, alpha);
            for (int e = 0; e < 4; ++e) { const float x = e & 1 ? 1.1f : -1.1f, y = e & 2 ? 0.9f : -0.9f, p[3] = {load[0] + (r.hx * x - r.hy * y) * M, load[1] + (r.hy * x + r.hx * y) * M, load[2] + 1.5f * M}; ChuteLine(c, p, hang, 0.06f, DARK, 0.8f * alpha); }
            ChuteDome(c, m, hang, (0.9f + 5.6f * open) * M, r.seed & 1 ? GREEN : WHITE, alpha, odd, *c.v);
        } else if (r.big) {
            static const float P[5][2] = {{0, 0}, {1, 0.1f}, {-0.2f, 1}, {-1, -0.1f}, {0.2f, -1}}; const float hang[3] = {load[0], load[1], load[2] + 2.9f * M}; const float radius = (1.2f + 5.0f * open) * M;
            ChuteBox(c, load, r.hx, r.hy, -2.7f, 2.7f, 1.45f, 0, 0.75f, 0.3f, DARK, alpha); ChuteBox(c, load, r.hx, r.hy, -2.7f, 2.8f, 1.3f, 0.75f, 1.35f, 1.0f, STEEL, alpha); ChuteBox(c, load, r.hx, r.hy, -0.7f, 0.9f, 0.7f, 1.35f, 1.8f, 0.3f, STEEL, alpha);
            for (int e = 0; e < 4; ++e) { const float x = e & 1 ? 2.3f : -2.5f, y = e & 2 ? 1.2f : -1.2f, p[3] = {load[0] + (r.hx * x - r.hy * y) * M, load[1] + (r.hy * x + r.hx * y) * M, load[2] + 1.35f * M}; ChuteLine(c, p, hang, 0.08f, DARK, 0.8f * alpha); }
            int order[5] = {0, 1, 2, 3, 4}; const LampView& v = *c.v; auto far_ = [&](int k) { return v.away[0] * P[k][0] + v.away[1] * P[k][1]; }; for (int k = 1; k < 5; ++k) for (int j = k; j && far_(order[j]) > far_(order[j - 1]); --j) { const int q = order[j]; order[j] = order[j - 1]; order[j - 1] = q; }
            for (int k : order) { const float w = 7.6f * M * (0.25f + 0.75f * open), m[3] = {hang[0] + P[k][0] * w + sway * 1.2f * M, hang[1] + P[k][1] * w + sway2 * 1.2f * M, hang[2] + (k ? 13.0f : 14.5f) * M * sink * (0.6f + 0.4f * open) + 0.6f * M}; ChuteDome(c, m, hang, radius, WHITE, alpha, odd, v); }
        } else {
            const float feet[3] = {load[0], load[1], load[2]}, hips[3] = {load[0], load[1], load[2] + 0.9f * M}, neck[3] = {load[0], load[1], load[2] + 1.55f * M}, top[3] = {load[0], load[1], load[2] + 1.85f * M}; ChuteLine(c, feet, hips, 0.38f, DARK, alpha); ChuteLine(c, hips, neck, 0.62f, CLOTH, alpha); ChuteLine(c, neck, top, 0.34f, CLOTH, alpha);
            const float m[3] = {load[0] + sway * 1.1f * M, load[1] + sway2 * 1.1f * M, load[2] + (2.2f + 6.2f * sink * (0.5f + 0.5f * open)) * M}; ChuteDome(c, m, neck, (0.5f + 4.1f * open) * M, r.seed & 1 ? GREEN : WHITE, alpha, odd, *c.v);
        }
    }
}
static int ChuteBuild(const ChuteRow* row, int rows, const LampView& v, float now, float light, RainPoint* p, unsigned* n, int& numbers) { // now: step of the battle, with parts. Returns the points
    ChutePen c = {p, n, 0, 0, &v, light}; int order[CHUTES]; float d[CHUTES]; int k = 0; for (int i = 0; i < rows && k < CHUTES; ++i) { const float a = now - row[i].step; if (a < 0 || a > row[i].dive + CHUTE_FALL * 1.09f) continue; d[i] = v.away[0] * row[i].to[0] + v.away[1] * row[i].to[1] + v.away[2] * row[i].to[2] + v.away[3]; order[k++] = i; }
    for (int i = 1; i < k; ++i) for (int j = i; j && d[order[j]] > d[order[j - 1]]; --j) { const int q = order[j]; order[j] = order[j - 1]; order[j - 1] = q; } for (int i = 0; i < k; ++i) ChuteOne(c, row[order[i]], now - row[order[i]].step); numbers = c.numbers; return c.points;
}
